"""Tests of tools/movement_compare.py."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import movement_compare as mc  # noqa: E402

HEADER = "period_ms," + ",".join(mc.COLUMNS) + "\n"


def log(directory, name, rows):
    """rows: tuples of (x, y, z, vx, vy, vz, ground)."""
    path = os.path.join(directory, name)
    with open(path, "w", newline="") as handle:
        handle.write(HEADER)
        for r in rows:
            handle.write("16.6," + ",".join(str(v) for v in r) + "\n")
    return path


def walk_and_jump(scale=1.0, shift=0.0):
    """Walks 20 frames, jumps for 10 frames (apex 1.0), walks 10 more."""
    rows = []
    x = 5.0
    for i in range(40):
        x += 0.1 * scale
        jumping = 20 <= i < 30
        y = 2.0 + (1.0 * (1 - ((i - 25) / 5.0) ** 2) if jumping else 0.0)
        rows.append((x + shift, y, 3.0, 0.1 * scale, 0.0, 0.0, 0 if jumping else 1))
    return rows


class CompareTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def run_main(self, a, b, *extra):
        pa = log(self.dir.name, "a.csv", a)
        pb = log(self.dir.name, "b.csv", b)
        return mc.main([pa, pb, "--skip", "0", *extra])

    def test_same_run_passes(self):
        self.assertEqual(self.run_main(walk_and_jump(), walk_and_jump()), 0)

    def test_tiny_error_passes(self):
        self.assertEqual(self.run_main(walk_and_jump(), walk_and_jump(shift=0.001)), 0)

    def test_position_error_fails(self):
        self.assertEqual(self.run_main(walk_and_jump(), walk_and_jump(shift=0.5)), 1)

    def test_slower_walk_fails(self):
        self.assertEqual(self.run_main(walk_and_jump(), walk_and_jump(scale=0.9)), 1)

    def test_air_time_fails(self):
        b = walk_and_jump()
        b[30] = b[30][:6] + (0,)
        b[31] = b[31][:6] + (0,)
        b[32] = b[32][:6] + (0,)
        self.assertEqual(self.run_main(walk_and_jump(), b), 1)

    def test_no_human_is_an_error(self):
        self.assertEqual(self.run_main([(0, 0, 0, 0, 0, 0, 0)] * 5, walk_and_jump()), 2)

    def test_missing_columns_is_an_error(self):
        path = os.path.join(self.dir.name, "old.csv")
        with open(path, "w") as handle:
            handle.write("period_ms\n16.6\n")
        self.assertEqual(mc.main([path, path]), 2)

    def test_skip_leaves_out_the_first_frames(self):
        a = walk_and_jump()
        b = walk_and_jump()
        b[0] = (99.0, 99.0, 99.0, 0, 0, 0, 1)
        pa, pb = log(self.dir.name, "a.csv", a), log(self.dir.name, "b.csv", b)
        self.assertEqual(mc.main([pa, pb, "--skip", "1", "--max-percent", "100"]), 0)

    def test_percent_apart(self):
        self.assertEqual(mc.percent_apart(0, 0), 0.0)
        self.assertAlmostEqual(mc.percent_apart(100, 99), 1.0)


if __name__ == "__main__":
    unittest.main()
