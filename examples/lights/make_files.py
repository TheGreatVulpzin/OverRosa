"""Make the models and the picture of the mod demo.lights.

    python make_files.py

You do not need this file to use the mod: its results are in model/ and texture/. It needs Pillow. The script draws every file from numbers.
The sound comes from another author. CREDITS.txt names it.

The space of a thing: x to the right, y up, the front to -z, in meters. The center is at zero.
"""
import math
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
COLORS = [(36, 38, 44), (90, 94, 102), (200, 40, 34), (40, 70, 200), (250, 236, 200), (104, 70, 42), (74, 48, 30), (230, 230, 235)]
DARK, STEEL, RED, BLUE, GLASS, WOOD, WOOD_DARK, WHITE = range(8)
SIDES = 8


class Model:
    def __init__(self):
        self.points, self.faces = [], []

    def face(self, corners, color):
        first = len(self.points) + 1
        self.points += corners
        for k in range(1, len(corners) - 1):
            self.faces.append(((first, first + k, first + k + 1), color))

    def box(self, low, high, color):
        (x0, y0, z0), (x1, y1, z1) = low, high
        for corners in (
            [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
            [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
            [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
        ):
            self.face(corners, color)

    def tube(self, start, along, across, up, rings, color, end_color):
        """A round body on a line: "rings" has the place on the line and the radius of each ring. across x up points along the line."""
        def ring(place, radius):
            out = []
            for k in range(SIDES):
                a = 2 * math.pi * k / SIDES
                out.append(tuple(start[i] + along[i] * place + radius * (math.cos(a) * across[i] + math.sin(a) * up[i]) for i in range(3)))
            return out

        rows = [ring(place, radius) for place, radius in rings]
        for a, b in zip(rows, rows[1:]):
            for k in range(SIDES):
                n = (k + 1) % SIDES
                self.face([a[k], a[n], b[n], b[k]], color)
        self.face(rows[0][::-1], color)
        self.face(rows[-1], end_color)

    def write(self, name):
        lines = ["# Made by make_files.py"]
        lines += ["v %.5f %.5f %.5f" % p for p in self.points]
        lines += ["vt %.4f 0.5" % ((c + 0.5) / len(COLORS)) for c in range(len(COLORS))]
        for corners, color in self.faces:
            lines.append("f " + " ".join(f"{c}/{color + 1}" for c in corners))
        (HERE / "model" / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def models():
    bar = Model()
    bar.box((-0.62, -0.04, -0.14), (0.62, 0.02, 0.14), DARK)
    bar.box((-0.6, 0.02, -0.12), (-0.2, 0.14, 0.12), RED)
    bar.box((0.2, 0.02, -0.12), (0.6, 0.14, 0.12), BLUE)
    bar.write("light_bar.obj")
    beacon = Model()
    beacon.box((-0.14, -0.09, -0.04), (0.14, 0.05, 0.04), STEEL)
    beacon.box((-0.12, -0.07, -0.06), (0.12, 0.03, -0.04), WHITE)
    beacon.write("beacon.obj")
    light = Model()
    light.tube((0, 0, 0), (0, 0, -1), (1, 0, 0), (0, -1, 0), [(-0.1, 0.016), (0.05, 0.016), (0.07, 0.026), (0.1, 0.026)], DARK, GLASS)
    light.write("flashlight.obj")
    lamp = Model()
    lamp.box((-0.2, -1.3, -0.2), (0.2, -1.2, 0.2), DARK)
    lamp.tube((0, -1.2, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0), [(0, 0.05), (2.2, 0.04)], STEEL, STEEL)
    lamp.box((-0.13, 1.0, -0.13), (0.13, 1.24, 0.13), GLASS)
    lamp.box((-0.18, 1.24, -0.18), (0.18, 1.3, 0.18), DARK)
    lamp.write("lamp.obj")
    logs = Model()
    for k in range(3):
        a = math.pi * k / 3
        along = (math.cos(a), 0, math.sin(a))
        across = (-math.sin(a), 0, math.cos(a))
        start = tuple(-0.42 * v for v in along)
        logs.tube((start[0], -0.08 + 0.05 * k, start[2]), along, across, (0, -1, 0), [(0, 0.07), (0.84, 0.07)], WOOD_DARK if k == 1 else WOOD, WOOD)
    logs.write("logs.obj")


def pictures():
    paint = Image.new("RGB", (len(COLORS) * 4, 4))
    for k, color in enumerate(COLORS):
        paint.paste(color, (k * 4, 0, k * 4 + 4, 4))
    paint.save(HERE / "texture" / "paint.png", optimize=True)


if __name__ == "__main__":
    for folder in ("model", "texture"):
        (HERE / folder).mkdir(exist_ok=True)
    models()
    pictures()
