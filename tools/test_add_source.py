"""Tests for tools/add_source.py. Run: python -I tools/test_add_source.py"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import add_source as a  # noqa: E402


class AddSourceTests(unittest.TestCase):
    def test_cmake_and_python_and_powershell_spellings(self):
        self.assertEqual(a.patch_text("x src/common/a.c y", "src/common/b.c", "src/common/a.c", "cmake"),
                         ("x src/common/a.c src/common/b.c y", 1))
        self.assertEqual(a.patch_text("['src/common/a.c', 'z']", "src/common/b.c", "src/common/a.c", "py"),
                         ("['src/common/a.c', 'src/common/b.c', 'z']", 1))
        self.assertEqual(a.patch_text("src\\common\\a.c q", "src/common/b.c", "src/common/a.c", "ps1"),
                         ("src\\common\\a.c src\\common\\b.c q", 1))

    def test_a_list_that_has_the_file_stays_the_same(self):
        text = "src/common/a.c src/common/b.c"
        self.assertEqual(a.patch_text(text, "src/common/b.c", "src/common/a.c", "cmake"), (text, 0))

    def test_run_changes_the_files_and_dry_run_does_not(self):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "CMakeLists.txt").write_text("add src/common/a.c\n", encoding="utf-8")
            self.assertEqual(a.run("src/common/b.c", "src/common/a.c", dry=True, root=folder, log=lambda _: None), 1)
            self.assertNotIn("b.c", (Path(folder) / "CMakeLists.txt").read_text(encoding="utf-8"))
            a.run("src/common/b.c", "src/common/a.c", root=folder, log=lambda _: None)
            self.assertIn("a.c src/common/b.c", (Path(folder) / "CMakeLists.txt").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
