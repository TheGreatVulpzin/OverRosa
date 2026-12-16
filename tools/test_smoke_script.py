"""Tests of tools/smoke_script.py: the grammar of the scripts of the smoke client."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import smoke_script as ss  # noqa: E402

GOOD = "# a comment\nenv SR_SKIN_BODY=ds\nclick Demo\nwait 2\nspawn_human 3 0.5\nshot one\nlook 0 -60\naim\nview third\nsweep turn 45 8\nturn 90 30 smooth\nturn -45 10 linear swing 5\nturn 10 1 snap\nmark rest\nhold w+shift\nhold none\nrecord start 4\nrecord stop\nfreecam 90 0.8 0.1\nleave\n"


class Tests(unittest.TestCase):
    def test_a_good_script_passes(self):
        self.assertEqual(ss.check_text(GOOD), [])

    def test_the_scripts_of_the_repository_pass(self):
        for path in sorted((Path(__file__).resolve().parent / "smoke").glob("*.txt")):
            self.assertEqual(ss.check_text(path.read_text(encoding="utf-8")), [], path.name)

    def test_bad_lines_are_found(self):
        for bad in ("dance\n", "wait\n", "wait 0\n", "wait -3\n", "wait x\n", "shot\n", "shot a/b\n", "shot a b\n", "env X\n", "env =1\n",
                    "spawn_human 3\n", "spawn_human 0 0\n", "spawn_human 3 99\n", "leave now\n", "freecam 90 0.8\n", "freecam 200 1 0\n", "freecam 0 0.1 0\n", "look 0\n", "look 0 120\n", "view second\n", "aim now\n", "sweep a 45\n", "sweep a 45 0\n", "sweep a 45 99\n", "sweep a/b 45 3\n", "turn 90 30\n", "turn 90 0 snap\n", "turn 400 5 snap\n", "turn 90 30 fast\n", "turn 90 30 snap a\n", "turn 90 30 snap a 0\n", "turn 90 30 snap a 31\n", "turn 90 30 snap a/b 5\n", "hold\n", "hold q\n", "hold w+q\n", "mark\n", "mark a b\n", "mark a/b\n", "record\n", "record 4\n", "record off\n", "record start 0\n", "record start x\n", "record start 5000\n", "record stop now\n", "click\n", "# only a comment\n", "\n"):
            self.assertTrue(ss.check_text(bad), repr(bad))

    def test_long_line_and_many_steps(self):
        self.assertTrue(ss.check_text("click " + "x" * 200 + "\n"))
        self.assertTrue(ss.check_text("wait 1\n" * 300))


if __name__ == "__main__":
    unittest.main()
