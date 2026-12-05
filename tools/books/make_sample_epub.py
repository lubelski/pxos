#!/usr/bin/env python3
"""Writes a small EPUB for trying the Reader (docs/reader.md) with no real
book: the simulator's card (sim_test.sh) and a card for the device.

    python3 tools/books/make_sample_epub.py OUT.epub

The text is written for this project (a lighthouse keeper's year, in three
chapters), so it can be published with it under its MIT License. The book
is EPUB 3 with an EPUB 2 NCX beside the navigation document, its mimetype
stored first and everything else deflated, as real books are. The same
input always gives the same bytes (fixed timestamps), so screenshots of it
stay the same from run to run. Python's standard library only.
"""

import sys
import zipfile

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


def main():
    if len(sys.argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    out = sys.argv[1]
    manifest, spine, nav, ncx = [], [], [], []
    files = {}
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
        '<meta property="dcterms:modified">2026-12-04T00:00:00Z</meta>\n</metadata>\n'
        "<manifest>\n%s\n"
        '<item id="nav" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/>\n'
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>\n'
        '</manifest>\n<spine toc="ncx">\n%s\n</spine>\n</package>\n' % (TITLE, AUTHOR, "\n".join(manifest), "\n".join(spine))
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
            add(name, files[name], zipfile.ZIP_DEFLATED)
    return 0


if __name__ == "__main__":
    sys.exit(main())
