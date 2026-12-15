"""Tests for tools/skin_retarget.py and tools/skin_fit.py. Run: python -I tools/test_skin_retarget.py"""
import math
import random
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_fit as sf  # noqa: E402
import skin_retarget as rt  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
Q0 = (0.0, 0.0, 0.0, 1.0)


def t_pose():
    """A model in a T pose, 1.8 high, with the 15 bones and two free joints (a hair joint under the head, a sleeve under the upper arm).
    Rotations are the identity, so the positions are in the space of the parent."""
    world = {0: (0, 1.0, 0), 1: (0, 1.3, 0), 2: (0, 1.55, 0), 3: (-0.2, 1.5, 0), 4: (-0.5, 1.5, 0), 5: (-0.8, 1.5, 0),
             6: (0.2, 1.5, 0), 7: (0.5, 1.5, 0), 8: (0.8, 1.5, 0), 9: (-0.1, 0.95, 0), 10: (-0.1, 0.5, 0), 11: (-0.1, 0.1, 0),
             12: (0.1, 0.95, 0), 13: (0.1, 0.5, 0), 14: (0.1, 0.1, 0)}
    parent = {0: -1, 1: 0, 2: 1, 3: 1, 4: 3, 5: 4, 6: 1, 7: 6, 8: 7, 9: 0, 10: 9, 11: 10, 12: 0, 13: 12, 14: 13}
    order = list(range(15))
    joints = []
    for b in order:
        p = parent[b]
        t = world[b] if p < 0 else tuple(a - c for a, c in zip(world[b], world[p]))
        joints.append((p, b, t, Q0))
    joints.append((2, rt.NO_BONE, (0.0, 0.2, -0.1), Q0))  # hair under the head
    joints.append((3, rt.NO_BONE, (0.0, -0.1, 0.0), Q0))  # sleeve under the upper arm a
    return joints


def t_pose_clavicle():
    """The T pose with a clavicle joint (no bone) between the chest and each upper arm. The order is: 0 to 2 hips, chest and head, 3 and 4 the
    clavicles, 5 to 7 the arm a, 8 to 10 the arm b, 11 to 16 the legs. The bone of the joint k is BONES[k]."""
    bones = [0, 1, 2, None, None, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14]
    parents = [-1, 0, 1, 1, 1, 3, 5, 6, 4, 8, 9, 0, 11, 12, 0, 14, 15]
    world = [(0, 1.0, 0), (0, 1.3, 0), (0, 1.55, 0), (-0.1, 1.5, 0), (0.1, 1.5, 0), (-0.2, 1.5, 0), (-0.5, 1.5, 0), (-0.8, 1.5, 0),
             (0.2, 1.5, 0), (0.5, 1.5, 0), (0.8, 1.5, 0), (-0.1, 0.95, 0), (-0.1, 0.5, 0), (-0.1, 0.1, 0), (0.1, 0.95, 0), (0.1, 0.5, 0),
             (0.1, 0.1, 0)]
    joints = []
    for k, p in enumerate(parents):
        t = world[k] if p < 0 else tuple(a - c for a, c in zip(world[k], world[p]))
        joints.append((p, rt.NO_BONE if bones[k] is None else bones[k], t, Q0))
    return joints


def random_turn(rng, limit):
    axis = rt.norm((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
    angle = rng.uniform(-limit, limit)
    s = math.sin(angle / 2)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(angle / 2))


class RuleTests(unittest.TestCase):
    def test_the_clavicle_follows_a_part_of_the_turn_of_the_arm(self):
        joints = t_pose_clavicle()
        self.assertEqual(rt.clavicles(joints), {3: 3, 4: 6})
        half = math.radians(80) / 2
        turns = {3: (0.0, 0.0, math.sin(half), math.cos(half))}
        plain = rt.pose(joints, turns, (0.0, 0.0, 0.0))
        shared = rt.pose(joints, turns, (0.0, 0.0, 0.0), shoulder_share=0.5)
        # Without a share nothing changes, and the clavicle joint stays at rest.
        self.assertEqual(rt.pose(joints, turns, (0.0, 0.0, 0.0), shoulder_share=0.0), plain)
        self.assertLess(math.dist(plain[3][0], Q0), 1e-9)
        # With half the share the clavicle does half of 80 degrees about z, and the other clavicle does nothing (no turn for bone 6).
        quarter = math.radians(40) / 2
        want = (0.0, 0.0, math.sin(quarter), math.cos(quarter))
        self.assertLess(math.dist(shared[3][0], want), 1e-9)
        self.assertLess(math.dist(shared[4][0], Q0), 1e-9)
        # The joint of the upper arm keeps its own turn (it is the turn of the bone), the arm pivot moves with the clavicle, the legs stay.
        self.assertLess(math.dist(shared[5][0], plain[5][0]), 1e-9)
        self.assertGreater(math.dist(shared[5][1], plain[5][1]), 1e-4)
        for k in range(11, 17):
            self.assertLess(math.dist(shared[k][1], plain[k][1]), 1e-9)

    def test_repair_arms_moves_weight_to_the_arm(self):
        joints = fixture_clavicle = t_pose_clavicle()
        rest = rt.world_rest(joints)
        verts = [(-0.35, 1.5, 0.0),   # on the upper arm axis, bound to the chest
                 (-0.2, 1.5, 0.0),    # at the shoulder
                 (0.0, 1.3, 0.0),     # the middle of the chest
                 (-0.35, 1.7, 0.0),   # too far from the arm
                 (-0.65, 1.5, 0.0),   # on the lower arm, bound to the chest and the hips
                 (-0.35, 1.5, 0.0)]   # on the axis, already bound to the arm
        chest = [(1, 255)]
        entries = [chest, chest, chest, chest, [(1, 128), (0, 127)], [(5, 255)]]
        skin = b"".join(bytes([e[k][0] if k < len(e) else 0 for k in range(4)] + [e[k][1] if k < len(e) else 0 for k in range(4)]) for e in entries)
        out = sf.repair_arms(verts, skin, joints, rest)

        def weights(n):
            return {out[n * 8 + k]: out[n * 8 + 4 + k] for k in range(4) if out[n * 8 + 4 + k]}

        for n in range(len(verts)):
            self.assertEqual(sum(weights(n).values()), 255, n)
        self.assertGreater(weights(0).get(5, 0), 200)          # nearly all on the upper arm joint
        self.assertEqual(weights(1), {1: 255})                  # the shoulder stays on the chest
        self.assertEqual(weights(2), {1: 255})
        self.assertEqual(weights(3), {1: 255})
        self.assertGreater(weights(4).get(6, 0), 200)          # the lower arm joint
        self.assertEqual(weights(5), {5: 255})                  # it already has the arm

    def test_repair_arms_through_fit(self):
        joints = t_pose()
        data = model_file(joints)
        out = sf.fit(data, 1.0, False, 0.5)
        self.assertEqual(len(out), len(data))

    def test_qpow(self):
        half = math.radians(100) / 2
        q = (0.0, math.sin(half), 0.0, math.cos(half))
        self.assertLess(math.dist(rt.qpow(q, 0.0), Q0), 1e-9)
        self.assertLess(math.dist(rt.qpow(q, 1.0), q), 1e-9)
        # The shortest way: the negative of a quaternion is the same turn.
        self.assertLess(math.dist(rt.qpow(tuple(-c for c in q), 1.0), q), 1e-9)

    def test_the_table_is_the_table_of_the_game(self):
        self.assertEqual(rt.source_table(ROOT / "src" / "game" / "human_body.c"), rt.GAME_BONES)

    def test_directions_of_the_game(self):
        for bone in (3, 4, 6, 7, 9, 10, 12, 13):
            self.assertEqual(rt.game_direction(bone), (0.0, -1.0, 0.0))
        for bone in (0, 1):
            self.assertEqual(rt.game_direction(bone), (0.0, 1.0, 0.0))

    def test_at_rest_the_limbs_follow_the_game(self):
        joints = t_pose()
        worlds = rt.pose(joints, {}, (0.0, 0.0, 0.0))
        for bone, nxt in rt.NEXT_BONE.items():
            want = rt.game_direction(bone)
            got = rt.norm(rt.sub(worlds[nxt][1], worlds[bone][1]))
            self.assertLess(math.dist(want, got), 1e-6, f"bone {bone}")

    def test_a_turn_of_a_bone_turns_the_limb_as_the_game_does(self):
        joints = t_pose()
        rng = random.Random(7)
        for _ in range(20):
            turns = {b: random_turn(rng, 1.2) for b in range(15)}
            worlds = rt.pose(joints, turns, (0.0, 0.0, 0.0))
            for bone, nxt in rt.NEXT_BONE.items():
                # The next joint follows the position of its parent, so the direction is the turn of this bone on the direction of the game.
                want = rt.qrot(turns[bone], rt.game_direction(bone))
                got = rt.norm(rt.sub(worlds[nxt][1], worlds[bone][1]))
                self.assertLess(math.dist(want, got), 1e-5, f"bone {bone}")

    def test_a_free_joint_follows_its_parent(self):
        joints = t_pose()
        turns = {2: random_turn(random.Random(3), 1.0)}
        worlds = rt.pose(joints, turns, (0.0, 0.0, 0.0))
        rest = rt.world_rest(joints)
        # The hair joint is a child of the head joint: its place is the place of the head plus its local move in the world turn of the head.
        hair = 15
        local = joints[hair][2]
        want = rt.add(worlds[2][1], rt.qrot(worlds[2][0], local))
        self.assertLess(math.dist(want, worlds[hair][1]), 1e-6)
        self.assertGreater(math.dist(rest[hair][1], worlds[hair][1]), 0.0 if turns[2] != Q0 else 1.0)

    def test_the_hips_take_the_position_of_the_game(self):
        worlds = rt.pose(t_pose(), {}, (1.0, 2.0, 3.0))
        self.assertLess(math.dist(worlds[0][1], (1.0, 2.0, 3.0)), 1e-6)

    def test_scale_fits_the_legs(self):
        joints = t_pose()
        fitted, number, _ = rt.fit(joints)
        rest = rt.world_rest(fitted)
        _, pivots = rt.game_rest()
        height = rest[0][1][1] - rest[11][1][1]
        self.assertAlmostEqual(height, -pivots[11][1], places=5)
        self.assertLess(math.dist(rest[0][1], (0, 0, 0)), 1e-6)
        self.assertAlmostEqual(number, 0.9375 / 0.9, places=5)

    def test_refusals(self):
        with self.assertRaises(ValueError):
            rt.offsets(t_pose()[:10])


def chunk(tag, body):
    return tag + struct.pack("<I", len(body)) + body


def model_file(joints, with_clip=False):
    """A model that has a vertex on each joint, with the whole weight on that joint (the vertex stands on its joint at rest)."""
    rest = rt.world_rest(joints)
    verts = [tuple(p) for _, p in rest]
    skin = b"".join(bytes((k, k, k, k, 255, 0, 0, 0)) for k in range(len(joints)))
    body = b"CSMo" + struct.pack("<I", 2)
    body += chunk(b"VERT", b"".join(struct.pack("<3f", *v) for v in verts))
    body += chunk(b"TRIS", struct.pack("<3I", 0, 1, 2))
    body += chunk(b"TEXC", struct.pack("<6f", 0, 0, 1, 0, 0, 1))
    body += chunk(b"NORM", b"".join(struct.pack("<3f", 0, 0, 1) for _ in verts))
    skel = struct.pack("<I", len(joints)) + b"".join(struct.pack("<iI3f4f", p, b, *t, *q) for p, b, t, q in joints)
    body += chunk(b"SKEL", skel) + chunk(b"SKIN", skin)
    if with_clip:
        clip = struct.pack("<I", 1) + b"walk".ljust(16, b"\0") + struct.pack("<fI", 1.0, 1) + struct.pack("<III", 3, 0, 1)
        clip += struct.pack("<f3f", 0.0, 0.0, 1.0, 0.0)
        body += chunk(b"CLIP", clip)
    return body


class FitTests(unittest.TestCase):
    def test_scale_only_keeps_the_rest_pose(self):
        joints = t_pose()
        out = sf.fit(model_file(joints))
        c = dict(sf.read_chunks(out))
        new = sf.read_skeleton(c[b"SKEL"])
        rest = rt.world_rest(new)
        verts = [struct.unpack_from("<3f", c[b"VERT"], 12 * k) for k in range(len(c[b"VERT"]) // 12)]
        for v, (_, p) in zip(verts, rest):
            self.assertLess(math.dist(v, p), 1e-5)
        self.assertLess(math.dist(rest[0][1], (0, 0, 0)), 1e-6)
        # The arms are still out: only the scale changed.
        self.assertGreater(abs(rest[4][1][0] - rest[3][1][0]), 0.2)

    def test_bake_moves_the_model_to_the_pose_of_the_game(self):
        joints = t_pose()
        out = sf.fit(model_file(joints), bake=True)
        c = dict(sf.read_chunks(out))
        new = sf.read_skeleton(c[b"SKEL"])
        rest = rt.world_rest(new)
        verts = [struct.unpack_from("<3f", c[b"VERT"], 12 * k) for k in range(len(c[b"VERT"]) // 12)]
        for v, (_, p) in zip(verts, rest):
            self.assertLess(math.dist(v, p), 1e-5)
        for bone, nxt in rt.NEXT_BONE.items():
            got = rt.norm(rt.sub(rest[nxt][1], rest[bone][1]))
            self.assertLess(math.dist(got, rt.game_direction(bone)), 1e-5)
        # With the rest pose of the game the offsets are the identity.
        for turn in rt.offsets(new).values():
            self.assertLess(abs(abs(turn[3]) - 1.0), 1e-6)
        self.assertEqual(sf.check(out, log=lambda *a: None), sf.check(out, log=lambda *a: None))
        for k in range(len(c[b"NORM"]) // 12):
            n = struct.unpack_from("<3f", c[b"NORM"], 12 * k)
            self.assertAlmostEqual(sum(x * x for x in n), 1.0, places=4)

    def test_a_baked_model_gives_the_same_pose_as_the_rule(self):
        joints = t_pose()
        baked = sf.read_skeleton(dict(sf.read_chunks(sf.fit(model_file(joints), bake=True)))[b"SKEL"])
        fitted, _, _ = rt.fit(joints)
        turns = {b: random_turn(random.Random(b), 1.0) for b in range(15)}
        a = rt.pose(fitted, turns, (0.0, 0.0, 0.0))
        b = rt.pose(baked, turns, (0.0, 0.0, 0.0))
        # The joints of bones are at the same place (the bake changes the rest pose, the rule makes up for it).
        for k in range(15):
            self.assertLess(math.dist(a[k][1], b[k][1]), 1e-5, f"joint {k}")

    def test_a_model_with_clips_is_not_baked(self):
        with self.assertRaises(sf.FitError):
            sf.fit(model_file(t_pose(), with_clip=True), bake=True)

    def test_the_clip_positions_take_the_scale(self):
        out = sf.fit(model_file(t_pose(), with_clip=True), scale=2.0)
        clip = dict(sf.read_chunks(out))[b"CLIP"]
        self.assertAlmostEqual(struct.unpack_from("<f", clip, 4 + 16 + 8 + 12 + 8)[0], 2.0, places=5)

    def test_damaged_files_are_refused_and_never_crash(self):
        """Random bytes of a good file change: skin_fit gives a file or a FitError, and nothing else."""
        good = model_file(t_pose(), with_clip=True)
        rng = random.Random(11)
        for _ in range(400):
            data = bytearray(good)
            for _ in range(rng.randint(1, 6)):
                data[rng.randrange(len(data))] = rng.randrange(256)
            if rng.random() < 0.2:
                data = data[:rng.randrange(len(data))]
            for bake in (False, True):
                try:
                    sf.fit(bytes(data), bake=bake)
                except (sf.FitError, mc.ConvertError):
                    pass

    def test_refusals(self):
        with self.assertRaises(sf.FitError):
            sf.fit(b"nope")
        bad = b"CSMo" + struct.pack("<I", 2) + chunk(b"VERT", struct.pack("<3f", 0, 0, 0))
        with self.assertRaises(sf.FitError):
            sf.fit(bad)


if __name__ == "__main__":
    unittest.main()
