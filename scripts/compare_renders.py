#!/usr/bin/env python3
"""Compare two folders of screen renders (the host tests' PNGs) and report
which are new, gone or changed. For each changed one: how many pixels changed,
their bounding box, and a diff image, the new render faded with the changed
pixels drawn over it (red: darker than before, blue: lighter) and the box
outlined in orange. Byte-equal files are unchanged.

Usage: compare_renders.py BEFORE AFTER OUT [--glob PATTERN]...

OUT gets report.txt (also printed), and before/, after/ and diff/ holding
only the files that differ, at the same relative paths. Python's standard
library only: it reads the grayscale PNGs the host tests write
(test/host/portrait_png.h) and any 8-bit gray, gray-alpha, RGB or RGBA PNG.
Exits 0 whether or not anything changed; 2 on bad input.
"""
import argparse
import fnmatch
import os
import shutil
import struct
import sys
import zlib


def read_png(path):
    """(width, height, gray) where gray is a bytes of one 0-255 value a pixel."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat, ihdr = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
    w, h, depth, ctype, _, _, interlace = ihdr
    channels = {0: 1, 2: 3, 4: 2, 6: 4}.get(ctype)
    if channels is None or interlace or (depth != 8 and not (ctype == 0 and depth in (1, 2, 4))):
        raise ValueError("unsupported PNG (color type %d, depth %d)" % (ctype, depth))
    raw = zlib.decompress(b"".join(idat))
    stride = (w * channels * depth + 7) // 8
    bpp = max(1, channels * depth // 8)
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        f, line = raw[i], bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        if f == 1:
            for x in range(bpp, stride):
                line[x] = (line[x] + line[x - bpp]) & 0xFF
        elif f == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 0xFF
        elif f == 3:
            for x in range(stride):
                left = line[x - bpp] if x >= bpp else 0
                line[x] = (line[x] + ((left + prev[x]) >> 1)) & 0xFF
        elif f == 4:
            for x in range(stride):
                a = line[x - bpp] if x >= bpp else 0
                b = prev[x]
                c = prev[x - bpp] if x >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append(bytes(line))
        prev = line
    out = bytearray()
    if depth < 8:
        scale = 255 // ((1 << depth) - 1)
        per = 8 // depth
        mask = (1 << depth) - 1
        table = [bytes(((byte >> (8 - depth * (k + 1))) & mask) * scale for k in range(per)) for byte in range(256)]
        for line in rows:
            out += b"".join(table[byte] for byte in line)[:w]
    elif channels in (1, 2):
        for line in rows:
            out += line[::channels]
    else:
        for line in rows:
            for x in range(0, w * channels, channels):
                r, g, b = line[x], line[x + 1], line[x + 2]
                out.append((r * 299 + g * 587 + b * 114) // 1000)
    return w, h, bytes(out)


def write_rgb_png(path, w, h, rgb):
    raw = b"".join(b"\x00" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def diff_image(path, w, h, old, new):
    """Writes the diff image; returns (changed pixel count, box x0, y0, x1, y1)."""
    faded = new.translate(bytes(170 + v * 85 // 255 for v in range(256)))
    rgb = bytearray(w * h * 3)
    rgb[0::3] = rgb[1::3] = rgb[2::3] = faded
    count, x0, y0, x1, y1 = 0, w, h, -1, -1
    for y in range(h):
        row = slice(y * w, (y + 1) * w)
        if old[row] == new[row]:
            continue
        for x in range(w):
            a, b = old[y * w + x], new[y * w + x]
            if a == b:
                continue
            count += 1
            x0, y0, x1, y1 = min(x0, x), min(y0, y), max(x1, x), max(y1, y)
            i = y * w + x
            rgb[3 * i:3 * i + 3] = b"\xe0\x10\x10" if b < a else b"\x10\x40\xe0"
    if count:
        # The box, 2 px outside the changed pixels, so a single pixel shows.
        bx0, by0, bx1, by1 = max(0, x0 - 2), max(0, y0 - 2), min(w - 1, x1 + 2), min(h - 1, y1 + 2)
        for x in range(bx0, bx1 + 1):
            for y in (by0, by1):
                if y < y0 or y > y1:
                    rgb[3 * (y * w + x):3 * (y * w + x) + 3] = b"\xff\x90\x00"
        for y in range(by0, by1 + 1):
            for x in (bx0, bx1):
                if x < x0 or x > x1:
                    rgb[3 * (y * w + x):3 * (y * w + x) + 3] = b"\xff\x90\x00"
    write_rgb_png(path, w, h, rgb)
    return count, x0, y0, x1, y1


def pngs(root, globs):
    found = set()
    for d, _, files in os.walk(root):
        for f in files:
            if f.endswith(".png"):
                rel = os.path.relpath(os.path.join(d, f), root)
                if not globs or any(fnmatch.fnmatch(rel, g) for g in globs):
                    found.add(rel)
    return found


def copy(src_root, rel, dst_root):
    dst = os.path.join(dst_root, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(os.path.join(src_root, rel), dst)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("before")
    ap.add_argument("after")
    ap.add_argument("out")
    ap.add_argument("--glob", action="append", default=[],
                    help="compare only files whose path relative to the folders matches (fnmatch)")
    a = ap.parse_args()
    for d in (a.before, a.after):
        if not os.path.isdir(d):
            print("compare_renders: no folder %s" % d, file=sys.stderr)
            return 2
    old, new = pngs(a.before, a.glob), pngs(a.after, a.glob)
    if os.path.exists(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)

    added, gone = sorted(new - old), sorted(old - new)
    changed, same = [], 0
    for rel in sorted(old & new):
        pa, pb = os.path.join(a.before, rel), os.path.join(a.after, rel)
        if open(pa, "rb").read() == open(pb, "rb").read():
            same += 1
            continue
        copy(a.before, rel, os.path.join(a.out, "before"))
        copy(a.after, rel, os.path.join(a.out, "after"))
        (w0, h0, g0), (w1, h1, g1) = read_png(pa), read_png(pb)
        if (w0, h0) != (w1, h1):
            changed.append((rel, "size %dx%d -> %dx%d" % (w0, h0, w1, h1)))
            continue
        dst = os.path.join(a.out, "diff", rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        n, x0, y0, x1, y1 = diff_image(dst, w1, h1, g0, g1)
        if n == 0:
            os.remove(dst)
            changed.append((rel, "same pixels, bytes differ"))
        else:
            changed.append((rel, "%d px in x %d-%d, y %d-%d (%dx%d)" % (n, x0, x1, y0, y1, x1 - x0 + 1,
                                                                      y1 - y0 + 1)))
    for rel in added:
        copy(a.after, rel, os.path.join(a.out, "after"))
    for rel in gone:
        copy(a.before, rel, os.path.join(a.out, "before"))

    lines = ["renders: %d unchanged, %d changed, %d new, %d gone" % (same, len(changed), len(added), len(gone))]
    if a.glob:
        lines.append("only: " + " ".join(a.glob))
    for title, items in (("changed", ["%s  %s" % c for c in changed]), ("new", added), ("gone", gone)):
        if items:
            lines.append("")
            lines.append(title + ":")
            lines += ["  " + s for s in items]
    text = "\n".join(lines) + "\n"
    open(os.path.join(a.out, "report.txt"), "w").write(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
