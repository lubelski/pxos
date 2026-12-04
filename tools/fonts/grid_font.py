"""Read the pixel fonts' grid files (fonts/<set>/<style>.txt, docs/fonts.md)
and write simple PNGs, for the font tools here that only look at fonts.

A font is named by a set ("thin", which is its Standard), a set and style
("thin/bold", "digits/digits-large") or a path to a grid file.
"""
import os
import struct
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FONTS = os.path.join(REPO, "fonts")
SETS = ("classic", "thin", "compact", "block")


class Font:
    def __init__(self, name, meta, glyphs, kerns):
        self.name = name          # as given, or relative to fonts/ without .txt
        self.meta = meta          # header fields: line, ascent, caps, xheight, ...
        self.glyphs = glyphs      # codepoint -> list of rows, '#' ink, '.' paper
        self.kerns = kerns        # (left, right) codepoints -> px, negative is closer

    @property
    def line(self):
        return int(self.meta.get("line") or len(next(iter(self.glyphs.values()))))

    def glyph(self, cp):
        g = self.glyphs.get(cp)
        if g is None:
            fb = self.meta.get("fallback", "U+FFFD")
            g = self.glyphs.get(int(fb[2:], 16)) if fb.startswith("U+") else None
        return g


def font_path(name):
    if os.path.exists(name) and name.endswith(".txt"):
        return name
    if "/" not in name:
        name += "/standard"
    path = os.path.join(FONTS, name + ".txt")
    if not os.path.exists(path):
        raise SystemExit("no font %s (looked for %s)" % (name, os.path.relpath(path)))
    return path


def load(name):
    path = font_path(name)
    meta, glyphs, kerns, cur = {}, {}, {}, None
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("glyph U+"):
                cur = glyphs.setdefault(int(line.split()[1][2:], 16), [])
                continue
            if cur is None:
                if line.startswith("#"):
                    continue
                if line.startswith("kern "):
                    _, a, b, n = line.split()
                    kerns[(int(a[2:], 16), int(b[2:], 16))] = int(n)
                elif ":" in line:
                    k, v = line.split(":", 1)
                    meta[k.strip()] = v.strip()
                continue
            if line and set(line) <= set("#."):
                cur.append(line)
    rel = os.path.relpath(path, FONTS)
    shown = rel[:-4] if not rel.startswith("..") else name
    return Font(shown, meta, glyphs, kerns)


def all_fonts():
    """Every grid file of the collection and the digits, as names."""
    out = []
    for s in SETS:
        out += ["%s/standard" % s, "%s/bold" % s]
    out += ["digits/digits-medium", "digits/digits-large"]
    return [n for n in out if os.path.exists(os.path.join(FONTS, n + ".txt"))]


def write_gray_png(path, rows):
    """rows: lists of 0-255 values, all the same length."""
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(r) for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
