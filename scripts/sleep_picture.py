#!/usr/bin/env python3
"""Make a sleep picture (docs/wxos.md, "Sleep pictures") from a source image: crop
it to the panel's 3:5, scale it to 480 x 800, set its levels, and dither it to
1 bit. Writes, into OUT_DIR (src/picture/sleep/ by default):

  KEY.cpp  the picture as it is stored: 48,000 bytes, rows top to bottom,
           60 bytes a row, the leftmost pixel in the byte's high bit, 1 for
           black, deflated (raw deflate, RFC 1951, as book/inflate.h reads
           it). src/picture/sleep_pictures.cpp lists it by its array's name,
           kPicture followed by KEY in camel case ("great-wave":
           kPictureGreatWave), and its length's, that name and Bytes.
  KEY.png  the same pixels as a 1-bit PNG, for looking at.

Usage:
  sleep_picture.py SOURCE KEY [--box X,Y,W] [--levels BLACK,WHITE]
                   [--gamma G] [--dither atkinson|floyd] [--out-dir DIR]
  sleep_picture.py --repack KEY [--out-dir DIR]
  sleep_picture.py --check [--out-dir DIR]

--repack writes KEY.cpp again from KEY.png, keeping the command in its
header, with no source needed. --check exits 1 unless every KEY.cpp in
OUT_DIR inflates to exactly its KEY.png's pixels (host_test.sh runs it).

SOURCE is a PNG (8-bit gray, gray-alpha, RGB or RGBA, as compare_renders.py
reads), or on macOS any image sips opens (JPEG, TIFF), which sips turns into
a PNG no more than 2,000 px on its long side first. --box is the crop: its
top-left corner and its width, each a fraction of the source's width or
height (0 to 1); its height follows from 3:5. By default the largest 3:5 box,
centred. --levels maps the gray BLACK and below to black and WHITE and above
to white (default 0,255); --gamma above 1 lightens the middle tones.
Atkinson's dither (the default) keeps line work crisp and lets the darkest
and lightest tones go flat; Floyd and Steinberg's keeps more tone and more
noise.

The arguments are written into KEY.cpp's header, with the source's file name
and not its path, so a picture can be made again; the sources and their
licences are in OUT_DIR/SOURCES.md. Python's standard library only (and
sips, for a source that is not a PNG).
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from compare_renders import read_png  # noqa: E402

W, H = 480, 800
ROW_BYTES = W // 8


def load_gray(path):
    """(w, h, gray bytes) of any image: a PNG directly, else through sips."""
    with open(path, "rb") as f:
        png = f.read(8) == b"\x89PNG\r\n\x1a\n"
    if png:
        return read_png(path)
    if not shutil.which("sips"):
        sys.exit("sleep_picture.py: %s is not a PNG, and sips (macOS) is not here to convert it" % path)
    # Made smaller only: -Z alone would make a small source larger too.
    size = subprocess.run(["sips", "-g", "pixelWidth", "-g", "pixelHeight", path], check=True,
                          capture_output=True, text=True).stdout.split()
    longest = max(int(size[i + 1]) for i, word in enumerate(size) if word in ("pixelWidth:", "pixelHeight:"))
    shrink = ["-Z", "2000"] if longest > 2000 else []
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "source.png")
        subprocess.run(["sips", "-s", "format", "png"] + shrink + [path, "--out", out],
                       check=True, stdout=subprocess.DEVNULL)
        return read_png(out)


def crop_box(sw, sh, box):
    """The crop in source pixels (x, y, w, h), 3:5, inside the source."""
    if box is None:
        w = min(sw, sh * 3 / 5)
        h = w * 5 / 3
        return (sw - w) / 2, (sh - h) / 2, w, h
    fx, fy, fw = box
    w = fw * sw
    h = w * 5 / 3
    x, y = fx * sw, fy * sh
    if x < 0 or y < 0 or x + w > sw + 0.5 or y + h > sh + 0.5:
        sys.exit("sleep_picture.py: --box %s,%s,%s runs off the %d x %d source (its height %.0f px)"
                 % (fx, fy, fw, sw, sh, h))
    return x, y, min(w, sw - x), min(h, sh - y)


def scale(gray, sw, box):
    """The box averaged down to W x H, each pixel the mean of the source area
    it covers, parts of pixels counted by the part covered. Floats 0-255."""
    bx, by, bw, bh = box

    def spans(start, length, n):
        # For each output pixel, [(source index, weight)], weights summing to 1.
        step = length / n
        out = []
        for i in range(n):
            a, b = start + i * step, start + (i + 1) * step
            parts, k = [], int(a)
            while k < b:
                cover = min(b, k + 1) - max(a, k)
                if cover > 1e-9:
                    parts.append((k, cover / step))
                k += 1
            out.append(parts)
        return out

    xs, ys = spans(bx, bw, W), spans(by, bh, H)
    # Across first, each source row once.
    rows = {}
    for parts in ys:
        for k, _ in parts:
            if k not in rows:
                line = gray[k * sw:(k + 1) * sw]
                rows[k] = [sum(line[j] * wt for j, wt in p) for p in xs]
    out = []
    for parts in ys:
        acc = [0.0] * W
        for k, wt in parts:
            r = rows[k]
            for x in range(W):
                acc[x] += r[x] * wt
        out.extend(acc)
    return out


def levels(px, black, white, gamma):
    span = max(1, white - black)
    out = []
    for v in px:
        t = min(1.0, max(0.0, (v - black) / span))
        out.append(255.0 * t ** (1.0 / gamma))
    return out


def dither(px, way):
    """To 0 (black) and 255 (white) in place, left to right, top to bottom."""
    if way == "atkinson":
        spread = [(1, 0, 1 / 8), (2, 0, 1 / 8), (-1, 1, 1 / 8), (0, 1, 1 / 8), (1, 1, 1 / 8), (0, 2, 1 / 8)]
    else:
        spread = [(1, 0, 7 / 16), (-1, 1, 3 / 16), (0, 1, 5 / 16), (1, 1, 1 / 16)]
    for y in range(H):
        for x in range(W):
            i = y * W + x
            old = px[i]
            new = 255.0 if old >= 128 else 0.0
            px[i] = new
            err = old - new
            for dx, dy, wt in spread:
                xx, yy = x + dx, y + dy
                if 0 <= xx < W and yy < H:
                    px[yy * W + xx] += err * wt
    return px


def pack(px):
    """Rows of ROW_BYTES, the leftmost pixel the high bit, 1 black."""
    out = bytearray(ROW_BYTES * H)
    for y in range(H):
        for x in range(W):
            if px[y * W + x] < 128:
                out[y * ROW_BYTES + x // 8] |= 0x80 >> (x % 8)
    return bytes(out)


def write_png_1bit(path, bits):
    # PNG's 1-bit gray is 1 for white: the stored bits inverted.
    raw = b"".join(b"\x00" + bytes(b ^ 0xFF for b in bits[y * ROW_BYTES:(y + 1) * ROW_BYTES]) for y in range(H))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 1, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def array_name(key):
    return "kPicture" + "".join(part.capitalize() for part in key.split("-"))


def deflate(bits):
    """Raw deflate (no zlib header), as small as zlib makes it."""
    z = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    return z.compress(bits) + z.flush()


def write_cpp(path, key, bits, made_with):
    name = array_name(key)
    packed = deflate(bits)
    lines = [
        "// Sleep picture \"%s\" (src/picture/sleep/SOURCES.md): 480 x 800, 1 bit," % key,
        "// rows top to bottom, 60 bytes a row, the leftmost pixel in the high bit,",
        "// 1 for black; its 48,000 bytes deflated (raw deflate) to %d." % len(packed),
        "// Generated; do not edit. Made with:",
        "//   " + made_with,
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace picture::art {",
        "",
        "extern const uint8_t %s[%d];" % (name, len(packed)),
        "extern const size_t %sBytes;" % name,
        "const uint8_t %s[%d] = {" % (name, len(packed)),
    ]
    for i in range(0, len(packed), 20):
        lines.append("  " + ",".join("0x%02x" % b for b in packed[i:i + 20]) + ",")
    lines += ["};", "const size_t %sBytes = %d;" % (name, len(packed)), "", "}  // namespace picture::art", ""]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def read_cpp(path):
    """(made_with, the stored bytes) of a KEY.cpp."""
    with open(path) as f:
        text = f.read()
    made_with = None
    lines = text.splitlines()
    for i, line in enumerate(lines):
        if line.endswith("Made with:"):
            made_with = lines[i + 1][len("//   "):]
            break
    body = text[text.index("] = {") + len("] = {"):text.index("};")]
    packed = bytes(int(v, 16) for v in body.replace("\n", "").split(",") if v.strip())
    return made_with, packed


def png_bits(path):
    """A KEY.png's pixels packed as KEY.cpp stores them."""
    w, h, gray = read_png(path)
    if (w, h) != (W, H):
        sys.exit("sleep_picture.py: %s is %d x %d, not %d x %d" % (path, w, h, W, H))
    return pack(gray)


def repack(key, out_dir):
    cpp, png = os.path.join(out_dir, key + ".cpp"), os.path.join(out_dir, key + ".png")
    made_with, _ = read_cpp(cpp) if os.path.exists(cpp) else (None, None)
    if not made_with:
        sys.exit("sleep_picture.py: %s has no \"Made with\" line to keep" % cpp)
    write_cpp(cpp, key, png_bits(png), made_with)
    print("%s: %s.cpp written again from %s.png" % (key, key, key))


def check(out_dir):
    keys = sorted(n[:-4] for n in os.listdir(out_dir) if n.endswith(".cpp"))
    bad = 0
    for key in keys:
        _, packed = read_cpp(os.path.join(out_dir, key + ".cpp"))
        try:
            bits = zlib.decompress(packed, -15)
        except zlib.error:
            bits = None
        if bits != png_bits(os.path.join(out_dir, key + ".png")):
            print("%s.cpp does not inflate to %s.png's pixels: run scripts/sleep_picture.py --repack %s"
                  % (key, key, key), file=sys.stderr)
            bad += 1
    if not keys or bad:
        return 1
    print("sleep pictures current: %s" % ", ".join(keys))
    return 0


def floats(text, n):
    parts = [float(p) for p in text.split(",")]
    if len(parts) != n:
        raise argparse.ArgumentTypeError("expected %d numbers separated by commas" % n)
    return parts


DEFAULT_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "picture", "sleep")


def main():
    if len(sys.argv) > 1 and sys.argv[1] in ("--repack", "--check"):
        ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
        ap.add_argument("--repack", metavar="KEY")
        ap.add_argument("--check", action="store_true")
        ap.add_argument("--out-dir", default=DEFAULT_OUT)
        a = ap.parse_args()
        if a.check:
            return check(a.out_dir)
        repack(a.repack, a.out_dir)
        return 0
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("source")
    ap.add_argument("key", help="lower case and hyphens: great-wave")
    ap.add_argument("--box", type=lambda t: floats(t, 3), help="X,Y,W as fractions of the source")
    ap.add_argument("--levels", type=lambda t: floats(t, 2), default=[0, 255], help="BLACK,WHITE, 0-255")
    ap.add_argument("--gamma", type=float, default=1.0)
    ap.add_argument("--dither", choices=["atkinson", "floyd"], default="atkinson")
    ap.add_argument("--out-dir", default=DEFAULT_OUT)
    a = ap.parse_args()
    if not a.key.replace("-", "").isalnum() or a.key != a.key.lower():
        sys.exit("sleep_picture.py: a key is lower case letters, digits and hyphens")

    sw, sh, gray = load_gray(a.source)
    box = crop_box(sw, sh, a.box)
    px = scale(gray, sw, box)
    px = levels(px, a.levels[0], a.levels[1], a.gamma)
    bits = pack(dither(px, a.dither))

    made_with = "scripts/sleep_picture.py %s %s" % (os.path.basename(a.source), a.key)
    if a.box:
        made_with += " --box %s" % ",".join("%g" % v for v in a.box)
    if a.levels != [0, 255]:
        made_with += " --levels %s" % ",".join("%g" % v for v in a.levels)
    if a.gamma != 1.0:
        made_with += " --gamma %g" % a.gamma
    if a.dither != "atkinson":
        made_with += " --dither %s" % a.dither
    os.makedirs(a.out_dir, exist_ok=True)
    write_cpp(os.path.join(a.out_dir, a.key + ".cpp"), a.key, bits, made_with)
    write_png_1bit(os.path.join(a.out_dir, a.key + ".png"), bits)
    black = sum(bin(b).count("1") for b in bits)
    print("%s: %d x %d source, box %.0f,%.0f %.0fx%.0f, %.0f%% black, %s.cpp and %s.png"
          % (a.key, sw, sh, box[0], box[1], box[2], box[3], 100.0 * black / (W * H), a.key, a.key))


if __name__ == "__main__":
    sys.exit(main())
