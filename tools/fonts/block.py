#!/usr/bin/env python3
"""Block: the drawing of the glyphs the basic set lacked, the accent kit, and
the Bold, written into fonts/block/standard.txt and bold.txt.

An authoring aid, as compact_v2.py is: the grids in fonts/block/ are the
source. It never changes a glyph already in standard.txt or bold.txt, so a
glyph edited there by hand keeps the edit; it adds the ones that are missing
(the drawings below, then the accented letters, built from a base and an
accent of the kit). Bold is built from Standard by the bold rule below, then
the hand drawings in bold_drawings() replace what the rule would give.
`--redraw U+00E9,¤` rebuilds those glyphs in both files; `--redraw-bold`
rebuilds every Bold glyph this tool draws.

The kit (docs/font-principles.md and docs/fonts.md, Block): a 33 px line,
baseline under row 27, capitals 21 (rows 6-26), x-height 16 (rows 11-26),
descent 6. One 3 px pen both ways; one small round on the outside of each
turn (3 px off its first row, 1 px off the next two), square insides and
square ends. Diagonals at 1:3 and 1:2 with 3 px rows, 1:1 with 4 px rows.
Dots 3 x 3. Small marks (rings, superscripts, fractions, ordinals, (c) and
(R)) drop to a 2 px pen, as @ and % do. 2 px of paper each side of a glyph
(1 px beside an open or slanting side), set on both sides ("spacing: both").

Accents end where Classic's and Thin's do, with 2 rows of paper under them:
over a small letter on i's dot's last row (row 8), over a capital on row 3.
Acute and grave are a 1:1 stroke of 4 px rows, 4 rows tall, as Classic's;
the circumflex two of them meeting; the tilde a wave of 2-row bars, 4 rows
tall; the dieresis two of Block's 3 x 3 dots, 3 px apart, so it is 3 rows.
The ring is the 2 px pen's small o, 7 x 7: over a small letter in rows 2-8,
and on A sitting on its apex. The cedilla is j's tail, small, under the
letter's middle. ì, í, î and ï are a dotless i, the accent over it, and as
wide as the accent.

Bold (pen 5 across, 3 down, as Classic's Bold): every vertical stroke 2 px
wider and every counter kept, so a glyph grows 2 px for each vertical stroke
in it, as Classic's Bold does; a glyph built of diagonals gets each row of
its strokes 2 px wider instead, and grows 2 px. The small round grows with
the pen: 5 px off a turn's first row. See bold() for how.

Usage: python3 tools/fonts/block.py [--redraw chars] [--check]
then ./scripts/generate_fonts.sh.

This project's own drawing, under its MIT License (LICENSE). Nothing here is
traced from or derived from any other font's glyphs.
"""
import argparse
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STANDARD = os.path.join(ROOT, "fonts", "block", "standard.txt")
BOLD_FILE = os.path.join(ROOT, "fonts", "block", "bold.txt")

LINE, ASCENT, CAPS, XH, DESCENT = 33, 27, 21, 16, 6
CAP, X, BASE = ASCENT - CAPS, ASCENT - XH, ASCENT  # rows 6, 11, 27
AXIS = 18  # the middle of + - = and the like
SIDE = 2   # paper each side of a glyph

CHARSET = (list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) +
           [0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026,
            0x2039, 0x203A, 0x20AC, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212,
            0x25B2, 0x25B6, 0x25BC, 0x25C0, 0xFFFD])


def header(style):
    return f"""# {style}, the Block family: one of the system's pixel fonts (docs/fonts.md).
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
#
# Each glyph is "glyph U+XXXX" and then 33 rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row 27 (the
# 27th row). A row's width is the glyph's advance, its blank columns on
# both sides included. Edit a glyph here, then run scripts/generate_fonts.sh.
# tools/fonts/block.py drew the glyphs the basic set lacked, the accented
# letters and the Bold; it never overwrites a glyph here.

font: {style}
line: {LINE}
ascent: {ASCENT}
caps: {CAPS}
xheight: {XH}
descent: {DESCENT}
spacing: both
fallback: U+FFFD
"""


# ---------- grids ----------
# A glyph is its 33 rows at full advance, side bearings included.

def blank(w):
    return ["." * w for _ in range(LINE)]


def width(gl):
    return len(gl[0])


def ink_cols(gl):
    cols = [x for x in range(width(gl)) if any(r[x] == "#" for r in gl)]
    return (cols[0], cols[-1]) if cols else (0, -1)


def ink_rows(gl):
    rows = [y for y, r in enumerate(gl) if "#" in r]
    return (rows[0], rows[-1]) if rows else (0, -1)


def bearings(gl):
    a, b = ink_cols(gl)
    return a, width(gl) - 1 - b


def fit(gl, left=SIDE, right=SIDE):
    """Cropped to its ink and given `left` and `right` px of paper."""
    a, b = ink_cols(gl)
    return ["." * left + r[a:b + 1] + "." * right for r in gl]


def g(top, block, left=SIDE, right=SIDE):
    """A drawing: `top` is the line row its first row sits on."""
    rows = block.strip().split()
    w = max(len(r) for r in rows)
    out = blank(w)
    for i, r in enumerate(rows):
        out[top + i] = r.ljust(w, ".")
    return fit(out, left, right)


def mirror(gl):
    """Flipped left to right, keeping its bearings swapped."""
    return [r[::-1] for r in gl]


def flip(gl, top):
    """Turned upside down, its ink's top on row `top`."""
    t, u = ink_rows(gl)
    rows = gl[t:u + 1][::-1]
    out = blank(width(gl))
    for i, r in enumerate(rows):
        out[top + i] = r
    return out


def rot180(gl, top):
    return mirror(flip(gl, top))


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


def part_rows(gl):
    """The ink part of a glyph: its rows from its first to its last ink row, cropped to its ink."""
    a, b = ink_cols(gl)
    t, u = ink_rows(gl)
    return [r[a:b + 1] for r in gl[t:u + 1]]


def stroke(rows, x0, step, run, total=None):
    """A straight diagonal drawn by rows: `rows` row indices, each a run of
    `run` px starting at x0 + step(i) for the i-th row."""
    return [(r, x0 + step(i), run) for i, r in enumerate(rows)]


def paint(w, cells, rows=None):
    out = [list("." * w) for _ in range(LINE)]
    for r, x, n in cells:
        for c in range(x, x + n):
            out[r][c] = "#"
    return ["".join(r) for r in out]


def chevron(h, run, wide=0):
    """An upward chevron (^) of two 1:1 strokes of `run` px rows, h rows
    tall, meeting at its top; `wide` more px between the strokes. Ink part rows."""
    w = 2 * (h - 1) + run + 2 + wide
    rows = []
    for i in range(h):
        left = h - 1 - i
        right = w - run - (h - 1 - i)
        row = ["."] * w
        for c in range(left, left + run):
            row[c] = "#"
        for c in range(right, right + run):
            row[c] = "#"
        rows.append("".join(row))
    return rows


def left_chevron(h, run):
    """A < of two 1:1 strokes, 2h-1 rows tall, its tip on the middle row. Ink part rows."""
    w = h - 1 + run
    rows = []
    for i in range(2 * h - 1):
        x = abs(h - 1 - i)
        rows.append("." * x + "#" * run + "." * (w - x - run))
    return rows


# ---------- the new drawings (Standard) ----------

def drawings(S):
    """S: the Standard glyphs so far, by code point. Returns new ones by code point."""
    D = {}

    def put(ch, gl):
        D[ord(ch) if isinstance(ch, str) else ch] = gl

    def get(ch):
        cp = ord(ch) if isinstance(ch, str) else ch
        return D[cp] if cp in D else S[cp]

    # < and >: 1:1 strokes of 4 px rows, the tip on the axis.
    lt = left_chevron(8, 4)
    put("<", g(AXIS - 7, "\n".join(lt)))
    put(">", mirror(D[ord("<")]))
    paren_top, paren_bottom = ink_rows(S[ord("(")])  # rows 5-31
    n = paren_bottom - paren_top + 1
    put("[", g(paren_top, "\n".join(
        ["...####", ".######", ".######"] + ["###...."] * (n - 6) + [".######", ".######", "...####"])))
    put("]", mirror(D[ord("[")]))
    put("\\", mirror(S[ord("/")]))
    put("^", g(CAP, "\n".join(chevron(6, 4))))
    put("`", g(CAP, "\n".join(ACCENTS["grave"])))
    put("_", g(LINE - 3, "\n".join(["#############"] * 3)))
    put("{", g(paren_top, "\n".join(
        ["......###", "....#####", "....#####"] + ["...###..."] * 9 +
        ["######..."] * 3 + ["...###..."] * 9 + ["....#####", "....#####", "......###"])))
    put("}", mirror(D[ord("{")]))
    put("|", g(paren_top, "\n".join(["###"] * n)))
    put("~", g(AXIS - 2, "\n".join(ACCENTS["tilde"])))
    put(0xA0, blank(width(S[0x20])))
    put("¡", rot180(S[ord("!")], X))
    c = S[ord("c")]
    a, b = ink_cols(c)
    mid = a + (b - a + 1) // 2 - 1
    cent = overlay(c, ["###"] * 3, mid, X - 3)
    cent = overlay(cent, ["###"] * 3, mid, BASE)
    put("¢", cent)
    put("£", g(CAP, """
.........######
.......########
.......########
......###......
......###......
......###......
......###......
......###......
......###......
...##########..
...##########..
...##########..
......###......
......###......
......###......
......###......
......###......
......###......
###############
###############
###############
"""))
    put("¤", g(12, """
###.........###
.###.......###.
..###########..
..###########..
..###########..
..###.....###..
..###.....###..
..###.....###..
..###########..
..###########..
..###########..
.###.......###.
###.........###
"""))
    Y = S[ord("Y")]
    yen = overlay(Y, ["#" * (ink_cols(Y)[1] - ink_cols(Y)[0] - 3)] * 3, ink_cols(Y)[0] + 2, 19)
    put("¥", yen)
    put("¦", g(paren_top, "\n".join(["###"] * 11 + ["..."] * 5 + ["###"] * 11)))
    put("§", g(CAP, """
.....#########
...###########
...###########
..###.........
..###.........
..###.........
...##########.
.############.
.#############
###........###
###........###
###........###
#############.
.############.
.##########...
.........###..
.........###..
.........###..
###########...
###########...
#########.....
"""))
    put("¨", g(CAP, "\n".join(ACCENTS["dieresis"])))
    put("´", g(CAP, "\n".join(ACCENTS["acute"])))
    put("¯", g(CAP, "\n".join(["#########"] * 3)))
    put("¸", g(BASE, "\n".join(ACCENTS["cedilla"])))
    ring2 = """
....#############....
..#################..
.##...............##.
##.................##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.....{}.....##
##.................##
.##...............##.
..#################..
....#############....
"""
    copy_in = ["..#####", ".######", "##.....", "##.....", "##.....", "##.....", "##.....",
               "##.....", "##.....", "##.....", "##.....", ".######", "..#####"]
    reg_in = ["######.", "#######", "##...##", "##...##", "##...##", "#######", "######.",
              "##.##..", "##..##.", "##..##.", "##...##", "##...##", "##...##"]
    put("©", g(CAP, ring2.format(*copy_in)))
    put("®", g(CAP, ring2.format(*reg_in)))
    small_o = [".####.", "######", "##..##", "##..##", "##..##", "##..##", "######", ".####."]
    small_a = [".#####", "######", "##..##", "##..##", "##..##", "##..##", "######", ".#####"]
    put("ª", g(CAP, "\n".join(small_a + ["......"] * 2 + ["######"] * 2)))
    put("º", g(CAP, "\n".join(small_o + ["......"] * 2 + ["######"] * 2)))
    single = left_chevron(5, 4)  # 9 rows, its tip on the axis
    put(0x2039, g(AXIS - 4, "\n".join(single)))
    put(0x203A, mirror(D[0x2039]))
    pair = [r + ".." + r for r in single]
    put("«", g(AXIS - 4, "\n".join(pair)))
    put("»", mirror(D[ord("«")]))
    put("¬", g(AXIS - 1, "\n".join(["#############"] * 3 + ["..........###"] * 4)))
    put(0xAD, S[ord("-")])
    put("°", g(CAP, "\n".join(RING)))
    put("±", g(10, """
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
.............
.............
.............
#############
#############
#############
"""))
    sup = {
        "1": ["..##..", "####..", "####..", "..##..", "..##..", "..##..", "..##..", "..##..", "..##..",
              "..##..", "######", "######"],
        "2": [".######.", "########", "##....##", "......##", "......##", ".......#".replace(".......#", "......##"),
              ".#######", "#######.", "##......", "##......", "########", "########"],
        "3": ["#######.", "########", "......##", "......##", "......##", "..######", "..######", "......##",
              "......##", "......##", "########", "#######."],
        "4": ["##....##", "##....##", "##....##", "##....##", "##....##", "########", "########", "......##",
              "......##", "......##", "......##", "......##"],
    }
    put("¹", g(CAP, "\n".join(sup["1"])))
    put("²", g(CAP, "\n".join(sup["2"])))
    put("³", g(CAP, "\n".join(sup["3"])))

    def fraction(num, den):
        # The numerator on the cap height's top, the denominator on the
        # baseline, a 1:3 slash of the small pen between them.
        nw, dw = len(num[0]), len(den[0])
        slash_w = 7 + 2
        w = nw + 2 + slash_w + 2 + dw
        gl = blank(w)
        gl = overlay(gl, num, 0, CAP)
        gl = overlay(gl, den, w - dw, BASE - len(den))
        for r in range(CAP, BASE):
            x = nw + 2 + 6 - (r - CAP) // 3
            gl = overlay(gl, ["##"], x, r)
        return fit(gl)

    put("¼", fraction(sup["1"], sup["4"]))
    put("½", fraction(sup["1"], sup["2"]))
    put("¾", fraction(sup["3"], sup["4"]))
    u = S[ord("u")]
    a, b = ink_cols(u)
    mu = [r for r in u]
    for y in range(BASE - 3, LINE):
        mu = overlay(mu, ["###"], a, y)
    put("µ", mu)
    put("¶", g(CAP, """
...###########
.#############
.#############
#########..###
#########..###
#########..###
#########..###
#########..###
#########..###
.########..###
.########..###
...######..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
......###..###
"""))
    put("·", g(AXIS - 1, "###\n###\n###"))
    put("¿", rot180(S[ord("?")], X))
    put("Æ", ae_cap())
    D_ = S[ord("D")]
    a, b = ink_cols(D_)
    eth = pad_left(D_, 3)
    eth = overlay(eth, ["#########"] * 3, a - 0, 15)
    put("Ð", fit(eth))
    put("×", g(AXIS - 5, "\n".join(cross(10, 4))))
    put("Ø", slashed(S[ord("O")], CAP, BASE - 1))
    put("Þ", thorn_cap(S[ord("P")]))
    put("ß", g(CAP, """
...#######...
.###########.
.###########.
###.......###
###.......###
###.......###
###.......###
###.......###
###...#######
###...#######
###...#######
###.......###
###.......###
###.......###
###.......###
###.......###
###.......###
###.......###
###...######.
###...######.
###...####...
"""))
    put("æ", ae(S))
    d = S[ord("d")]
    a, b = ink_cols(d)
    put("ð", fit(overlay(pad_left(d, 0), ["#########"] * 3, b - 5, CAP)))
    put("÷", g(X, "\n".join(["....###....."] * 3 + ["............"] * 3 + ["############"] * 3 +
                             ["............"] * 3 + ["....###....."] * 3)))
    put("ø", slashed(S[ord("o")], X, BASE - 1))
    p = S[ord("p")]
    a, b = ink_cols(p)
    thorn = [r for r in p]
    for y in range(CAP, X):
        thorn = overlay(thorn, ["###"], a, y)
    put("þ", thorn)
    hyphen = S[ord("-")]
    ht, hb = ink_rows(hyphen)
    put(0x2013, g(ht, "\n".join(["###############"] * 3)))
    put(0x2014, g(ht, "\n".join(["#" * 31] * 3), 1, 1))
    comma = S[ord(",")]
    rq = shift(comma, CAP - ink_rows(comma)[0])           # ’ the comma raised
    lq = rot180(comma, CAP)                                # ‘ the comma turned
    put(0x2018, fit(lq))
    put(0x2019, fit(rq))
    put(0x201A, comma)
    put(0x201C, fit([x + ".." + x for x in [r[ink_cols(lq)[0]:ink_cols(lq)[1] + 1] for r in lq]]))
    put(0x201D, fit([x + ".." + x for x in [r[ink_cols(rq)[0]:ink_cols(rq)[1] + 1] for r in rq]]))
    put(0x201E, fit([x + ".." + x for x in [r[ink_cols(comma)[0]:ink_cols(comma)[1] + 1] for r in comma]]))
    put(0x2022, g(AXIS - 4, """
...###...
.#######.
.#######.
#########
#########
#########
.#######.
.#######.
...###...
"""))
    put(0x2026, g(BASE - 3, "\n".join(["###...###...###"] * 3)))
    C = S[ord("C")]
    euro = pad_left(C, 3)
    a, b = ink_cols(euro)
    euro = overlay(euro, ["###########"] * 3, a - 3, 12)
    euro = overlay(euro, ["###########"] * 3, a - 3, 18)
    put("€", fit(euro))
    put("™", g(CAP, """
######..###############
######..################
..##....##....##.....##
..##....##....##.....##
..##....##....##.....##
..##....##....##.....##
..##....##....##.....##
..##....##....##.....##
..##....##....##.....##
"""))
    right = right_arrow()
    put(0x2192, g(AXIS - 6, "\n".join(right)))
    put(0x2190, mirror(D[0x2192]))
    up = up_arrow()
    put(0x2191, g(X, "\n".join(up)))
    put(0x2193, flip(D[0x2191], X))
    plus = S[ord("+")]
    put(0x2212, g(AXIS - 1, "\n".join(part_rows(plus)[AXIS - 1 - ink_rows(plus)[0]:][:3])))
    tri = []
    for i in range(16):
        k = min(i, 15 - i) // 2 + 1
        tri.append("##" * k)
    put(0x25B6, g(X, "\n".join(r.ljust(8, ".") for r in tri)))
    put(0x25C0, mirror(D[0x25B6]))
    up_t = []
    for y in range(8):
        k = 8 - y
        up_t.append("." * (8 - k) + "##" * k + "." * (8 - k))
    up_t = up_t[::-1]
    up_t = [r[:16] for r in up_t]
    put(0x25B2, g(AXIS - 4, "\n".join(up_t)))
    put(0x25BC, flip(D[0x25B2], AXIS - 4))
    return D


def cross(h, run):
    """An x of two 1:1 strokes of `run` px rows, h rows tall."""
    w = h - 1 + run
    rows = []
    for i in range(h):
        row = ["."] * w
        for c in range(i, i + run):
            row[c] = "#"
        for c in range(w - run - i, w - i):
            row[c] = "#"
        rows.append("".join(row))
    return rows


def right_arrow():
    """→: a head of 1:1 strokes, 4 px rows, its tip on the middle row, on a 3 px shaft."""
    head = [r[::-1] for r in left_chevron(7, 4)]  # 13 rows
    hw = len(head[0])
    shaft = 10
    w = shaft + hw
    rows = []
    for i, r in enumerate(head):
        row = ["."] * shaft + list(r)
        if 5 <= i <= 7:
            for k in range(w - 3):
                row[k] = "#"
        rows.append("".join(row))
    return rows


def up_arrow():
    """↑ on the x-height: a head of 1:1 strokes, 4 px rows, meeting at its tip
    and leaving a 3 px shaft on its middle."""
    h = 7
    m = h + 2          # the shaft's middle column
    w = 2 * m + 1
    rows = []
    for i in range(XH):
        row = ["."] * w
        for c in range(m - 1, m + 2):
            if i >= 1:
                row[c] = "#"
        if i < h:
            for c in list(range(m - 2 - i, m + 2 - i)) + list(range(m - 1 + i, m + 3 + i)):
                row[c] = "#"
        rows.append("".join(row))
    return rows


def slashed(gl, top, bottom):
    """O or o with a 1:2 stroke of 3 px rows from its bottom left to its top right."""
    a, b = ink_cols(gl)
    out = [r for r in gl]
    n = bottom - top + 1
    across = (n - 1) // 2
    x0 = a + (b - a + 1 - 3 - across) // 2
    for r in range(top, bottom + 1):
        x = x0 + (bottom - r) // 2
        out = overlay(out, ["###"], x, r)
    return out


def thorn_cap(P):
    """Þ: P's bowl moved 4 rows down the stem."""
    a, b = ink_cols(P)
    bowl = [r for r in P]
    t, u = ink_rows(P)
    out = blank(width(P))
    for y in range(LINE):
        if "#" in P[y] and y <= 17:
            out[y + 4] = P[y]
    for y in range(CAP, BASE):
        out = overlay(out, ["###"], a, y)
    return out


def ae_cap(pen=3, stem_x=10, w=24):
    """Æ: A's left leg, a 1:3 stroke, meeting E's stem under its top bar."""
    cells = []
    for r in range(CAP, BASE):
        cells.append((r, (BASE - 1 - r) // 3, pen))    # the leg
        cells.append((r, stem_x, pen))                   # E's stem
    for r in range(CAP, CAP + 3):
        cells.append((r, 6, w - 6))                      # top bar, over the leg's top
    for r in range(15, 18):
        x = (BASE - 1 - r) // 3
        cells.append((r, x, w - 3 - x))                  # the A's bar and E's middle bar
    for r in range(BASE - 3, BASE):
        cells.append((r, stem_x, w - stem_x))            # bottom bar
    return fit(paint(w, cells))


def ae(S):
    """æ: a whose right stem is e's left one."""
    a_, e = S[ord("a")], S[ord("e")]
    aa, ab = ink_cols(a_)
    ea, eb = ink_cols(e)
    w = ab + 1 + (eb - ea - 2) + SIDE
    out = [r.ljust(w, ".") for r in a_]
    part = [r[ea:eb + 1] for r in e]
    out = overlay(out, part, ab - 2, 0)
    # The join is square inside: the a's roof runs into the e's top.
    r = out[X]
    a0, b0 = r.index("#"), r.rindex("#")
    out[X] = r[:a0] + "#" * (b0 - a0 + 1) + r[b0 + 1:]
    return fit(out)


# ---------- the accent kit ----------

ACCENTS = {
    "grave": ["####...", ".####..", "..####.", "...####"],
    "acute": ["...####", "..####.", ".####..", "####..."],
    "circumflex": chevron(4, 4),
    "tilde": [".#####...###", "#######..###", "###..#######", "###...#####."],
    "dieresis": ["###...###"] * 3,
    "cedilla": ["...###", "...###", "...###", "#####.", "#####.", "###..."],
}
RING = [".#####.", "#######", "##...##", "##...##", "##...##", "#######", ".#####."]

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

# Over a capital the accents end on row 3, over a small letter on row 8 (i's
# dot), so the 4-row ones start on rows 0 and 5.
CAP_ACCENT_BOTTOM, SMALL_ACCENT_BOTTOM = 3, CAP + 2


# Over i and I the kit's accents are narrowed to the letter (owner,
# 2026-12-03: "let's reduce the accent"), so ì í î ï take about a plain i's
# advance: acute and grave one 1:2 step of the stem's pen, the circumflex an
# arch and the dieresis two dots in the small marks' pen, 2 px apart.
I_ACCENTS = {
    "grave": ["###.", "###.", ".###", ".###"],
    "acute": [".###", ".###", "###.", "###."],
    "circumflex": ["..##..", ".####.", "##..##"],
    "dieresis": ["##..##"] * 3,
}
BOLD_I_ACCENTS = {
    "grave": ["#####.", "#####.", ".#####", ".#####"],
    "acute": [".#####", ".#####", "#####.", "#####."],
    "circumflex": ["..####..", ".######.", "###..###"],
    "dieresis": ["###..###"] * 3,
}


def accented(S, base_ch, accent, kit, ring):
    if base_ch in ("ı", "I") and accent in I_ACCENTS:
        kit = dict(kit, **(I_ACCENTS if kit is ACCENTS else BOLD_I_ACCENTS))
    if base_ch == "ı":  # i without its dot
        i = S[ord("i")]
        base = [r if y >= X else "." * width(i) for y, r in enumerate(i)]
    else:
        base = S[ord(base_ch)]
    a, b = ink_cols(base)
    bw = b - a + 1
    if accent == "cedilla":
        part = kit["cedilla"]
        stem = 3  # the stem's first column in the part
        x = a + (bw - 3) // 2 - stem
        out = overlay(base, part, max(x, 0), BASE)
        return out if x >= 0 else fit(out, *bearings(base))
    capital = base_ch.isupper()
    part = ring if accent == "ring" else kit[accent]
    pw = len(part[0])
    if accent == "ring" and capital:
        # The ring sits on the A's apex, its bottom bar the apex's top row.
        y = CAP - len(part) + 1
    else:
        bottom = CAP_ACCENT_BOTTOM if capital else SMALL_ACCENT_BOTTOM
        y = bottom - len(part) + 1
    if pw > bw:
        # The accent is wider than the letter (i): the letter moves to its middle.
        lb, rb = bearings(base)
        grown = pad_left([r[a:b + 1] for r in base], (pw - bw) // 2)
        grown = [r.ljust(pw, ".") for r in grown]
        return fit(overlay(grown, part, 0, y), lb, rb)
    x = a + (bw - pw + 1) // 2
    return overlay(base, part, x, y)


# ---------- Bold ----------

def runs_of(row):
    out = []
    x = 0
    w = len(row)
    while x < w:
        if row[x] == "#":
            e = x
            while e + 1 < w and row[e + 1] == "#":
                e += 1
            out.append((x, e))
            x = e + 1
        else:
            x += 1
    return out


def run_at(row, c):
    for a, b in runs_of(row):
        if a <= c <= b:
            return a, b
    return None


def stem_columns(rows, pen):
    """The middle (pen 3) or left (pen 2) column of every vertical stroke:
    a run exactly `pen` px wide at the same place for 4 rows or more, or for
    2 or 3 rows between paper or a bar (a run of pen + 4 px or more), so a
    diagonal's steps and the crossing of an x are not stems."""
    w = len(rows[0])
    off = 1 if pen == 3 else 0
    found = set()
    for c in range(w):
        a = c - off
        b = a + pen - 1
        if a < 0 or b >= w:
            continue
        seg = []
        for y in range(len(rows) + 1):
            hit = y < len(rows) and run_at(rows[y], c) == (a, b)
            if hit:
                seg.append(y)
                continue
            if seg:
                n = len(seg)
                ok = n >= 4
                if not ok and n >= 2:
                    ok = True
                    for yy in (seg[0] - 1, seg[-1] + 1):
                        if 0 <= yy < len(rows):
                            r = run_at(rows[yy], c)
                            if r is not None and r[1] - r[0] + 1 < pen + 4:
                                ok = False
                if ok:
                    found.add(c)
                seg = []
    return found


def diagonal_runs(rows, pen):
    """Runs that are a step of a diagonal: `pen` or pen + 1 px wide, and,
    past the rows that repeat it, a run of that width moved 1 px."""
    out = set()
    n_rows = len(rows)
    for y, row in enumerate(rows):
        for a, b in runs_of(row):
            n = b - a + 1
            if n not in (pen, pen + 1):
                continue
            for step in (-1, 1):
                yy = y + step
                while 0 <= yy < n_rows and (a, b) in runs_of(rows[yy]):
                    yy += step
                if 0 <= yy < n_rows and any(bb - aa + 1 == n and abs(aa - a) == 1
                                            for aa, bb in runs_of(rows[yy])):
                    out.add((y, a, b))
                    break
    return out


def bold_rows(rows, pen=3, right=False, symmetric=False, keep_diagonals=False):
    """The bold rule on rows of '#'/'.': each vertical stroke's middle column
    doubled twice (pen 3; once for the small marks' pen 2), so stems are
    5 px (3) and counters stay; the steps of diagonals 2 px (1) wider to the
    right. A glyph with no vertical stroke has every run widened instead."""
    grow = 2 if pen == 3 else 1
    stems = stem_columns(rows, pen)
    w = len(rows[0])
    outward = False
    if not stems:
        widen = {(y, a, b) for y, r in enumerate(rows) for a, b in runs_of(r)}
        outward = symmetric
    elif keep_diagonals:
        widen = set()
    else:
        widen = {(y, a, b) for (y, a, b) in diagonal_runs(rows, pen)
                 if not any(a <= c <= b for c in stems)}
    # A glyph of diagonals alone is drawn with the wider pen: every run
    # grows to the right, so the glyph grows by `grow`. In a glyph with
    # stems a diagonal's steps grow on both sides (or to the right, for
    # `right`), after the stems have been widened, so they meet them as
    # they did.
    centered = bool(stems) and not right
    inked = [x for x in range(w) if any(r[x] == "#" for r in rows)]
    centre = (inked[0] + inked[-1]) / 2 if inked else 0
    newpos = []
    shift_by = 0
    for x in range(w):
        newpos.append(x + shift_by)
        if x in stems:
            shift_by += grow
    new_w = w + shift_by + 2 * grow
    lead = grow if (centered or outward) else 0
    out = []
    for y, r in enumerate(rows):
        row = ["."] * lead
        for x, ch in enumerate(r):
            row.append(ch)
            if x in stems:
                row.extend([ch] * grow)
        row.extend(["."] * (new_w - len(row)))
        for (yy, a, b) in widen:
            if yy != y:
                continue
            left = grow // 2 if centered else 0
            if outward:
                mid = (a + b) / 2
                left = grow if mid < centre - 1 else 0 if mid > centre + 1 else grow // 2
            na, nb = lead + newpos[a] - left, lead + newpos[b] + grow - left
            for c in range(na, nb + 1):
                row[c] = "#"
        out.append("".join(row))
    return out


# Glyphs drawn with the small marks' 2 px pen.
SMALL = "%@©®ª°²³¹º¼½¾™"


# Glyphs whose diagonal grows to the right, as a glyph of diagonals alone
# does, because it meets a stem the rule widens on that side (R's leg).
RIGHT = "R"
# Glyphs of two diagonals mirrored about their middle: each grows outward,
# so the wedge between them keeps its opening.
SYMMETRIC = "AVXYvxy^\u00d7"
# Glyphs whose diagonal stays as drawn, between two rings it would close on (%).
KEEP_DIAGONALS = "%"


def bold(gl, cp):
    pen = 2 if chr(cp) in SMALL else 3
    lb, rb = bearings(gl)
    if ink_cols(gl)[1] < 0:
        return [r + "." for r in gl]
    return fit(bold_rows(gl, pen, chr(cp) in RIGHT, chr(cp) in SYMMETRIC, chr(cp) in KEEP_DIAGONALS), lb, rb)


def bold_kit():
    kit = {}
    for k, v in ACCENTS.items():
        rows = bold_rows(v)
        a = min(r.index("#") for r in rows if "#" in r)
        b = max(r.rindex("#") for r in rows if "#" in r)
        kit[k] = [r[a:b + 1] for r in rows]
    kit["circumflex"] = chevron(4, 6, 2)
    ring = bold_rows(RING, 2)
    a = min(r.index("#") for r in ring)
    b = max(r.rindex("#") for r in ring)
    return kit, [r[a:b + 1] for r in ring]


def bold_drawings(B, S):
    """Bold glyphs drawn by hand where the rule gives a poor result."""
    H = {}

    def put(ch, gl):
        H[ord(ch) if isinstance(ch, str) else ch] = gl

    # a: the roof stays 2 px shorter than the bowl, as in Standard (the rule
    # widens the bowl by both its strokes and the roof by one).
    a = [r for r in B[ord("a")]]
    for y in range(X, X + 3):
        r = a[y]
        x0 = r.index("#")
        a[y] = r[:x0 - 2] + "##" + r[x0:]
    put("a", a)
    put("Æ", ae_cap(5, 12, 28))
    # ^: two 1:1 strokes of 6 px rows, so its outer edges step 1 px a row.
    put("^", g(CAP, "\n".join(chevron(6, 6, 2))))
    # The figures each as wide as their shape, as the letters are (owner,
    # 2026-12-03: Block is "block-y, not monospaced"), with Standard's side
    # bearings: 2 px, 1 px beside an open side (1's flag, 7's bar and slant).
    for c in "0123456789":
        put(c, fit(B[ord(c)], *bearings(S[ord(c)])))
    # The curly quotes in pairs: each of the pair made bold, 2 px apart.
    for pair, one in ((0x201C, 0x2018), (0x201D, 0x2019), (0x201E, 0x201A)):
        q = B[one]
        a0, b0 = ink_cols(q)
        part = [r[a0:b0 + 1] for r in q]
        put(pair, fit([x + ".." + x for x in part]))
    return H


def narrow_openings(gl):
    """Rows where a paper run between ink is 1 px wide, and columns where one is 1 px tall."""
    found = []
    for y, r in enumerate(gl):
        s = r.strip(".")
        if any(len(p) == 1 for p in s.split("#") if p):
            found.append(f"row {y}")
    w = width(gl)
    for x in range(w):
        col = "".join(r[x] for r in gl).strip(".")
        if any(len(p) == 1 for p in col.split("#") if p):
            found.append(f"col {x}")
    return found


# ---------- files ----------

def parse(path):
    meta, glyphs = {}, {}
    cur = None
    if not os.path.exists(path):
        return meta, glyphs
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith("glyph U+"):
            cur = glyphs.setdefault(int(line.split()[1][2:], 16), [])
            continue
        if cur is None:
            if ":" in line and not line.startswith("#"):
                k, v = line.split(":", 1)
                meta[k.strip()] = v.strip()
            continue
        if line and set(line) <= set("#."):
            cur.append(line)
    return meta, glyphs


def write(path, style, glyphs):
    out = [header(style)]
    for cp in CHARSET:
        rows = glyphs[cp]
        assert len(rows) == LINE, (hex(cp), len(rows))
        assert all(len(r) == len(rows[0]) for r in rows), hex(cp)
        assert all(r[-1] == "." for r in rows), ("ink in the last column", hex(cp))
        ch = chr(cp) if cp > 0x20 and cp not in (0xA0, 0xAD, 0xFFFD) else ""
        out.append(f"\nglyph U+{cp:04X}{' ' + ch if ch else ''}\n")
        out.append("\n".join(rows) + "\n")
    with open(path, "w", encoding="utf-8") as f:
        f.write("".join(out))


def parse_redraw(s):
    cps = set()
    for item in filter(None, (s or "").split(",")):
        cps.add(int(item[2:], 16) if item.upper().startswith("U+") else ord(item))
    return cps


def build(redraw=frozenset(), redraw_bold=False):
    meta, existing = parse(STANDARD)
    if meta.get("line") != str(LINE):
        sys.exit(f"{STANDARD} is not on a {LINE} px line")
    S = {cp: r for cp, r in existing.items() if cp not in redraw}
    for cp, gl in drawings(S).items():
        if cp not in S:
            S[cp] = gl
    for cp, (base, accent) in ACCENTED.items():
        if cp not in S:
            S[cp] = accented(S, base, accent, ACCENTS, RING)
    missing = [hex(cp) for cp in CHARSET if cp not in S]
    if missing:
        sys.exit("missing: " + " ".join(missing))

    bmeta, bexisting = parse(BOLD_FILE)
    B = {}
    if bmeta.get("line") == str(LINE) and not redraw_bold:
        B = {cp: r for cp, r in bexisting.items() if cp not in redraw}
    built = {cp: bold(S[cp], cp) for cp in CHARSET}
    hand = bold_drawings(built, S)
    built.update(hand)
    kit, ring = bold_kit()
    for cp, (base, accent) in ACCENTED.items():
        hand[cp] = accented(built, base, accent, kit, ring)
    for cp in CHARSET:
        if cp not in B:
            B[cp] = hand.get(cp, built[cp])
    return S, B


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--redraw", help="glyphs to rebuild in both files: a,b,U+00E9")
    ap.add_argument("--redraw-bold", action="store_true", help="rebuild every Bold glyph")
    ap.add_argument("--check", action="store_true", help="report 1 px openings, write nothing")
    args = ap.parse_args()
    S, B = build(parse_redraw(args.redraw), args.redraw_bold)
    if args.check:
        for name, F in (("Standard", S), ("Bold", B)):
            for cp in CHARSET:
                rows = narrow_openings(F[cp])
                if rows and (name == "Standard" or not narrow_openings(S[cp])):
                    print(f"{name} U+{cp:04X} {chr(cp)}: 1 px openings at {', '.join(rows)}")
        return
    write(STANDARD, "Standard", S)
    write(BOLD_FILE, "Bold", B)


if __name__ == "__main__":
    main()
