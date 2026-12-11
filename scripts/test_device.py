#!/usr/bin/env python3
"""Offline tests for device.py: steps read as documented, screenshots
framed, checked and written as PNG, and a run against a model device that
answers as the firmware does (docs/developer-mode.md). No port, no device.
Run: python3 scripts/test_device.py"""
import base64
import os
import re
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import compare_renders  # noqa: E402
import device  # noqa: E402

BEGIN = "ui: dev shot begin id=%d w=%d h=%d bits=%d orientation=upright bytes=%d lines=%d crc32=%08x settled=1"


def frame(shot_id, w, h, bits, packed, line_bytes=144):
    """The log lines the firmware sends for one screenshot."""
    chunks = [packed[i:i + line_bytes] for i in range(0, len(packed), line_bytes)]
    out = [BEGIN % (shot_id, w, h, bits, len(packed), len(chunks), zlib.crc32(packed) & 0xFFFFFFFF)]
    out += ["ui: dev shot data id=%d i=%d %s" % (shot_id, i, base64.b64encode(c).decode()) for i, c in enumerate(chunks)]
    out.append("ui: dev shot end id=%d ms=3" % shot_id)
    return out


class FakePort:
    """Answers `dev ...` lines as the firmware does, from `answers` (a
    command's text to its lines)."""

    def __init__(self, answers):
        self.answers = answers
        self.out = b""
        self.sent = []
        self.rts = True

    def write(self, data):
        for line in data.decode().splitlines():
            self.sent.append(line)
            for answer in self.answers.get(line, []):
                self.out += (answer + "\r\n").encode()

    def read(self, n):
        chunk, self.out = self.out[:n], self.out[n:]
        return chunk

    def close(self):
        pass


class Steps(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(device.parse_step("tap 240 128"), ("tap", ["240", "128"]))
        self.assertEqual(device.parse_step("hold 1 2 1500"), ("hold", ["1", "2", "1500"]))
        self.assertEqual(device.parse_step("flick 462 150 462 400"), ("flick", ["462", "150", "462", "400"]))
        self.assertEqual(device.parse_step("flick 462 150 462 400 90"), ("flick", ["462", "150", "462", "400", "90"]))
        self.assertEqual(device.parse_step("down 462 150"), ("down", ["462", "150"]))
        self.assertEqual(device.parse_step("move 462 400 600"), ("move", ["462", "400", "600"]))
        self.assertEqual(device.parse_step("up"), ("up", []))
        self.assertEqual(device.parse_step("press slot 3"), ("press", ["slot", "3"]))
        self.assertEqual(device.parse_step("press power-long"), ("press", ["power-long"]))
        self.assertEqual(device.parse_step("open  Sync "), ("open", ["Sync"]))
        self.assertEqual(device.parse_step("settle 500"), ("settle", ["500"]))
        self.assertEqual(device.parse_step("shot sync-after"), ("shot", ["sync-after"]))
        self.assertEqual(device.parse_step("wait-line ^ui: sync app outcome= 120"),
                         ("wait-line", ["^ui: sync app outcome=", 120.0]))
        self.assertEqual(device.parse_step("wait-line ^ui: home$"), ("wait-line", ["^ui: home$", 60.0]))
        self.assertEqual(device.parse_step("pause 1.5"), ("pause", [1.5]))
        for bad in ("tap 1", "tap a b", "hold 1 2", "down 1", "move 1 2 x", "up 1", "flick 1 2 3", "shot ../x", "shot a/b", "shot .hidden", "settle x",
                    "wait-line (", "jump", "", "status now"):
            with self.assertRaises(device.StepError, msg=bad):
                device.parse_step(bad)

    def test_read_steps(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "steps.txt")
            with open(p, "w") as f:
                f.write("# a comment\n\nopen Sync   # by name\nwait-line ^ui: a#b # the outcome\nsettle\n")
            self.assertEqual([s for s, _ in device.read_steps(p)], ["open Sync", "wait-line ^ui: a#b", "settle"])
            with open(p, "w") as f:
                f.write("open Sync\nfly\n")
            with self.assertRaisesRegex(device.StepError, "line 2"):
                device.read_steps(p)

    def test_example_steps_file(self):
        steps = device.read_steps(os.path.join(os.path.dirname(HERE), "docs", "developer-mode-sync.txt"))
        self.assertIn("shot", [verb for _, (verb, _) in steps])

    def test_out_dir_outside_the_repo(self):
        for inside in (device.REPO, os.path.join(device.REPO, "dist", "shots")):
            with self.assertRaisesRegex(device.StepError, "inside the repository"):
                device.check_out_dir(inside)
        with tempfile.TemporaryDirectory() as d:
            self.assertTrue(os.path.isdir(device.check_out_dir(os.path.join(d, "new"))))


class Screenshots(unittest.TestCase):
    def test_png_round_trip(self):
        # 16 x 2 at 1 bit and 8 x 2 at 2 bits, the PNG read back as gray.
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "a.png")
            device.write_png(p, 16, 2, 1, bytes([0xF0, 0x0F, 0xAA, 0x55]))
            w, h, gray = compare_renders.read_png(p)
            self.assertEqual((w, h), (16, 2))
            self.assertEqual(gray[:8], bytes([255] * 4 + [0] * 4))
            self.assertEqual(gray[16:20], bytes([255, 0, 255, 0]))
            device.write_png(p, 8, 1, 2, bytes([0x1B, 0xE4]))  # 0 1 2 3, 3 2 1 0
            _, _, gray = compare_renders.read_png(p)
            self.assertEqual(gray, bytes([0, 85, 170, 255, 255, 170, 85, 0]))

    def test_frames(self):
        packed = bytes(range(256)) * 2  # 64 x 64 at 1 bit: 512 bytes, 4 lines
        lines = ["ui: alive t=1"] + frame(7, 64, 64, 1, packed)
        lines.insert(3, "ui: card copy app=memos")  # another task's line in between
        found = device.shots_in(lines)
        self.assertEqual(len(found), 1)
        self.assertEqual((found[0][0].id, found[0][1]), (7, packed))

    def test_bad_frames(self):
        packed = bytes(512)
        good = frame(1, 64, 64, 1, packed)
        missing = good[:2] + good[3:]
        with self.assertRaisesRegex(device.StepError, "missing"):
            device.shots_in(missing)
        bad_crc = [re.sub(r"crc32=[0-9a-f]{8}", "crc32=00000000", good[0])] + good[1:]
        with self.assertRaisesRegex(device.StepError, "CRC"):
            device.shots_in(bad_crc)
        aborted = good[:3] + ["ui: dev shot aborted id=1 reason=port"]
        with self.assertRaisesRegex(device.StepError, "aborted"):
            device.shots_in(aborted)


class Run(unittest.TestCase):
    def test_steps_against_a_model_device(self):
        packed = bytes([0xFF]) * (480 * 800 // 8)
        port = FakePort({
            "dev open Sync": ["ui: dev open app=Sync", "ui: open app=Sync"],
            "dev settle": ["ui: shown screen=sync:idle", "ui: dev settled ms=600 refreshes=3"],
            "dev tap 240 128": ["ui: dev tap x=240 y=128 portrait=240,128 ms=80", "ui: sync app press",
                                "ui: sync app outcome=done ms=4000"],
            "dev shot": frame(1, 480, 800, 1, packed),
            "dev press up": ["ui: dev refused reason=bad_button line=\"press up\""],
        })
        dev = device.Device(port)
        with tempfile.TemporaryDirectory() as d:
            for text in ("open Sync", "settle", "tap 240 128", "wait-line ^ui: sync app outcome= 5", "shot after"):
                verb, args = device.parse_step(text)
                device.run_step(dev, verb, args, d, 1.0)
            self.assertTrue(os.path.exists(os.path.join(d, "after.png")))
            self.assertEqual(compare_renders.read_png(os.path.join(d, "after.png"))[:2], (480, 800))
            with self.assertRaisesRegex(device.StepError, "refused"):
                device.run_step(dev, "press", ["up"], d, 1.0)
            with self.assertRaisesRegex(device.StepError, "no answer"):
                device.run_step(dev, "home", [], d, 0.2)
        port.answers["dev press power"] = ["ui: dev press button=power"]
        import contextlib
        import io
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            device.run_step(dev, "press", ["power"], None, 1.0)
        self.assertIn("nothing over the cable wakes it", err.getvalue())
        port.sent.pop()
        self.assertEqual(port.sent, ["dev open Sync", "dev settle", "dev tap 240 128", "dev shot", "dev press up",
                                     "dev home"])


if __name__ == "__main__":
    unittest.main()
