"""Make the models, the picture and the sounds of the mod demo.props.

    python make_files.py

You do not need this file to use the mod: its results are in model/, texture/ and sound/. It needs Pillow. The script draws every file from numbers, so
nothing here comes from another author.

The space of a prop: x to the right, y up, the front to -z, in meters. The center of the prop is at zero.
"""
import math
import random
import struct
import wave
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
COLORS = [(134, 92, 54), (104, 70, 42), (92, 96, 104), (44, 46, 52), (196, 160, 70), (166, 124, 78), (214, 208, 190), (60, 40, 26)]
WOOD, WOOD_DARK, STEEL, DARK, BRASS, WOOD_LIGHT, PAPER, INSIDE = range(8)


class Model:
    def __init__(self):
        self.points, self.faces = [], []

    def face(self, corners, color):
        first = len(self.points) + 1
        self.points += corners
        for k in range(1, len(corners) - 1):
            self.faces.append(((first, first + k, first + k + 1), color))

    def box(self, low, high, color, open_front=False):
        (x0, y0, z0), (x1, y1, z1) = low, high
        sides = [
            [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
            [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
            [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
        ]
        for corners in sides[:5] if open_front else sides:
            self.face(corners, color)

    def write(self, name):
        lines = ["# Made by make_files.py"]
        lines += ["v %.5f %.5f %.5f" % p for p in self.points]
        lines += ["vt %.4f 0.5" % ((c + 0.5) / len(COLORS)) for c in range(len(COLORS))]
        for corners, color in self.faces:
            lines.append("f " + " ".join(f"{c}/{color + 1}" for c in corners))
        (HERE / "model" / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def frame(m, low, high, wide, color):
    """Four boards around a rectangle on the x and y sides."""
    (x0, y0, z0), (x1, y1, z1) = low, high
    m.box((x0, y0, z0), (x0 + wide, y1, z1), color)
    m.box((x1 - wide, y0, z0), (x1, y1, z1), color)
    m.box((x0 + wide, y0, z0), (x1 - wide, y0 + wide, z1), color)
    m.box((x0 + wide, y1 - wide, z0), (x1 - wide, y1, z1), color)


def doors():
    m = Model()
    m.box((-0.5, -1.05, -0.025), (0.5, 1.05, 0.025), WOOD)
    frame(m, (-0.5, -1.05, -0.04), (0.5, 1.05, 0.04), 0.1, WOOD_DARK)
    m.box((-0.4, -0.05, -0.04), (0.4, 0.05, 0.04), WOOD_DARK)
    m.box((0.41, -0.06, -0.09), (0.47, 0.0, 0.09), BRASS)
    m.write("wood_door.obj")
    m = Model()
    m.box((-0.6, -1.05, -0.07), (0.6, 1.05, 0.07), STEEL)
    frame(m, (-0.6, -1.05, -0.1), (0.6, 1.05, 0.1), 0.12, DARK)
    m.box((-0.03, -0.2, -0.1), (0.03, 0.2, -0.07), BRASS)
    m.box((-0.2, -0.03, -0.1), (0.2, 0.03, -0.07), BRASS)
    for y in (-0.75, 0.0, 0.75):
        m.box((0.36, y - 0.06, -0.09), (0.48, y + 0.06, -0.07), DARK)
    m.write("vault_door.obj")
    m = Model()
    m.box((-0.6, -0.05, -0.6), (0.6, 0.03, 0.6), STEEL)
    for x in (-0.4, 0.0, 0.4):
        m.box((x - 0.05, 0.03, -0.55), (x + 0.05, 0.05, 0.55), DARK)
    m.box((-0.1, 0.03, -0.58), (0.1, 0.09, -0.54), BRASS)
    m.write("hatch.obj")


def boxes():
    m = Model()
    m.box((-0.37, -0.37, -0.37), (0.37, 0.37, 0.37), WOOD_LIGHT)
    for x in (-0.4, 0.32):
        for z in (-0.4, 0.32):
            m.box((x, -0.4, z), (x + 0.08, 0.4, z + 0.08), WOOD)
    for y in (-0.4, 0.32):
        for side in (-0.4, 0.32):
            m.box((-0.32, y, side), (0.32, y + 0.08, side + 0.08), WOOD)
            m.box((side, y, -0.32), (side + 0.08, y + 0.08, 0.32), WOOD)
    m.write("crate.obj")
    for name, is_open in (("chest.obj", False), ("chest_open.obj", True)):
        m = Model()
        m.box((-0.5, -0.3, -0.3), (0.5, -0.25, 0.3), WOOD)
        m.box((-0.5, -0.25, -0.3), (0.5, 0.1, -0.25), WOOD)
        m.box((-0.5, -0.25, 0.25), (0.5, 0.1, 0.3), WOOD)
        m.box((-0.5, -0.25, -0.25), (-0.45, 0.1, 0.25), WOOD)
        m.box((0.45, -0.25, -0.25), (0.5, 0.1, 0.25), WOOD)
        for x in (-0.35, 0.31):
            m.box((x, -0.3, -0.32), (x + 0.04, 0.1, -0.3), DARK)
        if is_open:
            m.box((-0.45, -0.25, -0.25), (0.45, -0.2, 0.25), INSIDE)
            m.box((-0.5, 0.1, 0.3), (0.5, 0.7, 0.35), WOOD_DARK)
            m.box((-0.5, 0.1, 0.24), (0.5, 0.14, 0.3), DARK)
        else:
            m.box((-0.5, 0.1, -0.3), (0.5, 0.3, 0.3), WOOD_DARK)
            m.box((-0.05, 0.02, -0.34), (0.05, 0.16, -0.3), BRASS)
        m.write(name)
    m = Model()
    m.box((-0.08, -0.015, -0.03), (0.08, 0.015, 0.03), WOOD_LIGHT)
    m.write("chip.obj")
    m = Model()
    for x in (-0.4, 0.34):
        m.box((x, -0.8, -0.03), (x + 0.06, 0.8, 0.03), WOOD_DARK)
    m.box((-0.5, 0.0, -0.05), (0.5, 0.7, -0.03), PAPER)
    for y in (0.5, 0.34, 0.18):
        m.box((-0.38, y, -0.056), (0.38 if y > 0.2 else 0.1, y + 0.05, -0.05), DARK)
    m.write("sign.obj")


def sound(name, knocks, pitch):
    """Short knocks, each with a start and a volume: a door that moves, or a locked one."""
    rate, count = 22050, 4000
    noise, samples = random.Random(3), [0.0] * count
    for start, loud in knocks:
        for k in range(count - start):
            t = k / rate
            ring = math.sin(2 * math.pi * 2300 * pitch * t) * 0.4 + math.sin(2 * math.pi * 3710 * pitch * t) * 0.25 + noise.uniform(-0.5, 0.5) * math.exp(-t * 400)
            samples[start + k] += loud * ring * math.exp(-t * 70)
    top = max(abs(s) for s in samples)
    with wave.open(str(HERE / "sound" / name), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(b"".join(struct.pack("<h", int(s / top * 12000)) for s in samples))


paint = Image.new("RGB", (8 * len(COLORS), 8))
for i, c in enumerate(COLORS):
    paint.paste(c, (8 * i, 0, 8 * i + 8, 8))
for folder in ("model", "texture", "sound"):
    (HERE / folder).mkdir(exist_ok=True)
doors()
boxes()
sound("door.wav", ((0, 0.8), (1300, 1.0)), 0.12)
sound("rattle.wav", ((0, 1.0), (1000, 0.7), (2000, 0.9)), 0.5)
paint.save(HERE / "texture" / "props.png", optimize=True)
