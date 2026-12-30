"""Tests of tools/smoke_script.py: the grammar of the scripts of the smoke client."""
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import smoke_script as ss  # noqa: E402

GOOD = "# a comment\nenv SR_SKIN_BODY=ds\nclick Demo\nwait 2\nspawn_human 3 0.5\nshot one\nlook 0 -60\naim\ndestroy\nview third\nsweep turn 45 8\nturn 90 30 smooth\nturn -45 10 linear swing 5\nturn 10 1 snap\nmark rest\nhold w+shift\nhold none\nrecord start 4\nrecord stop\nfreecam 90 0.8 0.1\nleave\n"


class Tests(unittest.TestCase):
    def test_a_good_script_passes(self):
        self.assertEqual(ss.check_text(GOOD), [])

    def test_the_scripts_of_the_repository_pass(self):
        for path in sorted((Path(__file__).resolve().parent / "smoke").glob("*.txt")):
            self.assertEqual(ss.check_text(path.read_text(encoding="utf-8")), [], path.name)

    def test_bad_lines_are_found(self):
        for bad in ("dance\n", "wait\n", "wait 0\n", "wait -3\n", "wait x\n", "shot\n", "shot a/b\n", "shot a b\n", "env X\n", "env =1\n",
                    "spawn_human 3\n", "spawn_human 0 0\n", "spawn_human 3 99\n", "leave now\n", "freecam 90 0.8\n", "freecam 200 1 0\n", "freecam 0 0.1 0\n", "look 0\n", "look 0 120\n", "view second\n", "aim now\n", "destroy now\n", "sweep a 45\n", "sweep a 45 0\n", "sweep a 45 99\n", "sweep a/b 45 3\n", "turn 90 30\n", "turn 90 0 snap\n", "turn 400 5 snap\n", "turn 90 30 fast\n", "turn 90 30 snap a\n", "turn 90 30 snap a 0\n", "turn 90 30 snap a 31\n", "turn 90 30 snap a/b 5\n", "hold\n", "hold q\n", "hold w+q\n", "mark\n", "mark a b\n", "mark a/b\n", "record\n", "record 4\n", "record off\n", "record start 0\n", "record start x\n", "record start 5000\n", "record stop now\n", "click\n", "# only a comment\n", "\n"):
            self.assertTrue(ss.check_text(bad), repr(bad))

    def test_long_line_and_many_steps(self):
        self.assertTrue(ss.check_text("click " + "x" * 200 + "\n"))
        self.assertTrue(ss.check_text("wait 1\n" * 300))


class LockTests(unittest.TestCase):
    """Two runs share work/smoke_run and spoil each other, so only one may run (the lock file)."""

    def setUp(self):
        self.saved = ss.LOCK
        self.folder = tempfile.TemporaryDirectory()
        ss.LOCK = Path(self.folder.name) / "smoke_run.lock"

    def tearDown(self):
        ss.LOCK = self.saved
        self.folder.cleanup()

    def test_the_second_run_is_refused_and_names_the_first(self):
        self.assertIsNone(ss.take_lock())
        held = ss.take_lock()
        self.assertIsNotNone(held)
        self.assertIn(str(os.getpid()), held)
        ss.release_lock()
        self.assertFalse(ss.LOCK.exists())
        self.assertIsNone(ss.take_lock())

    def test_a_live_process_keeps_the_lock_and_is_not_ended(self):
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)"])
        try:
            ss.LOCK.write_text(f"{child.pid} {time.time()}\n")
            self.assertIn(str(child.pid), ss.take_lock())
            self.assertIsNone(child.poll(), "the check must not end the process")
        finally:
            child.kill()
            child.wait()

    def test_the_lock_of_a_dead_process_is_dropped(self):
        child = subprocess.Popen([sys.executable, "-c", "pass"])
        child.wait()
        ss.LOCK.write_text(f"{child.pid} {time.time()}\n")
        self.assertIsNone(ss.take_lock())

    def test_an_old_or_empty_lock_is_dropped(self):
        ss.LOCK.write_text(f"{os.getpid()} {time.time() - 2 * ss.LOCK_MAX_AGE}\n")
        self.assertIsNone(ss.take_lock())
        ss.release_lock()
        ss.LOCK.write_text("")
        self.assertIsNone(ss.take_lock())

    def test_a_run_does_not_remove_the_lock_of_another(self):
        ss.LOCK.write_text(f"{os.getpid() + 1} {time.time()}\n")
        ss.release_lock()
        self.assertTrue(ss.LOCK.exists())


if __name__ == "__main__":
    unittest.main()
