"""Convert a .glb or .obj model to a CSMo version 2 file (the model file of the client).

Usage:
  python -I tools/model_convert.py <in.glb|in.obj> <out.csm> [--scale S] [--map x,y,z] [--flip-v] [--smooth]
  python -I tools/model_convert.py --check <file.csm>

The host runs this tool when it builds a pack. The client never reads glTF or OBJ.

The output has the chunks VERT, TRIS and TEXC (see src/client/textures/model_chunks.c). With --smooth it
also has SHAD, and the client makes the vertex normals itself.

The tool refuses what it cannot convert with no loss: other triangle modes, sparse data, files that
need an extension, buffers in other files, and nodes that move or turn a mesh. It refuses a model with
more than 8192 vertices or 8192 triangles, and a number that is not finite. It reads its own output
again with the same rules as the client before it writes the file.
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

MAX_VERTS = 8192
MAX_TRIS = 8192
MAX_FILE = 1 << 20
MAX_INPUT = 16 << 20
FLAT = -2
SMOOTH = -1

GLB_MAGIC = 0x46546C67
CHUNK_JSON = 0x4E4F534A
CHUNK_BIN = 0x004E4942
TRIANGLES = 4
COMPONENTS = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
TYPE_SIZE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}


class ConvertError(ValueError):
    pass


class Mesh:
    """Positions are shared by index. Each triangle holds the texture corners of its own three corners."""

    def __init__(self):
        self.verts = []
        self.tris = []
        self.uvs = []


def finite(value):
    return not (math.isnan(value) or math.isinf(value))


def f32(value):
    """Round to a 32 bit float, as the file holds it. Refuse a value that does not fit."""
    try:
        packed = struct.pack("<f", value)
    except OverflowError:
        raise ConvertError("a number is too large for a 32 bit float")
    return struct.unpack("<f", packed)[0]


# ---- OBJ ----

def obj_index(text, count, line):
    try:
        number = int(text)
    except ValueError:
        raise ConvertError(f"line {line}: bad index '{text[:20]}'")
    if number < 0:
        number = count + number
    else:
        number -= 1
    if number < 0 or number >= count:
        raise ConvertError(f"line {line}: index {text} is outside the list")
    return number


def obj_float(text, line):
    try:
        value = float(text)
    except ValueError:
        raise ConvertError(f"line {line}: bad number '{text[:20]}'")
    if not finite(value):
        raise ConvertError(f"line {line}: a number is not finite")
    return value


def read_obj(data):
    positions = []
    texcoords = []
    faces = []
    for number, raw in enumerate(data.decode("utf-8", "replace").splitlines(), 1):
        words = raw.split("#", 1)[0].split()
        if not words:
            continue
        key = words[0]
        if key == "v" and len(words) >= 4:
            positions.append(tuple(obj_float(w, number) for w in words[1:4]))
        elif key == "vt" and len(words) >= 2:
            u = obj_float(words[1], number)
            v = obj_float(words[2], number) if len(words) >= 3 else 0.0
            texcoords.append((u, v))
        elif key == "f":
            if len(words) < 4:
                raise ConvertError(f"line {number}: a face needs three corners")
            corners = []
            for word in words[1:]:
                parts = word.split("/")
                if len(parts) > 3 or not parts[0]:
                    raise ConvertError(f"line {number}: bad face corner '{word[:20]}'")
                position = obj_index(parts[0], len(positions), number)
                uv = obj_index(parts[1], len(texcoords), number) if len(parts) > 1 and parts[1] else None
                corners.append((position, uv))
            for k in range(1, len(corners) - 1):
                faces.append((corners[0], corners[k], corners[k + 1]))
                if len(faces) > MAX_TRIS:
                    raise ConvertError(f"more than {MAX_TRIS} triangles")
    if not faces:
        raise ConvertError("the file has no face")
    mesh = Mesh()
    used = {}
    for face in faces:
        corner_ids = []
        corner_uvs = []
        for position, uv in face:
            if position not in used:
                used[position] = len(mesh.verts)
                mesh.verts.append(positions[position])
            corner_ids.append(used[position])
            corner_uvs.append(texcoords[uv] if uv is not None else (0.0, 0.0))
        mesh.tris.append(tuple(corner_ids))
        mesh.uvs.append(tuple(corner_uvs))
    return mesh


# ---- GLB ----

def glb_chunks(data):
    if len(data) < 20:
        raise ConvertError("the file is too short for a GLB")
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != GLB_MAGIC or version != 2:
        raise ConvertError("the file is not a GLB of version 2")
    if length != len(data):
        raise ConvertError("the length in the header does not match the file")
    at = 12
    chunks = []
    while at < len(data):
        if len(data) - at < 8:
            raise ConvertError("a chunk header goes past the end of the file")
        size, kind = struct.unpack_from("<II", data, at)
        at += 8
        if size > len(data) - at:
            raise ConvertError("a chunk goes past the end of the file")
        chunks.append((kind, data[at:at + size]))
        at += size
        if size % 4 != 0 and at < len(data):
            raise ConvertError("a chunk is not aligned")
    return chunks


def glb_accessor(doc, binary, index, want_type, allowed):
    accessors = need_list(doc, "accessors")
    if not isinstance(index, int) or index < 0 or index >= len(accessors):
        raise ConvertError("an accessor index is outside the list")
    accessor = accessors[index]
    if "sparse" in accessor:
        raise ConvertError("sparse accessors are not supported")
    kind = accessor.get("type")
    if kind != want_type:
        raise ConvertError(f"an accessor has type {kind}, not {want_type}")
    component = accessor.get("componentType")
    if component not in allowed:
        raise ConvertError(f"an accessor has component type {component}, which is not supported here")
    if accessor.get("normalized"):
        raise ConvertError("normalized accessors are not supported")
    count = accessor.get("count")
    if not isinstance(count, int) or count < 1 or count > MAX_VERTS * 6:
        raise ConvertError("an accessor count is outside the limits")
    fmt, width = COMPONENTS[component]
    width_all = width * TYPE_SIZE[kind]
    view_index = accessor.get("bufferView")
    views = need_list(doc, "bufferViews")
    if not isinstance(view_index, int) or view_index < 0 or view_index >= len(views):
        raise ConvertError("an accessor has no buffer view")
    view = views[view_index]
    if view.get("buffer", 0) != 0:
        raise ConvertError("only the buffer of the GLB is supported")
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    stride = view.get("byteStride", width_all)
    if not isinstance(start, int) or not isinstance(stride, int) or start < 0 or stride < width_all or stride > 252:
        raise ConvertError("bad offset or stride")
    if start + stride * (count - 1) + width_all > len(binary):
        raise ConvertError("an accessor goes past the end of the buffer")
    view_end = view.get("byteOffset", 0) + view.get("byteLength", 0)
    if start + stride * (count - 1) + width_all > view_end:
        raise ConvertError("an accessor goes past the end of its buffer view")
    items = []
    for i in range(count):
        items.append(struct.unpack_from("<" + fmt * TYPE_SIZE[kind], binary, start + i * stride))
    return items


def need_list(doc, key):
    """The list of objects at doc[key]. Refuse any other type."""
    items = doc.get(key, [])
    if not isinstance(items, list) or any(not isinstance(item, dict) for item in items):
        raise ConvertError(f"'{key}' must be a list of objects")
    return items


def glb_mesh_ids(doc):
    meshes = need_list(doc, "meshes")
    nodes = need_list(doc, "nodes")
    used = []
    for node in nodes:
        if "mesh" not in node:
            continue
        if "matrix" in node:
            if [float(x) for x in node["matrix"]] != [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]:
                raise ConvertError("a node has a matrix. Apply the transform in the modeling tool")
        if node.get("translation", [0, 0, 0]) != [0, 0, 0] or node.get("rotation", [0, 0, 0, 1]) != [0, 0, 0, 1] \
                or node.get("scale", [1, 1, 1]) != [1, 1, 1]:
            raise ConvertError("a node moves, turns or scales its mesh. Apply the transform in the modeling tool")
        used.append(node["mesh"])
    if not used:
        used = list(range(len(meshes)))
    for index in used:
        if not isinstance(index, int) or index < 0 or index >= len(meshes):
            raise ConvertError("a node names a mesh that does not exist")
    return used


def read_glb(data):
    chunks = glb_chunks(data)
    if not chunks or chunks[0][0] != CHUNK_JSON:
        raise ConvertError("the first chunk is not JSON")
    binary = b""
    for kind, body in chunks[1:]:
        if kind == CHUNK_BIN and not binary:
            binary = body
    try:
        doc = json.loads(chunks[0][1].decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):
        raise ConvertError("the JSON chunk is not valid")
    if not isinstance(doc, dict):
        raise ConvertError("the JSON chunk is not an object")
    if doc.get("extensionsRequired"):
        raise ConvertError("the file needs an extension: " + ", ".join(str(x) for x in doc["extensionsRequired"])[:60])
    for buffer in need_list(doc, "buffers"):
        if "uri" in buffer:
            raise ConvertError("a buffer is in another file or in a data address. Export as GLB with the buffer inside")
    meshes = need_list(doc, "meshes")
    mesh = Mesh()
    for mesh_index in glb_mesh_ids(doc):
        for primitive in meshes[mesh_index].get("primitives", []):
            if primitive.get("mode", TRIANGLES) != TRIANGLES:
                raise ConvertError("only triangle lists are supported")
            attributes = primitive.get("attributes", {})
            if "POSITION" not in attributes:
                raise ConvertError("a primitive has no POSITION")
            positions = glb_accessor(doc, binary, attributes["POSITION"], "VEC3", (5126,))
            if "TEXCOORD_0" in attributes:
                uvs = glb_accessor(doc, binary, attributes["TEXCOORD_0"], "VEC2", (5126,))
                if len(uvs) != len(positions):
                    raise ConvertError("POSITION and TEXCOORD_0 have different counts")
            else:
                uvs = [(0.0, 0.0)] * len(positions)
            if "indices" in primitive:
                flat = [i[0] for i in glb_accessor(doc, binary, primitive["indices"], "SCALAR", (5121, 5123, 5125))]
            else:
                flat = list(range(len(positions)))
            if len(flat) % 3 != 0:
                raise ConvertError("the index count is not a multiple of 3")
            if len(flat) // 3 + len(mesh.tris) > MAX_TRIS:
                raise ConvertError(f"more than {MAX_TRIS} triangles")
            if len(positions) + len(mesh.verts) > MAX_VERTS:
                raise ConvertError(f"more than {MAX_VERTS} vertices")
            base = len(mesh.verts)
            mesh.verts.extend(positions)
            for k in range(0, len(flat), 3):
                ids = flat[k:k + 3]
                if any(i >= len(positions) for i in ids):
                    raise ConvertError("an index is past the last vertex")
                mesh.tris.append(tuple(base + i for i in ids))
                mesh.uvs.append(tuple(tuple(uvs[i]) for i in ids))
    if not mesh.tris:
        raise ConvertError("the file has no triangle")
    return mesh


# ---- transform ----

def parse_map(text):
    parts = [p.strip().lower() for p in text.split(",")]
    if len(parts) != 3:
        raise ConvertError("--map needs three terms, for example x,z,-y")
    rows = []
    for part in parts:
        sign = -1.0 if part.startswith("-") else 1.0
        axis = part.lstrip("-")
        if axis not in ("x", "y", "z"):
            raise ConvertError(f"--map: '{part}' is not an axis")
        rows.append((sign, "xyz".index(axis)))
    if sorted(r[1] for r in rows) != [0, 1, 2]:
        raise ConvertError("--map must use each axis one time")
    return rows


def determinant(rows):
    order = [r[1] for r in rows]
    swaps = sum(1 for i in range(3) for j in range(i + 1, 3) if order[i] > order[j])
    sign = -1 if swaps % 2 else 1
    for s, _ in rows:
        sign *= int(s)
    return sign


def transform(mesh, scale, rows, flip_v):
    if not finite(scale) or scale == 0.0:
        raise ConvertError("--scale must be a finite number that is not 0")
    out = Mesh()
    for vertex in mesh.verts:
        out.verts.append(tuple(f32(rows[i][0] * vertex[rows[i][1]] * scale) for i in range(3)))
    reverse = determinant(rows) < 0
    for ids, uvs in zip(mesh.tris, mesh.uvs):
        uvs = tuple((f32(u), f32(1.0 - v if flip_v else v)) for u, v in uvs)
        if reverse:
            ids = (ids[0], ids[2], ids[1])
            uvs = (uvs[0], uvs[2], uvs[1])
        out.tris.append(ids)
        out.uvs.append(uvs)
    return out


# ---- the CSMo file ----

def chunk(tag, body):
    return tag + struct.pack("<I", len(body)) + body


def write_csm2(mesh, smooth):
    verts = len(mesh.verts)
    tris = len(mesh.tris)
    # The game draws the front of a triangle when its corners turn the other way than they do in OBJ and glTF. Written as they are, the
    # faces of a model look inward and the player sees the inside. So the second and the third corner trade places, with their texture corners.
    turned = Mesh()
    turned.verts = mesh.verts
    turned.tris = [(t[0], t[2], t[1]) for t in mesh.tris]
    turned.uvs = [(c[0], c[2], c[1]) for c in mesh.uvs]
    mesh = turned
    if verts < 1 or verts > MAX_VERTS or tris < 1 or tris > MAX_TRIS:
        raise ConvertError(f"the model has {verts} vertices and {tris} triangles. The limits are {MAX_VERTS} each")
    body = b"CSMo" + struct.pack("<I", 2)
    body += chunk(b"VERT", b"".join(struct.pack("<3f", *v) for v in mesh.verts))
    body += chunk(b"TRIS", b"".join(struct.pack("<3I", *t) for t in mesh.tris))
    body += chunk(b"TEXC", b"".join(struct.pack("<6f", *(c for uv in t for c in uv)) for t in mesh.uvs))
    if smooth:
        body += chunk(b"SHAD", struct.pack("<i", SMOOTH) * tris)
    if len(body) > MAX_FILE:
        raise ConvertError("the file is larger than 1 MB")
    return body


def read_csm2(data):
    """The rules of csm2_load. Return (vertex count, triangle count). Raise ConvertError on a refusal."""
    if len(data) < 8 or len(data) > MAX_FILE or data[:4] != b"CSMo" or struct.unpack_from("<I", data, 4)[0] != 2:
        raise ConvertError("not a CSMo version 2 file")
    at = 8
    found = {}
    while at < len(data):
        if len(data) - at < 8:
            raise ConvertError("a chunk header is cut")
        tag = data[at:at + 4]
        length = struct.unpack_from("<I", data, at + 4)[0]
        at += 8
        if length > len(data) - at:
            raise ConvertError("a chunk goes past the end of the file")
        if tag in (b"VERT", b"TRIS", b"TEXC", b"SHAD", b"NORM"):
            if tag in found:
                raise ConvertError("a tag comes two times")
            found[tag] = data[at:at + length]
        at += length
    if b"VERT" not in found or b"TRIS" not in found:
        raise ConvertError("VERT and TRIS are required")
    vert, tris = found[b"VERT"], found[b"TRIS"]
    if not vert or len(vert) % 12 or not tris or len(tris) % 12:
        raise ConvertError("bad VERT or TRIS size")
    verts, count = len(vert) // 12, len(tris) // 12
    if verts > MAX_VERTS or count > MAX_TRIS:
        raise ConvertError("too many vertices or triangles")
    for blob in (vert, found.get(b"TEXC", b""), found.get(b"NORM", b"")):
        for (value,) in struct.iter_unpack("<f", blob):
            if not finite(value):
                raise ConvertError("a number is not finite")
    for (index,) in struct.iter_unpack("<I", tris):
        if index >= verts:
            raise ConvertError("a vertex number is past the vertices")
    if b"TEXC" in found and len(found[b"TEXC"]) != count * 24:
        raise ConvertError("TEXC has the wrong size")
    if b"SHAD" in found:
        if len(found[b"SHAD"]) != count * 4:
            raise ConvertError("SHAD has the wrong size")
        for (shade,) in struct.iter_unpack("<i", found[b"SHAD"]):
            if shade < FLAT or shade > 2:
                raise ConvertError("a shading is outside -2 to 2")
    if b"NORM" in found and len(found[b"NORM"]) != verts * 12:
        raise ConvertError("NORM has the wrong size")
    return verts, count


# ---- the command line ----

def convert(data, name, scale=1.0, axes="x,y,z", flip_v=False, smooth=False):
    if len(data) > MAX_INPUT:
        raise ConvertError("the input file is larger than 16 MB")
    suffix = Path(name).suffix.lower()
    if suffix == ".glb":
        try:
            mesh = read_glb(data)
        except (KeyError, TypeError, ValueError, AttributeError, IndexError, OverflowError, RecursionError, struct.error):
            # A JSON field with a wrong type must refuse the file, not stop the tool with a trace.
            raise ConvertError("the JSON chunk has a field of a wrong type or a wrong value")
    elif suffix == ".obj":
        mesh = read_obj(data)
    else:
        raise ConvertError("the input must be a .glb or an .obj file")
    mesh = transform(mesh, scale, parse_map(axes), flip_v)
    out = write_csm2(mesh, smooth)
    read_csm2(out)
    return out, len(mesh.verts), len(mesh.tris)


def main(argv):
    parser = argparse.ArgumentParser(description="Convert a .glb or .obj model to a CSMo version 2 file.")
    parser.add_argument("input", nargs="?")
    parser.add_argument("output", nargs="?")
    parser.add_argument("--scale", type=float, default=1.0, help="multiply each position by this number")
    parser.add_argument("--map", default="x,y,z", help="the axes of the output, for example x,z,-y")
    parser.add_argument("--flip-v", action="store_true", help="use 1 - v for the texture coordinates")
    parser.add_argument("--smooth", action="store_true", help="shade all triangles smooth")
    parser.add_argument("--check", metavar="FILE", help="check a CSMo version 2 file and stop")
    args = parser.parse_args(argv)
    try:
        if args.check:
            verts, tris = read_csm2(Path(args.check).read_bytes())
            print(f"{args.check}: ok, {verts} vertices, {tris} triangles")
            return 0
        if not args.input or not args.output:
            parser.error("give an input file and an output file")
        out, verts, tris = convert(Path(args.input).read_bytes(), args.input, args.scale, args.map, args.flip_v, args.smooth)
    except (ConvertError, OSError) as error:
        print(f"model_convert: {error}", file=sys.stderr)
        return 1
    Path(args.output).write_bytes(out)
    print(f"{args.output}: {verts} vertices, {tris} triangles, {len(out)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
