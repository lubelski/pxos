#!/usr/bin/env python3
"""Drive the storage probe's crash test: reset the X4 Pro over USB at random
moments while it saves records, and tally what each boot's check found.

The probe (env x4pro-storage-probe, docs/storage-probe.md) must already be
flashed. This script opens the USB serial port, optionally sends
"crash start", then repeats: wait a random time while saves run, reset the
chip, wait for the port to come back, send "crash report", and read the
check the probe made at boot. At the end it prints a tally.

Run it with the toolchain's Python, which has pyserial:

    .pio-core/penv/bin/python -I scripts/storage_probe_crash.py --port PORT \\
        --start --resets 40 --log crash-run.log

Reset methods:
  rts      (default) the USB Serial/JTAG reset esptool's hard reset uses:
           RTS high with DTR low for 200 ms, then RTS low.
  esptool  runs `esptool --no-stub chip-id`, whose connect resets the chip
           into download mode (that reset is the interruption), then resets
           it again to run the app. Slower; use it if rts does not reset.

Keep the log outside the repository if it may hold anything about the unit.

Offline:
  --replay LOG   tally a saved log without a device
  --self-test    check the parser against sample lines
"""

import argparse
import os
import random
import re
import subprocess
import sys
import time

KV = re.compile(r"(\w+)=(\"[^\"]*\"|\S+)")


def fields(line):
    return {k: v.strip('"') for k, v in KV.findall(line)}


class Tally:
    """What the boots' checks found."""

    STATES = ("intact", "old", "new", "unwritten", "missing", "torn", "stale", "future")

    def __init__(self):
        self.reports = 0
        self.verdicts = {"lfs": {}, "card": {}}
        self.states = {"lfs": dict.fromkeys(self.STATES, 0), "card": dict.fromkeys(self.STATES, 0)}
        self.tmp = {"lfs": 0, "card": 0}
        self.fat = {"lost": 0, "lost_chains": 0, "cross_linked": 0, "bad_chains": 0, "size_mismatch": 0,
                    "fat_copy_diff_sectors": 0}
        self.fat_boots_with_lost = 0
        self.fat_results = {}
        self.resets = {}
        self.records = []  # non-intact record lines, for the report

    def add_report(self, lines):
        """Takes the lines from one "crash report" through "crash report end"."""
        self.reports += 1
        for line in lines:
            f = fields(line)
            if "sprobe: crash report boot=" in line:
                self.resets[f.get("reset", "?")] = self.resets.get(f.get("reset", "?"), 0) + 1
            elif "sprobe: fat check" in line:
                r = f.get("result", "?")
                self.fat_results[r] = self.fat_results.get(r, 0) + 1
                if r == "ok":
                    for k in self.fat:
                        self.fat[k] += int(f.get(k, "0"))
                    if int(f.get("lost", "0")) > 0:
                        self.fat_boots_with_lost += 1
            elif "sprobe: crash check vol=" in line:
                vol = f.get("vol")
                if vol not in self.verdicts:
                    continue
                v = f.get("verdict", "?")
                self.verdicts[vol][v] = self.verdicts[vol].get(v, 0) + 1
                for s in self.STATES:
                    self.states[vol][s] += int(f.get(s, "0"))
                self.tmp[vol] += int(f.get("tmp", "0"))
            elif "sprobe: crash record vol=" in line:
                self.records.append(line.strip())

    def text(self):
        out = [f"reports: {self.reports}", f"reset reasons: {self.resets}"]
        for vol in ("lfs", "card"):
            out.append(f"{vol}: verdicts {self.verdicts[vol]}")
            out.append(f"{vol}: records {self.states[vol]} temps_left {self.tmp[vol]}")
        out.append(f"fat check results: {self.fat_results}")
        out.append(f"fat totals: {self.fat} boots_with_lost_clusters {self.fat_boots_with_lost}")
        if self.records:
            out.append("records not intact (or with a temp):")
            out.extend("  " + r for r in self.records)
        return "\n".join(out)


def reports_in(lines):
    """Yields each report's lines in a log."""
    cur = None
    for line in lines:
        if "sprobe: crash report boot=" in line:
            cur = [line]
            if "checked=0" in line:
                cur = None
        elif cur is not None:
            cur.append(line)
            if "sprobe: crash report end" in line:
                yield cur
                cur = None


class Port:
    def __init__(self, path, log):
        import serial  # pyserial, in .pio-core/penv

        self.serial = serial
        self.path = path
        self.log = log
        self.s = None
        self.buf = b""

    def open(self, timeout_s=20.0):
        deadline = time.time() + timeout_s
        while time.time() < deadline:
            try:
                s = self.serial.Serial()
                s.port = self.path
                s.baudrate = 115200
                s.timeout = 0.1
                # Open with both lines low, so opening does not reset the chip.
                s.dtr = False
                s.rts = False
                s.open()
                self.s = s
                self.buf = b""
                return True
            except (OSError, self.serial.SerialException):
                time.sleep(0.25)
        return False

    def close(self):
        if self.s:
            try:
                self.s.close()
            except OSError:
                pass
        self.s = None

    def send(self, text):
        self.s.write((text + "\n").encode())
        self.s.flush()
        self.log.write(f"# sent: {text}\n")

    def lines(self, seconds):
        """Yields lines read for up to `seconds`."""
        end = time.time() + seconds
        while time.time() < end:
            try:
                chunk = self.s.read(4096)
            except (OSError, self.serial.SerialException):
                return  # the port went away
            if not chunk:
                continue
            self.buf += chunk
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace").rstrip("\r")
                self.log.write(line + "\n")
                yield line

    def wait_for(self, needle, seconds):
        for line in self.lines(seconds):
            if needle in line:
                return line
        return None

    def reset_rts(self):
        # esptool's HardReset for USB Serial/JTAG: RTS high (DTR low), wait,
        # RTS low. Each change re-sets DTR, as esptool does.
        self.s.rts = True
        self.s.dtr = False
        time.sleep(0.2)
        self.s.rts = False
        self.s.dtr = False
        time.sleep(0.2)


def drive(args):
    log = open(args.log, "a", buffering=1) if args.log else open(os.devnull, "w")
    port = Port(args.port, log)
    tally = Tally()
    rng = random.Random(args.seed)
    if not port.open():
        sys.exit(f"cannot open {args.port}")
    if args.start:
        port.send("crash start")
        if not port.wait_for("sprobe: crash start ok=1", 10):
            sys.exit("the probe did not start the crash test (see the log)")
    if not port.wait_for("sprobe: crash save n=", 10):
        sys.exit("no saves seen; is the crash test running? (send --start)")

    for i in range(1, args.resets + 1):
        delay = rng.uniform(args.min_delay, args.max_delay)
        for _ in port.lines(delay):
            pass
        log.write(f"# reset {i} after {delay:.3f} s ({args.method})\n")
        if args.method == "rts":
            port.reset_rts()
            port.close()
        else:
            port.close()
            subprocess.run([args.esptool, "--chip", "esp32s3", "--port", args.port, "--no-stub", "chip-id"],
                           stdout=log, stderr=log, check=False)
        time.sleep(0.5)
        if not port.open():
            sys.exit(f"reset {i}: the port did not come back")
        report = None
        for _ in range(10):
            port.send("crash report")
            got = []
            for line in port.lines(1.5):
                if "sprobe: crash report boot=" in line:
                    got = [line]
                elif got:
                    got.append(line)
                    if "sprobe: crash report end" in line:
                        report = got
                        break
            if report:
                break
        if not report:
            sys.exit(f"reset {i}: no crash report (see the log)")
        tally.add_report(report)
        verdicts = [fields(l) for l in report if "sprobe: crash check vol=" in l]
        print(f"reset {i}/{args.resets}: " + ", ".join(f"{v.get('vol')}={v.get('verdict')}" for v in verdicts),
              flush=True)
        if not port.wait_for("sprobe: crash save n=", 10):
            sys.exit(f"reset {i}: saves did not resume (see the log)")

    if args.stop:
        port.send("crash stop")
        port.wait_for("sprobe: crash stop", 5)
    port.close()
    print(tally.text())


SAMPLE = """\
sprobe: crash report boot=3 checked=1 armed=1 committed=345 saves=12 reset=usb/21
sprobe: fat check result=ok fs=FAT16 volume_lba=8192 cluster_bytes=32768 clusters=60000 used=40 free=59960 bad=0 invalid=0 referenced=38 lost=2 lost_chains=1 cross_linked=0 bad_chains=0 size_mismatch=0 files=20 dirs=4 fats=2 fat_copy_diff_sectors=0 fsinfo_free=-1 sectors_read=600 ms=900
sprobe: crash check vol=lfs verdict=ok committed=345 in_flight=c2 intact=7 old=0 new=1 unwritten=0 missing=0 torn=0 stale=0 future=0 tmp=0 tmp_usable=0 extras=0 ms=20
sprobe: crash record vol=lfs id=c2 state=new check=valid found_rev=346 expect_rev=338 size=812 tmp=0
sprobe: crash check vol=card verdict=recoverable committed=345 in_flight=c2 intact=7 old=0 new=0 unwritten=0 missing=1 torn=0 stale=0 future=0 tmp=1 tmp_usable=1 extras=0 ms=80
sprobe: crash record vol=card id=c2 state=missing check=none found_rev=0 expect_rev=338 size=-1 tmp=1 tmp_check=valid tmp_rev=346 tmp_usable=1
sprobe: crash report end
sprobe: crash report boot=4 checked=0 armed=1 committed=350 saves=0 reset=software/12
"""


def self_test():
    reps = list(reports_in(SAMPLE.splitlines()))
    assert len(reps) == 1, reps
    t = Tally()
    t.add_report(reps[0])
    assert t.verdicts == {"lfs": {"ok": 1}, "card": {"recoverable": 1}}, t.verdicts
    assert t.states["lfs"]["new"] == 1 and t.states["card"]["missing"] == 1
    assert t.tmp == {"lfs": 0, "card": 1}
    assert t.fat["lost"] == 2 and t.fat_boots_with_lost == 1
    assert t.resets == {"usb/21": 1}
    assert len(t.records) == 2
    assert fields('sprobe: boot build="b12 abc" reset=usb/21')["build"] == "b12 abc"
    print("self-test passed")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="the X4 Pro's USB serial port")
    ap.add_argument("--resets", type=int, default=40)
    ap.add_argument("--min-delay", type=float, default=0.3, help="shortest wait before a reset, seconds")
    ap.add_argument("--max-delay", type=float, default=6.0, help="longest wait before a reset, seconds")
    ap.add_argument("--method", choices=("rts", "esptool"), default="rts")
    ap.add_argument("--esptool", default=".pio-core/penv/bin/esptool")
    ap.add_argument("--start", action="store_true", help='send "crash start" first (clears the test\'s records)')
    ap.add_argument("--stop", action="store_true", help='send "crash stop" at the end')
    ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--log", help="append every line read to this file")
    ap.add_argument("--replay", help="tally a saved log instead of driving a device")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        return
    if args.replay:
        t = Tally()
        with open(args.replay, errors="replace") as f:
            for rep in reports_in(f.read().splitlines()):
                t.add_report(rep)
        print(t.text())
        return
    if not args.port:
        ap.error("--port is required unless --replay or --self-test")
    drive(args)


if __name__ == "__main__":
    main()
