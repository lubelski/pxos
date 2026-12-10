#!/usr/bin/env python3
"""Steps for scripts/device.py that put the apps in apps/ on the device's
card over serial, for when the card cannot be mounted on a computer. The
device must be in developer mode and running a build with card apps.

  card_apps_steps.py [APP ...] > FILE      all of apps/, or those named
  card_apps_steps.py --remove [APP ...]    steps that take them off again

  .pio-core/penv/bin/python scripts/device.py --steps FILE

Each line the device gets is under 256 bytes, and each waits for its answer,
so nothing is lost on the way. The last line for a file has the CRC-32 of
what the device wrote. Never talks to a device itself.
"""
import os
import sys
import zlib

APPS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "apps")
PIECE = 80  # bytes a line


def main(args):
    remove = "--remove" in args
    keys = [a for a in args if a != "--remove"] or sorted(os.listdir(APPS))
    for key in keys:
        if remove:
            print(f"send dev apps remove {key}")
            print(f"wait-line dev apps removed app={key} ok=1 15")
            continue
        for name in ("app.txt", "main.lua"):
            path = os.path.join(APPS, key, name)
            if not os.path.exists(path):
                continue
            with open(path, "rb") as f:
                data = f.read()
            put = f"send dev apps put {key} {name}"
            print(f"{put} start")
            print("wait-line dev apps put .* so_far=0 ok=1 10")
            for at in range(0, len(data), PIECE):
                print(f"{put} {data[at:at + PIECE].hex()}")
                print(f"wait-line dev apps put .* so_far={min(len(data), at + PIECE)} ok=1 10")
            print(f"{put} end")
            print(f"wait-line dev apps put app={key} file={name} bytes={len(data)} crc32={zlib.crc32(data):08x} written=1 15")


if __name__ == "__main__":
    main(sys.argv[1:])
