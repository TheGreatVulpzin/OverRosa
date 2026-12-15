"""Shrink the skin of a model under its cloth (slice S5c).

Usage:
  python -I tools/skin_shrink.py --body ds_5.csm --cloth ds_0.csm ds_3.csm ... --out DIR [--amount 0.03] [--radius 0.08]

A body and its cloth are separate meshes that lie very close to each other. The cloth and the skin follow slightly different weights, so
when an arm goes up, the skin can come out through a sleeve or a collar. The usual cure (avatar tools call it "shrink the body under the
clothes") is to pull each skin vertex a little inward, along its normal, where cloth lies over it.

A skin vertex is covered when a cloth vertex lies within RADIUS of it, on the side that its normal points to. A covered vertex moves AMOUNT
inward (in model units, the same as the game: a human is about 1.8 high). Vertices of the head are never moved, so a face under a fringe
keeps its shape. Use the files after tools/skin_fit.py: all the files must be in the same space.

It reads the files as data. It writes only the VERT chunk of the body into DIR, under the same name. Nothing else changes.
"""
import argparse
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import skin_fit as sf  # noqa: E402
import skin_retarget as rt  # noqa: E402


class ShrinkError(Exception):
    pass


def read_points(body, name):
    data = body.get(name)
    if data is None or len(data) % 12:
        raise ShrinkError(f"the file has no good {name.decode()} chunk")
    return [struct.unpack_from("<3f", data, 12 * k) for k in range(len(data) // 12)]


def head_vertices(skin, joints, count):
    """The vertices whose strongest joint is the head, or a joint under it."""
    owner = []
    for parent, bone, _, _ in joints:
        owner.append(bone if bone != rt.NO_BONE else (owner[parent] if parent >= 0 else None))
    out = set()
    for n in range(count):
        best = max(range(4), key=lambda s: skin[n * 8 + 4 + s])
        if skin[n * 8 + 4 + best] and skin[n * 8 + best] < len(joints) and owner[skin[n * 8 + best]] == 2:
            out.add(n)
    return out


def covering(verts, normals, frozen, cloth, labels, radius):
    """{vertex number: label} for the vertices that have a cloth vertex within radius on the side that their normal points to. The label is the
    one of the nearest such cloth vertex. cloth: points. labels: one label for each point."""
    grid = {}
    for k, c in enumerate(cloth):
        grid.setdefault((int(math.floor(c[0] / radius)), int(math.floor(c[1] / radius)), int(math.floor(c[2] / radius))), []).append(k)
    found = {}
    for n, v in enumerate(verts):
        if n in frozen:
            continue
        nv = normals[n]
        cell = (int(math.floor(v[0] / radius)), int(math.floor(v[1] / radius)), int(math.floor(v[2] / radius)))
        best = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for k in grid.get((cell[0] + dx, cell[1] + dy, cell[2] + dz), ()):
                        c = cloth[k]
                        d = math.dist(v, c)
                        # A point at the same place (the vertex itself) does not cover it.
                        if 1e-9 < d <= radius and rt.dot(rt.sub(c, v), nv) > 0.5 * d and (best is None or d < best[0]):
                            best = (d, labels[k])
        if best is not None:
            found[n] = best[1]
    return found


def covered_vertices(verts, normals, frozen, cloth, radius):
    """The numbers of the vertices that have a cloth vertex within radius on the side that their normal points to."""
    return set(covering(verts, normals, frozen, cloth, [0] * len(cloth), radius))


def shrink(verts, normals, frozen, cloth, amount, radius):
    """The new vertices. verts and normals: the body. frozen: the numbers of the vertices that stay. cloth: the points of the cloth."""
    covered = covered_vertices(verts, normals, frozen, cloth, radius)
    out = [tuple(a - b * amount for a, b in zip(v, normals[n])) if n in covered else v for n, v in enumerate(verts)]
    return out, len(covered)


def run(body_path, cloth_paths, out_dir, amount=0.03, radius=0.08, log=print):
    if not 0.0 <= amount <= 0.2 or not 0.005 <= radius <= 1.0:
        raise ShrinkError("the amount must be 0 to 0.2 and the radius 0.005 to 1")
    chunks = sf.read_chunks(Path(body_path).read_bytes())
    body = dict(chunks)
    verts = read_points(body, b"VERT")
    normals = read_points(body, b"NORM")
    if len(normals) != len(verts):
        raise ShrinkError("the NORM chunk does not match the VERT chunk")
    skin = body.get(b"SKIN", b"")
    joints = sf.read_skeleton(body[b"SKEL"]) if b"SKEL" in body else []
    frozen = head_vertices(skin, joints, len(verts)) if skin and len(skin) == len(verts) * 8 else set()
    cloth = []
    for path in cloth_paths:
        cloth += read_points(dict(sf.read_chunks(Path(path).read_bytes())), b"VERT")
    new, moved = shrink(verts, normals, frozen, cloth, amount, radius)
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in chunks:
        if tag == b"VERT":
            content = b"".join(struct.pack("<3f", *(mc.f32(c) for c in v)) for v in new)
        out += mc.chunk(tag, content)
    target = Path(out_dir) / Path(body_path).name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(out))
    log(f"{target}: {moved} of {len(verts)} vertices moved {amount} inward ({len(frozen)} of the head kept)")
    return moved


def main(argv):
    parser = argparse.ArgumentParser(description="Shrink the skin of a model under its cloth.")
    parser.add_argument("--body")
    parser.add_argument("--cloth", nargs="+")
    parser.add_argument("--out", required=True)
    parser.add_argument("--amount", type=float, default=None)
    parser.add_argument("--radius", type=float, default=0.08)
    args = parser.parse_args(argv)
    if args.amount is None:
        args.amount = 0.03
    try:
        if not (args.body and args.cloth):
            parser.error("give --body and --cloth")
        run(args.body, args.cloth, args.out, args.amount, args.radius)
    except (ShrinkError, sf.FitError, mc.ConvertError, OSError, struct.error, KeyError) as error:
        print(f"skin_shrink: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
