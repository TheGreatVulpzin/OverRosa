"""Pictures of a skeleton over a model, for tools/skin_verify.py (slice S5c). Plain PNG, no extra library."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_split as ms  # noqa: E402

BACKGROUND = (24, 24, 28)
MESH = (90, 96, 110)
FREE = (150, 150, 150)
CENTER = (255, 220, 60)
SIDE_A = (70, 220, 90)
SIDE_B = (255, 140, 40)
# The bones of the game: 0 hips, 1 chest, 2 head are the center. 3 to 5 and 9 to 11 are the side a, 6 to 8 and 12 to 14 the side b.
A_BONES = {3, 4, 5, 9, 10, 11}
B_BONES = {6, 7, 8, 12, 13, 14}


def bone_color(bone, no_bone):
    if bone == no_bone:
        return FREE
    if bone in A_BONES:
        return SIDE_A
    if bone in B_BONES:
        return SIDE_B
    return CENTER


class Canvas:
    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.pixels = [[BACKGROUND] * width for _ in range(height)]

    def dot(self, x, y, color, radius=0):
        for dy in range(-radius, radius + 1):
            for dx in range(-radius, radius + 1):
                if 0 <= y + dy < self.height and 0 <= x + dx < self.width:
                    self.pixels[y + dy][x + dx] = color

    def line(self, a, b, color, radius=0):
        steps = max(abs(b[0] - a[0]), abs(b[1] - a[1]), 1)
        for n in range(steps + 1):
            self.dot(a[0] + (b[0] - a[0]) * n // steps, a[1] + (b[1] - a[1]) * n // steps, color, radius)

    def save(self, path):
        rgba = bytearray()
        for row in self.pixels:
            for r, g, b in row:
                rgba += bytes((r, g, b, 255))
        Path(path).write_bytes(ms.png_encode(self.width, self.height, bytes(rgba)))


def draw_view(path, mesh, joints, bones, parents, no_bone, axes=(0, 1), size=800):
    """One picture. mesh: points (x, y, z). joints: positions. bones and parents: the bone number and the parent of each joint.
    axes: which two coordinates are the picture (0, 1) is the front (x right, y up) and (2, 1) is the side (z right, y up)."""
    points = [(p[axes[0]], p[axes[1]]) for p in mesh]
    low_x = min(p[0] for p in points)
    high_x = max(p[0] for p in points)
    low_y = min(p[1] for p in points)
    high_y = max(p[1] for p in points)
    scale = (size - 20) / max(high_y - low_y, high_x - low_x, 1e-9)
    canvas = Canvas(int((high_x - low_x) * scale) + 20, int((high_y - low_y) * scale) + 20)

    def at(p):
        return int((p[axes[0]] - low_x) * scale) + 10, canvas.height - 10 - int((p[axes[1]] - low_y) * scale)

    for p in mesh:
        x, y = at(p)
        canvas.dot(x, y, MESH)
    for k, parent in enumerate(parents):
        if parent >= 0:
            canvas.line(at(joints[parent]), at(joints[k]), bone_color(bones[k], no_bone) if bones[k] != no_bone else FREE)
    for k, joint in enumerate(joints):
        x, y = at(joint)
        canvas.dot(x, y, bone_color(bones[k], no_bone), 2 if bones[k] != no_bone else 1)
    canvas.save(path)
