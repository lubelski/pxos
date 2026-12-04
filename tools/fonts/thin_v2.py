#!/usr/bin/env python3
"""Thin v2: the drawing of the glyphs the basic set lacked, the accent kit,
and the Bold, written into fonts/thin/standard.txt and bold.txt.

An authoring aid, as classic_v2.py is for Classic, and built on its helpers:
Thin has Classic's metrics, so the grids line up row for row. The grids in
fonts/thin/ are the source. It never changes a glyph already in
standard.txt, so a glyph edited there by hand keeps the edit; it adds the
ones that are missing (the drawings below, then the accented letters, built
from a base and an accent of the kit). Bold is built from Standard for every
glyph bold.txt lacks (all of them while bold.txt is not Thin v2's), then the
drawings in bold_drawings() replace what the build would give.
`--redraw U+00E9,¤` rebuilds those glyphs (ones this tool draws) in both files.

The kit (docs/fonts.md, Thin): Classic's metrics, a 33 px line, baseline
under row 27, capitals 21 (rows 6-26), x-height 15 (rows 12-26). Stems 2 px,
bars 2 rows, 3 px after every glyph. Bowls step in 2, 1, 0 at the x-height
and 3, 2, 1, 0 at the cap height. Diagonals at 1:1 with 3 px rows, or 1:2
and 1:3 with 2 px rows. Dots 2 x 2. No overshoot.

Accents are Classic v2's, drawn with Thin's pen: 4 rows tall with 2 rows of
paper under them, over a capital in rows 0-3 and over a small letter in rows
6-9 (i's dot is rows 8-9), centered on the letter's ink. The ring is a 6 x 7
o over a small letter; on a capital its lower part is the A's own top. The
cedilla is a stem turning left at 1:1, under the letter's middle.

Bold: the regular with every row's ink 1 px wider to the right, so stems are
3 px, as round 1's Thin Bold, bars stay 2 rows and every glyph is 1 px wider;
where that would close an opening the glyph is built otherwise
(bold_drawings), with Classic v2's rules.

Usage: python3 tools/fonts/thin_v2.py [--redraw chars] [--check]
then ./scripts/generate_fonts.sh.

This project's own drawing, under its MIT License (LICENSE). Nothing here is
traced from or derived from any other font's glyphs.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from classic_v2 import (  # noqa: E402  Thin shares Classic's metrics and grid helpers.
    BASE, CAP, CHARSET, LINE, X, beside, blank, circled, closed_openings, embolden,
    embolden_open, embolden_stems, fraction, g, ink_cols, ink_rows, mirror, mirrored_bold,
    overlay, pad_left, parse, parse_redraw, rot180, shift, slashed, strip_spacing,
    transpose_at, width)
import classic_v2  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STANDARD = os.path.join(ROOT, "fonts", "thin", "standard.txt")
BOLD_FILE = os.path.join(ROOT, "fonts", "thin", "bold.txt")
MARK = "# Thin v2:"
SPACE_AFTER = 3
K = 1  # Bold's growth, px

DOT = ["##", "##"]


def header(style):
    return f"""# {style}, the Thin family: one of the system's pixel fonts (docs/fonts.md).
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
#
# Each glyph is "glyph U+XXXX" and then 33 rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row 27 (the
# 27th row). A row's width is the glyph's advance, its blank columns on
# the right included. Edit a glyph here, then run scripts/generate_fonts.sh.
{MARK} round 2's drawing. tools/fonts/thin_v2.py drew the glyphs the
# basic set lacked, the accented letters and the Bold; it never overwrites a
# glyph here.

font: {style}
line: {LINE}
ascent: {classic_v2.ASCENT}
caps: {classic_v2.CAPS}
xheight: {classic_v2.XH}
descent: {classic_v2.DESCENT}
fallback: U+FFFD
"""


def diagonal(rows, top, x0, step, pen):
    """A 1:1 stroke, `pen` px rows, from (x0, top) moving `step` px a row."""
    return [(top + i, x0 + i * step, pen) for i in range(rows)]


def plot(w, top, marks):
    gl = blank(w)
    for y, x, n in marks:
        gl = overlay(gl, ["#" * n], x, y)
    return gl


# Superscript figures: 7 x 15, rows 6-20, the regular pen.
SUP = {
    "1": "..##...\n.###...\n####...\n..##...\n..##...\n..##...\n..##...\n..##..."
         "\n..##...\n..##...\n..##...\n..##...\n..##...\n#######\n#######",
    "2": ".#####.\n#######\n##...##\n.....##\n.....##\n....###\n...###.\n..###.."
         "\n.###...\n###....\n##.....\n##.....\n##.....\n#######\n#######",
    "3": "######.\n#######\n.....##\n.....##\n.....##\n.....##\n..#####\n..#####"
         "\n.....##\n.....##\n.....##\n.....##\n.....##\n#######\n######.",
    "4": "##...##\n##...##\n##...##\n##...##\n##...##\n##...##\n#######\n#######"
         "\n.....##\n.....##\n.....##\n.....##\n.....##\n.....##\n.....##",
}
FRACTIONS = {"¼": ("1", "4"), "½": ("1", "2"), "¾": ("3", "4")}

CIRCLED_C = """
..#########
.##########
###........
##.........
##.........
##.........
##.........
##.........
###........
.##########
..#########""".split()
CIRCLED_R = """
#########..
##########.
##......###
##.......##
##......###
##########.
#########..
##...###...
##....###..
##.....###.
##......###""".split()


# ---------- the new drawings (Standard) ----------

def drawings(S):
    """S: the Standard glyphs so far, by code point. Returns new ones by code point."""
    D = {}

    def put(ch, gl):
        D[ord(ch) if isinstance(ch, str) else ch] = gl

    # < and >: 1:1 with 3 px rows, centred on the math axis (rows 17-18, as +).
    lt = diagonal(6, 12, 6, -1, 3) + diagonal(6, 18, 0, 1, 3)
    put("<", plot(9, 0, lt))
    put(">", mirror(D[ord("<")]))
    # Brackets and braces span the parentheses' rows, 5 to 31.
    put("[", g(5, "#####\n" * 2 + "##...\n" * 23 + "#####\n" * 2))
    put("]", mirror(D[ord("[")]))
    put("\\", mirror(S[ord("/")]))
    put("^", g(CAP, "..####..\n..####..\n.##..##.\n.##..##.\n##....##\n##....##"))
    put("_", g(29, "###########\n" * 2))
    put("{", g(5, """
....###
...####
..###..
..##...
..##...
..##...
..##...
..##...
..##...
..##...
..##...
.###...
###....
##.....
###....
.###...
..##...
..##...
..##...
..##...
..##...
..##...
..##...
..##...
..###..
...####
....###
"""))
    put("}", mirror(D[ord("{")]))
    put("|", g(5, "##\n" * 27))
    put("~", g(16, "\n".join(ACCENTS["tilde"])))
    put(0xA0, blank(width(S[0x20])))
    put("¡", rot180(S[ord("!")], X))
    c = S[ord("c")]
    a, b = ink_cols(c)
    cx = a + (b - a + 1) // 2 - 1
    cent = overlay(c, ["##"] * 2, cx, X - 2)
    cent = overlay(cent, ["##"] * 2, cx, BASE)
    put("¢", cent)
    put("£", g(CAP, """
.....####..
....######.
...###..###
...##....##
...##......
...##......
...##......
...##......
...##......
########...
########...
...##......
...##......
...##......
...##......
...##......
...##......
...##......
...##......
###########
###########
"""))
    put("¤", g(13, """
###.....###
.###...###.
..#######..
..#######..
..##...##..
..##...##..
..##...##..
..#######..
..#######..
.###...###.
###.....###
"""))
    Y = S[ord("Y")]
    bar = ["." + "#" * (ink_cols(Y)[1] - 1)] * 2
    put("¥", overlay(overlay(Y, bar, 0, 18), bar, 0, 22))
    put("¦", g(5, "##\n" * 11 + "..\n" * 5 + "##\n" * 11))
    put("§", g(CAP, """
..#########
.##########
###........
##.........
##.........
###........
.#########.
###########
##.......##
##.......##
##.......##
##.......##
##.......##
###########
.#########.
........###
.........##
.........##
........###
##########.
#########..
"""))
    put("¨", g(CAP + 2, "\n".join(ACCENTS["dieresis"])))
    put("`", g(CAP, "\n".join(ACCENTS["grave"])))
    put("´", g(CAP, "\n".join(ACCENTS["acute"])))
    put("©", circled(S[ord("O")], CIRCLED_C))
    put("®", circled(S[ord("O")], CIRCLED_R))
    small_o = ".#####.\n#######\n##...##\n##...##\n##...##\n#######\n.#####."
    put("º", g(CAP, small_o + "\n.......\n.......\n#######\n#######"))
    small_a = ".######\n#######\n##...##\n##...##\n##...##\n#######\n.######"
    put("ª", g(CAP, small_a + "\n.......\n.......\n#######\n#######"))
    single_l = plot(6, 0, diagonal(4, 15, 3, -1, 3) + diagonal(4, 19, 0, 1, 3))
    put(0x2039, single_l)
    put(0x203A, mirror(single_l))
    put("«", beside(single_l, single_l, 0))
    put("»", beside(mirror(single_l), mirror(single_l), 0))
    put("¬", g(16, "###########\n" * 2 + ".........##\n" * 3))
    put(0xAD, S[ord("-")])
    put("¯", g(CAP, "#########\n" * 2))
    put("°", g(CAP, small_o))
    plus = S[ord("+")]
    pa, pb = ink_cols(plus)
    pm = blank(pb - pa + 1)
    for y in range(8, 20):
        pm = overlay(pm, ["##"], (pb - pa + 1) // 2 - 1, y)
    pm = overlay(pm, ["#" * (pb - pa + 1)] * 2, 0, 13)
    pm = overlay(pm, ["#" * (pb - pa + 1)] * 2, 0, 24)
    put("±", pm)
    put("¹", g(CAP, SUP["1"]))
    put("²", g(CAP, SUP["2"]))
    put("³", g(CAP, SUP["3"]))
    for ch, (n, d_) in FRACTIONS.items():
        put(ch, fraction(SUP[n].split(), SUP[d_].split(), 2))
    u = S[ord("u")]
    mu = list(u)
    for y in range(BASE - 3, BASE):
        row = list(u[y])
        first = row.index("#")
        for x in range(0, first):
            row[x] = "#"
        mu[y] = "".join(row)
    for y in range(BASE, LINE):
        mu[y] = "##".ljust(width(u), ".")
    put("µ", mu)
    put("¶", g(CAP, """
..##########
.###########
#######...##
#######...##
#######...##
#######...##
#######...##
#######...##
.######...##
..#####...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
.....##...##
"""))
    put("·", g(17, "\n".join(DOT)))
    put("¸", g(BASE, "\n".join(ACCENTS["cedilla"])))
    put("¿", rot180(S[ord("?")], X))
    A, E = S[ord("A")], S[ord("E")]
    mid = (ink_cols(A)[1] + 1) // 2
    ae = [r[:mid] for r in A]
    put("Æ", overlay(ae, [r[:ink_cols(E)[1] + 1] for r in E], mid, 0))
    put("Ð", overlay(pad_left(S[ord("D")], 2), ["#######"] * 2, 0, 15))
    xm = diagonal(9, 14, 0, 1, 3) + diagonal(9, 14, 8, -1, 3)
    put("×", plot(11, 0, xm))
    put("Ø", slashed(S[ord("O")], CAP + 2, BASE - 3, 2))
    P = S[ord("P")]
    thorn = blank(width(P))
    for y in range(CAP, BASE):
        thorn[y] = "##" + "." * (width(P) - 2)
    for y in range(CAP, CAP + 12):
        thorn = overlay(thorn, [P[y]], 0, y + 4)
    put("Þ", thorn)
    put("ß", g(CAP, """
..#######..
.#########.
###.....###
##.......##
##.......##
##......###
##..######.
##..#####..
##..######.
##......###
##.......##
##.......##
##.......##
##.......##
##.......##
##.......##
##.......##
##.......##
##......###
##..######.
##..#####..
"""))
    a_, e = S[ord("a")], S[ord("e")]
    stem = ink_cols(a_)[1] - 1
    ae_l = overlay(a_, e, stem, 0)
    for y in range(X, X + 2):
        r = ae_l[y]
        lo, hi = r.index("#"), r.rindex("#")
        ae_l[y] = r[:lo] + "#" * (hi - lo + 1) + r[hi + 1:]
    put("æ", ae_l)
    d = S[ord("d")]
    put("ð", overlay(d, ["###"] * 2, ink_cols(d)[1] - 1 - 3, CAP + 1))
    div = g(17, "##########\n" * 2)
    div = overlay(div, DOT, 4, 13)
    put("÷", overlay(div, DOT, 4, 21))
    put("ø", slashed(S[ord("o")], X + 2, BASE - 3, 2))
    p = S[ord("p")]
    thorn_l = list(p)
    for y in range(CAP, X):
        thorn_l[y] = "##".ljust(width(p), ".")
    put("þ", thorn_l)
    put(0x2013, g(17, "###########\n" * 2))
    put(0x2014, g(17, "#########################\n" * 2))
    comma = S[ord(",")]
    rq = shift(comma, CAP - ink_rows(comma)[0])
    lq = rot180(comma, CAP)
    put(0x2018, lq)
    put(0x2019, rq)
    put(0x201A, comma)
    put(0x201C, beside(lq, lq, 3))
    put(0x201D, beside(rq, rq, 3))
    put(0x201E, beside(comma, comma, 3))
    put(0x2022, g(15, "..###..\n.#####.\n#######\n#######\n#######\n.#####.\n..###.."))
    put(0x2026, g(25, "##...##...##\n##...##...##"))
    euro = pad_left(S[ord("C")], 2)
    euro = overlay(euro, ["##########"] * 2, 0, 13)
    put("€", overlay(euro, ["##########"] * 2, 0, 18))
    put("™", g(CAP, """
########...#########.
########...##########
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
...##......##..##..##
"""))
    head = diagonal(4, 13, 7, 1, 3) + diagonal(4, 19, 10, -1, 3)
    right = plot(13, 0, head + [(17, 0, 13), (18, 0, 13)])
    put(0x2192, right)
    put(0x2190, mirror(right))
    up = transpose_at(mirror(right), X)
    put(0x2191, up)
    put(0x2193, rot180(up, X))
    put(0x2212, g(17, "###########\n" * 2))
    tri = g(X, "\n".join("#" * w for w in list(range(2, 10)) + list(range(8, 1, -1))))
    put(0x25B6, tri)
    put(0x25C0, mirror(tri))
    up_t = transpose_at(D[0x25C0], 15)
    put(0x25B2, up_t)
    put(0x25BC, rot180(up_t, 15))
    return D


# ---------- the accent kit ----------
# Classic v2's shapes with Thin's pen: each stroke 1 px thinner.

ACCENTS = {
    "grave": ["###...", ".###..", "..###.", "...###"],
    "acute": ["...###", "..###.", ".###..", "###..."],
    "circumflex": ["..####..", ".######.", "###..###", "##....##"],
    "caron": ["##....##", "###..###", ".######.", "..####.."],
    "tilde": [".####....##", "######...##", "##...######", "##....####."],
    "dieresis": ["##...##", "##...##"],
    "ring": [".####.", "######", "##..##", "##..##", "##..##", "######", ".####."],
    "cedilla": ["..##", "..##", ".###", "###.", "##.."],
}
# Bold's: each stroke 1 px wider, outward where the accent has an opening.
BOLD_ACCENTS = {
    "grave": ["####...", ".####..", "..####.", "...####"],
    "acute": ["...####", "..####.", ".####..", "####..."],
    "circumflex": ["..######..", ".########.", "####..####", "###....###"],
    "caron": ["###....###", "####..####", ".########.", "..######.."],
    "tilde": [".#####....###", "#######...###", "###...#######", "###....#####."],
    "dieresis": [".##...##.", "###...###"],
    "ring": [".######.", "########", "###..###", "###..###", "###..###", "########", ".######."],
    "cedilla": ["..###", "..###", ".####", "####.", "###.."],
}
ACCENTED = classic_v2.ACCENTED


# Over i and I the accents are narrowed to the letter, as Classic's are
# (classic_v2.py, I_ACCENTS), with Thin's pen.
I_ACCENTS = {
    "grave": ["##.", "##.", ".##", ".##"],
    "acute": [".##", ".##", "##.", "##."],
    "circumflex": ["..##..", ".####.", "##..##"],
    "dieresis": ["##..##", "##..##"],
}
BOLD_I_ACCENTS = {
    "grave": ["###.", "###.", ".###", ".###"],
    "acute": [".###", ".###", "###.", "###."],
    "circumflex": ["..####..", ".######.", "###..###"],
    "dieresis": ["###..###", "###..###"],
}


def accented(S, base_ch, accent, kit=ACCENTS, stem_w=2):
    if base_ch in ("ı", "I") and accent in I_ACCENTS:
        kit = dict(kit, **(BOLD_I_ACCENTS if kit is BOLD_ACCENTS else I_ACCENTS))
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
        stem = len(part[0]) - stem_w  # the stem's first column in the part
        x = a + (bw - stem_w) // 2 - stem
        return overlay(base, part, max(x, 0), BASE)
    capital = base_ch.isupper()
    if accent == "ring" and capital:
        # The ring's upper part; its lower part is the A's own top.
        top = part[:5]
        x = a + (bw - pw + 1) // 2
        return overlay(base, top, x, 1)
    bottom = 3 if capital else CAP + 3  # the accent's last row: 3, or 9 as i's dot
    y = bottom - len(part) + 1
    if pw > bw:
        grown = pad_left([r[a:b + 1] for r in base], (pw - bw) // 2)
        grown = [r.ljust(pw, ".") for r in grown]
        return overlay(grown, part, 0, y)
    x = a + (bw - pw + 1) // 2
    return overlay(base, part, x, y)


# ---------- Bold ----------

def mirrored_even_bold(gl, stems, k=K):
    """mirrored_bold (classic_v2.py) for a glyph that mirrors about the line
    between its two middle columns, as Thin's M, W and w do: the left half
    made bold, then set beside its mirror image."""
    w = ink_cols(gl)[1] + 1
    if w % 2:
        return mirrored_bold(gl, stems, k)
    half = [r[:w // 2] for r in gl]
    left = embolden_stems(half, stems, k) if stems else embolden(half, k)
    lw = w // 2 + k
    left = [r.ljust(lw, ".")[:lw] for r in left]
    return [r + r[::-1] for r in left]


def bold_drawings(S):
    H = {}

    def put(ch, gl):
        H[ord(ch) if isinstance(ch, str) else ch] = gl

    k = BOLD_ACCENTS
    put("`", g(CAP, "\n".join(k["grave"])))
    put("´", g(CAP, "\n".join(k["acute"])))
    put("¨", g(CAP + 2, "\n".join(k["dieresis"])))
    put("~", g(16, "\n".join(k["tilde"])))
    put("¸", g(BASE, "\n".join(k["cedilla"])))
    for ch in OPEN_BOLD:
        put(ch, embolden_open(S[ord(ch)], K))
    for ch, stems in STEM_BOLD.items():
        put(ch, embolden_stems(S[ord(ch)], stems, K))
    for ch, stems in MIRRORED_BOLD.items():
        put(ch, mirrored_even_bold(S[ord(ch)], stems, K))
    for ch, (n, d_) in FRACTIONS.items():
        put(ch, fraction(embolden(SUP[n].split(), K), embolden(SUP[d_].split(), K), 3))
    put("©", circled(embolden(S[ord("O")], K), embolden(CIRCLED_C, K)))
    put("®", circled(embolden(S[ord("O")], K), embolden(CIRCLED_R, K)))
    put("Ø", slashed(embolden(S[ord("O")], K), CAP + 2, BASE - 3, 2))
    put("ø", slashed(embolden(S[ord("o")], K), X + 2, BASE - 3, 2))
    # ß: where a bowl's bar comes back 2 px from the stem, the bar moves
    # 1 px right with the stem, keeping the gap.
    sz = S[ord("ß")]
    bsz = embolden(sz, K)
    for y, r in enumerate(sz):
        if r.startswith("##..#"):
            bsz[y] = "###.." + r[4:]
    put("ß", bsz)
    put("…", g(25, "###...###...###\n###...###...###"))
    # %: rings with 3 px sides around 2 px of paper, and the regular's 1:2
    # slash with 3 px rows, 2 px or more clear of each.
    ring = [".######.", "########", "###..###", "###..###", "###..###", "###..###",
            "########", ".######."]
    pct = overlay(overlay(blank(21), ring, 0, CAP), ring, 13, 19)
    for r in range(CAP, BASE):
        pct = overlay(pct, ["###"], 14 - (r - CAP) // 2, r)
    put("%", pct)
    # ™: T and M with 3 px stems, M's gaps kept at 2.
    put("™", g(CAP, "#########...###########.\n#########...############\n"
                    + "...###.....###..###..###\n" * 9))
    return H


# Glyphs whose bold widens each stroke away from its neighbours
# (embolden_open): their parts are separate marks, 2 to 3 px apart.
OPEN_BOLD = '"«»£¤ªº°¹²³¶‹›“”„'
# Glyphs whose diagonal leaves a stem at a narrow angle: stems thickened in
# place (embolden_stems), the stems' columns in the regular.
STEM_BOLD = {"N": [(0, 1), (12, 13)], "K": [(0, 1)], "k": [(0, 1)]}
# Glyphs that mirror about their middle, made bold by halves.
MIRRORED_BOLD = {"M": [(0, 1)], "W": [], "w": []}


# ---------- files ----------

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


def marked(path):
    return os.path.exists(path) and any(line.startswith(MARK) for line in open(path, encoding="utf-8"))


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

    B = {}
    if marked(BOLD_FILE):
        _, bexisting, _ = parse(BOLD_FILE)
        B = {cp: strip_spacing(r) for cp, r in bexisting.items() if cp not in redraw}
    built = {cp: embolden(S[cp], K) for cp in CHARSET}
    hand = bold_drawings(S)
    built.update(hand)
    for cp, (base, accent) in ACCENTED.items():
        hand[cp] = accented(built, base, accent, BOLD_ACCENTS, 3)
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
