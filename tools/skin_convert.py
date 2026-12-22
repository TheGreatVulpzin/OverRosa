"""Convert a rigged GLB or VRM model to a CSMo version 2 file with a skeleton, a skin and clips (slice S5c).

Usage:
  python -I tools/skin_convert.py <in.glb|in.vrm> <out.csm> [--scale S] [--map x,y,z] [--flip-v] [--bones bones.ini]
        [--no-bones] [--skin N] [--clip-fps N] [--no-clips]
  python -I tools/skin_convert.py <in.glb|in.vrm> <out folder> --split [--prefix NAME] [--tris N] [--dds] [...]

The file has the same VERT, TRIS and TEXC chunks as tools/model_convert.py, with the model at its rest pose, and the chunks SKEL,
SKIN and CLIP (layouts in src/common/media_check.h). The client never reads glTF or VRM.

What the tool does:
  * The rest pose is the one of the nodes: each place is the sum of its joints, weighted, as in the modeling tool.
  * The joints that map to a bone of the human of the game keep their bone number. They are found by the names of the humanoid of VRM,
    Mixamo, Rigify and Unity, or by a file --bones (lines "<name of the joint>=<bone>"). With --no-bones the joints are free (a prop).
  * The skeleton has at most 256 joints. The joints that map to a bone stay. The others stay in the order of their total weight. The weight
    of a joint that goes passes to its nearest ancestor that stays.
  * A vertex keeps its 4 largest joints. The 8 bit weights sum to 255.
  * A clip is an animation of the file. Its keys come from the times of the channels of all the nodes, and the pose of each joint is
    worked out from the whole tree, so a joint whose parent in the file is not a joint still moves right. More than 256 times need
    --clip-fps (the keys are sampled at that rate). Only translation and rotation are kept.

With --split the output is a folder, as in tools/model_split.py: one part for each material with its picture, the triangles reduced to
--tris in all. Every part has the same SKEL and CLIP chunks and its own SKIN chunk. The reduction keeps a vertex of the model (it never
makes a new one), so each vertex that stays keeps its own weights. Run tools/skin_report.py to see the weights and the error of a pose.

The tool reads the file as data. It never runs anything in it.
"""
import argparse
import math
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import model_split as ms  # noqa: E402

MAX_JOINTS = 256
MAX_CLIPS = 16
MAX_KEYS = 256
MIN_SECONDS = 0.05
MAX_SECONDS = 60.0
NO_BONE = 0xFFFFFFFF
EPSILON = 1e-4

# The bones of the game, in the order of the table of the game (src/game/human_body.c). "a" is the side with the smaller x in the game.
BONE_NAMES = ["hips", "chest", "head", "upper_arm_a", "lower_arm_a", "hand_a", "upper_arm_b", "lower_arm_b", "hand_b",
              "upper_leg_a", "lower_leg_a", "foot_a", "upper_leg_b", "lower_leg_b", "foot_b"]
# The generic limb names: (part, side) with the side "l" or "r" of the model (not of the game).
PARTS = ["upper_arm", "lower_arm", "hand", "upper_leg", "lower_leg", "foot"]

# VRM humanoid names, and the other usual names, after the name is made lower case and has no prefix, no space and no punctuation.
CENTER_NAMES = {
    "hips": "hips", "hip": "hips", "pelvis": "hips", "spine": "chest", "head": "head",
}
LIMB_NAMES = {
    "upperarm": "upper_arm", "arm": "upper_arm", "lowerarm": "lower_arm", "forearm": "lower_arm", "hand": "hand",
    "upperleg": "upper_leg", "upleg": "upper_leg", "thigh": "upper_leg", "lowerleg": "lower_leg", "leg": "lower_leg",
    "calf": "lower_leg", "shin": "lower_leg", "foot": "foot",
}
PREFIXES = ("mixamorig", "def", "j_bip_c_", "j_bip_l_", "j_bip_r_", "bip01", "bip", "cc_base_", "armature")


class SkinError(ValueError):
    pass


def fail(text):
    raise SkinError(text)


# ---- the names of the bones ----

def squash(name):
    return re.sub(r"[^a-z0-9]", "", name.lower())


def side_of(name):
    """"l", "r" or None from the usual marks of a side: a prefix or suffix of the name."""
    low = name.lower()
    padded = "_" + re.sub(r"[^a-z0-9]", "_", low) + "_"
    if re.search(r"_(l|left)_", padded) or low.startswith("left") or "mixamorig:left" in low or low.endswith(".l"):
        return "l"
    if re.search(r"_(r|right)_", padded) or low.startswith("right") or "mixamorig:right" in low or low.endswith(".r"):
        return "r"
    return None


def generic_bone(name):
    """The bone of the game that a joint name means, as ("hips"|"chest"|"head") or (part, side), or None."""
    side = side_of(name)
    text = name.lower()
    for prefix in PREFIXES:
        text = text.replace(prefix, "")
    key = squash(text)
    for word in ("left", "right"):
        key = key.replace(word, "")
    key = re.sub(r"(?<![a-z])(l|r)$", "", key) if False else key
    key = key.strip("0123456789")
    if side is None and key in CENTER_NAMES:
        return CENTER_NAMES[key]
    if side is not None and key in LIMB_NAMES:
        return (LIMB_NAMES[key], side)
    # Names such as "upperarm_l" and "thigh.r": drop a lone side mark that is left at the end of the name.
    cleaned = re.sub(r"(l|r)$", "", key)
    if side is not None and cleaned in LIMB_NAMES:
        return (LIMB_NAMES[cleaned], side)
    return None


def parse_bones_file(text):
    """{joint name: bone name} from lines "<name>=<bone>", where the bone is one of BONE_NAMES or "none"."""
    result = {}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        if "=" not in line:
            fail(f"bones file, line {number}: a line is name=bone")
        name, _, bone = (part.strip() for part in line.partition("="))
        if bone != "none" and bone not in BONE_NAMES:
            fail(f"bones file, line {number}: '{bone}' is not a bone of the game ({', '.join(BONE_NAMES)})")
        if name in result:
            fail(f"bones file, line {number}: '{name}' comes twice")
        result[name] = bone
    return result


def vrm_humanoid(doc):
    """{node number: VRM bone name} from the humanoid part of a VRM file (versions 0 and 1), or {}."""
    extensions = doc.get("extensions", {})
    found = {}
    if not isinstance(extensions, dict):
        return found
    one = extensions.get("VRMC_vrm")
    if isinstance(one, dict) and isinstance(one.get("humanoid"), dict):
        human = one["humanoid"].get("humanBones")
        if isinstance(human, dict):
            for name, entry in human.items():
                if isinstance(entry, dict) and isinstance(entry.get("node"), int) and not isinstance(entry["node"], bool):
                    found[entry["node"]] = str(name)
    zero = extensions.get("VRM")
    if isinstance(zero, dict) and isinstance(zero.get("humanoid"), dict):
        human = zero["humanoid"].get("humanBones")
        if isinstance(human, list):
            for entry in human:
                if isinstance(entry, dict) and isinstance(entry.get("node"), int) and not isinstance(entry["node"], bool) and \
                        isinstance(entry.get("bone"), str):
                    found[entry["node"]] = entry["bone"]
    return found


# ---- small math ----

def rotation_of(m):
    """The unit quaternion (x, y, z, w) of the 4x4 matrix m (column by column), with a uniform scale taken out. Refuses shear and a
    scale that is not uniform."""
    cols = [(m[0], m[1], m[2]), (m[4], m[5], m[6]), (m[8], m[9], m[10])]
    lengths = [math.sqrt(sum(v * v for v in c)) for c in cols]
    if min(lengths) < 1e-9 or max(lengths) / min(lengths) > 1.001:
        fail("a joint has a scale that is not the same on the three axes")
    r = [[cols[c][row] / lengths[c] for c in range(3)] for row in range(3)]
    for a in range(3):
        for b in range(a + 1, 3):
            if abs(sum(r[k][a] * r[k][b] for k in range(3))) > 1e-3:
                fail("a joint has a shear")
    if (r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
            r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0])) < 0:
        fail("a joint has a negative scale")
    return matrix_to_quat(r)


def matrix_to_quat(r):
    trace = r[0][0] + r[1][1] + r[2][2]
    if trace > 0:
        s = math.sqrt(trace + 1.0) * 2
        q = ((r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, 0.25 * s)
    elif r[0][0] > r[1][1] and r[0][0] > r[2][2]:
        s = math.sqrt(1.0 + r[0][0] - r[1][1] - r[2][2]) * 2
        q = (0.25 * s, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s)
    elif r[1][1] > r[2][2]:
        s = math.sqrt(1.0 + r[1][1] - r[0][0] - r[2][2]) * 2
        q = ((r[0][1] + r[1][0]) / s, 0.25 * s, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s)
    else:
        s = math.sqrt(1.0 + r[2][2] - r[0][0] - r[1][1]) * 2
        q = ((r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, 0.25 * s, (r[1][0] - r[0][1]) / s)
    n = math.sqrt(sum(v * v for v in q)) or 1.0
    return tuple(v / n for v in q)


def quat_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def quat_conj(q):
    return (-q[0], -q[1], -q[2], q[3])


def quat_rotate(q, v):
    p = quat_mul(quat_mul(q, (v[0], v[1], v[2], 0.0)), quat_conj(q))
    return (p[0], p[1], p[2])


def slerp(a, b, t):
    dot = sum(x * y for x, y in zip(a, b))
    if dot < 0:
        b = tuple(-v for v in b)
        dot = -dot
    if dot > 0.9995:
        out = tuple(x + (y - x) * t for x, y in zip(a, b))
    else:
        theta = math.acos(min(1.0, dot))
        s = math.sin(theta)
        wa, wb = math.sin((1 - t) * theta) / s, math.sin(t * theta) / s
        out = tuple(wa * x + wb * y for x, y in zip(a, b))
    n = math.sqrt(sum(v * v for v in out)) or 1.0
    return tuple(v / n for v in out)


def axes_matrix(rows, scale):
    """The 3x3 matrix of --map as rows of (sign * scale) at the column of the axis."""
    m = [[0.0] * 3 for _ in range(3)]
    for i, (sign, axis) in enumerate(rows):
        m[i][axis] = sign
    return m


def rotate_by_map(m, q):
    """The quaternion q, seen in the axes of --map (a rotation q' = M q M^T; M may be a reflection)."""
    x, y, z, w = q
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    mr = [[sum(m[i][k] * r[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    out = [[sum(mr[i][k] * m[j][k] for k in range(3)) for j in range(3)] for i in range(3)]
    return matrix_to_quat(out)


def map_point(m, scale, p):
    return tuple(scale * sum(m[i][k] * p[k] for k in range(3)) for i in range(3))


# ---- the model ----

class Joint:
    def __init__(self, node):
        self.node = node
        self.parent = -1
        self.bone = None


def node_trs(doc, node):
    """The local (translation, rotation, scale) of a node from its fields. A node with a matrix is refused for a joint."""
    t = ms.number_list(node.get("translation"), 3, (0.0, 0.0, 0.0))
    r = ms.number_list(node.get("rotation"), 4, (0.0, 0.0, 0.0, 1.0))
    s = ms.number_list(node.get("scale"), 3, (1.0, 1.0, 1.0))
    return t, r, s


def read_skinned(doc, binary, skin_index):
    """Return (positions at rest, uvs, tris, per vertex [(joint list index, weight)], joint node numbers, worlds)."""
    nodes = ms.need_list(doc, "nodes")
    skins = ms.need_list(doc, "skins")
    meshes = ms.need_list(doc, "meshes")
    if not skins:
        fail("the file has no skin. Use tools/model_convert.py for a model with no skeleton")
    if not 0 <= skin_index < len(skins):
        fail(f"--skin {skin_index}: the file has {len(skins)} skins")
    skin = skins[skin_index]
    joints = skin.get("joints")
    if not isinstance(joints, list) or not joints or any(not isinstance(j, int) or isinstance(j, bool) or not 0 <= j < len(nodes) for j in joints):
        fail("the skin has bad joints")
    if len(set(joints)) != len(joints):
        fail("the skin names a joint twice")
    worlds = ms.node_worlds(doc)
    if "inverseBindMatrices" in skin:
        inverse = ms.read_accessor(doc, binary, skin["inverseBindMatrices"], ("MAT4",), (5126,), len(joints))
    else:
        inverse = [ms.IDENTITY] * len(joints)
    matrices = [ms.mat_mul(worlds[j], inverse[n]) for n, j in enumerate(joints)]
    positions, uvs, tris, influence = [], [], [], []
    for node_number, node in enumerate(nodes):
        if "mesh" not in node or node.get("skin") != skin_index:
            continue
        mesh_number = node["mesh"]
        if not isinstance(mesh_number, int) or isinstance(mesh_number, bool) or not 0 <= mesh_number < len(meshes):
            fail("a node names a mesh that does not exist")
        for primitive in ms.need_list(meshes[mesh_number], "primitives"):
            if primitive.get("mode", mc.TRIANGLES) != mc.TRIANGLES:
                fail("only triangle lists are supported")
            attributes = primitive.get("attributes", {})
            if not all(key in attributes for key in ("POSITION", "JOINTS_0", "WEIGHTS_0")):
                fail("a primitive of the skinned mesh needs POSITION, JOINTS_0 and WEIGHTS_0")
            pos = ms.read_accessor(doc, binary, attributes["POSITION"], ("VEC3",), (5126,))
            count = len(pos)
            uv = ms.read_accessor(doc, binary, attributes["TEXCOORD_0"], ("VEC2",), (5126, 5121, 5123), count) \
                if "TEXCOORD_0" in attributes else [(0.0, 0.0)] * count
            ids = ms.read_accessor(doc, binary, attributes["JOINTS_0"], ("VEC4",), (5121, 5123), count)
            weights = ms.read_accessor(doc, binary, attributes["WEIGHTS_0"], ("VEC4",), (5126, 5121, 5123), count)
            if "indices" in primitive:
                flat = [i[0] for i in ms.read_accessor(doc, binary, primitive["indices"], ("SCALAR",), (5121, 5123, 5125))]
            else:
                flat = list(range(count))
            if len(flat) % 3 or any(i >= count for i in flat):
                fail("a primitive has bad indices")
            base = len(positions)
            if base + count > mc.MAX_VERTS or len(tris) + len(flat) // 3 > mc.MAX_TRIS:
                fail(f"the model has more than {mc.MAX_VERTS} vertices or {mc.MAX_TRIS} triangles. Reduce it first (tools/model_split.py)")
            for p, ji, wi in zip(pos, ids, weights):
                entries = [(j, w) for j, w in zip(ji, wi) if w > 0.0]
                if any(j >= len(joints) for j, _ in entries):
                    fail("a vertex uses a joint that the skin does not have")
                total = sum(w for _, w in entries)
                if total <= 0.0:
                    positions.append(ms.apply_point(worlds[node_number], p))
                    influence.append([])
                    continue
                x = y = z = 0.0
                for j, w in entries:
                    q = ms.apply_point(matrices[j], p)
                    x += q[0] * w / total
                    y += q[1] * w / total
                    z += q[2] * w / total
                positions.append((x, y, z))
                influence.append([(j, w / total) for j, w in entries])
            uvs.extend(uv)
            for k in range(0, len(flat), 3):
                tris.append((base + flat[k], base + flat[k + 1], base + flat[k + 2]))
    if not tris:
        fail("no mesh uses this skin")
    return positions, uvs, tris, influence, joints, worlds


def find_parents(doc, joints):
    """For each joint (by list index) the list index of its nearest ancestor that is a joint, or -1."""
    nodes = ms.need_list(doc, "nodes")
    parent_node = {}
    for index, node in enumerate(nodes):
        for child in node.get("children", []):
            if isinstance(child, int) and not isinstance(child, bool) and 0 <= child < len(nodes):
                parent_node[child] = index
    where = {node: i for i, node in enumerate(joints)}
    result = []
    for node in joints:
        at, seen = parent_node.get(node), 0
        while at is not None and at not in where:
            at = parent_node.get(at)
            seen += 1
            if seen > len(nodes):
                fail("the nodes form a loop")
        result.append(where[at] if at is not None else -1)
    return result


def assign_bones(doc, joints, names, bones_map, use_bones, world_x):
    """The bone number (0 to 14) or None for each joint. world_x is the x of each joint after --map, to find the side a."""
    if not use_bones:
        return [None] * len(joints)
    humanoid = vrm_humanoid(doc)
    vrm_names = {
        "hips": "hips", "spine": "chest", "head": "head",
        "leftUpperArm": ("upper_arm", "l"), "leftLowerArm": ("lower_arm", "l"), "leftHand": ("hand", "l"),
        "rightUpperArm": ("upper_arm", "r"), "rightLowerArm": ("lower_arm", "r"), "rightHand": ("hand", "r"),
        "leftUpperLeg": ("upper_leg", "l"), "leftLowerLeg": ("lower_leg", "l"), "leftFoot": ("foot", "l"),
        "rightUpperLeg": ("upper_leg", "r"), "rightLowerLeg": ("lower_leg", "r"), "rightFoot": ("foot", "r"),
    }
    chosen = {}
    for index, node in enumerate(joints):
        name = names[index]
        if name in bones_map:
            mapped = bones_map[name]
            if mapped != "none":
                chosen[index] = BONE_NAMES.index(mapped)
            continue
        wanted = vrm_names.get(humanoid.get(node)) if node in humanoid else generic_bone(name)
        if wanted is not None:
            chosen[index] = wanted
    # Resolve the model sides to the sides of the game: the side with the smaller x is "a".
    sides = {}
    for part in PARTS:
        pair = {s: [i for i, w in chosen.items() if w == (part, s)] for s in ("l", "r")}
        if pair["l"] and pair["r"]:
            sides[part] = "l" if world_x[pair["l"][0]] < world_x[pair["r"][0]] else "r"
    result = [None] * len(joints)
    used = set()
    for index, wanted in chosen.items():
        if isinstance(wanted, int):
            bone = wanted
        elif isinstance(wanted, tuple):
            part, side = wanted
            if part not in sides:
                continue
            bone = BONE_NAMES.index(f"{part}_{'a' if sides[part] == side else 'b'}")
        else:
            bone = BONE_NAMES.index(wanted)
        if bone in used:
            continue  # the first joint of a bone keeps it
        used.add(bone)
        result[index] = bone
    return result


def choose_joints(count, parents, bones, influence, limit):
    """The list indices that stay: every joint with a bone, then the joints with the most weight, up to limit."""
    weight = [0.0] * count
    for entries in influence:
        for j, w in entries:
            weight[j] += w
    keep = [i for i in range(count) if bones[i] is not None]
    rest = sorted((i for i in range(count) if bones[i] is None), key=lambda i: -weight[i])
    for i in rest:
        if len(keep) >= limit:
            break
        if weight[i] > 0.0:
            keep.append(i)
    if not keep:
        keep = [0]
    return sorted(keep)


def read_animation_values(doc, binary, sampler, path):
    inputs = ms.read_accessor(doc, binary, sampler.get("input"), ("SCALAR",), (5126,))
    width = "VEC4" if path == "rotation" else "VEC3"
    outputs = ms.read_accessor(doc, binary, sampler.get("output"), (width,), (5126,))
    mode = sampler.get("interpolation", "LINEAR")
    if mode not in ("LINEAR", "STEP", "CUBICSPLINE"):
        fail(f"the interpolation {mode} is not known")
    if mode == "CUBICSPLINE":
        if len(outputs) != 3 * len(inputs):
            fail("a cubic spline sampler has a wrong number of values")
        outputs = outputs[1::3]
    elif len(outputs) != len(inputs):
        fail("a sampler has a different number of times and values")
    times = [t[0] for t in inputs]
    if any(b <= a for a, b in zip(times, times[1:])):
        fail("the times of a sampler do not rise")
    return times, outputs, mode


def sample(times, values, mode, t, rotation):
    if t <= times[0]:
        return values[0]
    if t >= times[-1]:
        return values[-1]
    i = max(k for k in range(len(times)) if times[k] <= t)
    if mode == "STEP":
        return values[i]
    u = (t - times[i]) / (times[i + 1] - times[i])
    if rotation:
        return slerp(values[i], values[i + 1], u)
    return tuple(a + (b - a) * u for a, b in zip(values[i], values[i + 1]))


def build_clips(doc, binary, joints, keep, parents, fps, mapper):
    """The CLIP chunk body, or None when the file has no animation. mapper(joint index, world matrix) gives the local pose."""
    nodes = ms.need_list(doc, "nodes")
    animations = ms.need_list(doc, "animations")
    if not animations:
        return None
    clips = []
    for number, animation in enumerate(animations[:MAX_CLIPS]):
        channels = []
        for channel in animation.get("channels", []):
            target = channel.get("target", {})
            path = target.get("path")
            if path not in ("translation", "rotation") or not isinstance(target.get("node"), int):
                continue
            samplers = animation.get("samplers", [])
            if not isinstance(channel.get("sampler"), int) or not 0 <= channel["sampler"] < len(samplers):
                fail("a channel names a sampler that does not exist")
            times, values, mode = read_animation_values(doc, binary, samplers[channel["sampler"]], path)
            channels.append((target["node"], path, times, values, mode))
        if not channels:
            continue
        end = max(c[2][-1] for c in channels)
        start = min(c[2][0] for c in channels)
        if end - start < MIN_SECONDS:
            continue
        if end - start > MAX_SECONDS:
            fail(f"animation {number} is longer than {MAX_SECONDS:g} seconds")
        stamps = sorted({round(t - start, 6) for c in channels for t in c[2]})
        if fps:
            count = int(math.floor((end - start) * fps)) + 1
            stamps = [i / fps for i in range(count)]
            if stamps[-1] < end - start - 1e-6:
                stamps.append(end - start)
        if len(stamps) > MAX_KEYS:
            fail(f"animation {number} has {len(stamps)} times, and a track holds {MAX_KEYS}. Use --clip-fps with a lower number")
        by_node = {}
        for node, path, times, values, mode in channels:
            by_node.setdefault(node, {})[path] = (times, values, mode)
        tracks = {i: {"rot": [], "pos": []} for i in keep}
        for stamp in stamps:
            local = []
            for node in nodes:
                local.append([node_trs(doc, node)[0], node_trs(doc, node)[1]])
            for node, paths in by_node.items():
                if node >= len(local):
                    continue
                for path, (times, values, mode) in paths.items():
                    value = sample(times, values, mode, stamp + start, path == "rotation")
                    local[node][0 if path == "translation" else 1] = value
            worlds = animated_worlds(doc, local)
            for i in keep:
                tracks[i]["rot"].append((stamp, mapper(i, worlds)))
        clips.append((f"anim{number}" if not animation.get("name") else clean_name(animation["name"], number), end - start, tracks, stamps))
    return clips


def clean_name(name, number):
    text = re.sub(r"[^a-z0-9_]", "_", str(name).lower())[:15].strip("_")
    return text or f"anim{number}"


def animated_worlds(doc, local):
    nodes = ms.need_list(doc, "nodes")
    parent = [None] * len(nodes)
    for index, node in enumerate(nodes):
        for child in node.get("children", []):
            if isinstance(child, int) and not isinstance(child, bool) and 0 <= child < len(nodes):
                parent[child] = index
    mats = [ms.mat_trs(t, r, node_trs(doc, nodes[i])[2]) for i, (t, r) in enumerate(local)]
    worlds = [None] * len(nodes)
    for start in range(len(nodes)):
        chain, at = [], start
        while at is not None and worlds[at] is None:
            chain.append(at)
            at = parent[at]
        base = worlds[at] if at is not None else ms.IDENTITY
        for n in reversed(chain):
            base = ms.mat_mul(base, mats[n])
            worlds[n] = base
    return worlds


def convert(data, scale=1.0, axes="x,y,z", flip_v=False, bones_text="", use_bones=True, skin_index=0, fps=0, clips=True):
    if len(data) > mc.MAX_INPUT:
        fail("the input file is larger than 16 MB")
    try:
        doc, binary = ms.read_document(data)
        return convert_document(doc, binary, scale, axes, flip_v, bones_text, use_bones, skin_index, fps, clips)
    except SkinError:
        raise
    except ms.SplitError as error:
        raise SkinError(str(error))
    except mc.ConvertError as error:
        raise SkinError(str(error))
    except (KeyError, TypeError, ValueError, AttributeError, IndexError, OverflowError, RecursionError, struct.error):
        raise SkinError("the file has a field of a wrong type or a wrong value")


SPRING_MAX_CHAINS = 64
SPRING_MAX_JOINTS = 16
SPRING_MAX_COLLIDERS = 32


def spring_roots(doc):
    """The spring chains of a VRM file: [(list of nodes, stiffness, drag, gravity)]. A chain starts at its root and goes down the child
    that has the most joints below it. VRM 0.x has bone groups and VRM 1.0 has springs with a list of joints."""
    nodes = doc.get("nodes", [])
    size = {}

    def count(n, depth=0):
        if n in size:
            return size[n]
        if depth > len(nodes):
            return 1
        size[n] = 1 + sum(count(c, depth + 1) for c in nodes[n].get("children", []) if isinstance(c, int) and 0 <= c < len(nodes))
        return size[n]

    def first_child_path(root):
        path, at = [root], root
        while len(path) < SPRING_MAX_JOINTS:
            kids = [c for c in nodes[at].get("children", []) if isinstance(c, int) and 0 <= c < len(nodes)]
            if not kids:
                break
            at = max(kids, key=count)
            path.append(at)
        return path

    def vec(value):
        try:
            return (float(value.get("x", 0.0)), float(value.get("y", 0.0)), float(value.get("z", 0.0)))
        except (AttributeError, TypeError, ValueError):
            return (0.0, 0.0, 0.0)

    def valid_node(n):
        return isinstance(n, int) and not isinstance(n, bool) and 0 <= n < len(nodes)

    chains = []
    extensions = doc.get("extensions", {}) if isinstance(doc.get("extensions"), dict) else {}
    old = extensions.get("VRM", {}).get("secondaryAnimation", {}) if isinstance(extensions.get("VRM"), dict) else {}
    # A collider is (node, offset in the space of the node, radius, tail or None). VRM 0.x has spheres only.
    old_groups = []
    for group in old.get("colliderGroups", []) or []:
        specs = []
        if isinstance(group, dict) and valid_node(group.get("node")):
            for c in group.get("colliders", []) or []:
                if isinstance(c, dict):
                    specs.append((group["node"], vec(c.get("offset", {})), c.get("radius", 0.0), None))
        old_groups.append(specs)
    for group in old.get("boneGroups", []) or []:
        specs = []
        for index in group.get("colliderGroups", []) or []:
            if isinstance(index, int) and not isinstance(index, bool) and 0 <= index < len(old_groups):
                specs += old_groups[index]
        for root in group.get("bones", []) or []:
            if valid_node(root):
                chains.append((first_child_path(root), group.get("stiffiness", 1.0), group.get("dragForce", 0.4), group.get("gravityPower", 0.0), specs))
    new = extensions.get("VRMC_springBone", {}) if isinstance(extensions.get("VRMC_springBone"), dict) else {}
    shapes = []
    for c in new.get("colliders", []) or []:
        spec = None
        if isinstance(c, dict) and valid_node(c.get("node")) and isinstance(c.get("shape"), dict):
            shape = c["shape"]
            if isinstance(shape.get("sphere"), dict):
                spec = (c["node"], vec(shape["sphere"].get("offset", {})), shape["sphere"].get("radius", 0.0), None)
            elif isinstance(shape.get("capsule"), dict):
                cap = shape["capsule"]
                spec = (c["node"], vec(cap.get("offset", {})), cap.get("radius", 0.0), vec(cap.get("tail", {})))
        shapes.append(spec)
    new_groups = []
    for group in new.get("colliderGroups", []) or []:
        specs = []
        for index in (group.get("colliders", []) if isinstance(group, dict) else []) or []:
            if isinstance(index, int) and not isinstance(index, bool) and 0 <= index < len(shapes) and shapes[index] is not None:
                specs.append(shapes[index])
        new_groups.append(specs)
    for spring in new.get("springs", []) or []:
        listed = [j for j in spring.get("joints", []) or [] if isinstance(j, dict) and valid_node(j.get("node"))]
        specs = []
        for index in spring.get("colliderGroups", []) or []:
            if isinstance(index, int) and not isinstance(index, bool) and 0 <= index < len(new_groups):
                specs += new_groups[index]
        if len(listed) >= 1:
            first = listed[0]
            chains.append(([j["node"] for j in listed][:SPRING_MAX_JOINTS], first.get("stiffness", 1.0), first.get("dragForce", 0.5),
                           first.get("gravityPower", 0.0), specs))
    return chains


def spring_file_rules(text):
    """The [rule WORD] sections of a spring file as entries for spring_chunk: WORD=stiffness,drag,gravity, with - for a number that is not set."""
    entries, current = [], None
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].strip()
        if line.startswith("[") and line.endswith("]"):
            kind, _, name = line[1:-1].strip().partition(" ")
            current = {} if kind == "rule" and name.strip() else None
            if current is not None:
                entries.append((name.strip(), current))
        elif current is not None and "=" in line:
            key, _, value = line.partition("=")
            current[key.strip().lower()] = value.strip()
    out = []
    for word, keys in entries:
        unknown = set(keys) - {"stiffness", "drag", "gravity", "colliders"}
        if unknown:
            fail(f"spring file: rule {word} has a key that is not known: {sorted(unknown)[0]}")
        out.append(word + "=" + ",".join(keys.get(k, "-") for k in ("stiffness", "drag", "gravity")))
    return out


def spring_file_has_chains(text):
    return any(line.split("#", 1)[0].strip().startswith("[chain ") for line in text.splitlines())


def spring_file_roots(doc, text, rules_only=False):
    """The spring chains of a small text file, for a model that has no VRM data (a glb from Blender, Mixamo and others). The same result as spring_roots.

        [collider head]          a sphere that is fixed to a node (the name of the node)
        node = Head
        offset = 0, 0.05, 0      the center, in the space of the node (default 0, 0, 0)
        radius = 0.1
        tail = 0, 0.2, 0         optional: a capsule from offset to tail, in the same space

        [chain hair]             a chain of nodes
        root = Hair.001          the chain goes down from this node, by the child with most joints below it
        joints = a, b, c         or a list of nodes, each a child of the one before
        stiffness = 0.4          each of these is optional (1, 0.4, 0)
        drag = 0.1
        gravity = 4
        colliders = head, body   names of [collider NAME] sections that the chain hits

        [rule hair]              changes the numbers of the chains of the model (the VRM chains, or the [chain] sections of this file) whose root
        stiffness = 0.3          has the word "hair" in its name. Each key is optional, and the first rule that matches a chain wins. A rule
        drag = 0.1               is how a person tunes one model. The tool never has a rule of its own.
        gravity = 4
        colliders = skirt        adds [collider] sections of this file to every chain that the rule matches (the collider of a piece of clothing)

    A file with [chain] sections gives all the chains: the VRM data is not read. A file with only [rule] and [collider] sections changes the VRM chains.
    A line that starts with # is a comment. A node is found by its name (the first node with that name)."""
    nodes = doc.get("nodes", [])
    by_name = {}
    for index, node in enumerate(nodes):
        by_name.setdefault(str(node.get("name", "")), index)
    sections, current = [], None
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            kind, _, name = line[1:-1].strip().partition(" ")
            if kind not in ("chain", "collider", "rule") or not name.strip():
                fail(f"spring file, line {number}: a section is [chain NAME], [collider NAME] or [rule WORD]")
            current = (kind, name.strip(), {})
            sections.append(current)
        elif "=" in line and current is not None:
            key, _, value = line.partition("=")
            current[2][key.strip().lower()] = value.strip()
        else:
            fail(f"spring file, line {number}: a line is KEY = VALUE inside a section")

    def numbers(value, count, what):
        try:
            found = [float(v) for v in value.split(",")]
        except ValueError:
            fail(f"spring file: {what} is not a list of numbers")
        if len(found) != count:
            fail(f"spring file: {what} needs {count} numbers")
        return tuple(found)

    def node_of(name, what):
        if name not in by_name:
            fail(f"spring file: {what} names a node that is not in the model: {name}")
        return by_name[name]

    children = {}

    def count(n, depth=0):
        if n in children:
            return children[n]
        if depth > len(nodes):
            return 1
        children[n] = 1 + sum(count(c, depth + 1) for c in nodes[n].get("children", []) if isinstance(c, int) and 0 <= c < len(nodes))
        return children[n]

    colliders = {}
    for kind, name, keys in sections:
        if kind == "collider":
            node = node_of(keys.get("node", ""), f"collider {name}")
            offset = numbers(keys.get("offset", "0, 0, 0"), 3, f"offset of collider {name}")
            try:
                radius = float(keys.get("radius", ""))
            except ValueError:
                fail(f"spring file: collider {name} needs a radius")
            tail = numbers(keys["tail"], 3, f"tail of collider {name}") if "tail" in keys else None
            colliders[name] = (node, offset, radius, tail)
    if rules_only:
        # The colliders that the [rule] sections add (the colliders of the clothes, for example), as (word, specs).
        out = []
        for kind, name, keys in sections:
            if kind == "rule" and keys.get("colliders"):
                refs = [c.strip() for c in keys["colliders"].split(",") if c.strip()]
                for ref in refs:
                    if ref not in colliders:
                        fail(f"spring file: rule {name} names a collider that is not defined: {ref}")
                out.append((name.lower(), [colliders[ref] for ref in refs]))
        return out
    chains = []
    for kind, name, keys in sections:
        if kind != "chain":
            continue
        if "joints" in keys:
            path = [node_of(j.strip(), f"chain {name}") for j in keys["joints"].split(",") if j.strip()]
        elif "root" in keys:
            path = [node_of(keys["root"], f"chain {name}")]
            while len(path) < SPRING_MAX_JOINTS:
                kids = [c for c in nodes[path[-1]].get("children", []) if isinstance(c, int) and 0 <= c < len(nodes)]
                if not kids:
                    break
                path.append(max(kids, key=count))
        else:
            fail(f"spring file: chain {name} needs root or joints")
        specs = []
        for ref in [c.strip() for c in keys.get("colliders", "").split(",") if c.strip()]:
            if ref not in colliders:
                fail(f"spring file: chain {name} names a collider that is not defined: {ref}")
            specs.append(colliders[ref])
        try:
            chains.append((path[:SPRING_MAX_JOINTS], float(keys.get("stiffness", 1.0)), float(keys.get("drag", 0.4)), float(keys.get("gravity", 0.0)), specs))
        except ValueError:
            fail(f"spring file: chain {name} has a number that is wrong")
    return chains


def clamp(value, low, high):
    try:
        value = float(value)
    except (TypeError, ValueError):
        return low
    return low if not value == value else min(max(value, low), high)


class SkinPlan:
    """The skeleton, the choice of joints and the clips of one model. A part of a model (one material) gets its own SKIN chunk from it, and
    all parts get the same SKEL and CLIP chunks. It holds plain data, so a process of a pool can take it."""

    def __init__(self, doc, binary, joint_nodes, worlds, weight_lists, m, to_new, bones_text="", use_bones=True, fps=0, clips=True, spring=None, spring_text=None, spring_scale=1.0):
        nodes = ms.need_list(doc, "nodes")
        self.names = [str(nodes[n].get("name", f"joint{i}")) for i, n in enumerate(joint_nodes)]
        parents_all = find_parents(doc, joint_nodes)
        world_pos = [to_new((worlds[n][12], worlds[n][13], worlds[n][14])) for n in joint_nodes]
        bones_map = parse_bones_file(bones_text) if bones_text else {}
        self.bones_all = assign_bones(doc, joint_nodes, self.names, bones_map, use_bones, [p[0] for p in world_pos])
        influence = [e for e in weight_lists if e]
        keep = choose_joints(len(joint_nodes), parents_all, self.bones_all, influence, MAX_JOINTS)
        kept = set(keep)
        self.new_parent = {}
        for i in keep:
            at = parents_all[i]
            while at != -1 and at not in kept:
                at = parents_all[at]
            self.new_parent[i] = at
        # A joint that goes passes its weight to its nearest ancestor that stays (the first joint when none does).
        self.heir = {}
        for i in range(len(joint_nodes)):
            at = i
            while at != -1 and at not in kept:
                at = parents_all[at]
            self.heir[i] = at if at != -1 else keep[0]
        self.order = sorted(keep, key=lambda i: (depth(self.new_parent, i), i))
        self.index_of = {i: n for n, i in enumerate(self.order)}
        self.root = self.index_of[keep[0]]
        self.hips = next((self.index_of[i] for i in self.order if self.bones_all[i] == 0), self.root)
        self.joint_count = len(joint_nodes)
        self.rest_pos = world_pos
        self.worlds = worlds
        self.to_new = to_new
        self.parents_all = parents_all
        self.joint_nodes = joint_nodes

        def local_pose(i, worlds_now):
            w = worlds_now[joint_nodes[i]]
            q = rotate_by_map(m, rotation_of(w))
            t = to_new((w[12], w[13], w[14]))
            p = self.new_parent[i]
            if p == -1:
                return q, t
            wp = worlds_now[joint_nodes[p]]
            qp = rotate_by_map(m, rotation_of(wp))
            tp = to_new((wp[12], wp[13], wp[14]))
            d = (t[0] - tp[0], t[1] - tp[1], t[2] - tp[2])
            return quat_mul(quat_conj(qp), q), quat_rotate(quat_conj(qp), d)

        skel = bytearray(struct.pack("<I", len(self.order)))
        for i in self.order:
            q, t = local_pose(i, worlds)
            bone = self.bones_all[i]
            parent = -1 if self.new_parent[i] == -1 else self.index_of[self.new_parent[i]]
            skel += struct.pack("<iI3f4f", parent, NO_BONE if bone is None else bone, *t, *q)
        self.skel = bytes(skel)
        self.clip = None
        if clips:
            made = build_clips(doc, binary, joint_nodes, self.order, self.new_parent, fps, local_pose)
            if made:
                self.clip = clip_chunk(made, self.order, self.index_of)
        # The size of the model in the file, as a number of times the size here: the colliders are lengths, so they take it too (skin_spring.py).
        self.spring_scale = spring_scale
        self.spring = self.spring_chunk(doc, spring, spring_text) if spring is not None else None

    def spring_chunk(self, doc, match, text=None):
        """The chunk SPRG for the chains of the file. Every chain is taken, with the numbers of the file. An entry of match is a rule: WORD or
        WORD=stiffness,drag,gravity. A rule whose word is in the name of the root of a chain gives the numbers of that chain. With the entry "only" a
        chain that no rule matches is left out.
        A joint that the skeleton dropped is skipped. A chain stops where a joint is not a child of the one before it in the skeleton, or has a bone of the game. A chain with a pivot that
        moves in another chain, or with a joint that another chain moves, is left out. Return None when no chain is left."""
        nodes = doc.get("nodes", [])
        where = {node: i for i, node in enumerate(self.joint_nodes)}
        rules, only = [], False
        if text is not None:
            match = list(match) + spring_file_rules(text)
        for entry in match:
            if entry.strip().lower() == "only":
                only = True
                continue
            word, _, numbers = entry.partition("=")
            try:
                values = [None if v.strip() == "-" else float(v) for v in numbers.split(",")] if numbers else []
            except ValueError:
                fail("a spring rule has a number that is wrong")
            if len(values) not in (0, 3):
                fail("a spring rule is WORD or WORD=stiffness,drag,gravity")
            rules.append((word.strip().lower(), values))
        chains = []
        from_file = text is not None and spring_file_has_chains(text)
        extras = spring_file_roots(doc, text, rules_only=True) if text is not None else []
        for path, stiffness, drag, gravity, specs in (spring_file_roots(doc, text) if from_file else spring_roots(doc)):
            name = str(nodes[path[0]].get("name", "")).lower()
            # The first rule whose word is in the name of the root decides. A rule with three numbers replaces the numbers of the file.
            found = next((values for word, values in rules if word in name), None)
            specs = list(specs) + [spec for word, more in extras if word in name for spec in more]
            if only and found is None:
                continue
            if found:
                stiffness, drag, gravity = (old if new is None else new for old, new in zip((stiffness, drag, gravity), found))
            # A joint at the start that the skeleton dropped (no weight) is skipped: the chain starts at the first joint that stays.
            path = list(path)
            while path and (path[0] not in where or where[path[0]] not in self.index_of):
                path.pop(0)
            if not path:
                continue
            root = where[path[0]]
            pivot = self.new_parent[root]
            if pivot == -1:
                continue
            ids, last = [self.index_of[pivot]], pivot
            for node in path:
                i = where.get(node)
                if i is None or i not in self.index_of:
                    # A joint in the middle that the skeleton dropped (no weight) is skipped, as at the start. The next joint that stays has the last
                    # joint of the chain as its parent, because a dropped joint passes its children to its nearest ancestor that stays.
                    continue
                if self.new_parent[i] != last or self.bones_all[i] is not None:
                    break
                ids.append(self.index_of[i])
                last = i
            if len(ids) >= 2:
                chains.append((ids, clamp(stiffness, 0.0, 4.0), clamp(drag, 0.0, 1.0), clamp(gravity, 0.0, 20.0), specs))
        moving = set()
        kept = []
        for ids, *numbers in chains:
            if any(j in moving for j in ids[1:]) or len(kept) >= SPRING_MAX_CHAINS:
                continue
            moving.update(ids[1:])
            kept.append((ids, *numbers))
        kept = [c for c in kept if c[0][0] not in moving]
        if not kept:
            return None
        table, masks = [], []
        for ids, stiffness, drag, gravity, specs in kept:
            mask = 0
            for sphere in self.collider_spheres(doc, specs):
                key = (sphere[0], round(sphere[1][0], 4), round(sphere[1][1], 4), round(sphere[1][2], 4), round(sphere[2], 4))
                if key not in table:
                    if len(table) >= SPRING_MAX_COLLIDERS:
                        continue
                    table.append(key)
                mask |= 1 << table.index(key)
            masks.append(mask)
        out = bytearray(struct.pack("<I", len(kept)))
        for (ids, stiffness, drag, gravity, _), mask in zip(kept, masks):
            out += struct.pack("<IfffI", len(ids), stiffness, drag, gravity, mask) + b"".join(struct.pack("<I", j) for j in ids)
        out += struct.pack("<I", len(table))
        for joint, ox, oy, oz, radius in table:
            out += struct.pack("<I4f", joint, ox, oy, oz, radius)
        return bytes(out)

    def collider_spheres(self, doc, specs):
        """The colliders of a chain as spheres: [(joint index in the skeleton, offset from the joint at rest, radius)]. A collider is fixed to the
        nearest joint that stays, at or above its node. A capsule becomes a few spheres on its line. A sphere that does not fit the limits of the
        chunk is left out."""
        nodes = doc.get("nodes", [])
        parent_node = {}
        for index, node in enumerate(nodes):
            for child in node.get("children", []):
                if isinstance(child, int) and not isinstance(child, bool) and 0 <= child < len(nodes):
                    parent_node[child] = index
        where = {node: i for i, node in enumerate(self.joint_nodes)}
        zero, one = self.to_new((0.0, 0.0, 0.0)), self.to_new((1.0, 0.0, 0.0))
        unit = math.dist(zero, one)
        found = []
        for node, offset, radius, tail in specs:
            at, target, hops = node, None, 0
            while at is not None and hops <= len(nodes):
                if at in where:
                    i = where[at]
                    target = i if i in self.index_of else self.heir.get(i)
                    break
                at, hops = parent_node.get(at), hops + 1
            if target is None or target not in self.index_of:
                continue
            m = self.worlds[node]

            def place(o):
                w = (m[0] * o[0] + m[4] * o[1] + m[8] * o[2] + m[12], m[1] * o[0] + m[5] * o[1] + m[9] * o[2] + m[13],
                     m[2] * o[0] + m[6] * o[1] + m[10] * o[2] + m[14])
                return self.to_new(w)

            centers = [place(offset)]
            try:
                size = float(radius) * unit * self.spring_scale
            except (TypeError, ValueError):
                continue
            if tail is not None:
                end = place(tail)
                count = min(6, max(2, math.ceil(math.dist(centers[0], end) / max(size, 1e-6)) + 1))
                centers = [tuple(a + (b - a) * k / (count - 1) for a, b in zip(centers[0], end)) for k in range(count)]
            for c in centers:
                rest = self.rest_pos[target]
                off = tuple((c[k] - rest[k]) * self.spring_scale for k in range(3))
                if size >= 0.005 and all(abs(v) <= 4.0 for v in off) and size == size:
                    found.append((self.index_of[target], off, min(size, 1.0)))
        return found

    def reduce(self, entries):
        """The weights of a place after the joints are cut: [(index in the skeleton, weight)], at most 4, largest first, as 8 bit numbers
        that sum to 255."""
        merged = {}
        for j, w in entries or []:
            merged[self.heir[j]] = merged.get(self.heir[j], 0.0) + w
        if not merged:
            # A place with no skin follows the hips.
            return [(self.hips, 255)]
        top = sorted(merged.items(), key=lambda kv: -kv[1])[:4]
        total = sum(w for _, w in top)
        shares = [w / total * 255 for _, w in top]
        weights = [int(x) for x in shares]
        for k in sorted(range(len(top)), key=lambda k: -(shares[k] - weights[k]))[:255 - sum(weights)]:
            weights[k] += 1
        return [(self.index_of[j], w) for (j, _), w in zip(top, weights)]

    def skin_chunk(self, weight_lists):
        out = bytearray()
        for entries in weight_lists:
            red = self.reduce(entries)
            slots = [j for j, _ in red]
            weights = [w for _, w in red]
            while len(slots) < 4:
                slots.append(slots[0])
                weights.append(0)
            out += bytes(slots) + bytes(weights)
        return bytes(out)

    def add_to_part(self, model, weight_lists):
        body = model + mc.chunk(b"SKEL", self.skel) + mc.chunk(b"SKIN", self.skin_chunk(weight_lists))
        if self.clip is not None:
            body += mc.chunk(b"CLIP", self.clip)
        if self.spring is not None:
            body += mc.chunk(b"SPRG", self.spring)
        if len(body) > mc.MAX_FILE:
            fail("a part is larger than 1 MB with the skin and the clips. Use --clip-fps with a lower number, or fewer clips")
        return body


def convert_document(doc, binary, scale, axes, flip_v, bones_text, use_bones, skin_index, fps, clips):
    rows = mc.parse_map(axes)
    if not mc.finite(scale) or scale == 0.0:
        fail("--scale must be a finite number that is not 0")
    m = axes_matrix(rows, scale)
    positions, uvs, tris, influence, joint_nodes, worlds = read_skinned(doc, binary, skin_index)
    plan = SkinPlan(doc, binary, joint_nodes, worlds, influence, m, lambda p: map_point(m, scale, p), bones_text, use_bones, fps, clips)
    mesh = mc.Mesh()
    mesh.verts = positions
    mesh.tris = tris
    mesh.uvs = [tuple((u, v) for (u, v) in (uvs[t[0]], uvs[t[1]], uvs[t[2]])) for t in tris]
    mesh = mc.transform(mesh, scale, rows, flip_v)
    return plan.add_to_part(mc.write_csm2(mesh, False), influence)


def split_plan_factory(bones_text="", use_bones=True, fps=0, clips=True, spring=None, spring_text=None, spring_scale=1.0):
    """For model_split.convert(skin=...): builds the plan from the groups of the file, after the fit into the cube."""
    def make(doc, binary, groups, info, to_new, factor, rows):
        if "joints" not in info:
            fail("the file has no skin. Use tools/model_split.py without --skin")
        m = axes_matrix(rows, 1.0)
        lists = [e for g in groups.values() for e in g.weights]
        return SkinPlan(doc, binary, info["joints"], info["worlds"], lists, m, to_new, bones_text, use_bones, fps, clips, spring, spring_text, spring_scale)
    return make


def depth(parents, i):
    d = 0
    while parents[i] != -1:
        i = parents[i]
        d += 1
    return d


def clip_chunk(clips, order, index_of):
    out = bytearray(struct.pack("<I", len(clips)))
    names = set()
    for name, length, tracks, stamps in clips:
        base, n = name, 2
        while name in names:
            name = f"{base[:13]}_{n}"
            n += 1
        names.add(name)
        out += name.encode("ascii").ljust(16, b"\0") + struct.pack("<f", max(length, MIN_SECONDS))
        body = bytearray()
        count = 0
        rest = {}
        for i in order:
            rot = tracks[i]["rot"]
            if not rot:
                continue
            first_q, first_t = rot[0][1]
            quats, poses = [], []
            last = None
            for stamp, (q, t) in rot:
                if last is not None and sum(a * b for a, b in zip(q, last)) < 0:
                    q = tuple(-v for v in q)
                last = q
                quats.append((stamp, q))
                poses.append((stamp, t))
            moves_rot = any(max(abs(a - b) for a, b in zip(q, quats[0][1])) > EPSILON for _, q in quats)
            moves_pos = any(max(abs(a - b) for a, b in zip(t, poses[0][1])) > EPSILON for _, t in poses)
            if not moves_rot and not moves_pos:
                continue
            count += 1
            body += struct.pack("<III", index_of[i], len(quats) if moves_rot else 0, len(poses) if moves_pos else 0)
            if moves_rot:
                for stamp, q in quats:
                    body += struct.pack("<f4f", stamp, *q)
            if moves_pos:
                for stamp, t in poses:
                    body += struct.pack("<f3f", stamp, *t)
        out += struct.pack("<I", count) + body
    return bytes(out)


def spring_words(text):
    if text is None:
        return None
    """The words of --spring: "all", or items split by ";" (a comma is inside a rule): WORD or WORD=stiffness,drag,gravity."""
    return [] if text.strip().lower() == "all" else [w.strip() for w in text.replace("|", ";").split(";") if w.strip()]


def main(argv):
    parser = argparse.ArgumentParser(description="Convert a rigged .glb or .vrm model to a CSMo version 2 file with skin and clips.")
    parser.add_argument("input")
    parser.add_argument("output")
    parser.add_argument("--scale", type=float, default=1.0)
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--flip-v", action="store_true")
    parser.add_argument("--bones", metavar="FILE", help="a file of lines <name of the joint>=<bone of the game>")
    parser.add_argument("--no-bones", action="store_true", help="the joints map to no bone (a prop or an item)")
    parser.add_argument("--skin", type=int, default=0, help="the number of the skin of the file")
    parser.add_argument("--clip-fps", type=float, default=0.0, help="sample the clips at this rate")
    parser.add_argument("--no-clips", action="store_true")
    parser.add_argument("--spring", action="store_true", help="write spring bones, from the VRM data of the file")
    parser.add_argument("--spring-file", metavar="FILE", help="write spring bones, with a small file of rules, chains and colliders (see spring_file_roots)")
    parser.add_argument("--split", action="store_true",
                        help="the output is a folder: one part for each material with its picture, as tools/model_split.py, all with one skeleton")
    parser.add_argument("--prefix", default="part", help="with --split, the name of the parts")
    parser.add_argument("--tris", type=int, default=ms.DEFAULT_TRIS, help="with --split, the triangles of all the parts")
    parser.add_argument("--dds", action="store_true", help="with --split, write the pictures as DXT1 (needs numpy)")
    args = parser.parse_args(argv)
    try:
        text = Path(args.bones).read_text(encoding="utf-8") if args.bones else ""
        if args.split:
            files = ms.convert(Path(args.input).read_bytes(), args.prefix, total=args.tris, axes=args.map, flip_v=not args.flip_v, dds=args.dds,
                               skin=split_plan_factory(text, not args.no_bones, args.clip_fps, not args.no_clips, [] if (args.spring or args.spring_file) else None,
                                                  Path(args.spring_file).read_text(encoding="utf-8") if args.spring_file else None))
            for name, data in files.items():
                target = Path(args.output) / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
            print(f"{len(files)} files in {args.output}")
            return 0
        out = convert(Path(args.input).read_bytes(), args.scale, args.map, args.flip_v, text, not args.no_bones, args.skin,
                      args.clip_fps, not args.no_clips)
    except (SkinError, OSError, UnicodeDecodeError) as error:
        print(f"skin_convert: {error}", file=sys.stderr)
        return 1
    Path(args.output).write_bytes(out)
    print(f"{args.output}: {len(out)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
