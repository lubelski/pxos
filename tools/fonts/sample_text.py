#!/usr/bin/env python3
"""Set sample text in the pixel fonts as a PNG, straight from their grid files
(no build), to judge spacing in words and compare fonts line for line.

  python3 tools/fonts/sample_text.py OUT.png thin classic         # each line in Thin, then Classic
  python3 tools/fonts/sample_text.py OUT.png --scale 4 compact/bold
  python3 tools/fonts/sample_text.py OUT.png --text "Memos (3)" block
  python3 tools/fonts/sample_text.py OUT.png --sheet --scale 10 --grid thin
  python3 tools/fonts/sample_text.py --check compact               # no PNG

A FONT is a set (its Standard), set/style (thin/bold) or a grid file's path.
Every sample line is set in each font in turn. --sheet draws every glyph of
the first font instead, in rows. --scale N draws each pixel N x N (1, the
panel's own pixels, by default); --grid, at 4 or more, draws the pixel grid
and the baseline, x-height and cap height. Kerning pairs in a grid apply.
--check prints, for each font, glyphs with pinches (ink touching ink in the
next row only at a corner) and the glyphs of each advance width.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import grid_font  # noqa: E402

SAMPLES = [
    "Hamburgefonstiv",
    "The quick brown fox jumps over the lazy dog.",
    "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG!",
    "Call Dana at 3:45 (re: #12) - 100% @ $6.78?",
    "0123456789 \"quoted\" 'single' a+b=c; 2*3 / 4",
    "minimum nnonnonn HHOHHOHH villa wavy kicks",
    "AVAWAY Wave NoW XYZ MIX; 1/2 = 50% & $7.40*",
    "Tasks: buy milk, call Sam; Memos (3) / Sync",
]
MARGIN = 8
GAP = 6


def set_line(font, text):
    """Rows of booleans: the text set in the font, kerning applied."""
    places, x, prev = [], 0, None
    for ch in text:
        cp = ord(ch)
        g = font.glyph(cp)
        if g is None:
            continue
        if prev is not None:
            x += font.kerns.get((prev, cp), 0)
        places.append((max(0, x), g))
        x += len(g[0])
        prev = cp
    width = max([x] + [px + len(g[0]) for px, g in places])
    rows = [[False] * width for _ in range(font.line)]
    for px, g in places:
        for y, row in enumerate(g[:font.line]):
            for gx, c in enumerate(row):
                if c == "#":
                    rows[y][px + gx] = True
    return rows


def sheet_lines(font, per=24):
    cps = [c for c in sorted(font.glyphs) if c not in (0x20, 0xFFFD)]
    return [" ".join(chr(c) for c in cps[i:i + per]) for i in range(0, len(cps), per)]


def page(blocks):
    """blocks: (font, rows). Stacked, left aligned, GAP px apart."""
    width = max(len(r[0]) for _, r in blocks if r and r[0]) + 2 * MARGIN
    out = [[False] * width for _ in range(MARGIN)]
    marks = []
    for font, rows in blocks:
        marks.append((len(out), font))
        for r in rows:
            out.append([False] * MARGIN + r + [False] * (width - MARGIN - len(r)))
        out += [[False] * width for _ in range(GAP)]
    out += [[False] * width for _ in range(MARGIN - GAP)]
    return out, marks


def draw(rows, marks, scale, grid):
    metric = set()
    if grid and scale >= 4:
        for top, font in marks:
            m = font.meta
            try:
                asc = int(m["ascent"])
                for k in ("ascent", "xheight", "caps"):
                    metric.add(top + asc - (0 if k == "ascent" else int(m[k])))
            except (KeyError, ValueError):
                pass
    out = []
    for y, r in enumerate(rows):
        for i in range(scale):
            line = []
            for px in r:
                for j in range(scale):
                    if px:
                        v = 0
                    elif grid and scale >= 4 and i == 0 and y in metric:
                        v = 120
                    elif grid and scale >= 4 and (i == 0 or j == 0):
                        v = 215
                    else:
                        v = 255
                    line.append(v)
            out.append(line)
    return out


def pinches(rows):
    n, h, w = 0, len(rows), len(rows[0])

    def ink(x, y):
        return 0 <= x < w and 0 <= y < h and rows[y][x] == "#"

    for y in range(h - 1):
        for x in range(w):
            if ink(x, y):
                for dx in (-1, 1):
                    if ink(x + dx, y + 1) and not ink(x, y + 1) and not ink(x + dx, y):
                        n += 1
    return n


def check(font):
    print("%s: %s" % (font.name, ", ".join("%s %s" % kv for kv in font.meta.items())))
    bad = {chr(c): pinches(g) for c, g in sorted(font.glyphs.items()) if pinches(g)}
    print("  pinches (corner-only contacts): %s" % (" ".join("%s:%d" % kv for kv in bad.items()) or "none"))
    widths = {}
    for c, g in sorted(font.glyphs.items()):
        if c < 0x250:
            widths.setdefault(len(g[0]), []).append(chr(c))
    for w, cs in sorted(widths.items()):
        print("  advance %2d: %s" % (w, "".join(cs)))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("out", nargs="?", help="the PNG to write")
    ap.add_argument("fonts", nargs="+", metavar="FONT")
    ap.add_argument("--scale", type=int, default=1)
    ap.add_argument("--grid", action="store_true", help="pixel grid and metric lines (scale 4 or more)")
    ap.add_argument("--sheet", action="store_true", help="every glyph of the first font")
    ap.add_argument("--text", action="append", help="a sample line in place of the built-in ones")
    ap.add_argument("--check", action="store_true", help="print pinches and advance widths; no PNG")
    a = ap.parse_intermixed_args()
    if a.check:
        names = ([a.out] if a.out else []) + a.fonts
        for f in names:
            check(grid_font.load(f))
        return 0
    if not a.out or not a.out.endswith(".png"):
        ap.error("the first argument is the PNG to write")
    fonts = [grid_font.load(f) for f in a.fonts]
    blocks = []
    if a.sheet:
        blocks = [(fonts[0], set_line(fonts[0], t)) for t in sheet_lines(fonts[0])]
    else:
        for text in a.text or SAMPLES:
            blocks += [(f, set_line(f, text)) for f in fonts]
    rows, marks = page(blocks)
    grid_font.write_gray_png(a.out, draw(rows, marks, a.scale, a.grid))
    print("wrote %s (%d x %d)" % (a.out, len(rows[0]) * a.scale, len(rows) * a.scale))
    return 0


if __name__ == "__main__":
    sys.exit(main())
