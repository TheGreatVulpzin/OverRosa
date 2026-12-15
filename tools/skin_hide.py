"""Mark the triangles of a body that the cloth hides (slice S5c).

Usage:
  python -I tools/skin_hide.py --body ds_5.csm --cloth ds_0.csm ds_3.csm ... --out DIR [--radius 0.05]

The skin under a dress or a sleeve is never seen, and it costs drawing time. It also shows through the cloth when the two follow slightly
different weights (see tools/skin_shrink.py). This tool writes the chunk HIDE into a copy of the body file (layout in src/common/media_check.h):
one byte for each triangle, 0 when nothing covers it, or the number of the cloth that covers it. The number is the part number of the cloth
file plus 1: the file name must end with _N.csm, as ds_3.csm. The client does not draw a triangle while the part of its cloth is worn. When
the part is off (the setting "unworn" in model/<name>.ini) the triangle shows again. Nothing is deleted from the file.

A skin vertex is covered when a cloth vertex lies within RADIUS of it, on the side that its normal points to. A triangle is covered when all
three of its vertices are. Vertices of the head never count as covered. Use the files after tools/skin_fit.py: all the files must be in the
same space.

It reads the files as data, and writes the body file with the new chunk into DIR under the same name. A body that has a HIDE chunk already
gets a new one.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_fit as sf  # noqa: E402
import skin_shrink as ss  # noqa: E402

MAX_COVER = 8   # MEDIA_HIDE_MAX_COVER in src/common/media_check.h


def part_number(path):
    match = re.search(r"_(\d+)\.csm$", Path(path).name)
    if not match or int(match.group(1)) >= MAX_COVER:
        raise ss.ShrinkError(f"{Path(path).name}: the name must end with _N.csm, with N from 0 to {MAX_COVER - 1}")
    return int(match.group(1))


def hide_bytes(corners, labels_of_vertex):
    """One byte for each triangle: the cover number (label + 1) shared by most corners when all three corners are covered, else 0."""
    out = bytearray()
    for tri in corners:
        labels = [labels_of_vertex.get(c) for c in tri]
        if any(label is None for label in labels):
            out.append(0)
        else:
            out.append(max(set(labels), key=labels.count) + 1)
    return bytes(out)


def with_hide(chunks, hide):
    """The chunks with a HIDE chunk after the last one that is there. An old HIDE chunk goes."""
    return [(t, c) for t, c in chunks if t != b"HIDE"] + [(b"HIDE", hide)]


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
    if len(normals) != len(verts) or len(body[b"TRIS"]) % 12:
        raise ss.ShrinkError("the chunks of the body do not agree")
    count = len(body[b"TRIS"]) // 12
    corners = [struct.unpack_from("<3I", body[b"TRIS"], 12 * t) for t in range(count)]
    if any(c >= len(verts) for tri in corners for c in tri):
        raise ss.ShrinkError("a triangle uses a vertex that does not exist")
    skin = body.get(b"SKIN", b"")
    joints = sf.read_skeleton(body[b"SKEL"]) if b"SKEL" in body else []
    frozen = ss.head_vertices(skin, joints, len(verts)) if skin and len(skin) == len(verts) * 8 else set()
    cloth, labels = [], []
    for path in cloth_paths:
        number = part_number(path)
        points = ss.read_points(dict(sf.read_chunks(Path(path).read_bytes())), b"VERT")
        cloth += points
        labels += [number] * len(points)
    found = ss.covering(verts, normals, frozen, cloth, labels, radius)
    hide = hide_bytes(corners, found)
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in with_hide(chunks, hide):
        out += mc.chunk(tag, content)
    if len(out) > mc.MAX_FILE:
        raise ss.ShrinkError("the file is larger than 1 MB")
    target = Path(out_dir) / Path(body_path).name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(out))
    marked = sum(1 for b in hide if b)
    log(f"{target}: {marked} of {count} triangles marked as covered")
    return marked


def main(argv):
    parser = argparse.ArgumentParser(description="Mark the triangles of a body that the cloth hides.")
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
