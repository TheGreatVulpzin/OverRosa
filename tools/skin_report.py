"""Report on the bones and the weights of a rigged model, before and after the conversion to parts (slice S5c).

Usage:
  python -I tools/skin_report.py <in.glb|in.vrm> [--tris N] [--map x,y,z] [--bones bones.ini] [--no-bones] [--image-folder DIR]

It runs the same steps as tools/skin_convert.py --split (fit into the cube, one part for each material, reduction of the triangles,
cut of the joints) and prints:
  * before: the number of influences of the vertices, how many joints carry weight, and how much of the weight the biggest joints hold;
  * after: for each part, the vertices and triangles, the weight that the cut of the joints moves to another joint, and the joints that
    lose the most;
  * the error of a pose, in percent of the size of the model (the model fits into a cube of side 1), for two poses: the pose that the game
    makes (only the joints with a bone move, the others follow their parent) and a pose where every joint turns (the case of clips and
    spring bones). The truth is the model with all joints and all weights, posed the same way.
  * with --image-folder, PNG pictures of the front of the model with the error of each vertex in color.

It reads the file as data. It never runs anything in it.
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


def parse_vert(model):
    """The positions of the VERT chunk of a model file made by model_split."""
    at = 8
    while at < len(model):
        tag = model[at:at + 4]
        size = struct.unpack_from("<I", model, at + 4)[0]
        if tag == b"VERT":
            return [struct.unpack_from("<3f", model, at + 8 + 12 * k) for k in range(size // 12)]
        at += 8 + size
    raise sc.SkinError("a part has no VERT chunk")


def invert_rigid(m):
    """The inverse of a 4x4 matrix (column by column) with a rotation, a uniform scale and a move."""
    s2 = m[0] ** 2 + m[1] ** 2 + m[2] ** 2
    t = (m[12], m[13], m[14])
    out = [0.0] * 16
    # The upper 3x3 part is the transpose of the rotation, divided by the square of the scale.
    for c in range(3):
        for k in range(3):
            out[c * 4 + k] = m[k * 4 + c] / s2
    for k in range(3):
        out[12 + k] = -sum(out[c * 4 + k] * t[c] for c in range(3))
    out[15] = 1.0
    return tuple(out)


class Recorder:
    """Wraps a SkinPlan: keeps what each part gets."""

    def __init__(self, plan):
        self.plan = plan
        self.parts = []

    def add_to_part(self, model, weights):
        self.parts.append((parse_vert(model), weights))
        return self.plan.add_to_part(model, weights)


def quat_axis(angle, axis):
    n = math.sqrt(sum(a * a for a in axis)) or 1.0
    s = math.sin(angle / 2) / n
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(angle / 2))


def pose_worlds(doc, only, angle):
    """World matrices of all nodes when the nodes in only (or all nodes when only is None) turn by angle about an axis of their own."""
    nodes = ms.need_list(doc, "nodes")
    local = []
    for i, node in enumerate(nodes):
        t, r, _ = sc.node_trs(doc, node)
        if only is None or i in only:
            axis = ((i * 37) % 7 - 3.0, (i * 53) % 5 - 2.0, (i * 11) % 3 - 1.0)
            if axis == (0.0, 0.0, 0.0):
                axis = (1.0, 0.0, 0.0)
            r = sc.quat_mul(tuple(r), quat_axis(angle, axis))
        local.append([tuple(t), r])
    return sc.animated_worlds(doc, local)


def percentile(sorted_values, p):
    return sorted_values[min(len(sorted_values) - 1, int(p * len(sorted_values)))]


def skin_matrices(rest, pose, joint_nodes):
    return [ms.mat_mul(pose[n], invert_rigid(rest[n])) for n in joint_nodes]


def apply(m, p):
    return ms.apply_point(m, p)


def posed(point, entries, matrices):
    x = y = z = 0.0
    for j, w in entries:
        q = apply(matrices[j], point)
        x += q[0] * w
        y += q[1] * w
        z += q[2] * w
    return (x, y, z)


def analyze(doc, binary, groups, info, plan, parts, to_new, factor, rows, log):
    joints = info["joints"]
    rest = info["worlds"]
    # before
    per = [0] * 5
    weight = [0.0] * len(joints)
    for g in groups.values():
        for e in g.weights:
            if not e:
                per[0] += 1
                continue
            per[len(e)] += 1
            for j, w in e:
                weight[j] += w
    total = sum(weight) or 1.0
    order = sorted(range(len(joints)), key=lambda j: -weight[j])
    names = plan.names
    log("BEFORE (all parts, before the reduction of the triangles and the cut of the joints)")
    log(f"  vertices: {sum(per)}, with no skin {per[0]}, with 1 joint {per[1]}, 2 joints {per[2]}, 3 joints {per[3]}, 4 joints {per[4]}")
    log(f"  joints in the file {len(joints)}, with weight {sum(1 for w in weight if w > 0)}")
    for n in (15, 32, 64, 128):
        log(f"  the {n} joints with most weight hold {100 * sum(weight[j] for j in order[:n]) / total:.1f}% of all the weight")
    log(f"AFTER (the skeleton keeps {len(plan.order)} joints, {sum(1 for b in plan.bones_all if b is not None)} of them map to a bone of the game)")
    mapped = [names[i] + "=" + str(plan.bones_all[i]) for i in plan.order if plan.bones_all[i] is not None]
    log("  bones: " + ", ".join(mapped))
    cut_weight = {}
    results = []
    # The matrices of the two poses, for the original joint numbers.
    bone_nodes = {joints[i] for i in plan.order if plan.bones_all[i] is not None}
    poses = {"game pose (only the joints with a bone move)": pose_worlds(doc, bone_nodes, 0.5),
             "every joint turns (clips, spring bones)": pose_worlds(doc, None, 0.5)}
    matrices = {k: skin_matrices(rest, v, joints) for k, v in poses.items()}
    # to file space
    c0 = to_new((0.0, 0.0, 0.0))
    inverse_rows = [[0.0] * 3 for _ in range(3)]
    for i, (sign, axis) in enumerate(rows):
        inverse_rows[axis][i] = sign

    def to_file(p):
        d = [(p[k] - c0[k]) / factor for k in range(3)]
        return tuple(sum(inverse_rows[i][k] * d[k] for k in range(3)) for i in range(3))

    moved_all = []
    point_errors = {k: [] for k in poses}
    positions = []
    for part_number, (verts, weights) in enumerate(parts):
        moved = []
        for pos, entries in zip(verts, weights):
            red = plan.reduce(entries)
            if entries:
                kept_share = sum(w for j, w in entries if plan.heir[j] == j)
                moved.append(1.0 - kept_share)
                for j, w in entries:
                    if plan.heir[j] != j:
                        cut_weight[j] = cut_weight.get(j, 0.0) + w
            else:
                moved.append(0.0)
            p_file = to_file(pos)
            for key in poses:
                truth_entries = entries or [(plan.order[plan.hips], 1.0)]
                truth = posed(p_file, truth_entries, matrices[key])
                got = posed(p_file, [(plan.order[j], w / 255.0) for j, w in red], matrices[key])
                err = math.dist(truth, got) * factor
                point_errors[key].append(err)
            positions.append(pos)
        log(f"  part {part_number}: {len(verts)} vertices; weight moved by the cut of joints: mean {100 * sum(moved) / max(1, len(moved)):.1f}%, "
            f"{sum(1 for m in moved if m > 0.1)} vertices above 10%, {sum(1 for m in moved if m > 0.5)} above 50%")
        moved_all.extend(moved)
    log(f"  all parts: {len(moved_all)} vertices; weight moved: mean {100 * sum(moved_all) / max(1, len(moved_all)):.1f}%")
    worst = sorted(cut_weight.items(), key=lambda kv: -kv[1])[:8]
    log("  joints that lose the most weight: " + ", ".join(f"{names[j]} ({w:.0f})" for j, w in worst))
    for key, values in point_errors.items():
        values.sort()
        log(f"POSE ERROR, {key}, in percent of the size of the model: mean {100 * sum(values) / len(values):.3f}, "
            f"median {100 * percentile(values, 0.5):.3f}, 95th {100 * percentile(values, 0.95):.3f}, "
            f"99th {100 * percentile(values, 0.99):.3f}, max {100 * values[-1]:.3f}")
    return positions, point_errors


def heat(value, top):
    t = min(1.0, value / top) if top > 0 else 0.0
    return (int(255 * min(1.0, 2 * t)), int(255 * (1.0 - abs(2 * t - 1.0))), int(255 * max(0.0, 1.0 - 2 * t)))


def draw(positions, errors, path, size=900):
    """The front of the model (x right, y up), each vertex a small square colored by its error: blue none, red the 99th percentile."""
    ordered = sorted(errors)
    top = ordered[int(0.99 * len(ordered))] or 1e-9
    low_x = min(p[0] for p in positions)
    high_x = max(p[0] for p in positions)
    low_y = min(p[1] for p in positions)
    high_y = max(p[1] for p in positions)
    scale = (size - 20) / max(high_y - low_y, high_x - low_x, 1e-9)
    width = int((high_x - low_x) * scale) + 20
    height = int((high_y - low_y) * scale) + 20
    pixels = [[(24, 24, 28)] * width for _ in range(height)]
    for p, e in sorted(zip(positions, errors), key=lambda t: t[1]):
        x = int((p[0] - low_x) * scale) + 10
        y = height - 10 - int((p[1] - low_y) * scale)
        color = heat(e, top)
        for dy in (0, 1):
            for dx in (0, 1):
                if 0 <= y + dy < height and 0 <= x + dx < width:
                    pixels[y + dy][x + dx] = color
    rgba = bytearray()
    for row in pixels:
        for r, g, b in row:
            rgba += bytes((r, g, b, 255))
    Path(path).write_bytes(ms.png_encode(width, height, bytes(rgba)))


def run(data, tris, axes, bones_text, use_bones, image_folder, log=print):
    holder = {}

    def factory(doc, binary, groups, info, to_new, factor, rows):
        plan = sc.split_plan_factory(bones_text, use_bones, 0, False)(doc, binary, groups, info, to_new, factor, rows)
        holder.update(doc=doc, binary=binary, groups=groups, info=info, to_new=to_new, factor=factor, rows=rows, plan=plan)
        holder["rec"] = Recorder(plan)
        return holder["rec"]

    files = ms.convert(data, "part", total=tris, axes=axes, log=lambda *a: None, skin=factory)
    h = holder
    positions, errors = analyze(h["doc"], h["binary"], h["groups"], h["info"], h["plan"], h["rec"].parts, h["to_new"], h["factor"], h["rows"], log)
    if image_folder:
        folder = Path(image_folder)
        folder.mkdir(parents=True, exist_ok=True)
        for n, (key, values) in enumerate(errors.items()):
            draw(positions, values, folder / f"error_{n}.png")
            log(f"picture: {folder / f'error_{n}.png'} ({key})")
    return files


def main(argv):
    parser = argparse.ArgumentParser(description="Report on the bones and the weights of a rigged model.")
    parser.add_argument("input")
    parser.add_argument("--tris", type=int, default=ms.DEFAULT_TRIS)
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--bones", metavar="FILE")
    parser.add_argument("--no-bones", action="store_true")
    parser.add_argument("--image-folder", metavar="DIR")
    args = parser.parse_args(argv)
    try:
        text = Path(args.bones).read_text(encoding="utf-8") if args.bones else ""
        run(Path(args.input).read_bytes(), args.tris, args.map, text, not args.no_bones, args.image_folder)
    except (sc.SkinError, ms.SplitError, mc.ConvertError, OSError) as error:
        print(f"skin_report: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
