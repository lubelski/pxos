#!/usr/bin/env python3
"""The font workbench: a local web page for trying small changes to the pixel
fonts (kerning pairs, a glyph's pixels and advance) and saving them into the
grid files in fonts/ of the checkout it runs from. See docs/fonts.md, "The
font workbench".

  ./scripts/font_workbench.sh [--port N]

Serves on 127.0.0.1 only, from this folder's index.html and app.js; nothing
is fetched from the network. Saving writes the .txt files, changing only the
lines edited. "Compile" runs scripts/generate_fonts.sh. It never commits.

Python's standard library only.
"""
import argparse
import difflib
import json
import os
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import font_file  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
FONTS = os.path.join(REPO, "fonts")
STATIC = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/index.html": ("index.html", "text/html; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript; charset=utf-8"),
}


def samples():
    try:
        import sample_text  # tools/fonts/sample_text.py
        return list(sample_text.SAMPLES)
    except Exception:  # noqa: BLE001 - the page has its own
        return []


def font_path(rel):
    names = font_file.font_files(FONTS)
    if rel not in names:
        raise font_file.FontFileError("no font %s" % rel)
    return os.path.join(FONTS, rel + ".txt")


def load(rel):
    text = font_file.read_text(font_path(rel))
    f = font_file.FontFile(text)
    out = f.to_json()
    out["path"] = rel
    out["hash"] = font_file.digest(text)
    return out


def parse_edits(body):
    """{"glyphs": {"87": [rows]}, "kerns": [[l, r, px or null]]} -> dicts."""
    glyphs = {int(cp): rows for cp, rows in (body.get("glyphs") or {}).items()}
    kerns = {}
    for item in body.get("kerns") or []:
        l, r, px = item
        kerns[(int(l), int(r))] = None if px in (None, 0) else int(px)
    return glyphs, kerns


def planned(rel, body):
    """The file's text now and with the edits, and any rule broken."""
    path = font_path(rel)
    old = font_file.read_text(path)
    f = font_file.FontFile(old)
    glyphs, kerns = parse_edits(body)
    errors = f.check(glyphs, kerns)
    new = old if errors else f.apply(glyphs, kerns)
    return path, old, new, errors


def unified(rel, old, new):
    name = "fonts/%s.txt" % rel
    return "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True), "a/" + name, "b/" + name, n=2))


class Handler(BaseHTTPRequestHandler):
    server_version = "font-workbench"

    def log_message(self, fmt, *args):  # quiet: only errors
        pass

    def send(self, code, body, kind="application/json; charset=utf-8"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def host_ok(self):
        # Only addresses of this machine: a page elsewhere cannot reach the
        # server through a name it points at 127.0.0.1.
        host = (self.headers.get("Host") or "").rsplit(":", 1)[0]
        if host in ("127.0.0.1", "localhost", "[::1]"):
            return True
        self.send(403, {"error": "the workbench answers only on 127.0.0.1"})
        return False

    def do_GET(self):  # noqa: N802
        if not self.host_ok():
            return
        url = urlparse(self.path)
        q = parse_qs(url.query)
        try:
            if url.path in STATIC:
                name, kind = STATIC[url.path]
                with open(os.path.join(HERE, name), "rb") as f:
                    return self.send(200, f.read(), kind)
            if url.path == "/api/fonts":
                return self.send(200, {"fonts": font_file.font_files(FONTS), "samples": samples(),
                                       "repo": os.path.basename(REPO)})
            if url.path == "/api/font":
                return self.send(200, load(q["path"][0]))
            return self.send(404, {"error": "not found"})
        except (font_file.FontFileError, KeyError, OSError) as e:
            return self.send(400, {"error": str(e)})

    def do_POST(self):  # noqa: N802
        if not self.host_ok():
            return
        url = urlparse(self.path)
        # Only the page itself may post: a page from elsewhere in a browser
        # cannot write the fonts.
        origin = self.headers.get("Origin")
        if origin and urlparse(origin).netloc != self.headers.get("Host"):
            return self.send(403, {"error": "cross-origin request refused"})
        try:
            length = int(self.headers.get("Content-Length") or 0)
            body = json.loads(self.rfile.read(length) or b"{}")
            if url.path == "/api/diff":
                out = []
                for item in body.get("files", []):
                    _, old, new, errors = planned(item["path"], item)
                    out.append({"path": item["path"], "diff": unified(item["path"], old, new), "errors": errors})
                return self.send(200, {"files": out})
            if url.path == "/api/save":
                results = []
                plans = []
                for item in body.get("files", []):
                    path, old, new, errors = planned(item["path"], item)
                    if item.get("hash") and font_file.digest(old) != item["hash"]:
                        errors = errors + ["fonts/%s.txt changed on disk since the page loaded it; "
                                           "reload the font (unsaved edits are kept in the page)" % item["path"]]
                    plans.append((item["path"], path, old, new, errors))
                if any(p[4] for p in plans):
                    return self.send(409, {"files": [{"path": p[0], "errors": p[4]} for p in plans]})
                for rel, path, old, new, _ in plans:
                    if new != old:
                        # The written file must read back with the edits.
                        font_file.FontFile(new)
                        font_file.write_text(path, new)
                    results.append({"path": rel, "diff": unified(rel, old, new), "font": load(rel)})
                return self.send(200, {"files": results})
            if url.path == "/api/compile":
                p = subprocess.run(["./scripts/generate_fonts.sh"], cwd=REPO, capture_output=True, text=True,
                                   timeout=300)
                return self.send(200, {"code": p.returncode, "output": (p.stdout + p.stderr).strip()})
            return self.send(404, {"error": "not found"})
        except (font_file.FontFileError, KeyError, ValueError, OSError, subprocess.SubprocessError) as e:
            return self.send(400, {"error": str(e)})


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", type=int, default=8765, help="port on 127.0.0.1 (default 8765; 0 picks a free one)")
    args = ap.parse_args()
    httpd = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print("Font workbench for %s: http://127.0.0.1:%d/" % (os.path.relpath(FONTS, os.getcwd()), httpd.server_port),
          flush=True)
    print("Ctrl-C to stop.", flush=True)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
