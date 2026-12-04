#!/usr/bin/env python3
"""Diagonal step audit: find the straight diagonal edges in the pixel fonts and
score how evenly they step.

  python3 tools/fonts/diagonal_audit.py                  # every font: counts and flagged glyphs
  python3 tools/fonts/diagonal_audit.py thin compact/bold
  python3 tools/fonts/diagonal_audit.py --tsv out.tsv    # every glyph with a diagonal, worst first
  python3 tools/fonts/diagonal_audit.py --dump classic /  # one glyph's diagonal edges

A FONT is a set (its Standard and Bold), set/style or a grid file's path;
the default is every set's Standard and Bold and the display digits.

The measure. Each glyph is scanned row by row, and for shallow strokes column
by column. Every left and every right edge of ink is followed from row to
row while it moves at most 1 px, so a track runs straight through joins (the
outer edges of a V reach its tip). A font drawn on 2 x 2 blocks is measured
on its blocks. A diagonal is a stretch of one track that moves one way only,
has at least three whole runs (rows at one position) between its two end
runs, and is a digital straight line (within a band under 1 px of some
straight line). Runs that grow or shrink steadily by a factor of two or more
(1,1,2,9) are a curve easing into a stem and are left out, as are bends. On
each diagonal edge, the two end runs dropped:

- run spread: longest run minus shortest; 0 is every step the same height.
- thick spread: in each step, the rows wider than the stroke's narrowest
  row; the spread of that count across steps. Steps where the stroke has
  merged with another are skipped.
- score = run spread + thick spread. A glyph takes its worst edge. 0 is
  even, 1 one kind of irregularity, 2 or more lumpy.
"""
import argparse
import itertools
import json
import os
import sys
import unicodedata

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import grid_font  # noqa: E402


def block_size(glyphs):
    for b in (2,):
        ok = True
        for rows in glyphs.values():
            for y, row in enumerate(rows):
                for x, ch in enumerate(row):
                    if rows[y - y % b][x - x % b] != ch:
                        ok = False; break
                if not ok: break
            if not ok: break
        if ok:
            return b
    return 1


def down(rows, b):
    return [row[::b] for row in rows[::b]] if b > 1 else rows


def transpose(rows):
    return ["".join(r[x] for r in rows) for x in range(len(rows[0]))]


def segments(row):
    segs, x = [], 0
    while x < len(row):
        if row[x] == "#":
            s = x
            while x < len(row) and row[x] == "#":
                x += 1
            segs.append((s, x - 1))
        else:
            x += 1
    return segs


def edge_tracks(rows):
    """Tracks of left edges and of right edges, followed row to row.

    An edge in row y links to the same kind of edge in row y+1 when it moves at most
    one pixel and the two segments touch (8-connected). Ambiguity: nearest wins."""
    segs = [segments(r) for r in rows]
    tracks = []
    for side in (0, 1):
        open_ = {}  # (x) -> track for row y
        for y, ss in enumerate(segs):
            new = {}
            prev = open_
            used = set()
            for (l, r) in ss:
                x = (l, r)[side]
                best = None
                for px, tr in prev.items():
                    if abs(px - x) <= 1 and px not in used:
                        pl, pr = tr["seg"]
                        if pl <= r + 1 and l <= pr + 1:
                            if best is None or abs(px - x) < abs(best - x):
                                best = px
                if best is not None:
                    tr = prev[best]; used.add(best)
                    tr["xs"].append(x); tr["seg"] = (l, r); tr["w"].append(r - l + 1)
                else:
                    tr = {"side": "LR"[side], "y0": y, "xs": [x], "seg": (l, r), "w": [r - l + 1]}
                    tracks.append(tr)
                new[x] = tr
            open_ = new
    return tracks


def runs_of(xs):
    out = []
    for k, g in itertools.groupby(xs):
        out.append((k, len(list(g))))
    return out


def windows(tr):
    """Maximal monotone stretches (steps 0 or +-1 of one sign) of a track."""
    xs = tr["xs"]
    out = []
    i = 0
    n = len(xs)
    while i < n - 1:
        j, s = i, 0
        while j < n - 1:
            d = xs[j + 1] - xs[j]
            if d == 0:
                j += 1; continue
            if s == 0:
                s = d
            if d != s:
                break
            j += 1
        if s != 0:
            out.append((i, j, s))
        # restart at the start of the last run of the window, so a turn keeps its run
        k = j
        while k > i and xs[k - 1] == xs[j]:
            k -= 1
        i = max(k, i + 1)
    return out


def cheb_width(xs):
    """min over slope b of (max - min) of x_i - b*i. < 1 means a digital straight line."""
    n = len(xs)
    if n < 2:
        return 0.0
    # Function is convex in b; ternary search over a bracket.
    def f(b):
        r = [x - b * i for i, x in enumerate(xs)]
        return max(r) - min(r)
    lo, hi = -2.0, 2.0
    for _ in range(200):
        m1, m2 = lo + (hi - lo) / 3, hi - (hi - lo) / 3
        if f(m1) <= f(m2):
            hi = m2
        else:
            lo = m1
    b = (lo + hi) / 2
    return f(b), b


def analyse(rows, orient):
    found = []
    for tr in edge_tracks(rows):
        for (i, j, s) in windows(tr):
            xs = tr["xs"][i:j + 1]
            rs = runs_of(xs)
            if len(rs) < 4:          # at least 2 interior runs (3 steps)
                continue
            interior = [n for _, n in rs[1:-1]]
            # Trim to the interior: drop the end runs (cut by stroke ends or turns).
            a = rs[0][1]; b = len(xs) - rs[-1][1]
            core = xs[a:b]
            E, slope = cheb_width(core)
            # Thick rows per step: rows of each interior run wider than the stroke's
            # narrowest row in the core. Steps where the stroke has merged with another
            # (wider than one extra pixel) are left out.
            ws = tr["w"][i:j + 1]
            core_w = ws[a:b]
            wmin = min(core_w)
            thick, pos = [], a
            for _, n in rs[1:-1]:
                seg = ws[pos:pos + n]
                pos += n
                if max(seg) > wmin + 1:
                    continue
                thick.append(sum(1 for w in seg if w > wmin))
            run_spread = max(interior) - min(interior)
            thick_spread = (max(thick) - min(thick)) if len(thick) >= 2 else 0
            kink = 1 if E >= 1 else 0
            found.append({"score": run_spread + thick_spread,
                "run_spread": run_spread, "thick": thick, "thick_spread": thick_spread, "kink": kink,
                "orient": orient, "side": tr["side"], "y0": tr["y0"] + i, "y1": tr["y0"] + j,
                "x0": xs[0], "x1": xs[-1], "dir": s, "runs": [n for _, n in rs],
                "interior": interior, "E": E, "slope": slope,
                "w": tr["w"][i:j + 1],
            })
    return found


def is_curve(runs):
    """Runs that only grow (or only shrink) from end to end, ends included, with the
    interior runs themselves trending by a factor of two or more (1,1,2,9), are a curve
    easing into a flat or a stem, not a lumpy straight stroke. A stem that turns into
    an even slope (9,2,2,2) is not a curve."""
    interior = runs[1:-1]
    inc = all(b >= a for a, b in zip(runs, runs[1:]))
    dec = all(b <= a for a, b in zip(runs, runs[1:]))
    return (inc or dec) and max(interior) >= 2 * min(interior)


def glyph_report(rows):
    res = []
    res += analyse(rows, "rows")
    t = analyse(transpose(rows), "cols")
    # A 45-degree edge shows in both scans; keep it in the row scan only.
    t = [f for f in t if max(f["interior"]) >= 2]
    res += t
    # A diagonal: at least three whole runs between its ends (four steps or more), runs
    # that do not trend like a curve's, and no run more than twice the shortest plus one
    # (a long run among short ones is a flat or a joint, not a slope).
    diag = [f for f in res
            if len(f["interior"]) >= 3
            and not is_curve(f["runs"])
            and max(f["interior"]) <= 2 * min(f["interior"]) + 1
            and f["E"] < 1]   # straight: the edge is a digital line; bends and curves are out
    return diag


def worst(strokes):
    return max(strokes, key=lambda f: (f["score"], f["E"], f["y1"] - f["y0"]))


def audit(name):
    """(font name, block size, [(codepoint, diagonal edges)]) for one font."""
    font = grid_font.load(name)
    b = block_size(font.glyphs)
    found = []
    for cp, rows in sorted(font.glyphs.items()):
        if rows and rows[0]:
            d = glyph_report(down(rows, b))
            if d:
                found.append((cp, d))
    return font.name, b, found


def font_names(args):
    if not args:
        return grid_font.all_fonts()
    out = []
    for a in args:
        if "/" not in a and not a.endswith(".txt"):
            out += [a + "/standard", a + "/bold"]
        else:
            out.append(a)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("fonts", nargs="*", metavar="FONT")
    ap.add_argument("--tsv", help="write every glyph with a diagonal, each font worst first, to this file")
    ap.add_argument("--json", help="write every diagonal edge measured to this file")
    ap.add_argument("--dump", nargs=2, metavar=("FONT", "GLYPH"),
                    help="print one glyph's diagonal edges; GLYPH a character or U+XXXX")
    a = ap.parse_args()

    if a.dump:
        font = grid_font.load(a.dump[0])
        g = a.dump[1]
        cp = int(g[2:], 16) if g.startswith("U+") else ord(g)
        if cp not in font.glyphs:
            sys.exit("%s has no U+%04X" % (font.name, cp))
        for f in glyph_report(down(font.glyphs[cp], block_size(font.glyphs))):
            print(json.dumps(f))
        return 0

    results = [audit(n) for n in font_names(a.fonts)]
    rows, dump = [], []
    for name, b, found in results:
        ranked = sorted(found, key=lambda t: (-worst(t[1])["score"], -(worst(t[1])["y1"] - worst(t[1])["y0"])))
        flagged = [(cp, worst(d)["score"]) for cp, d in ranked if worst(d)["score"] > 0]
        print("%-22s %3d with diagonals, %3d flagged%s%s" % (
            name, len(found), len(flagged), " (2x2 blocks)" if b > 1 else "",
            ": " + " ".join("%s%d" % (chr(cp), s) for cp, s in flagged) if flagged else ""))
        for cp, d in ranked:
            w = worst(d)
            rows.append("\t".join([name, "U+%04X" % cp, chr(cp), str(w["score"]), str(w["run_spread"]),
                                   str(w["thick_spread"]), str(w["kink"]), "%.2f" % w["E"], w["orient"], w["side"],
                                   "%d-%d" % (w["y0"], w["y1"]), ",".join(map(str, w["runs"])),
                                   ",".join(map(str, w["thick"]))]))
            dump.append({"font": name, "block": b, "cp": "U+%04X" % cp, "ch": chr(cp),
                         "name": unicodedata.name(chr(cp), ""), "strokes": d})
    if a.tsv:
        with open(a.tsv, "w", encoding="utf-8") as f:
            f.write("font\tcp\tch\tscore\trun_spread\tthick_spread\tkink\tE\tscan\tedge\tspan\truns\t"
                    "thick_rows_per_step\n")
            f.write("\n".join(rows) + "\n")
        print("wrote", a.tsv)
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(dump, f, indent=0)
        print("wrote", a.json)
    return 0


if __name__ == "__main__":
    sys.exit(main())
