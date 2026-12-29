"""Make the pictures of the demo teams. Run it with: python -P examples/teams/make_files.py"""
import math
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent


def icon(name, draw):
    """A picture of 64 by 64 points with a clear background."""
    big = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    draw(ImageDraw.Draw(big))
    big.resize((64, 64), Image.LANCZOS).save(HERE / "texture" / name, optimize=True)


def star(d):
    points = []
    for k in range(10):
        size = 122 if k % 2 == 0 else 50
        angle = math.pi * k / 5
        points.append((128 + size * math.sin(angle), 136 - size * math.cos(angle)))
    d.polygon(points, fill=(245, 205, 60, 255))


def taxi(d):
    d.rectangle((16, 40, 240, 216), fill=(20, 20, 20, 255))
    for row in range(4):
        for column in range(5):
            if (row + column) % 2 == 0:
                d.rectangle((16 + column * 45, 40 + row * 44, 16 + column * 45 + 44, 40 + row * 44 + 43), fill=(245, 200, 30, 255))


icon("police.png", star)
icon("taxi.png", taxi)
