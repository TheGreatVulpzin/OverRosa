"""The spring lab: a desktop tool to tune the spring bones, the colliders and the skin weights of a model (slice S5c).

Usage:
  python -P tools/spring_lab/lab.py FOLDER                         open the tool (FOLDER holds model/*.csm)
  python -P tools/spring_lab/lab.py FOLDER --shot out.png --motion "run forward" --time 2.0   draw one picture and stop (no window)

Build the library once with tools/spring_lab/build.cmd. The tool runs the spring step of the game itself (src/common/skin_spring.c), with a
canned motion of the body, so what you see is what the game does. It draws the colliders (spheres) and the chains over the model, and marks a
segment red when it is inside a collider that its chain should hit. Changes show at once. "Save" writes the chains, the colliders and the
weights to every part, after the checker of the game accepted each file. The first save makes a copy NAME.csm.bak of each part.
It needs numpy, Pillow and tkinter. Joint names are optional: put one name for each joint, a line each, in FOLDER/joint_names.txt.
"""
import argparse
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lab_model as lm  # noqa: E402
import lab_sim as ls  # noqa: E402

PALETTE = [(230, 90, 60), (70, 130, 240), (60, 190, 110), (230, 190, 50), (190, 90, 220), (60, 200, 210), (240, 140, 180), (150, 150, 255)]
BODY = (150, 150, 150)
IMAGE = 560


class View:
    def __init__(self):
        self.az, self.el, self.zoom, self.center = 90.0, 0.0, 330.0, np.array([0.0, 0.0, 0.0])
        self.pan = np.zeros(2)

    def matrix(self):
        a, e = math.radians(self.az), math.radians(self.el)
        ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
        rx = np.array([[1, 0, 0], [0, math.cos(e), -math.sin(e)], [0, math.sin(e), math.cos(e)]])
        return rx @ ry

    def project(self, p):
        """Screen x, y and depth of points (n, 3)."""
        q = (np.asarray(p) - self.center - getattr(self, "follow", 0.0)) @ self.matrix().T
        x = IMAGE / 2 + self.pan[0] + q[:, 0] * self.zoom
        y = IMAGE / 2 + self.pan[1] - q[:, 1] * self.zoom
        return x, y, q[:, 2]


class Lab:
    def __init__(self, folder):
        self.lib = ls.load_library()
        self.model = lm.Model(folder)
        self.verts = np.concatenate([p.verts for p in self.model.parts])
        self.view = View()
        self.t = 0.0
        self.selected_chain = None
        self.selected_collider = None
        self.selected_joint = 0
        self.show_weight = False
        self.undo = []
        self.draw_mode = "points"
        self.motion, self.speed, self.forward, self.use_floor = "run forward", 6.0, 1.0, True
        self.sim = None
        self.worst = {}
        lo, hi = self.verts.min(axis=0), self.verts.max(axis=0)
        self.view.center = (lo + hi) / 2
        self.view.zoom = IMAGE * 0.8 / max(hi[1] - lo[1], 0.1)
        self.floor_height = float(lo[1])
        self.rebuild()

    # ---- the simulation ----
    def join_arrays(self):
        self.joint = np.concatenate([p.joint for p in self.model.parts])
        self.weight = np.concatenate([p.weight for p in self.model.parts])

    def store_arrays(self):
        at = 0
        for p in self.model.parts:
            n = len(p.verts)
            p.joint, p.weight = self.joint[at:at + n].copy(), self.weight[at:at + n].copy()
            at += n

    def rebuild(self):
        """A new simulation with the chains of the model as they are now. The skin of the first part is enough, the step reads only SKEL and SPRG."""
        if self.sim:
            self.sim.close()
        self.join_arrays()
        data = self.model.parts[0].to_bytes(self.model.spring_bytes(), self.model.limit_bytes())
        why = ls.check_bytes(self.lib, data)
        self.error = why
        if why:
            data = self.model.parts[0].to_bytes(None)
        self.sim = ls.Sim(self.lib, data)
        self.rig = ls.Rig(self.sim.parent, self.model.bone, self.sim.rest)
        self.rest_world = self.sim.rest
        self.find_rest_touch()
        self.reset()

    def find_rest_touch(self):
        """The (chain, segment, collider) triples that touch at rest (hair in the head, a tail in the hips). The game leaves them alone, so the check does too."""
        self.rest_touch = set()
        for i, c in enumerate(self.model.chains):
            for s, (a, b) in enumerate(zip(c["joints"][:-1], c["joints"][1:])):
                p, d = self.rest_world[a], self.rest_world[b] - self.rest_world[a]
                for k, cl in enumerate(self.model.colliders):
                    center = self.rest_world[cl["joint"]] + np.array(cl["offset"])
                    t = np.clip(np.dot(center - p, d) / max(np.dot(d, d), 1e-12), 0, 1)
                    if np.linalg.norm(p + d * t - center) < cl["radius"] + 0.015:
                        self.rest_touch.add((i, s, k))

    def reset(self):
        self.t = 0.0
        self.sim.reset()
        self.worst = {}
        self.out = None
        self.advance(0.0)

    def advance(self, seconds):
        steps = max(1, int(round(seconds * 60))) if seconds > 0 else 1
        self.sim.floor(self.floor_height if self.use_floor else None)
        for _ in range(steps):
            pos, yaw, phase, amount = ls.motion_state(self.motion, self.t, self.speed, self.forward)
            self.out = self.sim.step(self.rig.pose(pos, yaw, phase, amount)).astype(np.float64)
            self.t += 1.0 / 60.0 if seconds > 0 else 0.0
            self.measure()

    def joint_places(self):
        R = self.out[:, :9].reshape(-1, 3, 3)
        return np.einsum("jik,jk->ji", R, self.rest_world) + self.out[:, 9:]

    def collider_centers(self):
        R = self.out[:, :9].reshape(-1, 3, 3)
        out = []
        for c in self.model.colliders:
            j = c["joint"]
            out.append(R[j] @ (self.rest_world[j] + np.array(c["offset"])) + self.out[j, 9:])
        return np.array(out).reshape(-1, 3)

    def segment_depths(self):
        """For each chain, for each segment: how deep it is inside the colliders that the chain hits (0 when it is out)."""
        places = self.joint_places()
        centers = self.collider_centers()
        depths = []
        for i, c in enumerate(self.model.chains):
            row = []
            for s, (a, b) in enumerate(zip(c["joints"][:-1], c["joints"][1:])):
                p, q = places[a], places[b]
                d = q - p
                deep = 0.0
                for k, cl in enumerate(self.model.colliders):
                    if not (c["mask"] >> k) & 1 or (i, s, k) in self.rest_touch:
                        continue
                    t = np.clip(np.dot(centers[k] - p, d) / max(np.dot(d, d), 1e-12), 0, 1)
                    gap = np.linalg.norm(p + d * t - centers[k]) - cl["radius"]
                    deep = max(deep, -gap)
                row.append(deep)
            depths.append(row)
        return depths

    def measure(self):
        for i, row in enumerate(self.segment_depths()):
            self.worst[i] = max(self.worst.get(i, 0.0), max(row, default=0.0))

    # ---- the picture ----
    def skinned(self):
        R = self.out[:, :9].reshape(-1, 3, 3)
        T = self.out[:, 9:]
        pos = np.zeros_like(self.verts)
        for k in range(4):
            j = self.joint[:, k]
            pos += self.weight[:, k:k + 1] * (np.einsum("nij,nj->ni", R[j], self.verts) + T[j])
        return pos

    def colors(self):
        n = len(self.verts)
        col = np.tile(np.array(BODY, np.uint8), (n, 1))
        top = self.joint[np.arange(n), self.weight.argmax(axis=1)]
        owner = {}
        for i, c in enumerate(self.model.chains):
            for j in c["joints"][1:]:
                owner[j] = i
        for j, i in owner.items():
            base = np.array(PALETTE[i % len(PALETTE)], np.float64)
            if self.selected_chain is not None and i != self.selected_chain:
                base = base * 0.55 + 70
            col[top == j] = base.astype(np.uint8)
        if self.show_weight:
            w = (self.weight * (self.joint == self.selected_joint)).sum(axis=1)
            col = np.stack([40 + 215 * w, 40 + 60 * (1 - w), 60 + 60 * (1 - w)], axis=1).astype(np.uint8)
        return col

    def follow(self):
        """The camera follows the body (the move of the hips), so the picture shows the hair behind a body that runs."""
        places = self.joint_places()
        return places[0] - self.rest_world[0]

    def render(self, boxes=None):
        v = self.view
        v.follow = self.follow()
        pos = self.skinned()
        x, y, z = v.project(pos)
        img = np.full((IMAGE, IMAGE, 3), 24, np.uint8)
        order = np.argsort(-z)
        col = self.colors()
        xi, yi = np.round(x[order]).astype(int), np.round(y[order]).astype(int)
        for dx in (0, 1):
            for dy in (0, 1):
                ok = (xi + dx >= 0) & (xi + dx < IMAGE) & (yi + dy >= 0) & (yi + dy < IMAGE)
                img[(yi + dy)[ok], (xi + dx)[ok]] = col[order][ok]
        im = Image.fromarray(img)
        draw = ImageDraw.Draw(im, "RGBA")
        if self.draw_mode != "points":
            self.draw_solid(draw, pos, x, y, z, col)
        centers = self.collider_centers()
        cx, cy, _ = v.project(centers) if len(centers) else (np.zeros(0), np.zeros(0), None)
        hit_all = set()
        if self.selected_chain is not None and self.selected_chain < len(self.model.chains):
            m = self.model.chains[self.selected_chain]["mask"]
            hit_all = {k for k in range(len(self.model.colliders)) if (m >> k) & 1}
        for k, c in enumerate(self.model.colliders):
            r = c["radius"] * v.zoom
            if self.selected_collider == k:
                outline, fill = (255, 255, 0, 255), (255, 255, 0, 70)
            elif k in hit_all:
                outline, fill = (80, 255, 120, 220), (80, 255, 120, 40)
            else:
                outline, fill = (120, 170, 255, 110), (120, 170, 255, 15)
            draw.ellipse([cx[k] - r, cy[k] - r, cx[k] + r, cy[k] + r], outline=outline, fill=fill)
        places = self.joint_places()
        px, py, _ = v.project(places)
        depths = self.segment_depths()
        for i, c in enumerate(self.model.chains):
            if self.selected_chain is not None and i != self.selected_chain and self.selected_chain >= 0:
                width, alpha = 1, 90
            else:
                width, alpha = 2, 255
            for s, (a, b) in enumerate(zip(c["joints"][:-1], c["joints"][1:])):
                bad = depths[i][s] > 0.003
                color = (255, 40, 40, 255) if bad else (255, 255, 255, alpha)
                draw.line([px[a], py[a], px[b], py[b]], fill=color, width=width + (2 if bad else 0))
        if self.sim and getattr(self, "show_bones", False):
            for j, p in enumerate(self.sim.parent):
                if p >= 0:
                    draw.line([px[p], py[p], px[j], py[j]], fill=(255, 255, 255, 60), width=1)
        sx, sy = px[self.selected_joint], py[self.selected_joint]
        draw.ellipse([sx - 5, sy - 5, sx + 5, sy + 5], outline=(255, 255, 0, 255), width=2)
        marks = getattr(self, "selection_marks", None)
        if marks is not None and len(marks):
            mx, my, _ = v.project(pos[marks])
            for a, b in zip(mx, my):
                draw.point([a, b], fill=(255, 255, 255, 255))
        if boxes:
            draw.rectangle(boxes, outline=(255, 200, 0, 255))
        return im

    def pick_joint(self, mx, my):
        px, py, _ = self.view.project(self.joint_places())
        d = (px - mx) ** 2 + (py - my) ** 2
        return int(d.argmin())

    def draw_solid(self, draw, pos, x, y, z, vcol):
        """Triangles from the back to the front, flat shaded. In the mode "textured" the color is the texture at the middle of the triangle."""
        at = 0
        tris, colors, depth = [], [], []
        light = np.array([0.3, 0.6, 0.75])
        for part in self.model.parts:
            t = part.tris.astype(np.int64) + at
            a, b, c = pos[t[:, 0]], pos[t[:, 1]], pos[t[:, 2]]
            normal = np.cross(b - a, c - a)
            normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
            facing = normal @ self.view.matrix().T[:, 2]
            shade = 0.45 + 0.55 * np.abs(normal @ light)
            if self.draw_mode == "textured" and part.texture is not None and part.uv is not None:
                uv = part.uv.mean(axis=1)
                h, w = part.texture.shape[:2]
                px = np.clip((uv[:, 0] % 1.0) * w, 0, w - 1).astype(int)
                py = np.clip((1.0 - (uv[:, 1] % 1.0)) * h, 0, h - 1).astype(int)
                base = part.texture[py, px].astype(np.float64)
            else:
                base = vcol[t[:, 0]].astype(np.float64)
            colors.append((base * shade[:, None]).astype(np.uint8))
            tris.append(t)
            depth.append((z[t[:, 0]] + z[t[:, 1]] + z[t[:, 2]]) / 3.0)
            at += len(part.verts)
        tris, colors, depth = np.concatenate(tris), np.concatenate(colors), np.concatenate(depth)
        for n in np.argsort(-depth):
            i, j, k = tris[n]
            draw.polygon([(x[i], y[i]), (x[j], y[j]), (x[k], y[k])], fill=tuple(int(v) for v in colors[n]) + (255,))

    def pick_collider(self, mx, my):
        centers = self.collider_centers()
        if not len(centers):
            return None
        cx, cy, _ = self.view.project(centers)
        return int(((cx - mx) ** 2 + (cy - my) ** 2).argmin())

    def move_collider(self, k, dx, dy):
        """Move collider k by a drag of (dx, dy) screen pixels. The move is in the plane of the picture, and it is turned back into the rest axes of the joint."""
        c = self.model.colliders[k]
        world = self.view.matrix().T @ np.array([dx / self.view.zoom, -dy / self.view.zoom, 0.0])
        R = self.out[c["joint"], :9].reshape(3, 3)
        c["offset"] = [float(v) for v in np.clip(np.array(c["offset"]) + R.T @ world, -4.0, 4.0)]
        self.model.dirty_spring = True

    def vertices_in(self, box):
        x, y, _ = self.view.project(self.skinned())
        x0, y0, x1, y1 = box
        return np.where((x >= min(x0, x1)) & (x <= max(x0, x1)) & (y >= min(y0, y1)) & (y <= max(y0, y1)))[0]

    # ---- the weights ----
    def push_undo(self):
        self.undo.append((self.joint.copy(), self.weight.copy()))
        del self.undo[:-30]

    def undo_weights(self):
        if self.undo:
            self.joint, self.weight = self.undo.pop()
            self.store_arrays()

    def assign(self, ids, joint, amount):
        """Move "amount" of the weight of each vertex to "joint" (1.0 gives it all)."""
        if not len(ids):
            return
        self.push_undo()
        for n in ids:
            w, j = self.weight[n] * (1.0 - amount), self.joint[n].copy()
            if joint in j[w > 0] or joint in j:
                k = list(j).index(joint)
            else:
                k = int(w.argmin())
                j[k], w[k] = joint, 0.0
            w[k] += amount
            if w.sum() <= 0:
                w[k] = 1.0
            self.weight[n], self.joint[n] = w / w.sum(), j
        self.store_arrays()
        self.model.dirty_skin = True

    # ---- save ----
    def save(self):
        self.store_arrays()
        self.model.save(lambda data: ls.check_bytes(self.lib, data))


def run_shot(args):
    lab = Lab(args.folder)
    lab.motion, lab.speed = args.motion, args.speed
    lab.view.az, lab.view.el = args.az, args.el
    lab.draw_mode = args.draw
    lab.reset()
    lab.advance(args.time)
    if args.chain is not None:
        lab.selected_chain = args.chain
    lab.render().save(args.shot)
    for i, w in sorted(lab.worst.items()):
        if w > 0.003:
            print(f"chain {i}: deepest segment inside a collider {w:.3f}")
    print("wrote", args.shot)


def main(argv):
    parser = argparse.ArgumentParser(description="Tune spring bones, colliders and weights.")
    parser.add_argument("folder")
    parser.add_argument("--shot")
    parser.add_argument("--motion", default="run forward", choices=ls.MOTIONS)
    parser.add_argument("--time", type=float, default=2.0)
    parser.add_argument("--speed", type=float, default=6.0)
    parser.add_argument("--az", type=float, default=90.0)
    parser.add_argument("--el", type=float, default=0.0)
    parser.add_argument("--chain", type=int)
    parser.add_argument("--draw", default="points", choices=["points", "solid", "textured"])
    args = parser.parse_args(argv)
    if args.shot:
        run_shot(args)
        return 0
    import lab_ui
    lab_ui.run(Lab(args.folder))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
