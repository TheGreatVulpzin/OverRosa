"""Add spring bones (the chunk SPRG) to the parts of a body that is already converted (slice S5c).

Usage:
  python -I tools/skin_spring.py in.vrm FOLDER [--words hair,tail] [--map x,y,z] [--bones FILE] [--no-bones]

FOLDER holds model/<prefix>_<n>.csm, as tools/skin_convert.py --split wrote them (steps after it, such as skin_fit.py and skin_hide.py, keep the
chunks). The tool reads the chains of VRM (VRM 0.x bone groups or VRMC_springBone), finds the joints in the skeleton of the parts by the same plan
as skin_convert.py, and writes the same chunk SPRG into every part. A chain that does not fit the rules of the format is left out, and the tool
says how many chains it kept. A chunk SPRG that was there is replaced. Without --words every chain is taken.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402
import model_split as ms  # noqa: E402
import skin_convert as sc  # noqa: E402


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


def make_chunk(doc_bytes, folder, words, axes="x,y,z", bones_text="", use_bones=True, log=print):
    doc, binary = ms.read_document(doc_bytes)
    rows = mc.parse_map(axes)
    info = {}
    groups = ms.collect(doc, binary, info)
    to_new, factor = ms.fit(groups, None, rows)
    plan = sc.split_plan_factory(bones_text, use_bones, 0, False, words)(doc, binary, groups, info, to_new, factor, rows)
    return plan.spring


def add(data_in, folder, words, axes="x,y,z", bones_text="", use_bones=True, log=print):
    chunk = make_chunk(data_in, folder, words, axes, bones_text, use_bones, log)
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
            out += mc.chunk(tag, body)
        out += mc.chunk(b"SPRG", chunk)
        f.write_bytes(bytes(out))
    log(f"{struct.unpack_from('<I', chunk)[0]} chains written to {len(files)} files")


def main(argv):
    parser = argparse.ArgumentParser(description="Add spring bones to the parts of a converted body.")
    parser.add_argument("input")
    parser.add_argument("folder")
    parser.add_argument("--words", default="", help="a comma list of words: take the chains whose root name has one of them (default: all)")
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--bones", metavar="FILE")
    parser.add_argument("--no-bones", action="store_true")
    args = parser.parse_args(argv)
    try:
        text = Path(args.bones).read_text(encoding="utf-8") if args.bones else ""
        add(Path(args.input).read_bytes(), args.folder, sc.spring_words(args.words or "all"), args.map, text, not args.no_bones)
    except (sc.SkinError, ms.SplitError, mc.ConvertError, OSError) as error:
        print(f"skin_spring: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
