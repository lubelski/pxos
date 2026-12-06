#!/usr/bin/env python3
"""Offline tests for stack_frames.py. Run: python3 scripts/test_stack_frames.py

They build a small ELF32 file of Xtensa code with the instructions the
script reads, so they need no toolchain."""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stack_frames as s  # noqa: E402

BASE = 0x42000000


def b24(w):
    return bytes([w & 0xFF, (w >> 8) & 0xFF, (w >> 16) & 0xFF])


def entry(frame):
    return b24(0x136 | (frame // 8) << 12)


def call8(pc, target):
    return b24(0x25 | (((target - ((pc & ~3) + 4)) >> 2) & 0x3FFFF) << 6)


def l32r(pc, t, literal):
    imm = (((literal - ((pc + 3) & ~3)) >> 2) + 0x10000) & 0xFFFF
    return b24(0x1 | t << 4 | imm << 8)


def callx8(reg):
    return b24(0xE0 | reg << 8)


MOVSP_A1_A8 = b24(0x001010 | 8 << 8)
RETW_N = bytes([0x1D, 0xF0])
NOP_N = bytes([0x3D, 0xF0])


def build_elf(code, functions):
    """An ELF32 file with one executable section, `code` at BASE, and a
    FUNC symbol for each (name, offset, size)."""
    strtab = b"\0"
    syms = [b"\0" * 16]
    for name, off, size in functions:
        syms.append(struct.pack("<IIIBBH", len(strtab), BASE + off, size, 0x12, 0, 1))
        strtab += name.encode() + b"\0"
    symtab = b"".join(syms)
    shstr = b"\0.flash.text\0.symtab\0.strtab\0.shstrtab\0"
    body = code + symtab + strtab + shstr
    off_code = 52
    off_sym = off_code + len(code)
    off_str = off_sym + len(symtab)
    off_shstr = off_str + len(strtab)
    shoff = off_code + len(body)
    shdrs = [
        struct.pack("<IIIIIIIIII", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        struct.pack("<IIIIIIIIII", 1, 1, 0x6, BASE, off_code, len(code), 0, 0, 4, 0),
        struct.pack("<IIIIIIIIII", 13, 2, 0, 0, off_sym, len(symtab), 3, 1, 4, 16),
        struct.pack("<IIIIIIIIII", 21, 3, 0, 0, off_str, len(strtab), 0, 0, 1, 0),
        struct.pack("<IIIIIIIIII", 29, 3, 0, 0, off_shstr, len(shstr), 0, 0, 1, 0),
    ]
    header = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack(
        "<HHIIIIIHHHHHH", 2, 94, 1, BASE, 0, shoff, 0, 52, 0, 0, 40, len(shdrs), 4)
    return header + body + b"".join(shdrs)


def sample():
    """Functions at fixed offsets: a literal, then code."""
    code = bytearray(b"\0" * 0x100)
    lit = 0x0  # literal: the address of `leafx`
    places = {}

    def put(off, data):
        code[off:off + len(data)] = data

    # loop(): entry 0x450, call8 reader, l32r a8 <- &leafx, callx8 a8, callx8 a9 (unknown)
    f = 0x10
    places["loop()"] = (f, 0x20)
    put(f, entry(0x450))
    put(f + 3, call8(BASE + f + 3, BASE + 0x40))
    put(f + 6, l32r(BASE + f + 6, 8, BASE + lit))
    put(f + 9, callx8(8))
    put(f + 12, callx8(9))
    put(f + 15, RETW_N)
    # ui::App::readerList(): entry 0x1f0, calls book::dynamic
    places["ui::App::readerList()"] = (0x40, 0x10)
    put(0x40, entry(0x1F0))
    put(0x43, call8(BASE + 0x43, BASE + 0x60))
    put(0x46, RETW_N)
    # book::dynamic(): entry 0x14a0
    places["book::dynamic()"] = (0x60, 0x10)
    put(0x60, entry(0x14A0))
    put(0x63, RETW_N)
    # leafx: entry 32
    places["leafx"] = (0x80, 0x8)
    put(0x80, entry(32))
    put(0x83, RETW_N)
    put(lit, struct.pack("<I", BASE + 0x80))
    # book::huge(): its frame grows after entry
    places["book::huge()"] = (0xA0, 0x10)
    put(0xA0, entry(32))
    put(0xA3, NOP_N)
    put(0xA5, MOVSP_A1_A8)
    put(0xA8, RETW_N)
    # book::vector(): an assembly routine, no entry
    places["book::vector()"] = (0xC0, 0x8)
    put(0xC0, NOP_N)
    put(0xC2, RETW_N)
    funcs = [(n, o, z) for n, (o, z) in places.items()]
    return build_elf(bytes(code), funcs)


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.elf = s.Elf(sample())
        cls.table = {a: (ns[0], s.frame_at(cls.elf, a), size) for a, (size, ns) in cls.elf.functions.items()}
        cls.by_name = {v[0]: v for v in cls.table.values()}

    def test_frames(self):
        f = {n: v[1] for n, v in self.by_name.items()}
        self.assertEqual(f["loop()"], 0x450)
        self.assertEqual(f["ui::App::readerList()"], 496)
        self.assertEqual(f["book::dynamic()"], 5280)
        self.assertEqual(f["leafx"], 32)
        # Unreadable: a frame that grows after entry, and no entry at all.
        self.assertIsNone(f["book::huge()"])
        self.assertIsNone(f["book::vector()"])

    def test_over(self):
        bad, unmatched = s.over(self.table, [(1024, r"book::"), (1024, r"ui::App::reader")])
        # Over its limit, and the two that cannot be read: none passes unseen.
        self.assertEqual(sorted(b[0] for b in bad), ["book::dynamic()", "book::huge()", "book::vector()"])
        self.assertEqual(unmatched, [])
        bad, unmatched = s.over(self.table, [(1024, r"ui::App::reader")])
        self.assertEqual((bad, unmatched), ([], []))
        # A pattern that matches nothing fails; patterns match from the start.
        bad, unmatched = s.over(self.table, [(100, r"dynamic")])
        self.assertEqual((bad, unmatched), ([], ["dynamic"]))

    def test_calls_and_path(self):
        loop = BASE + 0x10
        targets, unknown = s.calls(self.elf, loop, 0x20)
        self.assertEqual(targets, {BASE + 0x40, BASE + 0x80})  # direct, and through the literal
        self.assertTrue(unknown)  # callx8 a9: not followed
        total, chain, unknown = s.deepest(self.elf, self.table, loop)
        self.assertEqual(total, 0x450 + 0x1F0 + 0x14A0)
        self.assertEqual([self.table[a][0] for a in chain], ["loop()", "ui::App::readerList()", "book::dynamic()"])
        self.assertTrue(unknown)

    def test_path_limit(self):
        import contextlib
        import io
        import tempfile
        with tempfile.NamedTemporaryFile(suffix=".elf", delete=False) as f:
            f.write(sample())
        try:
            total = 0x450 + 0x1F0 + 0x14A0
            quiet = io.StringIO()
            with contextlib.redirect_stdout(quiet), contextlib.redirect_stderr(quiet):
                self.assertEqual(s.main(["no-objdump", f.name, "--path", "loop", "--path-limit", str(total)]), 0)
                self.assertEqual(s.main(["no-objdump", f.name, "--path", "loop", "--path-limit", str(total - 1)]), 1)
                self.assertEqual(s.main(["no-objdump", f.name, "--path-limit", "100"]), 1)
                self.assertEqual(s.main(["no-objdump", f.name, "--path", "nothing", "--path-limit", "100"]), 1)
        finally:
            os.unlink(f.name)


if __name__ == "__main__":
    unittest.main()
