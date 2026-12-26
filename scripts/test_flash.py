#!/usr/bin/env python3
"""Offline tests for flash.sh and flash_layout.py, with the images in dist/.
Run: python3 scripts/test_flash.py, after ./scripts/build.sh (package.sh runs
it too).

flash.sh runs from a copy of what it uses in a temporary folder, where
esptool is a stand-in that reads and writes a 16 MB file as the ROM loader
does the flash (a write erases its 4 KB sectors first), and can be cut off
part way. Never opens a port.
"""
import glob
import hashlib
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flash_layout as fl  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST = os.path.join(ROOT, "dist")
FLASH = 0x1000000
NVS, OTADATA, APP, OLD_DRIVE, DRIVE, DATA, COREDUMP = (
    0x9000, 0xE000, 0x10000, 0x210000, 0x310000, 0x410000, 0xFE4000)
NVS_SIZE, DATA_SIZE = 0x5000, 0xBD4000

# argv as flash.sh calls the real one. FLASH_FILE is the device. CUT, "N:how",
# stops the Nth file written: "before" its erase, after it ("erased"), "half"
# way through, or once "written". SHORT names an address whose read comes back
# a byte short. CALLS gets a line for each call.
ESPTOOL = r'''
import os, sys
a = sys.argv[1:]
with open(os.environ["CALLS"], "a") as f: f.write(" ".join(a) + "\n")
at = next(i for i, x in enumerate(a) if x in ("read-flash", "write-flash"))
assert "--no-stub" in a[:at]
args = a[at + 1:]
with open(os.environ["FLASH_FILE"], "r+b") as flash:
    if a[at] == "read-flash":
        flash.seek(int(args[0], 0))
        data = flash.read(int(args[1], 0))
        if os.environ.get("SHORT") == args[0]: data = data[:-1]
        with open(args[2], "wb") as f: f.write(data)
        sys.exit(0)
    cut, _, how = os.environ.get("CUT", "-1:").partition(":")
    def stop(when):
        if i == int(cut) and how == when: sys.exit("A fatal error occurred: the port is gone")
    for i, (where, path) in enumerate(zip(args[::2], args[1::2])):
        where, data = int(where, 0), open(path, "rb").read()
        assert where % 4096 == 0
        stop("before")
        flash.seek(where); flash.write(b"\xff" * (-(-len(data) // 4096) * 4096)); flash.flush()
        stop("erased")
        half = len(data) // 2
        flash.seek(where); flash.write(data[:half]); flash.flush()
        stop("half")
        flash.write(data[half:]); flash.flush()
        stop("written")
'''


def read(*path):
    with open(os.path.join(*path), "rb") as f:
        return f.read()


NEW_TABLE = read(DIST, "partitions.bin")
OLD_TABLE = read(DIST, "partitions-2mb-slots.bin")
PXOS = read(DIST, "firmware.bin")
DRIVE_IMAGE = read(DIST, "drive", "firmware.bin")
WXOS = read(DIST, "wx", "firmware.bin")
OTA0 = read(DIST, "otadata-ota0.bin")


def with_md5(rows):
    """A table of these 32-byte rows, with the MD5 row a real one has."""
    body = b"".join(rows)
    table = body + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(body).digest()
    return table + b"\xff" * (fl.TABLE_SIZE - len(table))


def edited(table, which, **fields):
    """The table with these fields of one partition changed, its MD5 right."""
    rows = []
    for p in fl.parse_table(table):
        p = p._replace(**fields) if p.name == which else p
        rows.append(fl.ROW.pack(b"\xaa\x50", p.type, p.subtype, p.offset, p.size, p.name.encode(), p.flags))
    return with_md5(rows)


class Layout(unittest.TestCase):
    def test_the_tables(self):
        old = {p.name: (p.offset, p.size) for p in fl.parse_table(OLD_TABLE)}
        new = {p.name: (p.offset, p.size) for p in fl.parse_table(NEW_TABLE)}
        self.assertEqual(old["app0"], (0x10000, 0x200000))
        self.assertEqual(old["app1"], (0x210000, 0x200000))
        self.assertEqual(new["app0"], (0x10000, 0x300000))
        self.assertEqual(new["app1"], (0x310000, 0x100000))
        for name in ("nvs", "otadata", "data", "coredump"):
            self.assertEqual(old[name], new[name])
        # The slots cover the same 4 MB, up to the data partition.
        for t in (old, new):
            self.assertEqual(sum(t["app0"]), t["app1"][0])
            self.assertEqual(sum(t["app1"]), t["data"][0])
        # gen_esp32part.py's table, not only this file's reading of it.
        self.assertEqual(edited(NEW_TABLE, "app0"), NEW_TABLE)

    def test_move(self):
        old = fl.parse_table(OLD_TABLE)
        fl.check_move(old, fl.parse_table(NEW_TABLE))
        for name, fields in (("data", {"offset": 0x411000, "size": DATA_SIZE - 0x1000}), ("data", {"size": 0xBD3000}),
                             ("nvs", {"size": 0x4000}), ("otadata", {"flags": 1}), ("coredump", {"size": 0x1B000}),
                             ("app1", {"subtype": 0x12}), ("data", {"name": "date"})):
            with self.assertRaises(fl.LayoutError, msg=(name, fields)):
                fl.check_move(old, fl.parse_table(edited(NEW_TABLE, name, **fields)))

    def test_bad_tables(self):
        wrong_md5 = NEW_TABLE[:4] + b"\x01" + NEW_TABLE[5:]
        for bad in (wrong_md5, b"\xff" * fl.TABLE_SIZE, NEW_TABLE[:-1], b"",
                    edited(NEW_TABLE, "app0", size=0x310000), edited(NEW_TABLE, "coredump", size=0x1D000)):
            with self.assertRaises(fl.LayoutError):
                fl.parse_table(bad)

    def test_writes(self):
        table = fl.parse_table(NEW_TABLE)
        ok = [(OTADATA, 0x2000, "o"), (DRIVE, 0x100000, "d"), (APP, 0x2FFFFD, "p"), (0x8000, 0xC00, "t")]
        self.assertEqual([r[:2] for r in fl.check_writes(table, ok)],
                         [(0xE000, 0x10000), (0x310000, 0x410000), (0x10000, 0x310000), (0x8000, 0x9000)])
        for bad in ((DRIVE, 0x100001), (APP, 0x300001), (OTADATA, 0x2001), (0x8000, 0x1001), (OLD_DRIVE, 4),
                    (DATA, 4), (NVS, 4), (COREDUMP, 4), (0, 4), (0xF000, 0x1000), (DRIVE + 0x1000, 4), (APP, 0)):
            with self.assertRaises(fl.LayoutError, msg=hex(bad[0])):
                fl.check_writes(table, [bad + ("x",)])
        with self.assertRaises(fl.LayoutError):
            fl.check_writes(table, [(APP, 4, "a"), (APP, 4, "b")])

    def test_every_write_is_clear_of_the_records(self):
        ranges = fl.check_writes(fl.parse_table(NEW_TABLE), [
            (OTADATA, len(OTA0), "o"), (DRIVE, len(DRIVE_IMAGE), "d"), (APP, len(PXOS), "p"), (0x8000, len(NEW_TABLE), "t")])
        ranges += fl.check_writes(fl.parse_table(NEW_TABLE), [(APP, len(WXOS), "w")])
        for start, end, _, name in ranges:
            for table in (OLD_TABLE, NEW_TABLE):
                for p in fl.parse_table(table):
                    if p.name in ("nvs", "data", "coredump"):
                        self.assertTrue(end <= p.offset or start >= p.offset + p.size, (name, p.name))
            self.assertGreaterEqual(start, 0x8000)

    def test_backup(self):
        for good in (b"\1\0\0\0\xf0\x0f\xff\xf7littlefs", b"\xff" * 0x1008 + b"littlefs"):
            fl.check_backup(good.ljust(2 * fl.SECTOR, b"\0"))
        for bad in (b"", b"\xff" * 0x2000, b"littlefs".ljust(0x2000, b"\0")):
            with self.assertRaises(fl.LayoutError):
                fl.check_backup(bad)


class FlashSh(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # What a device holds outside the app slots, which no run may change.
        cls.nvs = hashlib.sha512(b"nvs").digest() * (NVS_SIZE // 64)
        data = hashlib.sha512(b"data").digest() * (DATA_SIZE // 64)
        cls.data = data[:8] + b"littlefs" + data[16:]
        cls.coredump = hashlib.sha512(b"coredump").digest() * ((FLASH - COREDUMP) // 64)
        cls.boot = hashlib.sha512(b"bootloader").digest() * (0x8000 // 64)

    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp)
        self.repo = os.path.join(self.tmp, "repo")
        self.backups = os.path.join(self.tmp, "backups")
        self.flash = os.path.join(self.tmp, "flash.bin")
        self.calls = os.path.join(self.tmp, "calls")
        os.makedirs(os.path.join(self.repo, "scripts"))
        os.makedirs(os.path.join(self.repo, ".pio-core", "penv", "bin"))
        os.mkdir(self.backups)
        subprocess.run(["git", "init", "-q", self.repo], check=True)
        for name in ("flash.sh", "flash_layout.py"):
            shutil.copy(os.path.join(ROOT, "scripts", name), os.path.join(self.repo, "scripts"))
        shutil.copy(os.path.join(ROOT, "partitions.csv"), self.repo)
        os.symlink(DIST, os.path.join(self.repo, "dist"))
        self.program("scripts/build.sh", "#!/bin/sh\n")
        self.program("scripts/serial_command.py", "print('booted')\n")
        self.program(".pio-core/penv/bin/python", '#!/bin/sh\nexec "%s" "$@"\n' % sys.executable)
        self.program(".pio-core/penv/bin/esptool", "#!%s -I\n%s" % (sys.executable, ESPTOOL))

    def program(self, name, text):
        path = os.path.join(self.repo, name)
        with open(path, "w") as f:
            f.write(text)
        os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR)

    def device(self, table, drive_at=OLD_DRIVE):
        """A device as used: an older PxOS and Drive, and a share's otadata."""
        flash = bytearray(b"\xff" * FLASH)
        for at, data in ((0, self.boot), (0x8000, table), (NVS, self.nvs), (OTADATA, b"\x02\0\0\0 a share's"),
                         (APP, b"older PxOS" * 170000), (drive_at, b"older Drive" * 50000), (DATA, self.data),
                         (COREDUMP, self.coredump)):
            flash[at:at + len(data)] = data
        with open(self.flash, "wb") as f:
            f.write(flash)
        return bytes(flash)

    def run_it(self, *args, cut="", short=""):
        # No port is ever looked for: --port names one that does not exist.
        p = subprocess.run(["sh", os.path.join(self.repo, "scripts", "flash.sh"), "--port", "/nonexistent", *args],
                           capture_output=True, text=True, cwd=self.tmp,
                           env={"PATH": os.environ["PATH"], "TMPDIR": self.tmp, "FLASH_FILE": self.flash,
                                "CALLS": self.calls, "CUT": cut or "-1:", "SHORT": short})
        self.out = p.stdout + p.stderr
        return p.returncode

    def move(self, *args, **kw):
        return self.run_it("--repartition", "--backup-dir", self.backups, *args, **kw)

    def check_kept(self):
        """The bootloader, NVS, the records and coredump, byte for byte."""
        f = read(self.flash)
        self.assertEqual(len(f), FLASH)
        self.assertTrue(f[:0x8000] == self.boot, "bootloader")
        self.assertTrue(f[NVS:OTADATA] == self.nvs, "nvs")
        self.assertTrue(f[DATA:COREDUMP] == self.data, "data")
        self.assertTrue(f[COREDUMP:] == self.coredump, "coredump")

    def check_moved(self):
        self.check_kept()
        f = read(self.flash)
        self.assertTrue(f[0x8000:0x9000] == NEW_TABLE.ljust(0x1000, b"\xff"), "table")
        self.assertTrue(f[OTADATA:APP] == OTA0, "otadata")
        self.assertTrue(f[APP:APP + len(PXOS)] == PXOS, "PxOS")
        self.assertTrue(f[DRIVE:DRIVE + len(DRIVE_IMAGE)] == DRIVE_IMAGE, "Drive")

    def refused(self, before, *args, says, **kw):
        self.assertNotEqual(self.run_it(*args, **kw), 0, self.out)
        self.assertIn(says, self.out)
        self.assertTrue(read(self.flash) == before, "a refusal wrote to flash")

    def test_repartition(self):
        self.device(OLD_TABLE)
        self.assertEqual(self.move(), 0, self.out)
        self.check_moved()
        data, = glob.glob(self.backups + "/pxos-data-*.bin")
        nvs, = glob.glob(self.backups + "/pxos-nvs-*.bin")
        self.assertTrue(read(data) == self.data)
        self.assertTrue(read(nvs) == self.nvs)
        for line in ("writes 0x008000 to 0x008fff  partition table", "leaves 0x410000 to 0xfe3fff  data",
                     "leaves 0x009000 to 0x00dfff  nvs", "leaves 0xfe4000 to 0xffffff  coredump"):
            self.assertIn(line, self.out)
        # The table last, so the new table means everything is there.
        write, = [c for c in read(self.calls).decode().splitlines() if "write-flash" in c]
        self.assertEqual([int(a, 0) for a in write.split("write-flash ")[1].split()[::2]],
                         [OTADATA, DRIVE, APP, 0x8000])

    def test_already_moved(self):
        self.device(NEW_TABLE, DRIVE)
        self.assertEqual(self.move(), 0, self.out)
        self.assertIn("on this layout already", self.out)
        self.check_moved()
        self.assertNotIn(" 0x8000 dist/partitions.bin", self.out)

    def test_plain(self):
        self.device(NEW_TABLE, DRIVE)
        self.assertEqual(self.run_it("--backup-dir", self.backups), 0, self.out)
        self.check_moved()
        self.device(NEW_TABLE, DRIVE)
        self.assertEqual(self.run_it("--no-backup"), 0, self.out)
        self.check_moved()

    def test_wxos_and_back(self):
        """--wxos writes WxOS where PxOS goes, with the same checks and
        backup; the same command without it puts PxOS back."""
        self.device(NEW_TABLE, DRIVE)
        self.assertEqual(self.run_it("--wxos", "--backup-dir", self.backups), 0, self.out)
        self.check_kept()
        f = read(self.flash)
        self.assertTrue(f[APP:APP + len(WXOS)] == WXOS, "WxOS")
        self.assertTrue(f[DRIVE:DRIVE + len(DRIVE_IMAGE)] == DRIVE_IMAGE, "Drive")
        self.assertTrue(f[OTADATA:APP] == OTA0, "otadata")
        data, = glob.glob(self.backups + "/pxos-data-*.bin")
        self.assertTrue(read(data) == self.data)
        self.assertIn("write WxOS to app0", self.out)
        self.assertIn("leaves 0x410000 to 0xfe3fff  data", self.out)
        self.assertIn(" 0x10000 dist/wx/firmware.bin ", self.out)
        self.assertEqual(self.run_it("--no-backup"), 0, self.out)
        self.check_moved()
        self.assertIn("write PxOS to app0", self.out)

    def test_wxos_refusals(self):
        before = self.device(OLD_TABLE)
        self.refused(before, "--wxos", "--backup-dir", self.backups, says="flash.sh --repartition --backup-dir DIR")
        self.refused(before, "--wxos", "--repartition", "--backup-dir", self.backups, says="move the layout with PxOS")
        self.refused(before, "--wxos", says="--backup-dir")
        before = self.device(NEW_TABLE[:100])
        self.refused(before, "--wxos", "--no-backup", says="Nothing was written")

    def test_wxos_cut_off(self):
        for file in range(3):
            for how in ("before", "erased", "half", "written"):
                with self.subTest(file=file, how=how):
                    self.device(NEW_TABLE, DRIVE)
                    self.assertNotEqual(self.run_it("--wxos", "--no-backup", cut="%d:%s" % (file, how)), 0)
                    self.assertIn("same command again", self.out)
                    self.check_kept()
                    self.assertEqual(self.run_it("--wxos", "--no-backup"), 0, self.out)
                    self.check_kept()
                    self.assertTrue(read(self.flash)[APP:APP + len(WXOS)] == WXOS)

    def test_plain_refuses_the_old_layout(self):
        before = self.device(OLD_TABLE)
        self.refused(before, "--backup-dir", self.backups, says="flash.sh --repartition --backup-dir DIR")
        self.refused(before, "--no-backup", says="flash.sh --repartition --backup-dir DIR")

    def test_other_tables_refused(self):
        for table in (edited(OLD_TABLE, "data", size=0xBD3000), edited(OLD_TABLE, "app0", flags=1),
                      OLD_TABLE[:-1] + b"\0", NEW_TABLE[:100], b"\0" * fl.TABLE_SIZE):
            before = self.device(table)
            for args in ([], ["--repartition"], ["--repartition", "--table-erased"]):
                self.refused(before, "--backup-dir", self.backups, *args, says="Nothing was written")

    def test_erased_table(self):
        before = self.device(b"")
        self.refused(before, "--backup-dir", self.backups, says="is not dist/partitions.bin")
        self.refused(before, "--backup-dir", self.backups, "--repartition", says="--table-erased")
        self.assertEqual(self.move("--table-erased"), 0, self.out)
        self.check_moved()

    def test_backups_are_required(self):
        before = self.device(OLD_TABLE)
        self.refused(before, "--repartition", "--no-backup", says="always backs up")
        self.refused(before, "--repartition", "--no-backup", "--backup-dir", self.backups, says="always backs up")
        self.refused(before, "--repartition", says="--backup-dir")
        self.refused(before, "--repartition", "--backup-dir", self.repo, says="inside the repository")
        self.refused(before, "--table-erased", "--no-backup", says="goes with --repartition")
        self.assertFalse(os.path.exists(self.calls))

    def test_bad_backups_stop_it(self):
        before = self.device(OLD_TABLE)
        args = ("--repartition", "--backup-dir", self.backups)
        self.refused(before, *args, short="0x410000", says="nothing was written")
        self.refused(before, *args, short="0x9000", says="nothing was written")
        data, self.data = self.data, b"\xff" * DATA_SIZE
        self.addCleanup(setattr, self, "data", data)
        self.refused(self.device(OLD_TABLE), *args, says="does not start as littlefs does")

    def test_dry_run(self):
        before = self.device(OLD_TABLE)
        for args in (["--repartition", "--backup-dir", self.backups], ["--no-backup"], ["--wxos", "--no-backup"]):
            self.assertEqual(self.run_it("--dry-run", *args), 0, self.out)
            self.assertIn("write-flash", self.out)
            self.assertIn("leaves 0x410000 to 0xfe3fff  data", self.out)
        self.assertFalse(os.path.exists(self.calls))
        self.assertEqual(os.listdir(self.backups), [])
        self.assertTrue(read(self.flash) == before)

    def test_cut_off_anywhere(self):
        for file in range(4):
            for how in ("before", "erased", "half", "written"):
                with self.subTest(file=file, how=how):
                    self.device(OLD_TABLE)
                    self.assertNotEqual(self.move(cut="%d:%s" % (file, how)), 0)
                    self.assertIn("same command again", self.out)
                    self.check_kept()
                    f = read(self.flash)
                    # Until the table is written the device is on the old
                    # layout, with all of the older Drive still in its place
                    # while PxOS fits in the old app0's 2 MB; once it is
                    # larger, writing it runs over the older Drive
                    # (docs/x4-pro-bringup.md, "If it is cut off").
                    if file < 3:
                        self.assertTrue(f[0x8000:0x8C00] == OLD_TABLE)
                        if file < 2 or len(PXOS) <= OLD_DRIVE - APP:
                            self.assertTrue(f[OLD_DRIVE:OLD_DRIVE + 550000] == b"older Drive" * 50000)
                    args = []
                    if (file, how) == (3, "erased"):
                        self.assertNotEqual(self.move(), 0)
                        self.assertIn("--table-erased", self.out)
                        args = ["--table-erased"]
                    self.assertEqual(self.move(*args), 0, self.out)
                    self.check_moved()

    def test_cut_off_twice(self):
        self.device(OLD_TABLE)
        self.assertNotEqual(self.move(cut="2:half"), 0)
        self.assertNotEqual(self.move(cut="1:erased"), 0)
        self.assertEqual(self.move(), 0, self.out)
        # On the new layout, plain flash.sh is cut off and finishes.
        self.assertNotEqual(self.run_it("--no-backup", cut="0:half"), 0)
        self.assertEqual(self.run_it("--no-backup"), 0, self.out)
        self.check_moved()


if __name__ == "__main__":
    unittest.main()
