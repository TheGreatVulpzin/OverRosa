"""Tests for tools/skin_hide.py. Run: python -I tools/test_skin_hide.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_hide as sh  # noqa: E402
import skin_shrink as ss  # noqa: E402


class HideTests(unittest.TestCase):
    def test_a_triangle_is_marked_only_when_all_three_corners_are_covered(self):
        corners = [(0, 1, 2), (1, 2, 3), (4, 4, 4)]
        out = sh.hide_bytes(corners, {0: 3, 1: 3, 2: 3, 4: 1})
        self.assertEqual(list(out), [4, 0, 2])    # cloth part 3 gives number 4, part 1 gives number 2; triangle 1 has a corner with no cover

    def test_the_cloth_of_most_corners_wins(self):
        out = sh.hide_bytes([(0, 1, 2)], {0: 2, 1: 5, 2: 5})
        self.assertEqual(list(out), [6])

    def test_the_new_chunk_replaces_an_old_one_and_nothing_else_changes(self):
        chunks = [(b"VERT", b"v"), (b"HIDE", b"old"), (b"TRIS", b"t")]
        out = sh.with_hide(chunks, b"new")
        self.assertEqual(out, [(b"VERT", b"v"), (b"TRIS", b"t"), (b"HIDE", b"new")])

    def test_part_numbers_come_from_the_file_names(self):
        self.assertEqual(sh.part_number("x/ds_3.csm"), 3)
        for bad in ("ds.csm", "ds_9.csm", "ds_3.txt", "ds_a.csm"):
            with self.assertRaises(ss.ShrinkError):
                sh.part_number(bad)

    def test_covering_finds_the_cloth_over_a_vertex(self):
        verts = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0)]
        found = ss.covering(verts, [(0.0, 0.0, 1.0)] * 2, set(), [(0.0, 0.0, 0.02), (1.0, 0.0, -0.02)], [7, 8], 0.05)
        self.assertEqual(found, {0: 7})     # the cloth behind the second vertex does not cover it


if __name__ == "__main__":
    unittest.main()
