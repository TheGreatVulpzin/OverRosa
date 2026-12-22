"""Convert a rigged glTF or VRM model, at its rest pose, to the parts of a mod: one model file (.csm) and one picture (.png) for each material.

Usage:
  python -I tools/model_split.py <in.glb|in.vrm> <out folder> [--prefix NAME] [--tris N] [--budget MATERIAL=N ...]
        [--scale S] [--map x,y,z] [--no-flip-v] [--max-texture N]

A block part (the parts chunk of a block file) names one model and one material slot. A character model has several materials (skin,
hair, clothes), each with its own picture, so each material becomes one part: model/<prefix>_<n>.csm and data/texture/<prefix>_<n>.png.
Put both folders in a mod. The picture name is the material name that the building must use for the slot of that part.

What the tool does:
  * The skin of the model is applied at the rest pose (each place is the sum of its joints, weighted), so the parts stand as in the
    modeling tool. The animation and the skeleton are not kept.
  * The model is fitted into a cube of side 1 (the base on y = 0, the middle on x = 0.5 and z = 0.5), unless --scale is given.
  * The triangles are reduced to --tris in all (30000 if not given) by edge collapse (tools/mesh_simplify.py). The budget of each
    material is proportional to the square root of its triangles, so a small material (a face) keeps more of its detail than a large one
    (a sock). --budget MATERIAL=N sets one material by hand. The MATERIAL is the number or the name of the material in the file.
  * A model file holds at most 8192 vertices and 8192 triangles (src/common/content_limits.h). A material above that is reduced more.
  * The vertex normals are in the NORM chunk, from the triangles that are left. The corners of each triangle are written in the
    opposite order to glTF, because the game draws the front of a triangle that way (--keep-winding turns this off).
  * A picture that is not a power of two is resized (nearest pixel) to the nearest power of two, and one above --max-texture is made
    smaller, because the client may not load other sizes. Only 8 bit PNG pictures that are not interlaced are read.

The tool reads the file as data. It never runs anything in it. It refuses a file with a buffer in another file, an accessor that goes
past its buffer, and a number that is not finite.
"""
import argparse
import concurrent.futures
import itertools
import json
import math
import operator
import os
import re
import struct
import sys
import zlib
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the tool works with the standard library alone, only slower
    np = None

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dds_encode  # noqa: E402
import mesh_simplify  # noqa: E402
import model_convert as mc  # noqa: E402

MAX_ACCESSOR = 4_000_000
MAX_NODES = 100_000
MAX_PART_VERTS = mc.MAX_VERTS
MAX_PART_TRIS = mc.MAX_TRIS
DEFAULT_TRIS = 30000
DEFAULT_TEXTURE_MB = 32
# A face has thin layers (lashes, mouth, eyelids) that break when the budget is low, so a material with one of these words in its name
# gets a larger share of the triangles.
FACE_WORDS = ("face", "head", "eye", "iris", "mouth", "brow", "lash", "teeth", "tongue", "头", "脸", "顔", "眼", "目", "口", "嘴", "眉", "睫")
HAIR_WORDS = ("hair", "发", "髪")
FACE_BOOST = 3.0
MIN_PART_TRIS = 12
COMPONENT = {5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
IDENTITY = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)


class SplitError(ValueError):
    pass


# ---- reading the file ----

def read_document(data):
    try:
        chunks = mc.glb_chunks(data)
    except mc.ConvertError as error:
        raise SplitError(str(error))
    if not chunks or chunks[0][0] != mc.CHUNK_JSON:
        raise SplitError("the first chunk is not JSON")
    binary = b""
    for kind, body in chunks[1:]:
        if kind == mc.CHUNK_BIN and not binary:
            binary = body
    try:
        doc = json.loads(chunks[0][1].decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):
        raise SplitError("the JSON chunk is not valid")
    if not isinstance(doc, dict):
        raise SplitError("the JSON chunk is not an object")
    if doc.get("extensionsRequired"):
        raise SplitError("the file needs an extension: " + ", ".join(str(x) for x in doc["extensionsRequired"])[:60])
    for buffer in doc.get("buffers", []):
        if not isinstance(buffer, dict) or "uri" in buffer:
            raise SplitError("a buffer is in another file or in a data address. Use a GLB or VRM with the buffer inside")
    return doc, binary


def need_list(doc, key):
    items = doc.get(key, [])
    if not isinstance(items, list) or any(not isinstance(item, dict) for item in items):
        raise SplitError(f"'{key}' must be a list of objects")
    return items


def read_accessor(doc, binary, index, kinds, components, expect_count=None):
    """The values of an accessor as a list of tuples (floats, or integers for an integer type). A normalized integer gives a float."""
    accessors = need_list(doc, "accessors")
    views = need_list(doc, "bufferViews")
    if not isinstance(index, int) or isinstance(index, bool) or not 0 <= index < len(accessors):
        raise SplitError("an accessor number is outside the list")
    accessor = accessors[index]
    if "sparse" in accessor:
        raise SplitError("sparse accessors are not supported")
    kind = accessor.get("type")
    component = accessor.get("componentType")
    if kind not in kinds or component not in components or component not in COMPONENT:
        raise SplitError(f"an accessor has the type {kind} and the component {component}, which are not supported here")
    count = accessor.get("count")
    if not isinstance(count, int) or isinstance(count, bool) or count < 1 or count > MAX_ACCESSOR:
        raise SplitError("an accessor count is outside the limits")
    if expect_count is not None and count != expect_count:
        raise SplitError("two accessors of one primitive have different counts")
    fmt, size = COMPONENT[component]
    items = WIDTH[kind]
    width = size * items
    view_number = accessor.get("bufferView")
    if not isinstance(view_number, int) or isinstance(view_number, bool) or not 0 <= view_number < len(views):
        raise SplitError("an accessor has no buffer view")
    view = views[view_number]
    if view.get("buffer", 0) != 0:
        raise SplitError("only the buffer of the file is supported")
    view_start = view.get("byteOffset", 0)
    start = view_start + accessor.get("byteOffset", 0)
    stride = view.get("byteStride", width)
    if not all(isinstance(x, int) and not isinstance(x, bool) for x in (view_start, start, stride)) or start < view_start or stride < width:
        raise SplitError("bad offset or stride in an accessor")
    last = start + stride * (count - 1) + width
    if last > len(binary) or last > view_start + view.get("byteLength", 0):
        raise SplitError("an accessor goes past its buffer")
    unpack = struct.Struct("<" + fmt * items).unpack_from
    scale = 1.0
    if accessor.get("normalized") and component != 5126:
        scale = 1.0 / {5120: 127.0, 5121: 255.0, 5122: 32767.0, 5123: 65535.0}[component]
    out = []
    for n in range(count):
        values = unpack(binary, start + n * stride)
        if component == 5126:
            if not all(math.isfinite(v) for v in values):
                raise SplitError("an accessor holds a number that is not finite")
        elif scale != 1.0:
            values = tuple(v * scale for v in values)
        out.append(values)
    return out


# ---- matrices: 16 numbers, column by column, as in glTF ----

def mat_mul(a, b):
    out = [0.0] * 16
    for col in range(4):
        for row in range(4):
            out[col * 4 + row] = sum(a[k * 4 + row] * b[col * 4 + k] for k in range(4))
    return tuple(out)


def mat_trs(translation, rotation, scale):
    x, y, z, w = rotation
    norm = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / norm, y / norm, z / norm, w / norm
    r = (1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
         2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
         2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y))
    out = [0.0] * 16
    for col in range(3):
        for row in range(3):
            out[col * 4 + row] = r[col * 3 + row] * scale[col]
    out[12], out[13], out[14], out[15] = translation[0], translation[1], translation[2], 1.0
    return tuple(out)


def apply_point(m, p):
    return (m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
            m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14])


def number_list(value, size, default):
    if value is None:
        return default
    if not isinstance(value, list) or len(value) != size or not all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in value):
        raise SplitError("a node has a transform of a wrong form")
    if not all(math.isfinite(v) for v in value):
        raise SplitError("a node has a transform that is not finite")
    return tuple(float(v) for v in value)


def node_worlds(doc):
    nodes = need_list(doc, "nodes")
    if len(nodes) > MAX_NODES:
        raise SplitError("the file has too many nodes")
    parent = [None] * len(nodes)
    for index, node in enumerate(nodes):
        for child in node.get("children", []):
            if not isinstance(child, int) or isinstance(child, bool) or not 0 <= child < len(nodes):
                raise SplitError("a node names a child that does not exist")
            parent[child] = index
    local = []
    for node in nodes:
        if "matrix" in node:
            local.append(number_list(node["matrix"], 16, IDENTITY))
        else:
            local.append(mat_trs(number_list(node.get("translation"), 3, (0.0, 0.0, 0.0)),
                                 number_list(node.get("rotation"), 4, (0.0, 0.0, 0.0, 1.0)),
                                 number_list(node.get("scale"), 3, (1.0, 1.0, 1.0))))
    worlds = [None] * len(nodes)
    for start in range(len(nodes)):
        chain = []
        at = start
        while at is not None and worlds[at] is None:
            if at in chain:
                raise SplitError("the nodes form a loop")
            chain.append(at)
            at = parent[at]
        base = worlds[at] if at is not None else IDENTITY
        for node_index in reversed(chain):
            base = mat_mul(base, local[node_index])
            worlds[node_index] = base
    return worlds


# ---- the meshes at the rest pose ----

class Group:
    """The triangles of one material: a place for each vertex of the file, and the texture corners of each triangle."""

    def __init__(self):
        self.positions = []
        self.uvs = []
        self.tris = []
        # For each place, its skin: a list of (joint number, weight), or None when the place has no skin. The joint numbers are those of
        # the joint list that collect puts in info["joints"].
        self.weights = []


def collect(doc, binary, info=None):
    """Return {material number: Group}. The places are in the space of the world, with the skins applied at the rest pose.
    When info is a dict it gets "joints" (the node numbers of the joints, all skins of the file need the same list) and "worlds"."""
    meshes = need_list(doc, "meshes")
    nodes = need_list(doc, "nodes")
    skins = need_list(doc, "skins")
    worlds = node_worlds(doc)
    groups = {}
    for node_index, node in enumerate(nodes):
        if "mesh" not in node:
            continue
        mesh_number = node["mesh"]
        if not isinstance(mesh_number, int) or isinstance(mesh_number, bool) or not 0 <= mesh_number < len(meshes):
            raise SplitError("a node names a mesh that does not exist")
        skin = None
        if "skin" in node:
            if not isinstance(node["skin"], int) or isinstance(node["skin"], bool) or not 0 <= node["skin"] < len(skins):
                raise SplitError("a node names a skin that does not exist")
            skin = skins[node["skin"]]
        joint_matrices = None
        if skin is not None:
            joints = skin.get("joints")
            if not isinstance(joints, list) or not joints or any(not isinstance(j, int) or isinstance(j, bool) or not 0 <= j < len(nodes) for j in joints):
                raise SplitError("a skin has bad joints")
            if "inverseBindMatrices" in skin:
                inverse = read_accessor(doc, binary, skin["inverseBindMatrices"], ("MAT4",), (5126,), len(joints))
            else:
                inverse = [IDENTITY] * len(joints)
            joint_matrices = [mat_mul(worlds[j], inverse[n]) for n, j in enumerate(joints)]
            if info is not None:
                if info.setdefault("joints", list(joints)) != list(joints):
                    raise SplitError("the skins of the file have different joints. Only one list of joints is supported")
                info["worlds"] = worlds
        for primitive in need_list(meshes[mesh_number], "primitives"):
            if primitive.get("mode", mc.TRIANGLES) != mc.TRIANGLES:
                raise SplitError("only triangle lists are supported")
            attributes = primitive.get("attributes", {})
            if "POSITION" not in attributes:
                raise SplitError("a primitive has no POSITION")
            positions = read_accessor(doc, binary, attributes["POSITION"], ("VEC3",), (5126,))
            count = len(positions)
            if "TEXCOORD_0" in attributes:
                uvs = read_accessor(doc, binary, attributes["TEXCOORD_0"], ("VEC2",), (5126, 5121, 5123), count)
            else:
                uvs = [(0.0, 0.0)] * count
            if joint_matrices is not None and "JOINTS_0" in attributes and "WEIGHTS_0" in attributes:
                joint_ids = read_accessor(doc, binary, attributes["JOINTS_0"], ("VEC4",), (5121, 5123), count)
                weights = read_accessor(doc, binary, attributes["WEIGHTS_0"], ("VEC4",), (5126, 5121, 5123), count)
                placed = []
                skinned = []
                for p, ids, ws in zip(positions, joint_ids, weights):
                    total = sum(ws)
                    if total <= 0.0 or any(j >= len(joint_matrices) for j, w in zip(ids, ws) if w > 0.0):
                        placed.append(apply_point(worlds[node_index], p))
                        skinned.append(None)
                        continue
                    skinned.append([(j, w / total) for j, w in zip(ids, ws) if w > 0.0])
                    x = y = z = 0.0
                    for j, w in zip(ids, ws):
                        if w > 0.0:
                            q = apply_point(joint_matrices[j], p)
                            x += q[0] * w / total
                            y += q[1] * w / total
                            z += q[2] * w / total
                    placed.append((x, y, z))
            else:
                placed = [apply_point(worlds[node_index], p) for p in positions]
                skinned = [None] * count
            if "indices" in primitive:
                flat = [i[0] for i in read_accessor(doc, binary, primitive["indices"], ("SCALAR",), (5121, 5123, 5125))]
            else:
                flat = list(range(count))
            if len(flat) % 3:
                raise SplitError("the index count is not a multiple of 3")
            if any(i >= count for i in flat):
                raise SplitError("an index is past the last vertex")
            material = primitive.get("material", -1)
            if not isinstance(material, int) or isinstance(material, bool):
                raise SplitError("a primitive has a bad material number")
            group = groups.setdefault(material, Group())
            base = len(group.positions)
            group.positions.extend(placed)
            group.weights.extend(skinned)
            group.uvs.extend((float(u), float(v)) for u, v in uvs)
            for k in range(0, len(flat), 3):
                group.tris.append((base + flat[k], base + flat[k + 1], base + flat[k + 2]))
    if not groups:
        raise SplitError("the file has no mesh")
    return groups


# ---- fit, budget and simplification ----

def fit(groups, scale, rows):
    """Turn the axes (--map), then fit into the cube of side 1 or multiply by scale."""
    for group in groups.values():
        group.positions = [tuple(rows[i][0] * p[rows[i][1]] for i in range(3)) for p in group.positions]
        if mc.determinant(rows) < 0:
            group.tris = [(t[0], t[2], t[1]) for t in group.tris]
    low = [min(p[k] for g in groups.values() for p in g.positions) for k in range(3)]
    high = [max(p[k] for g in groups.values() for p in g.positions) for k in range(3)]
    size = max(high[k] - low[k] for k in range(3))
    if not size > 0.0 or not math.isfinite(size):
        raise SplitError("the model has no size")
    factor = scale if scale is not None else 1.0 / size
    shift = (0.5 - (high[0] - low[0]) * factor / 2, 0.0, 0.5 - (high[2] - low[2]) * factor / 2) if scale is None else (0.0, 0.0, 0.0)
    for group in groups.values():
        group.positions = [tuple((p[k] - low[k]) * factor + shift[k] for k in range(3)) for p in group.positions]

    def to_new(point):
        """The same move for another point of the file (a joint)."""
        turned = [rows[i][0] * point[rows[i][1]] for i in range(3)]
        return tuple((turned[k] - low[k]) * factor + shift[k] for k in range(3))

    return to_new, factor


def split_budget(counts, total, fixed, boost=None):
    """The number of triangles for each material: proportional to the square root of its triangles, never above its own count, at most
    8192, at least a few. The materials in fixed keep their number. What a capped material does not use goes to the others. A material in
    boost has its weight multiplied."""
    boost = boost or {}
    budget = dict(fixed)
    free = [m for m in counts if m not in fixed]
    left = total - sum(fixed.values())
    while free:
        weights = {m: math.sqrt(counts[m]) * boost.get(m, 1.0) for m in free}
        weight_sum = sum(weights.values())
        capped = []
        for m in free:
            share = left * weights[m] / weight_sum
            limit = min(counts[m], MAX_PART_TRIS)
            if share >= limit:
                capped.append(m)
        if not capped:
            for m in free:
                budget[m] = max(MIN_PART_TRIS, int(left * weights[m] / weight_sum))
            break
        for m in capped:
            budget[m] = min(counts[m], MAX_PART_TRIS)
            left -= budget[m]
            free.remove(m)
        left = max(left, 0)
    return budget


def vertex_normals(places, tris):
    sums = [[0.0, 0.0, 0.0] for _ in places]
    for t in tris:
        a, b, c = (places[i] for i in t)
        n = mesh_simplify.cross(mesh_simplify.sub(b, a), mesh_simplify.sub(c, a))
        for i in t:
            for k in range(3):
                sums[i][k] += n[k]
    out = []
    for s in sums:
        length = math.sqrt(s[0] ** 2 + s[1] ** 2 + s[2] ** 2)
        out.append((s[0] / length, s[1] / length, s[2] / length) if length > 0.0 else (0.0, 1.0, 0.0))
    return out


def part_file(places, tris, corners, normals, reverse=True):
    """The bytes of a CSMo version 2 file: VERT, TRIS, TEXC and NORM.

    The game draws the front of a triangle when its corners turn the other way than they do in glTF. With reverse the corners of each
    triangle (and its texture corners) are written in the opposite order. The normals are not changed, so they still point out."""
    if reverse:
        tris = [(t[0], t[2], t[1]) for t in tris]
        corners = [(c[0], c[2], c[1]) for c in corners]
    body = b"CSMo" + struct.pack("<I", 2)
    body += mc.chunk(b"VERT", b"".join(struct.pack("<3f", *(mc.f32(c) for c in p)) for p in places))
    body += mc.chunk(b"TRIS", b"".join(struct.pack("<3I", *t) for t in tris))
    body += mc.chunk(b"TEXC", b"".join(struct.pack("<6f", *(mc.f32(c) for uv in t for c in uv)) for t in corners))
    body += mc.chunk(b"NORM", b"".join(struct.pack("<3f", *n) for n in normals))
    if len(body) > mc.MAX_FILE:
        raise SplitError("a part is larger than 1 MB")
    mc.read_csm2(body)
    return body


def make_part(group, target, flip_v):
    places, tris, first = mesh_simplify.weld_origin(group.positions, group.tris)
    corners = [tuple((group.uvs[i][0], 1.0 - group.uvs[i][1] if flip_v else group.uvs[i][1]) for i in t) for t in group.tris]
    # a triangle that has a place twice goes away with its corners
    keep = [n for n, t in enumerate(tris) if t[0] != t[1] and t[1] != t[2] and t[0] != t[2]]
    tris = [tris[n] for n in keep]
    corners = [corners[n] for n in keep]
    if not tris:
        raise SplitError("a material has no triangle with a size")
    goal = max(1, min(target, MAX_PART_TRIS))
    while True:
        out_places, out_tris, out_corners, origin = mesh_simplify.simplify_origin(places, tris, corners, goal)
        if (len(out_tris) <= MAX_PART_TRIS and len(out_places) <= MAX_PART_VERTS) or goal <= MIN_PART_TRIS:
            break
        goal = int(goal * 0.9)
    if len(out_tris) > MAX_PART_TRIS or len(out_places) > MAX_PART_VERTS:
        raise SplitError("a part keeps too many triangles or vertices after the reduction")
    # The place of the file that each place of the result comes from, for the skin.
    return out_places, out_tris, out_corners, [first[o] for o in origin]


# ---- the pictures ----

def png_info(data):
    if len(data) < 33 or data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SplitError("a picture is not a PNG file")
    width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
    return width, height, depth, color, interlace


def at_row(y, stride):
    return y * (stride + 1)


def unfilter(kind, line, previous, bpp):
    """Undo the PNG filter of one row. The work goes by channel, so most of it runs in C (add, accumulate) and the loops stay short."""
    stride = len(line)
    if kind == 0:
        return line
    if kind == 2:
        return bytearray(map(255 .__and__, map(operator.add, line, previous)))
    if kind not in (1, 3, 4):
        raise SplitError("a PNG has a bad filter")
    for c in range(bpp):
        cur = list(line[c::bpp])
        up = previous[c::bpp]
        if kind == 1:
            done = bytes(map(255 .__and__, itertools.accumulate(cur)))
        elif kind == 3:
            left = 0
            done = bytearray(len(cur))
            for i, v in enumerate(cur):
                left = (v + (left + up[i]) // 2) & 255
                done[i] = left
        else:
            a = c_ = 0
            done = bytearray(len(cur))
            for i, v in enumerate(cur):
                b = up[i]
                pa = b - c_
                pb = a - c_
                pc = a + b - c_ - c_
                if pa < 0:
                    pa = -pa
                if pb < 0:
                    pb = -pb
                if pc < 0:
                    pc = -pc
                a = (v + (a if pa <= pb and pa <= pc else b if pb <= pc else c_)) & 255
                done[i] = a
                c_ = b
        line[c::bpp] = bytes(done)
    return line


def paeth_wave(raw, width, height, bpp):
    """The same result as the loop over the rows, with numpy: a pixel needs the pixel to its left, above it and above left, so all the
    pixels of one diagonal (x + y the same) are done together. It takes about 4000 steps for a picture of 2048 by 2048."""
    stride = width * bpp
    table = np.frombuffer(raw, dtype=np.uint8).reshape(height, stride + 1)
    kinds = table[:, 0]
    if int(kinds.max()) > 4:
        raise SplitError("a PNG has a bad filter")
    cur = table[:, 1:].reshape(height, width, bpp).astype(np.int16)
    out = np.zeros((height + 1, width + 1, bpp), dtype=np.int16)
    for d in range(height + width - 1):
        ys = np.arange(max(0, d - width + 1), min(height - 1, d) + 1)
        xs = d - ys
        a = out[ys + 1, xs]
        b = out[ys, xs + 1]
        c = out[ys, xs]
        pa = np.abs(b - c)
        pb = np.abs(a - c)
        pc = np.abs(a + b - c - c)
        paeth = np.where((pa <= pb) & (pa <= pc), a, np.where(pb <= pc, b, c))
        kind = kinds[ys][:, None]
        guess = np.where(kind == 0, 0, np.where(kind == 1, a, np.where(kind == 2, b, np.where(kind == 3, (a + b) // 2, paeth))))
        out[ys + 1, xs + 1] = (cur[ys, xs] + guess) & 255
    return out[1:, 1:].astype(np.uint8)


def png_to_rgba_numpy(pixels, color, palette, alpha):
    height, width, _ = pixels.shape
    if color == 6:
        return pixels
    rgba = np.empty((height, width, 4), dtype=np.uint8)
    rgba[..., 3] = 255
    if color == 2:
        rgba[..., :3] = pixels
    elif color == 0:
        rgba[..., :3] = pixels
    elif color == 4:
        rgba[..., :3] = pixels[..., :1]
        rgba[..., 3] = pixels[..., 1]
    else:
        table = np.zeros((256, 4), dtype=np.uint8)
        table[:, 3] = 255
        colors = np.frombuffer(palette, dtype=np.uint8)[: len(palette) // 3 * 3].reshape(-1, 3)
        table[: len(colors), :3] = colors
        if len(alpha):
            table[: len(alpha), 3] = np.frombuffer(alpha, dtype=np.uint8)[:256]
        rgba = table[pixels[..., 0]]
    return rgba


def png_decode(data):
    """Return (width, height, RGBA bytes) of an 8 bit PNG that is not interlaced."""
    width, height, depth, color, interlace = png_info(data)
    if depth != 8 or interlace != 0 or color not in (0, 2, 3, 4, 6):
        raise SplitError("only 8 bit PNG pictures that are not interlaced can be resized")
    if width * height > 64_000_000:
        raise SplitError("a picture is too large")
    chunks = {}
    at = 8
    while at + 8 <= len(data):
        size, tag = struct.unpack(">I4s", data[at:at + 8])
        chunks.setdefault(tag, b"")
        chunks[tag] += data[at + 8:at + 8 + size]
        at += 12 + size
    raw = zlib.decompress(chunks[b"IDAT"])
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    stride = width * bpp
    palette = chunks.get(b"PLTE", b"")
    alpha = chunks.get(b"tRNS", b"")
    if np is not None:
        pixels = paeth_wave(raw, width, height, bpp)
        return width, height, np.ascontiguousarray(png_to_rgba_numpy(pixels, color, palette, alpha)).tobytes()
    out = bytearray(width * height * 4)
    previous = bytearray(stride)
    for y in range(height):
        kind = raw[at_row(y, stride)]
        line = unfilter(kind, bytearray(raw[at_row(y, stride) + 1:at_row(y, stride) + 1 + stride]), previous, bpp)
        row = bytearray(width * 4)
        if color == 6:
            row = line
        elif color == 2:
            row[0::4], row[1::4], row[2::4], row[3::4] = line[0::3], line[1::3], line[2::3], b"\xff" * width
        elif color == 0:
            row[0::4] = row[1::4] = row[2::4] = line
            row[3::4] = b"\xff" * width
        elif color == 4:
            row[0::4] = row[1::4] = row[2::4] = line[0::2]
            row[3::4] = line[1::2]
        else:
            table = [palette[i * 3:i * 3 + 3] + bytes([alpha[i] if i < len(alpha) else 255]) for i in range(256)]
            row = bytearray(b"".join(table[i] for i in line))
        out[y * width * 4:(y + 1) * width * 4] = row
        previous = line
    return width, height, bytes(out)


def png_encode(width, height, rgba):
    def piece(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    rows = b"".join(b"\0" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + piece(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
            piece(b"IDAT", zlib.compress(rows, 6)) + piece(b"IEND", b""))


def power_of_two(n, limit):
    best = 1
    while best * 2 <= n:
        best *= 2
    if n - best > best * 2 - n and best * 2 <= limit:
        best *= 2
    return min(best, limit)


def fit_picture(data, max_side, sides=None):
    """The picture as it must be in the mod: the same bytes when both sides are a power of two and not above max_side."""
    width, height, depth, color, interlace = png_info(data)
    new_w, new_h = sides if sides is not None else (power_of_two(width, max_side), power_of_two(height, max_side))
    if (new_w, new_h) == (width, height):
        return data, (width, height), False
    width, height, rgba = png_decode(data)
    if np is not None:
        picture = np.frombuffer(rgba, dtype=np.uint8).reshape(height, width, 4)
        rows = np.arange(new_h) * height // new_h
        columns = np.arange(new_w) * width // new_w
        return png_encode(new_w, new_h, np.ascontiguousarray(picture[rows][:, columns]).tobytes()), (new_w, new_h), True
    out = bytearray(new_w * new_h * 4)
    for y in range(new_h):
        sy = y * height // new_h
        for x in range(new_w):
            sx = x * width // new_w
            out[(y * new_w + x) * 4:(y * new_w + x) * 4 + 4] = rgba[(sy * width + sx) * 4:(sy * width + sx) * 4 + 4]
    return png_encode(new_w, new_h, bytes(out)), (new_w, new_h), True


def texture_sides(sizes, max_side, budget_bytes, bytes_per_point=4.0):
    """The side of each picture (width, height): a power of two, at most max_side, and the pictures together take at most budget_bytes as
    RGBA (bytes_per_point says otherwise: DXT1 with all levels takes 2/3 of a byte). While they take more, the largest picture loses half of
    each side."""
    sides = {k: (power_of_two(w, max_side), power_of_two(h, max_side)) for k, (w, h) in sizes.items()}
    while sum(w * h * bytes_per_point for w, h in sides.values()) > budget_bytes:
        key = max(sides, key=lambda k: sides[k][0] * sides[k][1])
        w, h = sides[key]
        if w * h <= 4:
            break
        sides[key] = (max(1, w // 2), max(1, h // 2))
    return sides


def material_picture(doc, binary, material):
    """The bytes of the base color picture of a material, or None."""
    materials = need_list(doc, "materials")
    if not 0 <= material < len(materials):
        return None
    info = materials[material].get("pbrMetallicRoughness", {}).get("baseColorTexture")
    if not isinstance(info, dict):
        return None
    textures, images, views = need_list(doc, "textures"), need_list(doc, "images"), need_list(doc, "bufferViews")
    index = info.get("index")
    if not isinstance(index, int) or not 0 <= index < len(textures):
        return None
    source = textures[index].get("source")
    if not isinstance(source, int) or not 0 <= source < len(images):
        return None
    view = images[source].get("bufferView")
    if not isinstance(view, int) or not 0 <= view < len(views):
        return None
    start, size = views[view].get("byteOffset", 0), views[view].get("byteLength", 0)
    if not isinstance(start, int) or not isinstance(size, int) or start < 0 or size <= 0 or start + size > len(binary):
        return None
    return binary[start:start + size]


# ---- the command line ----

def safe_name(text):
    name = re.sub(r"[^a-z0-9_]+", "_", text.lower()).strip("_")
    return name or "model"


def material_key(doc, text):
    """The number of a material from its number or its name."""
    materials = need_list(doc, "materials")
    if re.fullmatch(r"-?\d+", text):
        return int(text)
    for number, material in enumerate(materials):
        if material.get("name") == text:
            return number
    raise SplitError(f"the file has no material named {text}")


def is_face(label):
    return any(w in label for w in FACE_WORDS) and not any(w in label for w in HAIR_WORDS)


def list_materials(data):
    """Describe each material that has triangles, for a tool that lets a person choose parts: a list of dicts in the order of the parts."""
    doc, binary = read_document(data)
    groups = collect(doc, binary)
    materials = doc.get("materials", [])
    result = []
    for number, m in enumerate(sorted(groups)):
        label = materials[m].get("name", "") if 0 <= m < len(materials) and isinstance(materials[m], dict) else ""
        size = None
        try:
            picture = material_picture(doc, binary, m)
            if picture is not None:
                size = list(png_info(picture)[:2])
        except (SplitError, zlib.error, KeyError, IndexError, struct.error):
            size = None
        result.append({"part": number, "material": m, "name": str(label), "triangles": len(groups[m].tris), "face": is_face(str(label).lower()),
                       "picture": size})
    return result


SETTINGS_MAX = 1 << 20
SETTINGS_KEYS = {"prefix": str, "tris": int, "budget": dict, "skip": list, "scale": (int, float), "map": str, "texture_mb": (int, float),
                 "face_boost": (int, float), "max_texture": int, "dds": bool}


def read_settings(path):
    """The choices of a person, from a JSON file: one object with the keys of SETTINGS_KEYS. The file is data, so each value is checked."""
    path = Path(path)
    if path.stat().st_size > SETTINGS_MAX:
        raise SplitError("the settings file is too large")
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (ValueError, UnicodeDecodeError):
        raise SplitError("the settings file is not JSON")
    if not isinstance(value, dict):
        raise SplitError("the settings file must hold one object")
    for key, item in value.items():
        wanted = SETTINGS_KEYS.get(key)
        if wanted is None:
            raise SplitError(f"the settings file has an unknown key: {ascii(key)}")
        if not isinstance(item, wanted) or (isinstance(item, bool) and wanted is not bool):
            raise SplitError(f"the settings key {key} has the wrong type")
    for name, number in value.get("budget", {}).items():
        if not isinstance(number, int) or isinstance(number, bool) or number < 0:
            raise SplitError("a budget in the settings must be a whole number")
    for item in value.get("skip", []):
        if not isinstance(item, (str, int)) or isinstance(item, bool):
            raise SplitError("a skip in the settings must be a material number or name")
    return value


def build_part(job):
    """The work for one material, in a process of its own: the mesh and the picture. Returns what convert needs."""
    group, target, flip_v, reverse, picture, sides, dds, skin = job
    places, tris, corners, origin = make_part(group, target, flip_v)
    model = part_file(places, tris, corners, vertex_normals(places, tris), reverse)
    if skin is not None:
        model = skin.add_to_part(model, [group.weights[o] for o in origin])
    note = "no picture"
    png = None
    if picture is not None:
        try:
            png, size, changed = fit_picture(picture, 1, sides)
            note = f"picture {size[0]}x{size[1]}" + (" (resized)" if changed else "")
            if dds:
                width, height, rgba = png_decode(png)
                # A material of the game has no alpha (the client sets it to 0 for a PNG), so DXT1 is enough: half the size of DXT5.
                png = dds_encode.encode_dds(rgba, width, height, levels=True, alpha=False)
                note = f"picture {width}x{height} as DXT1 with {dds_encode.level_count(width, height)} levels, {len(png) // 1024} KB"
        except (SplitError, zlib.error, KeyError, IndexError, struct.error) as error:
            note = f"no picture: {error}"
    return model, png, note, len(tris), len(places)


def convert(*args, **kwargs):
    """Return {path inside the output folder: bytes}. See convert_file. A field of the file with a wrong type or a wrong value is a
    SplitError, never a trace."""
    try:
        return convert_file(*args, **kwargs)
    except (KeyError, TypeError, ValueError, AttributeError, IndexError, OverflowError, RecursionError, struct.error) as error:
        if isinstance(error, SplitError):
            raise
        raise SplitError("the file has a field of a wrong type or a wrong value")


def convert_file(data, prefix, total=DEFAULT_TRIS, fixed_text=(), scale=None, axes="x,y,z", flip_v=True, max_texture=2048, log=print, reverse=True,
            texture_mb=DEFAULT_TEXTURE_MB, workers=1, face_boost=FACE_BOOST, dds=False, skip=(), skin=None, body=False):
    """Return {path inside the output folder: bytes}. workers above 1 builds the materials in that many processes.
    skip lists materials (a number or a name) to leave out. The fit into the cube uses all the materials, so the parts that stay keep their place,
    and a part keeps the number it has with no skip, so a name does not change when another part is left out."""
    doc, binary = read_document(data)
    try:
        rows = mc.parse_map(axes)
    except mc.ConvertError as error:
        raise SplitError(str(error))
    info = {}
    groups = collect(doc, binary, info)
    to_new, factor = fit(groups, scale, rows)
    plan = None
    if skin is not None:
        # skin(doc, binary, groups, info, to_new, factor, rows) gives an object with add_to_part(model bytes, weights of the places).
        plan = skin(doc, binary, groups, info, to_new, factor, rows)
    all_order = sorted(groups)
    for item in skip:
        key = material_key(doc, str(item))
        if key not in groups:
            raise SplitError(f"the material {item} has no triangle, so it cannot be skipped")
        del groups[key]
    if not groups:
        raise SplitError("every material is skipped")
    counts = {m: len(g.tris) for m, g in groups.items()}
    fixed = {}
    for text in fixed_text:
        name, _, number = text.rpartition("=")
        if not name or not number.isdigit():
            raise SplitError("--budget needs MATERIAL=NUMBER")
        key = material_key(doc, name)
        if key not in groups:
            raise SplitError(f"the material {name} has no triangle")
        fixed[key] = min(int(number), MAX_PART_TRIS)
    materials = doc.get("materials", [])
    labels = {m: (materials[m].get("name", "") if 0 <= m < len(materials) and isinstance(materials[m], dict) else "") for m in groups}
    boost = {m: face_boost for m in groups if is_face(str(labels[m]).lower())}
    budget = split_budget(counts, total, fixed, boost)
    order = sorted(groups)
    pictures = {m: material_picture(doc, binary, m) for m in order}
    sizes = {}
    for m, picture in pictures.items():
        try:
            if picture is not None:
                width, height = png_info(picture)[:2]
                sizes[m] = (width, height)
        except (SplitError, zlib.error, KeyError, IndexError, struct.error):
            pictures[m] = None
    sides = texture_sides(sizes, max_texture, int(texture_mb * 1024 * 1024), 0.5 * 4.0 / 3.0 if dds else 4.0)
    if dds and not dds_encode.available():
        raise SplitError("--dds needs numpy")
    jobs = [(groups[m], budget[m], flip_v, reverse, pictures[m], sides.get(m), dds, plan) for m in order]
    if workers > 1 and len(jobs) > 1:
        with concurrent.futures.ProcessPoolExecutor(max_workers=min(workers, len(jobs))) as pool:
            results = list(pool.map(build_part, jobs))
    else:
        results = [build_part(job) for job in jobs]
    files = {}
    for material, result in zip(order, results):
        name = f"{prefix}_{all_order.index(material)}"
        model, png, note, tri_count, vert_count = result
        files[f"model/{name}.csm"] = model
        if png is not None:
            # A body keeps its pictures next to its models. The game takes every picture of data/texture as a material of the world.
            files[f"model/{name}.png" if body else f"data/texture/{name}.{'dds' if dds else 'png'}"] = png
        log(f"{name}: material {material} {ascii(labels[material])}: {counts[material]} -> {tri_count} triangles, {vert_count} vertices, {note}")
    return files


def main(argv):
    parser = argparse.ArgumentParser(description="Convert a rigged glTF or VRM model to the parts of a mod, one for each material.")
    parser.add_argument("input")
    parser.add_argument("output", nargs="?", default=None, help="the folder for model/ and data/texture/ (not needed with --list)")
    parser.add_argument("--list", action="store_true", help="print the materials as JSON (part, material, name, triangles, face, picture size) and stop")
    parser.add_argument("--skip", action="append", default=[], metavar="MATERIAL", help="leave out the part of this material (a number or a name)")
    parser.add_argument("--settings", default=None, metavar="FILE", help="a JSON file with the choices of a person; an option of the command line wins")
    parser.add_argument("--prefix", default=None, help="the name of the parts (the file name of the input by default)")
    parser.add_argument("--tris", type=int, default=None, help="the triangles of all the parts together")
    parser.add_argument("--budget", action="append", default=[], metavar="MATERIAL=N", help="the triangles of one material")
    parser.add_argument("--scale", type=float, default=None, help="multiply each place by this number, in place of the fit into a cube")
    parser.add_argument("--map", default=None, help="the axes of the output, for example x,z,-y")
    parser.add_argument("--no-flip-v", action="store_true", help="keep the texture v as it is (glTF counts from the top)")
    parser.add_argument("--keep-winding", action="store_true", help="do not reverse the corners of the triangles (the game needs them reversed)")
    parser.add_argument("--texture-mb", type=float, default=None, help="the pictures together take at most this many megabytes in the video memory (RGBA, no mip levels)")
    parser.add_argument("--face-boost", type=float, default=None, help="the weight of a face material in the share of the triangles (1 turns it off)")
    parser.add_argument("--jobs", type=int, default=0, help="the number of processes (0 takes the number of processors)")
    parser.add_argument("--body", action="store_true", help="the parts are the body of a human (S5d): write the pictures as model/<prefix>_<n>.png (PNG only, no --dds)")
    parser.add_argument("--dds", action="store_true", help="write the pictures as DXT1 files with a chain of levels (needs numpy); the client keeps them compressed, a quarter of the memory of a PNG")
    parser.add_argument("--max-texture", type=int, default=None, help="the largest side of a picture, a power of two")
    args = parser.parse_args(argv)
    try:
        path = Path(args.input)
        if path.stat().st_size > mc.MAX_INPUT * 8:
            raise SplitError("the input file is too large")
        if args.list:
            print(json.dumps(list_materials(path.read_bytes()), indent=2))
            return 0
        if args.output is None:
            raise SplitError("the output folder is missing")
        chosen = read_settings(args.settings) if args.settings else {}
        prefix = safe_name(args.prefix or chosen.get("prefix") or path.stem)
        tris = args.tris if args.tris is not None else chosen.get("tris", DEFAULT_TRIS)
        max_texture = args.max_texture if args.max_texture is not None else chosen.get("max_texture", 2048)
        if tris < MIN_PART_TRIS or max_texture < 1 or max_texture & (max_texture - 1):
            raise SplitError("--tris is too small, or --max-texture is not a power of two")
        # A budget of the command line replaces the budget of the same material in the file.
        budgets = {str(name): number for name, number in chosen.get("budget", {}).items()}
        for text in args.budget:
            name, _, number = text.rpartition("=")
            budgets[name] = number
        budget_text = [f"{name}={number}" for name, number in budgets.items()]
        files = convert(path.read_bytes(), prefix, tris, budget_text, args.scale if args.scale is not None else chosen.get("scale"),
                       args.map or chosen.get("map", "x,y,z"), not args.no_flip_v, max_texture, reverse=not args.keep_winding,
                       texture_mb=args.texture_mb if args.texture_mb is not None else chosen.get("texture_mb", DEFAULT_TEXTURE_MB),
                       dds=args.dds or chosen.get("dds", False), body=args.body, workers=args.jobs if args.jobs > 0 else (os.cpu_count() or 1),
                       face_boost=args.face_boost if args.face_boost is not None else chosen.get("face_boost", FACE_BOOST),
                       skip=list(chosen.get("skip", [])) + args.skip)
        out = Path(args.output)
        for relative, body in files.items():
            target = out / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(body)
    except (SplitError, mc.ConvertError, OSError) as error:
        print(f"model_split: {error}", file=sys.stderr)
        return 1
    print(f"{len(files)} files in {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
