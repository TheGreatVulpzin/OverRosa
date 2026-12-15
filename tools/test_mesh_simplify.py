"""Tests of tools/mesh_simplify.py. Run: python -I tools/test_mesh_simplify.py"""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mesh_simplify as ms  # noqa: E402


def grid(side, wave=0.0):
    """A square of side x side cells, two triangles for each. The texture coordinate of a corner is its place on the square."""
    places = [(x / side, wave * math.sin(x * 0.7) * math.cos(y * 0.7), y / side) for y in range(side + 1) for x in range(side + 1)]
    tris, uvs = [], []
    for y in range(side):
        for x in range(side):
            a, b, c, d = y * (side + 1) + x, y * (side + 1) + x + 1, (y + 1) * (side + 1) + x + 1, (y + 1) * (side + 1) + x
            for t in ((a, b, c), (a, c, d)):
                tris.append(t)
                uvs.append(tuple((places[i][0], places[i][2]) for i in t))
    return places, tris, uvs


def sphere(rings, segments):
    places = [(0.0, 1.0, 0.0)]
    for r in range(1, rings):
        phi = math.pi * r / rings
        for s in range(segments):
            theta = 2 * math.pi * s / segments
            places.append((math.sin(phi) * math.cos(theta), math.cos(phi), math.sin(phi) * math.sin(theta)))
    places.append((0.0, -1.0, 0.0))
    tris = []
    for s in range(segments):
        tris.append((0, 1 + s, 1 + (s + 1) % segments))
    for r in range(rings - 2):
        for s in range(segments):
            a = 1 + r * segments + s
            b = 1 + r * segments + (s + 1) % segments
            c = a + segments
            d = b + segments
            tris.append((a, c, b))
            tris.append((b, c, d))
    last = len(places) - 1
    for s in range(segments):
        a = 1 + (rings - 2) * segments + s
        b = 1 + (rings - 2) * segments + (s + 1) % segments
        tris.append((last, b, a))
    # The triangles above are wound inward: turn them so each one looks away from the middle.
    tris = [(t[0], t[2], t[1]) for t in tris]
    uvs = [tuple((places[i][0] * 0.5 + 0.5, places[i][1] * 0.5 + 0.5) for i in t) for t in tris]
    return places, tris, uvs


def volume(places, tris):
    total = 0.0
    for t in tris:
        a, b, c = (places[i] for i in t)
        total += ms.dot(a, ms.cross(b, c)) / 6.0
    return total


class SimplifyTests(unittest.TestCase):
    def test_flat_grid_reaches_the_target(self):
        places, tris, uvs = grid(30)
        out_places, out_tris, out_uvs = ms.simplify(places, tris, uvs, 100)
        self.assertLessEqual(len(out_tris), 140)
        self.assertGreater(len(out_tris), 50)
        self.assertEqual(len(out_tris), len(out_uvs))

    def test_the_border_of_a_grid_stays(self):
        places, tris, uvs = grid(20)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 60)
        xs = [p[0] for p in out_places]
        zs = [p[2] for p in out_places]
        self.assertAlmostEqual(min(xs), 0.0)
        self.assertAlmostEqual(max(xs), 1.0)
        self.assertAlmostEqual(min(zs), 0.0)
        self.assertAlmostEqual(max(zs), 1.0)
        corners = {(0.0, 0.0), (1.0, 0.0), (0.0, 1.0), (1.0, 1.0)}
        self.assertTrue(corners <= {(round(p[0], 6), round(p[2], 6)) for p in out_places})

    def test_a_flat_surface_keeps_its_texture(self):
        places, tris, uvs = grid(24)
        out_places, out_tris, out_uvs = ms.simplify(places, tris, uvs, 80)
        worst = 0.0
        for t, uv in zip(out_tris, out_uvs):
            for i, corner in zip(t, uv):
                worst = max(worst, abs(corner[0] - out_places[i][0]), abs(corner[1] - out_places[i][2]))
        self.assertLess(worst, 1.0e-9)

    def test_a_curved_grid_keeps_the_shape(self):
        places, tris, uvs = grid(30, wave=0.05)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 400)
        self.assertLessEqual(len(out_tris), 520)  # may stop above the target: the area guard
        ys = [p[1] for p in out_places]
        self.assertGreater(max(ys) - min(ys), 0.05)

    def test_a_sphere_keeps_its_volume(self):
        places, tris, uvs = sphere(24, 32)
        before = volume(places, tris)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 300)
        after = volume(out_places, out_tris)
        self.assertLessEqual(len(out_tris), 600)  # a sphere loses area when it gets coarser, so it stops above the target
        self.assertGreater(after / before, 0.85)
        self.assertLess(after / before, 1.05)

    def test_no_triangle_turns_over(self):
        places, tris, uvs = sphere(20, 28)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 200)
        # a closed sphere with all triangles turned out has a positive volume, and each triangle looks away from the middle
        for t in out_tris:
            a, b, c = (out_places[i] for i in t)
            n = ms.cross(ms.sub(b, a), ms.sub(c, a))
            middle = ((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3)
            self.assertGreater(ms.dot(n, middle), 0.0)

    def test_a_seam_keeps_both_islands(self):
        # two squares side by side with the same places on the edge between them but a different texture on each side
        places, tris, uvs = grid(12)
        # The island of a triangle is the side of its middle, so the places on the line x = 0.5 hold two texture coordinates.
        uvs = [tuple((u + (2.0 if sum(places[i][0] for i in t) / 3 > 0.5 else 0.0), v) for (u, v) in uv) for t, uv in zip(tris, uvs)]
        out_places, out_tris, out_uvs = ms.simplify(places, tris, uvs, 70)
        left = right = 0
        for t, uv in zip(out_tris, out_uvs):
            cx = sum(out_places[i][0] for i in t) / 3
            island = sum(c[0] for c in uv) / 3 >= 1.5
            if cx < 0.45:
                left += 1
                self.assertFalse(island)
            if cx > 0.55:
                right += 1
                self.assertTrue(island)
        self.assertGreater(left, 0)
        self.assertGreater(right, 0)

    def test_each_place_of_the_result_is_a_place_of_the_input(self):
        places, tris, uvs = sphere(12, 16)
        out_places, out_tris, out_uvs, origin = ms.simplify_origin(places, tris, uvs, 80)
        self.assertEqual(len(origin), len(out_places))
        for place, source in zip(out_places, origin):
            self.assertEqual(place, places[source])
        self.assertEqual(len(set(origin)), len(origin))

    def test_weld_origin_names_the_first_place(self):
        places, tris, first = ms.weld_origin([(0, 0, 0), (1, 0, 0), (0, 0, 0), (0, 1, 0)], [(0, 1, 3), (2, 1, 3)])
        self.assertEqual(len(places), 3)
        self.assertEqual(first, [0, 1, 3])
        self.assertEqual(tris, [(0, 1, 2), (0, 1, 2)])

    def test_weld_merges_places_at_one_point(self):
        places = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
        welded, tris = ms.weld(places, [(0, 1, 3), (2, 3, 1)])
        self.assertEqual(len(welded), 3)
        self.assertEqual(tris[0][0], tris[1][0])

    def test_the_reduction_stops_when_the_surface_loses_area(self):
        places, tris, uvs = sphere(24, 32)
        before = sum(ms.length(ms.cross(ms.sub(places[b], places[a]), ms.sub(places[c], places[a]))) / 2 for a, b, c in tris)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 10)
        area = sum(ms.length(ms.cross(ms.sub(out_places[b], out_places[a]), ms.sub(out_places[c], out_places[a]))) / 2 for a, b, c in out_tris)
        self.assertGreater(len(out_tris), 10)
        self.assertGreaterEqual(area, before * (1.0 - 1.1 * ms.MAX_AREA_LOSS))  # the last collapse may cross the limit by a little

    def test_a_flat_square_goes_to_two_triangles(self):
        places, tris, uvs = grid(20)
        self.assertEqual(len(ms.simplify(places, tris, uvs, 2)[1]), 2)

    def test_a_small_mesh_is_not_changed(self):
        places, tris, uvs = grid(2)
        out_places, out_tris, _ = ms.simplify(places, tris, uvs, 100)
        self.assertEqual(len(out_tris), len(tris))


if __name__ == "__main__":
    unittest.main()
