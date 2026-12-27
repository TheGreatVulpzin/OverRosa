"""Make the models, the pictures and the sound of the mod demo.attachments.

    python make_files.py

You do not need this file to use the mod: its results are in model/, texture/ and sound/. It needs Pillow. The script draws every file from
numbers, so nothing here comes from another author.

The space of a gun: x to the right, y up, the barrel to -z, in meters. A piece has the point that touches the gun at its center (a silencer: its
back end), so mount.<name> of the gun is the place where the two touch.
"""
import math
import random
import struct
import wave
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
DARK, GLASS = (0.25, 0.5), (0.75, 0.5)
SIDES = 8


class Model:
    def __init__(self):
        self.points, self.faces = [], []

    def face(self, corners, color):
        first = len(self.points) + 1
        self.points += corners
        for k in range(1, len(corners) - 1):
            self.faces.append(((first, first + k, first + k + 1), color))

    def ring(self, y, z, radius):
        turn = math.pi / SIDES
        return [(radius * math.cos(2 * math.pi * k / SIDES + turn), y + radius * math.sin(2 * math.pi * k / SIDES + turn), z) for k in range(SIDES)]

    def tube(self, y, rings, back, front):
        """A round body through (z, radius) rows, from the back to the front, with two flat ends."""
        rows = [self.ring(y, z, radius) for z, radius in rings]
        for a, b in zip(rows, rows[1:]):
            for k in range(SIDES):
                n = (k + 1) % SIDES
                self.face([a[k], a[n], b[n], b[k]][::-1], DARK)
        self.face(rows[0], back)
        self.face(rows[-1][::-1], front)

    def box(self, low, high):
        (x0, y0, z0), (x1, y1, z1) = low, high
        for corners in (
            [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
            [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
            [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
        ):
            self.face(corners, DARK)

    def write(self, name):
        lines = ["# Made by make_files.py"]
        lines += ["v %.5f %.5f %.5f" % p for p in self.points]
        lines += ["vt %.2f %.2f" % c for c in (DARK, GLASS)]
        for corners, color in self.faces:
            t = 1 if color == DARK else 2
            lines.append("f " + " ".join(f"{c}/{t}" for c in corners))
        (HERE / "model" / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def models():
    scope = Model()
    scope.box((-0.008, 0.0, -0.05), (0.008, 0.03, -0.03))
    scope.box((-0.008, 0.0, 0.03), (0.008, 0.03, 0.05))
    scope.tube(0.042, [(0.1, 0.022), (0.06, 0.022), (0.05, 0.015), (-0.05, 0.015), (-0.07, 0.027), (-0.12, 0.027)], GLASS, GLASS)
    scope.write("scope.obj")
    silencer = Model()
    silencer.tube(0.0, [(0.0, 0.014), (-0.005, 0.02), (-0.17, 0.02), (-0.175, 0.014)], DARK, DARK)
    silencer.write("silencer.obj")


def pictures():
    paint = Image.new("RGB", (16, 8), (44, 46, 52))
    paint.paste((90, 150, 190), (8, 0, 16, 8))
    paint.save(HERE / "texture" / "pieces.png", optimize=True)

    side = 512
    view = Image.new("RGBA", (side * 2, side * 2), (0, 0, 0, 255))
    draw = ImageDraw.Draw(view)
    middle, edge = side, 24
    draw.ellipse((edge, edge, side * 2 - edge, side * 2 - edge), fill=(0, 0, 0, 0))
    for box in ((edge, middle - 2, side * 2 - edge, middle + 1), (middle - 2, edge, middle + 1, side * 2 - edge)):
        draw.rectangle(box, fill=(0, 0, 0, 255))
    for box in ((edge, middle - 7, middle - 260, middle + 6), (middle + 260, middle - 7, side * 2 - edge, middle + 6),
                (middle - 7, middle + 260, middle + 6, side * 2 - edge)):
        draw.rectangle(box, fill=(0, 0, 0, 255))
    view.resize((side, side), Image.LANCZOS).save(HERE / "texture" / "scope_view.png", optimize=True)


def sound():
    """A short blow of air: noise that loses its high part and gets quiet."""
    rate, count = 22050, 5000
    noise, low, samples = random.Random(7), 0.0, []
    for k in range(count):
        t = k / rate
        low += (noise.uniform(-1, 1) - low) * (0.12 + 0.5 * math.exp(-t * 90))
        samples.append(low * math.exp(-t * 28) * min(1.0, k / 20))
    top = max(abs(s) for s in samples)
    with wave.open(str(HERE / "sound" / "quiet_shot.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(b"".join(struct.pack("<h", int(s / top * 15000)) for s in samples))


models()
pictures()
sound()
