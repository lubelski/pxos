#!/usr/bin/env python3
"""The stack frames of the built firmware, from its disassembly.

On the ESP32-S3 (Xtensa, windowed calls) every function starts with
`entry a1, N`: N is the bytes it takes from the stack, its locals and its
register save area. The UI runs on Arduino's loop task, whose stack is
8 KB, and the Reader loads a chapter from deep inside a draw, so a large
frame anywhere on that path overflows it (docs/reader.md, "The stack").
The host tests cannot see this: their stacks are megabytes.

  stack_frames.py OBJDUMP ELF [--top N] [--limit BYTES PATTERN]...

Prints the N largest frames (default 0), then checks each `--limit`: every
function whose demangled name matches the regular expression PATTERN
(from its start) must take at most BYTES. Exits 1, listing them, when one
takes more. Reads the ELF only.
"""
import argparse
import re
import subprocess
import sys

# objdump writes the size in decimal below 256 and in hex from 256 up.
ENTRY = re.compile(r"^\s*[0-9a-f]+:\s+entry\s+a1,\s*(0x[0-9a-f]+|\d+)\s*$")
FUNC = re.compile(r"^[0-9a-f]+ <(.*)>:$")
INSN = re.compile(r"^\s*[0-9a-f]+:")


def frames(disassembly):
    """{function: frame bytes} from objdump -d -C text. Only a function's
    first instruction counts: literal data inside a function can decode as
    an `entry` too."""
    out = {}
    fn = None
    for line in disassembly.splitlines():
        m = FUNC.match(line)
        if m:
            fn = m.group(1)
            continue
        if fn is None or not INSN.match(line):
            continue
        m = ENTRY.match(line)
        if m and fn not in out:
            out[fn] = int(m.group(1), 0)
        fn = None
    return out


def over(found, limits):
    """[(function, bytes, limit)] for each frame over its limit."""
    bad = []
    for limit, pattern in limits:
        rx = re.compile(pattern)
        for fn, n in found.items():
            if rx.match(fn) and n > limit:
                bad.append((fn, n, limit))
    return sorted(bad, key=lambda b: -b[1])


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("objdump")
    p.add_argument("elf")
    p.add_argument("--top", type=int, default=0)
    p.add_argument("--limit", nargs=2, action="append", default=[], metavar=("BYTES", "PATTERN"))
    a = p.parse_args(argv)
    text = subprocess.run([a.objdump, "-d", "-C", "--no-show-raw-insn", "-j", ".flash.text", a.elf],
                          check=True, capture_output=True, text=True).stdout
    found = frames(text)
    if not found:
        print("stack_frames: no `entry` instructions found in %s" % a.elf, file=sys.stderr)
        return 1
    for fn, n in sorted(found.items(), key=lambda kv: -kv[1])[: a.top]:
        print("%6d  %s" % (n, fn[:120]))
    bad = over(found, [(int(n), pat) for n, pat in a.limit])
    for fn, n, limit in bad:
        print("stack_frames: %s takes %d bytes of stack, more than %d" % (fn[:160], n, limit), file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
