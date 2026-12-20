"""The OpenGL window of the spring lab. It runs in its own process, so a slow control panel never slows the picture.

This process owns the simulation, the model and the camera. The control panel (lab_ui.py) is another process. They talk through a
multiprocessing pipe. The messages are tuples, the first item is the name:

  panel to viewer: set, reset, step, play, view, spring, assign, undo, clear_sel, save, quit
  viewer to panel: status, joint, collider, colliders, selected, saved, closed

The skinning runs on the GPU (matrix palette: the four joint matrices of a vertex are blended in the vertex shader, as in the game).
"""
import sys
import time
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lab as lab_main  # noqa: E402
import lab_history as lh  # noqa: E402

SKIN_VS = """
#version 330
uniform sampler2D u_bones;
uniform mat3 u_rot;
uniform vec3 u_origin;
uniform vec2 u_size;
uniform vec2 u_pan;
uniform float u_zoom;
uniform float u_point;
in vec3 in_pos;
in vec4 in_joints;
in vec4 in_weights;
in vec3 in_color;
in vec2 in_uv;
out vec3 v_world;
out vec3 v_color;
out vec2 v_uv;
void main() {
    vec4 p = vec4(in_pos, 1.0);
    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
    for (int k = 0; k < 4; k++) {
        int j = int(in_joints[k] + 0.5);
        float w = in_weights[k];
        r0 += w * texelFetch(u_bones, ivec2(0, j), 0);
        r1 += w * texelFetch(u_bones, ivec2(1, j), 0);
        r2 += w * texelFetch(u_bones, ivec2(2, j), 0);
    }
    vec3 wp = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
    vec3 q = u_rot * (wp - u_origin);
    gl_Position = vec4(2.0 * (u_pan.x + q.x * u_zoom) / u_size.x, 2.0 * (q.y * u_zoom - u_pan.y) / u_size.y, q.z / 100.0, 1.0);
    gl_PointSize = u_point;
    v_world = wp;
    v_color = in_color;
    v_uv = in_uv;
}
"""

SKIN_FS = """
#version 330
uniform sampler2D u_tex;
uniform int u_mode;
uniform vec3 u_flat;
uniform float u_alpha;
uniform int u_pass;
in vec3 v_world;
in vec3 v_color;
in vec2 v_uv;
out vec4 f_color;
void main() {
    vec3 base = u_mode == 3 ? u_flat : v_color;
    if (u_mode == 2) base = texture(u_tex, v_uv).rgb;
    if (u_mode == 1 || u_mode == 2) {
        vec3 n = normalize(cross(dFdx(v_world), dFdy(v_world)));
        base *= 0.45 + 0.55 * abs(dot(n, vec3(0.3, 0.6, 0.75)));
    }
    // u_pass 0: a plain color. 1 and 2: the two passes of the see-through model (weighted blended transparency):
    // the sum of the colors that are weighted by their alpha, and the product of (1 - alpha). The result does not depend on the draw order.
    if (u_pass == 1) f_color = vec4(base * u_alpha, u_alpha);
    else if (u_pass == 2) f_color = vec4(0.0, 0.0, 0.0, u_alpha);
    else f_color = vec4(base, u_alpha);
}
"""

LINE_VS = """
#version 330
uniform vec2 u_size;
in vec2 in_pos;
in vec4 in_color;
out vec4 v_color;
void main() {
    gl_Position = vec4(2.0 * in_pos.x / u_size.x - 1.0, 1.0 - 2.0 * in_pos.y / u_size.y, 0.0, 1.0);
    v_color = in_color;
}
"""

LINE_FS = """
#version 330
in vec4 v_color;
out vec4 f_color;
void main() { f_color = v_color; }
"""

DISC_VS = """
#version 330
uniform vec2 u_size;
in vec2 in_pos;
in vec2 in_local;
in vec2 in_shape;
in vec4 in_outline;
in vec4 in_fill;
out vec2 v_local;
out vec2 v_shape;
out vec4 v_outline;
out vec4 v_fill;
void main() {
    gl_Position = vec4(2.0 * in_pos.x / u_size.x - 1.0, 1.0 - 2.0 * in_pos.y / u_size.y, 0.0, 1.0);
    v_local = in_local;
    v_shape = in_shape;
    v_outline = in_outline;
    v_fill = in_fill;
}
"""

DISC_FS = """
#version 330
in vec2 v_local;
in vec2 v_shape;
in vec4 v_outline;
in vec4 v_fill;
out vec4 f_color;
void main() {
    float d = length(v_local);
    if (abs(d - v_shape.x) <= v_shape.y * 0.5 + 0.5) f_color = v_outline;
    else if (d < v_shape.x) f_color = v_fill;
    else discard;
}
"""

COMPOSITE_VS = """
#version 330
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
"""

COMPOSITE_FS = """
#version 330
uniform sampler2D u_accum;
uniform sampler2D u_reveal;
out vec4 f_color;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec4 a = texelFetch(u_accum, at, 0);
    float reveal = texelFetch(u_reveal, at, 0).a;
    f_color = vec4(a.rgb / max(a.a, 1e-5), 1.0 - reveal);
}
"""

BAD = (255, 40, 40, 255)


def rgba(c, a=None):
    c = tuple(c)
    return (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, (c[3] if a is None and len(c) > 3 else (a if a is not None else 255)) / 255.0)


def fade(color, k):
    """The same color with the alpha times k (0 to 1)."""
    c = tuple(color)
    a = c[3] if len(c) > 3 else 255
    return c[:3] + (a * k,)


def thick_lines(segments):
    """Triangles for lines of any width. A segment is (x0, y0, x1, y1, width, (r, g, b, a)) in pixels. OpenGL core has no wide lines."""
    out = []
    for x0, y0, x1, y1, w, c in segments:
        dx, dy = x1 - x0, y1 - y0
        n = (dx * dx + dy * dy) ** 0.5
        if n < 1e-6:
            continue
        nx, ny = -dy / n * w / 2, dx / n * w / 2
        col = rgba(c)
        for px, py in ((x0 + nx, y0 + ny), (x0 - nx, y0 - ny), (x1 + nx, y1 + ny), (x0 - nx, y0 - ny), (x1 - nx, y1 - ny), (x1 + nx, y1 + ny)):
            out.append((px, py) + col)
    return np.array(out, np.float32).reshape(-1, 6)


def discs(items):
    """Quads for round marks. An item is (x, y, radius, thickness, outline rgba, fill rgba), all in pixels and 0 to 255 colors."""
    out = []
    for x, y, r, t, outline, fill in items:
        e = r + t + 2
        o, f = rgba(outline), rgba(fill)
        for cx, cy in ((-e, -e), (e, -e), (-e, e), (e, -e), (e, e), (-e, e)):
            out.append((x + cx, y + cy, cx, cy, r, t) + o + f)
    return np.array(out, np.float32).reshape(-1, 14)


class Viewer:
    def __init__(self, folder, conn, parent=None):
        """parent: the Win32 handle of a Tk frame when the window lives inside the control window (test mode --embed). Else None."""
        import glfw
        import moderngl
        self.glfw, self.mgl, self.conn = glfw, moderngl, conn
        self.lab = lab_main.Lab(folder)
        if not glfw.init():
            raise RuntimeError("glfw did not start")
        glfw.window_hint(glfw.CONTEXT_VERSION_MAJOR, 3)
        glfw.window_hint(glfw.CONTEXT_VERSION_MINOR, 3)
        glfw.window_hint(glfw.OPENGL_PROFILE, glfw.OPENGL_CORE_PROFILE)
        glfw.window_hint(glfw.OPENGL_FORWARD_COMPAT, True)
        if parent:
            glfw.window_hint(glfw.DECORATED, False)
        self.size = (880, 820)
        self.window = glfw.create_window(self.size[0], self.size[1], "RosaModelLab: picture", None, None)
        if not self.window:
            raise RuntimeError("no OpenGL 3.3 window")
        self.hwnd = None
        if parent:
            self.embed(parent)
        glfw.make_context_current(self.window)
        glfw.swap_interval(1)
        self.ctx = moderngl.create_context()
        self.skin = self.ctx.program(vertex_shader=SKIN_VS, fragment_shader=SKIN_FS)
        self.line = self.ctx.program(vertex_shader=LINE_VS, fragment_shader=LINE_FS)
        self.disc = self.ctx.program(vertex_shader=DISC_VS, fragment_shader=DISC_FS)
        self.composite = self.ctx.program(vertex_shader=COMPOSITE_VS, fragment_shader=COMPOSITE_FS)
        self.composite_vao = self.ctx.vertex_array(self.composite, [])
        self.oit = None
        self.seek_target = None
        self.playing = True
        self.tool = "orbit"
        self.gen = 1
        self.colors_key = None
        self.selection = np.zeros(0, int)
        self.box = None
        self.drag = None
        self.pan_from = None
        self.moving = None
        self.marks_vao = None
        self.view = self.lab.view
        self.notes = []
        self.history = lh.History()
        self.history.start(self.lab)
        self.backup_minutes, self.last_backup, self.backup_edits = 3.0, time.time(), 0
        self.view.zoom *= self.size[1] / lab_main.IMAGE
        self.build_buffers()
        self.upload_skin_data()
        self.bone_tex = None
        self.last_status = 0.0
        self.last, self.acc = time.perf_counter(), 0.0
        glfw.set_mouse_button_callback(self.window, self.on_button)
        glfw.set_cursor_pos_callback(self.window, self.on_cursor)
        glfw.set_scroll_callback(self.window, self.on_scroll)
        self.send_history()

    def embed(self, parent):
        """Make the window a child of a Tk frame (Windows only)."""
        import ctypes
        user = ctypes.windll.user32
        user.SetParent.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        user.SetWindowPos.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
        self.user32, self.hwnd = user, self.glfw.get_win32_window(self.window)
        user.SetParent(self.hwnd, parent)
        style = user.GetWindowLongW(ctypes.c_void_p(self.hwnd), -16)
        user.SetWindowLongW(ctypes.c_void_p(self.hwnd), -16, ((style & 0xFFFFFFFF) & ~0x80000000) | 0x40000000 | 0x10000000)

    def resize(self, w, h):
        if self.hwnd:
            self.user32.SetWindowPos(self.hwnd, None, 0, 0, int(w), int(h), 0x14)

    # ---- buffers ----
    def build_buffers(self):
        """Static data on the GPU: the rest positions, the texture coordinates and the triangle order. One vertex array for the points (one point for each vertex) and one for each part (three vertices for each triangle, because the coordinates are for each corner)."""
        ctx, lab = self.ctx, self.lab
        n = len(lab.verts)
        self.pt_pos = ctx.buffer(lab.verts.astype("f4").tobytes())
        self.pt_uv = ctx.buffer(np.zeros((n, 2), "f4").tobytes())
        self.pt_j = ctx.buffer(reserve=n * 16)
        self.pt_w = ctx.buffer(reserve=n * 16)
        self.pt_c = ctx.buffer(reserve=n * 3)
        self.pt_vao = ctx.vertex_array(self.skin, [(self.pt_pos, "3f", "in_pos"), (self.pt_j, "4f", "in_joints"), (self.pt_w, "4f", "in_weights"), (self.pt_c, "3f1", "in_color"), (self.pt_uv, "2f", "in_uv")])
        self.parts = []
        at = 0
        for part in lab.model.parts:
            t = (part.tris.astype(np.int64) + at).reshape(-1)
            m = len(t)
            uv = part.uv.reshape(-1, 2).astype("f4") if part.uv is not None else np.zeros((m, 2), "f4")
            tex = None
            if part.texture is not None and part.uv is not None:
                img = np.ascontiguousarray(np.flipud(part.texture))
                tex = ctx.texture((img.shape[1], img.shape[0]), 3, img.tobytes())
                tex.filter = (self.mgl.LINEAR, self.mgl.LINEAR)
            bufs = [ctx.buffer(lab.verts[t].astype("f4").tobytes()), ctx.buffer(reserve=m * 16), ctx.buffer(reserve=m * 16), ctx.buffer(reserve=m * 3), ctx.buffer(uv.tobytes())]
            vao = ctx.vertex_array(self.skin, [(bufs[0], "3f", "in_pos"), (bufs[1], "4f", "in_joints"), (bufs[2], "4f", "in_weights"), (bufs[3], "3f1", "in_color"), (bufs[4], "2f", "in_uv")])
            self.parts.append({"t": t, "bufs": bufs, "vao": vao, "tex": tex, "count": m})
            at += len(part.verts)
        self.line_buf = ctx.buffer(reserve=1 << 18)
        self.line_vao = ctx.vertex_array(self.line, [(self.line_buf, "2f 4f", "in_pos", "in_color")])
        self.disc_buf = ctx.buffer(reserve=1 << 16)
        self.disc_vao = ctx.vertex_array(self.disc, [(self.disc_buf, "2f 2f 2f 4f 4f", "in_pos", "in_local", "in_shape", "in_outline", "in_fill")])

    def upload_skin_data(self):
        """The joints and the weights of the vertices. This runs again after a weight edit."""
        lab = self.lab
        j, w = lab.joint.astype("f4"), lab.weight.astype("f4")
        self.pt_j.write(j.tobytes())
        self.pt_w.write(w.tobytes())
        for p in self.parts:
            p["bufs"][1].write(j[p["t"]].tobytes())
            p["bufs"][2].write(w[p["t"]].tobytes())
        self.uploaded = self.gen

    def upload_colors(self):
        col = self.lab.colors()
        self.pt_c.write(np.ascontiguousarray(col, np.uint8).tobytes())
        for p in self.parts:
            p["bufs"][3].write(np.ascontiguousarray(col[p["t"]], np.uint8).tobytes())

    # ---- messages ----
    def handle_messages(self):
        spring = None
        while self.conn.poll():
            msg = self.conn.recv()
            name = msg[0]
            if name == "set":
                for k, v in msg[1].items():
                    if k == "tool":
                        self.tool = v
                    elif k == "backup_minutes":
                        self.backup_minutes = float(v)
                    else:
                        setattr(self.lab, k, v)
            elif name == "reset":
                self.lab.reset()
            elif name == "step":
                self.lab.advance(1.0 / 60.0)
            elif name == "play":
                self.playing = msg[1]
            elif name == "view":
                self.view.az, self.view.el = msg[1], msg[2]
            elif name == "spring":
                spring = (msg[1], msg[2], msg[3] if len(msg) > 3 else "Edit chains")
            elif name == "assign":
                if len(self.selection):
                    self.lab.assign(self.selection, msg[1], msg[2])
                    self.gen += 1
                    self.record(f"Weights: joint {msg[1]}, {len(self.selection)} vertices")
            elif name in ("undo", "redo"):
                self.apply_state(getattr(self.history, name)())
            elif name == "jump":
                self.apply_state(self.history.jump(msg[1]))
            elif name == "seek":
                self.seek_target = float(msg[1])
            elif name == "clear_sel":
                self.set_selection(np.zeros(0, int))
            elif name == "backup_now":
                self.make_backup(True)
            elif name == "list_backups":
                self.conn.send(("backups", lh.list_backups(self.lab.model.folder)))
            elif name == "restore_backup":
                self.restore_backup(msg[1])
            elif name == "save":
                try:
                    self.lab.save()
                    self.history.mark_saved()
                    self.send_history()
                    self.make_backup(True)
                    self.conn.send(("saved", None))
                except ValueError as error:
                    self.conn.send(("saved", str(error)))
            elif name == "quit":
                self.glfw.set_window_should_close(self.window, True)
        if spring is not None:
            # Many slider events can arrive in one frame. Only the last one is worth a new simulation.
            self.lab.apply_spring(spring[0], spring[1])
            self.gen += 1
            self.record(spring[2])

    # ---- history and backups ----
    def record(self, label):
        self.history.push(self.lab, label)
        self.send_history()

    def send_history(self):
        self.conn.send(("history",) + self.history.summary())

    def apply_state(self, state):
        """Go to a state of the history: the chains, the colliders and the weights."""
        if state is None:
            return
        lh.restore(self.lab, state)
        self.lab.rebuild()
        self.gen += 1
        self.conn.send(("restored", [dict(c, joints=list(c["joints"])) for c in self.lab.model.chains], [dict(c) for c in self.lab.model.colliders]))
        self.send_history()

    def make_backup(self, force=False):
        """Write a backup folder in another thread. The files are built here, so the thread never touches the model."""
        files = lh.backup_files(self.lab, self.history)
        self.backup_edits, self.last_backup = self.history.edits, time.time()
        folder = self.lab.model.folder

        def done(path, why=None):
            # This runs in the writer thread. A pipe is not safe for two threads, so the main thread sends the note.
            self.notes.append(f"Backup written: {Path(path).name}" if path else f"Backup failed: {why}")
        lh.write_backup_async(folder, files, done)

    def restore_backup(self, folder):
        try:
            state = lh.state_from_backup(folder)
            if state["weight"].shape != self.lab.weight.shape:
                raise ValueError("this backup is from a model with another number of vertices")
        except (ValueError, OSError, KeyError) as why:
            self.conn.send(("note", f"Cannot restore: {why}"))
            return
        lh.restore(self.lab, state)
        self.lab.rebuild()
        self.gen += 1
        self.conn.send(("restored", [dict(c, joints=list(c["joints"])) for c in self.lab.model.chains], [dict(c) for c in self.lab.model.colliders]))
        self.record(f"Restore backup {Path(folder).name}")

    def set_selection(self, ids):
        self.selection = ids
        self.lab.selection_marks = ids
        self.marks_vao = None
        if len(ids):
            ibo = self.ctx.buffer(np.asarray(ids, "i4").tobytes())
            self.marks_vao = self.ctx.vertex_array(self.skin, [(self.pt_pos, "3f", "in_pos"), (self.pt_j, "4f", "in_joints"), (self.pt_w, "4f", "in_weights"), (self.pt_c, "3f1", "in_color"), (self.pt_uv, "2f", "in_uv")], index_buffer=ibo)
        self.conn.send(("selected", len(ids)))

    # ---- the mouse ----
    def cursor(self):
        return self.glfw.get_cursor_pos(self.window)

    def on_button(self, window, button, action, mods):
        glfw, lab = self.glfw, self.lab
        x, y = self.cursor()
        if button == glfw.MOUSE_BUTTON_RIGHT:
            self.pan_from = (x, y) if action == glfw.PRESS else None
            return
        if button != glfw.MOUSE_BUTTON_LEFT:
            return
        if action == glfw.PRESS:
            self.drag = (x, y)
            if self.tool == "pick joint":
                j = lab.pick_joint(x, y)
                lab.selected_joint = j
                self.conn.send(("joint", j))
            elif self.tool == "move collider":
                k = lab.pick_collider(x, y)
                if k is not None:
                    self.moving = k
                    lab.selected_collider = k
                    self.conn.send(("collider", k))
            elif self.tool == "select":
                self.box = (x, y, x, y)
        else:
            if self.moving is not None:
                k, self.moving = self.moving, None
                lab.model.dirty_spring = True
                lab.rebuild()
                self.conn.send(("colliders", [dict(c) for c in lab.model.colliders], k))
                self.record(f"Move collider {k}")
            if self.tool == "select" and self.box:
                self.set_selection(lab.vertices_in(self.box))
                self.box = None
            self.drag = None

    def on_cursor(self, window, x, y):
        lab, v = self.lab, self.view
        if self.pan_from:
            v.pan += np.array([x - self.pan_from[0], y - self.pan_from[1]])
            self.pan_from = (x, y)
        if not self.drag:
            return
        if self.tool == "orbit":
            v.az -= (x - self.drag[0]) * 0.5
            v.el = max(-89, min(89, v.el + (y - self.drag[1]) * 0.5))
            self.drag = (x, y)
        elif self.tool == "select" and self.box:
            self.box = (self.box[0], self.box[1], x, y)
        elif self.tool == "move collider" and self.moving is not None:
            lab.move_collider(self.moving, x - self.drag[0], y - self.drag[1])
            self.drag = (x, y)

    def on_scroll(self, window, dx, dy):
        self.view.zoom *= 1.1 if dy > 0 else 1 / 1.1

    # ---- the picture ----
    def render(self):
        lab, v, ctx = self.lab, self.view, self.ctx
        w, h = self.glfw.get_window_size(self.window)
        if w < 2 or h < 2:
            return
        v.size = (w, h)
        fw, fh = self.glfw.get_framebuffer_size(self.window)
        ctx.viewport = (0, 0, fw, fh)
        if self.uploaded != self.gen:
            self.upload_skin_data()
        key = (lab.selected_chain, lab.show_weight, lab.selected_joint if lab.show_weight else -1, self.gen)
        if key != self.colors_key:
            self.upload_colors()
            self.colors_key = key
        v.follow = lab.follow()
        places = lab.joint_places()
        affine = np.concatenate([lab.out[:, :9].reshape(-1, 3, 3), lab.out[:, 9:, None]], axis=2).astype("f4")
        if self.bone_tex is None or self.bone_tex.size[1] != len(affine):
            self.bone_tex = ctx.texture((3, len(affine)), 4, dtype="f4")
            self.bone_tex.filter = (self.mgl.NEAREST, self.mgl.NEAREST)
        self.bone_tex.write(affine.tobytes())
        self.bone_tex.use(0)
        s = self.skin
        s["u_bones"] = 0
        s["u_tex"] = 1
        s["u_rot"].write(v.matrix().T.astype("f4").tobytes())
        s["u_origin"].value = tuple(float(a) for a in v.center + v.follow)
        s["u_size"].value = (float(w), float(h))
        s["u_pan"].value = (float(v.pan[0]), float(v.pan[1]))
        s["u_zoom"].value = float(v.zoom)
        ctx.screen.depth_mask = True
        ctx.clear(24 / 255, 24 / 255, 24 / 255, 1.0)
        ctx.enable(self.mgl.DEPTH_TEST | self.mgl.PROGRAM_POINT_SIZE)
        ctx.blend_func = self.mgl.SRC_ALPHA, self.mgl.ONE_MINUS_SRC_ALPHA
        alpha = float(lab.model_opacity)
        s["u_flat"].value = (1.0, 1.0, 1.0)
        s["u_alpha"].value = alpha
        s["u_point"].value = 2.0
        s["u_mode"].value = 0
        s["u_pass"].value = 0
        if lab.show_model and alpha > 0.0:
            if lab.draw_mode == "points":
                if alpha < 1.0:
                    ctx.enable(self.mgl.BLEND)
                    ctx.screen.depth_mask = False
                else:
                    ctx.disable(self.mgl.BLEND)
                self.pt_vao.render(self.mgl.POINTS)
            elif alpha < 1.0:
                self.draw_see_through(fw, fh)
            else:
                ctx.disable(self.mgl.BLEND)
                s["u_point"].value = 1.0
                self.draw_parts()
        ctx.screen.depth_mask = True
        s["u_alpha"].value = 1.0
        if self.marks_vao is not None:
            ctx.disable(self.mgl.DEPTH_TEST)
            ctx.disable(self.mgl.BLEND)
            s["u_mode"].value = 3
            s["u_flat"].value = (1.0, 1.0, 1.0)
            s["u_point"].value = 3.0
            self.marks_vao.render(self.mgl.POINTS)
        ctx.disable(self.mgl.DEPTH_TEST)
        ctx.enable(self.mgl.BLEND)
        ctx.blend_func = self.mgl.SRC_ALPHA, self.mgl.ONE_MINUS_SRC_ALPHA
        self.draw_overlay(places, w, h)

    def draw_parts(self):
        s, lab = self.skin, self.lab
        for part in self.parts:
            tex = part["tex"] if lab.draw_mode == "textured" else None
            if tex is not None:
                tex.use(1)
            s["u_mode"].value = 2 if tex is not None else 1
            part["vao"].render(self.mgl.TRIANGLES)

    def draw_see_through(self, fw, fh):
        """The model with an opacity below 1. Sorting 34000 triangles for each frame is slow, and a wrong order shows as torn faces. So the model goes
        in two passes that do not depend on the order, then one pass puts the result over the picture."""
        ctx, s = self.ctx, self.skin
        if self.oit is None or self.oit[0] != (fw, fh):
            accum = ctx.texture((fw, fh), 4, dtype="f2")
            reveal = ctx.texture((fw, fh), 4, dtype="f2")
            self.oit = ((fw, fh), accum, reveal, ctx.framebuffer([accum]), ctx.framebuffer([reveal]))
        _, accum, reveal, fbo_accum, fbo_reveal = self.oit
        ctx.disable(self.mgl.DEPTH_TEST)
        ctx.enable(self.mgl.BLEND)
        s["u_point"].value = 1.0
        for pass_id, fbo, clear, func in ((1, fbo_accum, (0.0, 0.0, 0.0, 0.0), (self.mgl.ONE, self.mgl.ONE)), (2, fbo_reveal, (1.0, 1.0, 1.0, 1.0), (self.mgl.ZERO, self.mgl.ONE_MINUS_SRC_ALPHA))):
            fbo.use()
            fbo.viewport = (0, 0, fw, fh)
            fbo.clear(*clear)
            ctx.blend_func = func
            s["u_pass"].value = pass_id
            self.draw_parts()
        s["u_pass"].value = 0
        ctx.screen.use()
        ctx.viewport = (0, 0, fw, fh)
        ctx.blend_func = self.mgl.SRC_ALPHA, self.mgl.ONE_MINUS_SRC_ALPHA
        accum.use(2)
        reveal.use(3)
        self.composite["u_accum"] = 2
        self.composite["u_reveal"] = 3
        self.composite_vao.render(self.mgl.TRIANGLES, vertices=3)
        ctx.enable(self.mgl.DEPTH_TEST)

    def draw_overlay(self, places, w, h):
        lab, v = self.lab, self.view
        items = []
        centers = lab.collider_centers()
        cx, cy, _ = v.project(centers) if len(centers) else (np.zeros(0), np.zeros(0), None)
        hit_all = set()
        have_chain = lab.selected_chain is not None and 0 <= lab.selected_chain < len(lab.model.chains)
        if have_chain:
            m = lab.model.chains[lab.selected_chain]["mask"]
            hit_all = {k for k in range(len(lab.model.colliders)) if (m >> k) & 1}
        k_opacity = float(lab.collider_opacity)
        if lab.show_colliders and k_opacity > 0.0:
            for k, c in enumerate(lab.model.colliders):
                if lab.only_chain_colliders and have_chain and k not in hit_all and lab.selected_collider != k:
                    continue
                if lab.selected_collider == k:
                    outline, fill = (255, 255, 0, 255), (255, 255, 0, 70)
                elif k in hit_all:
                    outline, fill = (80, 255, 120, 220), (80, 255, 120, 40)
                else:
                    outline, fill = (120, 170, 255, 110), (120, 170, 255, 15)
                items.append((cx[k], cy[k], c["radius"] * v.zoom, 1.0, fade(outline, k_opacity), fade(fill, k_opacity)))
        px, py, _ = v.project(places)
        j = lab.selected_joint
        if lab.show_joint and 0 <= j < len(px):
            items.append((px[j], py[j], 5.0, 2.0, (255, 255, 0, 255), (0, 0, 0, 0)))
        if items:
            data = discs(items)
            self.disc_buf.write(data.tobytes())
            self.disc["u_size"].value = (float(w), float(h))
            self.disc_vao.render(self.mgl.TRIANGLES, vertices=len(data))
        segs = []
        c_opacity = float(lab.chain_opacity)
        if lab.show_chains and c_opacity > 0.0:
            for i, c in enumerate(lab.model.chains):
                other = have_chain and i != lab.selected_chain
                if other and lab.only_selected_chain:
                    continue
                width, alpha = (1, 90) if other else (2, 255)
                for s, (a, b) in enumerate(zip(c["joints"][:-1], c["joints"][1:])):
                    bad = lab.depths[i][s] > 0.003
                    base = BAD if bad else (255, 255, 255, alpha)
                    segs.append((px[a], py[a], px[b], py[b], width + (2 if bad else 0), fade(base, c_opacity)))
        if lab.show_bones and lab.bones_opacity > 0.0:
            for jj, p in enumerate(lab.sim.parent):
                if p >= 0:
                    segs.append((px[p], py[p], px[jj], py[jj], 1, (255, 255, 255, 255 * float(lab.bones_opacity))))
        if self.box:
            x0, y0, x1, y1 = self.box
            for a, b, c2, d in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
                segs.append((a, b, c2, d, 1, (255, 200, 0, 255)))
        data = thick_lines(segs)
        if len(data):
            data = data[: (1 << 18) // 24]
            self.line_buf.write(data.tobytes())
            self.line["u_size"].value = (float(w), float(h))
            self.line_vao.render(self.mgl.TRIANGLES, vertices=len(data))

    # ---- the loop ----
    def send_status(self):
        lab = self.lab
        self.conn.send(("status", lab.t, dict(lab.worst), lab.error))

    def render_blended(self):
        """Draw between two steps. The step is fixed (the physics is the same at every speed), so in slow motion the picture blends the last two states. Without it, a slow run would look like a slide show."""
        lab = self.lab
        saved = lab.out
        prev = getattr(lab, "out_prev", None)
        if self.playing and prev is not None and prev.shape == saved.shape and self.acc > 0.0:
            a = min(1.0, self.acc * 60.0)
            lab.out = prev + (saved - prev) * a
        try:
            self.render()
        finally:
            lab.out = saved

    def fast_forward(self):
        """Go to a time of the animation. The springs keep state, so the way there is to start again and run the steps. It runs for 40 ms in each frame, so the window stays alive."""
        lab = self.lab
        if lab.t > self.seek_target + 1.0 / 120.0:
            held = lab.pose_t
            lab.reset()
            lab.pose_t = held
        end = time.perf_counter() + 0.04
        while lab.t < self.seek_target - 1.0 / 120.0 and time.perf_counter() < end:
            lab.advance(1.0 / 60.0)
        if lab.t >= self.seek_target - 1.0 / 120.0:
            self.seek_target = None

    def frame(self):
        """One turn of the loop: the messages, the steps of the simulation, the picture. False when the window is closed."""
        glfw, lab = self.glfw, self.lab
        if glfw.window_should_close(self.window):
            return False
        glfw.poll_events()
        self.handle_messages()
        now = time.perf_counter()
        self.acc += min(now - self.last, 0.1) * getattr(lab, "timescale", 1.0)
        self.last = now
        steps = 0
        if self.seek_target is not None:
            self.fast_forward()
            self.acc = 0.0
        while self.seek_target is None and self.playing and self.acc >= 1.0 / 60.0 and steps < 3:
            lab.advance(1.0 / 60.0)
            self.acc -= 1.0 / 60.0
            steps += 1
        self.acc = self.acc if self.playing and self.acc < 1.0 / 60.0 else 0.0
        self.render_blended()
        glfw.swap_buffers(self.window)
        while self.notes:
            self.conn.send(("note", self.notes.pop(0)))
            self.conn.send(("backups", lh.list_backups(self.lab.model.folder)))
        if self.backup_minutes > 0 and self.history.edits != self.backup_edits and time.time() - self.last_backup >= self.backup_minutes * 60.0:
            self.make_backup()
        if now - self.last_status > 0.1:
            self.last_status = now
            try:
                self.send_status()
            except (BrokenPipeError, OSError):
                return False
        return True

    def close(self):
        try:
            self.conn.send(("closed",))
        except (OSError, BrokenPipeError):
            pass
        self.glfw.terminate()

    def run(self):
        self.last, self.acc = time.perf_counter(), 0.0
        try:
            while self.frame():
                pass
        finally:
            self.close()


def main(folder, conn):
    Viewer(folder, conn).run()
