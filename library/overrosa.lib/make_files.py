"""Make the shapes of the library from numbers: python -I library/overrosa.lib/make_files.py

Each shape is an .obj file in model/, with its middle at 0 and a largest side of 1. It has flat faces and no picture, so the key "color" of an
effect gives it its color. The numbers of each shape are fixed, so the same file comes out each time.
"""
import itertools
import math
import pathlib
import random

MODELS = pathlib.Path(__file__).resolve().parent / "model"


def length(v):
    return math.sqrt(sum(x * x for x in v))


def hull(points):
    """The outer triangles of a few points, with the front to the outside."""
    faces = []
    for a, b, c in itertools.combinations(range(len(points)), 3):
        u = [points[b][i] - points[a][i] for i in range(3)]
        v = [points[c][i] - points[a][i] for i in range(3)]
        n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        sides = [sum(n[i] * (q[i] - points[a][i]) for i in range(3)) for k, q in enumerate(points) if k not in (a, b, c)]
        if all(x < 0 for x in sides):
            faces.append((a, b, c))
        elif all(x > 0 for x in sides):
            faces.append((a, c, b))
    return faces


def save(name, points, faces):
    low, high = [min(p[i] for p in points) for i in range(3)], [max(p[i] for p in points) for i in range(3)]
    side = max(high[i] - low[i] for i in range(3))
    lines = ["vt 0.5 0.5"]
    lines += ["v " + " ".join("%.4f" % ((p[i] - (low[i] + high[i]) / 2) / side + 0.0) for i in range(3)) for p in points]
    lines += ["f " + " ".join(f"{k + 1}/1" for k in face) for face in faces]
    (MODELS / (name + ".obj")).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    print(f"{name}: {len(faces)} faces")


def lump(name, seed, count, stretch, rough):
    """An uneven lump. The points keep a distance, so the faces have different sizes and none is a needle."""
    chance, points = random.Random(seed), []
    while len(points) < count:
        way = [chance.gauss(0, 1) for _ in range(3)]
        far = length(way)
        way = [x / far for x in way]
        if all(math.dist(way, other) > 2.1 / math.sqrt(count) for other, _ in points):
            points.append((way, chance.uniform(1 - rough, 1)))
    points = [[way[i] * far * stretch[i] for i in range(3)] for way, far in points]
    faces = hull(points)
    used = sorted({k for face in faces for k in face})
    place = {k: i for i, k in enumerate(used)}
    save(name, [points[k] for k in used], [tuple(place[k] for k in face) for face in faces])


def icosahedron():
    wide = (1 + 5 ** 0.5) / 2
    first = [[a, b * wide, 0] for a in (-1, 1) for b in (-1, 1)]
    points = first + [[0, p[0], p[1]] for p in first] + [[p[1], 0, p[0]] for p in first]
    return points, hull(points)


def ball(name):
    save(name, *icosahedron())


def split_faces(points, large):
    """Cut each face in four. The new points go at the end of "points"."""
    middles, faces = {}, []

    def middle(a, b):
        key = (min(a, b), max(a, b))
        if key not in middles:
            middles[key] = len(points)
            points.append([(points[a][i] + points[b][i]) / 2 for i in range(3)])
        return middles[key]

    for a, b, c in large:
        d, e, f = middle(a, b), middle(b, c), middle(c, a)
        faces += [(a, d, f), (b, e, d), (c, f, e), (d, e, f)]
    return faces


def sphere(name, cuts, height=1):
    """"height" below 1 makes it flat, as a cloud that lies on the air."""
    points, faces = icosahedron()
    for _ in range(cuts):
        faces = split_faces(points, faces)
    round_points = [[x / length(point) for x in point] for point in points]
    save(name, [[x, y * height, z] for x, y, z in round_points], faces)


def puff(name, seed, lobes):
    """A cloud with a few round lobes and 80 small faces, so it does not look like a rock."""
    chance = random.Random(seed)
    points, large = icosahedron()
    faces = split_faces(points, large)
    bumps = []
    for _ in range(lobes):
        way = [chance.gauss(0, 1) for _ in range(3)]
        far = length(way)
        bumps.append(([x / far * chance.uniform(0.35, 0.6) for x in way], chance.uniform(0.42, 0.6)))
    out = []
    for point in points:
        far = length(point)
        way = [x / far for x in point]
        reach = 0.55
        for place, radius in bumps:
            along = sum(way[i] * place[i] for i in range(3))
            inside = radius * radius - (sum(x * x for x in place) - along * along)
            if inside > 0:
                reach = max(reach, along + math.sqrt(inside))
        out.append([x * reach for x in way])
    save(name, out, faces)


def spike(name, sides, wide):
    """A splinter. Its long end is the front (-z), so facing=velocity points it along its way."""
    points = [[0, 0, -1], [0, 0, 0.35]]
    for k in range(sides):
        reach = wide * (1 if k % 2 else 0.7)
        points.append([math.cos(math.tau * k / sides) * reach, math.sin(math.tau * k / sides) * reach, 0])
    save(name, points, hull(points))


def bolt(name, seed, steps):
    """A flash of electricity: a line with sharp corners, thick at one end. A cut through it is a triangle."""
    chance, points, faces = random.Random(seed), [], []
    x = y = 0
    for i in range(steps):
        thick = 0.05 * (1 - i / steps)
        points += [[x + math.cos(math.tau * k / 3) * thick, y + math.sin(math.tau * k / 3) * thick, -i / steps] for k in range(3)]
        x, y = x + chance.uniform(0.07, 0.15) * (1 if i % 2 else -1), y + chance.uniform(-0.12, 0.12)
    points.append([x, y, -1])
    for i in range(steps - 1):
        here, there = i * 3, i * 3 + 3
        for k in range(3):
            up = (k + 1) % 3
            faces += [(here + k, there + k, there + up), (here + k, there + up, here + up)]
    last = (steps - 1) * 3
    faces += [(last + k, len(points) - 1, last + (k + 1) % 3) for k in range(3)] + [(0, 1, 2)]
    save(name, points, faces)


def flat(name, points, faces):
    """A shape on the ground. Its front is the top."""
    out = []
    for a, b, c in faces:
        up = (points[b][1] - points[a][1]) * (points[c][0] - points[a][0]) - (points[b][0] - points[a][0]) * (points[c][1] - points[a][1])
        out.append((a, b, c) if up > 0 else (a, c, b))
    save(name, [[x, 0, z] for x, z in points], out)


def around(turn, reach):
    return [math.cos(turn) * reach, math.sin(turn) * reach]


def splat(name, seed, count):
    """A stain with an uneven edge."""
    chance = random.Random(seed)
    points = [[0, 0]] + [around(math.tau * (i + 0.6 * chance.random()) / count, 1 - 0.38 * chance.random()) for i in range(count)]
    flat(name, points, [(0, 1 + i, 1 + (i + 1) % count) for i in range(count)])


def streaks(name, seed, count):
    """Lines that go out from the middle and end in a point, with short and long ones."""
    chance, points, faces = random.Random(seed), [], []
    for i in range(count):
        turn, half, k = math.tau * (i + 0.8 * chance.random()) / count, 0.018 + 0.05 * chance.random(), len(points)
        points += [around(turn, 0.24), around(turn + half, 0.48), around(turn, 1 - 0.45 * chance.random()), around(turn - half, 0.48)]
        faces += [(k, k + 1, k + 2), (k, k + 2, k + 3)]
    flat(name, points, faces)


def ring(name, sides, wide):
    """A ring that lies flat. A cut through it is a rhombus."""
    points, faces = [], []
    for i in range(sides):
        for out, up in ((wide, 0), (0, wide / 2), (-wide, 0), (0, -wide / 2)):
            x, z = around(math.tau * i / sides, 1 - wide + out)
            points.append([x, up, z])
    for i in range(sides):
        here, there = i * 4, (i + 1) % sides * 4
        for k in range(4):
            up = (k + 1) % 4
            faces += [(here + k, there + up, there + k), (here + k, here + up, there + up)]
    save(name, points, faces)


def main():
    MODELS.mkdir(exist_ok=True)
    ball("ball")
    lump("chunk", 3, 14, (1, 0.8, 0.9), 0.22)
    lump("chunk_2", 8, 10, (1, 0.62, 0.75), 0.2)
    lump("chunk_3", 21, 18, (0.9, 1, 0.85), 0.28)
    puff("puff", 4, 7)
    puff("puff_2", 9, 5)
    puff("puff_3", 14, 9)
    lump("slab", 5, 12, (1, 0.34, 0.8), 0.15)
    spike("spike", 5, 0.16)
    sphere("sphere", 2)
    sphere("oval", 2, 0.62)
    bolt("bolt", 7, 7)
    bolt("bolt_2", 12, 6)
    lump("shard", 17, 7, (1, 0.14, 0.62), 0.45)
    ring("ring", 20, 0.1)
    splat("splat", 4, 26)
    streaks("streaks", 6, 22)


main()
