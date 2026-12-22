"""Fit a skinned model file (CSMo version 2 with SKEL and SKIN) to the human of the game (slice S5c).

Usage:
  python -I tools/skin_fit.py <in.csm> <out.csm> [--scale auto|NUMBER] [--bake-pose] [--repair-arms [RADIUS]]
  python -I tools/skin_fit.py <in.csm> --check

What it does (the rule is in tools/skin_retarget.py):
  * It scales the model so that its legs have the length of the legs of the game, and puts the hips joint at the origin. --scale NUMBER
    gives the number by hand, and --scale 1 keeps the size.
  * With --bake-pose it also moves the model to the rest pose of the game (the arms down, as the game has them) with the weights of the
    skin, and writes that pose as the rest pose of the skeleton. Use it when the model is only for this body, or when a tool or a
    reader that is not the client needs the model already in the pose of the game. Without it the file keeps the rest pose that its author
    made, and the client turns each bone by a fixed offset (this is the default way, and the clips of the model stay true).
    A model that has a CLIP chunk cannot be baked, because its clips were made for the old rest pose.
  * --repair-arms moves weight to the arm joints for the vertices near an arm. A model that was made for a pose with the arms away from the
    body often leaves the cloth of the shoulder and the sleeve on the chest, so it tears when the arm goes up. For each vertex of the torso (the hips or the chest hold at least half of its weight) near the axis
    of an arm (shoulder, elbow, wrist) the arm joint gets the share a * r, where r falls from 1 on the axis to 0 at RADIUS (a part of the
    length of the upper arm, default 0.5) and a rises from 0 at the shoulder to 1 at 30 percent of the upper arm. Weight that the vertex
    already has on the joints of the arm counts first. Nothing changes at the shoulder, so the chest stays on the chest.
  * --check prints the offsets of the 15 bones, the scale, and whether the rest pose already has the limbs along the directions of the game.

It reads the file as data. It never runs anything in it.
"""
import argparse
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_retarget as rt  # noqa: E402


MAX_JOINTS = 256
MAX_COORD = 1024.0
MAX_EXTENT = 8.0   # MEDIA_SKIN_MAX_EXTENT in src/common/media_check.h


class FitError(ValueError):
    pass


def read_chunks(data):
    """[(tag, body)] of a CSMo version 2 file, in order."""
    if len(data) < 8 or data[:4] != b"CSMo" or struct.unpack_from("<I", data, 4)[0] != 2:
        raise FitError("the file is not a CSMo file of version 2")
    at, out = 8, []
    while at < len(data):
        if len(data) - at < 8:
            raise FitError("a chunk header goes past the end of the file")
        size = struct.unpack_from("<I", data, at + 4)[0]
        if size > len(data) - at - 8:
            raise FitError("a chunk goes past the end of the file")
        out.append((data[at:at + 4], data[at + 8:at + 8 + size]))
        at += 8 + size
    return out


def read_skeleton(body):
    """The joints of a SKEL chunk, with the rules of src/common/media_check.c: every count, parent and number is checked."""
    if len(body) < 4:
        raise FitError("the SKEL chunk is too short")
    count = struct.unpack_from("<I", body)[0]
    if count < 1 or count > MAX_JOINTS or len(body) != 4 + 36 * count:
        raise FitError("the SKEL chunk has a wrong number of joints or a wrong size")
    joints = []
    seen = set()
    for i in range(count):
        parent, bone, *rest = struct.unpack_from("<iI3f4f", body, 4 + 36 * i)
        if parent < -1 or parent >= i or (i == 0 and parent != -1):
            raise FitError("a joint has a parent that does not come before it")
        if bone != rt.NO_BONE:
            if bone >= 15 or bone in seen:
                raise FitError("a joint has a bone that does not exist or comes twice")
            seen.add(bone)
        if not all(math.isfinite(v) and abs(v) <= MAX_COORD for v in rest[:3]) or not all(math.isfinite(v) for v in rest[3:]):
            raise FitError("a joint has a number that is not finite or too far")
        length = math.sqrt(sum(v * v for v in rest[3:]))
        if not 0.98 <= length * length <= 1.02:
            raise FitError("a joint has a rotation that is not a unit quaternion")
        joints.append((parent, bone, tuple(rest[:3]), tuple(rest[3:])))
    return joints


def write_skeleton(joints):
    out = bytearray(struct.pack("<I", len(joints)))
    for parent, bone, t, q in joints:
        out += struct.pack("<iI3f4f", parent, bone, *t, *q)
    return bytes(out)


def extent(vert):
    """The longest distance between two vertices along one axis, from the bytes of a VERT chunk."""
    count = len(vert) // 12
    if count == 0:
        return 0.0
    points = [struct.unpack_from("<3f", vert, 12 * k) for k in range(count)]
    return max(max(p[a] for p in points) - min(p[a] for p in points) for a in range(3))


def check(data, log=print):
    chunks = dict(read_chunks(data))
    if b"SKEL" not in chunks:
        raise FitError("the file has no SKEL chunk")
    if b"VERT" in chunks and extent(chunks[b"VERT"]) > MAX_EXTENT:
        log(f"warning: the model is larger than the limit of its size ({MAX_EXTENT} along one axis): the client refuses it, scale it down")
    joints = read_skeleton(chunks[b"SKEL"])
    turns = rt.offsets(joints)
    log(f"scale to the legs of the game: {rt.leg_scale(joints):.4f}")
    worst = 0.0
    for bone in sorted(turns):
        angle = 2.0 * math.degrees(math.acos(min(1.0, abs(turns[bone][3]))))
        log(f"  bone {bone}: offset of {angle:.1f} degrees")
        worst = max(worst, angle)
    log("the rest pose already has the pose of the game" if worst < 0.01 else f"the rest pose differs from the game by up to {worst:.1f} degrees")
    return worst


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def closest_on_chain(point, chain):
    """(u, distance) of the nearest point of a chain of points. u counts the segments: 0 at the first point, 1 at the second, and so on."""
    best = (0.0, float("inf"))
    for k in range(len(chain) - 1):
        a, b = chain[k], chain[k + 1]
        ab = rt.sub(b, a)
        length2 = rt.dot(ab, ab)
        t = 0.0 if length2 < 1e-12 else min(max(rt.dot(rt.sub(point, a), ab) / length2, 0.0), 1.0)
        d = math.dist(point, rt.add(a, tuple(c * t for c in ab)))
        if d < best[1]:
            best = (k + t, d)
    return best


def repair_arms(verts, skin, joints, rest, radius=0.5):
    """The skin bytes with weight moved to the arm joints near each arm (see the text at the top). joints and rest: the skeleton and its world rest."""
    where = rt.bone_joints(joints)
    owner = []
    for parent, bone, _, _ in joints:
        owner.append(bone if bone != rt.NO_BONE else (owner[parent] if parent >= 0 else None))
    arms = []
    for first in (3, 6):
        if all(b in where for b in (first, first + 1, first + 2)):
            chain = [rest[where[b]][1] for b in (first, first + 1, first + 2)]
            upper = math.dist(chain[0], chain[1])
            if upper > 1e-6:
                arms.append((chain, [where[first], where[first + 1], where[first + 2]],
                             {k for k, o in enumerate(owner) if o in (first, first + 1, first + 2)}, upper))
    out = bytearray(skin)
    for n, v in enumerate(verts):
        weights = {}
        for slot in range(4):
            w = skin[n * 8 + 4 + slot]
            if w:
                weights[skin[n * 8 + slot]] = weights.get(skin[n * 8 + slot], 0.0) + w / 255.0
        changed = False
        # Only cloth of the torso: the hair and the head must not follow an arm.
        if sum(w for j, w in weights.items() if owner[j] in (0, 1)) < 0.5:
            continue
        for chain, targets, subtree, upper in arms:
            u, d = closest_on_chain(v, chain)
            share = min(1.0, d / (radius * upper))
            along = 1.0 if u >= 0.3 else smooth(u / 0.3)
            want = (1.0 - smooth(share)) * along
            have = sum(w for j, w in weights.items() if j in subtree)
            if want <= have + 1e-6:
                continue
            target = targets[min(int(u), 2)]
            other = 1.0 - have
            scale = (1.0 - want) / other if other > 1e-9 else 0.0
            for j in list(weights):
                if j not in subtree:
                    weights[j] *= scale
            weights[target] = weights.get(target, 0.0) + (want - have)
            changed = True
        if not changed:
            continue
        top = sorted(weights.items(), key=lambda item: -item[1])[:4]
        total = sum(w for _, w in top)
        values = [int(w / total * 255.0 + 0.5) for _, w in top]
        values[0] += 255 - sum(values)
        for slot in range(4):
            out[n * 8 + slot] = top[slot][0] if slot < len(top) else 0
            out[n * 8 + 4 + slot] = values[slot] if slot < len(top) else 0
    return bytes(out)


def fit(data, scale=None, bake=False, repair=None):
    """The bytes of the fitted file. repair: the radius for repair_arms, or None."""
    chunks = read_chunks(data)
    tags = [t for t, _ in chunks]
    if b"SKEL" not in tags or b"SKIN" not in tags or b"VERT" not in tags:
        raise FitError("the file needs the chunks VERT, SKEL and SKIN")
    body = dict(chunks)
    joints = read_skeleton(body[b"SKEL"])
    if bake and b"CLIP" in tags:
        raise FitError("a model with clips cannot be baked: its clips were made for the rest pose that the bake changes")
    try:
        fitted, number, _ = rt.fit(joints, scale)
    except ValueError as error:
        raise FitError(str(error))
    old_rest = rt.world_rest(joints)
    verts = [struct.unpack_from("<3f", body[b"VERT"], 12 * k) for k in range(len(body[b"VERT"]) // 12)]
    # The vertices follow the same move as the skeleton: the scale, then the shift of the hips to the origin.
    where = rt.bone_joints(joints)
    shift = tuple(-c * number for c in old_rest[where[0]][1])
    verts = [tuple(c * number + s for c, s in zip(v, shift)) for v in verts]
    old_rest = rt.world_rest(fitted)
    normals = None
    if b"NORM" in body:
        normals = [struct.unpack_from("<3f", body[b"NORM"], 12 * k) for k in range(len(body[b"NORM"]) // 12)]
    new_joints = fitted
    skin = body[b"SKIN"]
    if len(skin) != len(verts) * 8:
        raise FitError("the SKIN chunk does not match the VERT chunk")
    if any(skin[n * 8 + slot] >= len(joints) for n in range(len(verts)) for slot in range(4) if skin[n * 8 + 4 + slot]):
        raise FitError("a vertex uses a joint that does not exist")
    if repair is not None:
        skin = repair_arms(verts, skin, fitted, old_rest, repair)
    if bake:
        try:
            worlds = rt.pose(fitted, {}, (0.0, 0.0, 0.0))
        except ValueError as error:
            raise FitError(str(error))
        moved, turned = [], []
        for n, v in enumerate(verts):
            x = [0.0, 0.0, 0.0]
            nx = [0.0, 0.0, 0.0]
            for slot in range(4):
                w = skin[n * 8 + 4 + slot]
                if w == 0:
                    continue
                j = skin[n * 8 + slot]
                if j >= len(joints):
                    raise FitError("a vertex uses a joint that does not exist")
                q = worlds[j][0]
                qd = rt.qmul(q, rt.qconj(old_rest[j][0]))
                p = rt.skin_move(worlds[j], old_rest[j], v)
                for a in range(3):
                    x[a] += p[a] * w / 255.0
                if normals is not None:
                    r = rt.qrot(qd, normals[n])
                    for a in range(3):
                        nx[a] += r[a] * w / 255.0
            moved.append(tuple(x))
            if normals is not None:
                turned.append(rt.norm(tuple(nx)))
        verts = moved
        if normals is not None:
            normals = turned
        new_joints = rt.local_joints(fitted, worlds)
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in chunks:
        if tag == b"VERT":
            content = b"".join(struct.pack("<3f", *(mc.f32(c) for c in v)) for v in verts)
        elif tag == b"NORM" and normals is not None:
            content = b"".join(struct.pack("<3f", *(mc.f32(c) for c in n)) for n in normals)
        elif tag == b"SKIN":
            content = skin
        elif tag == b"SKEL":
            content = write_skeleton(new_joints)
        elif tag == b"CLIP":
            content = scale_clip(content, number)
        out += mc.chunk(tag, content)
    if len(out) > mc.MAX_FILE:
        raise FitError("the file is larger than 1 MB")
    return bytes(out)


def scale_clip(body, number):
    """The position keys of the clips are lengths: they take the same scale as the model. Every count is checked against the chunk."""
    out = bytearray(body)

    def need(at, size):
        if at < 0 or size < 0 or at + size > len(body):
            raise FitError("the CLIP chunk is cut or has a wrong count")

    need(0, 4)
    count = struct.unpack_from("<I", body, 0)[0]
    if count > 16:
        raise FitError("the CLIP chunk has too many clips")
    at = 4
    for _ in range(count):
        need(at, 16 + 4 + 4)
        at += 16 + 4
        tracks = struct.unpack_from("<I", body, at)[0]
        at += 4
        for _ in range(tracks):
            need(at, 12)
            _, rot_keys, pos_keys = struct.unpack_from("<III", body, at)
            if rot_keys > 256 or pos_keys > 256:
                raise FitError("a track of the CLIP chunk has too many keys")
            at += 12
            need(at, rot_keys * 20 + pos_keys * 16)
            at += rot_keys * 20
            for _ in range(pos_keys):
                p = struct.unpack_from("<3f", body, at + 4)
                struct.pack_into("<3f", out, at + 4, *(c * number for c in p))
                at += 16
    return bytes(out)


def main(argv):
    parser = argparse.ArgumentParser(description="Fit a skinned model file to the human of the game.")
    parser.add_argument("input")
    parser.add_argument("output", nargs="?")
    parser.add_argument("--scale", default="auto", help="auto (the legs of the game) or a number")
    parser.add_argument("--bake-pose", action="store_true", help="move the model to the rest pose of the game")
    parser.add_argument("--repair-arms", nargs="?", const=0.5, type=float, metavar="RADIUS", help="move weight to the arm joints near each arm")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    try:
        data = Path(args.input).read_bytes()
        if args.check:
            check(data)
            return 0
        if not args.output:
            parser.error("give an output file")
        number = None if args.scale == "auto" else float(args.scale)
        out = fit(data, number, args.bake_pose, args.repair_arms)
    except (FitError, mc.ConvertError, OSError, ValueError, struct.error) as error:
        print(f"skin_fit: {error}", file=sys.stderr)
        return 1
    Path(args.output).write_bytes(out)
    print(f"{args.output}: {len(out)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
