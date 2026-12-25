#!/usr/bin/env python3
"""Checks the font workbench's file writer (font_file.py): every grid file in
fonts/ saved with no edits comes back byte for byte, and an edit changes only
its own lines. scripts/host_test.sh runs it. Python's standard library only.
"""
import difflib
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import font_file  # noqa: E402

FONTS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(HERE))), "fonts")


def changed_lines(old, new):
    out = []
    for line in difflib.unified_diff(old.splitlines(True), new.splitlines(True), n=0):
        if line.startswith(("---", "+++", "@@")):
            continue
        out.append(line.rstrip("\n"))
    return out


class RoundTrip(unittest.TestCase):
    def test_every_font_saves_byte_for_byte(self):
        names = font_file.font_files(FONTS)
        self.assertIn("compact/standard", names)
        for name in names:
            with self.subTest(font=name):
                text = font_file.read_text(os.path.join(FONTS, name + ".txt"))
                f = font_file.FontFile(text)
                self.assertGreater(len(f.glyphs), 0)
                self.assertEqual(f.apply(), text)
                # Every glyph and pair given back unchanged is no edit either.
                self.assertEqual(f.apply(dict(f.glyphs), dict(f.kerns)), text)


class Edits(unittest.TestCase):
    def setUp(self):
        self.text = font_file.read_text(os.path.join(FONTS, "compact", "standard.txt"))
        self.f = font_file.FontFile(self.text)

    def test_change_a_pair(self):
        new = self.f.apply(kerns={(0x54, 0x6F): -3})
        self.assertEqual(changed_lines(self.text, new), ["-kern U+0054 U+006F -2", "+kern U+0054 U+006F -3"])

    def test_drop_a_pair(self):
        new = self.f.apply(kerns={(0x54, 0x6F): None})
        self.assertEqual(changed_lines(self.text, new), ["-kern U+0054 U+006F -2"])
        self.assertNotIn((0x54, 0x6F), font_file.FontFile(new).kerns)

    def test_new_pair_sorts_among_its_left_letter(self):
        # T's pairs run T, T. Ta Tc ...: Tb goes between Ta and Tc.
        new = self.f.apply(kerns={(0x54, 0x62): -1})
        lines = new.splitlines()
        i = lines.index("kern U+0054 U+0062 -1")
        self.assertEqual(lines[i - 1], "kern U+0054 U+0061 -2")
        self.assertEqual(lines[i + 1], "kern U+0054 U+0063 -2")
        self.assertEqual(changed_lines(self.text, new), ["+kern U+0054 U+0062 -1"])

    def test_new_pair_without_its_letter_goes_in_the_first_run(self):
        # No W pairs: "WA" sorts into the first ordered run, after V's.
        new = self.f.apply(kerns={(0x57, 0x41): -1})
        lines = new.splitlines()
        i = lines.index("kern U+0057 U+0041 -1")
        self.assertTrue(lines[i - 1].startswith("kern U+0056 "), lines[i - 1])
        self.assertTrue(lines[i + 1].startswith("kern U+0059 "), lines[i + 1])

    def test_new_pair_joins_the_block_kept_for_its_character(self):
        # The hyphen's pairs and the j's sit in blocks of their own.
        new = self.f.apply(kerns={(0x2D, 0x41): -1, (0xE9, 0x6A): -2})
        lines = new.splitlines()
        i = lines.index("kern U+002D U+0041 -1")
        self.assertEqual(lines[i - 1], "kern U+002D U+0037 -2")
        self.assertEqual(lines[i + 1], "kern U+002D U+0049 -1")
        # The j's block ends with the figures: "éj" sorts after them all.
        i = lines.index("kern U+00E9 U+006A -2")
        self.assertEqual(lines[i - 1], "kern U+0039 U+006A -3")

    def test_new_pairs_in_a_font_without_any(self):
        text = font_file.read_text(os.path.join(FONTS, "classic", "standard.txt"))
        f = font_file.FontFile(text)
        new = f.apply(kerns={(0x56, 0x41): -2, (0x41, 0x56): -2})
        g = font_file.FontFile(new)
        self.assertEqual(g.kerns, {(0x41, 0x56): -2, (0x56, 0x41): -2})
        self.assertEqual(changed_lines(text, new), ["+kern U+0041 U+0056 -2", "+kern U+0056 U+0041 -2"])
        self.assertEqual(g.glyphs, f.glyphs)

    def test_glyph_edit_changes_only_its_rows(self):
        w = list(self.f.glyphs[0x57])
        w2 = [r + "." for r in w]  # one more column of paper
        new = self.f.apply(glyphs={0x57: w2})
        g = font_file.FontFile(new)
        self.assertEqual(g.glyphs[0x57], w2)
        diff = changed_lines(self.text, new)
        self.assertEqual(len(diff), 2 * len(w))
        self.assertEqual(g.kerns, self.f.kerns)
        for cp in self.f.glyphs:
            if cp != 0x57:
                self.assertEqual(g.glyphs[cp], self.f.glyphs[cp])

    def test_rules(self):
        line = self.f.metric("line")
        bad = ["#" * 3] * line  # ink in the last column
        self.assertTrue(self.f.check({0x57: bad}, {}))
        self.assertTrue(self.f.check({0x57: ["..."] * (line - 1)}, {}))
        self.assertTrue(self.f.check({}, {(0x54, 0x6F): 128}))
        self.assertTrue(self.f.check({}, {(0x54, 0x10FFFF): -1}))
        self.assertEqual(self.f.check({0x57: self.f.glyphs[0x57]}, {(0x54, 0x6F): -5, (0x54, 0x61): None}), [])


if __name__ == "__main__":
    unittest.main(verbosity=1)
