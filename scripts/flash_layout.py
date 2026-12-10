#!/usr/bin/env python3
"""The checks scripts/flash.sh makes before it writes to a device.

Usage: flash_layout.py move OLD-TABLE NEW-TABLE
       flash_layout.py writes TABLE ADDRESS FILE [ADDRESS FILE ...]
       flash_layout.py backup FILE

move    the two partition tables differ only in app0's size and app1's offset
        and size, so moving from one to the other moves no other partition
writes  each file, rounded up to the 4 KB sectors its write erases, lands at
        the start of app0, app1 or otadata and inside it, or is the partition
        table's own sector; prints what is written and what is not
backup  FILE, a backup of the data partition, starts as littlefs does

Exits 1 with the reason when a check fails. Reads files only; never talks to
a device. Tables are the 3 KB binaries gen_esp32part.py makes and a device
holds at 0x8000. Tested by scripts/test_flash.py.
"""
import hashlib
import os
import struct
import sys
from collections import namedtuple

SECTOR = 0x1000
FLASH_SIZE = 0x1000000
TABLE_OFFSET = 0x8000
TABLE_SIZE = 0xC00
ROW = struct.Struct("<2sBBII16sI")
WRITABLE = ("otadata", "app0", "app1")
MOVABLE = {("app0", "size"), ("app1", "offset"), ("app1", "size")}

Partition = namedtuple("Partition", "type subtype offset size name flags")


class LayoutError(Exception):
    pass


def parse_table(data):
    """A partition table's entries. The bootloader refuses a table whose MD5
    row is wrong, so this does too."""
    if len(data) != TABLE_SIZE:
        raise LayoutError("a partition table is %d bytes, not %d" % (TABLE_SIZE, len(data)))
    entries = []
    for at in range(0, len(data), ROW.size):
        row = data[at:at + ROW.size]
        if row[:2] == b"\xaa\x50":
            _, kind, subtype, offset, size, name, flags = ROW.unpack(row)
            entries.append(Partition(kind, subtype, offset, size, name.rstrip(b"\0").decode("ascii"), flags))
        elif row[:2] == b"\xeb\xeb":
            if row[16:] != hashlib.md5(data[:at]).digest():
                raise LayoutError("the partition table's MD5 is wrong")
            break
        else:
            raise LayoutError("the partition table has no MD5 row after its entries")
    end = 0
    for p in sorted(entries, key=lambda p: p.offset):
        if p.offset < end:
            raise LayoutError("%s starts inside another partition" % p.name)
        end = p.offset + p.size
    if end > FLASH_SIZE:
        raise LayoutError("the partitions go past the end of flash")
    return entries


def check_move(old, new):
    """Nothing but app0's size and app1's offset and size differs."""
    if [p.name for p in old] != [p.name for p in new]:
        raise LayoutError("the two tables do not name the same partitions")
    for a, b in zip(old, new):
        for field in Partition._fields:
            if getattr(a, field) != getattr(b, field) and (a.name, field) not in MOVABLE:
                raise LayoutError("the two tables differ in %s's %s" % (a.name, field))


def check_writes(table, writes):
    """writes: (address, size, name) each. Returns [(start, end, partition,
    name)], end exclusive and rounded up to the sector."""
    out = []
    for address, size, name in writes:
        end = (address + size + SECTOR - 1) // SECTOR * SECTOR
        if size == 0:
            raise LayoutError("%s is empty" % name)
        if address == TABLE_OFFSET:
            target, limit = "partition table", TABLE_OFFSET + SECTOR
        else:
            p = next((p for p in table if p.offset == address and p.name in WRITABLE), None)
            if p is None:
                raise LayoutError("%s would be written at 0x%x, which is not the start of %s or %s" %
                                  (name, address, ", ".join(WRITABLE[:-1]), WRITABLE[-1]))
            target, limit = p.name, p.offset + p.size
        if end > limit:
            raise LayoutError("%s at 0x%x would run to 0x%x, past the end of the %s at 0x%x" %
                              (name, address, end, target, limit))
        out.append((address, end, target, name))
    # The targets do not overlap each other (parse_table()), and the table's
    # sector ends where the first partition may start.
    for p in table:
        if p.offset < TABLE_OFFSET + SECTOR:
            raise LayoutError("%s is where the partition table is" % p.name)
    if len({target for _, _, target, _ in out}) != len(out):
        raise LayoutError("two files would be written to one place")
    return out


def describe_writes(table, ranges):
    lines = ["writes 0x%06x to 0x%06x  %-15s  %s" % (start, end - 1, target, name)
             for start, end, target, name in ranges]
    lines.append("leaves 0x%06x to 0x%06x  bootloader" % (0, TABLE_OFFSET - 1))
    written = {target for _, _, target, _ in ranges}
    for p in table:
        if p.name not in written:
            lines.append("leaves 0x%06x to 0x%06x  %s" % (p.offset, p.offset + p.size - 1, p.name))
    return lines


def check_backup(head):
    """littlefs keeps its magic word 8 bytes into one or both of its first
    two blocks, so a backup without it was not read from the data partition,
    or was read wrong."""
    if not any(head[at + 8:at + 16] == b"littlefs" for at in (0, SECTOR)):
        raise LayoutError("the backup does not start as littlefs does")


def read(path):
    with open(path, "rb") as f:
        return f.read()


def main(argv):
    try:
        if len(argv) == 3 and argv[0] == "move":
            check_move(parse_table(read(argv[1])), parse_table(read(argv[2])))
        elif len(argv) >= 4 and len(argv) % 2 == 0 and argv[0] == "writes":
            table = parse_table(read(argv[1]))
            writes = [(int(a, 0), os.path.getsize(f), f) for a, f in zip(argv[2::2], argv[3::2])]
            print("\n".join(describe_writes(table, check_writes(table, writes))))
        elif len(argv) == 2 and argv[0] == "backup":
            with open(argv[1], "rb") as f:
                check_backup(f.read(2 * SECTOR))
        else:
            sys.exit(__doc__)
    except (LayoutError, OSError) as e:
        sys.exit("flash_layout.py: %s" % e)


if __name__ == "__main__":
    main(sys.argv[1:])
