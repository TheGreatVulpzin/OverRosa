"""Tests for tools/skin_hide.py. Run: python -I tools/test_skin_hide.py"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_hide as sh  # noqa: E402
import skin_shrink as ss  # noqa: E402


class HideTests(unittest.TestCase):
    def test_a_triangle_is_marked_only_when_all_three_corners_are_covered(self):
        corners = [(0, 1, 2), (1, 2, 3), (4, 4, 4)]
        out = sh.triangle_masks(corners, {0: {3}, 1: {3}, 2: {3}, 4: {1}})
        self.assertEqual(out, [1 << 3, 0, 1 << 1])

    def test_two_cloths_over_one_triangle_both_count(self):
        out = sh.triangle_masks([(0, 1, 2)], {0: {3, 5}, 1: {3, 5}, 2: {3, 5, 6}})
        self.assertEqual(out, [1 << 3 | 1 << 5])

    def test_at_a_seam_the_cloth_of_most_corners_wins(self):
        out = sh.triangle_masks([(0, 1, 2)], {0: {2}, 1: {5}, 2: {5}})
        self.assertEqual(out, [1 << 5])

    def test_the_chunk_has_each_mask_once(self):
        self.assertEqual(sh.hide_chunk([8, 0, 2, 8]), struct.pack("<3I", 2, 2, 8) + bytes([2, 0, 1, 2]))
        self.assertIsNone(sh.hide_chunk([0, 0]))
        with self.assertRaises(ss.ShrinkError):
            sh.hide_chunk(range(1, 257 + 1))

    def test_the_new_chunk_replaces_an_old_one_and_nothing_else_changes(self):
        chunks = [(b"VERT", b"v"), (b"HIDE", b"old"), (b"TRIS", b"t")]
        out = sh.with_hide(chunks, b"new")
        self.assertEqual(out, [(b"VERT", b"v"), (b"TRIS", b"t"), (b"HIDE", b"new")])
        self.assertEqual(sh.with_hide(chunks, None), [(b"VERT", b"v"), (b"TRIS", b"t")])

    def test_part_numbers_come_from_the_file_names(self):
        self.assertEqual(sh.part_number("x/ds_3.csm"), 3)
        for bad in ("ds.csm", "ds_32.csm", "ds_3.txt", "ds_a.csm"):
            with self.assertRaises(ss.ShrinkError):
                sh.part_number(bad)

    def test_covering_finds_the_cloth_over_a_vertex(self):
        verts = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0)]
        found = ss.covering(verts, [(0.0, 0.0, 1.0)] * 2, set(), [(0.0, 0.0, 0.02), (1.0, 0.0, -0.02)], [7, 8], 0.05)
        self.assertEqual(found, {0: 7})     # the cloth behind the second vertex does not cover it


if __name__ == "__main__":
    unittest.main()
