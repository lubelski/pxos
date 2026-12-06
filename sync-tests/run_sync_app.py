#!/usr/bin/env python3
"""Runs the Sync app's scenarios (sim/scenarios/ui-sync-app-*.txt): the
firmware in the headless simulator, tapping Sync, with pxos-desktop as
the Mac PxOS Sync would be, over TCP on this computer. The Mac is found
through the simulator's model of the lookup (--mac NAME=HOST:PORT), as
the device finds PxOS Sync by DNS-SD. Both are given the same pairing
code (--pair-code), as a person would type the one on the device's screen.
A refusal, a version mismatch, a wrong code, a pairing the Mac forgot and a
Mac waiting for a code come from a small stand-in here that answers a
hello with an error line, as a desktop would, or nothing. Writes each run's log and screenshots to
OUT (default dist/sync-app). Placeholder names only.

Usage: run_sync_app.py SIM DESKTOP [OUT]
"""

import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCENARIOS = os.path.join(ROOT, "sim", "scenarios")


PAIR_CODE = "123456"
HOLD = "hold"


def stand_in(reply):
    """A desktop that reads the device's hello and answers `reply` (or, with
    None, closes at once; with HOLD, never answers, as a Mac waiting for a
    person to type the code): returns its port."""
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(4)

    def serve():
        while True:
            try:
                c, _ = srv.accept()
            except OSError:
                return
            with c:
                if reply == HOLD:
                    c.settimeout(60)
                    while c.recv(1024):
                        pass
                elif reply is not None:
                    c.settimeout(5)
                    data = b""
                    while b"\n" not in data:
                        chunk = c.recv(1024)
                        if not chunk:
                            break
                        data += chunk
                    c.sendall(reply.encode() + b"\n")

    threading.Thread(target=serve, daemon=True).start()
    return srv.getsockname()[1]


def closed_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    sim, desktop = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    out = os.path.abspath(sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "dist", "sync-app"))
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    data = tempfile.mkdtemp(prefix="sync-app-desktop-")
    d = subprocess.Popen([desktop, "--data", data, "listen", "--port", "0", "--pair-code", PAIR_CODE],
                         stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True)
    failures = 0
    try:
        m = re.match(r"listening port=(\d+)", d.stdout.readline())
        if not m:
            print("FAIL  the desktop did not listen")
            return 1
        mac = f"Placeholder Mac=127.0.0.1:{m.group(1)}"
        refuses = f"Placeholder Mac=127.0.0.1:{stand_in('error reason=other_device')}"
        newer = f"Placeholder Mac=127.0.0.1:{stand_in('error reason=version sync=99')}"
        older = f"Placeholder Mac=127.0.0.1:{stand_in('error reason=version sync=2')}"
        wrong_code = f"Placeholder Mac=127.0.0.1:{stand_in('error reason=code')}"
        forgot = f"Placeholder Mac=127.0.0.1:{stand_in('error reason=not_paired')}"
        waits = f"Placeholder Mac=127.0.0.1:{stand_in(HOLD)}"
        drops = f"Placeholder Mac=127.0.0.1:{stand_in(None)}"
        flash = os.path.join(out, "flash")

        def run(name, *args, expect_log=()):
            nonlocal failures
            p = subprocess.run([sim, "--script-file", os.path.join(SCENARIOS, name + ".txt"), "--pair-code", PAIR_CODE,
                                *args], cwd=out,
                               capture_output=True, text=True, timeout=600)
            with open(os.path.join(out, name + ".log"), "w") as f:
                f.write(p.stdout)
            with open(os.path.join(out, name + ".err"), "w") as f:
                f.write(p.stderr)
            bad = [e for e in expect_log if not re.search(e, p.stdout, re.M)]
            # The password and the network's name are never in the log.
            if "secret" in p.stdout or "Placeholder Net" in p.stdout:
                bad.append("a password or network name in the log")
            # Nor the pairing code.
            if PAIR_CODE in p.stdout:
                bad.append("the pairing code in the log")
            if p.returncode != 0 or bad:
                failures += 1
                print(f"FAIL  {name} (exit {p.returncode}) {bad}")
                print("      " + "\n      ".join(p.stderr.strip().splitlines()[-3:]))
            else:
                print(f"pass  {name}")

        run("ui-sync-app-1", "--flash-dir", flash, "--keep-nvs", "--mac", mac,
            expect_log=[r"^ui: sync pair ok=1 ", r"^ui: sync secure ok=1 ", r"^ui: sync done step=8 .*records=9 ",
                        r"^ui: sync app end outcome=done sent=9 received=0"])
        # A copy of the paired device, for a Mac that forgot the pairing.
        shutil.copytree(flash, os.path.join(out, "flash-forgot"))
        shutil.copy(flash + ".nvs", os.path.join(out, "flash-forgot.nvs"))
        added = subprocess.run([desktop, "--data", data, "add", "A placeholder memo from the Mac"],
                               capture_output=True, text=True)
        if added.returncode != 0:
            failures += 1
            print("FAIL  desktop add: " + added.stderr.strip())
        run("ui-sync-app-2", "--flash-dir", flash, "--keep-nvs", "--mac", mac, "--mac",
            f"Spare Mac=127.0.0.1:{closed_port()}",
            expect_log=[r"^ui: sync app end outcome=done sent=0 received=1", r"^ui: sync app mac forgotten",
                        r"^ui: sync app end outcome=choose .*macs=2", r"^ui: sync pair ok=1 "])
        run("ui-sync-app-wifi", "--flash-dir", os.path.join(out, "flash-wifi"), "--mac", mac,
            expect_log=[r"^ui: sync app end outcome=wifi_off", r"^ui: sync app end outcome=no_network"])
        run("ui-sync-app-join-failed", "--flash-dir", os.path.join(out, "flash-join"), "--mac", mac)
        run("ui-sync-app-no-mac", "--flash-dir", os.path.join(out, "flash-no-mac"))
        run("ui-sync-app-refused", "--flash-dir", os.path.join(out, "flash-refused"), "--mac", refuses)
        run("ui-sync-app-device-older", "--flash-dir", os.path.join(out, "flash-newer"), "--mac", newer)
        run("ui-sync-app-mac-older", "--flash-dir", os.path.join(out, "flash-older"), "--mac", older)
        run("ui-sync-app-lost", "--flash-dir", os.path.join(out, "flash-lost"), "--mac", drops)
        run("ui-sync-app-stop", "--flash-dir", os.path.join(out, "flash-stop"), "--mac", mac)
        run("ui-sync-app-code-wrong", "--flash-dir", os.path.join(out, "flash-code"), "--mac", wrong_code,
            expect_log=[r"^ui: sync pair ok=0 reason=code "])
        run("ui-sync-app-not-paired", "--flash-dir", os.path.join(out, "flash-forgot"), "--keep-nvs", "--mac", forgot,
            expect_log=[r"^ui: sync secure ok=0 reason=not_paired "])
        run("ui-sync-app-pair-stop", "--flash-dir", os.path.join(out, "flash-pair-stop"), "--mac", waits)
    finally:
        d.terminate()
        d.wait(timeout=10)
        shutil.rmtree(data, ignore_errors=True)
    print(f"{failures} failure(s). Output in {out}" if failures else f"all Sync app runs passed. Output in {out}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
