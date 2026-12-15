"""Write the chunk HITS into the first part of a skinned body (slice S5d).

Usage:
  python -I tools/skin_hits.py --parts ds_0.csm ds_1.csm ... --out DIR

The server can use the hit radii of the model (hit_mode=model in the record type=body). For each of the 15 bones of the game the tool takes the
vertices that the bone moves most (the strongest joint of the vertex, followed up to a joint with a bone), finds their middle, and sets the
radius so that a sphere holds 90 percent of them. The result is clamped to 0.05 to 0.75. A bone that no vertex follows keeps the radius of the
base game, and the tool says so. Run it after tools/skin_fit.py: the files must have the scale of the game. The cloth and the skin count the
same, so a skirt makes the sphere of the hips larger.

It reads the files as data and writes a copy of the first part, with the chunk, into DIR. The other parts are not changed and not copied.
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
import skin_shrink as ss  # noqa: E402

BASE_RADIUS = [0.375, 0.25, 0.1875, 0.125, 0.125, 0.0625, 0.125, 0.125, 0.0625, 0.125, 0.125, 0.125, 0.125, 0.125, 0.125]
HIT_MIN, HIT_MAX = 0.05, 0.75
SHARE = 0.9


def bone_owner(joints):
    """The bone of the game that moves each joint: its own, or the one of the nearest parent that has one."""
    owner = []
    for parent, bone, _, _ in joints:
        owner.append(bone if bone != rt.NO_BONE else (owner[parent] if parent >= 0 else None))
    return owner


def radii(parts, joints):
    """([radius for each bone], [bones that no vertex follows]). parts: a list of (points, skin bytes)."""
    owner = bone_owner(joints)
    groups = [[] for _ in range(15)]
    for points, skin in parts:
        for n, point in enumerate(points):
            best = max(range(4), key=lambda s: skin[n * 8 + 4 + s])
            if not skin[n * 8 + 4 + best] or skin[n * 8 + best] >= len(joints):
                continue
            bone = owner[skin[n * 8 + best]]
            if bone is not None and 0 <= bone < 15:
                groups[bone].append(point)
    out, missing = [], []
    for bone, group in enumerate(groups):
        if not group:
            out.append(BASE_RADIUS[bone])
            missing.append(bone)
            continue
        middle = [sum(p[k] for p in group) / len(group) for k in range(3)]
        distances = sorted(math.dist(p, middle) for p in group)
        value = distances[min(len(distances) - 1, int(SHARE * len(distances)))]
        out.append(min(HIT_MAX, max(HIT_MIN, value)))
    return out, missing


def run(part_paths, out_dir, log=print):
    if not part_paths:
        raise ss.ShrinkError("give at least one part")
    first = sf.read_chunks(Path(part_paths[0]).read_bytes())
    body = dict(first)
    if b"SKEL" not in body or b"SKIN" not in body:
        raise ss.ShrinkError("the first part has no SKEL or SKIN chunk")
    joints = sf.read_skeleton(body[b"SKEL"])
    parts = []
    for path in part_paths:
        chunks = dict(sf.read_chunks(Path(path).read_bytes()))
        if b"SKIN" not in chunks:
            continue
        points = ss.read_points(chunks, b"VERT")
        if len(chunks[b"SKIN"]) != 8 * len(points):
            raise ss.ShrinkError(f"{Path(path).name}: the SKIN chunk does not match the vertices")
        parts.append((points, chunks[b"SKIN"]))
    values, missing = radii(parts, joints)
    hits = b"".join(struct.pack("<f", v) for v in values)
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in [(t, c) for t, c in first if t != b"HITS"] + [(b"HITS", hits)]:
        out += mc.chunk(tag, content)
    if len(out) > mc.MAX_FILE:
        raise ss.ShrinkError("the file is larger than 1 MB")
    target = Path(out_dir) / Path(part_paths[0]).name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(out))
    log(f"{target}: radii " + " ".join(f"{v:.3f}" for v in values))
    for bone in missing:
        log(f"warning: no vertex follows the bone {bone}, it keeps the radius of the game ({BASE_RADIUS[bone]})")
    return values


def main(argv):
    parser = argparse.ArgumentParser(description="Write the chunk HITS into the first part of a skinned body.")
    parser.add_argument("--parts", nargs="+", required=True)
    parser.add_argument("--out", required=True)
    args = parser.parse_args(argv)
    try:
        run(args.parts, args.out)
    except (ss.ShrinkError, sf.FitError, mc.ConvertError, OSError, struct.error, KeyError) as error:
        print(f"skin_hits: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
