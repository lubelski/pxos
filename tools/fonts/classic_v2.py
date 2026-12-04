#!/usr/bin/env python3
"""Classic v2: the drawing of the glyphs the basic set lacked, the accent kit,
and the Bold, written into fonts/classic/standard.txt and bold.txt.

An authoring aid, as compact_v2.py is for Compact: the grids in
fonts/classic/ are the source. It never changes a glyph already in
standard.txt, so a glyph edited there by hand keeps the edit; it adds the ones
that are missing (the hand drawings below, then the accented letters, built
from a base and an accent of the kit). Bold is built from Standard for every
glyph bold.txt lacks (all of them while bold.txt is not Classic v2's), then
the hand drawings in bold_drawings() replace what the build would give.
`--redraw U+00E9,¤` rebuilds those glyphs (ones this tool draws) in both files.

The kit (docs/fonts.md, Classic): a 33 px line, baseline under row 27,
capitals 21 (rows 6-26), x-height 15 (rows 12-26), descent 6. Stems 3 px,
bars 3 rows, 3 px after every glyph. Round corners take the o's chamfer
(outer steps of 3, 2 and 1 px, one inner pixel); diagonals at 1:2 with 3 px
rows or 1:1 with 4 px rows; dots 4 x 4 with their corners cut. No overshoot.

Accents are 4 rows tall with 2 rows of paper under them, as i's dot is: over
a capital in rows 0-3, over a small letter in rows 6-9 (where i's dot is),
centered on the letter's ink. The ring is an 8 x 9 o over a small letter; on
a capital its lower half is the A's own top. The cedilla is a stem turning
left at 1:1 with 4 px rows, under the letter's middle.

Bold: the regular with every row's ink 2 px wider to the right, so stems are
5 px, bars stay 3 rows and every glyph is 2 px wider; where that would close
an opening to 1 px the stroke widens away from it (embolden_open), or the
glyph is drawn by hand (bold_drawings).

Usage: python3 tools/fonts/classic_v2.py [--redraw chars] [--check]
then ./scripts/generate_fonts.sh.

This project's own drawing, under its MIT License (LICENSE). Nothing here is
traced from or derived from any other font's glyphs.
"""
import argparse
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STANDARD = os.path.join(ROOT, "fonts", "classic", "standard.txt")
BOLD_FILE = os.path.join(ROOT, "fonts", "classic", "bold.txt")
MARK = "# Classic v2:"

LINE, ASCENT, CAPS, XH, DESCENT = 33, 27, 21, 15, 6
CAP, X, BASE = ASCENT - CAPS, ASCENT - XH, ASCENT  # rows 6, 12, 27
SPACE_AFTER = 3
BOLD_GROW = 2

# Every character the collection's fonts hold, in code order.
CHARSET = (list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) +
           [0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026,
            0x2039, 0x203A, 0x20AC, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212,
            0x25B2, 0x25B6, 0x25BC, 0x25C0, 0xFFFD])


def header(style):
    return f"""# {style}, the Classic family: one of the system's pixel fonts (docs/fonts.md).
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
#
# Each glyph is "glyph U+XXXX" and then 33 rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row 27 (the
# 27th row). A row's width is the glyph's advance, its blank columns on
# the right included. Edit a glyph here, then run scripts/generate_fonts.sh.
{MARK} round 2's drawing. tools/fonts/classic_v2.py drew the glyphs the
# basic set lacked, the accented letters and the Bold; it never overwrites a
# glyph here.

font: {style}
line: {LINE}
ascent: {ASCENT}
caps: {CAPS}
xheight: {XH}
descent: {DESCENT}
fallback: U+FFFD
"""


# ---------- grids ----------
# A glyph here is its 33 rows without the spacing after it ("ink part"): every
# row the same width, left side bearing included.

def blank(w):
    return ["." * w for _ in range(LINE)]


def g(top, block):
    """A drawing: `top` is the line row its first row sits on."""
    rows = block.strip().split()
    w = max(len(r) for r in rows)
    out = blank(w)
    for i, r in enumerate(rows):
        out[top + i] = r.ljust(w, ".")
    return out


def width(gl):
    return len(gl[0])


def ink_cols(gl):
    cols = [x for x in range(width(gl)) if any(r[x] == "#" for r in gl)]
    return (cols[0], cols[-1]) if cols else (0, -1)


def ink_rows(gl):
    rows = [y for y, r in enumerate(gl) if "#" in r]
    return (rows[0], rows[-1]) if rows else (0, -1)


def mirror(gl):
    """Flipped left to right, its ink starting at column 0."""
    a, b = ink_cols(gl)
    return [r[a:b + 1][::-1] for r in gl]


def flip(gl):
    """Flipped top to bottom in place: the same rows of the line."""
    t, u = ink_rows(gl)
    out = list(gl)
    out[t:u + 1] = gl[t:u + 1][::-1]
    return out


def rot180(gl, top):
    a, b = ink_cols(gl)
    t, u = ink_rows(gl)
    rows = [r[a:b + 1][::-1] for r in gl[t:u + 1]][::-1]
    out = blank(b - a + 1)
    for i, r in enumerate(rows):
        out[top + i] = r
    return out


def transpose_at(gl, top):
    """The ink turned a quarter (rows become columns), its first row at `top`."""
    a, b = ink_cols(gl)
    t, u = ink_rows(gl)
    rows = ["".join(gl[y][x] for y in range(t, u + 1)) for x in range(a, b + 1)]
    out = blank(len(rows[0]))
    for i, r in enumerate(rows):
        out[top + i] = r
    return out


def shift(gl, dy):
    out = blank(width(gl))
    for y, r in enumerate(gl):
        if "#" in r:
            out[y + dy] = r
    return out


def overlay(base, part, x, y):
    """`part`'s ink (rows of '#'/'.') put on `base` at column x, row y; base grows to fit."""
    w = max(width(base), x + max(len(r) for r in part))
    out = [r.ljust(w, ".") for r in base]
    for i, r in enumerate(part):
        row = list(out[y + i])
        for j, c in enumerate(r):
            if c == "#":
                row[x + j] = "#"
        out[y + i] = "".join(row)
    return out


def pad_left(gl, n):
    return ["." * n + r for r in gl]


def beside(a, b, gap):
    return [ra + "." * gap + rb for ra, rb in zip(a, b)]


DOT = [".##.", "####", "####", ".##."]
BOLD_DOT = [".####.", "######", "######", ".####."]


def stretch(gl, col, n):
    """Column `col` repeated n more times: bars grow, stems and corners keep."""
    return [r[:col + 1] + r[col] * n + r[col + 1:] for r in gl]


def side_width(gl, y):
    """The width of the ink run that starts row y."""
    r = gl[y]
    a = r.index("#")
    b = a
    while b + 1 < len(r) and r[b + 1] == "#":
        b += 1
    return b - a + 1


def fraction(num, den, pen):
    """Numerator in rows 6-20, denominator in rows 12-26, between them a 1:2
    slash with `pen` px rows, 2 px clear of each."""
    nw, dw = len(num[0]), len(den[0])
    x0 = nw + 9                 # the slash's left at row 6; at row 20 it is nw + 2
    dx = x0 + pen - 1           # 2 px right of the slash's right at row 12
    gl = blank(dx + dw)
    gl = overlay(gl, num, 0, CAP)
    gl = overlay(gl, den, dx, X)
    for r in range(CAP, BASE):
        gl = overlay(gl, ["#" * pen], x0 - (r - CAP) // 2, r)
    return gl


# Superscript figures: 9 x 15, rows 6-20, the regular pen.
SUP = {
    "1": "...###...\n..####...\n.#####...\n######...\n...###...\n...###...\n...###...\n...###..."
         "\n...###...\n...###...\n...###...\n...###...\n#########\n#########\n#########",
    "2": ".#######.\n#########\n#########\n###...###\n......###\n......###\n.....####\n....####."
         "\n...####..\n..####...\n.####....\n####.....\n#########\n#########\n#########",
    "3": "########.\n#########\n#########\n......###\n......###\n......###\n..#######\n..#######"
         "\n..#######\n......###\n......###\n......###\n#########\n#########\n########.",
    "4": "###...###\n###...###\n###...###\n###...###\n###...###\n###...###\n#########\n#########"
         "\n#########\n......###\n......###\n......###\n......###\n......###\n......###",
}


FRACTIONS = {"¼": ("1", "4"), "½": ("1", "2"), "¾": ("3", "4")}


def slashed(ring, top, bottom, pen=3):
    """A 1:2 slash with `pen` px rows across a ring's counter, rows top to
    bottom, through the counter's middle."""
    mid = (top + bottom) // 2
    r = ring[mid]
    a = r.index(".", r.index("#"))
    b = r.index("#", a) - 1
    cx = (a + b + 1) // 2 - pen // 2
    out = list(ring)
    for y in range(top, bottom + 1):
        out = overlay(out, ["#" * pen], cx - (y - mid) // 2, y)
    return out


def circled(O, inner):
    """A ring made of O, stretched to hold `inner` (rows 11-21) with 2 px of
    paper each side, its sides as thick as O's."""
    side = side_width(O, 16)
    iw = len(inner[0])
    w = side + 2 + iw + 2 + side
    a, b = ink_cols(O)
    ring = [r[a:b + 1] for r in O]
    ring = stretch(ring, (b - a + 1) // 2, w - (b - a + 1))
    return overlay(ring, inner, side + 2, 11)


CIRCLED_C = """
..###########
.############
#############
###..........
###..........
###..........
###..........
###..........
#############
.############
..###########""".split()
CIRCLED_R = """
##########...
###########..
############.
###......###.
###......###.
############.
###########..
##########...
###....####..
###.....####.
###......####""".split()


# ---------- the new drawings (Standard) ----------

def drawings(S):
    """S: the Standard glyphs so far, by code point. Returns new ones by code point."""
    D = {}

    def put(ch, gl):
        D[ord(ch) if isinstance(ch, str) else ch] = gl

    # < and >: 1:1 with 4 px rows, centred on the math axis (row 18, as + and =).
    put("<", g(12, """
......####
.....####.
....####..
...####...
..####....
.####.....
####......
.####.....
..####....
...####...
....####..
.....####.
......####
"""))
    put(">", mirror(D[ord("<")]))
    # Brackets and braces span the parentheses' rows, 5 to 31.
    put("[", g(5, "######\n" * 3 + "###...\n" * 21 + "######\n" * 3))
    put("]", mirror(D[ord("[")]))
    put("\\", mirror(S[ord("/")]))
    put("^", g(CAP, """
...####...
...####...
..######..
..######..
.###..###.
.###..###.
###....###
###....###
"""))
    put("_", g(29, "#############\n" * 3))
    put("{", g(5, """
.....####
....#####
...######
..####...
..###....
..###....
..###....
..###....
..###....
..###....
..###....
.####....
####.....
####.....
####.....
.####....
..###....
..###....
..###....
..###....
..###....
..###....
..###....
..####...
...######
....#####
.....####
"""))
    put("}", mirror(D[ord("{")]))
    put("|", g(5, "###\n" * 27))
    put("~", g(16, "\n".join(ACCENTS["tilde"])))
    put(0xA0, blank(width(S[0x20])))
    put("¡", rot180(S[ord("!")], X))
    c = S[ord("c")]
    cx = ink_cols(c)[0] + (ink_cols(c)[1] - ink_cols(c)[0] + 1) // 2 - 1
    cent = overlay(c, ["###"] * 3, cx, X - 3)
    cent = overlay(cent, ["###"] * 3, cx, BASE)
    put("¢", cent)
    put("£", g(CAP, """
......####...
.....######..
....########.
...####..####
...###....###
...###.......
...###.......
...###.......
...###.......
#########....
#########....
#########....
...###.......
...###.......
...###.......
...###.......
...###.......
...###.......
#############
#############
#############
"""))
    put("¤", g(12, """
####.....####
.####...####.
..#########..
..#########..
..#########..
..###...###..
..###...###..
..###...###..
..#########..
..#########..
..#########..
.####...####.
####.....####
"""))
    Y = S[ord("Y")]
    yen = overlay(Y, ["." + "#" * (ink_cols(Y)[1] - 1)] * 3, 0, 17)
    yen = overlay(yen, ["." + "#" * (ink_cols(Y)[1] - 1)] * 3, 0, 22)
    put("¥", yen)
    put("¦", g(5, "###\n" * 11 + "...\n" * 5 + "###\n" * 11))
    put("§", g(CAP, """
...##########
..###########
.############
####.........
###..........
####.........
.###########.
#############
#############
###.......###
###.......###
###.......###
#############
#############
.###########.
.........####
..........###
.........####
############.
###########..
##########...
"""))
    put("¨", g(CAP, "\n".join(ACCENTS["dieresis"])))
    put("`", g(CAP, "\n".join(ACCENTS["grave"])))
    put("´", g(CAP, "\n".join(ACCENTS["acute"])))
    # © and ®: an O stretched to a ring, then 2 px of paper, then a C or an R
    # 11 rows tall (rows 11-21).
    put("©", circled(S[ord("O")], CIRCLED_C))
    put("®", circled(S[ord("O")], CIRCLED_R))
    small_o = ".#######.\n#########\n#########\n###...###\n###...###\n###...###\n#########\n#########\n.#######."
    put("º", g(CAP, small_o + "\n.........\n.........\n#########\n#########\n#########"))
    small_a = ".########\n#########\n#########\n###...###\n###...###\n###...###\n#########\n#########\n.########"
    put("ª", g(CAP, small_a + "\n.........\n.........\n#########\n#########\n#########"))
    single_l = g(15, """
...####
..####.
.####..
####...
####...
.####..
..####.
...####
""")
    put(0x2039, single_l)
    put(0x203A, mirror(single_l))
    put("«", beside(single_l, single_l, 0))
    put("»", beside(mirror(single_l), mirror(single_l), 0))
    put("¬", g(16, "#############\n" * 3 + "..........###\n" * 3))
    put(0xAD, S[ord("-")])
    put("¯", g(CAP, "##########\n" * 3))
    put("°", g(CAP, small_o))
    put("±", g(8, """
.....###.....
.....###.....
.....###.....
.....###.....
.....###.....
#############
#############
#############
.....###.....
.....###.....
.....###.....
.....###.....
.....###.....
.............
.............
.............
#############
#############
#############
"""))
    sup = SUP
    put("¹", g(CAP, sup["1"]))
    put("²", g(CAP, sup["2"]))
    put("³", g(CAP, sup["3"]))

    for ch, (n, d_) in FRACTIONS.items():
        put(ch, fraction(sup[n].split(), sup[d_].split(), 3))
    u = S[ord("u")]
    mu = [r for r in u]
    uw = width(u)
    for y in range(BASE - 3, BASE):
        row = list(u[y])
        a = row.index("#")
        for x in range(0, a):
            row[x] = "#"
        mu[y] = "".join(row)
    for y in range(BASE, LINE):
        mu[y] = "###".ljust(uw, ".")
    put("µ", mu)
    put("¶", g(CAP, """
...############
..#############
.##############
#########...###
#########...###
#########...###
#########...###
#########...###
.########...###
..#######...###
...######...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
......###...###
"""))
    put("·", g(17, "\n".join(DOT)))
    put("¸", g(BASE, "\n".join(ACCENTS["cedilla"])))
    put("¿", rot180(S[ord("?")], X))
    A, E = S[ord("A")], S[ord("E")]
    ae = [r[:9] for r in A]
    ae = overlay(ae, [r[:ink_cols(E)[1] + 1] for r in E], 9, 0)
    ae = overlay(ae, ["###"] * 21, 9, CAP)
    put("Æ", ae)
    D_ = S[ord("D")]
    eth = pad_left(D_, 3)
    eth = overlay(eth, ["#########"] * 3, 0, 15)
    put("Ð", eth)
    put("×", g(14, """
####....####
.####..####.
..########..
...######...
....####....
...######...
..########..
.####..####.
####....####
"""))
    # Ø and ø: a 1:2 slash with 3 px rows inside the ring, from bar to bar.
    put("Ø", slashed(S[ord("O")], CAP + 3, BASE - 4))
    P = S[ord("P")]
    thorn = blank(width(P))
    for y in range(CAP, BASE):
        thorn[y] = "###" + "." * (width(P) - 3)
    for y in range(CAP, CAP + 12):
        thorn = overlay(thorn, [P[y]], 0, y + 4)
    put("Þ", thorn)
    put("ß", g(CAP, """
...#######...
..#########..
.###########.
####.....####
###.......###
###.......###
###......####
###..#######.
###..######..
###..#######.
###......####
###.......###
###.......###
###.......###
###.......###
###.......###
###.......###
###......####
###..#######.
###..######..
###..#####...
"""))
    # æ: e set on a's stem, the top bar run solid across the join.
    a, e = S[ord("a")], S[ord("e")]
    stem = ink_cols(a)[1] - 2
    ae_l = overlay(a, e, stem, 0)
    for y in range(X, X + 3):
        r = ae_l[y]
        lo, hi = r.index("#"), r.rindex("#")
        ae_l[y] = r[:lo] + "#" * (hi - lo + 1) + r[hi + 1:]
    put("æ", ae_l)
    d = S[ord("d")]
    sa, sb = ink_cols(d)[1] - 2, ink_cols(d)[1]
    put("ð", overlay(d, ["####"] * 3, sa - 4, CAP + 1))
    div = g(17, "############\n" * 3)
    div = overlay(div, DOT, 4, 11)
    div = overlay(div, DOT, 4, 22)
    put("÷", div)
    put("ø", slashed(S[ord("o")], X + 3, BASE - 4))
    p = S[ord("p")]
    thorn_l = [r for r in p]
    for y in range(CAP, X):
        thorn_l[y] = "###".ljust(width(p), ".")
    put("þ", thorn_l)
    put(0x2013, g(17, "#############\n" * 3))
    put(0x2014, g(17, "#############################\n" * 3))
    comma = S[ord(",")]
    tail = [r for r in comma]
    rq = shift(tail, CAP - ink_rows(tail)[0])          # ’ the comma raised
    lq = rot180(tail, CAP)                              # ‘ the comma turned
    put(0x2018, lq)
    put(0x2019, rq)
    put(0x201A, comma)
    put(0x201C, beside(lq, lq, 3))
    put(0x201D, beside(rq, rq, 3))
    put(0x201E, beside(comma, comma, 3))
    put(0x2022, g(14, "..#####..\n.#######.\n#########\n#########\n#########\n#########\n#########\n.#######.\n..#####.."))
    put(0x2026, g(23, "\n".join(r + "..." + r + "..." + r for r in DOT)))
    C = S[ord("C")]
    euro = pad_left(C, 3)
    euro = overlay(euro, ["###########"] * 3, 0, 12)
    euro = overlay(euro, ["###########"] * 3, 0, 18)
    put("€", euro)
    put("™", g(CAP, """
#########...###########..
#########...############.
#########...#############
...###......###..###..###
...###......###..###..###
...###......###..###..###
...###......###..###..###
...###......###..###..###
...###......###..###..###
...###......###..###..###
...###......###..###..###
"""))
    right = g(13, """
........####...
.........####..
..........####.
...........####
###############
###############
###############
...........####
..........####.
.........####..
........####...
""")
    put(0x2192, right)
    put(0x2190, mirror(right))
    up = transpose_at(mirror(right), X)
    put(0x2191, up)
    put(0x2193, rot180(up, X))
    put(0x2212, g(17, "#############\n" * 3))
    tri_rows = []
    for w in list(range(2, 10)) + list(range(8, 1, -1)):
        tri_rows.append("#" * w)
    tri = g(X, "\n".join(tri_rows))
    put(0x25B6, tri)
    put(0x25C0, mirror(tri))
    up_t = transpose_at(D[0x25C0], 15)
    put(0x25B2, up_t)
    put(0x25BC, rot180(up_t, 15))
    return D


# ---------- the accent kit ----------

ACCENTS = {
    "grave": ["####...", ".####..", "..####.", "...####"],
    "acute": ["...####", "..####.", ".####..", "####..."],
    "circumflex": ["..######..", ".########.", "####..####", "###....###"],
    "caron": ["###....###", "####..####", ".########.", "..######.."],
    "tilde": [".#####....###", "#######...###", "###...#######", "###....#####."],
    "dieresis": [".##....##.", "####..####", "####..####", ".##....##."],
    "ring": [".######.", "########", "########", "###..###", "###..###", "###..###",
             "########", "########", ".######."],
    "cedilla": ["...###", "...###", "..####", ".####.", "####.."],
}

ACCENTED = {
    0xC0: ("A", "grave"), 0xC1: ("A", "acute"), 0xC2: ("A", "circumflex"), 0xC3: ("A", "tilde"),
    0xC4: ("A", "dieresis"), 0xC5: ("A", "ring"), 0xC7: ("C", "cedilla"),
    0xC8: ("E", "grave"), 0xC9: ("E", "acute"), 0xCA: ("E", "circumflex"), 0xCB: ("E", "dieresis"),
    0xCC: ("I", "grave"), 0xCD: ("I", "acute"), 0xCE: ("I", "circumflex"), 0xCF: ("I", "dieresis"),
    0xD1: ("N", "tilde"), 0xD2: ("O", "grave"), 0xD3: ("O", "acute"), 0xD4: ("O", "circumflex"),
    0xD5: ("O", "tilde"), 0xD6: ("O", "dieresis"), 0xD9: ("U", "grave"), 0xDA: ("U", "acute"),
    0xDB: ("U", "circumflex"), 0xDC: ("U", "dieresis"), 0xDD: ("Y", "acute"),
    0xE0: ("a", "grave"), 0xE1: ("a", "acute"), 0xE2: ("a", "circumflex"), 0xE3: ("a", "tilde"),
    0xE4: ("a", "dieresis"), 0xE5: ("a", "ring"), 0xE7: ("c", "cedilla"),
    0xE8: ("e", "grave"), 0xE9: ("e", "acute"), 0xEA: ("e", "circumflex"), 0xEB: ("e", "dieresis"),
    0xEC: ("ı", "grave"), 0xED: ("ı", "acute"), 0xEE: ("ı", "circumflex"), 0xEF: ("ı", "dieresis"),
    0xF1: ("n", "tilde"), 0xF2: ("o", "grave"), 0xF3: ("o", "acute"), 0xF4: ("o", "circumflex"),
    0xF5: ("o", "tilde"), 0xF6: ("o", "dieresis"), 0xF9: ("u", "grave"), 0xFA: ("u", "acute"),
    0xFB: ("u", "circumflex"), 0xFC: ("u", "dieresis"), 0xFD: ("y", "acute"), 0xFF: ("y", "dieresis"),
}


# Over i and I the kit's accents are narrowed to the letter (owner,
# 2026-12-03: "let's reduce the accent"), so ì í î ï take about a plain i's
# advance: acute and grave one 1:2 step of the stem's pen, the circumflex
# and caron an arch of 2 px rows, the dieresis two 2 px dots 2 px apart.
# They end on the row the kit's accents end on.
I_ACCENTS = {
    "grave": ["###.", "###.", ".###", ".###"],
    "acute": [".###", ".###", "###.", "###."],
    "circumflex": ["..##..", ".####.", "##..##"],
    "dieresis": ["##..##", "##..##", "##..##"],
}
BOLD_I_ACCENTS = {
    "grave": ["#####.", "#####.", ".#####", ".#####"],
    "acute": [".#####", ".#####", "#####.", "#####."],
    "circumflex": ["..####..", ".######.", "###..###"],
    "dieresis": ["###..###", "###..###", "###..###"],
}


def accented(S, base_ch, accent, kit=None):
    kit = kit or ACCENTS
    if base_ch in ("ı", "I") and accent in I_ACCENTS:
        kit = BOLD_I_ACCENTS if kit is BOLD_ACCENTS else I_ACCENTS
    if base_ch == "ı":  # i without its dot
        base = [r if y >= X else "." * width(S[ord("i")]) for y, r in enumerate(S[ord("i")])]
        a, b = ink_cols(base)
        base = [r[a:b + 1] for r in base]
    else:
        base = S[ord(base_ch)]
    part = kit[accent]
    pw = len(part[0])
    a, b = ink_cols(base)
    bw = b - a + 1
    if accent == "cedilla":
        stem = 3  # the stem's first column in the part
        x = a + (bw - 3) // 2 - stem
        return overlay(base, part, max(x, 0), BASE)
    capital = base_ch.isupper()
    if accent == "ring" and capital:
        # The ring's upper half; its lower half is the A's own top.
        top = part[:6]
        pw = len(top[0])
        x = a + (bw - pw) // 2
        return overlay(base, top, x, 0)
    y = 0 if capital else CAP
    y += 4 - len(part)  # a shorter part ends where the kit's 4 rows do
    if accent == "ring":
        y = 1  # over a small letter: rows 1-9, 2 rows of paper above x-height
    if pw > bw:
        # The accent is wider than the letter (i): the letter moves to its middle.
        grown = pad_left([r[a:b + 1] for r in base], (pw - bw) // 2)
        grown = [r.ljust(pw, ".") for r in grown]
        return overlay(grown, part, 0, y)
    x = a + (bw - pw + 1) // 2
    return overlay(base, part, x, y)


# ---------- Bold ----------

def embolden(gl, k=BOLD_GROW):
    """Every row's ink k px wider to the right. An opening that this narrows to
    1 px (the inner corner of a bowl, the tip of a wedge) is filled: one pixel
    is never a gap on its own."""
    w = width(gl) + k
    out = []
    for r in gl:
        r = r + "." * k
        b = "".join("#" if any(x - j >= 0 and r[x - j] == "#" for j in range(k + 1)) else "."
                    for x in range(w))
        if 1 not in openings(r):
            b = list(b)
            for x in range(1, w - 1):
                if b[x] == "." and b[x - 1] == "#" and b[x + 1] == "#":
                    b[x] = "#"
            b = "".join(b)
        out.append(b)
    return out


def embolden_stems(gl, stems, k=BOLD_GROW):
    """Bold for a glyph whose diagonal leaves a stem at a narrow angle (N, K,
    k), where widening to the right would fill the wedge between them:
    each stem (a range of columns, upright the whole way) is thickened in
    place by repeating its middle column, so what lies beside it moves over
    rather than being covered; then every other stroke widens k px to the
    right, unless it is a stem bending into a diagonal or ends in a stem."""
    mids = sorted((a + b) // 2 for a, b in stems)

    def lo(x):  # the first new column of old column x
        return x + k * sum(1 for m in mids if m < x)

    def hi(x):  # the last
        return x + k * sum(1 for m in mids if m <= x)

    def in_stem(x):
        return any(a <= x <= b for a, b in stems)

    w = hi(width(gl) - 1) + 1 + k
    out = []
    for r in gl:
        row = ["."] * w
        for a, b in runs_of(r):
            na, nb = lo(a), hi(b)
            whole = [(sa, sb) for sa, sb in stems if a <= sa and sb <= b]
            crossed = any(a <= m <= b for m in mids)
            if whole and b > max(sb for _, sb in whole) and not in_stem(b):
                nb += k  # a stroke leaving a stem to the right (N's top)
            elif not crossed:
                nb += k  # a stroke on its own
            # else a stem bending into a diagonal (W's sides): the stretch
            # has made it k px wider already
            for x in range(na, nb + 1):
                row[x] = "#"
        out.append("".join(row))
    last = max(max((x for x, c in enumerate(r) if c == "#"), default=0) for r in out)
    return [r[:last + 1] for r in out]


def mirrored_bold(gl, stems, k=BOLD_GROW):
    """Bold for a glyph that mirrors about its middle column (M, W, w): its
    left half made bold, by embolden_stems where a diagonal leaves a stem at
    a narrow angle (M) or else by embolden, then mirrored, so the two halves
    stay alike and the middle keeps its paper."""
    mid = ink_cols(gl)[1] // 2
    half = [r[:mid + 1] for r in gl]
    left = embolden_stems(half, stems, k) if stems else embolden(half, k)
    # The middle column's last copy, so a stroke on the middle is k px wider.
    cut = mid + 1 + (k if stems else 0)
    left = [r.ljust(cut + 1, ".")[:cut + 1] for r in left]
    return [r + r[:-1][::-1] for r in left]


def runs_of(r):
    runs = []
    x = 0
    w = len(r)
    while x < w:
        if r[x] == "#":
            e = x
            while e + 1 < w and r[e + 1] == "#":
                e += 1
            runs.append([x, e])
            x = e + 1
        else:
            x += 1
    return runs


def embolden_open(gl, k=BOLD_GROW):
    """Each row's runs of ink k px wider, keeping every opening 2 px or more:
    to the right where the opening after the run allows it (or the run is the
    row's last), else to the left where the opening before allows it (or it is
    the row's first, the glyph then growing to the left), else split, else as
    far as the openings allow. For glyphs whose openings the plain widening
    would close."""
    w = width(gl)
    rows = []
    grew_left = 0
    for r in gl:
        runs = runs_of(r)
        for i, run in enumerate(runs):
            after = None if i == len(runs) - 1 else runs[i + 1][0] - run[1] - 1
            before = None if i == 0 else run[0] - runs[i - 1][1] - 1
            room_r = k if after is None else max(0, min(k, after - 2))
            room_l = k if before is None else max(0, min(k, before - 2))
            if room_r >= k:
                run[1] += k
            elif room_l >= k:
                run[0] -= k
            else:
                rr = room_r
                ll = min(room_l, k - rr)
                run[1] += rr
                run[0] -= ll
            grew_left = max(grew_left, -run[0])
        rows.append(runs)
    out = []
    for runs in rows:
        row = ["."] * (w + k + grew_left)
        for a_, b_ in runs:
            for x in range(a_ + grew_left, b_ + grew_left + 1):
                row[x] = "#"
        out.append("".join(row))
    return out


def openings(r):
    """The widths of a row's paper runs between ink."""
    return [len(p) for p in r.strip(".").split("#") if p]


def narrow_openings(gl):
    """Rows where a paper run between ink is 1 px wide."""
    return [y for y, r in enumerate(gl) if 1 in openings(r)]


def closed_openings(regular, bold):
    """Rows where the bold has a 1 px opening the regular had not, or fewer openings."""
    return [y for y, (r, b) in enumerate(zip(regular, bold))
            if (1 in openings(b) and 1 not in openings(r)) or len(openings(b)) < len(openings(r))]


# Bold's accents: the regular's with each stroke 2 px wider, outward where the
# accent has an opening, so the arches and the tilde stay symmetric. The ring
# is 10 px wide, its sides 4 px, to sit on Bold's A.
BOLD_ACCENTS = {
    "grave": ["######...", ".######..", "..######.", "...######"],
    "acute": ["...######", "..######.", ".######..", "######..."],
    "circumflex": ["..##########..", ".############.", "######..######", "#####....#####"],
    "caron": ["#####....#####", "######..######", ".############.", "..##########.."],
    "tilde": [".#######...#####", "#########..#####", "#####..#########", "#####...#######."],
    "dieresis": [".####.....####.", "######...######", "######...######", ".####.....####."],
    "ring": [".########.", "##########", "##########", "####..####", "####..####", "####..####",
             "##########", "##########", ".########."],
    "cedilla": ["...#####", "...#####", "..######", ".######.", "######.."],
}


# Bold drawn by hand where widening closes an opening. Full ink parts, the
# glyph's whole advance less its 3 px of spacing.
def bold_drawings(B, S):
    H = {}

    def put(ch, gl):
        H[ord(ch) if isinstance(ch, str) else ch] = gl

    k = BOLD_ACCENTS
    put("`", g(CAP, "\n".join(k["grave"])))
    put("´", g(CAP, "\n".join(k["acute"])))
    put("¨", g(CAP, "\n".join(k["dieresis"])))
    put("~", g(16, "\n".join(k["tilde"])))
    put("¸", g(BASE, "\n".join(k["cedilla"])))
    for ch in OPEN_BOLD:
        put(ch, embolden_open(S[ord(ch)]))
    for ch, stems in STEM_BOLD.items():
        put(ch, embolden_stems(S[ord(ch)], stems))
    for ch, stems in MIRRORED_BOLD.items():
        put(ch, mirrored_bold(S[ord(ch)], stems))
    for ch in SMALL_BOLD:
        put(ch, embolden(S[ord(ch)], 1))
    for ch, (n, d_) in FRACTIONS.items():
        put(ch, fraction(embolden(SUP[n].split(), 1), embolden(SUP[d_].split(), 1), 4))
    # ß: widened as any glyph, except where a bowl's bar comes back 2 px from
    # the stem: there the bar moves 2 px right with the stem, keeping the gap.
    sz = S[ord("ß")]
    bsz = embolden(sz)
    for y, r in enumerate(sz):
        if r.startswith("###..#"):
            bsz[y] = "#####.." + r[5:]
    put("ß", bsz)
    # Ø and ø: the bold ring, the regular's slash; ø's counter 2 px wider
    # to hold it.
    put("Ø", slashed(embolden(S[ord("O")]), CAP + 3, BASE - 4))
    bo = embolden(S[ord("o")])
    put("ø", slashed(stretch(bo, width(bo) // 2 - 1, 2), X + 3, BASE - 4))
    put("©", circled(embolden(S[ord("O")]), embolden(CIRCLED_C)))
    put("®", circled(embolden(S[ord("O")]), embolden(CIRCLED_R)))
    # ¶ and @: their stems thickened where they stand, so the counters keep.
    pil = S[ord("¶")]
    put("¶", stretch(stretch(pil, 13, 2), 7, 2))
    at = S[ord("@")]
    put("@", stretch(stretch(at, 15, 2), 7, 2))
    put("™", g(CAP, """
###########...#################..
###########...##################.
###########...###################
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
....#####.....#####..#####..#####
"""))
    put("*", g(5, """
.....#####.....
##...#####...##
####.#####.####
..###########..
.....#####.....
..###########..
####.#####.####
##...#####...##
.....#####.....
"""))
    # %: two rings with 4 px sides around 2 px of paper, and a 1:2 slash with
    # 5 px rows, 2 px clear of each.
    ring = [".########.", "##########", "##########", "####..####", "####..####",
            "##########", "##########", ".########."]
    pct = blank(26)
    pct = overlay(pct, ring, 0, CAP)
    pct = overlay(pct, ring, 16, 19)
    for r in range(CAP, BASE):
        pct = overlay(pct, ["#####"], 15 - (r - CAP) // 2, r)
    put("%", pct)
    put("\u2026", g(23, "\n".join(r + "..." + r + "..." + r for r in BOLD_DOT)))
    # &: the lower half widened as any glyph; the upper loop widened outward,
    # so its counter keeps 3 px.
    amp = embolden(S[ord("&")])
    loop = [
        "...#######..", "..#########.", ".###########", ".####...####", ".####...####",
        ".###########", "..#########.", "...#######..",
    ]
    for i, r in enumerate(loop):
        amp[CAP + i] = r.ljust(width(amp), ".")
    put("&", amp)
    return H


# Glyphs whose bold keeps every opening by widening each stroke away from it
# (embolden_open); their parts are separate marks.
OPEN_BOLD = '"«»£¤\u2039\u203a\u201c\u201d\u201e'
# Glyphs whose bold thickens their stems in place (embolden_stems): the
# stems' columns in the regular.
# Glyphs that mirror about their middle, made bold by halves (mirrored_bold).
MIRRORED_BOLD = {"M": [(0, 2)], "W": [], "w": []}
STEM_BOLD = {"N": [(0, 2), (13, 15)], "K": [(0, 2)], "k": [(0, 2)]}
# Small marks whose bold is 1 px wider, not 2, so their 3 px counters keep 2;
# the fractions are built from them.
SMALL_BOLD = "ªº°¹²³"


# ---------- files ----------

def parse(path):
    meta, glyphs = {}, {}
    cur = None
    marked = False
    if not os.path.exists(path):
        return meta, glyphs, marked
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith(MARK):
            marked = True
        if line.startswith("glyph U+"):
            cur = glyphs.setdefault(int(line.split()[1][2:], 16), [])
            continue
        if cur is None:
            if ":" in line and not line.startswith("#"):
                k_, v = line.split(":", 1)
                meta[k_.strip()] = v.strip()
            continue
        if line and set(line) <= set("#."):
            cur.append(line)
    return meta, glyphs, marked


def strip_spacing(rows):
    return [r[:-SPACE_AFTER] for r in rows]


def write(path, style, glyphs):
    out = [header(style)]
    for cp in CHARSET:
        rows = glyphs[cp]
        assert len(rows) == LINE, (hex(cp), len(rows))
        assert len(set(len(r) for r in rows)) == 1, hex(cp)
        ch = chr(cp) if cp > 0x20 and cp not in (0xA0, 0xAD, 0xFFFD) else ""
        out.append(f"\nglyph U+{cp:04X}{' ' + ch if ch else ''}\n")
        out.append("\n".join(r + "." * SPACE_AFTER for r in rows) + "\n")
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(out))


def parse_redraw(s):
    cps = set()
    for item in filter(None, (s or "").split(",")):
        cps.add(int(item[2:], 16) if item.upper().startswith("U+") else ord(item))
    return cps


def build(redraw=frozenset()):
    meta, existing, _ = parse(STANDARD)
    if meta.get("line") != str(LINE):
        sys.exit(f"{STANDARD} is not on a {LINE} px line")
    S = {cp: strip_spacing(r) for cp, r in existing.items() if cp not in redraw}
    for cp, gl in drawings(S).items():
        if cp not in S:
            S[cp] = gl
    for cp, (base, accent) in ACCENTED.items():
        if cp not in S:
            S[cp] = accented(S, base, accent)
    missing = [hex(cp) for cp in CHARSET if cp not in S]
    if missing:
        sys.exit("missing: " + " ".join(missing))

    _, bexisting, bmarked = parse(BOLD_FILE)
    B = {}
    if bmarked:
        B = {cp: strip_spacing(r) for cp, r in bexisting.items() if cp not in redraw}
    built = {cp: embolden(S[cp]) for cp in CHARSET}
    hand = bold_drawings(built, S)
    built.update(hand)
    for cp, (base, accent) in ACCENTED.items():
        hand[cp] = accented(built, base, accent, BOLD_ACCENTS)
    for cp in CHARSET:
        if cp not in B:
            B[cp] = hand.get(cp, built[cp])
    return S, B


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--redraw", help="glyphs to rebuild in both files: a,b,U+00E9")
    ap.add_argument("--check", action="store_true", help="report bold openings, write nothing")
    args = ap.parse_args()
    S, B = build(parse_redraw(args.redraw))
    if args.check:
        for cp in CHARSET:
            rows = closed_openings(S[cp], B[cp])
            if rows:
                print(f"U+{cp:04X} {chr(cp)}: openings closed or 1 px in bold rows {rows}")
        return
    write(STANDARD, "Standard", S)
    write(BOLD_FILE, "Bold", B)


if __name__ == "__main__":
    main()
