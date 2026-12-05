#!/usr/bin/env python3
"""Offline tests for stack_frames.py. Run: python3 scripts/test_stack_frames.py"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stack_frames as s  # noqa: E402

# objdump -d -C --no-show-raw-insn, as the Xtensa toolchain prints it.
SAMPLE = """
Disassembly of section .flash.text:

42014acc <book::(anonymous namespace)::dynamic(book::(anonymous namespace)::Reader&)>:
42014acc:\tentry\ta1, 0x14a0
42014acf:\tmovi.n\ta8, 0

42014cbc <book::inflate(unsigned char const*, unsigned int, unsigned char*, unsigned int, unsigned int&)>:
42014cbc:\tentry\ta1, 416
42014cc0:\tentry\ta1, 9999

42019fe4 <loop()>:
42019fe4:\tentry\ta1, 0x450

42058070 <ui::App::readerList()>:
42058070:\tentry\ta1, 0x1f0

42070000 <leaf>:
42070000:\tmovi.n\ta2, 1
42070002:\tentry\ta1, 0x1d08
"""


class Tests(unittest.TestCase):
    def test_frames(self):
        f = s.frames(SAMPLE)
        self.assertEqual(f["loop()"], 1104)
        self.assertEqual(f["ui::App::readerList()"], 496)
        # objdump's hex from 256 up.
        self.assertEqual(f["book::(anonymous namespace)::dynamic(book::(anonymous namespace)::Reader&)"], 5280)
        # Only a function's first instruction: a later entry is data.
        self.assertEqual(f["book::inflate(unsigned char const*, unsigned int, unsigned char*, unsigned int, unsigned int&)"], 416)
        self.assertNotIn("leaf", f)
        self.assertEqual(len(f), 4)

    def test_over(self):
        f = s.frames(SAMPLE)
        bad = s.over(f, [(1024, r"book::"), (1024, r"ui::App::reader")])
        self.assertEqual([b[1] for b in bad], [5280])
        self.assertEqual(s.over(f, [(6000, r"book::")]), [])
        # Patterns match from the start of the name.
        self.assertEqual(s.over(f, [(100, r"inflate")]), [])


if __name__ == "__main__":
    unittest.main()
