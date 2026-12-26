"""Make the models and the pictures of the mod demo-guns.

    python make_files.py [folder of the Kenney Blaster Kit 2.1]

You do not need this file to use the mod: its results are in model/ and texture/. It needs Pillow. The nail gun comes from
source/nail_gun.glb. With no argument the script makes the nail gun only. The toy blaster is blaster-b and clip-small of the
Blaster Kit, made smaller and painted pink. CREDITS.txt names the authors.

The space of a gun: x to the right, y up, the barrel to -z, in meters. A magazine has its own center in its
middle, so a hand holds it well. The script prints the place of each magazine in its gun: the key mount.magazine of the gun in content/demo_guns.ini.
"""
import io
import json
import math
import struct
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
NAIL_SCALE = 1.8
# The black parts of the nail gun. Pure black shows no light, so the edges of the model would not be visible.
BLACK = (46, 46, 50)


def read_glb(path):
    """The description and the binary data of a .glb file."""
    data = path.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    scene = json.loads(data[20:20 + size])
    return scene, data[28 + size:]


def numbers(scene, binary, index):
    """The rows of one accessor."""
    accessor = scene["accessors"][index]
    view = scene["bufferViews"][accessor["bufferView"]]
    width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[accessor["type"]]
    letter = {5126: "f", 5123: "H", 5125: "I"}[accessor["componentType"]]
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    flat = struct.unpack_from(f"<{width * accessor['count']}{letter}", binary, start)
    return [flat[k:k + width] for k in range(0, len(flat), width)]


def center(lines, name):
    """Move the middle of a model to its center, and print the place where the middle was."""
    rows = [[float(v) for v in line.split()[1:4]] for line in lines if line.startswith("v ")]
    middle = [(min(axis) + max(axis)) / 2 for axis in zip(*rows)]
    print(f"{name}: mount.magazine=" + ", ".join(f"{v + 0.0:.4f}" for v in middle))
    moved = iter(rows)
    return ["v %.5f %.5f %.5f" % tuple(a - b for a, b in zip(next(moved), middle)) if line.startswith("v ") else line
            for line in lines]


def nail_gun(source):
    """Split the file of the nail gun into the gun and its magazine. An item has one picture, so the blue picture goes to the top half
    of a new picture and the black material becomes a flat color in the lower half."""
    scene, binary = read_glb(source)
    for node, result in zip(scene["nodes"], ("nail_gun.obj", "nail_strip.obj")):
        lines, faces, first = ["# Nail gun by Piwin. Changed by make_files.py"], [], 1
        move = node.get("translation", (0, 0, 0))
        for part in scene["meshes"][node["mesh"]]["primitives"]:
            places = numbers(scene, binary, part["attributes"]["POSITION"])
            corners = numbers(scene, binary, part["attributes"]["TEXCOORD_0"])
            order = [row[0] for row in numbers(scene, binary, part["indices"])]
            has_picture = "baseColorTexture" in scene["materials"][part["material"]]["pbrMetallicRoughness"]
            for place in places:
                x, y, z = ((a + b) * NAIL_SCALE for a, b in zip(place, move))
                lines.append("v %.5f %.5f %.5f" % (x, y, z))
            if has_picture and not all(-0.001 <= c <= 1.001 for corner in corners for c in corner):
                sys.exit(f"{source.name}: a corner is outside the picture, so the two halves would mix")
            for u, v in corners:
                lines.append("vt %.5f %.5f" % ((u, 1 - v / 2) if has_picture else (0.5, 0.25)))
            for k in range(0, len(order), 3):
                faces.append("f " + " ".join(f"{i + first}/{i + first}" for i in order[k:k + 3]))
            first += len(places)
        if result == "nail_strip.obj":
            lines = center(lines, result)
        (HERE / "model" / result).write_text("\n".join(lines + faces) + "\n", encoding="ascii", newline="\n")
    view = scene["bufferViews"][scene["images"][0]["bufferView"]]
    start = view.get("byteOffset", 0)
    blue = Image.open(io.BytesIO(binary[start:start + view["byteLength"]])).convert("RGB")
    picture = Image.new("RGB", (blue.width, blue.height * 2), BLACK)
    picture.paste(blue, (0, 0))
    picture.save(HERE / "texture" / "nail_gun.png", optimize=True)


def toy(kit, name, result, scale, move, is_magazine=False):
    """Copy a model of the kit. The kit already points the barrel to -z."""
    lines = ["# Blaster Kit 2.1 by Kenney (kenney.nl), CC0. Changed by make_files.py"]
    for line in (kit / "Models/OBJ format" / name).read_text().splitlines():
        word, *rest = line.split() or [""]
        if word == "v":
            x, y, z = (float(v) * scale for v in rest[:3])
            lines.append("v %.5f %.5f %.5f" % (x + move[0], y + move[1], z + move[2]))
        elif word == "vt":
            lines.append(line.strip())
        elif word == "f":
            lines.append("f " + " ".join("/".join(corner.split("/")[:2]) for corner in rest))
    if is_magazine:
        lines = center(lines, result)
    (HERE / "model" / result).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def toy_picture(kit):
    """The palette of the kit with the warm colors painted pink."""
    image = Image.open(kit / "Models/OBJ format/Textures/colormap.png").convert("RGB")
    flat, shade = image.crop((64, 128, 96, 256)), image.crop((96, 128, 128, 256))
    for x in (192, 256, 320):
        image.paste(flat, (x, 256))
        image.paste(shade, (x + 32, 256))
    image.resize((256, 256), Image.NEAREST).save(HERE / "texture" / "toy_blaster.png", optimize=True)


def flash_picture():
    """The muzzle flash of the nail gun: a small puff of air with four rays. The light adds to the scene, so black shows nothing."""
    side = 64
    picture = Image.new("RGB", (side, side))
    for row in range(side):
        for column in range(side):
            x, y = (abs(2 * (v + 0.5) / side - 1) for v in (column, row))
            puff = max(0, 1 - 2.2 * math.hypot(x, y))
            ray = max(0, 1 - max(x, y)) * max(0, 1 - 9 * min(x, y))
            light = min(1, puff + ray)
            picture.putpixel((column, row), (int(200 * light), int(225 * light), int(255 * light)))
    picture.save(HERE / "texture" / "nail_flash.png", optimize=True)


def main():
    nail_gun(HERE / "source" / "nail_gun.glb")
    flash_picture()
    if len(sys.argv) > 1:
        kit = Path(sys.argv[1])
        toy(kit, "blaster-b.obj", "toy_blaster.obj", 0.9, (0, 0.03, 0.02))
        toy(kit, "clip-small.obj", "toy_darts.obj", 0.6, (0, -0.091, -0.14), is_magazine=True)
        toy_picture(kit)


if __name__ == "__main__":
    main()
