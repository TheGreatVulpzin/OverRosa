"""Make the models, the picture and the sound of the mod demo.containers.

    python make_files.py

You do not need this file to use the mod: its results are in model/, texture/ and sound/. It needs Pillow. The script draws every file from numbers, so
nothing here comes from another author.

The space of an item: x to the right, y up, the front to -z, in meters. The center of the item is at zero.
"""
import math
import random
import struct
import wave
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
COLORS = [(74, 82, 58), (46, 50, 38), (92, 96, 104), (30, 32, 36), (196, 160, 70), (54, 58, 66)]
CLOTH, STRAP, STEEL, DARK, BRASS, INSIDE = range(6)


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

    def roll(self, rows, color, sides=8):
        """A round body along x through (x, radius up, radius deep) rows, with two flat ends."""
        turn = math.pi / sides
        rings = [[(x, up * math.sin(2 * math.pi * k / sides + turn), deep * math.cos(2 * math.pi * k / sides + turn)) for k in range(sides)]
                 for x, up, deep in rows]
        for a, b in zip(rings, rings[1:]):
            for k in range(sides):
                n = (k + 1) % sides
                self.face([a[k], a[n], b[n], b[k]], color)
        self.face(rings[0][::-1], color)
        self.face(rings[-1], color)

    def turn_back(self):
        self.points = [(-x, y, -z) for x, y, z in self.points]

    def write(self, name):
        lines = ["# Made by make_files.py"]
        lines += ["v %.5f %.5f %.5f" % p for p in self.points]
        lines += ["vt %.4f 0.5" % ((c + 0.5) / len(COLORS)) for c in range(len(COLORS))]
        for corners, color in self.faces:
            lines.append("f " + " ".join(f"{c}/{color + 1}" for c in corners))
        (HERE / "model" / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def bags():
    m = Model()
    m.roll([(-0.3, 0.09, 0.08), (-0.27, 0.14, 0.12), (0.27, 0.14, 0.12), (0.3, 0.09, 0.08)], CLOTH)
    for x in (-0.13, 0.13):
        m.box((x - 0.02, -0.135, -0.127), (x + 0.02, 0.145, 0.127), STRAP)
        m.box((x - 0.012, 0.14, -0.012), (x + 0.012, 0.21, 0.012), STRAP)
    m.box((-0.142, 0.2, -0.014), (0.142, 0.225, 0.014), STRAP)
    m.box((-0.24, 0.128, -0.008), (0.24, 0.136, 0.008), BRASS)
    m.write("duffel_bag.obj")
    m = Model()
    m.box((-0.11, -0.09, -0.04), (0.11, 0.07, 0.04), CLOTH)
    m.box((-0.115, 0.03, -0.048), (0.115, 0.085, 0.048), STRAP)
    for x in (-0.06, 0.06):
        m.box((x - 0.012, 0.0, -0.052), (x + 0.012, 0.04, -0.046), BRASS)
    m.write("pouch.obj")


def door(m, x0, x1, z0, z1):
    m.box((x0, -0.175, z0), (x1, 0.175, z1), STEEL)


def safes():
    """The door is drawn at the front and then turned, so it faces the player that holds the safe."""
    m = Model()
    m.box((-0.2, -0.2, -0.16), (0.2, 0.2, 0.18), DARK)
    door(m, -0.175, 0.175, -0.18, -0.16)
    m.box((-0.13, -0.04, -0.2), (-0.1, 0.05, -0.18), BRASS)
    m.box((0.0, -0.03, -0.195), (0.06, 0.03, -0.18), DARK)
    m.turn_back()
    m.write("safe.obj")
    m = Model()
    # Five walls around an empty room, and the door at the right side.
    m.box((-0.2, -0.2, -0.16), (-0.17, 0.2, 0.18), DARK)
    m.box((0.17, -0.2, -0.16), (0.2, 0.2, 0.18), DARK)
    m.box((-0.17, 0.17, -0.16), (0.17, 0.2, 0.18), DARK)
    m.box((-0.17, -0.2, -0.16), (0.17, -0.17, 0.18), DARK)
    m.box((-0.17, -0.17, 0.15), (0.17, 0.17, 0.18), INSIDE)
    m.box((-0.17, -0.01, -0.14), (0.17, 0.0, 0.15), STEEL)
    door(m, 0.18, 0.2, -0.51, -0.16)
    m.box((0.2, -0.04, -0.47), (0.22, 0.05, -0.44), BRASS)
    m.turn_back()
    m.write("safe_open.obj")


def sound(name, knocks, pitch):
    """Short knocks of metal, each with a start and a volume: the bolt of the safe, or the handle of a locked one."""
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
bags()
safes()
sound("safe_click.wav", ((0, 0.6), (1700, 1.0)), 1.0)
sound("safe_rattle.wav", ((0, 1.0), (1000, 0.7), (2000, 0.9)), 0.5)
paint.save(HERE / "texture" / "bags.png", optimize=True)
