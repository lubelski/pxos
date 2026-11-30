#!/usr/bin/env python3
"""Offline tests for make_otadata.py. Run: python3 scripts/test_make_otadata.py"""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_otadata as m  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOOT_APP0 = os.path.join(ROOT, ".pio-core/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin")
ERASED = b"\xff" * m.SECTOR


def rom_crc32_le(crc, data):
    # Bitwise form of esp_rom_crc32_le from ESP-IDF components/esp_rom/linux/esp_rom_crc.c
    # (reflected polynomial 0xEDB88320, ~crc on entry and exit).
    crc = ~crc & 0xFFFFFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (0xEDB88320 if crc & 1 else 0)
    return ~crc & 0xFFFFFFFF


def observed_device():
    # Coordinator's reading on 2026-11-29: sector 0 seq 1 state valid, sector 1 erased.
    return m.build_sector(1, m.STATES["valid"]) + ERASED


class Crc(unittest.TestCase):
    def test_matches_rom_algorithm(self):
        for seq in (0, 1, 2, 3, 0x7FFFFFFF, 0xFFFFFFFE):
            self.assertEqual(m.ota_crc(seq), rom_crc32_le(0xFFFFFFFF, struct.pack("<I", seq)))

    def test_values_from_idf_c_code(self):
        # Printed by scripts/verify_otadata_idf.sh (IDF v5.5.1 and master).
        self.assertEqual(m.ota_crc(1), 0x4743989A)
        self.assertEqual(m.ota_crc(2), 0x55F63774)

    @unittest.skipUnless(os.path.exists(BOOT_APP0), "toolchain not installed")
    def test_matches_espressif_boot_app0(self):
        with open(BOOT_APP0, "rb") as f:
            data = f.read()
        e = m.parse_entry(data)
        self.assertEqual(e["seq"], 1)
        self.assertEqual(e["crc"], m.ota_crc(1))
        self.assertEqual(m.selected_slot(data, 2)[2], 0)


class Plan(unittest.TestCase):
    def test_observed_device_to_ota1(self):
        cur = observed_device()
        dest, sector, new = m.plan(cur, 1, 2, m.STATES["valid"])
        self.assertEqual(dest, 1)
        self.assertEqual(new[:m.SECTOR], cur[:m.SECTOR])  # stock entry untouched
        self.assertEqual(len(sector), m.SECTOR)
        self.assertEqual(sector[:32], struct.pack("<I20sII", 2, b"\xff" * 20, 2, 0x55F63774))
        self.assertEqual(sector[32:], b"\xff" * (m.SECTOR - 32))
        self.assertEqual(m.selected_slot(new, 2), (1, 2, 1))

    def test_restore_is_erasing_the_written_sector(self):
        cur = observed_device()
        _, _, new = m.plan(cur, 1, 2, m.STATES["valid"])
        restored = new[:m.SECTOR] + ERASED
        self.assertEqual(restored, cur)
        self.assertEqual(m.selected_slot(restored, 2), (0, 1, 0))

    def test_both_erased(self):
        dest, _, new = m.plan(ERASED * 2, 1, 2, m.STATES["valid"])
        self.assertEqual(dest, 0)
        self.assertEqual(m.selected_slot(new, 2), (0, 2, 1))

    def test_fresh_layout_boots_ota0(self):
        # The organizer's layout starts from erased otadata: seq 1 in sector 0,
        # which is the stock state the device was found in, and sector 1 erased.
        dest, sector, new = m.plan(ERASED * 2, 0, 2, m.STATES["valid"])
        self.assertEqual(dest, 0)
        self.assertEqual(new, observed_device())
        self.assertEqual(m.selected_slot(new, 2), (0, 1, 0))
        # From there, the app1 sector the probes use is the same as before.
        _, s1, after = m.plan(new, 1, 2, m.STATES["valid"])
        self.assertEqual(s1[:32], struct.pack("<I20sII", 2, b"\xff" * 20, 2, 0x55F63774))
        self.assertEqual(m.selected_slot(after, 2), (1, 2, 1))

    def test_higher_sequence_in_sector1(self):
        cur = ERASED + m.build_sector(5, m.STATES["valid"])  # seq 5 -> ota_0
        dest, _, new = m.plan(cur, 1, 2, m.STATES["valid"])
        self.assertEqual(dest, 0)
        self.assertEqual(m.selected_slot(new, 2), (0, 6, 1))

    def test_invalid_state_is_not_active(self):
        cur = m.build_sector(3, m.STATES["aborted"]) + m.build_sector(2, m.STATES["valid"])
        self.assertEqual(m.selected_slot(cur, 2), (1, 2, 1))

    def test_bad_crc_is_not_active(self):
        bad = bytearray(m.build_sector(3, m.STATES["valid"]))
        bad[28] ^= 1
        self.assertIsNone(m.selected_slot(bytes(bad) + ERASED, 2))


class Cli(unittest.TestCase):
    def run_main(self, *args):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "out.bin")
            cur = os.path.join(d, "cur.bin")
            with open(cur, "wb") as f:
                f.write(observed_device())
            m.main([a.replace("CUR", cur) for a in args] + ["-o", out])
            with open(out, "rb") as f:
                return f.read()

    def test_current_and_assume_agree(self):
        a = self.run_main("--target", "ota_1", "--current", "CUR")
        b = self.run_main("--target", "ota_1", "--assume-active", "0:1")
        self.assertEqual(a, b)
        self.assertEqual(m.parse_entry(a)["seq"], 2)

    def test_state_option(self):
        out = self.run_main("--target", "ota_1", "--assume-active", "0:1", "--state", "new")
        self.assertEqual(m.parse_entry(out)["state"], 0)

    def test_full_image_from_erased(self):
        out = self.run_main("--target", "ota_0", "--assume-erased", "--full")
        self.assertEqual(len(out), m.OTADATA_SIZE)
        self.assertEqual(out, observed_device())
        self.assertEqual(m.selected_slot(out, 2), (0, 1, 0))

    def test_full_image_keeps_the_active_sector(self):
        out = self.run_main("--target", "ota_1", "--current", "CUR", "--full")
        self.assertEqual(out[:m.SECTOR], observed_device()[:m.SECTOR])
        self.assertEqual(out[m.SECTOR:], self.run_main("--target", "ota_1", "--current", "CUR"))

    def test_rejects_wrong_size(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "short.bin")
            with open(p, "wb") as f:
                f.write(ERASED)
            with self.assertRaises(SystemExit):
                m.main(["--target", "ota_1", "--current", p, "-o", os.path.join(d, "o.bin")])


if __name__ == "__main__":
    unittest.main()
