"""Pictures of a skeleton over a model, for tools/skin_verify.py (slice S5c). Plain PNG. The functions at the top need no extra library.

It is also a viewer of the model files that the client reads (needs numpy, so run it with python -P):

  python -P tools/skin_draw.py <file.csm or folder> [--pose file|rest|aim] [--angle DEGREES] [--color groups|weights|plain]
                              [--skinning linear|dual] [--shoulder SHARE] [--near BONE RADIUS] [--view front,side,back] [--out PREFIX]

  --pose file   the rest pose that the file has (a T pose, for example).
  --pose rest   the pose that the client gives at rest: every bone at the rest of the game, the arms down.
  --pose aim    the same, with both arms turned about the x axis by --angle degrees (the default -150 raises the arms forward and up).
  --color groups   each triangle takes the color of the group of its strongest joint: torso, head, arm a, arm b, leg, and loose (a joint
                   that has no bone of the game among its parents, as the hair or a cape on a root joint). A cloth that must follow an arm
                   but has the color of the torso is bound to the wrong joint.
  --color weights  the share of the weight that arm joints hold: dark for none, bright for all.
  --shoulder       the part of the turn of an arm that its clavicle joint follows (0 to 1, the client default is 0.3). See skin_retarget.pose.
  --near BONE R    draw only the triangles within R (model units) of the posed joint of this bone of the game: a close view, for example --near 3 0.5 for the
                   shoulder of the arm a.
  --skinning       linear blend skinning (what the client does today) or dual quaternion skinning (Kavan 2007).
  A folder gives all the .csm files in it, drawn together. The pictures are written as PREFIX_<view>.png (default: next to the input).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_split as ms  # noqa: E402

BACKGROUND = (24, 24, 28)
MESH = (90, 96, 110)
FREE = (150, 150, 150)
CENTER = (255, 220, 60)
SIDE_A = (70, 220, 90)
SIDE_B = (255, 140, 40)
# The bones of the game: 0 hips, 1 chest, 2 head are the center. 3 to 5 and 9 to 11 are the side a, 6 to 8 and 12 to 14 the side b.
A_BONES = {3, 4, 5, 9, 10, 11}
B_BONES = {6, 7, 8, 12, 13, 14}


def bone_color(bone, no_bone):
    if bone == no_bone:
        return FREE
    if bone in A_BONES:
        return SIDE_A
    if bone in B_BONES:
        return SIDE_B
    return CENTER


class Canvas:
    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.pixels = [[BACKGROUND] * width for _ in range(height)]

    def dot(self, x, y, color, radius=0):
        for dy in range(-radius, radius + 1):
            for dx in range(-radius, radius + 1):
                if 0 <= y + dy < self.height and 0 <= x + dx < self.width:
                    self.pixels[y + dy][x + dx] = color

    def line(self, a, b, color, radius=0):
        steps = max(abs(b[0] - a[0]), abs(b[1] - a[1]), 1)
        for n in range(steps + 1):
            self.dot(a[0] + (b[0] - a[0]) * n // steps, a[1] + (b[1] - a[1]) * n // steps, color, radius)

    def save(self, path):
        rgba = bytearray()
        for row in self.pixels:
            for r, g, b in row:
                rgba += bytes((r, g, b, 255))
        Path(path).write_bytes(ms.png_encode(self.width, self.height, bytes(rgba)))


def draw_view(path, mesh, joints, bones, parents, no_bone, axes=(0, 1), size=800):
    """One picture. mesh: points (x, y, z). joints: positions. bones and parents: the bone number and the parent of each joint.
    axes: which two coordinates are the picture (0, 1) is the front (x right, y up) and (2, 1) is the side (z right, y up)."""
    points = [(p[axes[0]], p[axes[1]]) for p in mesh]
    low_x = min(p[0] for p in points)
    high_x = max(p[0] for p in points)
    low_y = min(p[1] for p in points)
    high_y = max(p[1] for p in points)
    scale = (size - 20) / max(high_y - low_y, high_x - low_x, 1e-9)
    canvas = Canvas(int((high_x - low_x) * scale) + 20, int((high_y - low_y) * scale) + 20)

    def at(p):
        return int((p[axes[0]] - low_x) * scale) + 10, canvas.height - 10 - int((p[axes[1]] - low_y) * scale)

    for p in mesh:
        x, y = at(p)
        canvas.dot(x, y, MESH)
    for k, parent in enumerate(parents):
        if parent >= 0:
            canvas.line(at(joints[parent]), at(joints[k]), bone_color(bones[k], no_bone) if bones[k] != no_bone else FREE)
    for k, joint in enumerate(joints):
        x, y = at(joint)
        canvas.dot(x, y, bone_color(bones[k], no_bone), 2 if bones[k] != no_bone else 1)
    canvas.save(path)


# ---- the viewer of the files of the client (numpy) ----

GROUP_COLORS = {"torso": (170, 175, 200), "head": (110, 200, 120), "arm_a": (255, 150, 50), "arm_b": (80, 170, 255), "leg": (220, 210, 90),
                "loose": (230, 80, 200)}
GROUPS = ("torso", "head", "arm_a", "arm_b", "leg", "loose")


def need_numpy():
    try:
        import numpy
    except ImportError:
        raise SystemExit("skin_draw: the viewer needs numpy. Run it with python -P.")
    return numpy


def group_of_bone(bone):
    """The group of a bone of the game, as the client sorts the triangles for the first person view."""
    if bone is None or bone < 0:
        return "loose"
    if bone == 2:
        return "head"
    if 3 <= bone <= 5:
        return "arm_a"
    if 6 <= bone <= 8:
        return "arm_b"
    if bone >= 9:
        return "leg"
    return "torso"


def read_model(path):
    """(vertices Nx3, triangles Mx3, joint numbers Nx4, weights Nx4 (sum 1), joints) of a model file that has a skeleton and a skin."""
    np = need_numpy()
    import skin_fit as sf
    data = Path(path).read_bytes()
    if data[:4] != b"CSMo":
        raise SystemExit(f"{path}: not a model file")
    import struct
    chunks = {}
    at = 8
    while at + 8 <= len(data):
        tag, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        chunks[tag] = data[at + 8:at + 8 + size]
        at += 8 + size
    for tag in (b"VERT", b"TRIS", b"SKEL", b"SKIN"):
        if tag not in chunks:
            raise SystemExit(f"{path}: no {tag.decode()} chunk")
    verts = np.frombuffer(chunks[b"VERT"], "<f4").reshape(-1, 3).astype(np.float64)
    tris = np.frombuffer(chunks[b"TRIS"], "<u4").reshape(-1, 3).astype(np.int64)
    skin = np.frombuffer(chunks[b"SKIN"], "u1").reshape(-1, 8)
    return verts, tris, skin[:, :4].astype(np.int64), skin[:, 4:].astype(np.float64) / 255.0, sf.read_skeleton(chunks[b"SKEL"])


def quat_matrix(q):
    x, y, z, w = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def joint_owners(joints):
    """The bone of each joint, or of its nearest parent that has one, or None."""
    import skin_retarget as rt
    owner = []
    for parent, bone, _, _ in joints:
        owner.append(bone if bone != rt.NO_BONE else (owner[parent] if parent >= 0 else None))
    return owner


def skin_matrices(joints, pose, angle, shoulder=0.0):  # returns (R, t) per joint
    """(R Jx3x3, t Jx3) that take a point of the rest pose of the file to the pose, one for each joint."""
    np = need_numpy()
    import math
    import skin_retarget as rt
    rest = rt.world_rest(joints)
    if pose == "file":
        posed = rest
    else:
        turns = {}
        if pose == "aim":
            half = math.radians(angle) / 2
            q = (math.sin(half), 0.0, 0.0, math.cos(half))
            for bone in (3, 4, 5, 6, 7, 8):
                turns[bone] = q
        where = rt.bone_joints(joints)
        posed = rt.pose(joints, turns, rest[where[0]][1], shoulder)
    rot = np.zeros((len(joints), 3, 3))
    move = np.zeros((len(joints), 3))
    for k in range(len(joints)):
        m = np.array(quat_matrix(posed[k][0])) @ np.array(quat_matrix(rest[k][0])).T
        rot[k] = m
        move[k] = np.array(posed[k][1]) - m @ np.array(rest[k][1])
    return rot, move


def dual_quaternion_blend(rot, move, index, weight, points):
    """Dual quaternion skinning (Kavan et al. 2007): blend the rigid motions as dual quaternions, then move the points."""
    np = need_numpy()

    def to_quat(m):
        # w, x, y, z of a rotation matrix (the trace form, with a branch for a small trace).
        out = np.zeros((m.shape[0], 4))
        for n, r in enumerate(m):
            t = r[0, 0] + r[1, 1] + r[2, 2]
            if t > 0:
                s = np.sqrt(t + 1) * 2
                out[n] = (s / 4, (r[2, 1] - r[1, 2]) / s, (r[0, 2] - r[2, 0]) / s, (r[1, 0] - r[0, 1]) / s)
            elif r[0, 0] > r[1, 1] and r[0, 0] > r[2, 2]:
                s = np.sqrt(1 + r[0, 0] - r[1, 1] - r[2, 2]) * 2
                out[n] = ((r[2, 1] - r[1, 2]) / s, s / 4, (r[0, 1] + r[1, 0]) / s, (r[0, 2] + r[2, 0]) / s)
            elif r[1, 1] > r[2, 2]:
                s = np.sqrt(1 + r[1, 1] - r[0, 0] - r[2, 2]) * 2
                out[n] = ((r[0, 2] - r[2, 0]) / s, (r[0, 1] + r[1, 0]) / s, s / 4, (r[1, 2] + r[2, 1]) / s)
            else:
                s = np.sqrt(1 + r[2, 2] - r[0, 0] - r[1, 1]) * 2
                out[n] = ((r[1, 0] - r[0, 1]) / s, (r[0, 2] + r[2, 0]) / s, (r[1, 2] + r[2, 1]) / s, s / 4)
        return out

    def qmul(a, b):
        aw, ax, ay, az = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
        bw, bx, by, bz = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
        return np.stack((aw * bw - ax * bx - ay * by - az * bz, aw * bx + ax * bw + ay * bz - az * by,
                         aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw), axis=-1)

    real = to_quat(rot)
    pure = np.concatenate((np.zeros((len(move), 1)), move), axis=1)
    dual = 0.5 * qmul(pure, real)
    r = real[index]
    d = dual[index]
    flip = np.sign(np.einsum("nki,ni->nk", r, r[:, 0, :]))
    flip[flip == 0] = 1
    r = r * flip[..., None]
    d = d * flip[..., None]
    br = np.einsum("nk,nki->ni", weight, r)
    bd = np.einsum("nk,nki->ni", weight, d)
    length = np.linalg.norm(br, axis=1)
    length[length == 0] = 1
    br /= length[:, None]
    bd /= length[:, None]
    bd -= br * np.einsum("ni,ni->n", br, bd)[:, None]
    conj = br * np.array([1, -1, -1, -1])
    shift = 2 * qmul(bd, conj)[:, 1:]
    w, x, y, z = br[:, 0], br[:, 1], br[:, 2], br[:, 3]
    p = points
    t = 2 * np.cross(np.stack((x, y, z), axis=1), p)
    return p + w[:, None] * t + np.cross(np.stack((x, y, z), axis=1), t) + shift


def pose_points(verts, index, weight, rot, move, skinning):
    np = need_numpy()
    if skinning == "dual":
        return dual_quaternion_blend(rot, move, index, weight, verts)
    out = np.zeros_like(verts)
    for k in range(4):
        out += weight[:, k:k + 1] * (np.einsum("nij,nj->ni", rot[index[:, k]], verts) + move[index[:, k]])
    return out


def triangle_colors(tris, index, weight, joints, color):
    np = need_numpy()
    owner = joint_owners(joints)
    group_of_joint = [GROUPS.index(group_of_bone(o)) for o in owner]
    arm_joint = np.array([1.0 if group_of_joint[k] in (2, 3) else 0.0 for k in range(len(joints))])
    strongest = index[np.arange(len(index)), np.argmax(weight, axis=1)]
    vertex_group = np.array(group_of_joint)[strongest]
    # A triangle takes the group that most of its corners have.
    votes = np.zeros((len(tris), len(GROUPS)))
    for corner in range(3):
        votes[np.arange(len(tris)), vertex_group[tris[:, corner]]] += 1
    chosen = np.argmax(votes, axis=1)
    if color == "plain":
        return np.tile(np.array([190.0, 190.0, 200.0]), (len(tris), 1))
    if color == "weights":
        share = (weight * arm_joint[index]).sum(axis=1)
        mean = share[tris].mean(axis=1)
        return np.stack((40 + 215 * mean, 40 + 160 * mean, 60 + 40 * mean), axis=1)
    palette = np.array([GROUP_COLORS[g] for g in GROUPS], dtype=float)
    return palette[chosen]


def render(points, tris, colors, view, size):
    """A flat shaded picture with a depth buffer. view: front (x right, camera at +z), back, side (z right, camera at +x)."""
    np = need_numpy()
    if view == "front":
        screen, depth = np.stack((points[:, 0], points[:, 1]), axis=1), points[:, 2]
    elif view == "back":
        screen, depth = np.stack((-points[:, 0], points[:, 1]), axis=1), -points[:, 2]
    else:
        screen, depth = np.stack((-points[:, 2], points[:, 1]), axis=1), points[:, 0]
    low = screen.min(axis=0)
    span = max(screen[:, 0].max() - low[0], screen[:, 1].max() - low[1], 1e-9)
    scale = (size - 20) / span
    pixels = (screen - low) * scale + 10
    width, height = int((screen[:, 0].max() - low[0]) * scale) + 20, int((screen[:, 1].max() - low[1]) * scale) + 20
    image = np.zeros((height, width, 3), dtype=np.uint8)
    image[:] = BACKGROUND
    buffer = np.full((height, width), -1e30)
    a, b, c = points[tris[:, 0]], points[tris[:, 1]], points[tris[:, 2]]
    normal = np.cross(b - a, c - a)
    length = np.linalg.norm(normal, axis=1)
    length[length == 0] = 1
    normal /= length[:, None]
    toward = {"front": (0, 0, 1), "back": (0, 0, -1), "side": (1, 0, 0)}[view]
    light = np.abs(normal @ np.array(toward, dtype=float))
    shade = 0.35 + 0.65 * light
    for t in range(len(tris)):
        pa, pb, pc = pixels[tris[t, 0]], pixels[tris[t, 1]], pixels[tris[t, 2]]
        x0, x1 = int(max(min(pa[0], pb[0], pc[0]), 0)), int(min(max(pa[0], pb[0], pc[0]) + 1, width - 1))
        y0, y1 = int(max(min(pa[1], pb[1], pc[1]), 0)), int(min(max(pa[1], pb[1], pc[1]) + 1, height - 1))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (pb[1] - pc[1]) * (pa[0] - pc[0]) + (pc[0] - pb[0]) * (pa[1] - pc[1])
        if abs(d) < 1e-12:
            continue
        l1 = ((pb[1] - pc[1]) * (gx - pc[0]) + (pc[0] - pb[0]) * (gy - pc[1])) / d
        l2 = ((pc[1] - pa[1]) * (gx - pc[0]) + (pa[0] - pc[0]) * (gy - pc[1])) / d
        l3 = 1 - l1 - l2
        inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
        z = l1 * depth[tris[t, 0]] + l2 * depth[tris[t, 1]] + l3 * depth[tris[t, 2]]
        window = buffer[y0:y1 + 1, x0:x1 + 1]
        wins = inside & (z > window)
        window[wins] = z[wins]
        image[y0:y1 + 1, x0:x1 + 1][wins] = np.clip(colors[t] * shade[t], 0, 255).astype(np.uint8)
    return np.flipud(image)


def save_image(image, path):
    height, width, _ = image.shape
    rgba = bytearray()
    for row in image:
        for r, g, b in row:
            rgba += bytes((int(r), int(g), int(b), 255))
    Path(path).write_bytes(ms.png_encode(width, height, bytes(rgba)))


def view_files(paths, pose="rest", angle=-150.0, color="groups", skinning="linear", views=("front", "side"), prefix=None, size=800, shoulder=0.0, near=None):
    """Draw the model files together. Return the paths of the pictures. The legend of the colors goes to the standard output."""
    np = need_numpy()
    all_points, all_tris, all_colors = [], [], []
    first = None
    for path in paths:
        verts, tris, index, weight, joints = read_model(path)
        if first is None:
            first = joints
        rot, move = skin_matrices(joints, pose, angle, shoulder)
        points = pose_points(verts, index, weight, rot, move, skinning)
        colors_here = triangle_colors(tris, index, weight, joints, color)
        if near is not None:
            import skin_retarget as rt
            joint = rt.bone_joints(joints)[near[0]]
            center = rot[joint] @ np.array(rt.world_rest(joints)[joint][1]) + move[joint]
            keep = (np.linalg.norm(points[tris] - center, axis=2) < near[1]).all(axis=1)
            tris, colors_here = tris[keep], colors_here[keep]
        all_colors.append(colors_here)
        all_tris.append(tris + sum(len(p) for p in all_points))
        all_points.append(points)
    points = np.concatenate(all_points)
    tris = np.concatenate(all_tris)
    colors = np.concatenate(all_colors)
    written = []
    for view in views:
        target = Path(f"{prefix}_{view}.png")
        save_image(render(points, tris, colors, view, size), target)
        written.append(target)
    return written


def main(argv):
    import argparse
    parser = argparse.ArgumentParser(description="Draw skinned model files in a pose.")
    parser.add_argument("input", help="a .csm file or a folder with .csm files")
    parser.add_argument("--pose", choices=("file", "rest", "aim"), default="rest")
    parser.add_argument("--angle", type=float, default=-150.0)
    parser.add_argument("--color", choices=("groups", "weights", "plain"), default="groups")
    parser.add_argument("--skinning", choices=("linear", "dual"), default="linear")
    parser.add_argument("--shoulder", type=float, default=0.0)
    parser.add_argument("--near", nargs=2, type=float, metavar=("BONE", "RADIUS"))
    parser.add_argument("--view", default="front,side")
    parser.add_argument("--out", help="prefix of the pictures")
    args = parser.parse_args(argv)
    source = Path(args.input)
    paths = sorted(source.glob("*.csm")) if source.is_dir() else [source]
    if not paths:
        raise SystemExit("no .csm file")
    prefix = args.out or str((source if source.is_dir() else source.with_suffix("")) / "view" if source.is_dir() else source.with_suffix(""))
    views = tuple(v for v in args.view.split(",") if v in ("front", "side", "back"))
    for path in view_files(paths, args.pose, args.angle, args.color, args.skinning, views, prefix, shoulder=args.shoulder,
                              near=(int(args.near[0]), args.near[1]) if args.near else None):
        print(path)
    if args.color == "groups":
        print("colors: " + ", ".join(f"{g} {GROUP_COLORS[g]}" for g in GROUPS))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
