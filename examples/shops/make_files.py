"""Make the models, the picture and the sound of the mod demo.shops.

    python make_files.py

You do not need this file to use the mod: its results are in model/, texture/ and sound/. It needs Pillow. The script draws every file from numbers, so nothing
here comes from another author.

The space of a thing: x to the right, y up, the front to -z, in meters. The center is at zero.
"""
import math
import struct
import wave
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
COLORS = [(150, 104, 62), (104, 70, 42), (196, 48, 44), (232, 226, 214), (60, 40, 26), (190, 194, 200), (222, 178, 108), (92, 160, 70)]
WOOD, WOOD_DARK, RED, WHITE, INSIDE, TIN, BREAD, GREEN = range(8)


class Model:
    def __init__(self):
        self.points, self.faces = [], []

    def box(self, low, high, color):
        (x0, y0, z0), (x1, y1, z1) = low, high
        sides = [
            [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
            [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
            [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
            [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
            [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
        ]
        for corners in sides:
            first = len(self.points) + 1
            self.points += corners
            self.faces += [((first, first + 1, first + 2), color), ((first, first + 2, first + 3), color)]

    def write(self, name):
        lines = ["# Made by make_files.py"]
        lines += ["v %.5f %.5f %.5f" % p for p in self.points]
        lines += ["vt %.4f 0.5" % ((c + 0.5) / len(COLORS)) for c in range(len(COLORS))]
        for corners, color in self.faces:
            lines.append("f " + " ".join(f"{c}/{color + 1}" for c in corners))
        (HERE / "model" / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def kiosk():
    """The open side is at +z, because the kit puts the front of a prop away from the player."""
    m = Model()
    m.box((-1.0, -1.2, 0.5), (1.0, -0.2, 0.6), WOOD)
    m.box((-1.0, -1.2, -0.6), (1.0, 1.0, -0.5), WOOD)
    for x in (-1.0, 0.9):
        m.box((x, -1.2, -0.5), (x + 0.1, 1.0, 0.5), WOOD_DARK)
    m.box((-0.9, -0.3, -0.5), (0.9, -0.2, 0.5), WOOD_DARK)
    m.box((-1.0, 1.0, -0.6), (1.0, 1.2, 0.6), WOOD_DARK)
    for k in range(8):
        m.box((-1.0 + k * 0.25, 0.85, 0.5), (-0.75 + k * 0.25, 1.0, 0.6), RED if k % 2 else WHITE)
    for k in range(6):
        m.box((-0.75 + k * 0.28, 0.2, -0.45), (-0.66 + k * 0.28, 0.36, -0.36), (RED, TIN, GREEN)[k % 3])
    m.box((-0.85, 0.15, -0.5), (0.85, 0.2, -0.3), WOOD_DARK)
    m.write("kiosk.obj")


def goods():
    m = Model()
    m.box((-0.03, -0.05, -0.03), (0.03, 0.05, 0.03), RED)
    m.box((-0.025, 0.05, -0.025), (0.025, 0.06, 0.025), TIN)
    m.box((-0.025, -0.06, -0.025), (0.025, -0.05, 0.025), TIN)
    m.write("soda.obj")
    m = Model()
    m.box((-0.07, -0.03, -0.05), (0.07, -0.01, 0.05), BREAD)
    m.box((-0.075, -0.01, -0.055), (0.075, 0.0, 0.055), GREEN)
    m.box((-0.065, 0.0, -0.045), (0.065, 0.01, 0.045), RED)
    m.box((-0.07, 0.01, -0.05), (0.07, 0.03, 0.05), BREAD)
    m.write("sandwich.obj")


def picture():
    image = Image.new("RGB", (len(COLORS) * 8, 8))
    for k, color in enumerate(COLORS):
        image.paste(color, (k * 8, 0, k * 8 + 8, 8))
    image.save(HERE / "texture" / "shops.png")


def sound():
    """Two short bells, as a cash register."""
    rate = 22050
    frames = b""
    for k in range(int(rate * 0.45)):
        t = k / rate
        value = math.sin(2 * math.pi * 2093 * t) * math.exp(-14 * t)
        if t > 0.09:
            value += math.sin(2 * math.pi * 2637 * t) * math.exp(-10 * (t - 0.09))
        frames += struct.pack("<h", int(value * 9000))
    with wave.open(str(HERE / "sound" / "register.wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(frames)


if __name__ == "__main__":
    for folder in ("model", "texture", "sound"):
        (HERE / folder).mkdir(exist_ok=True)
    kiosk()
    goods()
    picture()
    sound()
