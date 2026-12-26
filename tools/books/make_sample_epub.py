#!/usr/bin/env python3
"""Writes a small EPUB for trying the Reader (docs/reader.md) with no real
book: the simulator's card (sim_test.sh) and a card for the device.

    python3 tools/books/make_sample_epub.py [--cover] OUT.epub

With --cover the book has a cover picture: a PNG drawn here (a lighthouse
at dusk), named by EPUB 3's cover-image property and EPUB 2's
<meta name="cover">, for the library's covers (docs/reader.md#covers).

The text is written for this project (a lighthouse keeper's year, in three
chapters), so it can be published with it under its MIT License. The book
is EPUB 3 with an EPUB 2 NCX beside the navigation document, its mimetype
stored first and everything else deflated, as real books are. The same
input always gives the same bytes (fixed timestamps), so screenshots of it
stay the same from run to run. Python's standard library only.
"""

import struct
import sys
import zipfile
import zlib

TITLE = "The Keeper's Year"
AUTHOR = "PxOS Sample"

SENTENCES = [
    "The keeper climbed the stairs at dusk, one hundred and twelve of them, and lit the lamp.",
    "Below him the water turned from grey to black, and the first ship's lights came up out of the south.",
    "He wrote the weather in the log: wind from the west, a little rain, the glass falling.",
    "On clear nights he could see the town across the bay, its windows going out one by one.",
    "There was bread to bake on Tuesdays, and the brass to polish every morning without fail.",
    "Once a month the supply boat came, if the sea allowed it, with letters and tea and oil.",
    "He kept a small garden in the lee of the wall, where the salt wind could not reach the beans.",
    "The gulls knew him, and waited on the rail for the crusts he saved from his breakfast.",
    "In winter the storms came one after another, and the whole tower hummed like a struck bell.",
    "He did not mind the quiet; it was the noise of the town that he had never learned to like.",
    "Some evenings he read by the lamp's spare wick, a chapter at a time, and slept well after.",
    "When the fog came in he wound the horn's clockwork every hour, and counted the ships by their bells.",
]


def paragraph(i):
    return " ".join(SENTENCES[(i * 5 + k) % len(SENTENCES)] for k in range(4))


def chapter(title, subtitle, first, count, extra=""):
    paras = "\n".join("<p>%s</p>" % paragraph(first + i) for i in range(count))
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n'
        '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">\n'
        "<head><title>%s</title></head>\n<body>\n<h1>%s</h1>\n<h2>%s</h2>\n%s\n%s\n</body>\n</html>\n"
        % (title, title, subtitle, paras, extra)
    )


CHAPTERS = [
    ("Spring", "The lamp and the log", 0, 8, ""),
    (
        "Summer",
        "Visitors",
        3,
        6,
        "<p>What the supply boat brought in June:</p>\n<ul><li>Oil for the lamp, forty gallons</li>"
        "<li>Wicks, trimmed and boxed</li><li>Flour, tea and salt</li><li>Two letters &amp; a parcel</li></ul>",
    ),
    ("Autumn", "Storms", 7, 7, "<p>Last line of the log: <em>all well, the light burning.</em></p>"),
]


def cover_png(w=300, h=450):
    """A lighthouse at dusk, as an 8-bit RGB PNG."""
    horizon = h * 7 // 10
    tx, tw, top = w * 44 // 100, w * 12 // 100, h * 3 // 10
    lamp_x, lamp_y, lamp_r = tx + tw / 2, top - h / 20, tw * 0.6
    rows = []
    for y in range(h):
        row = bytearray([0])  # no filter
        for x in range(w):
            if y >= horizon:
                px = (90, 100, 120) if ((y - horizon) // 9 + x // 40) % 4 == 0 else (20, 30, 50)
            elif (x - lamp_x) ** 2 + (y - lamp_y) ** 2 < lamp_r ** 2:
                px = (255, 240, 200)
            elif tx <= x < tx + tw and y >= top:
                px = (245, 245, 240) if ((y - top) // (h // 12)) % 2 == 0 else (150, 20, 20)
            else:
                v = 30 + 190 * y // horizon
                px = (v, v * 9 // 10, min(255, v + 30))
            row += bytes(px)
        rows.append(bytes(row))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))


def main():
    args = sys.argv[1:]
    with_cover = "--cover" in args
    args = [a for a in args if a != "--cover"]
    if len(args) != 1:
        sys.stderr.write(__doc__)
        return 2
    out = args[0]
    manifest, spine, nav, ncx = [], [], [], []
    files = {}
    cover_meta = ""
    if with_cover:
        files["OEBPS/images/cover.png"] = cover_png()
        manifest.append('<item id="cover" href="images/cover.png" media-type="image/png" properties="cover-image"/>')
        cover_meta = '<meta name="cover" content="cover"/>\n'

    for i, (title, subtitle, first, count, extra) in enumerate(CHAPTERS):
        cid = "ch%d" % (i + 1)
        href = "text/%s.xhtml" % cid
        files["OEBPS/" + href] = chapter(title, subtitle, first, count, extra)
        manifest.append('<item id="%s" href="%s" media-type="application/xhtml+xml"/>' % (cid, href))
        spine.append('<itemref idref="%s"/>' % cid)
        nav.append('<li><a href="%s">%s</a></li>' % (href, title))
        ncx.append(
            '<navPoint id="np%d" playOrder="%d"><navLabel><text>%s</text></navLabel>'
            '<content src="%s"/></navPoint>' % (i + 1, i + 1, title, href)
        )
    files["OEBPS/nav.xhtml"] = (
        '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n'
        '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">\n'
        '<head><title>Contents</title></head>\n<body>\n<nav epub:type="toc"><h1>Contents</h1><ol>\n%s\n</ol></nav>\n'
        "</body>\n</html>\n" % "\n".join(nav)
    )
    files["OEBPS/toc.ncx"] = (
        '<?xml version="1.0" encoding="utf-8"?>\n<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">\n'
        "<docTitle><text>%s</text></docTitle>\n<navMap>\n%s\n</navMap>\n</ncx>\n" % (TITLE, "\n".join(ncx))
    )
    files["OEBPS/content.opf"] = (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">\n'
        '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">\n'
        '<dc:identifier id="id">urn:uuid:00000000-0000-4000-8000-000000000001</dc:identifier>\n'
        "<dc:title>%s</dc:title>\n<dc:creator>%s</dc:creator>\n<dc:language>en</dc:language>\n"
        '<meta property="dcterms:modified">2026-12-04T00:00:00Z</meta>\n%s</metadata>\n'
        "<manifest>\n%s\n"
        '<item id="nav" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/>\n'
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>\n'
        '</manifest>\n<spine toc="ncx">\n%s\n</spine>\n</package>\n'
        % (TITLE, AUTHOR, cover_meta, "\n".join(manifest), "\n".join(spine))
    )
    container = (
        '<?xml version="1.0"?>\n<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">\n'
        '<rootfiles>\n<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>\n'
        "</rootfiles>\n</container>\n"
    )
    stamp = (2026, 12, 4, 0, 0, 0)
    with zipfile.ZipFile(out, "w") as z:
        def add(name, data, method):
            info = zipfile.ZipInfo(name, stamp)
            info.compress_type = method
            info.external_attr = 0o644 << 16
            z.writestr(info, data)

        add("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        add("META-INF/container.xml", container, zipfile.ZIP_DEFLATED)
        for name in sorted(files):
            # Pictures stored, as they are packed already; text deflated.
            add(name, files[name], zipfile.ZIP_STORED if name.endswith(".png") else zipfile.ZIP_DEFLATED)
    return 0


if __name__ == "__main__":
    sys.exit(main())
