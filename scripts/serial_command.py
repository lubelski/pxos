#!/usr/bin/env python3
"""Send serial commands to the organizer and print the lines it answers,
opening the port without resetting the ESP32-S3.

Usage: serial_command.py [--port PORT] [--wait S] [--until REGEX] [--grep REGEX]
                         [--boot-summary] [COMMAND ...]

Each COMMAND is sent as one line, and the lines that come back within --wait
seconds (default 1.5) are printed; with no COMMAND it only listens for --wait
seconds. --until stops reading early once a line matches; --grep prints only
matching lines. --boot-summary reads the boot's lines (flash.sh uses it) and
prints a short summary instead: build id, app slot, the Drive image in app1,
reset reason, memo and task counts, damaged records, the log's boot count;
for WxOS (flash.sh --wxos) its build, reset, store and counts. --from-file FILE reads
saved lines (a simulator log) in place of a port, to check the summary.

The port is --port or else the one /dev/cu.usbmodem* there is; with none or
several it stops and says so. It is opened with DTR set and RTS clear, set
before open(): clearing DTR while RTS is set is the USB Serial/JTAG reset
(docs/serial-log.md). Needs pyserial: run it with the toolchain's Python,
.pio-core/penv/bin/python. A command starting "wifi", or a line read that
starts so, is shown as "wifi ...", since it may hold a password. Coordinate
use of the device before running this.
"""
import argparse
import glob
import re
import sys
import time


def find_port():
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if len(ports) != 1:
        found = ", ".join(ports) if ports else "none"
        sys.exit("serial_command: %s /dev/cu.usbmodem* ports (%s); name one with --port"
                 % ("no" if not ports else "several", found))
    return ports[0]


def open_port(port):
    try:
        import serial
    except ImportError:
        sys.exit("serial_command: needs pyserial; run it with .pio-core/penv/bin/python")
    # serial_for_url takes a device path or a pyserial URL (loop:// for a check
    # with no device). do_not_open, so DTR and RTS are set before the port opens.
    s = serial.serial_for_url(port, do_not_open=True)
    s.baudrate = 115200
    s.timeout = 0.1
    s.dtr = True    # applied first: stays set
    s.rts = False   # then RTS clears: DTR=1, RTS=0, no reset
    s.open()
    return s


class Lines:
    """Lines read from the port, split on newlines, kept whole across reads."""

    def __init__(self, port):
        self.port = port
        self.pending = b""

    def read(self, seconds, until=None):
        out = []
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            chunk = self.port.read(4096)
            if not chunk:
                continue
            self.pending += chunk
            *done, self.pending = self.pending.split(b"\n")
            for raw in done:
                line = raw.decode("utf-8", "replace").rstrip("\r")
                if line.startswith("wifi"):
                    line = "wifi ..."  # a command echoed back may hold a password
                out.append(line)
                if until and until.search(line):
                    return out
        return out


def field(line, name):
    m = re.search(r'(?:^|\s)%s=("[^"]*"|\S+)' % re.escape(name), line)
    return m.group(1).strip('"') if m else None


def boot_summary(lines):
    """A few lines on the boot, from the organizer's boot log (src/main.cpp,
    src/ui/app.cpp, src/store/collection.cpp), or WxOS's (src/wx/wx_main.cpp,
    src/wx/shell.cpp)."""
    first = {}
    store = []
    for line in lines:
        for key in ("ui: boot ", "ui: power reset=", "ui: flash app=", "ui: drive image ", "ui: memos loaded=",
                    "ui: tasks loaded=", "ui: log at_boot ", "wx: boot board=", "wx: power reset=",
                    "wx: boot memos=", "wx: storage mount=", "wx: settings read=", "wx: splash start ",
                    "wx: splash shown_ms="):
            if line.startswith(key) and key not in first:
                first[key] = line
        if line.startswith("ui: store load app="):
            store.append(line)
    if "wx: boot board=" in first or "wx: power reset=" in first:
        return wx_boot_summary(first, store)
    out = []
    b = first.get("ui: boot ")
    out.append("build:   %s" % (field(b, "build") if b else "no ui: boot line seen"))
    f = first.get("ui: flash app=")
    if f:
        out.append("app:     %s at %s" % (field(f, "app"), field(f, "app_offset")))
    d = first.get("ui: drive image ")
    if d:
        # The Drive image in app1 (docs/drive.md): built with this PxOS when
        # match is 1.
        out.append("drive:   %s" % ("build %s, format %s, %s" % (
            field(d, "build"), field(d, "format"), "matches" if field(d, "match") == "1" else "DOES NOT MATCH")
            if field(d, "found") == "1" else "NOT INSTALLED in app1"))
    p = first.get("ui: power reset=")
    out.append("reset:   %s" % (field(p, "reset") if p else "no ui: power line seen"))
    m = first.get("ui: memos loaded=")
    out.append("memos:   %s" % ("%s loaded, %s damaged, count %s, store %s" % (
        field(m, "loaded"), field(m, "damaged"), field(m, "count"), field(m, "store")) if m else "not seen"))
    t = first.get("ui: tasks loaded=")
    out.append("tasks:   %s" % ("%s loaded, %s damaged, store %s" % (
        field(t, "loaded"), field(t, "damaged"), field(t, "store")) if t else "not seen"))
    damaged = sum(int(field(s, "damaged") or 0) for s in store)
    torn = sum(int(field(s, "torn") or 0) for s in store)
    if store:
        out.append("store:   %d loads, %d damaged, %d torn (%s)" % (len(store), damaged, torn, ", ".join(
            "%s=%s" % (field(s, "app"), field(s, "records")) for s in store)))
    lg = first.get("ui: log at_boot ")
    out.append("log:     %s" % ("boot %s, since %s, mode %s" % (field(lg, "boot"), field(lg, "since"),
                                                              field(lg, "mode")) if lg else "no at_boot line seen"))
    return out


def wx_boot_summary(first, store):
    """WxOS's boot: it reads PxOS's store and writes nothing to it (docs/wxos.md)."""
    out = []
    b = first.get("wx: boot board=")
    out.append("shell:   WxOS")
    out.append("build:   %s" % (field(b, "build") if b else "no wx: boot line seen"))
    p = first.get("wx: power reset=")
    out.append("reset:   %s" % (field(p, "reset") if p else "no wx: power line seen"))
    # The splash at a restart, as PxOS's (docs/power.md, "How long a boot
    # takes"); none at a wake from deep sleep.
    sp, ss = first.get("wx: splash shown_ms="), first.get("wx: splash start ")
    if sp:
        splash = "shown %s ms, %s of them waiting" % (field(sp, "shown_ms"), field(sp, "waited_ms"))
    elif p and field(p, "deep_wake") == "1":
        splash = "none, a wake from deep sleep"
    elif ss:
        splash = "started at %s ms, NEVER SHOWN AS DONE" % field(ss, "t")
    else:
        splash = "not seen"
    out.append("splash:  %s" % splash)
    m = first.get("wx: storage mount=")
    out.append("storage: %s" % ("mount %s, store folder %s, writes %s" % (
        field(m, "mount"), "found" if field(m, "store_dir") == "1" else "MISSING", field(m, "writes"))
        if m else "not seen"))
    c = first.get("wx: boot memos=")
    out.append("records: %s" % ("%s memos, %s tasks, store %s" % (field(c, "memos"), field(c, "tasks"), field(c, "store"))
                                 if c else "not seen"))
    st = first.get("wx: settings read=")
    out.append("border:  %s" % ("%s px top, %s bottom, %s left, %s right (PxOS's settings %s)" % (
        field(st, "top"), field(st, "bottom"), field(st, "left"), field(st, "right"), field(st, "read"))
        if st else "not seen"))
    damaged = sum(int(field(s, "damaged") or 0) for s in store)
    torn = sum(int(field(s, "torn") or 0) for s in store)
    if store:
        out.append("store:   %d loads, %d damaged, %d torn (%s)" % (len(store), damaged, torn, ", ".join(
            "%s=%s" % (field(s, "app"), field(s, "records")) for s in store)))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("commands", nargs="*", metavar="COMMAND")
    ap.add_argument("--port", help="the serial port (default: the one /dev/cu.usbmodem*)")
    ap.add_argument("--wait", type=float, default=1.5, help="seconds to read after each command (default 1.5)")
    ap.add_argument("--until", help="stop reading once a line matches this regex")
    ap.add_argument("--grep", help="print only lines matching this regex")
    ap.add_argument("--boot-summary", action="store_true", help="print a summary of the boot lines read")
    ap.add_argument("--from-file", help="read lines from this file in place of a port (for checks)")
    a = ap.parse_args()
    until = re.compile(a.until) if a.until else None
    grep = re.compile(a.grep) if a.grep else None

    read = []
    if a.from_file:
        with open(a.from_file, encoding="utf-8", errors="replace") as f:
            for line in f:
                read.append(line.rstrip("\r\n"))
                if until and until.search(read[-1]):
                    break
    else:
        port = open_port(a.port or find_port())
        try:
            lines = Lines(port)
            if not a.commands:
                read += lines.read(a.wait, until)
            else:
                lines.read(0.5)  # what was waiting: an earlier answer, not this one's
                for cmd in a.commands:
                    if not a.boot_summary:
                        print("> " + ("wifi ..." if cmd.startswith("wifi") else cmd), flush=True)
                    port.write((cmd + "\n").encode("utf-8"))
                    got = lines.read(a.wait, until)
                    read += got
                    if not a.boot_summary:
                        for line in got:
                            if not grep or grep.search(line):
                                print(line, flush=True)
        finally:
            port.rts = False
            port.close()
        if a.commands and not a.boot_summary:
            return 0

    if a.boot_summary:
        print("\n".join(boot_summary(read)))
    else:
        for line in read:
            if not grep or grep.search(line):
                print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
