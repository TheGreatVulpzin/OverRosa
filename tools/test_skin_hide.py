"""Tests for tools/skin_hide.py. Run: python -I tools/test_skin_hide.py"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_hide as sh  # noqa: E402
import skin_shrink as ss  # noqa: E402


def chunks_of(verts, tris):
    return [(b"VERT", b"".join(struct.pack("<3f", *v) for v in verts)),
            (b"TRIS", b"".join(struct.pack("<3I", *t) for t in tris)),
            (b"TEXC", b"".join(struct.pack("<6f", *([float(i)] * 6)) for i in range(len(tris)))),
            (b"SHAD", b"".join(struct.pack("<i", i) for i in range(len(tris)))),
            (b"NORM", b"".join(struct.pack("<3f", 0, 0, 1) for _ in verts)),
            (b"SKIN", b"".join(bytes((i, 0, 0, 0, 255, 0, 0, 0)) for i in range(len(verts)))),
            (b"SKEL", b"keep me")]


class HideTests(unittest.TestCase):
    def test_a_covered_triangle_goes_with_its_data(self):
        verts = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (5, 5, 0), (6, 5, 0)]
        tris = [(0, 1, 2), (1, 2, 3), (2, 3, 4)]
        out, deleted, gone = sh.remove_triangles(chunks_of(verts, tris), {0, 1, 2})
        body = dict(out)
        self.assertEqual((deleted, gone), (1, 1))   # only the first triangle has three covered corners; its vertex 0 is used by nothing else
        self.assertEqual(len(body[b"TRIS"]), 24)
        self.assertEqual(len(body[b"TEXC"]), 48)
        self.assertEqual(len(body[b"SHAD"]), 8)
        self.assertEqual(body[b"SKEL"], b"keep me")
        # The texture coordinates of the kept triangles are the ones of triangles 1 and 2.
        self.assertEqual(struct.unpack_from("<f", body[b"TEXC"], 0)[0], 1.0)

    def test_unused_vertices_go_and_the_indices_follow(self):
        verts = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (5, 5, 0), (6, 5, 0), (5, 6, 0)]
        tris = [(0, 1, 2), (3, 4, 5)]
        out, deleted, gone = sh.remove_triangles(chunks_of(verts, tris), {0, 1, 2})
        body = dict(out)
        self.assertEqual((deleted, gone), (1, 3))
        self.assertEqual(struct.unpack("<3I", body[b"TRIS"]), (0, 1, 2))
        self.assertEqual(len(body[b"VERT"]), 36)
        self.assertEqual(body[b"SKIN"][0], 3)       # the skin of the old vertex 3 is now the first

    def test_bad_files_are_refused(self):
        verts = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        with self.assertRaises(ss.ShrinkError):
            sh.remove_triangles(chunks_of(verts, [(0, 1, 9)]), set())
        broken = chunks_of(verts, [(0, 1, 2)])
        broken[2] = (b"TEXC", b"\0" * 5)
        with self.assertRaises(ss.ShrinkError):
            sh.remove_triangles(broken, set())


if __name__ == "__main__":
    unittest.main()
