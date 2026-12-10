#!/usr/bin/env python3
"""Runs the sync session scripts in sync-tests/sessions/: the firmware's
record store in the headless simulator as the device, the Rust program
pxos-desktop as the desktop, over a TCP socket on this computer.

Usage: run_sessions.py SIM DESKTOP [SCRIPT ...]
  SIM      the simulator runner (.pio/sim/x4sim)
  DESKTOP  the pxos-desktop binary
  SCRIPT   session scripts to run; every one in sessions/ when none given

A script is one step per line ("#" starts a comment):

  device add NAME TEXT       a memo added on the device, its id kept as NAME
  desktop add NAME TEXT      the same on the desktop
  device edit NAME TEXT      memo NAME's text changed on the device
  desktop edit NAME TEXT
  device delete NAME
  desktop delete NAME
  sync [device-cut=N] [desktop-cut=N] [fails] [desktop-code=NNNNNN]
                             one session; with a cut, that side stops after
                             step N and the session must fail (a cut after
                             6, the backup, leaves the memos synced: the
                             device's line says done, with backup=cut or
                             backup=closed); with fails, it must fail. The first sync of a device pairs,
                             each side given the code PAIR_CODE (the
                             desktop another with desktop-code)
  sync ... restore[=settings] [battery=N]
                             the device asks for the backup the desktop
                             offers to restore, and applies it (the
                             settings too with =settings), the simulator's
                             battery at N percent
  desktop restore newest | cancel
                             the desktop chooses its newest backup of the
                             store the device last synced as, to restore
                             onto the device; or takes the choice back
  sync record                a sync through a proxy that keeps what the
                             device sent
  sync tamper                a sync through a proxy that flips one bit of
                             the device's first sealed frame: it must fail
  replay                     the bytes kept by "sync record" sent to the
                             desktop again, by this script: the desktop
                             must refuse them
  device forget-pairing      the device forgets its pairing (sync forget)
  desktop forget-pairing     the desktop forgets its pairing
  device category add NAME | rename OLD = NEW | delete NAME
                             Memos' category names on the device (a delete
                             moves its memos to Unfiled first)
  desktop category add NAME | rename OLD NEW | delete NAME
  device file NAME CATEGORY  memo NAME filed under CATEGORY, or Unfiled
  desktop file NAME CATEGORY
  desktop pair keep NAME | keep-both NAME
                             resolve the pair memo NAME is in: keep NAME
                             (the other is deleted), or keep both
  desktop pair copy NAME AS  the desktop's memo of the pair whose device
                             memo is NAME, kept as AS
  device compact            the device's memos compacted now (after the
                             card copy's catch-up), as before sleep
  device card-app KEY TEXT   a record on the device of the card app in folder
                             KEY, TEXT its name field: its collection's file,
                             made afresh in flash (docs/storage.md)
  device card-app KEY lose   that file gone from flash
  expect device card-app KEY N  the device holds N records of that app at
                             its next boot (0 when it has no file)
  device new-store ID        the device's flash erased and its store id
                             made ID (8 hex digits), as a device reset
  expect same                both sides hold the same memos (id, text and
                             category) and the same category names
  expect desktop pairs N      the desktop holds N pairs kept twice
  expect desktop backups N    the desktop keeps N backups of the whole
                             device, of every store
  expect desktop backup KEY=VALUE ...
                             its newest backup's line (pxos-desktop
                             backups) holds each
  expect device categories A,B,...  its names, exactly (and desktop)
  expect device category NAME CATEGORY  memo NAME's ("" for Unfiled)
  expect device count N      (and desktop)
  expect device has TEXT     some memo holds exactly TEXT (and desktop)
  expect device text NAME TEXT
  expect device lacks NAME   (and desktop)
  expect compact KEY=VALUE ...
                             the device's last compaction line holds each
  expect sync KEY=VALUE ...   the device's last "ui: sync" line holds each
  expect restore KEY=VALUE ...
                             the device's last "ui: sync restore" line holds
                             each ("none" when the sync had none)
  expect desktop-session KEY=VALUE ...
                             the desktop's last "session" line holds each
  desktop outside FILE | clear
                             the Mac's own calendars, as a front end that
                             read them keeps them (pxos-desktop outside
                             set): FILE in sync-tests/outside/, placeholder
                             events; or none
  expect outside KEY=VALUE ...
                             the device's last "ui: sync outside" line
                             holds each ("result=none" when the sync had
                             none)
  expect device outside KEY=VALUE ...
                             the device's "ui: outside loaded" line at its
                             next boot holds each (what flash kept)
  expect paired-now yes|no   whether the last sync paired first (the
                             device's "ui: sync pair ok=1")
  expect desktop paired yes|no
                             whether the desktop holds a pairing

With SYNC_TEST_VERBOSE=1 in the environment, each sync's lines from both
sides are printed. TEXT is the rest of the line; "\\n" in it is a line break. A step that fails
ends that script. Each script starts with an empty device (which seeds its
nine placeholder memos at its first boot) and an empty desktop.

Every device step is one run of the simulator with the same flash folder,
driving the firmware's serial commands (memo ..., sync ...): see
docs/sync.md, "Testing".
"""

import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
# The code both sides pair with in these scripts (the simulator's
# --pair-code, the desktop's), unless a step says otherwise.
PAIR_CODE = "123456"


class Failed(Exception):
    pass


def unescape(s):
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            out.append("\n" if s[i + 1] == "n" else s[i + 1])
            i += 2
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


class Session:
    def __init__(self, sim, desktop, work):
        self.sim, self.desktop = sim, desktop
        self.flash = os.path.join(work, "flash")
        self.data = os.path.join(work, "desktop")
        self.names = {}
        self.log = []
        self.last_desktop_session = ""
        self.last_sync = ""
        self.last_compact = ""
        self.last_pair = ""
        self.last_restore = ""
        self.last_outside = ""
        self.recorded = b""

    # --- the device: one simulator run per step ---

    def run_sim(self, steps, timeout=60, extra=()):
        script = "0:WAIT:^ui: shown screen=launcher\n" + "\n".join(steps) + "\n0:QUIT\n"
        if ";" in script:
            raise Failed("a step holds ';', which the simulator's script reads as a separator")
        path = os.path.join(os.path.dirname(self.flash), "script.txt")
        with open(path, "w") as f:
            f.write(script)
        # NVS kept between runs, as the device's: the pairing lives there.
        p = subprocess.run([self.sim, "--flash-dir", self.flash, "--keep-nvs", "--pair-code", PAIR_CODE,
                            *extra, "--script-file", path], capture_output=True, text=True, timeout=timeout)
        self.log.append(p.stdout)
        if p.returncode != 0:
            raise Failed(f"simulator exit {p.returncode}: {p.stderr.strip()[-300:]}")
        return p.stdout

    def device_memos(self):
        out = self.run_sim(["100:SERIAL:memo list", "0:WAIT:^ui: memo list end"])
        memos = {}
        for m in re.finditer(r'^ui: memo id=([0-9a-f]{8}) rev=\d+ category="((?:[^"\\]|\\.)*)" text="(.*)"$', out, re.M):
            cat = unescape(m.group(2))
            memos[m.group(1)] = (unescape(m.group(3)), "" if cat == "Unfiled" else cat)
        return memos

    def device_command(self, line, expect):
        out = self.run_sim([f"100:SERIAL:{line}", f"0:WAIT:{expect}"])
        m = re.search(expect, out, re.M)
        if not m:
            raise Failed(f"device: no line matching {expect}")
        return m

    # --- the desktop: one run of pxos-desktop per step ---

    def run_desktop(self, *args):
        p = subprocess.run([self.desktop, "--data", self.data, *args], capture_output=True, text=True, timeout=30)
        if p.returncode != 0:
            raise Failed(f"desktop {' '.join(args)}: {p.stderr.strip()}")
        return p.stdout

    def desktop_memos(self):
        memos = {}
        for line in self.run_desktop("list").splitlines():
            m = re.match(r'^([0-9a-f]{8}) category="((?:[^"\\]|\\.)*)" text="(.*)"$', line)
            if m:
                memos[m.group(1)] = (unescape(m.group(3)), unescape(m.group(2)))
        return memos

    def device_categories(self):
        out = self.run_sim(["100:SERIAL:category list", "0:WAIT:^ui: category list end"])
        return sorted(m.group(1) for m in re.finditer(r'^ui: category number=\d+ name="(.*)"$', out, re.M))

    def desktop_categories(self):
        return sorted(l.split(" ", 1)[1] for l in self.run_desktop("categories").splitlines() if " " in l)

    # --- steps ---

    def id_of(self, name):
        if name not in self.names:
            raise Failed(f"no memo named {name}")
        return self.names[name]

    def listen(self, desktop_cut=0, code=PAIR_CODE):
        args = [self.desktop, "--data", self.data, "listen", "--once", "--port", "0", "--pair-code", code]
        if desktop_cut:
            args += ["--cut-after", str(desktop_cut)]
        d = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        first = d.stdout.readline()
        m = re.match(r"listening port=(\d+)", first)
        if not m:
            d.kill()
            raise Failed(f"desktop did not listen: {first!r} {d.stderr.read()}")
        return d, int(m.group(1))

    def sync(self, device_cut, desktop_cut, fails=False, desktop_code=PAIR_CODE, proxy=None, restore="", battery=None):
        d, port = self.listen(desktop_cut, desktop_code)
        try:
            if proxy:
                port = proxy.start(port)
            line = f"sync 127.0.0.1:{port}" + (f" cut={device_cut}" if device_cut else "") + (f" {restore}" if restore else "")
            extra = ("--battery", str(battery)) if battery is not None else ()
            out = self.run_sim([f"100:SERIAL:{line}", "0:WAIT:^ui: sync (done|failed)"], extra=extra)
            rest, err = d.communicate(timeout=30)
        finally:
            if d.poll() is None:
                d.kill()
        if proxy:
            proxy.join()
        result = re.search(r"^ui: sync (done|failed) .*$", out, re.M).group(0)
        pair = re.search(r"^ui: sync pair .*$", out, re.M)
        restored = re.search(r"^ui: sync restore result=.*$", out, re.M)
        self.last_restore = restored.group(0) if restored else "ui: sync restore result=none"
        outside = re.search(r"^ui: sync outside result=.*$", out, re.M)
        self.last_outside = outside.group(0) if outside else "ui: sync outside result=none"
        self.last_pair = pair.group(0) if pair else ""
        sessions = [l for l in rest.splitlines() if l.startswith("session ")]
        self.last_desktop_session = sessions[-1] if sessions else rest.strip()
        self.last_sync = result
        if os.environ.get("SYNC_TEST_VERBOSE"):
            print(f"  {self.last_pair}\n  {result}\n  desktop: {rest.strip()} {err.strip()}")
        if device_cut in (6, 7) or desktop_cut in (6, 7):
            # The memos settle before the backup: only the backup is cut.
            if not result.startswith("ui: sync done"):
                raise Failed(f"a session cut in its backup must still sync the memos: {result}")
            return result
        cut = device_cut or desktop_cut
        if fails or cut:
            if not result.startswith("ui: sync failed"):
                raise Failed(f"a session that must fail did not, on the device: {result}")
            return result
        if not result.startswith("ui: sync done"):
            raise Failed(f"sync failed: {result} / desktop: {rest.strip()} {err.strip()}")
        if not self.last_desktop_session.startswith("session done"):
            raise Failed(f"desktop: {rest.strip()} {err.strip()}")
        return result

    def replay(self):
        if not self.recorded:
            raise Failed("nothing recorded to replay")
        d, port = self.listen()
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=10) as s:
                s.sendall(self.recorded)
                s.shutdown(socket.SHUT_WR)
                while s.recv(4096):
                    pass
            rest, err = d.communicate(timeout=30)
        finally:
            if d.poll() is None:
                d.kill()
        self.last_desktop_session = rest.strip().splitlines()[-1] if rest.strip() else ""
        if not self.last_desktop_session.startswith("session failed"):
            raise Failed(f"the desktop took a replayed session: {rest.strip()} {err.strip()}")

    def new_store(self, store_id):
        shutil.rmtree(self.flash, ignore_errors=True)
        out = self.run_sim([])
        if "ui: store id made" not in out:
            raise Failed("the erased device made no store id")
        with open(os.path.join(self.flash, "store", "store.txt"), "w") as f:
            f.write(f"pxos store\nid: {store_id}\n")

    def card_app(self, key, text):
        path = os.path.join(self.flash, "store", f"card-{key}.db")
        if text == "lose":
            os.remove(path)
            return
        # src/store/collection.h: a header, and an entry that is a record.
        fields = f"name: {text}\n".encode()
        h = 0xcbf29ce484222325
        for b in fields + b"\n":
            h = (h ^ b) * 0x100000001b3 % 2**64
        entry = struct.pack("<4sBBHIIIIqqQHHII", b"X4RE", 1, 1, 1, 1, 0xca4d0001, 1, 1, -1, -1, h, 0, 0, len(fields), 0) + fields
        if not os.path.exists(self.flash):
            self.run_sim([])
        with open(path, "wb") as f:
            f.write(b"X4ST\x01\0\0\0" + entry + struct.pack("<I", zlib.crc32(entry)))

    def step(self, line):
        words = line.split(" ")
        side, verb = words[0], words[1] if len(words) > 1 else ""
        if side == "sync" and verb in ("record", "tamper"):
            proxy = Proxy(tamper=verb == "tamper")
            self.sync(0, 0, fails=verb == "tamper", proxy=proxy)
            if verb == "record":
                self.recorded = proxy.recorded
        elif side == "sync":
            opts = dict(w.split("=", 1) for w in words[1:] if "=" in w)
            restore = next((w for w in words[1:] if w.startswith("restore")), "")
            battery = int(opts["battery"]) if "battery" in opts else None
            self.sync(int(opts.get("device-cut", 0)), int(opts.get("desktop-cut", 0)), fails="fails" in words,
                      desktop_code=opts.get("desktop-code", PAIR_CODE), restore=restore, battery=battery)
        elif side == "replay":
            self.replay()
        elif side == "device" and verb == "forget-pairing":
            self.device_command("sync forget", r"^ui: sync pairing forgotten")
        elif side == "desktop" and verb == "forget-pairing":
            self.run_desktop("pairing", "forget")
        elif side == "device" and verb == "add":
            m = self.device_command("memo add " + " ".join(words[3:]), r"^ui: command memo add id=([0-9a-f]{8}) ")
            self.names[words[2]] = m.group(1)
        elif side == "desktop" and verb == "add":
            self.names[words[2]] = self.run_desktop("add", " ".join(words[3:])).strip()
        elif side == "device" and verb == "edit":
            self.device_command(f"memo edit {self.id_of(words[2])} " + " ".join(words[3:]),
                                r"^ui: command memo edit id=\w+ rev=\d+ stored=1")
        elif side == "desktop" and verb == "edit":
            self.run_desktop("edit", self.id_of(words[2]), " ".join(words[3:]))
        elif side == "device" and verb == "delete":
            self.device_command(f"memo delete {self.id_of(words[2])}", r"^ui: command memo delete id=\w+ stored=1")
        elif side == "desktop" and verb == "delete":
            self.run_desktop("delete", self.id_of(words[2]))
        elif side == "device" and verb == "category":
            # device category add NAME | rename OLD = NEW | delete NAME
            self.device_command("category " + " ".join(words[2:]), r"^ui: command category \w+ ok=1|^ui: command category add number=[1-9]")
        elif side == "desktop" and verb == "restore":
            if words[2] == "cancel":
                self.run_desktop("restore", "cancel")
            else:
                store = re.search(r" store=([0-9a-f]{8}) ", self.last_sync).group(1)
                newest = [l.split(" ") for l in self.run_desktop("backups").splitlines() if l.startswith(store)][0]
                self.run_desktop("restore", newest[0], newest[1])
        elif side == "desktop" and verb == "outside":
            if words[2] == "clear":
                self.run_desktop("outside", "clear")
            else:
                self.run_desktop("outside", "set", os.path.join(HERE, "outside", words[2]))
        elif side == "desktop" and verb == "category":
            # desktop category add NAME | rename OLD NEW | delete NAME
            self.run_desktop("category", *words[2:])
        elif side == "device" and verb == "file":
            self.device_command(f"memo file {self.id_of(words[2])} " + " ".join(words[3:]),
                                r"^ui: command memo file id=\w+ rev=\d+ category=\d+ stored=1")
        elif side == "desktop" and verb == "file":
            self.run_desktop("file", self.id_of(words[2]), " ".join(words[3:]))
        elif side == "desktop" and verb == "pair":
            # desktop pair keep NAME | keep-both NAME | copy NAME AS
            pairs = dict(l.split(" ") for l in self.run_desktop("pairs").splitlines())
            if words[2] == "copy":
                device_id = self.id_of(words[3])
                if device_id not in pairs:
                    raise Failed(f"{words[3]} is in no pair: {pairs}")
                self.names[words[4]] = pairs[device_id]
            else:
                self.run_desktop("pair", words[2], self.id_of(words[3]))
        elif side == "device" and verb == "compact":
            out = self.run_sim(["0:WAIT:^ui: card catchup app=memos ", "100:SERIAL:store compact",
                                "0:WAIT:^ui: command store compact "])
            self.last_compact = re.search(r"^ui: command store compact .*$", out, re.M).group(0)
        elif side == "device" and verb == "card-app":
            self.card_app(words[2], " ".join(words[3:]))
        elif side == "device" and verb == "new-store":
            self.new_store(words[2])
        elif side == "expect":
            self.expect(words[1:])
        else:
            raise Failed(f"unknown step: {line}")

    def expect(self, w):
        if w == ["same"]:
            dev, desk = self.device_memos(), self.desktop_memos()
            if dev != desk:
                only_dev = {k: v for k, v in dev.items() if desk.get(k) != v}
                only_desk = {k: v for k, v in desk.items() if dev.get(k) != v}
                raise Failed(f"not the same: device has {only_dev}, desktop has {only_desk}")
            dc, kc = self.device_categories(), self.desktop_categories()
            if dc != kc:
                raise Failed(f"not the same names: device {dc}, desktop {kc}")
            return
        if w == ["desktop", "pairs"] or (w[0] == "desktop" and w[1] == "pairs"):
            n = len(self.run_desktop("pairs").splitlines())
            if n != int(w[2]):
                raise Failed(f"the desktop holds {n} pairs, not {w[2]}")
            return
        if w[:2] == ["desktop", "backups"]:
            n = len(self.run_desktop("backups").splitlines())
            if n != int(w[2]):
                raise Failed(f"the desktop keeps {n} backups, not {w[2]}")
            return
        if w[:2] == ["desktop", "backup"]:
            lines = self.run_desktop("backups").splitlines()
            line = lines[0] if lines else ""
            for pair in w[2:]:
                if f" {pair}" not in f" {line} ":
                    raise Failed(f"the newest backup has no {pair}: {line!r}")
            return
        if w[1] == "categories":
            got = self.device_categories() if w[0] == "device" else self.desktop_categories()
            want = sorted(n for n in " ".join(w[2:]).split(",") if n)
            if got != want:
                raise Failed(f"{w[0]} names are {got}, not {want}")
            return
        if w[0] == "paired-now":
            got = "yes" if " ok=1 " in f"{self.last_pair} " else "no"
            if got != w[1]:
                raise Failed(f"the last sync paired: {got} ({self.last_pair or 'no pair line'})")
            return
        if w[:2] == ["desktop", "paired"]:
            got = "no" if self.run_desktop("pairing").strip() == "not paired" else "yes"
            if got != w[2]:
                raise Failed(f"the desktop is paired: {got}")
            return
        if w[:2] == ["device", "outside"]:
            out = self.run_sim([])
            m = re.search(r"^ui: outside loaded .*$", out, re.M)
            line = m.group(0) if m else "ui: outside loaded none"
            for pair in w[2:]:
                if f" {pair}" not in f" {line} ":
                    raise Failed(f"the device's outside calendars at boot: no {pair}: {line}")
            return
        if w[:2] == ["device", "card-app"]:
            m = re.search(rf"^ui: store load app=card-{w[2]} records=(\d+) ", self.run_sim([]), re.M)
            got = int(m.group(1)) if m else 0
            if got != int(w[3]):
                raise Failed(f"the device holds {got} records of {w[2]}, not {w[3]}")
            return
        if w[0] in ("sync", "desktop-session", "compact", "restore", "outside"):
            line = {"sync": self.last_sync, "desktop-session": self.last_desktop_session,
                    "compact": self.last_compact, "restore": self.last_restore, "outside": self.last_outside}[w[0]]
            for pair in w[1:]:
                if f" {pair}" not in f" {line} ":
                    raise Failed(f"the last {w[0]} line has no {pair}: {line}")
            return
        memos = self.device_memos() if w[0] == "device" else self.desktop_memos()
        what = w[1]
        if what == "count":
            if len(memos) != int(w[2]):
                raise Failed(f"{w[0]} holds {len(memos)} memos, not {w[2]}")
        elif what == "has":
            text = unescape(" ".join(w[2:]))
            if text not in [t for t, _ in memos.values()]:
                raise Failed(f"{w[0]} has no memo {text!r}")
        elif what == "text":
            text = unescape(" ".join(w[3:]))
            got = memos.get(self.id_of(w[2]), (None, None))[0]
            if got != text:
                raise Failed(f"{w[0]} memo {w[2]} is {got!r}, not {text!r}")
        elif what == "category":
            want = " ".join(w[3:])
            got = memos.get(self.id_of(w[2]), (None, None))[1]
            if got != want:
                raise Failed(f"{w[0]} memo {w[2]} is filed {got!r}, not {want!r}")
        elif what == "lacks":
            if self.id_of(w[2]) in memos:
                raise Failed(f"{w[0]} still holds {w[2]}")
        else:
            raise Failed(f"unknown expectation: {' '.join(w)}")


class Proxy:
    """Between the device and the desktop, on this computer: keeps what the
    device sends, and with tamper flips one bit in its first sealed frame
    (after the hello line and Noise's first message)."""

    def __init__(self, tamper=False):
        self.tamper = tamper
        self.recorded = b""
        self.server = socket.socket()
        self.server.bind(("127.0.0.1", 0))
        self.server.listen(1)
        self.thread = None

    def start(self, desktop_port):
        self.thread = threading.Thread(target=self.run, args=(desktop_port,), daemon=True)
        self.thread.start()
        return self.server.getsockname()[1]

    def run(self, desktop_port):
        self.server.settimeout(30)
        try:
            device, _ = self.server.accept()
        except OSError:
            return
        desktop = socket.create_connection(("127.0.0.1", desktop_port))

        def back():
            try:
                while True:
                    b = desktop.recv(4096)
                    if not b:
                        break
                    device.sendall(b)
            except OSError:
                pass
            try:
                device.shutdown(socket.SHUT_WR)
            except OSError:
                pass

        t = threading.Thread(target=back, daemon=True)
        t.start()
        flipped = False
        try:
            while True:
                b = device.recv(4096)
                if not b:
                    break
                start = len(self.recorded)
                self.recorded += b
                if self.tamper and not flipped:
                    nl = self.recorded.find(b"\n")
                    # The first frame: after the hello line, "noise bytes=48\n", 48 bytes and a LF.
                    at = nl + 1 + len(b"noise bytes=48\n") + 49 + 2 + 3 if nl >= 0 else -1
                    if 0 <= at - start < len(b):
                        b = bytearray(b)
                        b[at - start] ^= 0x10
                        b = bytes(b)
                        flipped = True
                desktop.sendall(b)
        except OSError:
            pass
        try:
            desktop.shutdown(socket.SHUT_WR)
        except OSError:
            pass
        t.join(timeout=30)
        device.close()
        desktop.close()

    def join(self):
        if self.thread:
            self.thread.join(timeout=30)
        self.server.close()


def run_script(sim, desktop, path):
    work = tempfile.mkdtemp(prefix="pxos-sync-session-")
    s = Session(sim, desktop, work)
    try:
        with open(path) as f:
            for n, raw in enumerate(f, 1):
                line = raw.rstrip("\n")
                if not line.strip() or line.lstrip().startswith("#"):
                    continue
                try:
                    s.step(line.strip())
                except (Failed, subprocess.TimeoutExpired) as e:
                    return f"{os.path.basename(path)}:{n}: {line.strip()}: {e}"
        return None
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    sim, desktop = sys.argv[1], sys.argv[2]
    scripts = sys.argv[3:] or sorted(
        os.path.join(HERE, "sessions", n) for n in os.listdir(os.path.join(HERE, "sessions")) if n.endswith(".txt"))
    failed = 0
    for path in scripts:
        err = run_script(sim, desktop, path)
        print(("FAIL " + err) if err else f"ok   {os.path.basename(path)}")
        failed += err is not None
    print(f"{len(scripts)} sessions, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
