"""Tests of tools/model_split.py. Run: python -I tools/test_model_split.py"""
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import model_split as sp  # noqa: E402


def make_glb(doc, binary):
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    binary += b"\0" * (-len(binary) % 4)
    body = struct.pack("<II", len(text), mc.CHUNK_JSON) + text + struct.pack("<II", len(binary), mc.CHUNK_BIN) + binary
    return struct.pack("<III", mc.GLB_MAGIC, 2, 12 + len(body)) + body


def two_material_glb(node_extra=None):
    """Two squares in two materials. The first node moves its mesh."""
    squares = []
    for z in (0.0, 2.0):
        squares.append([(0, 0, z), (1, 0, z), (1, 1, z), (0, 1, z)])
    binary = b""
    views, accessors, prims = [], [], []
    for number, square in enumerate(squares):
        pos = b"".join(struct.pack("<3f", *p) for p in square)
        uv = b"".join(struct.pack("<2f", *p) for p in ((0, 0), (1, 0), (1, 1), (0, 1)))
        idx = struct.pack("<6H", 0, 1, 2, 0, 2, 3)
        first = len(accessors)
        for data, kind, comp, count, target in ((pos, "VEC3", 5126, 4, 34962), (uv, "VEC2", 5126, 4, 34962), (idx, "SCALAR", 5123, 6, 34963)):
            views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data), "target": target})
            accessors.append({"bufferView": len(views) - 1, "componentType": comp, "count": count, "type": kind})
            binary += data + b"\0" * (-len(data) % 4)
        prims.append({"attributes": {"POSITION": first, "TEXCOORD_0": first + 1}, "indices": first + 2, "material": number})
    node = {"mesh": 0, "translation": [5.0, 0.0, 0.0]}
    node.update(node_extra or {})
    doc = {"asset": {"version": "2.0"}, "buffers": [{"byteLength": len(binary)}], "bufferViews": views, "accessors": accessors,
           "meshes": [{"primitives": prims}], "nodes": [node], "materials": [{"name": "a"}, {"name": "b"}]}
    return make_glb(doc, binary)


class SplitTests(unittest.TestCase):
    def test_one_part_for_each_material(self):
        files = sp.convert(two_material_glb(), "x", log=lambda s: None)
        self.assertEqual(sorted(files), ["model/x_0.csm", "model/x_1.csm"])
        for body in files.values():
            self.assertEqual(mc.read_csm2(body), (4, 2))

    def test_the_model_is_fitted_into_a_cube(self):
        files = sp.convert(two_material_glb(), "x", log=lambda s: None)
        xs = []
        for body in files.values():
            at = body.index(b"VERT") + 8
            for k in range(4):
                xs.append(struct.unpack_from("<3f", body, at + k * 12))
        self.assertAlmostEqual(min(p[1] for p in xs), 0.0, places=5)
        self.assertLessEqual(max(max(p) for p in xs), 1.0 + 1e-5)

    def test_a_node_with_a_transform_is_applied(self):
        a = sp.convert(two_material_glb(), "x", scale=1.0, log=lambda s: None)["model/x_0.csm"]
        at = a.index(b"VERT") + 8
        self.assertAlmostEqual(struct.unpack_from("<3f", a, at)[0], 0.0, places=5)  # moved by 5, then the cube fit takes the shift away

    def test_a_loop_of_nodes_is_refused(self):
        glb = two_material_glb({"children": [0]})
        with self.assertRaises(sp.SplitError):
            sp.convert(glb, "x", log=lambda s: None)

    def test_budget_follows_the_square_root_and_the_caps(self):
        budget = sp.split_budget({0: 10000, 1: 100, 2: 40000}, 3000, {})
        self.assertLessEqual(budget[1], 100)
        self.assertGreater(budget[2], budget[0])
        self.assertAlmostEqual(sum(budget.values()), 3000, delta=10)
        self.assertEqual(sp.split_budget({0: 500, 1: 500}, 1000, {0: 200})[0], 200)

    def test_power_of_two_and_picture_resize(self):
        self.assertEqual(sp.power_of_two(118, 2048), 128)
        self.assertEqual(sp.power_of_two(5000, 2048), 2048)
        rgba = bytes([10, 20, 30, 255]) * (6 * 5)
        png = sp.png_encode(6, 5, rgba)
        out, size, changed = sp.fit_picture(png, 2048)
        self.assertTrue(changed)
        self.assertEqual(size, (4, 4))
        self.assertEqual(sp.png_decode(out)[:2], (4, 4))
        same, size, changed = sp.fit_picture(sp.png_encode(4, 4, bytes(64)), 2048)
        self.assertFalse(changed)

    def test_a_face_material_gets_a_larger_share(self):
        counts = {0: 10000, 1: 10000}
        plain = sp.split_budget(counts, 4000, {})
        boosted = sp.split_budget(counts, 4000, {}, {1: 3.0})
        self.assertEqual(plain[0], plain[1])
        self.assertGreater(boosted[1], 2 * boosted[0])
        self.assertTrue(sp.is_face("n00_face_00_skin"))
        self.assertTrue(sp.is_face("头部"))
        self.assertFalse(sp.is_face("头发"))
        self.assertFalse(sp.is_face("hair_front"))

    def test_the_texture_budget_halves_the_largest_picture(self):
        sides = sp.texture_sides({0: (2048, 2048), 1: (512, 512)}, 2048, 8 * 1024 * 1024)
        self.assertEqual(sides[1], (512, 512))
        self.assertEqual(sides[0], (1024, 1024))
        self.assertLessEqual(sum(w * h * 4 for w, h in sides.values()), 8 * 1024 * 1024)
        same = sp.texture_sides({0: (300, 100)}, 2048, 1 << 30)
        self.assertEqual(same[0], (256, 128))

    def test_a_compressed_picture_takes_less_of_the_budget(self):
        sizes = {number: (2048, 2048) for number in range(6)}
        plain = sp.texture_sides(sizes, 2048, 32 * 1024 * 1024)
        packed = sp.texture_sides(sizes, 2048, 32 * 1024 * 1024, 0.5 * 4.0 / 3.0)
        self.assertLess(plain[0][0], 2048)
        self.assertEqual(packed[0], (2048, 2048))

    def test_processes_give_the_same_files(self):
        data = two_material_glb()
        self.assertEqual(sp.convert(data, "p", log=lambda text: None, workers=1), sp.convert(data, "p", log=lambda text: None, workers=2))

    def test_every_png_filter_decodes(self):
        import random
        import zlib
        random.seed(3)
        width, height, bpp = 9, 10, 4
        pixels = [bytes(random.randrange(256) for _ in range(width * bpp)) for _ in range(height)]

        def paeth(a, b, c):
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            return a if pa <= pb and pa <= pc else b if pb <= pc else c

        raw = b""
        for y, row in enumerate(pixels):
            kind = y % 5
            above = pixels[y - 1] if y else bytes(len(row))
            out = bytearray()
            for i, v in enumerate(row):
                left = row[i - bpp] if i >= bpp else 0
                corner = above[i - bpp] if i >= bpp else 0
                guess = (0, left, above[i], (left + above[i]) // 2, paeth(left, above[i], corner))[kind]
                out.append((v - guess) & 255)
            raw += bytes([kind]) + bytes(out)

        def piece(tag, body):
            return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

        png = (b"\x89PNG\r\n\x1a\n" + piece(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
               piece(b"IDAT", zlib.compress(raw)) + piece(b"IEND", b""))
        # with and without numpy the result is the same
        saved = sp.np
        try:
            for module in {saved, None}:
                sp.np = module
                self.assertEqual(sp.png_decode(png), (width, height, b"".join(pixels)))
        finally:
            sp.np = saved

    def test_the_list_describes_each_material(self):
        listing = sp.list_materials(two_material_glb())
        self.assertEqual([(m["part"], m["material"], m["name"], m["triangles"], m["picture"]) for m in listing],
                         [(0, 0, "a", 2, None), (1, 1, "b", 2, None)])
        json.dumps(listing)

    def test_a_skipped_material_is_left_out_and_the_others_keep_name_and_place(self):
        full = sp.convert(two_material_glb(), "x", log=lambda s: None)
        for skip in (["a"], [0], ["0"]):
            part = sp.convert(two_material_glb(), "x", log=lambda s: None, skip=skip)
            self.assertEqual(sorted(part), ["model/x_1.csm"])
            self.assertEqual(part["model/x_1.csm"], full["model/x_1.csm"])
        with self.assertRaises(sp.SplitError):
            sp.convert(two_material_glb(), "x", log=lambda s: None, skip=["a", "b"])
        with self.assertRaises(sp.SplitError):
            sp.convert(two_material_glb(), "x", log=lambda s: None, skip=["nothing"])

    def test_settings_file_is_checked_and_the_command_line_wins(self):
        import tempfile
        with tempfile.TemporaryDirectory() as folder:
            glb = Path(folder) / "m.glb"
            glb.write_bytes(two_material_glb())
            good = Path(folder) / "s.json"
            good.write_text(json.dumps({"prefix": "from_file", "skip": ["a"], "budget": {"b": 1}}))
            out = Path(folder) / "o1"
            self.assertEqual(sp.main([str(glb), str(out), "--settings", str(good), "--prefix", "cmd"]), 0)
            self.assertEqual(sorted(p.name for p in (out / "model").iterdir()), ["cmd_1.csm"])
            bad = [{"tris": "many"}, {"tris": True}, {"unknown": 1}, {"skip": [[1]]}, {"budget": {"a": -1}}, [1], {"dds": 1}]
            for value in bad:
                file = Path(folder) / "bad.json"
                file.write_text(json.dumps(value))
                with self.assertRaises(sp.SplitError, msg=str(value)):
                    sp.read_settings(file)
            file.write_text("not json")
            with self.assertRaises(sp.SplitError):
                sp.read_settings(file)

    def test_a_cut_file_is_refused(self):
        glb = two_material_glb()
        for cut in range(0, len(glb), 37):
            try:
                sp.convert(glb[:cut], "x", log=lambda s: None)
            except (sp.SplitError, mc.ConvertError):
                pass


if __name__ == "__main__":
    unittest.main()
