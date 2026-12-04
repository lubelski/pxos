#!/usr/bin/env python3
"""Compact v2: the drawing of the glyphs the basic set lacked, the accent kit,
and the Bold, written into fonts/compact/standard.txt and bold.txt.

An authoring aid, as draw_glyphs.py is: the grids in fonts/compact/ are the
source. It never changes a glyph already in standard.txt, so a glyph edited
there by hand keeps the edit; it adds the ones that are missing (the hand
drawings below, then the accented letters, built from a base and an accent of
the kit). Bold is built from Standard for every glyph bold.txt lacks (all of
them while bold.txt is another font's, with another line height), then the
hand drawings in bold_drawings() replace what the build would give.
`--redraw U+00E9,¤` rebuilds those glyphs (ones this tool draws) in both files.

The kit (docs/fonts.md, Compact): a 22 px line, baseline under row 18,
capitals 14 (rows 4-17), x-height 10 (rows 8-17), descent 4. Stems 2 px,
bars 2 rows, every round corner one 1 px step, diagonals at 1:2 with 2 px
rows or 1:1 with 3 px rows, dots 2 x 2, 2 px after every glyph.

Accents are 2 rows tall with 2 rows of paper under them: over a capital in
rows 0-1, over a small letter in rows 4-5 (where i's dot is), centered on the
letter's ink. The ring is a 6 x 6 o: over a small letter in rows 0-5; on a
capital its lower half is the A's own top. The cedilla is a j's tail under the
letter's middle.

Bold: the regular with every row widened 1 px to the right, so stems are
3 px, bars stay 2 rows and every glyph is 1 px wider; where that would close
a 2 px opening to 1 px the glyph widens away from it (embolden_open) or is
drawn by hand (bold_drawings).

Usage: python3 tools/fonts/compact_v2.py [--redraw chars] [--check]
then ./scripts/generate_fonts.sh.

This project's own drawing, under its MIT License (LICENSE). Nothing here is
traced from or derived from any other font's glyphs.
"""
import argparse
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STANDARD = os.path.join(ROOT, "fonts", "compact", "standard.txt")
BOLD_FILE = os.path.join(ROOT, "fonts", "compact", "bold.txt")

LINE, ASCENT, CAPS, XH, DESCENT = 22, 18, 14, 10, 4
CAP, X, BASE = ASCENT - CAPS, ASCENT - XH, ASCENT  # rows 4, 8, 18
SPACE_AFTER = 2

# Every character the collection's fonts hold, in code order.
CHARSET = (list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) +
           [0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026,
            0x2039, 0x203A, 0x20AC, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212,
            0x25B2, 0x25B6, 0x25BC, 0x25C0, 0xFFFD])


def header(style):
    return f"""# {style}, the Compact family: one of the system's pixel fonts (docs/fonts.md).
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
#
# Each glyph is "glyph U+XXXX" and then 22 rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row 18 (the
# 18th row). A row's width is the glyph's advance, its blank columns on
# the right included. Edit a glyph here, then run scripts/generate_fonts.sh.
# Compact v2: tools/fonts/compact_v2.py drew the glyphs the basic set lacked,
# the accented letters and the Bold; it never overwrites a glyph here.

font: {style}
line: {LINE}
ascent: {ASCENT}
caps: {CAPS}
xheight: {XH}
descent: {DESCENT}
fallback: U+FFFD
"""


# ---------- grids ----------
# A glyph here is its 22 rows without the spacing after it ("ink part"): every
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


def rot180(gl, top):
    a, b = ink_cols(gl)
    t, u = ink_rows(gl)
    rows = [r[a:b + 1][::-1] for r in gl[t:u + 1]][::-1]
    out = blank(b - a + 1)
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


# ---------- the new drawings (Standard) ----------

def drawings(S):
    """S: the Standard glyphs so far, by code point. Returns new ones by code point."""
    D = {}

    def put(ch, gl):
        D[ord(ch) if isinstance(ch, str) else ch] = gl

    lt = g(8, """
.....###
....###.
...###..
..###...
.###....
.###....
..###...
...###..
....###.
.....###
""")
    put("<", [r[1:] for r in lt])
    put(">", mirror(D[ord("<")]))
    put("[", g(CAP, "####\n####\n" + "##..\n" * 12 + "####\n####"))
    put("]", mirror(D[ord("[")]))
    put("\\", mirror(S[ord("/")]))
    put("^", g(CAP, """
..##..
..##..
.####.
.####.
##..##
##..##
"""))
    put("_", g(20, "##########\n##########"))
    put("`", g(CAP, "###.\n.###"))
    put("{", g(CAP, """
...###
..####
..##..
..##..
..##..
..##..
.###..
###...
###...
.###..
..##..
..##..
..##..
..##..
..####
...###
"""))
    put("}", mirror(D[ord("{")]))
    put("|", g(CAP, "##\n" * 16))
    put("~", g(12, ".####..##\n##..####."))
    put(0xA0, blank(width(S[0x20])))
    put("¡", rot180(S[ord("!")], X))
    c = S[ord("c")]
    cent = overlay(c, ["##", "##"], 3, 6)
    cent = overlay(cent, ["##", "##"], 3, 18)
    put("¢", cent)
    put("£", g(CAP, """
...####.
..######
..##..##
..##....
..##....
..##....
######..
######..
..##....
..##....
..##....
..##....
########
########
"""))
    put("¤", g(9, """
##....##
.######.
.##..##.
.##..##.
.##..##.
.##..##.
.######.
##....##
"""))
    put("¥", g(CAP, """
##......##
##......##
.##....##.
.##....##.
..##..##..
..##..##..
...####...
...####...
....##....
....##....
.########.
.########.
....##....
....##....
"""))
    put("¦", g(CAP, "##\n" * 6 + "..\n..\n..\n..\n" + "##\n" * 6))
    put("§", g(CAP, """
..######
.#######
##......
##......
.######.
########
##....##
##....##
########
.######.
......##
......##
#######.
######..
"""))
    put("¨", g(CAP, "##..##\n##..##"))
    put("´", g(CAP, ".###\n###."))
    ring = """
..##########..
.############.
##..........##
##..........##
{}
##..........##
##..........##
.############.
..##########..
"""
    copy_in = """
##...#####..##
##..######..##
##..##......##
##..##......##
##..##......##
##..##......##
##..######..##
##...#####..##"""
    reg_in = """
##..#####...##
##..######..##
##..##..##..##
##..##..##..##
##..######..##
##..#####...##
##..##..##..##
##..##..##..##"""
    put("©", g(CAP, ring.format(copy_in.strip())))
    put("®", g(CAP, ring.format(reg_in.strip())))
    small_o = ".####.\n######\n##..##\n##..##\n######\n.####."
    put("ª", g(CAP, ".#####\n######\n##..##\n##..##\n######\n.#####\n......\n......\n######\n######"))
    put("º", g(CAP, small_o + "\n......\n......\n######\n######"))
    single_l = g(10, "..###\n.###.\n###..\n###..\n.###.\n..###")
    put(0x2039, single_l)
    put(0x203A, mirror(single_l))
    put("«", beside(single_l, single_l, 0))
    put("»", beside(mirror(single_l), mirror(single_l), 0))
    put("¬", g(12, "########\n########\n......##\n......##"))
    put(0xAD, S[ord("-")])
    put("¯", g(CAP, "########\n########"))
    put("°", g(CAP, small_o))
    put("±", g(6, """
...##...
...##...
...##...
########
########
...##...
...##...
...##...
........
........
########
########
"""))
    sup = {
        "1": ".###..\n####..\n..##..\n..##..\n..##..\n..##..\n..##..\n..##..\n######\n######",
        "2": ".####.\n######\n##..##\n....##\n...###\n..###.\n.###..\n###...\n######\n######",
        "3": "#####.\n######\n....##\n....##\n..####\n..####\n....##\n....##\n######\n#####.",
        "4": "##..##\n##..##\n##..##\n##..##\n######\n######\n....##\n....##\n....##\n....##",
    }
    put("¹", g(CAP, sup["1"]))
    put("²", g(CAP, sup["2"]))
    put("³", g(CAP, sup["3"]))

    def fraction(num, den):
        # Numerator rows 4-13, denominator rows 8-17, a 1:2 slash between.
        gl = blank(20)
        gl = overlay(gl, num.split(), 0, CAP)
        gl = overlay(gl, den.split(), 14, 8)
        for r in range(CAP, BASE):
            x = 12 - (r - CAP) // 2
            gl = overlay(gl, ["##"], x, r)
        return gl

    put("¼", fraction(sup["1"], sup["4"]))
    put("½", fraction(sup["1"], sup["2"]))
    put("¾", fraction(sup["3"], sup["4"]))
    u = S[ord("u")]
    mu = [r for r in u]
    mu[16] = "########".ljust(width(u), ".")
    mu[17] = "########".ljust(width(u), ".")
    for y in range(18, 22):
        mu[y] = "##".ljust(width(u), ".")
    put("µ", mu)
    put("¶", g(CAP, """
.#########
##########
######..##
######..##
######..##
######..##
.#####..##
....##..##
....##..##
....##..##
....##..##
....##..##
....##..##
....##..##
....##..##
....##..##
"""))
    put("·", g(12, "##\n##"))
    put("¸", g(BASE, "..##\n..##\n####\n###."))
    put("¿", rot180(S[ord("?")], X))
    put("Æ", g(CAP, """
..############
.#############
##....##......
##....##......
##....##......
##....##......
#############.
#############.
##....##......
##....##......
##....##......
##....##......
##....########
##....########
"""))
    D_ = S[ord("D")]
    eth = pad_left(D_, 2)
    eth = overlay(eth, ["######", "######"], 0, 10)
    put("Ð", eth)
    put("×", g(9, """
###....###
.###..###.
..######..
...####...
...####...
..######..
.###..###.
###....###
"""))
    O = S[ord("O")]
    o_slash = [r for r in O]
    for r in range(CAP, BASE):
        o_slash = overlay(o_slash, ["##"], 1 + (BASE - 1 - r) // 2, r)
    put("Ø", o_slash)
    put("Þ", g(CAP, """
##........
##........
########..
#########.
##......##
##......##
##......##
##......##
#########.
########..
##........
##........
##........
##........
"""))
    put("ß", g(CAP, """
..####..
.######.
##....##
##....##
##..###.
##..###.
##....##
##....##
##....##
##....##
##....##
##....##
##..###.
##..##..
"""))
    a, e = S[ord("a")], S[ord("e")]
    ae = overlay([r + "......" for r in a], [r[:8] for r in e[X:BASE]], 6, X)
    put("æ", ae)
    d = S[ord("d")]
    eth_l = overlay(d, ["###", "###"], 3, CAP)
    put("ð", eth_l)
    put("÷", g(X, "...##...\n...##...\n........\n........\n########\n########\n........\n........\n...##...\n...##..."))
    o = S[ord("o")]
    o_sl = [r for r in o]
    for r in range(X - 1, BASE + 1):
        o_sl = overlay(o_sl, ["##"], (BASE - r) // 2 + 1, r)
    put("ø", o_sl)
    p = S[ord("p")]
    thorn = [r for r in p]
    for y in range(CAP, X):
        thorn[y] = "##".ljust(width(p), ".")
    put("þ", thorn)
    put(0x2013, g(12, "##########\n##########"))
    put(0x2014, g(12, "####################\n####################"))
    comma = S[ord(",")]
    rq = shift(comma, CAP - ink_rows(comma)[0])          # ’ the comma raised
    lq = rot180(comma, CAP)                                # ‘ the comma turned
    put(0x2018, lq)
    put(0x2019, rq)
    put(0x201A, comma)
    put(0x201C, beside(lq, lq, 2))
    put(0x201D, beside(rq, rq, 2))
    put(0x201E, beside(comma, comma, 2))
    put(0x2022, g(10, ".####.\n######\n######\n######\n######\n.####."))
    put(0x2026, g(16, "##..##..##\n##..##..##"))
    C = S[ord("C")]
    euro = pad_left(C, 2)
    euro = overlay(euro, ["########", "########"], 0, 8)
    euro = overlay(euro, ["########", "########"], 0, 12)
    put("€", euro)
    put("™", g(CAP, """
######..#########.
######..##########
..##....##..##..##
..##....##..##..##
..##....##..##..##
..##....##..##..##
..##....##..##..##
..##....##..##..##
"""))
    right = g(9, """
.....###..
......###.
.......###
##########
##########
.......###
......###.
.....###..
""")
    put(0x2192, right)
    put(0x2190, mirror(right))
    up = g(X, """
...####...
..######..
.########.
###.##.###
....##....
....##....
....##....
....##....
....##....
....##....
""")
    put(0x2191, up)
    put(0x2193, rot180(up, X))
    put(0x2212, g(12, "########\n########"))
    tri = g(X, "##\n##\n####\n####\n######\n######\n####\n####\n##\n##")
    put(0x25B6, tri)
    put(0x25C0, mirror(tri))
    t0, t1 = ink_rows(tri)
    up_tri = []
    for x in range(ink_cols(tri)[1], -1, -1):
        up_tri.append("".join(tri[y][x] for y in range(t0, t1 + 1)))
    up_t = g(10, "\n".join(up_tri))
    put(0x25B2, up_t)
    put(0x25BC, rot180(up_t, 10))
    return D


# ---------- the accent kit ----------

ACCENTS = {
    "grave": ["###.", ".###"],
    "acute": [".###", "###."],
    "circumflex": [".####.", "##..##"],
    "tilde": [".####..##", "##..####."],
    "dieresis": ["##..##", "##..##"],
    "ring": [".####.", "######", "##..##", "##..##", "######", ".####."],
    "cedilla": ["..##", "..##", "####", "###."],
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


BOLD_ACCENTS = {
    "grave": ["####.", ".####"],
    "acute": [".####", "####."],
    "circumflex": [".######.", "###..###"],
    "tilde": [".#####..##", "###..####."],
    "dieresis": ["###..###", "###..###"],
    "ring": [".######.", "########", "###..###", "###..###", "########", ".######."],
    "cedilla": ["..###", "..###", "#####", "####."],
}
# Bold's Å: the ring's upper half as wide as the A's top.
BOLD_A_RING = [".#####.", "#######", "##...##", "##...##"]


# Over i, acute and grave are narrowed to one 1:1 step of the stem's pen
# (owner, 2026-12-03: "let's reduce the accent"), so ì and í take about a
# plain i's advance. The circumflex and dieresis are already as narrow as
# they can be and still read; Compact's I has serifs as wide as its accents.
I_ACCENTS = {"grave": ["##.", ".##"], "acute": [".##", "##."]}
BOLD_I_ACCENTS = {"grave": ["###.", ".###"], "acute": [".###", "###."]}


def accented(S, base_ch, accent, kit=ACCENTS):
    if base_ch == "ı" and accent in I_ACCENTS:
        kit = dict(kit, **(BOLD_I_ACCENTS if kit is BOLD_ACCENTS else I_ACCENTS))
    if base_ch == "ı":  # i without its dot
        base = [r if y >= X else "." * width(S[ord("i")]) for y, r in enumerate(S[ord("i")])]
    else:
        base = S[ord(base_ch)]
    part = kit[accent]
    pw = len(part[0])
    a, b = ink_cols(base)
    bw = b - a + 1
    if accent == "cedilla":
        stem = 2  # the stem's column in the part
        x = a + bw // 2 - 1 - stem
        return overlay(base, part, max(x, 0), BASE)
    capital = base_ch.isupper()
    if accent == "ring" and capital:
        # The ring's lower half is the A's own top.
        top = BOLD_A_RING if kit is BOLD_ACCENTS else part[:4]
        pw = len(top[0])
        x = a + (bw - pw) // 2
        return overlay(base, top, x, 0)
    y = 0 if capital else (0 if accent == "ring" else CAP)
    if pw > bw:
        # The accent is wider than the letter (i): the letter moves to its middle.
        grown = pad_left([r[a:b + 1] for r in base], (pw - bw) // 2)
        grown = [r.ljust(pw, ".") for r in grown]
        return overlay(grown, part, 0, y)
    x = a + (bw - pw) // 2
    return overlay(base, part, x, y)


# ---------- Bold ----------

def embolden(gl):
    w = width(gl) + 1
    out = []
    for r in gl:
        r = r + "."
        out.append("".join("#" if r[x] == "#" or (x > 0 and r[x - 1] == "#") else "." for x in range(w)))
    return out


def embolden_open(gl):
    """Each row's runs of ink 1 px wider, to the right where that leaves the
    opening after the run 2 px or more (or the run is the row's last), else to
    the left where that leaves the opening before it 2 px or more (or it is
    the row's first, and the glyph then grows to the left), else as it was.
    For glyphs whose 2 px openings the plain widening would close."""
    w = width(gl)
    rows = []
    grew_left = False
    for r in gl:
        runs = []
        x = 0
        while x < w:
            if r[x] == "#":
                e = x
                while e + 1 < w and r[e + 1] == "#":
                    e += 1
                runs.append([x, e])
                x = e + 1
            else:
                x += 1
        for i, run in enumerate(runs):
            last = i == len(runs) - 1
            if last or runs[i + 1][0] - run[1] - 1 >= 3:
                run[1] += 1
                continue
            first = i == 0
            if first or run[0] - runs[i - 1][1] - 1 >= 3:
                run[0] -= 1
                if run[0] < 0:
                    grew_left = True
        rows.append(runs)
    off = 1 if grew_left else 0
    out = []
    for runs in rows:
        row = ["."] * (w + 1 + off)
        for a_, b_ in runs:
            for x in range(a_ + off, b_ + off + 1):
                row[x] = "#"
        out.append("".join(row))
    return out


def narrow_openings(gl):
    """Rows where a paper run between ink is 1 px wide: a 2 px opening the bold closed."""
    found = []
    for y, r in enumerate(gl):
        s = r.strip(".")
        runs = [len(p) for p in s.split("#") if p]
        if 1 in runs:
            found.append(y)
    return found


# Bold drawn by hand where widening closes an opening. Full ink parts, the
# glyph's whole advance less its 2 px of spacing.
def bold_drawings(B, S):
    H = {}

    def put(ch, gl):
        H[ord(ch) if isinstance(ch, str) else ch] = gl

    q = S[ord('"')]
    one = [r[:2] for r in q]
    w3 = [("###" if r[:2] == "##" else "...") for r in one]
    put('"', beside(w3, w3, 2))
    k = BOLD_ACCENTS
    put("`", g(CAP, "\n".join(k["grave"])))
    put("´", g(CAP, "\n".join(k["acute"])))
    put("¨", g(CAP, "\n".join(k["dieresis"])))
    put("~", g(12, "\n".join(k["tilde"])))
    put("¸", g(BASE, "\n".join(k["cedilla"])))
    for ch in OPEN_BOLD:
        put(ch, embolden_open(S[ord(ch)]))
    put("£", g(CAP, """
...#####..
..########
..###..###
..###.....
..###.....
..###.....
#######...
#######...
..###.....
..###.....
..###.....
..###.....
#########.
#########.
"""))
    put("¤", g(9, """
###....###
.########.
.###..###.
.###..###.
.###..###.
.###..###.
.########.
###....###
"""))
    ring = """
..##############..
.################.
###............###
###............###
{}
###............###
###............###
.################.
..##############..
"""
    put("©", g(CAP, ring.format("""
###...#######..###
###..########..###
###..###.......###
###..###.......###
###..###.......###
###..###.......###
###..########..###
###...#######..###""".strip())))
    put("®", g(CAP, ring.format("""
###..######....###
###..#######...###
###..###..###..###
###..###..###..###
###..#######...###
###..######....###
###..###..###..###
###..###..###..###""".strip())))
    o = ".######.\n########\n###..###\n###..###\n########\n.######."
    put("°", g(CAP, o))
    put("º", g(CAP, o + "\n........\n........\n########\n########"))
    put("ª", g(CAP, ".#######\n########\n###..###\n###..###\n########\n.#######"
                    "\n........\n........\n########\n########"))
    put("ß", g(CAP, """
..#####..
.#######.
###...###
###...###
###..###.
###..###.
###...###
###...###
###...###
###...###
###...###
###...###
###..####
###..###.
"""))
    dollar = embolden(S[ord("S")])
    a, b = ink_cols(dollar)
    mid = a + (b - a + 1) // 2 - 1
    dollar = overlay(dollar, ["###", "###"], mid, CAP - 2)
    dollar = overlay(dollar, ["###", "###"], mid, BASE)
    put("$", dollar)
    put("\u2026", g(16, "###..###..###\n###..###..###"))
    return H


# Glyphs whose bold keeps every 2 px opening by widening each stroke away
# from it (embolden_open).
OPEN_BOLD = "²¶«»¼½¾\u2122\ufffd"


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


def strip_spacing(rows):
    return [r[:-SPACE_AFTER] for r in rows]


def write(path, style, glyphs):
    out = [header(style)]
    for cp in CHARSET:
        rows = glyphs[cp]
        assert len(rows) == LINE, (hex(cp), len(rows))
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--redraw", help="glyphs to rebuild in both files: a,b,U+00E9")
    ap.add_argument("--check", action="store_true", help="report bold openings, write nothing")
    args = ap.parse_args()
    redraw = parse_redraw(args.redraw)

    meta, existing = parse(STANDARD)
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

    bmeta, bexisting = parse(BOLD_FILE)
    B = {}
    if bmeta.get("line") == str(LINE):
        B = {cp: strip_spacing(r) for cp, r in bexisting.items() if cp not in redraw}
    built = {cp: embolden(S[cp]) for cp in CHARSET}
    hand = bold_drawings(built, S)
    built.update(hand)
    for cp, (base, accent) in ACCENTED.items():
        hand[cp] = accented(built, base, accent, BOLD_ACCENTS)
    for cp in CHARSET:
        if cp not in B:
            B[cp] = hand.get(cp, built[cp])

    if args.check:
        for cp in CHARSET:
            rows = narrow_openings(B[cp])
            if rows and not narrow_openings(S[cp]):
                print(f"U+{cp:04X} {chr(cp)}: 1 px openings in bold rows {rows}")
        return
    write(STANDARD, "Standard", S)
    write(BOLD_FILE, "Bold", B)


if __name__ == "__main__":
    main()
