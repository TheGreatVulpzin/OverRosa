"""Tests for tools/skin_hits.py. Run: python -I tools/test_skin_hits.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_hits as sh  # noqa: E402
import skin_retarget as rt  # noqa: E402


def skin_of(*joints):
    out = bytearray()
    for j in joints:
        out += bytes([j, 0, 0, 0, 255, 0, 0, 0])
    return bytes(out)


class HitTests(unittest.TestCase):
    JOINTS = [(-1, 0, None, None), (0, rt.NO_BONE, None, None), (0, 1, None, None)]

    def test_a_joint_with_no_bone_follows_its_parent(self):
        self.assertEqual(sh.bone_owner(self.JOINTS), [0, 0, 1])

    def test_the_radius_holds_most_of_the_vertices(self):
        points = [(0.1 * k, 0, 0) for k in range(11)]        # a line, 1 unit long, owned by bone 1
        values, missing = sh.radii([(points, skin_of(*[2] * 11))], self.JOINTS)
        self.assertAlmostEqual(values[1], 0.5, places=1)
        self.assertIn(5, missing)
        self.assertEqual(values[5], sh.BASE_RADIUS[5])

    def test_the_radius_stays_in_the_limits(self):
        far = [(0, 0, 0), (10, 0, 0)] * 5
        small = [(0, 0, 0)] * 4
        v1, _ = sh.radii([(far, skin_of(*[2] * 10))], self.JOINTS)
        v2, _ = sh.radii([(small, skin_of(*[0] * 4))], self.JOINTS)
        self.assertEqual(v1[1], sh.HIT_MAX)
        self.assertEqual(v2[0], sh.HIT_MIN)

    def test_a_vertex_with_a_joint_that_is_not_there_is_skipped(self):
        values, missing = sh.radii([([(0, 0, 0)], skin_of(9))], self.JOINTS)
        self.assertEqual(len(missing), 15)


if __name__ == "__main__":
    unittest.main()
