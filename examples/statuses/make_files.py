"""Make the models and the pictures of the mod demo.statuses.

    python make_files.py

You do not need this file to use the mod: its results are in model/ and texture/. It needs Pillow. The script draws every file from numbers, so nothing
here comes from another author.

The space of an item: x to the right, y up, the front to -z, in meters.
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
COLORS = [(210, 214, 220), (70, 74, 82), (90, 200, 60), (220, 60, 50), (70, 130, 230), (240, 240, 230)]
GLASS, STEEL, GREEN, RED, BLUE, WHITE = range(6)
SIDES = 8


def syringe(name, liquid):
    """Four tubes on the z axis: the plunger, the glass, the liquid and the needle."""
    points, lines = [], []
    tubes = [(0.100, 0.088, 0.018, STEEL), (0.088, 0.040, 0.006, STEEL), (0.040, 0.014, 0.018, GLASS), (0.014, -0.050, 0.019, liquid),
             (-0.050, -0.060, 0.009, STEEL), (-0.060, -0.100, 0.0022, STEEL)]
    for back, front, radius, color in tubes:
        first = len(points) + 1
        for z in (back, front):
            points += [(radius * math.cos(2 * math.pi * k / SIDES), radius * math.sin(2 * math.pi * k / SIDES), z) for k in range(SIDES)]
        for k in range(SIDES):
            a, b = first + k, first + (k + 1) % SIDES
            lines.append((a, a + SIDES, b + SIDES, color))
            lines.append((a, b + SIDES, b, color))
        for k in range(1, SIDES - 1):
            lines.append((first, first + k, first + k + 1, color))
            lines.append((first + SIDES, first + SIDES + k + 1, first + SIDES + k, color))
    text = ["# Made by make_files.py"]
    text += ["v %.5f %.5f %.5f" % p for p in points]
    text += ["vt %.4f 0.5" % ((c + 0.5) / len(COLORS)) for c in range(len(COLORS))]
    text += ["f " + " ".join(f"{p}/{color + 1}" for p in (a, b, c)) for a, b, c, color in lines]
    (HERE / "model" / name).write_text("\n".join(text) + "\n", encoding="ascii", newline="\n")


def icon(name, draw):
    """A picture of 64 by 64 points with a clear background."""
    big = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    draw(ImageDraw.Draw(big))
    big.resize((64, 64), Image.LANCZOS).save(HERE / "texture" / name, optimize=True)


def drop(d):
    d.polygon([(128, 14), (196, 130), (60, 130)], fill=(110, 220, 70, 255))
    d.ellipse((50, 90, 206, 242), fill=(110, 220, 70, 255))
    d.ellipse((84, 136, 118, 176), fill=(20, 60, 10, 255))
    d.ellipse((138, 136, 172, 176), fill=(20, 60, 10, 255))
    d.rectangle((100, 196, 156, 208), fill=(20, 60, 10, 255))


def bolt(d):
    d.polygon([(150, 8), (52, 144), (118, 144), (98, 248), (206, 104), (138, 104)], fill=(250, 200, 50, 255))


def moon(d):
    d.ellipse((30, 30, 226, 226), fill=(150, 170, 220, 255))
    d.ellipse((84, 8, 256, 180), fill=(0, 0, 0, 0))


def aim(d):
    d.ellipse((34, 34, 222, 222), outline=(235, 70, 60, 255), width=22)
    for box in ((117, 6, 139, 86), (117, 170, 139, 250), (6, 117, 86, 139), (170, 117, 250, 139)):
        d.rectangle(box, fill=(235, 70, 60, 255))


syringe("syringe.obj", GREEN)
syringe("syringe_red.obj", RED)
syringe("syringe_blue.obj", BLUE)
syringe("syringe_white.obj", WHITE)
icon("poison.png", drop)
icon("adrenaline.png", bolt)
icon("tired.png", moon)
icon("marked.png", aim)
paint = Image.new("RGB", (len(COLORS) * 8, 8))
for c, color in enumerate(COLORS):
    paint.paste(color, (c * 8, 0, c * 8 + 8, 8))
paint.save(HERE / "texture" / "syringes.png", optimize=True)
