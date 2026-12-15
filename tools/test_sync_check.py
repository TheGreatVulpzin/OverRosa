"""Tests of tools/sync_check.py and tools/base_delta.py. Run: python -I tools/test_sync_check.py"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import base_delta as bd  # noqa: E402
import sync_check as sc  # noqa: E402


def git(root, *args):
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], cwd=root, check=True, capture_output=True)


def write(root, name, text):
    path = Path(root) / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


class SyncTests(unittest.TestCase):
    def make(self, folder):
        root = Path(folder) / "r"
        root.mkdir()
        git(root, "init", "-q", "-b", "main")
        for name in ("src/a.c", "src/b.c", "src/c.c"):
            write(root, name, "1\n2\n3\n4\n5\n")
        git(root, "add", "-A")
        git(root, "commit", "-q", "-m", "base")
        git(root, "branch", "up")
        # OverRosa changes a.c and adds new.c.
        write(root, "src/a.c", "1\n2 ours\n3\n4\n5\n")
        write(root, "src/new.c", "new\n")
        git(root, "add", "-A")
        git(root, "commit", "-q", "-m", "ours")
        return root

    def test_delta_lists_changed_files_and_counts_added_ones(self):
        with tempfile.TemporaryDirectory() as folder:
            root = self.make(folder)
            changed, added = bd.delta(root, "up")
            self.assertEqual([(c[0], c[1]) for c in changed], [("M", "src/a.c")])
            self.assertEqual(added, 1)
            self.assertIn("`src/a.c`", bd.render(changed, added, "up"))

    def test_nothing_new(self):
        with tempfile.TemporaryDirectory() as folder:
            root = self.make(folder)
            self.assertEqual(sc.check(root, "up")["commits"], [])

    def test_a_clean_merge_and_a_watch_file(self):
        with tempfile.TemporaryDirectory() as folder:
            root = self.make(folder)
            git(root, "checkout", "-q", "up")
            write(root, "src/b.c", "1\n2\n3\n4\n5 up\n")
            write(root, "src/a.c", "1\n2\n3\n4\n5 up\n")
            git(root, "add", "-A")
            git(root, "commit", "-q", "-m", "up change")
            git(root, "checkout", "-q", "main")
            result = sc.check(root, "up")
            self.assertEqual(len(result["commits"]), 1)
            self.assertEqual(result["touched"], ["src/a.c", "src/b.c"])
            self.assertEqual(result["risky"], ["src/a.c"])
            self.assertEqual(result["conflicts"], [])

    def test_a_conflict_is_reported_and_the_tree_stays_clean(self):
        with tempfile.TemporaryDirectory() as folder:
            root = self.make(folder)
            git(root, "checkout", "-q", "up")
            write(root, "src/a.c", "1\n2 theirs\n3\n4\n5\n")
            git(root, "add", "-A")
            git(root, "commit", "-q", "-m", "up conflict")
            git(root, "checkout", "-q", "main")
            result = sc.check(root, "up")
            self.assertEqual(result["conflicts"], ["src/a.c"])
            status = subprocess.run(["git", "status", "--porcelain"], cwd=root, capture_output=True).stdout
            self.assertEqual(status, b"")
            self.assertEqual(subprocess.run(["git", "worktree", "list"], cwd=root, capture_output=True).stdout.decode().count("\n"), 1)


if __name__ == "__main__":
    unittest.main()
