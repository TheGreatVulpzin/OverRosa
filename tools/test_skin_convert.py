"""Tests for tools/skin_convert.py. Run: python -I tools/test_skin_convert.py"""
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_convert as sc  # noqa: E402


def pad4(data, fill=b"\0"):
    return data + fill * (-len(data) % 4)


def make_glb(names=("hips", "spine"), vrm=False, animate=True, mutate=None):
    """A strip of 4 vertices on two joints. Joint 1 is a child of joint 0 and sits one unit above it."""
    binary = b""
    views, accessors = [], []

    def add(body, kind, component, count, extra=None):
        nonlocal binary
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(body)})
        binary += pad4(body)
        accessor = {"bufferView": len(views) - 1, "componentType": component, "count": count, "type": kind}
        accessor.update(extra or {})
        accessors.append(accessor)
        return len(accessors) - 1

    pos = [(0, 0, 0), (1, 0, 0), (0, 2, 0), (1, 2, 0)]
    p = add(b"".join(struct.pack("<3f", *v) for v in pos), "VEC3", 5126, 4, {"min": [0, 0, 0], "max": [1, 2, 0]})
    uv = add(b"".join(struct.pack("<2f", 0, 0) for _ in pos), "VEC2", 5126, 4)
    joints = add(b"".join(bytes((0, 1, 0, 0) if i >= 2 else (0, 0, 0, 0)) for i in range(4)), "VEC4", 5121, 4)
    weights = add(b"".join(struct.pack("<4f", *(((0.25, 0.75, 0, 0) if i >= 2 else (1, 0, 0, 0)))) for i in range(4)), "VEC4", 5126, 4)
    idx = add(struct.pack("<6H", 0, 1, 2, 2, 1, 3), "SCALAR", 5123, 6)
    inv = add(struct.pack("<16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1) +
              struct.pack("<16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1), "MAT4", 5126, 2)
    nodes = [{"name": names[0], "children": [1]}, {"name": names[1], "translation": [0, 1, 0]},
             {"name": "body", "mesh": 0, "skin": 0}]
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, 2]}], "nodes": nodes,
           "meshes": [{"primitives": [{"attributes": {"POSITION": p, "TEXCOORD_0": uv, "JOINTS_0": joints, "WEIGHTS_0": weights}, "indices": idx}]}],
           "skins": [{"joints": [0, 1], "inverseBindMatrices": inv}], "accessors": accessors, "bufferViews": views,
           "buffers": [{"byteLength": len(binary)}]}
    if animate:
        t = add(struct.pack("<2f", 0.0, 1.0), "SCALAR", 5126, 2)
        half = 0.70710678
        r = add(struct.pack("<8f", 0, 0, 0, 1, 0, 0, half, half), "VEC4", 5126, 2)
        doc["animations"] = [{"name": "Wave", "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}],
                              "samplers": [{"input": t, "output": r}]}]
    if vrm:
        doc["extensions"] = {"VRMC_vrm": {"humanoid": {"humanBones": {"hips": {"node": 0}, "spine": {"node": 1}}}}}
    doc["buffers"][0]["byteLength"] = len(binary)
    if mutate is not None:
        mutate(doc)
    js = pad4(json.dumps(doc).encode(), b" ")
    body = struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(binary), 0x004E4942) + binary
    return struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body


def chunks(out):
    at, found = 8, {}
    while at < len(out):
        tag = out[at:at + 4]
        size = struct.unpack_from("<I", out, at + 4)[0]
        found[tag] = out[at + 8:at + 8 + size]
        at += 8 + size
    assert at == len(out)
    return found


class Tests(unittest.TestCase):
    def test_skin_and_clip(self):
        c = chunks(sc.convert(make_glb(), vrm=False) if False else sc.convert(make_glb()))
        skel = c[b"SKEL"]
        self.assertEqual(struct.unpack_from("<I", skel)[0], 2)
        self.assertEqual(struct.unpack_from("<iI", skel, 4), (-1, 0))
        parent, bone = struct.unpack_from("<iI", skel, 40)
        self.assertEqual(parent, 0)
        self.assertEqual(bone, 1)
        self.assertAlmostEqual(struct.unpack_from("<3f", skel, 48)[1], 1.0, 5)
        skin = c[b"SKIN"]
        self.assertEqual(len(skin), 32)
        for v in range(4):
            self.assertEqual(sum(skin[v * 8 + 4:v * 8 + 8]), 255)
        self.assertEqual(skin[2 * 8:2 * 8 + 2], bytes((1, 0)))  # the heavier joint first
        clip = c[b"CLIP"]
        self.assertEqual(struct.unpack_from("<I", clip)[0], 1)
        self.assertEqual(clip[4:8], b"wave")
        self.assertAlmostEqual(struct.unpack_from("<f", clip, 20)[0], 1.0, 5)

    def test_no_clips(self):
        self.assertNotIn(b"CLIP", chunks(sc.convert(make_glb(), clips=False)))
        self.assertNotIn(b"CLIP", chunks(sc.convert(make_glb(animate=False))))

    def test_no_bones_is_free(self):
        skel = chunks(sc.convert(make_glb(), use_bones=False))[b"SKEL"]
        self.assertEqual(struct.unpack_from("<I", skel, 8)[0], sc.NO_BONE)

    def test_bones_file(self):
        skel = chunks(sc.convert(make_glb(names=("root", "mid")), bones_text="root=hips\nmid=chest\n"))[b"SKEL"]
        self.assertEqual(struct.unpack_from("<I", skel, 8)[0], 0)
        self.assertEqual(struct.unpack_from("<I", skel, 44)[0], 1)

    def test_vrm_names(self):
        skel = chunks(sc.convert(make_glb(names=("a", "b"), vrm=True)))[b"SKEL"]
        self.assertEqual(struct.unpack_from("<I", skel, 8)[0], 0)
        self.assertEqual(struct.unpack_from("<I", skel, 44)[0], 1)

    def test_axes_map(self):
        skel = chunks(sc.convert(make_glb(), axes="x,z,-y"))[b"SKEL"]
        self.assertAlmostEqual(struct.unpack_from("<3f", skel, 48)[2], -1.0, 5)

    def test_split_parts_share_the_skeleton(self):
        import model_split as ms
        files = ms.convert(make_glb(), "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory())
        c = chunks(files["model/p_0.csm"])
        self.assertEqual(struct.unpack_from("<I", c[b"SKEL"])[0], 2)
        self.assertEqual(len(c[b"SKIN"]), len(c[b"VERT"]) // 12 * 8)
        for v in range(len(c[b"SKIN"]) // 8):
            self.assertEqual(sum(c[b"SKIN"][v * 8 + 4:v * 8 + 8]), 255)
        self.assertIn(b"CLIP", c)

    def test_spring_chunk_from_vrm(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRM": {"secondaryAnimation": {"boneGroups": [{"bones": [1], "stiffiness": 9.0, "dragForce": 0.25, "gravityPower": 2.0}]}}}

        data = make_glb(names=("a", "b"), mutate=groups)
        c = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[]))["model/p_0.csm"])
        count, n, stiffness, drag, gravity, mask, first, second, colliders = struct.unpack_from("<IIfffIIII", c[b"SPRG"])
        self.assertEqual((count, n, first, second, mask, colliders), (1, 2, 0, 1, 0, 0))
        self.assertEqual((stiffness, drag, gravity), (4.0, 0.25, 2.0))
        # A word that no root name has leaves the chain out, and no word writes no chunk.
        other = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=["tail", "only"]))["model/p_0.csm"])
        self.assertNotIn(b"SPRG", other)
        # Without "only" a rule that matches nothing leaves the chain in, with the numbers of the file.
        kept = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=["tail"]))["model/p_0.csm"])
        self.assertEqual(struct.unpack_from("<IIf", kept[b"SPRG"])[2], 4.0)
        plain = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory())["model/p_0.csm"])
        self.assertNotIn(b"SPRG", plain)

    def test_colliders_from_vrm(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRM": {"secondaryAnimation": {
                "colliderGroups": [{"node": 0, "colliders": [{"offset": {"x": 0, "y": 0.5, "z": 0}, "radius": 0.2}]}],
                "boneGroups": [{"bones": [1], "stiffiness": 1.0, "dragForce": 0.4, "gravityPower": 0.0, "colliderGroups": [0]}]}}}

        c = chunks(ms.convert(make_glb(names=("a", "b"), mutate=groups), "p", total=100, log=lambda *a: None,
                              skin=sc.split_plan_factory(spring=[]))["model/p_0.csm"])
        body = c[b"SPRG"]
        count, n, _, _, _, mask, first, second, colliders = struct.unpack_from("<IIfffIIII", body)
        joint, ox, oy, oz, radius = struct.unpack_from("<I4f", body, 36)
        self.assertEqual((count, n, mask, colliders, joint), (1, 2, 1, 1, 0))
        self.assertGreater(oy, 0.0)
        self.assertGreater(radius, 0.0)
        self.assertEqual(len(body), 36 + 20)

    def test_vrm1_capsule_is_some_spheres(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRMC_springBone": {
                "colliders": [{"node": 0, "shape": {"capsule": {"offset": {"x": 0, "y": 0, "z": 0}, "radius": 0.1, "tail": {"x": 0, "y": 1, "z": 0}}}}],
                "colliderGroups": [{"colliders": [0]}],
                "springs": [{"joints": [{"node": 1, "stiffness": 1, "dragForce": 0.5, "gravityPower": 0}], "colliderGroups": [0]}]}}

        c = chunks(ms.convert(make_glb(names=("a", "b"), mutate=groups), "p", total=100, log=lambda *a: None,
                              skin=sc.split_plan_factory(spring=[]))["model/p_0.csm"])
        body = c[b"SPRG"]
        mask, colliders = struct.unpack_from("<II", body, 20)[0], struct.unpack_from("<I", body, 32)[0]
        self.assertGreaterEqual(colliders, 2)
        self.assertEqual(mask, (1 << colliders) - 1)

    def test_spring_file_for_a_model_that_is_not_vrm(self):
        import model_split as ms
        text = "# a comment\n[collider body]\nnode = a\noffset = 0, 0.5, 0\nradius = 0.2\n[chain c]\njoints = b\nstiffness = 2\ncolliders = body\n"
        data = make_glb(names=("a", "b"))
        c = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[], spring_text=text))["model/p_0.csm"])
        count, n, stiffness, _, _, mask, first, second, colliders = struct.unpack_from("<IIfffIIII", c[b"SPRG"])
        self.assertEqual((count, n, stiffness, mask, colliders), (1, 2, 2.0, 1, 1))
        by_root = "[chain c]\nroot = b\n"
        c2 = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[], spring_text=by_root))["model/p_0.csm"])
        self.assertEqual(struct.unpack_from("<II", c2[b"SPRG"])[0], 1)
        for bad in ("[chain]\n", "[wheel x]\n", "stiffness = 1\n", "[chain c]\njoints = nothing\n", "[chain c]\nstiffness = 1\n",
                    "[chain c]\njoints = b\ncolliders = none\n", "[collider x]\nnode = a\nradius = big\n", "[collider x]\nnode = a\nradius = 1\noffset = 1, 2\n"):
            with self.assertRaises(sc.SkinError):
                sc.spring_file_roots(ms.read_document(data)[0], bad)

    def test_rules_of_a_file_change_the_vrm_numbers(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRM": {"secondaryAnimation": {"boneGroups": [{"bones": [1], "stiffiness": 1.0, "dragForce": 0.4, "gravityPower": 0.0}]}}}

        data = make_glb(names=("a", "b"), mutate=groups)
        rule = "[rule b]\ngravity = 5\nstiffness = 0.5\n"
        c = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[], spring_text=rule))["model/p_0.csm"])
        _, _, stiffness, drag, gravity = struct.unpack_from("<IIfff", c[b"SPRG"])
        self.assertEqual((stiffness, round(drag, 3), gravity), (0.5, 0.4, 5.0))
        self.assertEqual(sc.spring_file_rules("[rule x]\ndrag = 0.1\n"), ["x=-,0.1,-"])
        with self.assertRaises(sc.SkinError):
            sc.spring_file_rules("[rule x]\nspeed = 3\n")

    def test_a_rule_adds_a_collider(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRM": {"secondaryAnimation": {"boneGroups": [{"bones": [1], "stiffiness": 1.0, "dragForce": 0.4, "gravityPower": 0.0}]}}}

        data = make_glb(names=("a", "b"), mutate=groups)
        text = "[collider skirt]\nnode = a\nradius = 0.2\n[rule b]\ncolliders = skirt\n"
        c = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[], spring_text=text))["model/p_0.csm"])
        _, _, stiffness, drag, gravity, mask, first, second, colliders = struct.unpack_from("<IIfffIIII", c[b"SPRG"])
        self.assertEqual((stiffness, mask, colliders), (1.0, 1, 1))
        with self.assertRaises(sc.SkinError):
            sc.spring_file_roots(ms.read_document(data)[0], "[rule b]\ncolliders = nothing\n", rules_only=True)

    def test_a_joint_with_a_bone_does_not_move(self):
        import model_split as ms

        def groups(doc):
            doc["extensions"] = {"VRMC_vrm": {"humanoid": {"humanBones": {"hips": {"node": 0}, "spine": {"node": 1}}}},
                                 "VRMC_springBone": {"springs": [{"joints": [{"node": 1, "stiffness": 1, "dragForce": 0.5, "gravityPower": 0}]}]}}

        data = make_glb(names=("a", "b"), mutate=groups)
        c = chunks(ms.convert(data, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory(spring=[]))["model/p_0.csm"])
        self.assertNotIn(b"SPRG", c)

    def test_clamp(self):
        self.assertEqual(sc.clamp(9, 0, 4), 4)
        self.assertEqual(sc.clamp(-1, 0, 4), 0)
        self.assertEqual(sc.clamp("x", 0, 4), 0)
        self.assertEqual(sc.clamp(float("nan"), 0, 4), 0)

    def test_verify_reads_back_the_files(self):
        import tempfile
        import model_split as ms
        import skin_verify
        glb = make_glb()
        files = ms.convert(glb, "p", total=100, log=lambda *a: None, skin=sc.split_plan_factory())
        with tempfile.TemporaryDirectory() as folder:
            for name, data in files.items():
                path = Path(folder) / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            lines = []
            self.assertTrue(skin_verify.verify(glb, folder, log=lines.append, image_folder=str(Path(folder) / "img")))
            self.assertTrue((Path(folder) / "img" / "skeleton_pose_front.png").exists())
            # A skeleton that was changed after the conversion must fail the rest pose check.
            model = Path(folder) / "model" / "p_0.csm"
            data = bytearray(model.read_bytes())
            at = data.find(b"SKEL") + 8 + 4 + 36 + 8
            data[at:at + 4] = struct.pack("<f", 5.0)
            model.write_bytes(bytes(data))
            self.assertFalse(skin_verify.verify(glb, folder, log=lambda *a: None))

    def test_a_wrong_field_is_refused_and_never_crashes(self):
        """Every field of the JSON takes odd values in turn: the tool gives a file or a SkinError, and nothing else."""
        import model_split as ms
        odd = [None, "x", -1, 1e30, [], {}, [1, 2], True, 2 ** 40]

        def paths(node, prefix=()):
            yield prefix
            if isinstance(node, dict):
                for key, value in node.items():
                    yield from paths(value, prefix + (key,))
            elif isinstance(node, list):
                for index, value in enumerate(node):
                    yield from paths(value, prefix + (index,))

        base = {}
        make_glb(mutate=lambda doc: base.update(doc))
        count = 0
        for path in paths(base):
            if not path:
                continue
            for value in odd:
                def change(doc, path=path, value=value):
                    at = doc
                    for key in path[:-1]:
                        at = at[key]
                    at[path[-1]] = value
                count += 1
                try:
                    sc.convert(make_glb(mutate=change))
                except sc.SkinError:
                    pass
                try:
                    ms.convert(make_glb(mutate=change), "p", total=50, log=lambda *a: None, skin=sc.split_plan_factory())
                except (sc.SkinError, ms.SplitError, mc.ConvertError):
                    pass
        self.assertGreater(count, 200)

    def test_refusals(self):
        with self.assertRaises(sc.SkinError):
            sc.convert(b"not a glb")
        with self.assertRaises(sc.SkinError):
            sc.convert(make_glb(), skin_index=3)
        with self.assertRaises(sc.SkinError):
            sc.convert(make_glb(), bones_text="x=elbow")
        with self.assertRaises(sc.SkinError):
            sc.convert(make_glb(), axes="x,x,y")

    def test_names_of_other_tools(self):
        self.assertEqual(sc.generic_bone("mixamorig:Hips"), "hips")
        self.assertEqual(sc.generic_bone("mixamorig:LeftUpLeg"), ("upper_leg", "l"))
        self.assertEqual(sc.generic_bone("thigh.R"), ("upper_leg", "r"))
        self.assertEqual(sc.generic_bone("J_Bip_L_UpperArm"), ("upper_arm", "l"))
        self.assertIsNone(sc.generic_bone("hair_01"))


if __name__ == "__main__":
    unittest.main()
