"""Test of tools/map_records.py with files that the test makes. Usage: python -I tools/test_map_records.py"""
import io
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from contextlib import redirect_stderr
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_records  # noqa: E402

LAMP = b"[lamp]\ntype=light\nposition=1, 2, 3\n"


def run(*args):
    out, errors = types.SimpleNamespace(buffer=io.BytesIO()), io.StringIO()
    with mock.patch.object(sys, "argv", ["map_records.py", *map(str, args)]), mock.patch.object(sys, "stdout", out), redirect_stderr(errors):
        code = map_records.main()
    return types.SimpleNamespace(returncode=code, stdout=out.buffer.getvalue(), stderr=errors.getvalue())


def building(version, cell):
    """A building of 1 by 1 cells and 1 floor, so it has 4 cells."""
    head = struct.pack("<I", version) + b"bar".ljust(64, b"\0") + struct.pack("<5I", 1, 1, 1, 0, 0)
    return head + bytes(range(cell)) * 4 + (bytes([7]) * 384 if version > 8 else b"")


class MapRecords(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.at = Path(self.folder.name)
        self.ini = self.at / "a.ini"
        self.ini.write_bytes(LAMP.replace(b"\n", b"\r\n"))

    def tearDown(self):
        self.folder.cleanup()

    def put_and_clear(self, name, data):
        path = self.at / name
        path.write_bytes(data)
        self.assertEqual(run(path).stdout, b"")
        self.assertEqual(run(path, "--put", self.ini).returncode, 0)
        full = path.read_bytes()
        self.assertEqual(run(path).stdout, LAMP)
        self.assertEqual(run(path, "--put", self.ini).returncode, 0)
        self.assertEqual(path.read_bytes(), full)
        self.assertEqual(run(path, "--clear").returncode, 0)
        return full, path.read_bytes()

    def test_kinds(self):
        city = struct.pack("<3I", 6, 0, 0) + bytes(0x100000) + struct.pack("<I", 1) + b"bar".ljust(80, b"\0")
        block = struct.pack("<I", 2) + bytes(36) + struct.pack("<2I", 0, 1) + bytes(124)
        for name, data, version in (("a.sbc", city, 1006), ("a.sbb", building(10, 72), 1010), ("a.sbl", block, 1002)):
            full, clear = self.put_and_clear(name, data)
            self.assertEqual(clear, data)
            self.assertEqual(full, struct.pack("<I", version) + data[4:] + b"RECS" + struct.pack("<3I", len(LAMP) + 8, 1, len(LAMP)) + LAMP)

    def test_old_versions(self):
        _, clear = self.put_and_clear("old.sbb", building(6, 60))
        cell = bytes(range(8)) + bytes(4) + bytes(range(8, 60))
        cell = cell[:60] + bytes(12)
        self.assertEqual(clear, building(10, 72)[:88] + cell * 4 + bytes(384))
        _, clear = self.put_and_clear("old.sbl", struct.pack("<I", 1) + bytes(36) + bytes(4))
        self.assertEqual(clear, struct.pack("<I", 2) + bytes(36) + bytes(8))

    def test_town(self):
        """The map of examples/town: each map file reads to its end, and the lamp posts have their light in their own files."""
        script = Path(__file__).resolve().parents[1] / "examples" / "town" / "make_town.py"
        subprocess.run([sys.executable, "-I", str(script), str(self.at)], check=True, stdout=subprocess.DEVNULL)
        files = [p for p in (self.at / "data").rglob("*") if p.is_file()]
        pictures = [p for p in files if p.suffix == ".png"]
        self.assertEqual((len(files), len(pictures)), (17, 1))
        for path in files:
            if path not in pictures:
                map_records.split(path)
        for name in ("town_lamp", "town_lamp_square"):
            self.assertIn(b"type=light", run(self.at / "data" / "block" / f"{name}.sbl").stdout)

    def test_other_chunks_stay(self):
        path = self.at / "a.sbb"
        other = b"FUTR" + struct.pack("<I", 3) + b"abc"
        path.write_bytes(struct.pack("<I", 1010) + building(10, 72)[4:] + other)
        run(path, "--put", self.ini)
        self.assertIn(other, path.read_bytes())
        run(path, "--clear")
        self.assertEqual(path.read_bytes(), struct.pack("<I", 1010) + building(10, 72)[4:] + other)

    def test_problems(self):
        path = self.at / "a.sbb"
        path.write_bytes(building(10, 72)[:-1])
        self.assertIn("unexpected end of file", run(path).stderr)
        path.write_bytes(building(11, 72))
        self.assertIn("unsupported version 11", run(path).stderr)
        self.assertEqual(run(self.ini).returncode, 1)


if __name__ == "__main__":
    unittest.main()
