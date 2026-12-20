"""RosaModelLab (RML), the spring lab: a desktop tool to tune the spring bones, the colliders and the skin weights of a model (slice S5c).

Usage:
  python -P tools/spring_lab/lab.py FOLDER                         open the tool (FOLDER holds model/*.csm)
  python -P tools/spring_lab/lab.py FOLDER --shot out.png --motion "run forward" --time 2.0   draw one picture and stop (no window)

Build the library once with tools/spring_lab/build.cmd. The tool runs the spring step of the game itself (src/common/skin_spring.c), with a
canned motion of the body, so what you see is what the game does. It draws the colliders (spheres) and the chains over the model, and marks a
segment red when it is inside a collider that its chain should hit. Changes show at once. "Save" writes the chains, the colliders and the
weights to every part, after the checker of the game accepted each file. The first save makes a copy NAME.csm.bak of each part.
The window needs numpy, Pillow, tkinter, moderngl and glfw (lab_view.py draws with OpenGL, lab_ui.py is the control panel). The --shot mode needs only numpy and Pillow. Joint names are optional: put one name for each joint, a line each, in FOLDER/joint_names.txt.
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


_FAST_INK = {}


def fast_ink():
    """True when the core of PIL takes the packed ink that draw_solid builds. The check runs one time. When it fails, draw_solid uses the public call."""
    if "ok" not in _FAST_INK:
        try:
            a = Image.new("RGB", (8, 8), (0, 0, 0))
            b = a.copy()
            tri = [1, 1, 6, 1, 3, 6]
            ImageDraw.Draw(a, "RGBA").polygon(tri, fill=(10, 200, 30, 255))
            packed = np.array([10 | (200 << 8) | (30 << 16) | (255 << 24)], np.uint32).view(np.int32)[0]
            ImageDraw.Draw(b).draw.draw_polygon(tri, int(packed), 1)
            _FAST_INK["ok"] = a.tobytes() == b.tobytes()
        except Exception:
            _FAST_INK["ok"] = False
    return _FAST_INK["ok"]


class View:
    def __init__(self):
        self.az, self.el, self.zoom, self.center = 90.0, 0.0, 330.0, np.array([0.0, 0.0, 0.0])
        self.pan = np.zeros(2)
        self.size = (IMAGE, IMAGE)

    def matrix(self):
        a, e = math.radians(self.az), math.radians(self.el)
        ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
        rx = np.array([[1, 0, 0], [0, math.cos(e), -math.sin(e)], [0, math.sin(e), math.cos(e)]])
        return rx @ ry

    def project(self, p):
        """Screen x, y and depth of points (n, 3)."""
        q = (np.asarray(p) - self.center - getattr(self, "follow", 0.0)) @ self.matrix().T
        x = self.size[0] / 2 + self.pan[0] + q[:, 0] * self.zoom
        y = self.size[1] / 2 + self.pan[1] - q[:, 1] * self.zoom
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
        # What the picture shows, and how opaque each part is (0 to 1). The picture window reads these.
        self.show_model, self.model_opacity = True, 1.0
        self.show_colliders, self.collider_opacity = True, 1.0
        self.show_chains, self.chain_opacity = True, 1.0
        self.show_bones, self.bones_opacity = False, 0.4
        self.show_joint = True
        # Freeze body: the pose of the body stops at the time when you turn it on, but the clock and the springs keep running.
        self.freeze_body, self.pose_t = False, None
        self.only_selected_chain, self.only_chain_colliders = False, False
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

    @staticmethod
    def segment_distances(places, centers, a, b):
        """Distance from each collider center (k, 3) to each segment a[i] to b[i] (matrix of s by k). One numpy pass, no Python loop."""
        p = places[a]
        d = places[b] - p
        rel = centers[None, :, :] - p[:, None, :]
        t = np.einsum("ski,si->sk", rel, d) / np.maximum(np.einsum("si,si->s", d, d), 1e-12)[:, None]
        t = np.clip(t, 0.0, 1.0)
        return np.linalg.norm(p[:, None, :] + d[:, None, :] * t[:, :, None] - centers[None, :, :], axis=2)

    def build_segments(self):
        """The segments of all chains as flat arrays, so the check of the hits is one numpy pass. Rebuilt with the simulation."""
        owner, first, second = [], [], []
        self.chain_rows = []
        for i, c in enumerate(self.model.chains):
            self.chain_rows.append(len(c["joints"]) - 1 if len(c["joints"]) > 1 else 0)
            for a, b in zip(c["joints"][:-1], c["joints"][1:]):
                owner.append(i)
                first.append(a)
                second.append(b)
        self.seg_owner = np.array(owner, np.int64)
        self.seg_a = np.array(first, np.int64)
        self.seg_b = np.array(second, np.int64)
        k = len(self.model.colliders)
        bits = np.arange(k, dtype=np.int64)
        masks = np.array([c["mask"] for c in self.model.chains], np.int64)
        self.seg_mask = ((masks[self.seg_owner][:, None] >> bits[None, :]) & 1).astype(bool) if len(owner) else np.zeros((0, k), bool)
        self.seg_radius = np.array([c["radius"] for c in self.model.colliders], np.float64)

    def apply_spring(self, chains, colliders):
        """Take the chains and the colliders that the control panel edited, and start a new simulation."""
        self.model.chains[:] = chains
        self.model.colliders[:] = colliders
        self.model.dirty_spring = True
        self.rebuild()

    def find_rest_touch(self):
        """The (chain, segment, collider) triples that touch at rest (hair in the head, a tail in the hips). The game leaves them alone, so the check does too."""
        self.build_segments()
        k = len(self.model.colliders)
        self.rest_touch = np.zeros((len(self.seg_a), k), bool)
        if len(self.seg_a) and k:
            centers = np.array([self.rest_world[c["joint"]] + np.array(c["offset"]) for c in self.model.colliders])
            self.rest_touch = self.segment_distances(self.rest_world, centers, self.seg_a, self.seg_b) < self.seg_radius[None, :] + 0.015
        self.seg_active = self.seg_mask & ~self.rest_touch

    def reset(self):
        self.t = 0.0
        self.pose_t = None
        self.sim.reset()
        self.worst = {}
        self.out = None
        self.out_prev = None
        self.advance(0.0)

    def advance(self, seconds):
        steps = max(1, int(round(seconds * 60))) if seconds > 0 else 1
        self.sim.floor(self.floor_height if self.use_floor else None)
        for _ in range(steps):
            if self.freeze_body:
                if self.pose_t is None:
                    self.pose_t = self.t
            else:
                self.pose_t = None
            pos, yaw, phase, amount = ls.motion_state(self.motion, self.t if self.pose_t is None else self.pose_t, self.speed, self.forward)
            self.out_prev = self.out if self.out is not None else None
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
        if not len(self.seg_a) or not len(self.seg_radius):
            flat = np.zeros(len(self.seg_a))
        else:
            gap = self.segment_distances(self.joint_places(), self.collider_centers(), self.seg_a, self.seg_b) - self.seg_radius[None, :]
            flat = np.maximum(np.where(self.seg_active, -gap, 0.0).max(axis=1), 0.0)
        out, at = [], 0
        for n in self.chain_rows:
            out.append(flat[at:at + n].tolist())
            at += n
        return out

    def measure(self):
        self.depths = self.segment_depths()
        for i, row in enumerate(self.depths):
            self.worst[i] = max(self.worst.get(i, 0.0), max(row, default=0.0))

    # ---- the picture ----
    def skinned(self):
        """The skinned vertices. The four weights blend the joint matrices of each vertex first, then one product moves the vertex."""
        R = self.out[:, :9].reshape(-1, 3, 3)
        affine = np.concatenate([R, self.out[:, 9:, None]], axis=2).reshape(-1, 12)
        m = np.einsum("nk,nkc->nc", self.weight, affine[self.joint]).reshape(-1, 3, 4)
        return np.einsum("nij,nj->ni", m[:, :, :3], self.verts) + m[:, :, 3]

    def colors(self):
        n = len(self.verts)
        top = self.joint[np.arange(n), self.weight.argmax(axis=1)]
        table = np.tile(np.array(BODY, np.uint8), (self.model.joints, 1))
        owner = {}
        for i, c in enumerate(self.model.chains):
            for j in c["joints"][1:]:
                owner[j] = i
        for j, i in owner.items():
            if not 0 <= j < len(table):
                continue
            base = np.array(PALETTE[i % len(PALETTE)], np.float64)
            if self.selected_chain is not None and i != self.selected_chain:
                base = base * 0.55 + 70
            table[j] = base.astype(np.uint8)
        col = table[top]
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
            self.draw_solid(im, draw, pos, x, y, z, col)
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
        depths = self.depths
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

    def draw_solid(self, im, draw, pos, x, y, z, vcol):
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
        xs, ys = x[tris], y[tris]
        order = np.argsort(-depth)
        # One conversion of the whole array is much cheaper than one per triangle.
        poly = np.stack([xs[order], ys[order]], axis=2).reshape(-1, 6).tolist()
        rgb = colors[order].astype(np.int64)
        if fast_ink():
            # The ink of PIL is a signed 32 bit number with the bytes r, g, b, a. Packing it here skips three Python calls for each triangle.
            packed = (rgb[:, 0] | (rgb[:, 1] << 8) | (rgb[:, 2] << 16) | (255 << 24)).astype(np.uint32).view(np.int32).tolist()
            # Every triangle is opaque, so the plain RGB drawing gives the same pixels as the blending one, and it is faster.
            core = ImageDraw.Draw(im).draw.draw_polygon
            for xy, k in zip(poly, packed):
                core(xy, k, 1)
            return
        fill = [tuple(f) + (255,) for f in rgb.tolist()]
        polygon = draw.polygon
        for xy, f in zip(poly, fill):
            polygon(xy, fill=f)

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
    parser.add_argument("folder", nargs="?", help="the model folder (model/*.csm). Without it the tool asks for a folder")
    parser.add_argument("--shot")
    parser.add_argument("--motion", default="run forward", choices=ls.MOTIONS)
    parser.add_argument("--time", type=float, default=2.0)
    parser.add_argument("--speed", type=float, default=6.0)
    parser.add_argument("--az", type=float, default=90.0)
    parser.add_argument("--el", type=float, default=0.0)
    parser.add_argument("--chain", type=int)
    parser.add_argument("--separate", action="store_true", help="two windows in two processes: the picture and the controls")
    parser.add_argument("--draw", default="points", choices=["points", "solid", "textured"])
    args = parser.parse_args(argv)
    if args.shot:
        if not args.folder:
            parser.error("--shot needs a folder")
        run_shot(args)
        return 0
    import lab_ui
    try:
        if args.folder:
            args.folder = str(lm.find_model_folder(args.folder))
        else:
            args.folder = lab_ui.choose_folder()
            if not args.folder:
                return 0
        lab_ui.remember(args.folder)
        (lab_ui.run if args.separate else lab_ui.run_embedded)(args.folder)
    except Exception as why:  # noqa: BLE001 - the tool has no console, so the window must say what failed
        from tkinter import messagebox
        import traceback
        traceback.print_exc()
        messagebox.showerror("RosaModelLab", f"The tool could not start:\n{why}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
