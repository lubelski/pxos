#!/usr/bin/env python3
"""Drive the organizer from this computer in developer mode: taps, the
buttons, apps by name, waits for the screen to settle, and screenshots saved
as PNG (docs/developer-mode.md).

Usage: device.py [--port PORT] [--out DIR] [--timeout S] [--verbose] STEP ...
       device.py [--port PORT] [--out DIR] ... --steps FILE
       device.py --from-log LOG --out DIR

Each STEP is one quoted argument, or one line of a steps FILE (blank lines
and lines starting # are skipped, and a # after a step starts a comment):

  status                 developer mode on or off, and what is on screen
  screen                 what is on screen: app, screen, page, overlay
  tap X Y                a touch at X, Y on the screen as held (the same
                         frame as a screenshot), lifted after 80 ms
  hold X Y MS            the same, lifted after MS ms (at most 10000)
  flick X Y X2 Y2 [MS]   a touch that moves from X, Y to X2, Y2 in MS ms (150)
                         and lifts
  down X Y               a touch at X, Y that stays down, so that settle and
                         shot show the screen under it
  move X Y [MS]          that touch moved to X, Y, over MS ms (settle waits
                         for it)
  up                     that touch lifted
  press BUTTON           left, right, bottom, power (a press: it sleeps, and
                         nothing over the cable wakes it; a warning says so),
                         power-long (2 s: the light), or slot N (bar slot N)
  open NAME              an app by its launcher name or whole name
  home                   back to the launcher
  settle [MS]            wait until nothing is left to draw or refresh
                         (the device waits MS ms at most, 10000 by default)
  shot NAME              settle, then save the screen as DIR/NAME.png
  wait-line REGEX [S]    wait until a line from the device matches REGEX
                         (S seconds, 60 by default)
  pause S                wait S seconds
  send TEXT              send TEXT as a serial command of its own

The device must have Preferences > Developer > Developer mode on; otherwise
every step but status is refused, and the run stops at the first refusal or
unanswered step. A step the device does not answer in --timeout seconds
(5 by default) stops the run too: the device may be asleep (only its power
button wakes it), in a Sync session (it reads commands after), or running a
build without developer mode.

Screenshots hold what is on the device, the owner's records too, so --out is
required for `shot` and must be outside this repository. --from-log reads a
saved log (the simulator's) in place of a port and saves every screenshot in
it as DIR/shot-ID.png, which is how sim_test.sh checks the framing.

The port is --port or else the one /dev/cu.usbmodem*; it is opened with DTR
set and RTS clear, as scripts/serial_command.py does, so the chip does not
reset. Needs pyserial: run it with the toolchain's Python,
.pio-core/penv/bin/python. Coordinate use of the device before running this.
"""
import argparse
import base64
import os
import re
import struct
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)

BEGIN = re.compile(r"^ui: dev shot begin id=(\d+) w=(\d+) h=(\d+) bits=([12]) orientation=(\S+) "
                   r"bytes=(\d+) lines=(\d+) crc32=([0-9a-f]{8}) settled=([01])$")
DATA = re.compile(r"^ui: dev shot data id=(\d+) i=(\d+) (\S*)$")
END = re.compile(r"^ui: dev shot (end|aborted|refused) id=(\d+)")
REFUSED = re.compile(r"^ui: dev refused ")


class StepError(Exception):
    pass


# --- Steps ---------------------------------------------------------------------

# How many numbers each takes.
TOUCHES = {"flick": (4, 5), "down": (2,), "move": (2, 3)}


def parse_step(text):
    """(verb, args) for one step, or raises StepError."""
    words = text.split()
    if not words:
        raise StepError("empty step")
    verb, args = words[0], words[1:]
    n = len(args)
    if verb in ("status", "screen", "home", "up") and n == 0:
        return verb, []
    if verb == "tap" and n == 2 and all(a.isdigit() for a in args):
        return verb, args
    if verb == "hold" and n == 3 and all(a.isdigit() for a in args):
        return verb, args
    if verb in TOUCHES and n in TOUCHES[verb] and all(a.isdigit() for a in args):
        return verb, args
    if verb == "press" and (n == 1 or (n == 2 and args[0] == "slot" and args[1].isdigit())):
        return verb, args
    if verb == "open" and n >= 1:
        return verb, [text.split(None, 1)[1].strip()]
    if verb == "settle" and (n == 0 or (n == 1 and args[0].isdigit())):
        return verb, args
    if verb == "shot" and n == 1 and re.match(r"^[A-Za-z0-9._-]+$", args[0]) and not args[0].startswith("."):
        return verb, args
    if verb == "wait-line" and n >= 1:
        rest = text.split(None, 1)[1].strip()
        m = re.match(r"^(.*\S)\s+(\d+(?:\.\d+)?)$", rest)
        regex, seconds = (m.group(1), float(m.group(2))) if m else (rest, 60.0)
        try:
            re.compile(regex)
        except re.error as e:
            raise StepError("bad wait-line regex %r: %s" % (regex, e))
        return verb, [regex, seconds]
    if verb == "pause" and n == 1 and re.match(r"^\d+(\.\d+)?$", args[0]):
        return verb, [float(args[0])]
    if verb == "send" and n >= 1:
        return verb, [text.split(None, 1)[1].strip()]
    raise StepError("not a step: %r" % text)


def read_steps(path):
    steps = []
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            # A # after a step starts a comment, except inside a wait-line's
            # regex, which may need one: there it must follow a space.
            line = line.rstrip("\n")
            if line.lstrip().startswith("#") or not line.strip():
                continue
            if not line.lstrip().startswith("wait-line"):
                line = line.split("#", 1)[0]
            else:
                line = re.split(r"\s+#\s", line, maxsplit=1)[0]
            try:
                steps.append((line.strip(), parse_step(line.strip())))
            except StepError as e:
                raise StepError("%s line %d: %s" % (path, number, e))
    return steps


def check_out_dir(path):
    """The folder screenshots go to: outside this repository, made if new."""
    out = os.path.realpath(path)
    repo = os.path.realpath(REPO)
    if out == repo or out.startswith(repo + os.sep):
        raise StepError("--out %s is inside the repository: screenshots hold the device's records, "
                        "so they go outside it" % path)
    os.makedirs(out, exist_ok=True)
    return out


# --- Screenshots ---------------------------------------------------------------

class Shot:
    def __init__(self, m):
        self.id = int(m.group(1))
        self.w, self.h, self.bits = int(m.group(2)), int(m.group(3)), int(m.group(4))
        self.orientation = m.group(5)
        self.bytes, self.lines = int(m.group(6)), int(m.group(7))
        self.crc = int(m.group(8), 16)
        self.settled = m.group(9) == "1"
        self.parts = {}

    def take(self, line):
        """True once the frame is over (end or aborted). Raises on a bad line."""
        d = DATA.match(line)
        if d and int(d.group(1)) == self.id:
            try:
                self.parts[int(d.group(2))] = base64.b64decode(d.group(3), validate=True)
            except ValueError:
                raise StepError("shot %d: line %s is not base64" % (self.id, d.group(2)))
            return False
        e = END.match(line)
        if e and int(e.group(2)) == self.id:
            if e.group(1) != "end":
                raise StepError("shot %d: %s" % (self.id, line))
            return True
        return False

    def packed(self):
        missing = [i for i in range(self.lines) if i not in self.parts]
        if missing:
            raise StepError("shot %d: %d of %d lines missing (first %d)" % (self.id, len(missing), self.lines,
                                                                          missing[0]))
        data = b"".join(self.parts[i] for i in range(self.lines))
        if len(data) != self.bytes or self.bytes != self.w * self.h * self.bits // 8:
            raise StepError("shot %d: %d bytes, expected %d" % (self.id, len(data), self.bytes))
        if zlib.crc32(data) & 0xFFFFFFFF != self.crc:
            raise StepError("shot %d: CRC-32 does not match" % self.id)
        return data


def write_png(path, w, h, bits, packed):
    """A grayscale PNG at 1 or 2 bits a pixel: the packed rows as they come
    (the device packs them as PNG does, most significant bit first, white
    the highest value)."""
    stride = w * bits // 8
    raw = b"".join(b"\x00" + packed[y * stride:(y + 1) * stride] for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, bits, 0, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


def shots_in(lines):
    """Every whole screenshot in `lines`, as (Shot, packed bytes)."""
    out, shot = [], None
    for line in lines:
        b = BEGIN.match(line)
        if b:
            shot = Shot(b)
            continue
        if shot and shot.take(line):
            out.append((shot, shot.packed()))
            shot = None
    return out


# --- The port ------------------------------------------------------------------

class Device:
    """Lines from the port, none lost between reads, and commands to it."""

    def __init__(self, port, verbose=False):
        self.port = port
        self.pending = b""
        self.lines = []
        self.verbose = verbose

    def send(self, text):
        if self.verbose:
            print("> " + ("wifi ..." if text.startswith("wifi") else text), flush=True)
        self.port.write((text + "\n").encode("utf-8"))

    def next_line(self, deadline):
        """The next line, or None once `deadline` (time.monotonic()) passes."""
        while not self.lines:
            if time.monotonic() >= deadline:
                return None
            chunk = self.port.read(4096)
            if not chunk:
                continue
            self.pending += chunk
            *done, self.pending = self.pending.split(b"\n")
            for raw in done:
                line = raw.decode("utf-8", "replace").rstrip("\r")
                if line.startswith("wifi"):
                    line = "wifi ..."  # may hold a password
                self.lines.append(line)
        line = self.lines.pop(0)
        if self.verbose and not DATA.match(line):
            print("  " + line, flush=True)
        return line

    def drain(self, seconds):
        deadline = time.monotonic() + seconds
        while self.next_line(deadline) is not None:
            pass

    def expect(self, answer, seconds, what):
        """The first line matching `answer`; a refusal or silence raises."""
        deadline = time.monotonic() + seconds
        while True:
            line = self.next_line(deadline)
            if line is None:
                raise StepError("%s: no answer in %g s (asleep, in a Sync session, or a build without "
                                "developer mode?)" % (what, seconds))
            if REFUSED.match(line):
                raise StepError("%s: %s" % (what, line))
            if answer.search(line):
                return line


ANSWERS = {
    "status": r"^ui: dev status ",
    "screen": r"^ui: dev screen ",
    "tap": r"^ui: dev tap ",
    "hold": r"^ui: dev hold ",
    "flick": r"^ui: dev flick ",
    "down": r"^ui: dev down ",
    "move": r"^ui: dev move ",
    "up": r"^ui: dev up ",
    "press": r"^ui: dev press ",
    "open": r"^ui: dev open app=",
    "home": r"^ui: dev home$",
    "settle": r"^ui: dev settle(d| timeout) ",
}


def run_step(dev, verb, args, out_dir, timeout):
    """Runs one step; returns what to print for it."""
    if verb == "pause":
        dev.drain(args[0])
        return "paused %g s" % args[0]
    if verb == "send":
        dev.send(args[0])
        return "sent"
    if verb == "wait-line":
        regex, seconds = args
        pattern = re.compile(regex)
        deadline = time.monotonic() + seconds
        while True:
            line = dev.next_line(deadline)
            if line is None:
                raise StepError("wait-line %s: not seen in %g s" % (regex, seconds))
            if pattern.search(line):
                return line
    if verb == "shot":
        if out_dir is None:
            raise StepError("shot needs --out DIR, outside the repository")
        dev.send("dev shot")
        # The device settles first, 10 s at most, then sends.
        line = dev.expect(re.compile(r"^ui: dev shot (begin|refused) "), 10 + timeout, "shot")
        b = BEGIN.match(line)
        if not b:
            raise StepError("shot: %s" % line)
        shot = Shot(b)
        deadline = time.monotonic() + timeout + shot.lines * 0.05
        while True:
            line = dev.next_line(deadline)
            if line is None:
                raise StepError("shot %d: the frame did not end in time" % shot.id)
            if shot.take(line):
                break
        path = os.path.join(out_dir, args[0] + ".png")
        write_png(path, shot.w, shot.h, shot.bits, shot.packed())
        return "saved %s (%dx%d, %d-bit, %s%s)" % (path, shot.w, shot.h, shot.bits, shot.orientation,
                                                  "" if shot.settled else ", not settled")
    if verb == "press" and args == ["power"]:
        print("device: warning: press power puts the device to sleep, and nothing over the cable wakes it; "
              "only its power button (or a running timer) does", file=sys.stderr, flush=True)
    command = "dev " + " ".join([verb] + [str(a) for a in args])
    dev.send(command)
    wait = timeout
    if verb == "settle":
        wait += (int(args[0]) if args else 10000) / 1000.0
    if verb == "hold":
        wait += int(args[2]) / 1000.0
    line = dev.expect(re.compile(ANSWERS[verb]), wait, command)
    if verb == "settle" and "timeout" in line:
        raise StepError("settle: %s" % line)
    return line


def find_port():
    sys.path.insert(0, HERE)
    import serial_command  # noqa: E402: beside this script
    return serial_command.find_port()


def open_port(name):
    sys.path.insert(0, HERE)
    import serial_command  # noqa: E402
    return serial_command.open_port(name)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("steps", nargs="*", metavar="STEP", help='one step, quoted: "tap 240 128"')
    ap.add_argument("--steps", dest="steps_file", metavar="FILE", help="run the steps in FILE, one a line")
    ap.add_argument("--port", help="the serial port (default: the one /dev/cu.usbmodem*)")
    ap.add_argument("--out", help="the folder screenshots go to, outside this repository")
    ap.add_argument("--timeout", type=float, default=5.0, help="seconds to wait for each answer (default 5)")
    ap.add_argument("--verbose", action="store_true", help="print every line sent and read")
    ap.add_argument("--from-log", metavar="LOG", help="save the screenshots in a saved log, no port")
    a = ap.parse_args(argv)
    try:
        out_dir = check_out_dir(a.out) if a.out else None
        if a.from_log:
            if out_dir is None:
                raise StepError("--from-log needs --out DIR")
            with open(a.from_log, encoding="utf-8", errors="replace") as f:
                found = shots_in(line.rstrip("\r\n") for line in f)
            for shot, packed in found:
                path = os.path.join(out_dir, "shot-%d.png" % shot.id)
                write_png(path, shot.w, shot.h, shot.bits, packed)
                print("saved %s (%dx%d, %d-bit, %s)" % (path, shot.w, shot.h, shot.bits, shot.orientation))
            return 0
        steps = [(s, parse_step(s)) for s in a.steps]
        if a.steps_file:
            steps += read_steps(a.steps_file)
        if not steps:
            ap.error("no steps")
        if any(verb == "shot" for _, (verb, _) in steps) and out_dir is None:
            raise StepError("a shot step needs --out DIR, outside the repository")
    except StepError as e:
        print("device: %s" % e, file=sys.stderr)
        return 2

    port = open_port(a.port or find_port())
    try:
        dev = Device(port, a.verbose)
        dev.drain(0.5)  # what was waiting: earlier lines, not this run's
        for text, (verb, args) in steps:
            print("%s: %s" % (text, run_step(dev, verb, args, out_dir, a.timeout)), flush=True)
    except StepError as e:
        print("device: %s" % e, file=sys.stderr)
        return 1
    finally:
        port.rts = False
        port.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
