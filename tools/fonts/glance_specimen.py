#!/usr/bin/env python3
"""Specimens of the Glance draft (fonts/drafts/glance/), for the Figma round.

  python3 tools/fonts/glance_specimen.py OUT_DIR

writes specimen-a.png and specimen-b.png (each weight: the whole set at the
panel's pixels, the set at 4x on a pixel grid, then sample lines at the
panel's pixels) and compare-ab.png (the sample lines in A, then B, then
Compact's Standard for scale). The actual-size parts are pure black and
white; only the 4x grid's lines and its metric lines are gray.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import grid_font  # noqa: E402
import sample_text  # noqa: E402

SAMPLES = [
    "Dentist  Lunch w Sam  Standup  Gym",
    "Flight to Denver  Call mom  Haircut 3:30p",
    "Book club & wine  Kim's party  Pay rent/bills",
    "Farmers market (Elm St), 10:30-12:00",
    "The quick brown fox jumps over the lazy dog.",
    "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG",
    "0123456789  minimum  HHOHHOHH  villa wavy kicks",
]
GAP = 10


def zoom(rows, k, font, grid=True):
    """Each pixel k x k, black ink; gray pixel grid and metric lines."""
    m = font.meta
    line = font.line
    asc = int(m["ascent"])
    metric = {asc, asc - int(m["xheight"]), asc - int(m["caps"])}
    w = max(len(r) for r in rows)
    out = []
    for y, r in enumerate(rows):
        r = r + [False] * (w - len(r))
        for i in range(k):
            o = []
            for px in r:
                for j in range(k):
                    if px:
                        o.append(0)
                    elif grid and i == 0 and (y % line) in metric:
                        o.append(110)
                    elif grid and (i == 0 or j == 0):
                        o.append(215)
                    else:
                        o.append(255)
            out.append(o)
    return out


def tones(rows):
    return [[0 if px else 255 for px in r] for r in rows]


def stack(parts):
    w = max(len(p[0]) for p in parts if p) + 2 * GAP
    out = [[255] * w for _ in range(GAP)]
    for p in parts:
        for r in p:
            out.append([255] * GAP + r + [255] * (w - GAP - len(r)))
        out += [[255] * w for _ in range(GAP)]
    return out


def set_rows(font, lines):
    return [sample_text.set_line(font, t) for t in lines]


def block(font, lines, sep=3):
    out = []
    for rows in set_rows(font, lines):
        out += rows
        out += [[False] for _ in range(sep)]
    w = max(len(r) for r in out)
    return [r + [False] * (w - len(r)) for r in out]


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    fonts = {w: grid_font.load(os.path.join(grid_font.FONTS, "drafts", "glance", w + ".txt")) for w in "ab"}
    for w, f in fonts.items():
        cps = [c for c in sorted(f.glyphs) if c not in (0x20, 0xFFFD)]
        halves = [" ".join(chr(c) for c in cps[i:i + 24]) for i in range(0, len(cps), 24)]
        title = {"a": "Glance A: 1 px stems", "b": "Glance B: 2 px stems"}[w]
        parts = [
            tones(block(f, [title])),
            tones(block(f, [" ".join(chr(c) for c in cps)])),
            zoom(block(f, halves, sep=0), 4, f),
            tones(block(f, SAMPLES)),
        ]
        path = os.path.join(out_dir, "specimen-%s.png" % w)
        grid_font.write_gray_png(path, stack(parts))
        print("wrote", path)
    compact = grid_font.load("compact/standard")
    parts = []
    for name, f in (("A", fonts["a"]), ("B", fonts["b"]), ("Compact", compact)):
        parts.append(tones(block(f, [name + ":"] + SAMPLES[:4])))
    path = os.path.join(out_dir, "compare-ab.png")
    grid_font.write_gray_png(path, stack(parts))
    print("wrote", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
