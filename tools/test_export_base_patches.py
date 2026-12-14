"""Tests of tools/export_base_patches.py. Run: python -I tools/test_export_base_patches.py"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_base_patches as ep  # noqa: E402


def run(cwd, *args):
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], cwd=cwd, check=True, capture_output=True)


class ExportTests(unittest.TestCase):
    def make_repo(self, folder):
        repo = Path(folder) / "repo"
        (repo / "src/net").mkdir(parents=True)
        (repo / "src/game").mkdir(parents=True)
        run(repo, "init", "-q")
        (repo / "src/net/a.c").write_text("one\ntwo\nthree\n")
        (repo / "src/game/b.c").write_text("x\n")
        run(repo, "add", "-A")
        run(repo, "commit", "-q", "-m", "base")
        run(repo, "tag", "base")
        (repo / "src/net/a.c").write_text("one\ntwo changed\nthree\n")
        (repo / "src/net/new.c").write_text("new\n")
        run(repo, "add", "-A")
        run(repo, "commit", "-q", "-m", "change")
        return repo

    def test_groups_make_patches_and_the_check_applies_them(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = self.make_repo(folder)
            out = Path(folder) / "out"
            old = ep.ROOT
            ep.ROOT = repo
            try:
                counts = ep.export(out, "base", "HEAD")
                self.assertEqual(counts, {"tables": 0, "protocol": 2, "simulation": 0})
                self.assertTrue((out / "protocol.patch").is_file())
                self.assertFalse((out / "tables.patch").exists())
                index = (out / "INDEX.txt").read_text()
                self.assertIn("[protocol] 2 files", index)
                self.assertIn("M\tsrc/net/a.c", index)
                self.assertEqual(ep.check(out, "base"), [])
                (out / "protocol.patch").write_text("not a patch\n")
                self.assertTrue(ep.check(out, "base"))
            finally:
                ep.ROOT = old

    def test_a_bad_commit_stops_the_export(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = self.make_repo(folder)
            old = ep.ROOT
            ep.ROOT = repo
            try:
                with self.assertRaises(SystemExit):
                    ep.export(Path(folder) / "o", "nothere", "HEAD")
            finally:
                ep.ROOT = old


if __name__ == "__main__":
    unittest.main()
