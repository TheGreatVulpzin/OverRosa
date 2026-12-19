"""Add spring bones (the chunk SPRG) to the parts of a body that is already converted (slice S5c).

Usage:
  python -I tools/skin_spring.py in.vrm FOLDER [--file springs.ini] [--map x,y,z] [--bones FILE] [--no-bones]

FOLDER holds model/<prefix>_<n>.csm, as tools/skin_convert.py --split wrote them (steps after it, such as skin_fit.py and skin_hide.py, keep the
chunks). The tool reads the chains and the colliders of VRM (VRM 0.x bone groups or VRMC_springBone), finds the joints in the skeleton of the
parts by the same plan as skin_convert.py, and writes the same chunk SPRG into every part. Every chain of the file is taken, with its numbers. A
chain that does not fit the rules of the format is left out. A chunk SPRG that was there is replaced.

The tool has no rule of its own for one model. The person who makes a model writes a small file (--file): [rule WORD] sections change the numbers of
the chains whose root name has the word, and [chain] and [collider] sections give the chains and the colliders for a model that has no VRM data
(the format is in skin_convert.spring_file_roots).
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import model_split as ms  # noqa: E402
import skin_convert as sc  # noqa: E402
import skin_fit as sf  # noqa: E402
import skin_retarget as rt  # noqa: E402


def without_chunk(data, tag):
    """The chunks of a CSMo file, with the chunk "tag" taken out. Return (header, list of (tag, body))."""
    at, found = 8, []
    while at < len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        if at + 8 + size > len(data):
            raise sc.SkinError("a part file has a chunk that is cut")
        if data[at:at + 4] != tag:
            found.append((data[at:at + 4], data[at + 8:at + 8 + size]))
        at += 8 + size
    return data[:8], found


def size_ratio(plan, folder):
    """How many times larger the skeleton in the part files is than the skeleton of the plan (1.0 when they are the same size or the files do not say)."""
    files = sorted(Path(folder).glob("model/*.csm"))
    if not files:
        return 1.0
    body = dict(sf.read_chunks(files[0].read_bytes()))
    if b"SKEL" not in body:
        return 1.0
    part = rt.world_rest(sf.read_skeleton(body[b"SKEL"]))
    pairs = [(part[n][1], plan.rest_pos[i]) for n, i in enumerate(plan.order) if n < len(part)]
    if len(pairs) < 2:
        return 1.0
    mean_part = [sum(p[k] for p, _ in pairs) / len(pairs) for k in range(3)]
    mean_plan = [sum(q[k] for _, q in pairs) / len(pairs) for k in range(3)]
    spread_part = sum(sum((p[k] - mean_part[k]) ** 2 for k in range(3)) for p, _ in pairs)
    spread_plan = sum(sum((q[k] - mean_plan[k]) ** 2 for k in range(3)) for _, q in pairs)
    return (spread_part / spread_plan) ** 0.5 if spread_plan > 1e-12 else 1.0


def make_chunk(doc_bytes, folder, words, axes="x,y,z", bones_text="", use_bones=True, log=print, spring_text=None):
    doc, binary = ms.read_document(doc_bytes)
    rows = mc.parse_map(axes)
    info = {}
    groups = ms.collect(doc, binary, info)
    to_new, factor = ms.fit(groups, None, rows)
    factory = sc.split_plan_factory
    plan = factory(bones_text, use_bones, 0, False, words, spring_text)(doc, binary, groups, info, to_new, factor, rows)
    # skin_fit.py scaled the parts after the conversion, and it does not know the chunk SPRG. The colliders are lengths, so they take the same scale.
    scale = size_ratio(plan, folder)
    if abs(scale - 1.0) > 0.01:
        log(f"the parts are {scale:.3f} times the size of the conversion: the colliders take that scale")
        plan = factory(bones_text, use_bones, 0, False, words, spring_text, scale)(doc, binary, groups, info, to_new, factor, rows)
    return plan.spring


def add(data_in, folder, words, axes="x,y,z", bones_text="", use_bones=True, log=print, spring_text=None):
    chunk = make_chunk(data_in, folder, words, axes, bones_text, use_bones, log, spring_text)
    if chunk is None:
        raise sc.SkinError("no spring chain fits the skeleton")
    files = sorted(Path(folder).glob("model/*.csm"))
    if not files:
        raise sc.SkinError("no part file in the folder")
    for f in files:
        header, chunks = without_chunk(f.read_bytes(), b"SPRG")
        if not any(tag == b"SKEL" for tag, _ in chunks):
            raise sc.SkinError(f"{f.name} has no skeleton")
        out = bytearray(header)
        for tag, body in chunks:
            # The chunk SPLM has one angle for each chain of the old SPRG, so it does not fit the new chains.
            if tag != b"SPLM":
                out += mc.chunk(tag, body)
        out += mc.chunk(b"SPRG", chunk)
        f.write_bytes(bytes(out))
    log(f"{struct.unpack_from('<I', chunk)[0]} chains written to {len(files)} files")


def main(argv):
    parser = argparse.ArgumentParser(description="Add spring bones to the parts of a converted body.")
    parser.add_argument("input")
    parser.add_argument("folder")
    parser.add_argument("--file", metavar="FILE", help="a small text file of the person who makes the model: [rule WORD] sections change the numbers of the chains, [chain] and [collider] sections give them (see skin_convert.spring_file_roots)")
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--bones", metavar="FILE")
    parser.add_argument("--no-bones", action="store_true")
    args = parser.parse_args(argv)
    try:
        text = Path(args.bones).read_text(encoding="utf-8") if args.bones else ""
        add(Path(args.input).read_bytes(), args.folder, [], args.map, text, not args.no_bones,
            spring_text=Path(args.file).read_text(encoding="utf-8") if args.file else None)
    except (sc.SkinError, ms.SplitError, mc.ConvertError, OSError) as error:
        print(f"skin_spring: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
