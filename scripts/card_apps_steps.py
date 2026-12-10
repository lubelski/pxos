#!/usr/bin/env python3
"""Steps for scripts/device.py that put card apps (docs/card-apps.md) on the
device's card over the cable, for when the card is not in a computer. The
device must be in Developer mode.

  card_apps_steps.py FOLDER... > FILE            apps/counter, say
  card_apps_steps.py --remove FOLDER... > FILE   takes them off again

  .pio-core/penv/bin/python scripts/device.py --steps FILE

Each line the device gets is under 256 bytes, and each waits for its answer,
so that nothing is lost on the way. The last line for a file has the CRC-32
of what the card then holds. Never talks to a device itself.
"""
import os
import re
import sys
import zlib

PIECE = 80  # bytes of the file a line


def main(args):
    remove = "--remove" in args
    folders = [a for a in args if a != "--remove"]
    if not folders:
        sys.exit(__doc__)
    for folder in folders:
        key = os.path.basename(os.path.normpath(folder))
        if not re.fullmatch(r"[a-z0-9-]{1,16}", key):
            sys.exit(f"{folder}: an app's folder is 1 to 16 of a-z, 0-9 and -")
        if remove:
            print(f"send dev apps remove {key}")
            print(f"wait-line dev apps removed app={key} ok=1 15")
            continue
        for name in ("app.txt", "main.lua", "icon.txt"):
            path = os.path.join(folder, name)
            if name != "app.txt" and not os.path.exists(path):
                continue  # a list of records need not have a script, nor any app an icon
            with open(path, "rb") as f:
                data = f.read()
            put = f"send dev apps put {key} {name}"
            print(f"{put} start")
            print("wait-line dev apps put .* so_far=0 ok=1 10")
            for at in range(0, len(data), PIECE):
                print(f"{put} {data[at:at + PIECE].hex()}")
                print(f"wait-line dev apps put .* so_far={min(len(data), at + PIECE)} ok=1 10")
            print(f"{put} end")
            print(f"wait-line dev apps put app={key} file={name} bytes={len(data)} "
                  f"crc32={zlib.crc32(data):08x} written=1 15")


if __name__ == "__main__":
    main(sys.argv[1:])
