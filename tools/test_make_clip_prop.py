"""Tests for tools/make_clip_prop.py. Run: python -I tools/test_make_clip_prop.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_clip_prop as m  # noqa: E402
import skin_fit as sf  # noqa: E402


class ClipPropTests(unittest.TestCase):
    def test_the_file_has_the_chunks_and_a_good_skeleton(self):
        chunks = dict(sf.read_chunks(m.build()))
        self.assertEqual(set(chunks), {b"VERT", b"TRIS", b"TEXC", b"SHAD", b"SKEL", b"SKIN", b"CLIP"})
        self.assertEqual(len(sf.read_skeleton(chunks[b"SKEL"])), 2)
        self.assertEqual(len(chunks[b"SKIN"]), 8 * 8)

    def test_the_clip_is_named_idle_and_has_one_track(self):
        clip = dict(sf.read_chunks(m.build()))[b"CLIP"]
        self.assertEqual(clip[4:20].rstrip(b"\0"), b"idle")
        self.assertEqual(int.from_bytes(clip[24:28], "little"), 1)

    def test_the_length_is_the_argument(self):
        import struct
        clip = dict(sf.read_chunks(m.build(3.5)))[b"CLIP"]
        self.assertAlmostEqual(struct.unpack_from("<f", clip, 20)[0], 3.5, places=4)


if __name__ == "__main__":
    unittest.main()
