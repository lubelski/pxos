#!/usr/bin/env python3
"""Draft the pixel fonts' glyph grids (fonts/<set>/*.txt).

The grids in fonts/ are the fonts' source: tools/fonts/fontc.cpp compiles
them into src/ui/font_data*.cpp. This script drew their first draft, and can
draw a glyph again. It is an authoring aid, not part of the build, and it
never overwrites a glyph already in a grid file unless told to with
--redraw, so a glyph edited by hand keeps the edit.

How a glyph is drawn: each one is a skeleton, centre lines of strokes (lines,
and corners rounded on the 3x grid), set out against the style's metrics
(baseline, x-height, cap height, descender) and stroked with the style's pen.
The same skeleton makes Standard and Large (other metrics) and Bold and Large
Bold (a wider pen, the counters kept), and the same skeletons make the Thin
family with thinner pens. Nothing here is traced from or measured off any
other font's glyphs; the metrics follow published sizes (docs/fonts.md).

A set is a family's four text styles (classic, thin) or the display digits
(digits). --set limits a run to one set; without it every set is drawn.

  python3 tools/fonts/draw_glyphs.py            # draw what is missing
  python3 tools/fonts/draw_glyphs.py --set thin --redraw a,b,U+00E9
  python3 tools/fonts/draw_glyphs.py --set thin --redraw-all
  python3 tools/fonts/draw_glyphs.py --preview out.png [--set thin]  # 4x

MIT License, this project's own work.
"""

import math
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
FONTS_DIR = os.path.join(ROOT, "fonts")


# --- Styles ---------------------------------------------------------------------------------------------------

THIN_PEN = (2, 2)
THIN_BOLD_PEN = (3, 2)
THIN_DOT = (2, 2)
THIN_BOLD_DOT = (3, 3)
THIN_WSCALE = 1.17
COMPACT_WSCALE = 0.85


class Style:
    """One font: its metrics (pixels, y up from the baseline) and its pen."""

    def __init__(self, key, name, line, ascent, caps, xheight, desc, pen, gap, wscale, space,
                 dot=None, charset="text", accent_gap=1, family="classic", grid=1):
        self.family = family    # the set's folder in fonts/
        # The pixel grid the font is drawn on: 1 for this panel's pixels, 2
        # for a grid of 2 x 2 blocks (Compact), where every stem, edge and
        # metric falls on a block's edge.
        self.grid = grid
        self.key, self.name = key, name
        self.line, self.ascent = line, ascent
        self.C, self.X, self.D = caps, xheight, -desc
        self.A = caps  # ascenders (b d f h k l) reach the cap height, as Palm's did
        self.pw, self.ph = pen
        self.gap = gap          # the blank columns after each glyph
        self.wscale = wscale    # counters' widths against Standard's
        self.space = space
        self.dot = dot or pen   # a period's and an i's dot
        self.charset = charset
        self.accent_gap = accent_gap


STYLES = [
    Style("standard", "Standard", 33, 27, 21, 15, 6, (3, 3), 3, 1.0, 9),
    Style("bold", "Bold", 33, 27, 21, 15, 6, (5, 3), 3, 1.0, 9, dot=(5, 4)),
    Style("large", "Large", 42, 33, 27, 21, 8, (3, 3), 3, 1.34, 12),
    Style("large-bold", "Large Bold", 42, 33, 27, 21, 8, (5, 3), 3, 1.34, 12, dot=(5, 4)),
    # Thin: Classic's metrics and skeletons with lighter pens (docs/fonts.md,
    # "Thin"). The regular styles' pen is 2 px each way; the bold styles'
    # verticals are 3 px, their horizontals 2. Its counters are a little
    # wider than Classic's, so a word keeps about Classic's width.
    Style("standard", "Standard", 33, 27, 21, 15, 6, THIN_PEN, 3, THIN_WSCALE, 9, dot=THIN_DOT,
          family="thin"),
    Style("bold", "Bold", 33, 27, 21, 15, 6, THIN_BOLD_PEN, 3, THIN_WSCALE, 9, dot=THIN_BOLD_DOT,
          family="thin"),
    Style("large", "Large", 42, 33, 27, 21, 8, THIN_PEN, 3, 1.34 * THIN_WSCALE, 12, dot=THIN_DOT,
          family="thin"),
    Style("large-bold", "Large Bold", 42, 33, 27, 21, 8, THIN_BOLD_PEN, 3, 1.34 * THIN_WSCALE, 12,
          dot=THIN_BOLD_DOT, family="thin"),
    # Compact, round 1: smaller metrics drawn on a grid of 2 x 2 blocks, one
    # block a pixel of a 1.5x-density handheld screen (docs/fonts.md,
    # "Compact"). Stems are one block; the bold styles' verticals two. Its
    # Standard and Bold are no longer written here (main()).
    Style("standard", "Standard", 30, 24, 16, 12, 6, (2, 2), 2, COMPACT_WSCALE, 8, dot=(2, 2),
          family="compact", grid=2),
    Style("bold", "Bold", 30, 24, 16, 12, 6, (4, 2), 2, COMPACT_WSCALE, 8, dot=(4, 2),
          family="compact", grid=2),
    Style("large", "Large", 38, 30, 20, 14, 8, (2, 2), 2, 1.25 * COMPACT_WSCALE, 10, dot=(2, 2),
          family="compact", grid=2),
    Style("large-bold", "Large Bold", 38, 30, 20, 14, 8, (4, 2), 2, 1.25 * COMPACT_WSCALE, 10, dot=(4, 2),
          family="compact", grid=2),
    # The display digits, one set for every family. Digits Medium: Calc's display
    # and Set Date's fields (with the letters of the months' short names).
    # Large: the time on Clock, the sleep screen and Set Time, and Timer's
    # countdown. Their boxes match the fonts they replace, so the screens
    # keep their places.
    Style("digits-medium", "Digits Medium", 58, 47, 36, 27, 9, (7, 5), 6, 1.8, 18, dot=(7, 7),
          charset="digits-medium", family="digits"),
    Style("digits-large", "Digits Large", 145, 116, 87, 60, 18, (15, 12), 12, 4.3, 42, dot=(15, 15),
          charset="digits-large", family="digits"),
]
SETS = ["classic", "thin", "compact", "digits"]


# --- Geometry -------------------------------------------------------------------------------------------------

def fillet_path(pts, radii, closed):
    """A polyline through pts with each interior corner rounded to its radius.
    radii[i] is a number (a circular fillet) or (r_in, r_out) for an
    elliptical quarter at a right-angled corner. Returns a dense point list."""
    n = len(pts)
    out = []

    def seg(a, b):
        d = math.hypot(b[0] - a[0], b[1] - a[1])
        steps = max(1, int(d / 0.05))
        for i in range(steps + 1):
            t = i / steps
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))

    if n < 2:
        out.extend(pts)
        return out
    # Work out each corner's entry and exit point and its arc.
    corners = {}
    idx = range(n) if closed else range(1, n - 1)
    for i in idx:
        r = radii[i]
        if not r:
            continue
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        d1 = (p1[0] - p0[0], p1[1] - p0[1])
        d2 = (p2[0] - p1[0], p2[1] - p1[1])
        l1, l2 = math.hypot(*d1), math.hypot(*d2)
        if l1 == 0 or l2 == 0:
            continue
        u1 = (d1[0] / l1, d1[1] / l1)
        u2 = (d2[0] / l2, d2[1] / l2)
        if isinstance(r, tuple):
            r_in, r_out = r
            a = (p1[0] - u1[0] * r_in, p1[1] - u1[1] * r_in)
            b = (p1[0] + u2[0] * r_out, p1[1] + u2[1] * r_out)
            # Quarter ellipse with its centre at a + u2 * r_out.
            c = (a[0] + u2[0] * r_out, a[1] + u2[1] * r_out)
            arc = []
            steps = 60
            for k in range(steps + 1):
                t = k / steps * math.pi / 2
                # From a (t=0) to b (t=pi/2): a = c - u2*r_out, b = c + u1*r_in.
                x = c[0] - u2[0] * r_out * math.cos(t) + u1[0] * r_in * math.sin(t)
                y = c[1] - u2[1] * r_out * math.cos(t) + u1[1] * r_in * math.sin(t)
                arc.append((x, y))
            corners[i] = (a, b, arc)
        else:
            cosang = max(-1.0, min(1.0, u1[0] * u2[0] + u1[1] * u2[1]))
            turn = math.acos(cosang)
            if turn < 1e-6:
                continue
            t = r * math.tan(turn / 2)
            t = min(t, l1 * 0.999 if not closed and i - 1 == 0 else l1, l2)
            a = (p1[0] - u1[0] * t, p1[1] - u1[1] * t)
            b = (p1[0] + u2[0] * t, p1[1] + u2[1] * t)
            # Centre: from a, perpendicular to u1 toward the turn.
            cross = u1[0] * u2[1] - u1[1] * u2[0]
            nrm = (-u1[1], u1[0]) if cross > 0 else (u1[1], -u1[0])
            rr = t / math.tan(turn / 2)
            c = (a[0] + nrm[0] * rr, a[1] + nrm[1] * rr)
            a0 = math.atan2(a[1] - c[1], a[0] - c[0])
            a1 = math.atan2(b[1] - c[1], b[0] - c[0])
            da = a1 - a0
            while da > math.pi:
                da -= 2 * math.pi
            while da < -math.pi:
                da += 2 * math.pi
            steps = max(8, int(abs(da) * rr / 0.05))
            arc = [(c[0] + rr * math.cos(a0 + da * k / steps), c[1] + rr * math.sin(a0 + da * k / steps))
                   for k in range(steps + 1)]
            corners[i] = (a, b, arc)

    def start_of(i):
        return corners[i][1] if i in corners else pts[i]

    def end_of(i):
        return corners[i][0] if i in corners else pts[i]

    last = n if closed else n - 1
    for i in range(last):
        j = (i + 1) % n
        seg(start_of(i), end_of(j))
        if j in corners:
            out.extend(corners[j][2])
    return out


def arc_pts(cx, cy, rx, ry, a0, a1):
    """An elliptical arc from angle a0 to a1 (degrees, counter-clockwise from +x)."""
    steps = max(16, int(abs(a1 - a0) / 360 * 2 * math.pi * max(rx, ry) / 0.05))
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * k / steps)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * k / steps))) for k in range(steps + 1)]


# --- A glyph being drawn --------------------------------------------------------------------------------------

class G:
    def __init__(self, st, w):
        self.st = st
        self.pw, self.ph = st.pw, st.ph
        self.hx, self.hy = st.pw / 2, st.ph / 2
        self.w = w
        self.X, self.C, self.A, self.D = st.X, st.C, st.A, st.D
        self.L = self.hx
        self.R = w - self.hx
        self.B = self.hy
        self.T = self.X - self.hy
        self.CT = self.C - self.hy
        self.AT = self.A - self.hy
        self.DB = self.D + self.hy
        self.strokes = []   # (points, pen)
        self.fills = []     # (x0, y0, x1, y1) edges
        self.clears = []
        self.dx = 0.0
        self.dy = 0.0

    # Snapping to where a stroke's edges fall on whole pixels.
    def sx(self, v):
        k = self.st.grid
        return round((v - self.hx) / k) * k + self.hx

    def sy(self, v):
        k = self.st.grid
        return round((v - self.hy) / k) * k + self.hy

    def fx(self, f):
        """A fraction of the way from the left stem's centre to the right's."""
        return self.sx(self.L + (self.R - self.L) * f)

    def mid(self, a, b):
        return self.sy((a + b) / 2)

    def _t(self, pts):
        return [(x + self.dx, y + self.dy) for x, y in pts]

    def line(self, *pts, pen=None):
        self.strokes.append((fillet_path(self._t(list(pts)), [0] * len(pts), False), pen))

    def path(self, pts, r=0, pen=None, closed=False):
        rad = []
        clean = []
        for p in pts:
            if len(p) == 3:
                clean.append((p[0], p[1]))
                rad.append(p[2])
            else:
                clean.append(p)
                rad.append(r)
        self.strokes.append((fillet_path(self._t(clean), rad, closed), pen))

    def loop(self, pts, r=0, pen=None):
        self.path(pts, r, pen, closed=True)

    def rbox(self, x0, y0, x1, y1, r, pen=None):
        """A closed rounded rectangle through four corners (centre lines)."""
        self.loop([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], r, pen)

    def arc(self, cx, cy, rx, ry, a0, a1, pen=None):
        self.strokes.append((self._t(arc_pts(cx, cy, rx, ry, a0, a1)), pen))

    def pts(self, pts, pen=None):
        self.strokes.append((self._t(pts), pen))

    def fill(self, x0, y0, x1, y1):
        """A solid box between pixel edges."""
        self.fills.append((x0 + self.dx, y0 + self.dy, x1 + self.dx, y1 + self.dy))

    def clear(self, x0, y0, x1, y1):
        self.clears.append((x0 + self.dx, y0 + self.dy, x1 + self.dx, y1 + self.dy))

    def dot(self, cx, y0):
        """A dot (period, i's dot) centred on cx with its bottom edge at y0."""
        dw, dh = self.st.dot
        x0 = round(cx - dw / 2)
        self.fill(x0, y0, x0 + dw, y0 + dh)

    def stem(self, x, y0, y1, pen=None):
        """A vertical stroke whose ends are flush with y0 and y1 (edges)."""
        self.line((x, y0 + self.hy), (x, y1 - self.hy), pen=pen)

    def bar(self, x0, x1, y, pen=None):
        """A horizontal stroke flush with x0 and x1 (edges), centred on y."""
        self.line((x0 + self.hx, y), (x1 - self.hx, y), pen=pen)


# The pen's shape: |dx/hx|^p + |dy/hy|^p <= 1. 2 is an ellipse, larger is squarer.
PEN_P = 3.0


# --- Rasterizing ----------------------------------------------------------------------------------------------

def rasterize(st, g, adv, left=0):
    """The glyph as rows of booleans, top row first, `adv` columns."""
    rows = st.line
    grid = [[False] * adv for _ in range(rows)]

    def setpx(col, k):
        r = st.ascent - 1 - k
        if 0 <= r < rows and 0 <= col < adv:
            grid[r][col] = True
        elif not (0 <= col < adv):
            raise ValueError("ink outside the glyph's columns at column %d" % col)
        else:
            raise ValueError("ink outside the line at row %d" % r)

    for pts, pen in g.strokes:
        pw, ph = pen if pen else (st.pw, st.ph)
        hx, hy = pw / 2, ph / 2
        on = set()
        for (x, y) in pts:
            x += left
            for col in range(int(math.floor(x - hx)) - 1, int(math.ceil(x + hx)) + 1):
                cx = col + 0.5
                if abs(cx - x) > hx + 1e-6:
                    continue
                ex = abs(cx - x) / hx
                for k in range(int(math.floor(y - hy)) - 1, int(math.ceil(y + hy)) + 1):
                    cy = k + 0.5
                    ey = abs(cy - y) / hy
                    if ex ** PEN_P + ey ** PEN_P <= 1 + 1e-6:
                        on.add((col, k))
        for col, k in on:
            setpx(col, k)
    for x0, y0, x1, y1 in g.fills:
        for col in range(int(round(x0)) + left, int(round(x1)) + left):
            for k in range(int(round(y0)), int(round(y1))):
                setpx(col, k)
    for x0, y0, x1, y1 in g.clears:
        for col in range(int(round(x0)) + left, int(round(x1)) + left):
            for k in range(int(round(y0)), int(round(y1))):
                r = st.ascent - 1 - k
                if 0 <= r < rows and 0 <= col < adv:
                    grid[r][col] = False
    return grid


# --- The glyphs -----------------------------------------------------------------------------------------------

GLYPHS = {}   # codepoint -> (width_std, stems, fn, extra)


def glyph(chars, w, stems=0, lsb=0):
    """Registers a skeleton for each character in `chars`. `w` is the ink
    width in Standard; `stems` is how many vertical stems it has (Bold widens
    the glyph by the pen's extra width for each, keeping the counters)."""
    def deco(fn):
        for ch in chars:
            GLYPHS[ord(ch) if isinstance(ch, str) else ch] = (w, stems, fn, lsb)
        return fn
    return deco


def ink_width(st, w, stems):
    counters = w - 3 * stems
    if stems == 0:
        counters = w - 3
        stems_eff = 1
    else:
        stems_eff = stems
    w = stems_eff * st.pw + int(round(counters * st.wscale))
    return max(st.grid, int(round(w / st.grid)) * st.grid)


# Lowercase ---------------------------------------------------------------------------------------------------

def r_corner(g):
    """The usual rounding of a bowl's corner."""
    return (g.R - g.L) * 0.42


@glyph("a", 11, 2)
def _a(g):
    r = min(r_corner(g), (g.T - g.B) / 3)
    # The bar over the top, down the right stem to the baseline.
    g.path([(g.L + 0.5, g.T), (g.R, g.T, r), (g.R, g.B)])
    # The bowl, from the stem at its middle round to the stem at the foot.
    m = g.mid(g.B, g.T) - (0 if g.st.X < 18 else 1)
    g.path([(g.R, m), (g.L, m, r * 0.8), (g.L, g.B, r * 0.8), (g.R - g.hx * 0.0, g.B)], 0)


@glyph("b", 12, 2)
def _b(g):
    r = r_corner(g)
    g.stem(g.L, 0, g.A)
    g.path([(g.L, g.T), (g.R, g.T, r), (g.R, g.B, r), (g.L, g.B)])


@glyph("c", 11, 2)
def _c(g):
    r = r_corner(g)
    g.path([(g.R, g.T - g.ph * 0.0), (g.L, g.T, r), (g.L, g.B, r), (g.R, g.B)])


@glyph("d", 12, 2)
def _d(g):
    r = r_corner(g)
    g.stem(g.R, 0, g.A)
    g.path([(g.R, g.T), (g.L, g.T, r), (g.L, g.B, r), (g.R, g.B)])


@glyph("e", 12, 2)
def _e(g):
    r = r_corner(g)
    m = g.mid(g.B, g.T) + (0 if g.st.X < 18 else 1)
    g.path([(g.L, m), (g.R, m), (g.R, g.T, r), (g.L, g.T, r), (g.L, g.B, r), (g.R, g.B)])


@glyph("f", 9, 1)
def _f(g):
    x = g.sx(g.L + g.pw * 0.67)
    r = (g.R - x) * 0.9
    g.path([(x, g.B), (x, g.AT, r), (g.R + g.hx * 0.3, g.AT)])
    g.bar(0, g.w - g.pw * 0.4 if g.pw > 3 else g.w - 1, g.T)


@glyph("g", 12, 2)
def _g(g):
    r = r_corner(g)
    g.path([(g.R, g.T), (g.L, g.T, r), (g.L, g.B + g.ph, r), (g.R, g.B + g.ph)])
    g.path([(g.R, g.T), (g.R, g.DB, r), (g.L, g.DB)])


@glyph("h", 12, 2)
def _h(g):
    r = r_corner(g)
    g.stem(g.L, 0, g.A)
    g.path([(g.L, g.T), (g.R, g.T, r), (g.R, g.B)])


@glyph("i", 3, 1)
def _i(g):
    g.stem(g.L, 0, g.X)
    g.dot(g.L, g.X + g.st.accent_gap + 1 + (1 if g.st.X > 18 else 0))


@glyph("j", 7, 1)
def _j(g):
    r = (g.R - g.L) * 0.9
    g.path([(g.R, g.T), (g.R, g.DB, r), (g.L, g.DB)])
    g.dot(g.R, g.X + g.st.accent_gap + 1 + (1 if g.st.X > 18 else 0))


@glyph("k", 11, 1)
def _k(g):
    g.stem(g.L, 0, g.A)
    m = g.sy(g.X * 0.38)
    g.line((g.L + g.hx, m), (g.R, g.T))
    g.line((g.L + g.pw * 1.4, m + g.ph * 0.6), (g.R, g.B))


@glyph("l", 3, 1)
def _l(g):
    g.stem(g.L, 0, g.A)


@glyph("m", 19, 3)
def _m(g):
    r = (g.R - g.L) * 0.22
    mx = g.sx((g.L + g.R) / 2)
    g.stem(g.L, 0, g.X)
    g.path([(g.L, g.T), (mx, g.T, r), (mx, g.B)])
    g.path([(mx, g.T), (g.R, g.T, r), (g.R, g.B)])


@glyph("n", 12, 2)
def _n(g):
    r = r_corner(g)
    g.stem(g.L, 0, g.X)
    g.path([(g.L, g.T), (g.R, g.T, r), (g.R, g.B)])


@glyph("o", 12, 2)
def _o(g):
    g.rbox(g.L, g.B, g.R, g.T, r_corner(g))


@glyph("p", 12, 2)
def _p(g):
    r = r_corner(g)
    g.stem(g.L, g.D, g.X)
    g.path([(g.L, g.T), (g.R, g.T, r), (g.R, g.B, r), (g.L, g.B)])


@glyph("q", 12, 2)
def _q(g):
    r = r_corner(g)
    g.stem(g.R, g.D, g.X)
    g.path([(g.R, g.T), (g.L, g.T, r), (g.L, g.B, r), (g.R, g.B)])


@glyph("r", 9, 1)
def _r(g):
    r = (g.R - g.L) * 0.6
    g.stem(g.L, 0, g.X)
    g.path([(g.L, g.T - g.ph * 0.5), (g.L + r * 0.5, g.T), (g.R + g.hx * 0.3, g.T)])


@glyph("s", 11, 2)
def _s(g):
    r = (g.T - g.B) / 4
    m = g.mid(g.B, g.T)
    g.path([(g.R, g.T), (g.L, g.T, r), (g.L, m, r), (g.R, m, r), (g.R, g.B, r),
            (g.L, g.B)])


@glyph("t", 9, 1)
def _t(g):
    x = g.sx(g.L + g.pw * 0.67)
    r = (g.R - x) * 0.8
    top = g.sy(g.X + (g.A - g.X) * 0.5)
    g.path([(x, top + g.hy), (x, g.B, r), (g.R + g.hx * 0.3, g.B)])
    g.bar(0, g.w - 1, g.T)


@glyph("u", 12, 2)
def _u(g):
    r = r_corner(g)
    g.stem(g.R, 0, g.X)
    g.path([(g.L, g.T), (g.L, g.B, r), (g.R, g.B)])


@glyph("v", 13, 2)
def _v(g):
    cx = g.w / 2
    g.line((g.L, g.T), (g.L, g.T - g.ph), (cx, g.B), (g.R, g.T - g.ph), (g.R, g.T))


@glyph("w", 19, 3)
def _w(g):
    q1 = g.sx(g.L + (g.R - g.L) * 0.25)
    q3 = g.sx(g.L + (g.R - g.L) * 0.75)
    mx = g.sx((g.L + g.R) / 2)
    g.line((g.L, g.T), (g.L, g.B + g.ph), (q1, g.B))
    g.line((q1, g.B), (mx, g.mid(g.B, g.T) + g.ph * 0.5), (q3, g.B))
    g.line((q3, g.B), (g.R, g.B + g.ph), (g.R, g.T))


@glyph("x", 12, 2)
def _x(g):
    g.line((g.L, g.T), (g.L + 0.5, g.T - g.ph * 0.6), (g.R - 0.5, g.B + g.ph * 0.6), (g.R, g.B))
    g.line((g.R, g.T), (g.R - 0.5, g.T - g.ph * 0.6), (g.L + 0.5, g.B + g.ph * 0.6), (g.L, g.B))


@glyph("y", 12, 2)
def _y(g):
    r = r_corner(g)
    g.path([(g.L, g.T), (g.L, g.B + g.ph, r), (g.R, g.B + g.ph)])
    g.path([(g.R, g.T), (g.R, g.DB, r), (g.L, g.DB)])


@glyph("z", 11, 2)
def _z(g):
    g.bar(0, g.w, g.T)
    g.bar(0, g.w, g.B)
    g.line((g.R - 0.5, g.T - g.ph * 0.5), (g.L + 0.5, g.B + g.ph * 0.5))


# Capitals ----------------------------------------------------------------------------------------------------

def rc(g):
    return (g.R - g.L) * 0.38


@glyph("A", 15, 2)
def _A(g):
    cx = g.w / 2
    r = rc(g)
    g.path([(g.L, g.B), (g.L, g.CT, r), (g.R, g.CT, r), (g.R, g.B)])
    g.bar(0, g.w, g.sy(g.C * 0.45))


@glyph("B", 14, 2)
def _B(g):
    m = g.sy(g.C * 0.52)
    r = (g.CT - m) / 2
    g.stem(g.L, 0, g.C)
    g.path([(g.L, g.CT), (g.R - g.pw * 0.5, g.CT, r), (g.R - g.pw * 0.5, m, r), (g.L, m)])
    r2 = (m - g.B) / 2
    g.path([(g.L, m), (g.R, m, r2), (g.R, g.B, r2), (g.L, g.B)])


@glyph("C", 14, 2)
def _C(g):
    r = rc(g)
    g.path([(g.R, g.CT - g.ph), (g.R, g.CT, r * 0.7), (g.L, g.CT, r), (g.L, g.B, r), (g.R, g.B, r * 0.7),
            (g.R, g.B + g.ph)])


@glyph("D", 14, 2)
def _D(g):
    r = rc(g) * 1.2
    g.stem(g.L, 0, g.C)
    g.path([(g.L, g.CT), (g.R, g.CT, r), (g.R, g.B, r), (g.L, g.B)])


@glyph("E", 12, 1)
def _E(g):
    g.stem(g.L, 0, g.C)
    g.bar(0, g.w, g.CT)
    g.bar(0, g.w - g.pw * 0.67, g.sy(g.C * 0.52))
    g.bar(0, g.w, g.B)


@glyph("F", 12, 1)
def _F(g):
    g.stem(g.L, 0, g.C)
    g.bar(0, g.w, g.CT)
    g.bar(0, g.w - g.pw * 0.67, g.sy(g.C * 0.52))


@glyph("G", 15, 2)
def _G(g):
    r = rc(g)
    m = g.sy(g.C * 0.45)
    g.path([(g.R, g.CT - g.ph), (g.R, g.CT, r * 0.7), (g.L, g.CT, r), (g.L, g.B, r), (g.R, g.B, r * 0.7),
            (g.R, m), (g.fx(0.55), m)])


@glyph("H", 15, 2)
def _H(g):
    g.stem(g.L, 0, g.C)
    g.stem(g.R, 0, g.C)
    g.bar(g.pw, g.w - g.pw, g.sy(g.C * 0.52))


@glyph("I", 3, 1)
def _I(g):
    g.stem(g.L, 0, g.C)


@glyph("J", 12, 1)
def _J(g):
    r = (g.R - g.L) * 0.45
    g.path([(g.R, g.CT), (g.R, g.B, r), (g.L, g.B, r), (g.L, g.B + g.ph * 1.6)])


@glyph("K", 14, 1)
def _K(g):
    g.stem(g.L, 0, g.C)
    m = g.sy(g.C * 0.42)
    g.line((g.L + g.hx, m), (g.R, g.CT))
    g.line((g.L + g.pw * 1.6, m + g.ph * 0.9), (g.R, g.B))


@glyph("L", 12, 1)
def _L(g):
    g.stem(g.L, 0, g.C)
    g.bar(0, g.w, g.B)


@glyph("M", 18, 3)
def _M(g):
    mx = g.sx((g.L + g.R) / 2)
    g.stem(g.L, 0, g.C)
    g.stem(g.R, 0, g.C)
    low = g.sy(g.C * 0.4)
    g.line((g.L, g.CT), (mx, low), (g.R, g.CT))
    g.line((mx, low), (mx, low - g.ph * 0.5))


@glyph("N", 15, 2)
def _N(g):
    g.stem(g.L, 0, g.C)
    g.stem(g.R, 0, g.C)
    g.line((g.L, g.CT), (g.R, g.B))


@glyph("O", 15, 2)
def _O(g):
    g.rbox(g.L, g.B, g.R, g.CT, rc(g) * 1.05)


@glyph("P", 14, 2)
def _P(g):
    m = g.sy(g.C * 0.45)
    r = (g.CT - m) / 2
    g.stem(g.L, 0, g.C)
    g.path([(g.L, g.CT), (g.R, g.CT, r), (g.R, m, r), (g.L, m)])


@glyph("Q", 15, 2)
def _Q(g):
    g.rbox(g.L, g.B, g.R, g.CT, rc(g) * 1.05)
    g.line((g.fx(0.55), g.sy(g.C * 0.3)), (g.R, g.B))


@glyph("R", 14, 2)
def _R(g):
    m = g.sy(g.C * 0.45)
    r = (g.CT - m) / 2
    g.stem(g.L, 0, g.C)
    g.path([(g.L, g.CT), (g.R, g.CT, r), (g.R, m, r), (g.L, m)])
    g.line((g.fx(0.45), m - g.ph * 0.6), (g.R, g.B))


@glyph("S", 14, 2)
def _S(g):
    r = (g.CT - g.B) / 4.2
    m = g.sy(g.C * 0.52)
    g.path([(g.R, g.CT - g.ph), (g.R, g.CT, r * 0.6), (g.L, g.CT, r), (g.L, m, r), (g.R, m, r), (g.R, g.B, r),
            (g.L, g.B, r * 0.6), (g.L, g.B + g.ph)])


@glyph("T", 15, 1)
def _T(g):
    cx = g.sx(g.w / 2)
    g.bar(0, g.w, g.CT)
    g.stem(cx, 0, g.C)


@glyph("U", 15, 2)
def _U(g):
    r = rc(g)
    g.path([(g.L, g.CT), (g.L, g.B, r), (g.R, g.B, r), (g.R, g.CT)])


@glyph("V", 15, 2)
def _V(g):
    cx = g.w / 2
    g.line((g.L, g.CT), (g.L, g.sy(g.C * 0.55)), (cx, g.B), (g.R, g.sy(g.C * 0.55)), (g.R, g.CT))


@glyph("W", 19, 3)
def _W(g):
    mx = g.sx((g.L + g.R) / 2)
    g.stem(g.L, 0, g.C)
    g.stem(g.R, 0, g.C)
    hi = g.sy(g.C * 0.6)
    g.line((g.L, g.B), (mx, hi), (g.R, g.B))
    g.line((mx, hi), (mx, hi + g.ph * 0.5))


@glyph("X", 15, 2)
def _X(g):
    m = g.sy(g.C / 2)
    g.line((g.L, g.CT), (g.L, g.sy(g.C * 0.86)), (g.R, g.sy(g.C * 0.14)), (g.R, g.B))
    g.line((g.R, g.CT), (g.R, g.sy(g.C * 0.86)), (g.L, g.sy(g.C * 0.14)), (g.L, g.B))


@glyph("Y", 15, 2)
def _Y(g):
    cx = g.sx(g.w / 2)
    m = g.sy(g.C * 0.45)
    g.line((g.L, g.CT), (g.L, g.sy(g.C * 0.75)), (cx, m), (g.R, g.sy(g.C * 0.75)), (g.R, g.CT))
    g.stem(cx, 0, m + g.hy)


@glyph("Z", 14, 2)
def _Z(g):
    g.bar(0, g.w, g.CT)
    g.bar(0, g.w, g.B)
    g.line((g.R - 0.5, g.CT - g.ph * 0.5), (g.L + 0.5, g.B + g.ph * 0.5))


# Digits: all one width, so columns of numbers line up ----------------------------------------------------------

DIGIT_W = 12


def digit_r(g):
    return (g.R - g.L) * 0.42


@glyph("0", DIGIT_W, 2)
def _0(g):
    g.rbox(g.L, g.B, g.R, g.CT, digit_r(g))


@glyph("1", DIGIT_W, 2)
def _1(g):
    cx = g.sx(g.w / 2 + g.pw * 0.17)
    g.stem(cx, 0, g.C)
    g.line((cx, g.CT), (g.sx(cx - (g.R - g.L) * 0.42), g.sy(g.CT - (g.R - g.L) * 0.42)))


@glyph("2", DIGIT_W, 2)
def _2(g):
    r = digit_r(g)
    m = g.sy(g.C * 0.42)
    g.path([(g.L, g.CT - g.ph), (g.L, g.CT, r * 0.7), (g.R, g.CT, r), (g.R, m, r), (g.L, g.B, 0), (g.R, g.B)])
    # Close the foot's corner.
    g.line((g.L, g.B), (g.L + 0.01, g.B))


@glyph("3", DIGIT_W, 2)
def _3(g):
    m = g.sy(g.C * 0.52)
    r = (g.CT - m) / 2
    r2 = (m - g.B) / 2
    g.path([(g.L, g.CT), (g.R, g.CT, r), (g.R, m, r), (g.fx(0.3), m)])
    g.path([(g.fx(0.3), m), (g.R, m, r2), (g.R, g.B, r2), (g.L, g.B)])


@glyph("4", DIGIT_W, 2)
def _4(g):
    m = g.sy(g.C * 0.32)
    x = g.fx(0.78)
    g.line((g.fx(0.62), g.CT), (g.L, m), (g.R, m))
    g.stem(x, 0, g.sy(g.C * 0.66) + g.hy)


@glyph("5", DIGIT_W, 2)
def _5(g):
    m = g.sy(g.C * 0.58)
    r = (m - g.B) / 2
    g.path([(g.R, g.CT), (g.L, g.CT), (g.L, m), (g.R, m, r), (g.R, g.B, r), (g.L, g.B)])


@glyph("6", DIGIT_W, 2)
def _6(g):
    m = g.sy(g.C * 0.55)
    r = digit_r(g)
    r2 = (m - g.B) / 2
    g.path([(g.R, g.CT), (g.L, g.CT, r), (g.L, g.B, r2), (g.R, g.B, r2), (g.R, m, r2), (g.L, m)])


@glyph("7", DIGIT_W, 2)
def _7(g):
    g.path([(g.L, g.CT), (g.R, g.CT), (g.R, g.sy(g.C * 0.72), 0), (g.fx(0.35), g.B)])


@glyph("8", DIGIT_W, 2)
def _8(g):
    m = g.sy(g.C * 0.53)
    r1 = (g.CT - m) / 2
    r2 = (m - g.B) / 2
    g.rbox(g.L + g.pw * 0.34, m, g.R - g.pw * 0.34, g.CT, r1)
    g.rbox(g.L, g.B, g.R, m, r2)


@glyph("9", DIGIT_W, 2)
def _9(g):
    m = g.sy(g.C * 0.45)
    r = digit_r(g)
    r2 = (g.CT - m) / 2
    g.path([(g.L, g.B), (g.R, g.B, r), (g.R, g.CT, r2), (g.L, g.CT, r2), (g.L, m, r2), (g.R, m)])


# Figures and punctuation --------------------------------------------------------------------------------------

def dot_h(g):
    return g.st.dot[1]


def dot_on_x(g):
    """The bottom edge of a dot sitting at the x-height (the colon's top dot)."""
    return g.X - dot_h(g)


@glyph("  ", 0)
def _space(g):
    pass


@glyph("!", 3, 1)
def _excl(g):
    g.stem(g.L, dot_h(g) + 3, g.C)
    g.dot(g.L, 0)


@glyph("¡", 3, 1)
def _iexcl(g):
    g.dot(g.L, dot_on_x(g))
    g.stem(g.L, g.D, g.X - dot_h(g) - 3)


@glyph('"', 9, 2)
def _quot(g):
    g.stem(g.L, g.C - 6, g.C)
    g.stem(g.R, g.C - 6, g.C)


@glyph("'", 3, 1)
def _apos(g):
    g.stem(g.L, g.C - 6, g.C)


@glyph("#", 15, 2)
def _hash(g):
    x1, x2 = g.fx(0.28), g.fx(0.72)
    g.stem(x1, 1, g.C - 2)
    g.stem(x2, 1, g.C - 2)
    g.bar(0, g.w, g.sy(g.C * 0.3))
    g.bar(0, g.w, g.sy(g.C * 0.68))


@glyph("$", 12, 2)
def _dollar(g):
    cx = g.sx(g.w / 2)
    top, bot = g.sy(g.C - 1 - g.hy), g.sy(1 + g.hy)
    r = (top - bot) / 4.2
    m = g.mid(bot, top)
    g.path([(g.R, top), (g.L, top, r), (g.L, m, r), (g.R, m, r), (g.R, bot, r), (g.L, bot)])
    g.stem(cx, -2 if g.st.D < -4 else 0, g.C + (1 if g.st.ascent - g.C > 2 else 0))


@glyph("%", 17, 2)
def _percent(g):
    s = g.fx(0.32)
    g.rbox(g.L, g.sy(g.C * 0.62), s, g.CT, 1.5)
    s2 = g.fx(0.68)
    g.rbox(s2, g.B, g.R, g.sy(g.C * 0.38), 1.5)
    g.line((g.fx(0.12), g.B), (g.fx(0.88), g.CT))


@glyph("&", 15, 2)
def _amp(g):
    m = g.sy(g.C * 0.55)
    r = 2.5
    g.path([(g.R, g.B), (g.fx(0.15), m + g.ph * 0.5, 0), (g.fx(0.15), g.CT, r), (g.fx(0.62), g.CT, r),
            (g.fx(0.62), m + g.ph * 0.5, r), (g.L, g.sy(g.C * 0.36), 0), (g.L, g.B, r), (g.fx(0.62), g.B, r),
            (g.R, g.sy(g.C * 0.42))])


@glyph("(", 6, 1)
def _lparen(g):
    top, bot = g.C + 1, g.D + 1
    r = (g.R - g.L) * 1.4
    g.path([(g.R, top - g.hy), (g.L, top - g.hy, r), (g.L, bot + g.hy, r), (g.R, bot + g.hy)])


@glyph(")", 6, 1)
def _rparen(g):
    top, bot = g.C + 1, g.D + 1
    r = (g.R - g.L) * 1.4
    g.path([(g.L, top - g.hy), (g.R, top - g.hy, r), (g.R, bot + g.hy, r), (g.L, bot + g.hy)])


@glyph("*", 11, 2)
def _ast(g):
    cx, cy = g.sx(g.w / 2), g.sy(g.C * 0.7)
    h = g.C * 0.28
    g.line((cx, cy - h), (cx, cy + h))
    g.line((g.L, cy - h * 0.55), (g.R, cy + h * 0.55))
    g.line((g.L, cy + h * 0.55), (g.R, cy - h * 0.55))


def plus_box(g):
    """The box + - = < > sit in: centred on the x-height's middle."""
    cy = g.sy(g.X / 2 + (1 if g.X < 18 else 1.5))
    half = (g.R - g.L) / 2
    return cy, half


@glyph("+", 13, 1)
def _plus(g):
    cx = g.sx(g.w / 2)
    cy, half = plus_box(g)
    reach = (g.w - g.pw) // 2 + g.hy  # the arms as long as the bar's
    g.stem(cx, round(cy - reach), round(cy + reach))
    g.bar(0, g.w, cy)


@glyph("±", 13, 1)
def _plusminus(g):
    cx = g.sx(g.w / 2)
    cy, half = plus_box(g)
    cy += 3
    reach = (g.w - g.pw) // 2 + g.hy - 1
    g.stem(cx, round(cy - reach), round(cy + reach))
    g.bar(0, g.w, cy)
    g.bar(0, g.w, g.B)


@glyph(",", 3, 1)
def _comma(g):
    g.line((g.L, dot_h(g) - g.hy), (g.L, g.st.D * 0.5 + g.hy))


@glyph("-­", 9, 1)
def _hyphen(g):
    cy, _ = plus_box(g)
    g.bar(0, g.w, cy)


@glyph("−", 13, 1)
def _minus(g):
    cy, _ = plus_box(g)
    g.bar(0, g.w, cy)


@glyph("–", 12, 1)
def _endash(g):
    cy, _ = plus_box(g)
    g.bar(0, g.w, cy)


@glyph("—", 24, 1)
def _emdash(g):
    cy, _ = plus_box(g)
    g.bar(0, g.w, cy)


@glyph(".", 3, 1)
def _period(g):
    g.dot(g.w / 2, 0)


@glyph("…", 15, 3)
def _ellipsis(g):
    for f in (0, 0.5, 1):
        g.dot(g.L + (g.R - g.L) * f, 0)


@glyph("·", 3, 1)
def _middot(g):
    cy, _ = plus_box(g)
    g.dot(g.w / 2, cy - dot_h(g) / 2)


@glyph("•", 7, 1)
def _bullet(g):
    cy, _ = plus_box(g)
    g.rbox(g.L, cy - 2, g.R, cy + 2, 1.5)
    g.fill(1, cy - 2, g.w - 1, cy + 2)


@glyph("/", 9, 1)
def _slash(g):
    g.line((g.L, g.st.D * 0.5 + g.hy), (g.R, g.C + 1 - g.hy))


@glyph("\\", 9, 1)
def _backslash(g):
    g.line((g.R, g.st.D * 0.5 + g.hy), (g.L, g.C + 1 - g.hy))


@glyph(":", 3, 1)
def _colon(g):
    g.dot(g.w / 2, 0)
    g.dot(g.w / 2, dot_on_x(g))


@glyph(";", 3, 1)
def _semicolon(g):
    g.dot(g.L, dot_on_x(g))
    _comma(g)


@glyph("<", 11, 1)
def _lt(g):
    cy, half = plus_box(g)
    g.line((g.R, cy + half), (g.L, cy), (g.R, cy - half))


@glyph(">", 11, 1)
def _gt(g):
    cy, half = plus_box(g)
    g.line((g.L, cy + half), (g.R, cy), (g.L, cy - half))


@glyph("=", 13, 1)
def _eq(g):
    cy, _ = plus_box(g)
    g.bar(0, g.w, g.sy(cy - 3))
    g.bar(0, g.w, g.sy(cy + 3))


@glyph("?", 12, 2)
def _quest(g):
    r = digit_r(g)
    cx = g.sx(g.w / 2)
    m = g.sy(g.C * 0.5)
    g.path([(g.L, g.CT - g.ph), (g.L, g.CT, r * 0.7), (g.R, g.CT, r), (g.R, m, r * 0.7), (cx, m, r * 0.5),
            (cx, dot_h(g) + 3 + g.hy)])
    g.dot(cx, 0)


@glyph("¿", 12, 2)
def _iquest(g):
    r = digit_r(g)
    cx = g.sx(g.w / 2)
    top = g.X - dot_h(g)
    m = g.sy(g.X * 0.5 - 2)
    g.dot(cx, top)
    g.path([(cx, top - 3 - g.hy), (cx, m, r * 0.5), (g.L, m, r * 0.7), (g.L, g.DB + 1, r), (g.R, g.DB + 1, r * 0.7),
            (g.R, g.DB + 1 + g.ph)])


@glyph("@", 20, 2)
def _at(g):
    bot = g.sy(g.st.D * 0.5 + g.hy)
    i0, i1 = g.fx(0.3), g.fx(0.7)
    lo, hi = g.sy(g.C * 0.2), g.sy(g.C * 0.66)
    g.rbox(i0, lo, i1, hi, 2)
    r = (g.R - g.L) * 0.3
    g.path([(i1, hi), (i1, lo, 2), (g.R, lo, 2), (g.R, g.CT, r), (g.L, g.CT, r), (g.L, bot, r), (g.fx(0.85), bot)])


@glyph("[", 6, 1)
def _lbracket(g):
    top, bot = g.C + 1, g.D + 1
    g.path([(g.R, top - g.hy), (g.L, top - g.hy), (g.L, bot + g.hy), (g.R, bot + g.hy)])


@glyph("]", 6, 1)
def _rbracket(g):
    top, bot = g.C + 1, g.D + 1
    g.path([(g.L, top - g.hy), (g.R, top - g.hy), (g.R, bot + g.hy), (g.L, bot + g.hy)])


@glyph("{", 9, 1)
def _lbrace(g):
    top, bot = g.C + 1, g.D + 1
    cx = g.sx(g.w / 2)
    m = g.sy((top + bot) / 2)
    g.path([(g.R, top - g.hy), (cx, top - g.hy, 2.5), (cx, m, 1.5), (g.L, m)])
    g.path([(g.L, m), (cx, m, 1.5), (cx, bot + g.hy, 2.5), (g.R, bot + g.hy)])


@glyph("}", 9, 1)
def _rbrace(g):
    top, bot = g.C + 1, g.D + 1
    cx = g.sx(g.w / 2)
    m = g.sy((top + bot) / 2)
    g.path([(g.L, top - g.hy), (cx, top - g.hy, 2.5), (cx, m, 1.5), (g.R, m)])
    g.path([(g.R, m), (cx, m, 1.5), (cx, bot + g.hy, 2.5), (g.L, bot + g.hy)])


@glyph("|", 3, 1)
def _bar(g):
    g.stem(g.L, g.D + 1, g.C + 1)


@glyph("¦", 3, 1)
def _brokenbar(g):
    m = g.sy(g.C * 0.4)
    g.stem(g.L, g.D + 1, m - 2)
    g.stem(g.L, m + 2, g.C + 1)


@glyph("^", 11, 2)
def _caret(g):
    g.line((g.L, g.sy(g.C * 0.55)), (g.sx(g.w / 2), g.CT), (g.R, g.sy(g.C * 0.55)))


@glyph("_", 12, 1)
def _underscore(g):
    g.bar(0, g.w, g.DB)


@glyph("~", 13, 2)
def _tilde_ascii(g):
    cy, _ = plus_box(g)
    a = 1.5
    g.line((g.L, cy - a), (g.fx(0.3), cy + a), (g.fx(0.7), cy - a), (g.R, cy + a))


@glyph("¬", 11, 1)
def _not(g):
    cy, _ = plus_box(g)
    g.path([(g.L, cy), (g.R, cy), (g.R, cy - 4)])


@glyph("×", 13, 2)
def _times(g):
    cy, half = plus_box(g)
    h = (g.R - g.L) / 2
    g.line((g.L, cy - h), (g.R, cy + h))
    g.line((g.L, cy + h), (g.R, cy - h))


@glyph("÷", 13, 1)
def _divide(g):
    cy, half = plus_box(g)
    g.bar(0, g.w, cy)
    g.dot(g.w / 2, cy + g.hy + 2)
    g.dot(g.w / 2, cy - g.hy - 2 - dot_h(g))


@glyph("°", 9, 2)
def _degree(g):
    g.rbox(g.L, g.C - 9 + g.hy, g.R, g.CT, 2)


@glyph("¢", 11, 2)
def _cent(g):
    _c(g)
    cx = g.sx(g.w / 2)
    g.stem(cx, -2 if g.st.D < -4 else 0, g.X + 2)


@glyph("£", 13, 2)
def _pound(g):
    x = g.fx(0.3)
    r = (g.R - x) * 0.6
    g.path([(g.R, g.CT - g.ph), (g.R, g.CT, r * 0.7), (x, g.CT, r), (x, g.B)])
    g.bar(0, g.w, g.B)
    g.bar(0, g.fx(0.75) + g.hx, g.sy(g.C * 0.48))


@glyph("¥", 15, 2)
def _yen(g):
    cx = g.sx(g.w / 2)
    m = g.sy(g.C * 0.55)
    g.line((g.L, g.CT), (g.L, g.sy(g.C * 0.85)), (cx, m), (g.R, g.sy(g.C * 0.85)), (g.R, g.CT))
    g.stem(cx, 0, m + g.hy)
    g.bar(g.fx(0.1) - g.hx, g.fx(0.9) + g.hx, g.sy(g.C * 0.42))
    g.bar(g.fx(0.1) - g.hx, g.fx(0.9) + g.hx, g.sy(g.C * 0.2))


@glyph("¤", 13, 2)
def _currency(g):
    cy = g.sy(g.C * 0.45)
    h = (g.R - g.L) / 2 - 2
    cx = g.w / 2
    g.rbox(g.sx(cx - h), g.sy(cy - h), g.sx(cx + h), g.sy(cy + h), 2)
    ear = min(2.5, cx - h - g.hx)  # the ears stay inside the glyph's columns
    for sx_, sy_ in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
        g.line((cx + sx_ * h, cy + sy_ * h), (cx + sx_ * (h + ear), cy + sy_ * (h + ear)))


@glyph("§", 12, 2)
def _section(g):
    top, bot = g.CT, g.sy(g.st.D * 0.5 + g.hy)
    m1 = g.sy(top - (top - bot) * 0.36)
    m2 = g.sy(top - (top - bot) * 0.64)
    r = (m1 - m2) / 2.2
    g.path([(g.R, top), (g.L, top, r), (g.L, m1, r), (g.R, m1, r), (g.R, m2, r), (g.L, m2)])
    g.path([(g.R, m1), (g.L, m1, r), (g.L, m2, r), (g.R, m2, r), (g.R, bot, r), (g.L, bot)])


@glyph("¶", 13, 2)
def _pilcrow(g):
    x1 = g.fx(0.55)
    m = g.sy(g.C * 0.5)
    g.stem(x1, g.st.D * 0.5, g.C)
    g.stem(g.R, g.st.D * 0.5, g.C)
    g.bar(0, g.w, g.CT)
    g.fill(0, m - g.hy, x1, g.C)
    g.clear(0, g.C - 2, 2, g.C)
    g.clear(0, m - g.hy, 2, m + 1.5 - g.hy)


@glyph("µ", 12, 2)
def _micro(g):
    _u(g)
    g.stem(g.L, g.D, g.X)


@glyph("©", 21, 2)
def _copyright(g):
    g.rbox(g.L, g.B, g.R, g.CT, (g.R - g.L) * 0.3)
    i0, i1 = g.fx(0.3), g.fx(0.72)
    lo, hi = g.sy(g.C * 0.28), g.sy(g.C * 0.72)
    pen = (2, 2)
    g.path([(i1, hi), (i0, hi, 2), (i0, lo, 2), (i1, lo)], pen=pen)


@glyph("®", 21, 2)
def _registered(g):
    g.rbox(g.L, g.B, g.R, g.CT, (g.R - g.L) * 0.3)
    i0, i1 = g.fx(0.32), g.fx(0.7)
    lo, hi = g.sy(g.C * 0.26), g.sy(g.C * 0.74)
    m = g.sy(g.C * 0.52)
    pen = (2, 2)
    g.line((i0, lo), (i0, hi), pen=pen)
    g.path([(i0, hi), (i1, hi, 2), (i1, m, 2), (i0, m)], pen=pen)
    g.line((i0 + 2, m), (i1, lo), pen=pen)


@glyph("™", 21, 4)
def _trademark(g):
    top = g.CT
    lo = g.sy(g.C * 0.55)
    t1 = g.fx(0.36)
    g.bar(0, t1 + g.hx + 1, top)
    tx = g.sx((t1 + g.hx + 1) / 2)
    g.line((tx, lo), (tx, top))
    m0, m1 = g.fx(0.52), g.R
    mm = g.sx((m0 + m1) / 2)
    g.line((m0, lo), (m0, top), (mm, g.sy(g.C * 0.72)), (m1, top), (m1, lo))


# Quotation marks and guillemets.

def quote_mark(g, x, y_top, up):
    """A comma-like mark with its top at y_top (edge): up=True is 6-shaped."""
    if up:
        g.line((x, y_top - 6 + g.hy), (x, y_top - g.hy - 0.5), (x + 1, y_top - g.hy))
    else:
        g.line((x, y_top - g.hy), (x, y_top - 6 + g.hy))


@glyph("‘", 3, 1)
def _lsquo(g):
    g.stem(g.L, g.C - 6, g.C)
    g.clear(2, g.C - 1, 3, g.C)


@glyph("’‚", 3, 1)
def _rsquo(g):
    g.stem(g.L, g.C - 6, g.C)
    g.clear(0, g.C - 6, 1, g.C - 5)


@glyph("“", 9, 2)
def _ldquo(g):
    g.stem(g.L, g.C - 6, g.C)
    g.stem(g.R, g.C - 6, g.C)
    g.clear(2, g.C - 1, 3, g.C)
    g.clear(g.w - 1, g.C - 1, g.w, g.C)


@glyph("”„", 9, 2)
def _rdquo(g):
    g.stem(g.L, g.C - 6, g.C)
    g.stem(g.R, g.C - 6, g.C)
    g.clear(0, g.C - 6, 1, g.C - 5)
    g.clear(g.w - 3, g.C - 6, g.w - 2, g.C - 5)


@glyph("«", 13, 2)
def _laquo(g):
    cy, _ = plus_box(g)
    h = 4 if g.X < 18 else 5
    mid = g.fx(0.5)
    g.line((g.fx(0.42), cy + h), (g.L, cy), (g.fx(0.42), cy - h))
    g.line((g.R, cy + h), (g.fx(0.58), cy), (g.R, cy - h))


@glyph("»", 13, 2)
def _raquo(g):
    cy, _ = plus_box(g)
    h = 4 if g.X < 18 else 5
    g.line((g.L, cy + h), (g.fx(0.42), cy), (g.L, cy - h))
    g.line((g.fx(0.58), cy + h), (g.R, cy), (g.fx(0.58), cy - h))


@glyph("‹", 7, 1)
def _lsaquo(g):
    cy, _ = plus_box(g)
    h = 4 if g.X < 18 else 5
    g.line((g.R, cy + h), (g.L, cy), (g.R, cy - h))


@glyph("›", 7, 1)
def _rsaquo(g):
    cy, _ = plus_box(g)
    h = 4 if g.X < 18 else 5
    g.line((g.L, cy + h), (g.R, cy), (g.L, cy - h))


@glyph("€", 14, 2)
def _euro(g):
    r = rc(g)
    x0 = g.fx(0.2)
    g.path([(g.R, g.CT - g.ph), (g.R, g.CT, r * 0.7), (x0, g.CT, r), (x0, g.B, r), (g.R, g.B, r * 0.7),
            (g.R, g.B + g.ph)])
    g.bar(0, g.fx(0.7) + g.hx, g.sy(g.C * 0.62))
    g.bar(0, g.fx(0.7) + g.hx, g.sy(g.C * 0.38))


# Arrows and triangles: the size of the capitals.

@glyph("←", 15, 2)
def _larrow(g):
    cy = g.sy(g.C * 0.45)
    g.bar(0, g.w, cy)
    h = (g.R - g.L) * 0.42
    g.line((g.L + h, cy + h), (g.L, cy), (g.L + h, cy - h))


@glyph("→", 15, 2)
def _rarrow(g):
    cy = g.sy(g.C * 0.45)
    g.bar(0, g.w, cy)
    h = (g.R - g.L) * 0.42
    g.line((g.R - h, cy + h), (g.R, cy), (g.R - h, cy - h))


@glyph("↑", 13, 2)
def _uarrow(g):
    cx = g.sx(g.w / 2)
    g.stem(cx, 0, g.C)
    h = min((g.R - g.L) / 2, cx - g.L, g.R - cx)  # a thin pen's centre may sit off the middle
    g.line((cx - h, g.CT - h), (cx, g.CT), (cx + h, g.CT - h))


@glyph("↓", 13, 2)
def _darrow(g):
    cx = g.sx(g.w / 2)
    g.stem(cx, 0, g.C)
    h = min((g.R - g.L) / 2, cx - g.L, g.R - cx)
    g.line((cx - h, g.B + h), (cx, g.B), (cx + h, g.B + h))


def tri(g, pts):
    """A filled triangle (pixel edges), with its outline stroked so it holds its corners."""
    (ax, ay), (bx, by), (cx, cy) = pts
    def side(px, py, x0, y0, x1, y1):
        return (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    for col in range(int(math.floor(min(xs))), int(math.ceil(max(xs)))):
        for k in range(int(math.floor(min(ys))), int(math.ceil(max(ys)))):
            px, py = col + 0.5, k + 0.5
            d1 = side(px, py, ax, ay, bx, by)
            d2 = side(px, py, bx, by, cx, cy)
            d3 = side(px, py, cx, cy, ax, ay)
            if (d1 >= 0 and d2 >= 0 and d3 >= 0) or (d1 <= 0 and d2 <= 0 and d3 <= 0):
                g.fill(col, k, col + 1, k + 1)


@glyph("▲", 15, 2)
def _utri(g):
    h = (g.w + 1) // 2
    tri(g, [(0, g.C * 0.45 - h / 2), (g.w, g.C * 0.45 - h / 2), (g.w / 2, g.C * 0.45 + h / 2)])


@glyph("▼", 15, 2)
def _dtri(g):
    h = (g.w + 1) // 2
    tri(g, [(0, g.C * 0.45 + h / 2), (g.w, g.C * 0.45 + h / 2), (g.w / 2, g.C * 0.45 - h / 2)])


@glyph("◀", 9, 1)
def _ltri(g):
    cy = g.C * 0.45
    tri(g, [(g.w, cy - g.w), (g.w, cy + g.w), (0, cy)])


@glyph("▶", 9, 1)
def _rtri(g):
    cy = g.C * 0.45
    tri(g, [(0, cy - g.w), (0, cy + g.w), (g.w, cy)])


@glyph("�", 12, 2)
def _fallback(g):
    """Any character the font has no glyph for: an empty box, as Palm OS drew one."""
    g.rbox(g.L, g.B, g.R, g.CT, 0)


# Small figures: superscripts, fractions, ordinals ------------------------------------------------------------

class SubStyle:
    pass


def small(g, ch, x0, y0, caps=None):
    """Draws ch's skeleton at about half the cap height, its box's bottom-left at
    (x0, y0) in edges. Returns the small glyph's ink width."""
    st = g.st
    sub = Style.__new__(Style)
    sub.__dict__.update(st.__dict__)
    sub.C = caps or (11 if st.C < 24 else 14)
    sub.X = int(sub.C * 0.72)
    sub.A = sub.C
    sub.D = 0
    sub.wscale = st.wscale * (0.6 if st.C < 24 else 0.62)
    w_std, stems, fn, _ = GLYPHS[ord(ch)]
    w = ink_width(sub, w_std, stems)
    sg = G(sub, w)
    sg.dx, sg.dy = x0 + g.dx, y0 + g.dy
    fn(sg)
    g.strokes.extend(sg.strokes)
    g.fills.extend(sg.fills)
    g.clears.extend(sg.clears)
    return w


def small_w(st, ch):
    sub_scale = st.wscale * (0.6 if st.C < 24 else 0.62)
    w_std, stems, _, _ = GLYPHS[ord(ch)]
    counters = w_std - 3 * max(stems, 1)
    return max(stems, 1) * st.pw + int(round(counters * sub_scale))


def sup_digit(ch):
    def fn(g):
        sc = 11 if g.st.C < 24 else 14
        small(g, ch, 0, g.C - sc)
    return fn


for _ch, _cp in (("1", 0xB9), ("2", 0xB2), ("3", 0xB3)):
    GLYPHS[_cp] = ((lambda c: lambda st: small_w(st, c))(_ch), 0, sup_digit(_ch), 0)


def ordinal(ch):
    def fn(g):
        sc = 11 if g.st.C < 24 else 14
        small(g, ch, 0, g.C - sc, caps=sc)
        g.bar(0, g.w, g.sy(g.C - sc - 2 - g.hy))
    return fn


GLYPHS[0xAA] = (lambda st: small_w(st, "o"), 0, ordinal("a"), 0)
GLYPHS[0xBA] = (lambda st: small_w(st, "o"), 0, ordinal("o"), 0)


def fraction(a, b):
    def fn(g):
        sc = 11 if g.st.C < 24 else 14
        wa = small_w(g.st, a)
        small(g, a, 0, g.C - sc)
        wb = small_w(g.st, b)
        small(g, b, g.w - wb, 0)
        g.line((g.sx(wa * 0.6), g.B), (g.sx(g.w - wb * 0.6), g.CT), pen=(g.pw, g.ph))
    return fn


def frac_w(a, b):
    return lambda st: small_w(st, a) + small_w(st, b) + 2


GLYPHS[0xBC] = (frac_w("1", "4"), 0, fraction("1", "4"), 0)
GLYPHS[0xBD] = (frac_w("1", "2"), 0, fraction("1", "2"), 0)
GLYPHS[0xBE] = (frac_w("3", "4"), 0, fraction("3", "4"), 0)


# Accents -------------------------------------------------------------------------------------------------------

ACCENT_H = 5


def acc_y(g, cap):
    return g.C + 1 if cap else g.X + 2


def a_grave(g, cx, y0):
    g.line((cx - 1.5 - (g.pw - 3) * 0.3, y0 + ACCENT_H - g.hy), (cx + 1.5 + (g.pw - 3) * 0.3, y0 + g.hy))


def a_acute(g, cx, y0):
    g.line((cx + 1.5 + (g.pw - 3) * 0.3, y0 + ACCENT_H - g.hy), (cx - 1.5 - (g.pw - 3) * 0.3, y0 + g.hy))


def a_circ(g, cx, y0):
    g.line((cx - 3, y0 + g.hy), (cx, y0 + ACCENT_H - g.hy), (cx + 3, y0 + g.hy))


def a_caron(g, cx, y0):
    g.line((cx - 3, y0 + ACCENT_H - g.hy), (cx, y0 + g.hy), (cx + 3, y0 + ACCENT_H - g.hy))


def a_tilde(g, cx, y0):
    lo, hi = y0 + g.hy, y0 + ACCENT_H - g.hy
    g.line((cx - 3.5, lo), (cx - 1.5, hi), (cx + 1.5, lo), (cx + 3.5, hi))


def a_dier(g, cx, y0):
    dw = g.st.dot[0]
    off = dw / 2 + 1 + (0.5 if dw % 2 == 0 else 0)
    g.dot(cx - off, y0 + 1)
    g.dot(cx + off, y0 + 1)


def a_ring(g, cx, y0):
    g.rbox(cx - 2, y0 + 1, cx + 2, y0 + ACCENT_H - 1 + 0.5, 1, pen=(2, 2))


def a_macron(g, cx, y0):
    g.bar(cx - 4.5, cx + 4.5, y0 + 2.5 - (0 if g.ph % 2 else 0.5))


def a_cedilla(g, cx, y0=None):
    d = g.st.D
    g.line((cx, 0.5), (cx, -1.5))
    g.path([(cx, -1.5), (cx + 2.5, -1.5 + (d + 1.5) * 0.0 - 1, 1.5), (cx + 2.5, d + 1.5, 1.5), (cx - 2.5, d + 1.5)],
           pen=(g.pw, 2) if g.ph == 3 else None)


ACC = {"grave": a_grave, "acute": a_acute, "circ": a_circ, "tilde": a_tilde, "dier": a_dier, "ring": a_ring,
       "caron": a_caron, "macron": a_macron}


def compose(cp, base, acc, cap, w=None, stems=None, cx=None, lsb=0):
    bw, bs, bfn, _ = GLYPHS[ord(base)]
    w_std = w if w is not None else bw
    st_ = stems if stems is not None else bs

    def fn(g):
        bfn(g)
        x = cx(g) if cx else g.sx(g.w / 2)
        ACC[acc](g, x, acc_y(g, cap))
    GLYPHS[cp] = (w_std, st_, fn, lsb)


def a_center(g):
    return g.sx((g.L + g.R) / 2 - 1 + (0 if g.pw == 3 else 0))


for _cp, _base, _acc in [
    (0xC0, "A", "grave"), (0xC1, "A", "acute"), (0xC2, "A", "circ"), (0xC3, "A", "tilde"), (0xC4, "A", "dier"),
    (0xC8, "E", "grave"), (0xC9, "E", "acute"), (0xCA, "E", "circ"), (0xCB, "E", "dier"),
    (0xD1, "N", "tilde"), (0xD2, "O", "grave"), (0xD3, "O", "acute"), (0xD4, "O", "circ"), (0xD5, "O", "tilde"),
    (0xD6, "O", "dier"), (0xD9, "U", "grave"), (0xDA, "U", "acute"), (0xDB, "U", "circ"), (0xDC, "U", "dier"),
    (0xDD, "Y", "acute"),
]:
    compose(_cp, _base, _acc, True)

for _cp, _base, _acc in [
    (0xE0, "a", "grave"), (0xE1, "a", "acute"), (0xE2, "a", "circ"), (0xE3, "a", "tilde"), (0xE4, "a", "dier"),
    (0xE5, "a", "ring"), (0xE8, "e", "grave"), (0xE9, "e", "acute"), (0xEA, "e", "circ"), (0xEB, "e", "dier"),
    (0xF1, "n", "tilde"), (0xF2, "o", "grave"), (0xF3, "o", "acute"), (0xF4, "o", "circ"), (0xF5, "o", "tilde"),
    (0xF6, "o", "dier"), (0xF9, "u", "grave"), (0xFA, "u", "acute"), (0xFB, "u", "circ"), (0xFC, "u", "dier"),
    (0xFD, "y", "acute"), (0xFF, "y", "dier"),
]:
    compose(_cp, _base, _acc, False)


def _cap_i(acc):
    def fn(g):
        cx = g.sx(g.w / 2)
        g.stem(cx, 0, g.C)
        ACC[acc](g, cx, acc_y(g, True))
    return fn


def _small_i(acc):
    def fn(g):
        cx = g.sx(g.w / 2)
        g.stem(cx, 0, g.X)
        ACC[acc](g, cx, acc_y(g, False))
    return fn


for _cp, _acc in ((0xCC, "grave"), (0xCD, "acute"), (0xCE, "circ"), (0xCF, "dier")):
    GLYPHS[_cp] = (11 if _acc == "dier" else 9, 1, _cap_i(_acc), 0)
for _cp, _acc in ((0xEC, "grave"), (0xED, "acute"), (0xEE, "circ"), (0xEF, "dier")):
    GLYPHS[_cp] = (11 if _acc == "dier" else 9, 1, _small_i(_acc), 0)


@glyph("Å", 15, 2)
def _Aring(g):
    r = rc(g)
    top = g.C - 2
    g.path([(g.L, g.B), (g.L, top - g.hy, r), (g.R, top - g.hy, r), (g.R, g.B)])
    g.bar(0, g.w, g.sy(g.C * 0.42))
    cx = g.sx(g.w / 2)
    g.rbox(cx - 2, top + 1, cx + 2, top + 5.5, 1, pen=(2, 2))


@glyph("Ç", 14, 2)
def _Ccedil(g):
    _C(g)
    a_cedilla(g, g.sx(g.w / 2))


@glyph("ç", 11, 2)
def _ccedil(g):
    _c(g)
    a_cedilla(g, g.sx(g.w / 2))


@glyph("Æ", 21, 3)
def _AE(g):
    mx = g.fx(0.5)
    r = rc(g)
    g.path([(g.L, g.B), (g.L, g.CT, r), (g.R, g.CT)])
    g.stem(mx, 0, g.C)
    g.bar(0, mx + g.hx, g.sy(g.C * 0.45))
    g.bar(mx - g.hx, g.w - g.pw * 0.67, g.sy(g.C * 0.52))
    g.bar(mx - g.hx, g.w, g.B)


@glyph("æ", 19, 3)
def _ae(g):
    r = (g.R - g.L) * 0.22
    mx = g.fx(0.5)
    m = g.mid(g.B, g.T)
    g.path([(g.L + 0.5, g.T), (mx, g.T, r), (mx, g.B)])
    g.path([(mx, m), (g.L, m, r * 0.8), (g.L, g.B, r * 0.8), (mx, g.B)])
    m2 = m + (0 if g.X < 18 else 1)
    g.path([(mx, m2), (g.R, m2), (g.R, g.T, r), (mx, g.T)])
    g.path([(mx, g.B), (g.R, g.B)])


@glyph("Ð", 15, 2)
def _ETH(g):
    x0 = g.fx(0.15)
    r = rc(g) * 1.2
    g.stem(x0, 0, g.C)
    g.path([(x0, g.CT), (g.R, g.CT, r), (g.R, g.B, r), (x0, g.B)])
    g.bar(0, g.fx(0.5) + g.hx, g.sy(g.C * 0.5))


@glyph("ð", 12, 2)
def _eth(g):
    r = r_corner(g)
    g.rbox(g.L, g.B, g.R, g.T, r)
    top = g.sy(g.C - g.hy)
    g.line((g.R, g.T - 1), (g.R, g.T + 1), (g.fx(0.4), top))
    g.line((g.fx(0.2), g.sy(g.C * 0.8)), (g.R, g.sy(g.C * 0.9)), pen=(g.pw, 2))


@glyph("Ø", 15, 2)
def _Oslash(g):
    _O(g)
    g.line((g.L, g.B), (g.R, g.CT))


@glyph("ø", 12, 2)
def _oslash(g):
    _o(g)
    g.line((g.L, g.B), (g.R, g.T))


@glyph("Þ", 14, 2)
def _THORN(g):
    g.stem(g.L, 0, g.C)
    lo, hi = g.sy(g.C * 0.22), g.sy(g.C * 0.78)
    r = (hi - lo) / 2
    g.path([(g.L, hi), (g.R, hi, r), (g.R, lo, r), (g.L, lo)])


@glyph("þ", 12, 2)
def _thorn(g):
    _p(g)
    g.stem(g.L, 0, g.A)


@glyph("ß", 12, 2)
def _szlig(g):
    m = g.sy(g.C * 0.55)
    r = (g.CT - m) / 2
    r2 = (m - g.B) / 2
    g.path([(g.L, g.B), (g.L, g.CT, r), (g.R - g.pw * 0.5, g.CT, r), (g.R - g.pw * 0.5, m, r), (g.fx(0.4), m)])
    g.path([(g.fx(0.4), m), (g.R, m, r2), (g.R, g.B, r2), (g.fx(0.4), g.B)])


@glyph("ý", 12, 2)
def _yacute(g):
    _y(g)
    a_acute(g, g.sx(g.w / 2), acc_y(g, False))


def spacing_accent(acc):
    def fn(g):
        ACC[acc](g, g.sx(g.w / 2), g.C - ACCENT_H + 1)
    return fn


for _cp, _acc in ((0x60, "grave"), (0xA8, "dier"), (0xAF, "macron"), (0xB4, "acute")):
    GLYPHS[_cp] = (11 if _acc == "dier" else 9, 1, spacing_accent(_acc), 0)


@glyph("\u00b8", 9, 1)
def _cedilla_spacing(g):
    a_cedilla(g, g.sx(g.w / 2))


# --- Writing the grid files ------------------------------------------------------------------------------------

def draw(st, cp):
    if st.family == "compact":
        return draw_compact(st, cp)
    return draw_stroked(st, cp)


def draw_stroked(st, cp):
    w_std, stems, fn, lsb = GLYPHS[cp]
    if cp in (0x20, 0xA0):
        w = st.space - st.gap
    elif callable(w_std):
        w = w_std(st)
        w = max(st.grid, int(round(w / st.grid)) * st.grid)
    else:
        w = ink_width(st, w_std, stems)
    g = G(st, w)
    fn(g)
    adv = w + st.gap
    grid = rasterize(st, g, adv)
    return to_blocks(grid, st.grid, BLOCK_MIN) if st.grid > 1 else grid


# --- Compact: drawn by hand in blocks (tools/fonts/compact_hand.py) ----------------------------------------------

def _parse(entry):
    top, rows = entry
    rows = rows.split("/")
    w = len(rows[0])
    for r in rows:
        if len(r) != w or set(r) - set("#."):
            raise ValueError("a hand glyph's rows must be one width of '#' and '.': %r" % (entry,))
    return top, rows, w


def _regular(st):
    """The regular style of a Compact bold one, whose drawing it widens."""
    key = st.key.replace("-bold", "").replace("bold", "standard")
    return [s for s in STYLES if s.family == st.family and s.key == key][0]


def _stroked_blocks(st, cp):
    """A glyph the hand table lacks: the stroked skeleton on the block grid,
    as (top, rows, width) in blocks."""
    g = draw_stroked(st, cp)
    k = st.grid
    rows = ["".join("#" if g[r][c] else "." for c in range(0, len(g[0]), k)) for r in range(0, len(g), k)]
    w = len(rows[0]) - st.gap // k
    rows = [r[:w] for r in rows]
    inked = [i for i, r in enumerate(rows) if "#" in r]
    if not inked:
        return 0, [], w
    top = st.ascent // k - inked[0]
    return top, rows[inked[0]:inked[-1] + 1], w


def _embolden(he):
    """Palm's way to a bold: every block also inks the one to its right, so
    verticals are two blocks; a gap of one block between two inked blocks
    stays open."""
    top, rows, w = he
    out = []
    for r in rows:
        r = r + "."
        o = []
        for c in range(w + 1):
            ink = r[c] == "#"
            if not ink and c > 0 and r[c - 1] == "#" and not (c + 1 < len(r) and r[c + 1] == "#"):
                ink = True
            o.append("#" if ink else ".")
        out.append("".join(o))
    return top, out, w + 1


def _compose(st, base, acc, cap):
    import compact_hand
    top, rows, w = base
    a_rows = compact_hand.ACCENTS[acc]
    aw, ah = len(a_rows[0]), len(a_rows)
    k = st.grid
    if acc == "cedilla":
        a_top = 0
    else:
        a_top = (st.C if cap else st.X) // k + 1 + ah
    W = max(w, aw)
    bx = (W - w) // 2
    ax = int(math.floor(bx + (w - 1) / 2 - (aw - 1) / 2 + 0.5))
    ax = max(0, min(W - aw, ax))
    new_top = max(top, a_top)
    bottom = min(top - len(rows), a_top - ah)
    canvas = [["."] * W for _ in range(new_top - bottom)]
    for i, r in enumerate(rows):
        for c, v in enumerate(r):
            if v == "#":
                canvas[new_top - top + i][bx + c] = "#"
    for i, r in enumerate(a_rows):
        for c, v in enumerate(r):
            if v == "#":
                canvas[new_top - a_top + i][ax + c] = "#"
    return new_top, ["".join(r) for r in canvas], W


def compact_blocks(st, cp):
    """A Medium glyph as (top, rows, width) in blocks, without its spacing."""
    sys.path.insert(0, HERE)
    import compact_hand
    bold = st.key.endswith("bold")
    reg = _regular(st) if bold else st
    table = compact_hand.LARGE if reg.key == "large" else compact_hand.STANDARD
    ch = chr(cp)
    k = st.grid
    if ch in compact_hand.COMPOSED:
        base_ch, acc = compact_hand.COMPOSED[ch]
        if base_ch == "\u0131":  # the dotless i
            x = reg.X // k
            base = (x, ["#"] * x, 1)
        else:
            base = compact_blocks(st, ord(base_ch))  # already bold when the style is
        return _compose(reg, base, acc, base_ch.isupper())
    if cp in (0x20, 0xA0):
        return 0, [], st.space // k - st.gap // k
    bold_table = compact_hand.LARGE_BOLD if reg.key == "large" else compact_hand.BOLD
    if bold and ch in bold_table:
        return _parse(bold_table[ch])
    if ch in table:
        he = _parse(table[ch])
    else:
        he = _stroked_blocks(reg, cp)
    return _embolden(he) if bold else he


def draw_compact(st, cp):
    top, rows, w = compact_blocks(st, cp)
    k = st.grid
    gap = st.gap // k
    adv = (w + gap) * k
    grid = [[False] * adv for _ in range(st.line)]
    first = st.ascent // k - top
    for i, r in enumerate(rows):
        hr = first + i
        if not 0 <= hr < st.line // k:
            raise ValueError("ink outside the line at block row %d" % hr)
        for c, v in enumerate(r):
            if v == "#":
                for dy in range(k):
                    for dx in range(k):
                        grid[hr * k + dy][c * k + dx] = True
    return grid


# How many of a block's pixels must be ink for the whole block to be.
BLOCK_MIN = 2


def to_blocks(grid, k, least):
    """The glyph on a grid of k x k blocks, from the line's top and the
    glyph's left: a block is all ink when at least `least` of its pixels
    are, else all paper. The line, the ascent and the advance are multiples
    of k, so the baseline and the spacing fall on block edges."""
    rows, cols = len(grid), len(grid[0])
    out = [[False] * cols for _ in range(rows)]
    for r0 in range(0, rows, k):
        for c0 in range(0, cols, k):
            n = sum(grid[r][c] for r in range(r0, min(r0 + k, rows)) for c in range(c0, min(c0 + k, cols)))
            if n >= least:
                for r in range(r0, min(r0 + k, rows)):
                    for c in range(c0, min(c0 + k, cols)):
                        out[r][c] = True
    return out


def grid_text(grid):
    return "\n".join("".join("#" if v else "." for v in row) for row in grid)


def charset(st):
    if st.charset == "digits-large":
        return sorted(ord(c) for c in " -.0123456789:\u2212\ufffd")
    if st.charset == "digits-medium":
        return sorted(set(list(range(0x20, 0x7F)) + [0xD7, 0xF7, 0x2026, 0x2212, 0xFFFD]))
    return sorted(GLYPHS.keys())


def preview(path, sets, scale=4):
    """The text styles' glyphs, 4x, as a PNG: an aid while drawing."""
    rows_out = []
    for st in STYLES:
        if st.charset != "text" or st.family not in sets:
            continue
        line = []
        for cp in charset(st):
            try:
                grid = draw(st, cp)
            except ValueError as e:
                print("U+%04X in %s: %s" % (cp, st.name, e), file=sys.stderr)
                continue
            line.append(grid)
        # Wrap into lines of at most 470 px.
        cur, cur_w = [], 0
        for grid in line:
            gw = len(grid[0]) + 2
            if cur_w + gw > 470 and cur:
                rows_out.append((st, cur))
                cur, cur_w = [], 0
            cur.append(grid)
            cur_w += gw
        if cur:
            rows_out.append((st, cur))
    width = 480
    height = sum(st.line + 4 for st, _ in rows_out)
    img = [[255] * width for _ in range(height)]
    y = 0
    for st, grids in rows_out:
        x = 4
        for grid in grids:
            for r, row in enumerate(grid):
                for c, v in enumerate(row):
                    if v:
                        img[y + r][x + c] = 0
            # A light baseline tick under each glyph.
            x += len(grid[0]) + 2
        y += st.line + 4
    write_png(path, img, scale)


def write_png(path, img, scale):
    h = len(img)
    w = len(img[0])
    raw = bytearray()
    for row in img:
        line = bytearray([0])
        for v in row:
            line.extend([v] * scale)
        for _ in range(scale):
            raw.extend(line)
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 0, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


SET_ABOUT = {"classic": "the Classic family", "thin": "the Thin family", "compact": "the Compact family",
             "digits": "the display digits"}

HEADER = """# {name}, {about}: one of the system's pixel fonts (docs/fonts.md).
# This project's own drawing, under its MIT License (LICENSE). Drawn fresh on
# this panel's grid; not traced from or derived from any other font's glyphs.
#
# Each glyph is "glyph U+XXXX" and then {line} rows, the font's whole line from
# its top: '#' is ink, '.' is paper. The baseline is under row {ascent} (the
# {ascent_th} row). A row's width is the glyph's advance, its blank columns on
# the right included. Edit a glyph here, then run scripts/generate_fonts.sh.
"""


def ordinal_suffix(n):
    return "%d%s" % (n, "th" if 10 <= n % 100 <= 20 else {1: "st", 2: "nd", 3: "rd"}.get(n % 10, "th"))


def label(cp):
    ch = chr(cp)
    if cp in (0x20, 0xA0, 0xAD) or not ch.isprintable():
        return ""
    return " " + ch


def read_grid_file(path):
    """The glyph blocks already in a file, by codepoint, as text."""
    blocks = {}
    if not os.path.exists(path):
        return blocks
    cur = None
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("glyph U+"):
                cur = int(line.split()[1][2:], 16)
                blocks[cur] = []
            elif cur is not None and line and line[0] in "#.":
                blocks[cur].append(line)
    return {cp: "\n".join(rows) for cp, rows in blocks.items()}


def write_style(st, redraw, redraw_all):
    folder = os.path.join(FONTS_DIR, st.family)
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, st.key + ".txt")
    old = read_grid_file(path)
    parts = [HEADER.format(name=st.name, about=SET_ABOUT[st.family], line=st.line, ascent=st.ascent, ascent_th=ordinal_suffix(st.ascent))]
    parts.append("font: %s\nline: %d\nascent: %d\ncaps: %d\nxheight: %d\ndescent: %d\nfallback: U+FFFD\n"
                 % (st.name, st.line, st.ascent, st.C, st.X, st.line - st.ascent))
    drawn = kept = 0
    for cp in charset(st):
        if cp in old and not redraw_all and cp not in redraw:
            body = old[cp]
            kept += 1
        else:
            body = grid_text(draw(st, cp))
            drawn += 1
        parts.append("glyph U+%04X%s\n%s\n" % (cp, label(cp), body))
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(parts))
    print("%s: %d drawn, %d kept" % (path, drawn, kept))


def parse_redraw(spec):
    out = set()
    for item in spec.split(","):
        item = item.strip()
        if not item:
            continue
        out.add(int(item[2:], 16) if item.upper().startswith("U+") else ord(item))
    return out


def main(argv):
    sets = [argv[argv.index("--set") + 1]] if "--set" in argv else SETS
    for name in sets:
        if name not in SETS:
            print("unknown set %s (one of %s)" % (name, ", ".join(SETS)), file=sys.stderr)
            return 2
    if "--preview" in argv:
        preview(argv[argv.index("--preview") + 1], sets)
        return 0
    redraw = parse_redraw(argv[argv.index("--redraw") + 1]) if "--redraw" in argv else set()
    for st in STYLES:
        # Compact's, Classic's and Thin's Standard and Bold are round 2's,
        # drawn by tools/fonts/compact_v2.py, classic_v2.py and thin_v2.py;
        # this draws only their round 1 Large styles.
        if st.family in ("compact", "classic", "thin") and st.key in ("standard", "bold"):
            continue
        if st.family in sets:
            write_style(st, redraw, "--redraw-all" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
