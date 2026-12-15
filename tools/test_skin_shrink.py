"""Tests for tools/skin_shrink.py. Run: python -I tools/test_skin_shrink.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_shrink as ss  # noqa: E402


class ShrinkTests(unittest.TestCase):
    def test_covered_vertices_move_inward_and_the_others_stay(self):
        verts = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (2.0, 0.0, 0.0), (3.0, 0.0, 0.0)]
        normals = [(0.0, 0.0, 1.0)] * 4
        # Cloth lies over the first vertex (outside, along the normal), behind the second (inside), and far from the third.
        cloth = [(0.0, 0.0, 0.02), (1.0, 0.0, -0.02), (9.0, 9.0, 9.0), (3.0, 0.0, 0.0)]
        out, moved = ss.shrink(verts, normals, {3}, cloth, 0.03, 0.08)
        self.assertEqual(moved, 1)
        self.assertAlmostEqual(out[0][2], -0.03)
        self.assertEqual(out[1], verts[1])      # the cloth is on the inner side: not covered
        self.assertEqual(out[2], verts[2])      # no cloth near
        self.assertEqual(out[3], verts[3])      # frozen (the head)

    def test_a_vertex_does_not_cover_itself(self):
        verts = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0)]
        out, moved = ss.shrink(verts, [(0.0, 0.0, 1.0)] * 2, set(), verts, 0.03, 0.08)
        self.assertEqual(moved, 0)
        self.assertEqual(out, verts)

    def test_bad_numbers_are_refused(self):
        with self.assertRaises(ss.ShrinkError):
            ss.run("a", ["b"], "c", amount=1.0)
        with self.assertRaises(ss.ShrinkError):
            ss.run("a", ["b"], "c", radius=0.0)


if __name__ == "__main__":
    unittest.main()
