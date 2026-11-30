#!/usr/bin/env python3
"""Generate one ESP-IDF otadata sector that selects an OTA app slot.

Offline only. Reads and writes files, never talks to a device.

The otadata partition holds 2 sectors, each starting with one 32-byte
esp_ota_select_entry_t (bootloader_support/include/esp_flash_partitions.h):

    uint32_t ota_seq; uint8_t seq_label[20]; uint32_t ota_state; uint32_t crc;

crc is esp_rom_crc32_le(UINT32_MAX, &ota_seq, 4)
(bootloader_common_ota_select_crc), which equals zlib's crc32(seq, 0xFFFFFFFF).
The bootloader boots app ota_((seq - 1) % ota_count) from the valid entry with
the highest seq.

Switching follows esp_ota_set_boot_partition() and IDF's otatool.py: compute
the next seq from the active entry and write it to the *other* sector. The
active sector is left as it is, so restoring means rewriting only the sector
this tool produced.

Output is exactly one 4096-byte sector (the entry, then 0xFF padding), meant
for otadata_offset + sector * 0x1000. With --full, it is the whole 8 KB
otadata partition as it is after that write, meant for otadata_offset: one
write that also sets the other sector, for a fresh start such as a new
partition table (--assume-erased --full gives the new entry in sector 0
and an erased sector 1).
"""
import argparse
import binascii
import struct
import sys

SECTOR = 0x1000
OTADATA_SIZE = 2 * SECTOR
ENTRY = struct.Struct("<I20sII")
SEQ_ERASED = 0xFFFFFFFF
STATES = {
    "new": 0x0,
    "pending_verify": 0x1,
    "valid": 0x2,
    "invalid": 0x3,
    "aborted": 0x4,
    "undefined": 0xFFFFFFFF,
}


def ota_crc(seq):
    return binascii.crc32(struct.pack("<I", seq), 0xFFFFFFFF) & 0xFFFFFFFF


def parse_entry(sector_bytes):
    seq, label, state, crc = ENTRY.unpack_from(sector_bytes, 0)
    return {"seq": seq, "label": label, "state": state, "crc": crc}


def entry_valid(e):
    # bootloader_common_ota_select_valid()
    if e["seq"] == SEQ_ERASED or e["state"] in (STATES["invalid"], STATES["aborted"]):
        return False
    return e["crc"] == ota_crc(e["seq"])


def active_sector(entries):
    # bootloader_common_get_active_otadata(): highest seq among valid entries.
    valid = [entry_valid(e) for e in entries]
    if valid[0] and valid[1]:
        return 0 if entries[0]["seq"] >= entries[1]["seq"] else 1
    for i in (0, 1):
        if valid[i]:
            return i
    return -1


def next_seq(base_seq, target, ota_count):
    # esp_rewrite_ota_data() / otatool.py switch_ota_partition()
    target_seq = target + 1
    i = 0
    while base_seq > target_seq % ota_count + i * ota_count:
        i += 1
    return target_seq % ota_count + i * ota_count


def build_sector(seq, state):
    entry = ENTRY.pack(seq, b"\xff" * 20, state, ota_crc(seq))
    return entry + b"\xff" * (SECTOR - len(entry))


def selected_slot(otadata, ota_count):
    """Return (sector, seq, slot) the bootloader would pick, or None."""
    entries = [parse_entry(otadata[0:SECTOR]), parse_entry(otadata[SECTOR:])]
    a = active_sector(entries)
    if a < 0:
        return None
    seq = entries[a]["seq"]
    return a, seq, (seq - 1) % ota_count


def plan(current, target, ota_count, state):
    """Return (dest_sector, sector_bytes, new_otadata) for an 8 KB current otadata."""
    entries = [parse_entry(current[0:SECTOR]), parse_entry(current[SECTOR:])]
    a = active_sector(entries)
    if a < 0:
        dest, seq = 0, target + 1
    else:
        dest, seq = a ^ 1, next_seq(entries[a]["seq"], target, ota_count)
    sector = build_sector(seq, state)
    new = bytearray(current)
    new[dest * SECTOR:(dest + 1) * SECTOR] = sector
    return dest, sector, bytes(new)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--target", required=True, choices=["ota_0", "ota_1"],
                   help="app slot to boot")
    src = p.add_mutually_exclusive_group(required=True)
    src.add_argument("--current", metavar="FILE",
                     help="8 KB otadata read from the device (backup slice at the otadata offset)")
    src.add_argument("--assume-active", metavar="SECTOR:SEQ",
                     help="no dump at hand: active entry is in SECTOR (0 or 1) with SEQ, the other sector erased")
    src.add_argument("--assume-erased", action="store_true",
                     help="start from an erased otadata partition (both sectors 0xFF)")
    p.add_argument("--state", default="valid", choices=sorted(STATES),
                   help="ota_state for the new entry (default: valid)")
    p.add_argument("--ota-count", type=int, default=2)
    p.add_argument("--otadata-offset", type=lambda s: int(s, 0), default=0xE000)
    p.add_argument("--full", action="store_true",
                   help="write the whole 8 KB otadata after the change, for the otadata offset, not one sector")
    p.add_argument("-o", "--output", required=True, help="4 KB sector image to write (8 KB with --full)")
    args = p.parse_args(argv)

    target = int(args.target[-1])
    state = STATES[args.state]

    if args.current:
        with open(args.current, "rb") as f:
            current = f.read()
        if len(current) != OTADATA_SIZE:
            sys.exit(f"{args.current}: expected {OTADATA_SIZE} bytes, got {len(current)}")
    elif args.assume_erased:
        current = b"\xff" * OTADATA_SIZE
    else:
        sec, seq = (int(x, 0) for x in args.assume_active.split(":"))
        if sec not in (0, 1) or not 0 < seq < SEQ_ERASED:
            sys.exit("--assume-active needs SECTOR 0 or 1 and a seq in 1..0xFFFFFFFE")
        erased = b"\xff" * SECTOR
        active = build_sector(seq, STATES["valid"])
        current = active + erased if sec == 0 else erased + active

    before = selected_slot(current, args.ota_count)
    dest, sector, new = plan(current, target, args.ota_count, state)
    after = selected_slot(new, args.ota_count)
    if after is None or after[2] != target:
        sys.exit(f"internal check failed: result selects {after}, wanted ota_{target}")
    if before is not None and dest == before[0]:
        sys.exit("internal check failed: would overwrite the active sector")

    with open(args.output, "wb") as f:
        f.write(new if args.full else sector)

    dest_before = current[dest * SECTOR:(dest + 1) * SECTOR]
    print(f"before: {'nothing valid (boots ota_0 or factory)' if before is None else 'sector %d seq %d -> ota_%d' % before}")
    print(f"after:  sector {after[0]} seq {after[1]} state 0x{state:08x} crc 0x{ota_crc(after[1]):08x} -> ota_{after[2]}")
    if args.full:
        print(f"write:  {args.output} at 0x{args.otadata_offset:x} ({OTADATA_SIZE} bytes, both sectors)")
    else:
        print(f"write:  {args.output} at 0x{args.otadata_offset + dest * SECTOR:x} ({SECTOR} bytes)")
    was = "erased" if dest_before == b"\xff" * SECTOR else "NOT erased"
    print(f"target sector before write: {was}")


if __name__ == "__main__":
    main()
