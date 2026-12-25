"""Read a pixel font's grid file (fonts/<set>/<style>.txt, docs/fonts.md) and
write edits back into it, for the font workbench.

The file is kept as its lines. An edit replaces only the lines it changes: a
glyph's rows, a kerning pair's line, a pair's line removed, or a new pair's
line inserted beside the pairs it sorts with. Every other byte, comments,
blank lines, the reminder characters after "glyph U+XXXX", stays as it was,
so `git diff` shows only the tweak. Saving with no edits gives the file back
byte for byte (test_font_file.py checks every font).

Python's standard library only.
"""
import hashlib
import os
import re

KERN_RE = re.compile(r"^kern\s+U\+([0-9A-F]{4,6})\s+U\+([0-9A-F]{4,6})\s+(-?\d+)\s*$")
GLYPH_RE = re.compile(r"^glyph\s+U\+([0-9A-F]{4,6})\b")


class FontFileError(Exception):
    pass


def kern_line(left, right, px):
    return "kern U+%04X U+%04X %d" % (left, right, px)


class FontFile:
    """One grid file: its text as lines (each with its line ending), the
    header's values, its kerning pairs and its glyphs, each with the index
    of the line it came from."""

    def __init__(self, text):
        self.text = text
        self.lines = text.splitlines(True)
        self.meta = {}             # header key -> value, as strings
        self.kerns = {}            # (left, right) -> px
        self.kern_lines = {}       # (left, right) -> line index
        self.glyphs = {}           # codepoint -> list of rows
        self.glyph_rows = {}       # codepoint -> list of line indexes of its rows
        self.glyph_order = []      # codepoints in file order
        self.last_header_line = -1  # the last "key: value" or kern line before the glyphs
        self._parse()

    @staticmethod
    def _body(line):
        return line.rstrip("\r\n").strip(" \t\r")

    def _parse(self):
        cur = None
        for i, raw in enumerate(self.lines):
            line = self._body(raw)
            m = GLYPH_RE.match(line)
            if m:
                cur = int(m.group(1), 16)
                if cur in self.glyphs:
                    raise FontFileError("line %d: glyph U+%04X given twice" % (i + 1, cur))
                self.glyphs[cur] = []
                self.glyph_rows[cur] = []
                self.glyph_order.append(cur)
                continue
            if cur is None:
                if not line or line.startswith("#"):
                    continue
                if line.startswith("kern "):
                    k = KERN_RE.match(line)
                    if not k:
                        raise FontFileError("line %d: expected \"kern U+XXXX U+YYYY n\"" % (i + 1))
                    key = (int(k.group(1), 16), int(k.group(2), 16))
                    if key in self.kerns:
                        raise FontFileError("line %d: a kerning pair given twice" % (i + 1))
                    self.kerns[key] = int(k.group(3))
                    self.kern_lines[key] = i
                    self.last_header_line = i
                    continue
                if ":" in line:
                    k, v = line.split(":", 1)
                    self.meta[k.strip()] = v.strip()
                    self.last_header_line = i
                    continue
                raise FontFileError("line %d: expected \"key: value\" or a glyph" % (i + 1))
            if not line:
                continue
            self.glyphs[cur].append(line)
            self.glyph_rows[cur].append(i)

    # The header's numbers.
    def metric(self, key):
        return int(self.meta[key])

    @property
    def spacing_both(self):
        return self.meta.get("spacing") == "both"

    def fallback(self):
        fb = self.meta.get("fallback", "")
        return int(fb[2:], 16) if fb.startswith("U+") else None

    def to_json(self):
        return {
            "meta": self.meta,
            "line": self.metric("line"),
            "ascent": self.metric("ascent"),
            "caps": self.metric("caps"),
            "xheight": self.metric("xheight"),
            "descent": self.metric("descent"),
            "spacingBoth": self.spacing_both,
            "fallback": self.fallback(),
            "glyphs": {"%d" % cp: self.glyphs[cp] for cp in self.glyph_order},
            "kerns": [[l, r, px] for (l, r), px in self.kerns.items()],
            "kernOrder": [[l, r] for (l, r) in sorted(self.kern_lines, key=lambda k: self.kern_lines[k])],
        }

    # Checks fontc's rules on what an edit may change. Returns error strings.
    def check(self, glyphs, kerns):
        errors = []
        line = self.metric("line")
        for cp, rows in sorted(glyphs.items()):
            name = "U+%04X" % cp
            if cp not in self.glyphs:
                errors.append("%s: not in the font (the workbench edits glyphs, it does not add them)" % name)
                continue
            if len(rows) != line:
                errors.append("%s: %d rows; the font's line is %d" % (name, len(rows), line))
                continue
            widths = {len(r) for r in rows}
            if len(widths) != 1 or 0 in widths:
                errors.append("%s: every row must be the same width, at least 1" % name)
                continue
            if max(widths) > 255:
                errors.append("%s: at most 255 columns" % name)
            if any(set(r) - set("#.") for r in rows):
                errors.append("%s: a row holds only '#' and '.'" % name)
            if not self.spacing_both and any(r.endswith("#") for r in rows):
                errors.append("%s: the last column must be blank (its spacing)" % name)
        for (l, r), px in sorted(kerns.items()):
            name = "kern U+%04X U+%04X" % (l, r)
            if px is None:
                continue
            if not isinstance(px, int) or px == 0 or px < -127 or px > 127:
                errors.append("%s: n must be a whole number from -127 to 127, not 0" % name)
            if l not in self.glyphs or r not in self.glyphs:
                errors.append("%s: names a character the font lacks" % name)
        return errors

    def _insert_anchor(self, key, existing):
        """Where a new pair's line goes: ("after"|"before", line index), or
        None for a file with no pairs. Among the pairs with the same left
        character, else the same right one, else the first run of pairs in
        order, it goes before the first one that sorts after it, or after the
        group's last line, so each group of the file stays in the order the
        file keeps it. Compact's files keep a sorted run, then blocks kept
        for one character (the hyphen's pairs, every letter before j): a
        pair in a block of three or more kept for another character does not
        count as one with the same left or right character."""
        if not existing:
            return None
        by_line = sorted(existing, key=lambda k: self.kern_lines[k])

        # How many pairs in a row, around each, share its left (side 0) or
        # right (side 1) character: a block of the file kept for one
        # character, such as "every letter before j".
        def runs(side):
            out, i = {}, 0
            while i < len(by_line):
                j = i
                while j + 1 < len(by_line) and by_line[j + 1][side] == by_line[i][side]:
                    j += 1
                for k in by_line[i:j + 1]:
                    out[k] = j - i + 1
                i = j + 1
            return out

        left_run, right_run = runs(0), runs(1)
        groups = [
            # Pairs with its left character, but not one in a block kept for
            # another right character ("Wj" does not draw "WA" to the j's).
            [k for k in by_line if k[0] == key[0] and (right_run[k] < 3 or k[1] == key[1])],
            [k for k in by_line if k[1] == key[1] and (left_run[k] < 3 or k[0] == key[0])],
        ]
        run = [by_line[0]]
        for k in by_line[1:]:
            if k < run[-1]:
                break
            run.append(k)
        groups.append(run)
        for g in groups:
            if not g:
                continue
            for k in g:
                if k > key:
                    return ("before", self.kern_lines[k])
            return ("after", self.kern_lines[g[-1]])
        return None

    def apply(self, glyphs=None, kerns=None):
        """The file's text with edits: `glyphs` maps a codepoint to its new
        rows; `kerns` maps (left, right) to a new value, or to None or 0 to
        drop the pair. Lines not edited are kept byte for byte."""
        glyphs = glyphs or {}
        kerns = kerns or {}
        nl = "\n"
        for raw in self.lines:
            if raw.endswith("\r\n"):
                nl = "\r\n"
                break
        replace, drop = {}, set()
        before, after = {}, {}
        for cp, rows in glyphs.items():
            if cp not in self.glyphs:
                raise FontFileError("U+%04X is not in the font" % cp)
            idx = self.glyph_rows[cp]
            if len(rows) != len(idx):
                raise FontFileError("U+%04X: %d rows, the file has %d" % (cp, len(rows), len(idx)))
            if rows == self.glyphs[cp]:
                continue
            for i, row in zip(idx, rows):
                raw = self.lines[i]
                ending = raw[len(raw.rstrip("\r\n")):]
                body = raw.rstrip("\r\n")
                indent = body[: len(body) - len(body.lstrip(" \t"))]
                replace[i] = indent + row + (ending or "")
        remaining = set(self.kerns)
        new = []
        for key, px in kerns.items():
            if key in self.kerns:
                i = self.kern_lines[key]
                if not px:
                    drop.add(i)
                    remaining.discard(key)
                elif px != self.kerns[key]:
                    ending = self.lines[i][len(self.lines[i].rstrip("\r\n")):]
                    replace[i] = kern_line(key[0], key[1], px) + (ending or nl)
            elif px:
                new.append((key, px))
        for key, px in sorted(new):
            anchor = self._insert_anchor(key, remaining)
            text = kern_line(key[0], key[1], px) + nl
            if anchor is None:
                after.setdefault(self.last_header_line, []).append(text)
            elif anchor[0] == "before":
                before.setdefault(anchor[1], []).append(text)
            else:
                after.setdefault(anchor[1], []).append(text)
        out = []
        for i, raw in enumerate(self.lines):
            out += before.get(i, [])
            if i not in drop:
                line = replace.get(i, raw)
                if i in after and not line.endswith("\n"):
                    line += nl
                out.append(line)
            out += after.get(i, [])
        if -1 in after:
            out = after[-1] + out
        return "".join(out)


def read_text(path):
    with open(path, "rb") as f:
        return f.read().decode("utf-8")


def write_text(path, text):
    tmp = path + ".workbench-tmp"
    with open(tmp, "wb") as f:
        f.write(text.encode("utf-8"))
    os.replace(tmp, path)


def digest(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()[:16]


def font_files(fonts_dir):
    """Every grid file under fonts/, as paths relative to it without .txt,
    the collection's families first."""
    found = []
    for root, _, files in os.walk(fonts_dir):
        for name in files:
            if name.endswith(".txt"):
                rel = os.path.relpath(os.path.join(root, name), fonts_dir)[:-4]
                found.append(rel.replace(os.sep, "/"))
    order = ["compact", "classic", "thin", "block", "digits", "glance", "drafts"]

    def rank(rel):
        top = rel.split("/")[0]
        style = rel.split("/")[-1]
        return (order.index(top) if top in order else len(order), rel.split("/")[:-1],
                0 if style == "standard" else 1 if style == "bold" else 2, rel)

    return sorted(found, key=rank)
