#!/usr/bin/env python3
"""The stack frames of the built firmware, read from the ELF's own bytes.

On the ESP32-S3 (Xtensa, windowed calls) every C and C++ function starts
with `entry a1, N`: N is the bytes it takes from the stack, its locals and
its register save area. The UI runs on Arduino's loop task, whose stack is
16 KB (8 KB until 2026-12-06), and the Reader loads a chapter from deep inside a draw, so a large
frame anywhere on that path overflows it (docs/reader.md, "The stack").
The host tests cannot see this: their stacks are megabytes.

  stack_frames.py OBJDUMP ELF [--top N] [--limit BYTES PATTERN]... [--path FUNCTION [--path-limit BYTES]]

N is read from the three bytes of that instruction at each function
symbol's address, so every function in the image is seen. (Until
2026-12-06 it came from objdump's disassembly, which prints thousands of
the image's functions as blank lines, runDeviceSync among them; a check
on those passed unseen.)

  --top N            prints the N largest frames.
  --limit B PATTERN  every function whose demangled name matches the regular
                     expression PATTERN (from its start) must take at most B
                     bytes. A matching function whose frame cannot be read
                     (its first instruction is not `entry`, or its frame
                     grows after it, as one over 32,760 bytes does) fails
                     too, and so does a PATTERN that matches no function.
  --path FUNCTION    the deepest chain of calls from FUNCTION the image
                     shows: direct calls and calls through a literal
                     address. Calls through a pointer (virtual functions,
                     callbacks) are not followed, and recursion counts once.
  --path-limit B     fail when that chain takes more than B bytes.

Exits 1, listing them, when a limit fails. OBJDUMP is the toolchain's
objdump; the c++filt beside it demangles the names. Reads the ELF only.
"""
import argparse
import os
import re
import struct
import subprocess
import sys

SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4
SHT_SYMTAB = 2
SHT_NOBITS = 8
STT_FUNC = 2


class Elf:
    """What this needs of a little-endian ELF32 file: the loaded sections'
    bytes by address, and the function symbols."""

    def __init__(self, data):
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            raise ValueError("not a little-endian ELF32 file")
        shoff, = struct.unpack_from("<I", data, 0x20)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2E)
        secs = [struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize) for i in range(shnum)]

        def cstr(table, off):
            start = table[4] + off
            return data[start:data.index(b"\0", start)].decode("utf-8", "replace")

        self.loaded = []  # (start, end, bytes, executable)
        symtab = None
        for s in secs:
            sh_type, flags, addr, off, size = s[1], s[2], s[3], s[4], s[5]
            if sh_type == SHT_SYMTAB:
                symtab = s
            if sh_type == SHT_NOBITS or not flags & SHF_ALLOC or size == 0:
                continue
            self.loaded.append((addr, addr + size, data[off:off + size], bool(flags & SHF_EXECINSTR)))
        if symtab is None:
            raise ValueError("no symbol table")
        strtab = secs[symtab[6]]
        self.functions = {}  # address -> (size, [mangled names])
        for i in range(symtab[5] // 16):
            st_name, value, size, info, _other, shndx = struct.unpack_from("<IIIBBH", data, symtab[4] + i * 16)
            if info & 0xF != STT_FUNC or shndx == 0 or not self.executable(value):
                continue
            size0, names = self.functions.get(value, (0, []))
            self.functions[value] = (max(size0, size), names + [cstr(strtab, st_name)])

    def executable(self, addr):
        return any(a <= addr < b and x for a, b, _, x in self.loaded)

    def read(self, addr, n):
        for a, b, buf, _ in self.loaded:
            if a <= addr and addr + n <= b:
                return buf[addr - a:addr - a + n]
        return None


def word24(b):
    return b[0] | b[1] << 8 | b[2] << 16


def insn_length(b0):
    """3 or 2 bytes for the core and density opcodes; None for the wider
    ones (the S3's vector instructions), which this does not decode."""
    op0 = b0 & 0xF
    if op0 <= 7:
        return 3
    if op0 <= 13:
        return 2
    return None


def frame_at(elf, addr):
    """The frame of the function at `addr`, or None when it cannot be read."""
    b = elf.read(addr, 3)
    if b is None:
        return None
    w = word24(b)
    if w & 0xFFF != 0x136:  # entry a1, imm12 (frame = imm12 * 8)
        return None
    frame = (w >> 12) * 8
    # A frame larger than entry's field holds grows after it: movsp a1, aN.
    pc = addr + 3
    for _ in range(6):
        b = elf.read(pc, 3)
        if b is None or insn_length(b[0]) is None:
            break
        if insn_length(b[0]) == 3 and (word24(b) & 0xFFF0FF) == 0x001010:
            return None
        pc += insn_length(b[0])
    return frame


def calls(elf, addr, size):
    """(direct call targets, whether it met a call it could not follow) for
    the function at `addr`: callN, and callxN through a register last
    loaded by l32r from a literal."""
    out, unknown = set(), False
    lit = {}  # register -> the literal l32r loaded into it
    pc, end = addr, addr + size
    while pc < end:
        b = elf.read(pc, 3) or elf.read(pc, 2)
        if b is None:
            break
        length = insn_length(b[0])
        if length is None:
            return out, True
        if length == 3:
            w = word24(b)
            op0 = w & 0xF
            if op0 == 5:  # callN: an 18-bit word offset
                off = w >> 6
                if off & 0x20000:
                    off -= 0x40000
                out.add((pc & ~3) + (off << 2) + 4)
            elif op0 == 1:  # l32r at, a literal below
                v = elf.read(((pc + 3) & ~3) + (((w >> 8) - 0x10000) << 2), 4)
                if v is not None:
                    lit[(w >> 4) & 0xF] = struct.unpack("<I", v)[0]
            elif (w & 0xFFF0CF) == 0x0000C0:  # callxN as
                target = lit.get((w >> 8) & 0xF)
                if target in elf.functions:
                    out.add(target)
                else:
                    unknown = True
            else:
                lit.pop((w >> 4) & 0xF, None)
        pc += length
    return out, unknown


def demangle(cxxfilt, names):
    try:
        out = subprocess.run([cxxfilt], input="\n".join(names), capture_output=True, text=True,
                             check=True).stdout.split("\n")
        if len(out) >= len(names):
            return dict(zip(names, out))
    except (OSError, subprocess.CalledProcessError):
        pass
    return {n: n for n in names}


def load(objdump, elf_path):
    """({address: (name, frame or None, size)}, the Elf)."""
    with open(elf_path, "rb") as f:
        elf = Elf(f.read())
    cxxfilt = re.sub(r"objdump$", "c++filt", objdump)
    if cxxfilt == objdump or not os.path.exists(cxxfilt):
        cxxfilt = "c++filt"
    dem = demangle(cxxfilt, sorted({n for _, ns in elf.functions.values() for n in ns}))
    table = {}
    for addr, (size, names) in elf.functions.items():
        # One address, several names (an alias, the two constructors): the
        # shortest stands for it.
        name = min((dem[n] for n in names), key=lambda n: (len(n), n))
        table[addr] = (name, frame_at(elf, addr), size)
    return table, elf


def over(table, limits):
    """([(name, frame or None, limit)] for each matching function over its
    limit or unreadable, [patterns that matched no function])."""
    bad, unmatched = [], []
    for limit, pattern in limits:
        rx = re.compile(pattern)
        matched = [v for v in table.values() if rx.match(v[0])]
        if not matched:
            unmatched.append(pattern)
        bad += [(name, frame, limit) for name, frame, _ in matched if frame is None or frame > limit]
    return sorted(bad, key=lambda b: -(1 << 30 if b[1] is None else b[1])), unmatched


def deepest(elf, table, root):
    """(bytes, [addresses], met a call it could not follow) along the
    deepest chain of calls from `root` the image shows."""
    sys.setrecursionlimit(20000)
    memo = {}

    def go(addr, chain):
        if addr in chain or addr not in table:
            return 0, [], False
        if addr not in memo:
            targets, unknown = calls(elf, addr, table[addr][2])
            best = (0, [], False)
            for t in sorted(targets):
                r = go(t, chain | {addr})
                if r[0] > best[0]:
                    best = r
            memo[addr] = ((table[addr][1] or 0) + best[0], [addr] + best[1], unknown or best[2])
        return memo[addr]

    return go(root, frozenset())


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("objdump")
    p.add_argument("elf")
    p.add_argument("--top", type=int, default=0)
    p.add_argument("--limit", nargs=2, action="append", default=[], metavar=("BYTES", "PATTERN"))
    p.add_argument("--path", metavar="FUNCTION")
    p.add_argument("--path-limit", type=int, metavar="BYTES")
    a = p.parse_args(argv)
    table, elf = load(a.objdump, a.elf)
    readable = sorted((v for v in table.values() if v[1] is not None), key=lambda v: -v[1])
    if not readable:
        print("stack_frames: no `entry` instructions found in %s" % a.elf, file=sys.stderr)
        return 1
    for name, frame, _ in readable[: a.top]:
        print("%6d  %s" % (frame, name[:120]))
    path_over = False
    if a.path_limit is not None and not a.path:
        print("stack_frames: --path-limit needs --path", file=sys.stderr)
        return 1
    if a.path:
        roots = [addr for addr, v in table.items() if v[0] == a.path or v[0].startswith(a.path + "(")]
        if not roots:
            print("stack_frames: no function named %s" % a.path, file=sys.stderr)
            return 1
        total, chain, unknown = deepest(elf, table, roots[0])
        print("deepest known chain from %s: %d bytes" % (table[roots[0]][0][:100], total))
        for addr in chain:
            frame = table[addr][1]
            print("%6s  %s" % ("?" if frame is None else frame, table[addr][0][:120]))
        if unknown:
            print("  (it meets calls through pointers, which are not followed)")
        if a.path_limit is not None and total > a.path_limit:
            print("stack_frames: the deepest known chain from %s takes %d bytes, more than %d"
                  % (a.path, total, a.path_limit), file=sys.stderr)
            path_over = True
    bad, unmatched = over(table, [(int(n), pat) for n, pat in a.limit])
    for name, frame, limit in bad:
        if frame is None:
            print("stack_frames: %s: its frame cannot be read (no `entry a1, N` at its start)" % name[:160],
                  file=sys.stderr)
        else:
            print("stack_frames: %s takes %d bytes of stack, more than %d" % (name[:160], frame, limit),
                  file=sys.stderr)
    for pattern in unmatched:
        print("stack_frames: --limit %s matches no function" % pattern, file=sys.stderr)
    return 1 if bad or unmatched or path_over else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
