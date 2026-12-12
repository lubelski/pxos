#!/usr/bin/env python3
"""Draw the Glance draft: a small pixel font at 1.5 times Palm OS's size, a
limited set, in two weights to compare (a design probe, not a font of the
collection).

  python3 tools/fonts/glance_draft.py          # writes fonts/drafts/glance/a.txt and b.txt
  python3 tools/fonts/glance_draft.py --check  # 1 px openings B has that A lacks

Metrics (Palm's stdFont x 1.5, rounded): a 16 px line, baseline under row 13,
capitals 10, x-height 7, descender 3. Ascenders stand at the cap height, as
Compact's do; i's and j's dots rise 1 px over it (2 rows of dot, 2 of paper).

The kit, weight A: a 1 px pen both ways; 1 px of paper after every glyph; a
round corner loses its one corner pixel, the inside left square; diagonals at
1:2 with 1 px rows, or 1:1 with 2 px rows (the 45 degree stroke gets its extra
pixel), except z's, 1:1 with 1 px rows since round 2; dots 2 x 2 standing
alone, as wide as the stem over i and j; counters 3 px across at least, so B
keeps 2; no overshoot.

Round 2 (the owner's comments on the first renders, 2026-12-12) changed A
only: z's diagonal is 1 px; Q drops two pixels so its tail stands clear of
the bowl; the colon's dots sit at rows 5-6 and 9-10, centred on the figures,
as a clock's time has them; the parentheses bend by 1 px and stay within the
capitals' height, nothing below the baseline.

Round 3 (the same day), A only: M and W lose their 2 px clusters for 1 px
diagonals; X is 7 wide, crossing at one pixel; N's diagonal steps 1-3-3-1,
no 2 x 2 where it meets the stems; m's top loses the pixel over its middle
stem; l has a foot, its last row 1 px to the right; 2's diagonal is 1 px;
3 drops the tips its ends bent in; the parentheses reach 1 px over the
capitals and 1 px under the baseline.

Round 4, A only: X is 5 wide in 2-row steps, crossing on 2 rows; N is
round 2's again; / reaches 1 px over the capitals and under the baseline,
as the parentheses do, at the same angle, so a column wider.

Weight B: A with every row 1 px wider to the right (a pen 2 across, 1 down, as
Compact's Bold is its regular widened), each glyph 1 px wider, so the paper
after a glyph stays 1 px. The dots stay A's. Glyphs where widening closes what
must stay open are drawn for B (B_DRAWN).

Our own drawing: nothing traced, no other font's files opened.
"""
import argparse
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(REPO, "fonts", "drafts", "glance")

LINE, ASCENT, CAPS, XHEIGHT, DESCENT = 16, 13, 10, 7, 3
CAP_TOP = ASCENT - CAPS      # row 3
X_TOP = ASCENT - XHEIGHT     # row 6
DOT_TOP = X_TOP - 4          # row 2: i's dot, 2 rows, then 2 of paper

# Each glyph: (its first row in the line, its rows), ink only, with no paper
# after it; the generator adds that.
C, X, D = CAP_TOP, X_TOP, DOT_TOP


def g(top, *rows):
    w = len(rows[0])
    assert all(len(r) == w for r in rows), rows
    return (top, list(rows))


A = {
    " ": (0, ["..."]),
    # --- lowercase -------------------------------------------------------
    "a": g(X, "####.", "....#", "....#", ".####", "#...#", "#...#", ".####"),
    "b": g(C, "#....", "#....", "#....", "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."),
    "c": g(X, ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."),
    "d": g(C, "....#", "....#", "....#", ".####", "#...#", "#...#", "#...#", "#...#", "#...#", ".####"),
    "e": g(X, ".###.", "#...#", "#...#", "#####", "#....", "#....", ".####"),
    "f": g(C, "..##", ".#..", ".#..", "####", ".#..", ".#..", ".#..", ".#..", ".#..", ".#.."),
    "g": g(X, ".####", "#...#", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", "####."),
    "h": g(C, "#....", "#....", "#....", "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#"),
    "i": g(D, "#", "#", ".", ".", "#", "#", "#", "#", "#", "#", "#"),
    "j": g(D, "..#", "..#", "...", "...", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "##."),
    "k": g(C, "#...", "#...", "#...", "#..#", "#..#", "#.#.", "##..", "#.#.", "#..#", "#..#"),
    "l": g(C, "#.", "#.", "#.", "#.", "#.", "#.", "#.", "#.", "#.", ".#"),
    "m": g(X, "####.###.", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#"),
    "n": g(X, "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#"),
    "o": g(X, ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "p": g(X, "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.", "#....", "#....", "#...."),
    "q": g(X, ".####", "#...#", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", "....#"),
    "r": g(X, "####", "#...", "#...", "#...", "#...", "#...", "#..."),
    "s": g(X, ".####", "#....", "#....", ".###.", "....#", "....#", "####."),
    "t": g(X - 2, ".#..", ".#..", "####", ".#..", ".#..", ".#..", ".#..", ".#..", "..##"),
    "u": g(X, "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".####"),
    "v": g(X, "#...#", "#...#", "#...#", ".#.#.", ".#.#.", "..#..", "..#.."),
    "w": g(X, "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", ".###.###."),
    "x": g(X, "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"),
    "y": g(X, "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", "####."),
    "z": g(X, "######", "....#.", "...#..", "..#...", ".#....", "#.....", "######"),
    # --- capitals --------------------------------------------------------
    "A": g(C, ".####.", "#....#", "#....#", "#....#", "#....#", "######", "#....#", "#....#", "#....#", "#....#"),
    "B": g(C, "#####.", "#....#", "#....#", "#....#", "#####.", "#....#", "#....#", "#....#", "#....#", "#####."),
    "C": g(C, ".####.", "#....#", "#.....", "#.....", "#.....", "#.....", "#.....", "#.....", "#....#", ".####."),
    "D": g(C, "#####.", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#####."),
    "E": g(C, "#####", "#....", "#....", "#....", "####.", "#....", "#....", "#....", "#....", "#####"),
    "F": g(C, "#####", "#....", "#....", "#....", "####.", "#....", "#....", "#....", "#....", "#...."),
    "G": g(C, ".####.", "#....#", "#.....", "#.....", "#...##", "#....#", "#....#", "#....#", "#....#", ".####."),
    "H": g(C, "#....#", "#....#", "#....#", "#....#", "######", "#....#", "#....#", "#....#", "#....#", "#....#"),
    "I": g(C, "###", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", "###"),
    "J": g(C, "....#", "....#", "....#", "....#", "....#", "....#", "....#", "#...#", "#...#", ".###."),
    "K": g(C, "#...#", "#...#", "#..#.", "#..#.", "###..", "#.#..", "#..#.", "#..#.", "#...#", "#...#"),
    "L": g(C, "#....", "#....", "#....", "#....", "#....", "#....", "#....", "#....", "#....", "#####"),
    "M": g(C, "#.....#", "##...##", "#.#.#.#", "#..#..#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#",
           "#.....#"),
    "N": g(C, "#....#", "##...#", "##...#", "#.#..#", "#.#..#", "#..#.#", "#..#.#", "#...##", "#...##", "#....#"),
    "O": g(C, ".####.", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", ".####."),
    "P": g(C, "#####.", "#....#", "#....#", "#....#", "#....#", "#####.", "#.....", "#.....", "#.....", "#....."),
    "Q": g(C, ".####.", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#..#.#", "#...#.", ".###.#"),
    "R": g(C, "#####.", "#....#", "#....#", "#....#", "#....#", "#####.", "#...#.", "#...#.", "#....#", "#....#"),
    "S": g(C, ".#####", "#.....", "#.....", "#.....", ".####.", ".....#", ".....#", ".....#", ".....#", "#####."),
    "T": g(C, "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."),
    "U": g(C, "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", ".####."),
    "V": g(C, "#.....#", "#.....#", "#.....#", "#.....#", ".#...#.", ".#...#.", "..#.#..", "..#.#..", "...#...",
           "...#..."),
    "W": g(C, "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#..#..#", "#.#.#.#", "##...##",
           "#.....#"),
    "X": g(C, "#...#", "#...#", ".#.#.", ".#.#.", "..#..", "..#..", ".#.#.", ".#.#.", "#...#", "#...#"),
    "Y": g(C, "#.....#", "#.....#", ".#...#.", ".#...#.", "..#.#..", "..###..", "...#...", "...#...", "...#...",
           "...#..."),
    "Z": g(C, "######", "....#.", "....#.", "...#..", "...#..", "..#...", "..#...", ".#....", ".#....", "######"),
    # --- figures, all one width -----------------------------------------
    "0": g(C, ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."),
    "1": g(C, ".##..", "#.#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "#####"),
    "2": g(C, ".###.", "#...#", "....#", "....#", "...#.", "..#..", ".#...", "#....", "#....", "#####"),
    "3": g(C, ".###.", "....#", "....#", "....#", "..##.", "....#", "....#", "....#", "....#", ".###."),
    "4": g(C, "...#.", "...#.", "..##.", "..##.", ".#.#.", ".#.#.", "#..#.", "#####", "...#.", "...#."),
    "5": g(C, "#####", "#....", "#....", "####.", "....#", "....#", "....#", "....#", "#...#", ".###."),
    "6": g(C, ".###.", "#...#", "#....", "#....", "####.", "#...#", "#...#", "#...#", "#...#", ".###."),
    "7": g(C, "#####", "....#", "....#", "...#.", "...#.", "..#..", "..#..", "..#..", "..#..", "..#.."),
    "8": g(C, ".###.", "#...#", "#...#", "#...#", ".###.", "#...#", "#...#", "#...#", "#...#", ".###."),
    "9": g(C, ".###.", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", "#...#", ".###."),
    # --- marks -----------------------------------------------------------
    ".": g(ASCENT - 2, "##", "##"),
    ",": g(ASCENT - 2, "##", "##", "#."),
    ":": g(C + 2, "##", "##", "..", "..", "##", "##"),
    "'": g(C, "#", "#", "#"),
    "-": g(X + 3, "###"),
    "/": g(C - 1, ".....#", ".....#", "....#.", "....#.", "...#..", "...#..", "..#...", "..#...", ".#....", ".#....",
           "#.....", "#....."),
    "&": g(C, ".##...", "#..#..", "#..#..", "#.#...", ".#....", "#.#..#", "#..#.#", "#...#.", "#...#.", ".###.#"),
    "(": g(C - 1, ".#.", *["#.."] * 10, ".#."),
    ")": g(C - 1, ".#.", *["..#"] * 10, ".#."),
    # The empty box a missing character draws as: cap height, n's width.
    "�": g(C, "#####", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#####"),
}

# B's own drawings, where widening A's rows would close an opening. Same
# form as A; the generator adds the paper after.
B_DRAWN = {
    # Dots and the comma keep A's 2 px, which is B's stem.
    ".": A["."],
    ",": A[","],
    ":": g(X, "##", "##", "..", "..", "..", "##", "##"),
    "i": g(D, "##", "##", "..", "..", "##", "##", "##", "##", "##", "##", "##"),
    "j": g(D, "..##", "..##", "....", "....", "..##", "..##", "..##", "..##", "..##", "..##", "..##", "..##", "..##",
           "###."),
    # Diagonal letters grow outward from their middle, so the wedge keeps
    # its opening.
    "v": g(X, "##...##", "##...##", "##...##", ".##.##.", ".##.##.", "..###..", "..###.."),
    "V": g(C, "##.....##", "##.....##", "##.....##", "##.....##", ".##...##.", ".##...##.", "..##.##..", "..##.##..",
           "...###...", "...###..."),
    "x": g(X, "##...##", "##...##", ".##.##.", "..###..", ".##.##.", "##...##", "##...##"),
    "X": g(C, "##....##", "##....##", ".##..##.", ".##..##.", "..####..", "..####..", ".##..##.", ".##..##.",
           "##....##", "##....##"),
    "Y": g(C, "##.....##", "##.....##", ".##...##.", ".##...##.", "..##.##..", "..#####..", "...###...", "...###...",
           "...###...", "...###..."),
    "M": g(C, "##.....##", "###...###", "####.####", "##.###.##", "##..#..##", "##.....##", "##.....##", "##.....##",
           "##.....##", "##.....##"),
    "W": (C, list(reversed(["##.....##", "###...###", "####.####", "##.###.##", "##..#..##", "##.....##", "##.....##",
                          "##.....##", "##.....##", "##.....##"]))),
    "N": g(C, "##....##", "###...##", "###...##", "##.#..##", "##.#..##", "##..#.##", "##..#.##", "##...###",
           "##...###", "##....##"),
    "&": g(C, ".####...", "##..##..", "##..##..", "##.##...", ".###....", "##.##.##", "##..####", "##...##.", "##...##.",
           ".####.##"),
    "4": g(C, "...##.", "...##.", "..###.", "..###.", ".##.#.", ".##.#.", "##..#.", "######", "...##.", "...##."),
}


# Rounds 2 and 3 (the owner's comments on A, 2026-12-12) redrew A's z, Q,
# colon and parentheses, then m, l, 2, 3 and the parentheses again, then /; B keeps its earlier drawings, A's old
# ones widened as before.
B_FROM_EARLIER_ROUNDS = {
    "/": g(C, "....#", "....#", "...#.", "...#.", "..#..", "..#..", ".#...", ".#...", "#....", "#...."),
    "2": g(C, ".###.", "#...#", "....#", "....#", "...##", "..##.", ".##..", "##...", "#....", "#####"),
    "3": g(C, ".###.", "#...#", "....#", "....#", "..##.", "....#", "....#", "....#", "#...#", ".###."),
    "m": g(X, "########.", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#"),
    "l": g(C, "#", "#", "#", "#", "#", "#", "#", "#", "#", "#"),
    "z": g(X, "######", "....##", "...##.", "..##..", ".##...", "##....", "######"),
    "Q": g(C, ".####.", "#....#", "#....#", "#....#", "#....#", "#....#", "#....#", "#..#.#", "#...##", ".#####"),
    "(": g(C, "..#", ".#.", "#..", "#..", "#..", "#..", "#..", "#..", "#..", "#..", "#..", ".#.", "..#"),
    ")": g(C, "#..", ".#.", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "..#", ".#.", "#.."),
}


def full(top, rows, width):
    out = ["." * width for _ in range(LINE)]
    for k, r in enumerate(rows):
        out[top + k] = r + "." * (width - len(r))
    return out


def widen(rows):
    """Each row 1 px wider to the right."""
    out = []
    for r in rows:
        n = len(r) + 1
        s = ["."] * n
        for x, c in enumerate(r):
            if c == "#":
                s[x] = s[x + 1] = "#"
        out.append("".join(s))
    return out


def glyphs(weight):
    out = {}
    for ch, (top, rows) in A.items():
        if weight == "b":
            if ch in B_DRAWN:
                top, rows = B_DRAWN[ch]
            elif ch in B_FROM_EARLIER_ROUNDS:
                top, rows = B_FROM_EARLIER_ROUNDS[ch]
                rows = widen(rows)
            else:
                rows = widen(rows)
        width = len(rows[0]) + 1
        out[ord(ch)] = full(top, rows, width)
    return out


HEADER = """\
# {name}, the Glance draft: a small font for text meant to be glanced at, not
# read outright (Datebook's week bars first). Palm's stdFont x 1.5, a limited
# set: a-z, A-Z, 0-9, space and . , : ' - / & ( ). A design probe; not a font
# of the collection, never the System font.
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
# Written by tools/fonts/glance_draft.py ({pen}).
#
# Each glyph is "glyph U+XXXX" and then 16 rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row 13. A row's
# width is the glyph's advance, its blank column on the right included.

font: {name}
line: {line}
ascent: {ascent}
caps: {caps}
xheight: {xh}
descent: {desc}
fallback: U+FFFD
"""


def write(weight):
    name = {"a": "Glance A", "b": "Glance B"}[weight]
    pen = {"a": "weight A, a 1 px pen", "b": "weight B, A widened to 2 px verticals"}[weight]
    text = HEADER.format(name=name, pen=pen, line=LINE, ascent=ASCENT, caps=CAPS, xh=XHEIGHT, desc=DESCENT)
    for cp, rows in sorted(glyphs(weight).items()):
        shown = chr(cp) if 0x20 < cp < 0x7F else ""
        text += "\nglyph U+%04X %s\n" % (cp, shown)
        text = text.replace(" \n", "\n")
        text += "\n".join(rows) + "\n"
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, weight + ".txt")
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    return path


def openings(rows):
    """(x, y) of paper 1 px wide between ink on both sides in a row."""
    out = set()
    for y, r in enumerate(rows):
        for x in range(1, len(r) - 1):
            if r[x] == "." and r[x - 1] == "#" and r[x + 1] == "#":
                out.add(y)
    return out


def check():
    a, b = glyphs("a"), glyphs("b")
    for cp in sorted(a):
        na, nb = openings(a[cp]), openings(b[cp])
        if nb - na:
            print("%s: B has 1 px openings in rows %s (A in %s)" % (chr(cp), sorted(nb - na), sorted(na) or "none"))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    if args.check:
        check()
        return 0
    for w in ("a", "b"):
        print("wrote", os.path.relpath(write(w), REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main())
