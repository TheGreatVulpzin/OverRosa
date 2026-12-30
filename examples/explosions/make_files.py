"""Make the model and the pictures of the mod demo.explosions.

    python make_files.py

You do not need this file to use the mod: its results are in model/ and texture/. It needs Pillow and numpy. The script draws every file from numbers,
so nothing here comes from another author.

The pictures fire.png and smoke.png have many frames in rows, from the top left. Each frame is a look through a ball of noise that grows, gets cold
and breaks up. A real tool such as Blender or EmberGen makes better ones, and the keys of the mod stay the same.
"""
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
SIDE = 128
STEPS = 40
LATTICE = 32


def noise_field(seed):
    return np.random.default_rng(seed).random((LATTICE, LATTICE, LATTICE), dtype=np.float32)


def noise(field, x, y, z):
    """Smooth noise at many points. The field repeats."""
    out = np.zeros_like(x)
    cells, parts = [], []
    for v in (x, y, z):
        low = np.floor(v)
        f = v - low
        cells.append((low.astype(np.int32) % LATTICE, (low.astype(np.int32) + 1) % LATTICE))
        parts.append((1 - f * f * (3 - 2 * f), f * f * (3 - 2 * f)))
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                out += field[cells[0][i], cells[1][j], cells[2][k]] * parts[0][i] * parts[1][j] * parts[2][k]
    return out


def cloud(field, x, y, z):
    total, high, scale = np.zeros_like(x), 0.5, 3.0
    for _ in range(4):
        total += high * noise(field, x * scale + 7, y * scale + 3, z * scale + 11)
        high *= 0.5
        scale *= 2.1
    return total / 0.9375


def heat_color(heat):
    """From dark red over orange and yellow to white."""
    stops = [0.0, 0.25, 0.5, 0.75, 1.0]
    table = [(0.0, 0.5, 1.0, 1.0, 1.0), (0.0, 0.08, 0.36, 0.72, 0.97), (0.0, 0.01, 0.05, 0.22, 0.8)]
    return np.stack([np.interp(heat, stops, row) for row in table], axis=-1)


def frame(field, t, fire):
    """One frame. "t" goes from 0 to 1. Return the colors and the alpha."""
    line = np.linspace(-1, 1, SIDE, dtype=np.float32)
    deep = np.linspace(-0.95, 0.95, STEPS, dtype=np.float32)
    y, x, z = np.meshgrid(-line, line, deep, indexing="ij")
    grow = 0.4 + 0.42 * math.sqrt(t)
    lumps = cloud(field, x * 0.9 / (0.6 + grow), y * 0.9 / (0.6 + grow) - t * 0.5, z * 0.9 / (0.6 + grow) + t * 0.35)
    far = np.sqrt(x * x + y * y + z * z)
    body = (grow - far) / grow + (lumps - 0.5) * 2.2 - 1.1 * max(0.0, t - 0.35)
    # Nothing touches the border of the frame, so the next frame does not show.
    body = np.where(far > 0.93, 0.0, np.clip(body * 3.0, 0.0, 1.0))
    thick = body * (30.0 if fire else 14.0) * (2.0 / STEPS) * (1.0 - 0.8 * max(0.0, t - 0.4) / 0.6)
    through = np.exp(-np.cumsum(thick, axis=2))
    before = np.concatenate([np.ones_like(through[:, :, :1]), through[:, :, :-1]], axis=2)
    weight = before * (1.0 - np.exp(-thick))
    alpha = weight.sum(axis=2)
    # The light comes from the top left: a point under many others is dark.
    light = np.clip(0.62 + 0.4 * (y * 0.7 - x * 0.35 - z * 0.4) / grow + (lumps - 0.5) * 0.9, 0.2, 1.0)
    if fire:
        heat = np.clip(1.25 - 1.5 * t + (lumps - 0.45) * 2.4 - far * 0.35, 0.0, 1.0)
        smoke = light[..., None] * np.array([0.23, 0.2, 0.185])
        color = heat_color(heat) * 1.15 + smoke * (1.0 - heat[..., None])
    else:
        color = light[..., None] * np.array([0.92, 0.92, 0.92])
    total = (color * weight[..., None]).sum(axis=2) / np.maximum(alpha, 0.001)[..., None]
    mean = (total * alpha[..., None]).sum(axis=(0, 1)) / max(float(alpha.sum()), 0.001)
    # A clear pixel has the mean color, so the edge does not get dark when the picture is made smaller.
    total = np.where(alpha[..., None] < 0.02, mean, total)
    return np.clip(total, 0, 1), np.clip(alpha, 0, 1)


def sheet(name, columns, rows, seed, fire):
    out = np.zeros((rows * SIDE, columns * SIDE, 4), dtype=np.uint8)
    field = noise_field(seed)
    for n in range(columns * rows):
        color, alpha = frame(field, n / (columns * rows - 1), fire)
        top, left = n // columns * SIDE, n % columns * SIDE
        out[top:top + SIDE, left:left + SIDE, :3] = (color * 255).astype(np.uint8)
        out[top:top + SIDE, left:left + SIDE, 3] = (alpha * 255).astype(np.uint8)
    Image.fromarray(out).save(HERE / "texture" / name)


def star():
    """The flash of a comic: a star with long and short points, and a line around it."""
    big = 1024
    image = Image.new("RGBA", (big, big), (30, 16, 12, 0))
    draw = ImageDraw.Draw(image)
    rng = np.random.default_rng(5)
    reach = [(0.97 if k % 2 == 0 else 0.56) * rng.uniform(0.86, 1.0) for k in range(24)]

    def layer(size, color):
        points = []
        for k, far in enumerate(reach):
            angle = math.tau * k / len(reach)
            points.append((big / 2 + math.cos(angle) * far * size * big / 2, big / 2 + math.sin(angle) * far * size * big / 2))
        draw.polygon(points, fill=color)

    layer(1.0, (30, 16, 12, 255))
    layer(0.9, (255, 106, 26, 255))
    layer(0.68, (255, 206, 46, 255))
    layer(0.42, (255, 255, 240, 255))
    image.resize((256, 256), Image.LANCZOS).save(HERE / "texture" / "star.png")


def glow():
    """A soft round light."""
    line = np.linspace(-1, 1, 64)
    far = np.minimum(1.0, np.sqrt(line[:, None] ** 2 + line[None, :] ** 2))
    out = np.full((64, 64, 4), 255, dtype=np.uint8)
    out[..., 3] = (255 * (1.0 - far) ** 1.8).astype(np.uint8)
    Image.fromarray(out).save(HERE / "texture" / "glow.png")


def puff():
    """A round ball: the faces of a cube, cut in small squares and pushed out."""
    cuts, points, faces, known = 8, [], [], {}

    def point(p):
        """The number of a point. Two squares that touch share it, so the light goes over the edge with no line."""
        length = math.sqrt(sum(v * v for v in p))
        key = tuple(round(v / length, 5) + 0.0 for v in p)
        if key not in known:
            points.append(key)
            known[key] = len(points)
        return known[key]

    for axis in range(3):
        for sign in (-1, 1):
            grid = []
            for i in range(cuts + 1):
                for j in range(cuts + 1):
                    p = [0.0, 0.0, 0.0]
                    p[axis] = sign
                    p[(axis + 1) % 3] = math.tan((i / cuts * 2 - 1) * math.pi / 4)
                    p[(axis + 2) % 3] = math.tan((j / cuts * 2 - 1) * math.pi / 4)
                    grid.append(point(p))
            for i in range(cuts):
                for j in range(cuts):
                    at = i * (cuts + 1) + j
                    a, b, c, d = grid[at], grid[at + cuts + 1], grid[at + cuts + 2], grid[at + 1]
                    faces.append((a, b, c, d) if sign > 0 else (a, d, c, b))
    lines = ["# Made by make_files.py", "vt 0.5 0.5"]
    lines += ["v %.5f %.5f %.5f" % tuple(v * 0.5 for v in p) for p in points]
    for a, b, c, d in faces:
        lines += [f"f {a}/1 {b}/1 {c}/1", f"f {a}/1 {c}/1 {d}/1"]
    (HERE / "model" / "puff.obj").write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def barrel():
    """A fuel barrel with 12 sides. The picture has three parts: the paint, the band and the rust of the lid."""
    sides, colors = 12, [(178, 38, 28), (232, 196, 60), (92, 60, 48), (120, 26, 20)]
    image = Image.new("RGB", (32, 8))
    ImageDraw.Draw(image)
    for k, color in enumerate(colors):
        image.paste(color, (k * 8, 0, k * 8 + 8, 8))
    image.save(HERE / "texture" / "barrel.png")
    rings = [(0.27, -0.45, 0), (0.27, -0.17, 3), (0.295, -0.17, 0), (0.295, -0.13, 0), (0.27, -0.13, 1), (0.27, 0.13, 3), (0.295, 0.13, 0), (0.295, 0.17, 0), (0.27, 0.17, 0),
             (0.27, 0.45, 0)]
    lines = ["# Made by make_files.py"] + ["vt %.4f 0.5" % ((k + 0.5) / 4) for k in range(4)]
    for radius, height, _ in rings:
        for k in range(sides):
            angle = math.tau * k / sides
            lines.append("v %.5f %.5f %.5f" % (math.cos(angle) * radius, height, math.sin(angle) * radius))
    lines += ["v 0 -0.45 0", "v 0 0.45 0"]
    low, high = len(rings) * sides + 1, len(rings) * sides + 2
    for r, (_, _, color) in enumerate(rings[:-1]):
        for k in range(sides):
            a, b = r * sides + k + 1, r * sides + (k + 1) % sides + 1
            c, d, t = b + sides, a + sides, color + 1
            lines += [f"f {a}/{t} {d}/{t} {c}/{t}", f"f {a}/{t} {c}/{t} {b}/{t}"]
    top = (len(rings) - 1) * sides
    for k in range(sides):
        a, b = k + 1, (k + 1) % sides + 1
        lines += [f"f {a}/3 {b}/3 {low}/3", f"f {top + b}/3 {top + a}/3 {high}/3"]
    (HERE / "model" / "barrel.obj").write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    puff()
    barrel()
    star()
    glow()
    sheet("fire.png", 8, 4, 3, True)
    sheet("smoke.png", 4, 4, 9, False)
