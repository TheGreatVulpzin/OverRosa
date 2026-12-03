"""Tests of tools/model_convert.py. Run: python -I tools/test_model_convert.py"""
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402

QUAD_OBJ = b"""# a square with texture coordinates
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f 1/1 2/2 3/3 4/4
"""


def pad4(data, fill=b"\0"):
    return data + fill * (-len(data) % 4)


def make_glb(positions, uvs=None, indices=None, index_type=5123, mutate=None, binary_override=None):
    """Build a GLB with one mesh. mutate(doc) may change the JSON before it is written."""
    binary = b""
    views = []
    accessors = []

    def add(body, kind, component, count, extra=None):
        nonlocal binary
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(body)})
        accessor = {"bufferView": len(views) - 1, "componentType": component, "count": count, "type": kind}
        if extra:
            accessor.update(extra)
        accessors.append(accessor)
        binary += pad4(body)
        return len(accessors) - 1

    attributes = {"POSITION": add(b"".join(struct.pack("<3f", *p) for p in positions), "VEC3", 5126, len(positions))}
    if uvs is not None:
        attributes["TEXCOORD_0"] = add(b"".join(struct.pack("<2f", *u) for u in uvs), "VEC2", 5126, len(uvs))
    primitive = {"attributes": attributes}
    if indices is not None:
        code = {5121: "B", 5123: "H", 5125: "I"}[index_type]
        primitive["indices"] = add(b"".join(struct.pack("<" + code, i) for i in indices), "SCALAR", index_type, len(indices))
    doc = {
        "asset": {"version": "2.0"},
        "meshes": [{"primitives": [primitive]}],
        "nodes": [{"mesh": 0}],
        "bufferViews": views,
        "accessors": accessors,
        "buffers": [{"byteLength": len(binary)}],
    }
    if mutate:
        mutate(doc)
    if binary_override is not None:
        binary = binary_override
    text = pad4(json.dumps(doc).encode("utf-8"), b" ")
    body = struct.pack("<II", len(text), mc.CHUNK_JSON) + text
    body += struct.pack("<II", len(binary), mc.CHUNK_BIN) + binary
    return struct.pack("<III", mc.GLB_MAGIC, 2, 12 + len(body)) + body


TRIANGLE = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
TRIANGLE_UV = [(0.0, 0.0), (1.0, 0.0), (0.0, 1.0)]


def parse(out):
    """Return (positions, triangles, texcoords, shading) from a CSMo version 2 file."""
    at, found = 8, {}
    while at < len(out):
        tag = out[at:at + 4]
        length = struct.unpack_from("<I", out, at + 4)[0]
        found[tag] = out[at + 8:at + 8 + length]
        at += 8 + length
    verts = [struct.unpack_from("<3f", found[b"VERT"], i * 12) for i in range(len(found[b"VERT"]) // 12)]
    tris = [struct.unpack_from("<3I", found[b"TRIS"], i * 12) for i in range(len(found[b"TRIS"]) // 12)]
    texc = [struct.unpack_from("<6f", found[b"TEXC"], i * 24) for i in range(len(found[b"TEXC"]) // 24)]
    shad = list(struct.unpack("<%di" % (len(found[b"SHAD"]) // 4), found[b"SHAD"])) if b"SHAD" in found else None
    return verts, tris, texc, shad


class ObjTests(unittest.TestCase):
    def test_quad_becomes_two_triangles(self):
        out, verts, tris = mc.convert(QUAD_OBJ, "a.obj")
        self.assertEqual((verts, tris), (4, 2))
        v, t, uv, shad = parse(out)
        self.assertEqual(t, [(0, 1, 2), (0, 2, 3)])
        self.assertEqual(uv[1], (0.0, 0.0, 1.0, 1.0, 0.0, 1.0))
        self.assertIsNone(shad)

    def test_negative_indices(self):
        data = b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n"
        out, verts, tris = mc.convert(data, "a.obj")
        self.assertEqual(parse(out)[1], [(0, 1, 2)])

    def test_missing_texture_coordinates_are_zero(self):
        out, _, _ = mc.convert(b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", "a.obj")
        self.assertEqual(parse(out)[2][0], (0.0,) * 6)

    def test_refusals(self):
        bad = [
            b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n",
            b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 1 2\n",
            b"v 0 0 nan\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
            b"v 0 0 inf\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
            b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2\n",
            b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1/x 2 3\n",
            b"v 0 0 0\n",
            b"v 0 0 1e99\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
        ]
        for data in bad:
            with self.assertRaises(mc.ConvertError, msg=data):
                mc.convert(data, "a.obj")

    def test_too_many_triangles(self):
        lines = ["v 0 0 0", "v 1 0 0", "v 0 1 0"] + ["f 1 2 3"] * (mc.MAX_TRIS + 1)
        with self.assertRaises(mc.ConvertError):
            mc.convert("\n".join(lines).encode(), "a.obj")

    def test_limit_is_exact(self):
        lines = ["v 0 0 0", "v 1 0 0", "v 0 1 0"] + ["f 1 2 3"] * mc.MAX_TRIS
        _, _, tris = mc.convert("\n".join(lines).encode(), "a.obj")
        self.assertEqual(tris, mc.MAX_TRIS)

    def test_too_many_vertices(self):
        lines = ["v %d 0 0" % i for i in range(mc.MAX_VERTS + 3)]
        lines += ["f %d %d %d" % (i + 1, i + 2, i + 3) for i in range(mc.MAX_VERTS + 1)]
        with self.assertRaises(mc.ConvertError):
            mc.convert("\n".join(lines).encode(), "a.obj")


class GlbTests(unittest.TestCase):
    def test_indexed_triangle(self):
        out, verts, tris = mc.convert(make_glb(TRIANGLE, TRIANGLE_UV, [0, 1, 2]), "a.glb")
        v, t, uv, _ = parse(out)
        self.assertEqual((verts, tris), (3, 1))
        self.assertEqual(t, [(0, 1, 2)])
        self.assertEqual(uv[0], (0.0, 0.0, 1.0, 0.0, 0.0, 1.0))

    def test_index_types(self):
        for index_type in (5121, 5123, 5125):
            out, _, tris = mc.convert(make_glb(TRIANGLE, None, [0, 1, 2], index_type), "a.glb")
            self.assertEqual(tris, 1)

    def test_no_indices(self):
        out, _, tris = mc.convert(make_glb(TRIANGLE + TRIANGLE), "a.glb")
        self.assertEqual(parse(out)[1], [(0, 1, 2), (3, 4, 5)])

    def test_refusals(self):
        def node_move(doc):
            doc["nodes"][0]["translation"] = [1, 0, 0]

        def node_scale(doc):
            doc["nodes"][0]["scale"] = [2, 2, 2]

        def node_matrix(doc):
            doc["nodes"][0]["matrix"] = [2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]

        def extension(doc):
            doc["extensionsRequired"] = ["KHR_draco_mesh_compression"]

        def uri(doc):
            doc["buffers"][0]["uri"] = "other.bin"

        def strip(doc):
            doc["meshes"][0]["primitives"][0]["mode"] = 5

        def sparse(doc):
            doc["accessors"][0]["sparse"] = {"count": 1}

        def count_big(doc):
            doc["accessors"][0]["count"] = 1000

        def bad_view(doc):
            doc["accessors"][0]["bufferView"] = 99

        def no_position(doc):
            doc["meshes"][0]["primitives"][0]["attributes"] = {}

        def second_buffer(doc):
            doc["bufferViews"][0]["buffer"] = 1

        for mutate in (node_move, node_scale, node_matrix, extension, uri, strip, sparse, count_big, bad_view, no_position,
                       second_buffer):
            with self.assertRaises(mc.ConvertError, msg=mutate.__name__):
                mc.convert(make_glb(TRIANGLE, TRIANGLE_UV, [0, 1, 2], mutate=mutate), "a.glb")

    def test_json_fields_of_a_wrong_type(self):
        def mesh_is_number(doc):
            doc["meshes"] = [1]

        def accessor_is_text(doc):
            doc["accessors"] = ["x"]

        def count_is_text(doc):
            doc["accessors"][0]["count"] = "3"

        def offset_is_text(doc):
            doc["bufferViews"][0]["byteOffset"] = "0"

        def stride_is_float(doc):
            doc["bufferViews"][0]["byteStride"] = 12.5

        def primitives_is_number(doc):
            doc["meshes"][0]["primitives"] = 5

        def nodes_is_text(doc):
            doc["nodes"] = "abc"

        def attributes_is_list(doc):
            doc["meshes"][0]["primitives"][0]["attributes"] = [1]

        def translation_is_text(doc):
            doc["nodes"][0]["translation"] = "x"

        def root_is_list(doc):
            doc.clear()

        for mutate in (mesh_is_number, accessor_is_text, count_is_text, offset_is_text, stride_is_float, primitives_is_number,
                       nodes_is_text, attributes_is_list, translation_is_text, root_is_list):
            with self.assertRaises(mc.ConvertError, msg=mutate.__name__):
                mc.convert(make_glb(TRIANGLE, TRIANGLE_UV, [0, 1, 2], mutate=mutate), "a.glb")

    def test_index_past_vertices(self):
        with self.assertRaises(mc.ConvertError):
            mc.convert(make_glb(TRIANGLE, None, [0, 1, 3]), "a.glb")

    def test_index_count_not_three(self):
        with self.assertRaises(mc.ConvertError):
            mc.convert(make_glb(TRIANGLE, None, [0, 1]), "a.glb")

    def test_short_buffer(self):
        with self.assertRaises(mc.ConvertError):
            mc.convert(make_glb(TRIANGLE, None, [0, 1, 2], binary_override=b"\0" * 8), "a.glb")

    def test_not_finite_position(self):
        with self.assertRaises(mc.ConvertError):
            mc.convert(make_glb([(float("nan"), 0, 0), (1, 0, 0), (0, 1, 0)], None, [0, 1, 2]), "a.glb")

    def test_bad_header(self):
        good = make_glb(TRIANGLE, None, [0, 1, 2])
        cases = [good[:10], good[:-4], b"XXXX" + good[4:], good[:8] + struct.pack("<I", len(good) + 4) + good[12:],
                 good + b"\0\0\0"]
        for data in cases:
            with self.assertRaises(mc.ConvertError):
                mc.convert(data, "a.glb")

    def test_every_cut_of_a_file_is_refused_or_converts(self):
        good = make_glb(TRIANGLE, TRIANGLE_UV, [0, 1, 2])
        for cut in range(len(good)):
            try:
                mc.convert(good[:cut], "a.glb")
            except mc.ConvertError:
                pass

    def test_every_changed_byte_is_refused_or_converts(self):
        good = bytearray(make_glb(TRIANGLE, TRIANGLE_UV, [0, 1, 2]))
        for i in range(len(good)):
            for value in (0x00, 0xFF, 0x7F):
                data = bytearray(good)
                data[i] = value
                try:
                    out, _, _ = mc.convert(bytes(data), "a.glb")
                    mc.read_csm2(out)
                except mc.ConvertError:
                    pass


class TransformTests(unittest.TestCase):
    def test_scale(self):
        out, _, _ = mc.convert(QUAD_OBJ, "a.obj", scale=2.0)
        self.assertEqual(parse(out)[0][2], (2.0, 2.0, 0.0))

    def test_bad_scale(self):
        for scale in (0.0, float("nan"), float("inf")):
            with self.assertRaises(mc.ConvertError):
                mc.convert(QUAD_OBJ, "a.obj", scale=scale)

    def test_axes_swap_keeps_the_winding(self):
        out, _, _ = mc.convert(QUAD_OBJ, "a.obj", axes="x,z,-y")
        self.assertEqual(parse(out)[1][0], (0, 1, 2))

    def test_mirror_reverses_the_winding(self):
        out, _, _ = mc.convert(QUAD_OBJ, "a.obj", axes="x,y,-z")
        v, t, uv, _ = parse(out)
        self.assertEqual(t[0], (0, 2, 1))
        self.assertEqual(uv[0][2:4], (1.0, 1.0))

    def test_bad_axes(self):
        for axes in ("x,y", "x,x,y", "a,b,c", "x,y,z,w"):
            with self.assertRaises(mc.ConvertError):
                mc.convert(QUAD_OBJ, "a.obj", axes=axes)

    def test_flip_v(self):
        out, _, _ = mc.convert(QUAD_OBJ, "a.obj", flip_v=True)
        self.assertEqual(parse(out)[2][0][1], 1.0)

    def test_smooth_adds_shading(self):
        out, _, _ = mc.convert(QUAD_OBJ, "a.obj", smooth=True)
        self.assertEqual(parse(out)[3], [-1, -1])

    def test_wrong_suffix(self):
        with self.assertRaises(mc.ConvertError):
            mc.convert(QUAD_OBJ, "a.fbx")


GOLDEN = bytes.fromhex(
    "43534d6f0200000056455254300000000000000000000000000000000000803f00000000000000000000803f0000803f00000000000000000000803f000000005452495318000000000000000100000002000000000000000200000003000000544558433000000000000000000000000000803f000000000000803f0000803f00000000000000000000803f0000803f000000000000803f"
)


class ReaderTests(unittest.TestCase):
    def test_golden_bytes(self):
        # The same bytes are in src/standalone/client_smoke_files.inc, where the client reads them.
        self.assertEqual(mc.convert(QUAD_OBJ, "a.obj")[0], GOLDEN)

    def good(self):
        return mc.convert(QUAD_OBJ, "a.obj")[0]

    def test_good_file(self):
        self.assertEqual(mc.read_csm2(self.good()), (4, 2))

    def test_unknown_chunk_is_skipped(self):
        data = self.good() + mc.chunk(b"BONE", b"\0" * 8)
        self.assertEqual(mc.read_csm2(data), (4, 2))

    def test_refusals(self):
        good = self.good()
        cases = {
            "version": good[:4] + struct.pack("<I", 1) + good[8:],
            "magic": b"XXXX" + good[4:],
            "two tags": good + mc.chunk(b"VERT", b"\0" * 12),
            "cut chunk": good[:-3],
            "short header": good + b"abc",
            "bad shading": good + mc.chunk(b"SHAD", struct.pack("<2i", 7, 0)),
            "shad size": good + mc.chunk(b"SHAD", struct.pack("<i", 0)),
            "norm size": good + mc.chunk(b"NORM", b"\0" * 12),
            "no tris": good[:8] + mc.chunk(b"VERT", b"\0" * 12),
            "big": good + b"\0" * (mc.MAX_FILE + 1),
        }
        for name, data in cases.items():
            with self.assertRaises(mc.ConvertError, msg=name):
                mc.read_csm2(data)

    def test_vertex_number_past_the_vertices(self):
        data = b"CSMo" + struct.pack("<I", 2) + mc.chunk(b"VERT", struct.pack("<3f", 0, 0, 0)) + mc.chunk(
            b"TRIS", struct.pack("<3I", 0, 0, 1))
        with self.assertRaises(mc.ConvertError):
            mc.read_csm2(data)


class CommandLineTests(unittest.TestCase):
    def test_round_trip_on_disk(self):
        import tempfile
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "a.obj"
            target = Path(folder) / "a.csm"
            source.write_bytes(QUAD_OBJ)
            self.assertEqual(mc.main([str(source), str(target)]), 0)
            self.assertEqual(mc.main(["--check", str(target)]), 0)
            self.assertEqual(mc.main([str(source), str(Path(folder) / "b.csm"), "--scale", "0"]), 1)
            self.assertFalse((Path(folder) / "b.csm").exists())
            self.assertEqual(mc.main([str(Path(folder) / "missing.obj"), str(target)]), 1)


if __name__ == "__main__":
    unittest.main()
