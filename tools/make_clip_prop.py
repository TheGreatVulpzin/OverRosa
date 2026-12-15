"""Write a small moving model for tests of the clips (slice S5c): a bar that turns about the vertical axis, with a clip named "idle".

Usage:
  python -I tools/make_clip_prop.py OUT.csm [--seconds 2.0]

The file is a model of version 2 with two joints, a skin, a texture coordinate for each triangle and one clip. The bar is 0.1 by 0.1 by 0.8 and
turns once in the length of the clip. Copy the file over the model of an item (for example model/item_ak47.csm in the test folder) to see the
client move it. It reads nothing and writes one file.
"""
import argparse
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert as mc  # noqa: E402

NO_BONE = 0xFFFFFFFF
BOX = [(-0.05, -0.05, -0.4), (0.05, -0.05, -0.4), (0.05, 0.05, -0.4), (-0.05, 0.05, -0.4),
       (-0.05, -0.05, 0.4), (0.05, -0.05, 0.4), (0.05, 0.05, 0.4), (-0.05, 0.05, 0.4)]
FACES = [(0, 2, 1), (0, 3, 2), (4, 5, 6), (4, 6, 7), (0, 1, 5), (0, 5, 4), (2, 3, 7), (2, 7, 6), (1, 2, 6), (1, 6, 5), (3, 0, 4), (3, 4, 7)]


def joint(parent, bone, position, rotation=(0.0, 0.0, 0.0, 1.0)):
    return struct.pack("<iI3f4f", parent, bone, *position, *rotation)


def build(seconds=2.0):
    verts = b"".join(struct.pack("<3f", *v) for v in BOX)
    tris = b"".join(struct.pack("<3I", *f) for f in FACES)
    texc = b"".join(struct.pack("<6f", 0, 0, 1, 0, 0, 1) for _ in FACES)
    shad = b"".join(struct.pack("<i", -2) for _ in FACES)
    skel = struct.pack("<I", 2) + joint(-1, NO_BONE, (0, 0, 0)) + joint(0, NO_BONE, (0, 0, 0))
    skin = b"".join(bytes([1, 0, 0, 0, 255, 0, 0, 0]) for _ in BOX)
    keys = b""
    for k in range(5):
        angle = math.radians(90 * k)
        keys += struct.pack("<f4f", seconds * k / 4, 0.0, math.sin(angle / 2), 0.0, math.cos(angle / 2))
    name = b"idle".ljust(16, b"\0")
    clip = struct.pack("<I", 1) + name + struct.pack("<fI", seconds, 1) + struct.pack("<III", 1, 5, 0) + keys
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, content in ((b"VERT", verts), (b"TRIS", tris), (b"TEXC", texc), (b"SHAD", shad), (b"SKEL", skel), (b"SKIN", skin), (b"CLIP", clip)):
        out += mc.chunk(tag, content)
    return bytes(out)


def main(argv):
    parser = argparse.ArgumentParser(description="Write a small moving model for tests of the clips.")
    parser.add_argument("out")
    parser.add_argument("--seconds", type=float, default=2.0)
    args = parser.parse_args(argv)
    if not 0.05 <= args.seconds <= 60:
        print("make_clip_prop: the length is 0.05 to 60 seconds", file=sys.stderr)
        return 1
    Path(args.out).write_bytes(build(args.seconds))
    print(f"{args.out}: written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
