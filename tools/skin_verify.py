"""Check the skeleton and the skin that tools/skin_convert.py --split wrote, by reading the files back (slice S5c).

Usage:
  python -I tools/skin_verify.py <in.glb|in.vrm> <folder written by skin_convert --split> [--map x,y,z] [--bones bones.ini] [--no-bones]

Use the same --map and --bones as for the conversion. The tool reads the model files of the folder as a client would (SKEL, SKIN, VERT)
and checks:
  1. every part has the same skeleton, and the joints come after their parents;
  2. the rest pose: the joints of the files, moved by their own local poses, stand where the joints of the model stand;
  3. the bones of the game: each bone once, the side "a" of each limb has the smaller x, the head is above the hips, the feet are below
     them, and a bone chain (upper arm, lower arm, hand) goes down the tree in this order;
  4. a pose: a turn of some joints with a bone. The file (skeleton, weights, inverse of the rest pose worked out as a client does)
     and the model (the joints of the glTF file with the same weights) must put each vertex at the same place.
It prints the result of each check and exits 1 when one fails.
"""
import argparse
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import model_split as ms  # noqa: E402
import skin_convert as sc  # noqa: E402
import skin_draw  # noqa: E402
import skin_report as sr  # noqa: E402
import skin_retarget as rt  # noqa: E402


def read_chunks(data):
    at, found = 8, {}
    while at < len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        found[data[at:at + 4]] = data[at + 8:at + 8 + size]
        at += 8 + size
    return found


def read_skeleton(body):
    count = struct.unpack_from("<I", body)[0]
    joints = []
    for i in range(count):
        parent, bone, *rest = struct.unpack_from("<iI3f4f", body, 4 + 36 * i)
        joints.append((parent, bone, tuple(rest[:3]), tuple(rest[3:])))
    return joints


def world_poses(joints, locals_=None):
    """(rotation, position) of each joint in the space of the model. locals_ replaces the (rotation) of some joints: {number: quaternion}."""
    out = []
    for i, (parent, _, t, q) in enumerate(joints):
        if locals_ and i in locals_:
            q = sc.quat_mul(q, locals_[i])
        if parent < 0:
            out.append((q, t))
        else:
            qp, tp = out[parent]
            moved = sc.quat_rotate(qp, t)
            out.append((sc.quat_mul(qp, q), (tp[0] + moved[0], tp[1] + moved[1], tp[2] + moved[2])))
    return out


def move(pose_a, rest, point):
    """point at rest -> point in the pose: pose * rest^-1."""
    qr, tr = rest
    qa, ta = pose_a
    local = sc.quat_rotate(sc.quat_conj(qr), (point[0] - tr[0], point[1] - tr[1], point[2] - tr[2]))
    turned = sc.quat_rotate(qa, local)
    return (turned[0] + ta[0], turned[1] + ta[1], turned[2] + ta[2])


def verify(data, folder, axes="x,y,z", bones_text="", use_bones=True, log=print, image_folder=None):
    problems = []

    def check(ok, text):
        log(("ok   " if ok else "FAIL ") + text)
        if not ok:
            problems.append(text)

    doc, binary = ms.read_document(data)
    rows = mc.parse_map(axes)
    info = {}
    groups = ms.collect(doc, binary, info)
    to_new, factor = ms.fit(groups, None, rows)
    plan = sc.split_plan_factory(bones_text, use_bones, 0, False)(doc, binary, groups, info, to_new, factor, rows)
    m = sc.axes_matrix(rows, 1.0)
    files = sorted(Path(folder).glob("model/*.csm"))
    check(bool(files), f"{len(files)} part files in the folder")
    parts = []
    for f in files:
        c = read_chunks(f.read_bytes())
        check(all(tag in c for tag in (b"SKEL", b"SKIN", b"VERT")), f"{f.name} has SKEL, SKIN and VERT")
        parts.append(c)
    check(all(c[b"SKEL"] == parts[0][b"SKEL"] for c in parts), "every part has the same skeleton")
    joints = read_skeleton(parts[0][b"SKEL"])
    check(all(p < i for i, (p, _, _, _) in enumerate(joints)), f"{len(joints)} joints, each after its parent")
    check(len(joints) == len(plan.order), "the number of joints is the number the plan keeps")
    bones = [b for _, b, _, _ in joints if b != sc.NO_BONE]
    check(len(bones) == len(set(bones)) and all(b < 15 for b in bones), f"{len(bones)} bones of the game, each once")
    rest = world_poses(joints)
    worst = 0.0
    for k, i in enumerate(plan.order):
        w = info["worlds"][info["joints"][i]]
        want = to_new((w[12], w[13], w[14]))
        worst = max(worst, math.dist(want, rest[k][1]))
    check(worst < 1e-4, f"rest pose: the joints stand where the model puts them (largest gap {worst:.2e} of the size of the model)")
    wq = max(1.0 - abs(sum(a * b for a, b in zip(rest[k][0], sc.rotate_by_map(m, sc.rotation_of(info["worlds"][info["joints"][i]]))))) for k, i in enumerate(plan.order))
    check(wq < 1e-5, f"rest pose: the rotations of the joints are those of the model (largest gap {wq:.2e})")
    where = {b: k for k, (_, b, _, _) in enumerate(joints) if b != sc.NO_BONE}
    if use_bones and len(where) == 15:
        y = lambda b: rest[where[b]][1][1]
        x = lambda b: rest[where[b]][1][0]
        check(y(2) > y(0) > y(11) and y(2) > y(1) > y(0), "the head is above the chest, the chest above the hips, the hips above the feet")
        for a, b, name in ((3, 6, "upper arm"), (4, 7, "lower arm"), (5, 8, "hand"), (9, 12, "upper leg"), (10, 13, "lower leg"), (11, 14, "foot")):
            check(x(a) < x(b), f"the {name} of side a has a smaller x than side b")

        def mapped_parent(k):
            p = joints[k][0]
            while p >= 0 and joints[p][1] == sc.NO_BONE:
                p = joints[p][0]
            return joints[p][1] if p >= 0 else None

        for child, parent, name in ((4, 3, "lower arm a"), (5, 4, "hand a"), (7, 6, "lower arm b"), (8, 7, "hand b"), (10, 9, "lower leg a"),
                                    (11, 10, "foot a"), (13, 12, "lower leg b"), (14, 13, "foot b")):
            check(mapped_parent(where[child]) == parent, f"the {name} goes down from bone {parent} in the tree")
    # A pose from the file against a pose from the model.
    chosen_nodes = {info["joints"][i] for i in plan.order if plan.bones_all[i] is not None} if use_bones else {info["joints"][plan.order[1]]}
    angle = 0.6
    pose_gltf = sr.pose_worlds(doc, chosen_nodes, angle)
    gl_matrices = sr.skin_matrices(info["worlds"], pose_gltf, info["joints"])
    deltas = {}
    for k, i in enumerate(plan.order):
        node = info["joints"][i]
        if node in chosen_nodes:
            axis = ((node * 37) % 7 - 3.0, (node * 53) % 5 - 2.0, (node * 11) % 3 - 1.0)
            if axis == (0.0, 0.0, 0.0):
                axis = (1.0, 0.0, 0.0)
            deltas[k] = sc.rotate_by_map(m, sr.quat_axis(angle, axis))
    posed_joints = world_poses(joints, deltas)
    c0 = to_new((0.0, 0.0, 0.0))
    inverse_rows = [[0.0] * 3 for _ in range(3)]
    for i, (sign, axis) in enumerate(rows):
        inverse_rows[axis][i] = sign

    def to_file(p):
        d = [(p[k] - c0[k]) / factor for k in range(3)]
        return tuple(sum(inverse_rows[i][k] * d[k] for k in range(3)) for i in range(3))

    errors = []
    rest_mesh, posed_mesh = [], []
    for c in parts:
        verts = [struct.unpack_from("<3f", c[b"VERT"], 12 * k) for k in range(len(c[b"VERT"]) // 12)]
        skin = c[b"SKIN"]
        for n, p in enumerate(verts):
            ids = skin[n * 8:n * 8 + 4]
            ws = skin[n * 8 + 4:n * 8 + 8]
            from_file = [0.0, 0.0, 0.0]
            entries = []
            for j, w in zip(ids, ws):
                if w == 0:
                    continue
                q = move(posed_joints[j], rest[j], p)
                for a in range(3):
                    from_file[a] += q[a] * w / 255.0
                entries.append((plan.order[j], w / 255.0))
            truth = sr.posed(to_file(p), entries, gl_matrices)
            errors.append(math.dist(from_file, to_new(truth)))
            rest_mesh.append(p)
            posed_mesh.append(tuple(from_file))
    errors.sort()
    check(errors[-1] < 1e-3, f"pose: the file and the model agree on {len(errors)} vertices (mean {sum(errors) / len(errors):.2e}, "
                             f"max {errors[-1]:.2e} of the size of the model)")
    if use_bones and len(where) == 15:
        # The rule of the client (tools/skin_retarget.py): a turn of a bone of the game turns the limb of the model as it turns the limb of the game.
        import random
        rng = random.Random(1)
        turns = {}
        for b in range(15):
            axis = rt.norm((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
            half = rng.uniform(-0.6, 0.6)
            turns[b] = (axis[0] * math.sin(half), axis[1] * math.sin(half), axis[2] * math.sin(half), math.cos(half))
        worlds = rt.pose(joints, turns, (0.0, 0.0, 0.0))
        gap = 0.0
        for bone, nxt in rt.NEXT_BONE.items():
            want = rt.qrot(turns[bone], rt.game_direction(bone))
            got = rt.norm(rt.sub(worlds[where[nxt]][1], worlds[where[bone]][1]))
            gap = max(gap, math.dist(want, got))
        check(gap < 1e-4, f"game rule: a turn of a bone turns its limb as in the game (largest gap {gap:.1e})")
        offsets = rt.offsets(joints)
        biggest = max(2.0 * math.degrees(math.acos(min(1.0, abs(t[3])))) for t in offsets.values())
        log(f"info the largest offset between the rest pose of the model and the rest pose of the game is {biggest:.1f} degrees"
            f" and the scale to the legs of the game is {rt.leg_scale(joints):.3f}")
    if image_folder:
        folder = Path(image_folder)
        folder.mkdir(parents=True, exist_ok=True)
        bones_list = [b for _, b, _, _ in joints]
        parents_list = [pr for pr, _, _, _ in joints]
        for name, mesh, poses in (("rest", rest_mesh, rest), ("pose", posed_mesh, posed_joints)):
            for view, axes_pair in (("front", (0, 1)), ("side", (2, 1))):
                target = folder / f"skeleton_{name}_{view}.png"
                skin_draw.draw_view(target, mesh, [pose[1] for pose in poses], bones_list, parents_list, sc.NO_BONE, axes_pair)
                log(f"picture: {target}")
    return not problems


def main(argv):
    parser = argparse.ArgumentParser(description="Check the skeleton and the skin written by skin_convert --split.")
    parser.add_argument("input")
    parser.add_argument("folder")
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--bones", metavar="FILE")
    parser.add_argument("--no-bones", action="store_true")
    parser.add_argument("--image-folder", metavar="DIR", help="write pictures of the skeleton over the model, at rest and in the test pose")
    args = parser.parse_args(argv)
    try:
        text = Path(args.bones).read_text(encoding="utf-8") if args.bones else ""
        ok = verify(Path(args.input).read_bytes(), args.folder, args.map, text, not args.no_bones, image_folder=args.image_folder)
    except (sc.SkinError, ms.SplitError, mc.ConvertError, OSError) as error:
        print(f"skin_verify: {error}", file=sys.stderr)
        return 1
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
