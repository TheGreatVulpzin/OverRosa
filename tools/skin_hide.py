"""Delete the triangles of a body that the cloth hides (slice S5c).

Usage:
  python -I tools/skin_hide.py --body ds_5.csm --cloth ds_0.csm ds_3.csm ... --out DIR [--radius 0.05]

The skin under a dress or a sleeve is never seen, and it still costs drawing time. It also shows through the cloth when the two follow
slightly different weights (see tools/skin_shrink.py). Avatar tools call the cure "delete the body under the clothes". This tool does that
with the same test as skin_shrink: a skin vertex is covered when a cloth vertex lies within RADIUS of it, on the side that its normal points
to. A triangle goes when all three of its vertices are covered. The vertices that no triangle uses go too. Vertices of the head never count
as covered.

The input file stays as it is. The result goes into DIR under the same name, so to get the full body back, load the original file. Use the
files after tools/skin_fit.py: all the files must be in the same space.

It reads the files as data. Chunks per vertex: VERT, NORM, SKIN. Chunks per triangle: TRIS, TEXC, SHAD. All other chunks are copied.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_fit as sf  # noqa: E402
import skin_shrink as ss  # noqa: E402

PER_VERTEX = {b"VERT": 12, b"NORM": 12, b"SKIN": 8}
PER_TRIANGLE = {b"TRIS": 12, b"TEXC": 24, b"SHAD": 4}


def remove_triangles(chunks, covered):
    """The chunks without the triangles whose three vertices are all in covered, and without the vertices that nothing uses.
    Return (chunks, triangles deleted, vertices deleted)."""
    body = dict(chunks)
    verts = len(body[b"VERT"]) // 12
    tri_data = body[b"TRIS"]
    count = len(tri_data) // 12
    if len(tri_data) % 12 or any(len(body[t]) != size * count for t, size in PER_TRIANGLE.items() if t in body):
        raise ss.ShrinkError("the triangle chunks do not agree")
    if any(len(body[t]) != size * verts for t, size in PER_VERTEX.items() if t in body):
        raise ss.ShrinkError("the vertex chunks do not agree")
    corners = [struct.unpack_from("<3I", tri_data, 12 * t) for t in range(count)]
    if any(c >= verts for tri in corners for c in tri):
        raise ss.ShrinkError("a triangle uses a vertex that does not exist")
    keep = [t for t, tri in enumerate(corners) if not all(c in covered for c in tri)]
    used = sorted({c for t in keep for c in corners[t]})
    remap = {old: new for new, old in enumerate(used)}
    out = []
    for tag, content in chunks:
        if tag in PER_VERTEX:
            size = PER_VERTEX[tag]
            content = b"".join(content[v * size:(v + 1) * size] for v in used)
        elif tag == b"TRIS":
            content = b"".join(struct.pack("<3I", *(remap[c] for c in corners[t])) for t in keep)
        elif tag in PER_TRIANGLE:
            size = PER_TRIANGLE[tag]
            content = b"".join(content[t * size:(t + 1) * size] for t in keep)
        out.append((tag, content))
    return out, count - len(keep), verts - len(used)


def run(body_path, cloth_paths, out_dir, radius=0.05, log=print):
    if not 0.005 <= radius <= 1.0:
        raise ss.ShrinkError("the radius must be 0.005 to 1")
    chunks = sf.read_chunks(Path(body_path).read_bytes())
    body = dict(chunks)
    for tag in (b"VERT", b"NORM", b"TRIS"):
        if tag not in body:
            raise ss.ShrinkError(f"the body has no {tag.decode()} chunk")
    verts = ss.read_points(body, b"VERT")
    normals = ss.read_points(body, b"NORM")
    if len(normals) != len(verts):
        raise ss.ShrinkError("the NORM chunk does not match the VERT chunk")
    skin = body.get(b"SKIN", b"")
    joints = sf.read_skeleton(body[b"SKEL"]) if b"SKEL" in body else []
    frozen = ss.head_vertices(skin, joints, len(verts)) if skin and len(skin) == len(verts) * 8 else set()
    cloth = []
    for path in cloth_paths:
        cloth += ss.read_points(dict(sf.read_chunks(Path(path).read_bytes())), b"VERT")
    covered = ss.covered_vertices(verts, normals, frozen, cloth, radius)
    kept, tris, gone = remove_triangles(chunks, covered)
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in kept:
        out += mc.chunk(tag, content)
    target = Path(out_dir) / Path(body_path).name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(out))
    log(f"{target}: {tris} triangles and {gone} vertices deleted ({len(covered)} of {len(verts)} vertices were covered)")
    return tris


def main(argv):
    parser = argparse.ArgumentParser(description="Delete the triangles of a body that the cloth hides.")
    parser.add_argument("--body", required=True)
    parser.add_argument("--cloth", nargs="+", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--radius", type=float, default=0.05)
    args = parser.parse_args(argv)
    try:
        run(args.body, args.cloth, args.out, args.radius)
    except (ss.ShrinkError, sf.FitError, mc.ConvertError, OSError, struct.error, KeyError) as error:
        print(f"skin_hide: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
