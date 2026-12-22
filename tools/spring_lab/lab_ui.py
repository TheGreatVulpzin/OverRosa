"""The window of Rosa Avatar Lab (tkinter): the controls, and the picture inside it. The picture is in another process (lab_view.py, OpenGL), so the panel and the picture never wait for each other.

The panel keeps its own copy of the chains and the colliders for the lists and the sliders. Each edit goes to the viewer as a message.
"""
import multiprocessing
import struct
import subprocess
import sys
import time
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

import numpy as np

import lab_model as lm
import lab_sim as ls
from lab_scrub import Scrub


POSITION_MAX = 20.0
PALETTE = {"bg": "#1c1c20", "panel": "#26262c", "field": "#2e2e35", "fg": "#e8e8ec", "muted": "#9a9aa6", "accent": "#3d6fc4", "line": "#3c3c45"}


def apply_dark(root):
    """Dark colors for the ttk widgets, for the plain Tk widgets and for the title bar of the window."""
    c = PALETTE
    root.configure(bg=c["bg"])
    st = ttk.Style(root)
    st.theme_use("clam")
    st.configure(".", background=c["bg"], foreground=c["fg"], fieldbackground=c["field"], bordercolor=c["line"], lightcolor=c["panel"], darkcolor=c["panel"], troughcolor=c["field"], focuscolor=c["accent"], insertcolor=c["fg"], selectbackground=c["accent"], selectforeground="#ffffff")
    st.configure("TButton", background=c["panel"], padding=(8, 3))
    st.map("TButton", background=[("pressed", c["accent"]), ("active", "#34343c")])
    st.configure("Toolbutton", background=c["panel"], padding=(8, 3))
    st.map("Toolbutton", background=[("selected", c["accent"]), ("active", "#34343c")], foreground=[("selected", "#ffffff")])
    st.configure("TNotebook", background=c["bg"], bordercolor=c["line"])
    st.configure("TNotebook.Tab", background=c["panel"], foreground=c["muted"], padding=(10, 4))
    st.map("TNotebook.Tab", background=[("selected", c["accent"])], foreground=[("selected", "#ffffff")])
    st.configure("Treeview", background=c["field"], fieldbackground=c["field"], foreground=c["fg"], rowheight=20)
    st.configure("Treeview.Heading", background=c["panel"], foreground=c["fg"], relief="flat")
    st.map("Treeview", background=[("selected", c["accent"])], foreground=[("selected", "#ffffff")])
    st.map("Treeview.Heading", background=[("active", "#34343c")])
    st.configure("TCombobox", arrowcolor=c["fg"])
    st.map("TCombobox", fieldbackground=[("readonly", c["field"])], foreground=[("readonly", c["fg"])], background=[("readonly", c["panel"])])
    st.configure("TCheckbutton", indicatorcolor=c["field"], indicatorbackground=c["field"])
    st.map("TCheckbutton", indicatorcolor=[("selected", c["accent"])], background=[("active", c["bg"])])
    st.map("TRadiobutton", indicatorcolor=[("selected", c["accent"])], background=[("active", c["bg"])])
    st.configure("TSeparator", background=c["line"])
    st.configure("TScrollbar", background=c["panel"], arrowcolor=c["fg"])
    # The plain Tk widgets (Scale, Listbox, the popup of the combobox) take their colors from the option database.
    for key, value in (("Scale.background", c["bg"]), ("Scale.foreground", c["fg"]), ("Scale.troughColor", c["field"]), ("Scale.highlightThickness", 0), ("Scale.activeBackground", c["accent"]),
                       ("Listbox.background", c["field"]), ("Listbox.foreground", c["fg"]), ("Listbox.selectBackground", c["accent"]), ("Listbox.highlightThickness", 0), ("Listbox.relief", "flat"),
                       ("TCombobox*Listbox.background", c["field"]), ("TCombobox*Listbox.foreground", c["fg"]), ("TCombobox*Listbox.selectBackground", c["accent"])):
        root.option_add("*" + key, value)
    try:
        import ctypes
        root.update()
        hwnd = ctypes.windll.user32.GetParent(root.winfo_id())
        ctypes.windll.dwmapi.DwmSetWindowAttribute(hwnd, 20, ctypes.byref(ctypes.c_int(1)), 4)
    except (AttributeError, OSError):
        pass


struct_error = struct.error
RECENT_FILE = ls.ROOT / "work" / "spring_lab" / "recent_models.txt"


def load_recent():
    try:
        lines = RECENT_FILE.read_text(encoding="utf-8").splitlines()
    except OSError:
        return []
    return [x for x in lines if x.strip() and Path(x).is_dir()][:8]


def remember(folder):
    """The last models, newest first. It is a small text file in work/, which git ignores."""
    folder = str(Path(folder).resolve())
    recent = [folder] + [x for x in load_recent() if x != folder]
    try:
        RECENT_FILE.parent.mkdir(parents=True, exist_ok=True)
        RECENT_FILE.write_text("\n".join(recent[:8]) + "\n", encoding="utf-8")
    except OSError:
        pass


def choose_folder(first_error=None):
    """The start window. It asks for a model folder, checks it, and shows what is wrong in the window. It returns the folder, or None when the user quits."""
    root = tk.Tk()
    root.title("Rosa Avatar Lab")
    root.geometry("640x420")
    apply_dark(root)
    result = {"folder": None}
    recent = load_recent()
    path = tk.StringVar(value="")
    pad = {"padx": 14}
    ttk.Label(root, text="Rosa Avatar Lab", font=("Segoe UI", 16, "bold")).pack(anchor="w", pady=(14, 2), **pad)
    ttk.Label(root, text="Welcome to Rosa Avatar Lab Ultra Hiper Duper Beta.\nThis tool can and probably will help you fine tune the models for OverRosa!\nSelect the root model folder below! The one that have model/ inside.", justify="left").pack(anchor="w", **pad)
    error = ttk.Label(root, text=first_error or "", foreground="#ff7b72", justify="left", wraplength=600)

    def openit(_e=None):
        try:
            folder = lm.find_model_folder(path.get().strip().strip('"'))
            lm.Model(folder, textures=False)
        except (ValueError, OSError, KeyError, struct_error) as why:
            error.configure(text=str(why))
            return
        result["folder"] = str(folder)
        root.destroy()

    def browse():
        picked = filedialog.askdirectory(title="Choose the model folder", initialdir=str(Path(recent[0]).parent) if recent else str(ls.ROOT / "work"), parent=root)
        if picked:
            path.set(str(Path(picked)))
            openit()

    ttk.Label(root, text="Recent models", font=("Segoe UI", 10, "bold")).pack(anchor="w", pady=(14, 2), **pad)
    box = tk.Listbox(root, height=8, exportselection=False, activestyle="none")
    box.pack(fill="both", expand=True, **pad)
    for r in recent:
        box.insert("end", r)
    if not recent:
        box.insert("end", "No recent models yet. Click Browse... to choose one.")
        box.configure(state="disabled")

    def pick(_e=None):
        if recent and box.curselection():
            path.set(recent[box.curselection()[0]])
            openit()
    box.bind("<Double-Button-1>", pick)
    box.bind("<Return>", pick)
    if recent:
        box.selection_set(0)
        box.focus_set()
    error.pack(anchor="w", pady=(6, 0), **pad)
    buttons = ttk.Frame(root)
    buttons.pack(side="bottom", fill="x", pady=12, **pad)
    ttk.Button(buttons, text="Quit", command=root.destroy).pack(side="right")
    ttk.Button(buttons, text="Open", command=pick).pack(side="right", padx=6)
    ttk.Button(buttons, text="Browse...", command=browse).pack(side="right")
    root.bind("<Return>", pick)
    root.mainloop()
    return result["folder"]


class RemoteLab:
    """What the panel sees of the lab. A change of a setting is sent to the viewer. The state of the viewer comes back as messages."""

    SETTINGS = {"motion", "speed", "forward", "use_floor", "show_bones", "draw_mode", "show_weight", "selected_joint", "selected_chain", "selected_collider", "timescale", "show_model", "model_opacity", "show_colliders", "collider_opacity", "show_chains", "chain_opacity", "bones_opacity", "show_joint", "only_selected_chain", "only_chain_colliders", "freeze_body", "selected_chains", "collider_xray", "focus", "brush_radius", "front_only", "slice_axis", "slice_lo", "slice_hi"}

    def __init__(self, folder, conn):
        object.__setattr__(self, "live", False)
        self.conn = conn
        self.model = lm.Model(folder, textures=False)
        self.motion, self.speed, self.forward, self.use_floor = "run forward", 6.0, 1.0, True
        self.show_bones, self.draw_mode, self.show_weight = False, "points", False
        self.selected_joint, self.selected_chain, self.selected_collider = 0, None, None
        self.timescale = 1.0
        self.freeze_body = False
        self.selected_chains = []
        self.collider_xray = True
        self.focus = "Chains"
        self.brush_radius, self.front_only = 0.06, True
        self.slice_axis, self.slice_lo, self.slice_hi = "Off", -100.0, 100.0
        self.show_model, self.model_opacity = True, 1.0
        self.show_colliders, self.collider_opacity = True, 1.0
        self.show_chains, self.chain_opacity = True, 1.0
        self.bones_opacity, self.show_joint = 0.4, True
        self.only_selected_chain, self.only_chain_colliders = False, False
        self.t, self.worst, self.error = 0.0, {}, None
        object.__setattr__(self, "live", True)

    def __setattr__(self, name, value):
        object.__setattr__(self, name, value)
        if name in self.SETTINGS and self.live:
            self.conn.send(("set", {name: value}))

    def send_tool(self, tool):
        self.conn.send(("set", {"tool": tool}))

    def rebuild(self, label="Edit chains"):
        self.conn.send(("spring", [dict(c, joints=list(c["joints"])) for c in self.model.chains], [dict(c) for c in self.model.colliders], label))

    def reset(self):
        self.conn.send(("reset",))

    def advance(self, _seconds):
        self.conn.send(("step",))

    def play(self, on):
        self.conn.send(("play", on))

    def set_view(self, az, el):
        self.conn.send(("view", az, el))

    def assign(self, _ids, joint, amount):
        self.conn.send(("assign", joint, amount))

    def undo_weights(self):
        self.conn.send(("undo",))

    def redo(self):
        self.conn.send(("redo",))

    def seek(self, seconds):
        self.conn.send(("seek", seconds))

    def jump(self, index):
        self.conn.send(("jump", index))

    def clear_selection(self):
        self.conn.send(("clear_sel",))

    def save(self):
        self.conn.send(("save",))


class App:
    def __init__(self, lab, conn, embed_folder=None):
        self.embed_folder = embed_folder
        self.viewer = None
        self.lab = lab
        self.conn = conn
        self.root = tk.Tk()
        self.root.title("Rosa Avatar Lab")
        apply_dark(self.root)
        self.playing = True
        self.tool = tk.StringVar(value="orbit")
        self.busy = False
        self.note, self.note_until = "", 0.0
        self.build()
        self.refresh_chains()
        self.refresh_colliders()
        self.refresh_joints()
        self.root.protocol("WM_DELETE_WINDOW", self.close)
        if embed_folder:
            self.start_embedded()
        self.tick()

    # ---- layout ----
    def build(self):
        r = self.root
        r.geometry("1320x760")
        r.rowconfigure(1, weight=1)
        # Layout as in other 3D tools: the tools on top, the picture in the middle, the properties on the right, the playback at the bottom.
        if self.embed_folder:
            r.columnconfigure(0, weight=1)
        left = ttk.Frame(r)
        left.grid(row=1, column=1, sticky="ns")
        book = ttk.Notebook(left)
        book.pack(fill="both", expand=True)
        self.tab_chains, self.tab_colliders, self.tab_weights, self.tab_joints, self.tab_view, self.tab_history = (ttk.Frame(book) for _ in range(6))
        book.add(self.tab_chains, text="Chains")
        book.add(self.tab_colliders, text="Colliders")
        book.add(self.tab_weights, text="Weights")
        book.add(self.tab_joints, text="Joints")
        book.add(self.tab_view, text="View")
        book.add(self.tab_history, text="History")
        book.bind("<<NotebookTabChanged>>", lambda e: setattr(self.lab, "focus", book.tab(book.select(), "text")))
        self.build_chains()
        self.build_colliders()
        self.build_weights()
        self.build_joints()
        self.build_view()
        self.build_history()
        self.build_bar()

    def slider(self, parent, text, var, lo, hi, step, command=None, fmt="{:.2f}", length=150, label_width=11, expand=False):
        """One kind of slider for the whole tool: the name on the left, the slider, the value on the right."""
        row = ttk.Frame(parent)
        ttk.Label(row, text=text, width=label_width).pack(side="left")
        value = ttk.Label(row, width=7, anchor="e")
        scale = tk.Scale(row, from_=lo, to=hi, resolution=step, orient="horizontal", variable=var, showvalue=False, length=length, sliderlength=14, bd=0, highlightthickness=0,
                         command=(lambda _v: command()) if command else None)
        scale.pack(side="left", fill="x", expand=expand, padx=4)
        value.pack(side="left")

        def show(*_):
            try:
                value.configure(text=fmt.format(float(var.get())))
            except (tk.TclError, ValueError):
                pass
        var.trace_add("write", show)
        show()
        return row, scale

    def entry_row(self, parent, label, var, width=8):
        row = ttk.Frame(parent)
        row.pack(fill="x", pady=1)
        ttk.Label(row, text=label, width=12).pack(side="left")
        e = ttk.Entry(row, textvariable=var, width=width)
        e.pack(side="left")
        return e

    def build_chains(self):
        f = self.tab_chains
        cols = ("n", "joints", "stiff", "drag", "grav", "hits")
        heads = {"n": "#", "joints": "Joints", "stiff": "Stiff", "drag": "Drag", "grav": "Grav", "hits": "Hits", "joint": "Joint", "x": "X", "y": "Y", "z": "Z", "r": "Radius"}
        self.chain_tree = ttk.Treeview(f, columns=cols, show="headings", height=7, selectmode="extended")
        for c, w in zip(cols, (30, 90, 50, 50, 50, 40)):
            self.chain_tree.heading(c, text=heads[c])
            self.chain_tree.column(c, width=w, anchor="w")
        self.chain_tree.pack(fill="x")
        self.chain_tree.bind("<<TreeviewSelect>>", self.on_chain_select)
        self.v_stiff, self.v_drag, self.v_grav, self.v_joints = tk.DoubleVar(), tk.DoubleVar(), tk.DoubleVar(), tk.StringVar()
        self.v_angle = tk.DoubleVar()
        row = ttk.Frame(f)
        row.pack(fill="x", pady=(2, 0))
        ttk.Button(row, text="Select all", command=self.select_all_chains).pack(side="left")
        ttk.Button(row, text="Select same group", command=self.select_group).pack(side="left", padx=4)
        self.multi_label = ttk.Label(f, text="Click a chain. Ctrl+click and Shift+click select many: a change then applies to all of them.", wraplength=410, justify="left")
        self.multi_label.pack(anchor="w", pady=2)
        for label, key, var, lo, hi in (("Stiffness", "stiffness", self.v_stiff, 0, 4.0), ("Drag", "drag", self.v_drag, 0, 1.0), ("Gravity", "gravity", self.v_grav, 0, 20.0), ("Max angle", "max_angle", self.v_angle, 0, 120.0)):
            whole = key == "max_angle"
            row, _ = self.slider(f, label, var, lo, hi, 1.0 if whole else 0.01, lambda k=key: self.on_chain_edit(k), "{:.0f}" if whole else "{:.2f}", length=200)
            row.pack(fill="x", pady=1)
        self.entry_row(f, "Joints", self.v_joints, 24)
        ttk.Button(f, text="Apply joints", command=self.apply_joints).pack(fill="x")
        ttk.Label(f, text="Colliders that the selected chains hit:").pack(anchor="w")
        self.mask_list = tk.Listbox(f, selectmode="multiple", height=5, exportselection=False)
        self.mask_list.pack(fill="x")
        self.mask_list.bind("<<ListboxSelect>>", lambda e: self.on_mask_edit())
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Button(row, text="All", command=lambda: self.set_mask(True)).pack(side="left")
        ttk.Button(row, text="None", command=lambda: self.set_mask(False)).pack(side="left")
        ttk.Button(row, text="New chain", command=self.new_chain).pack(side="left")
        ttk.Button(row, text="Delete", command=self.delete_chain).pack(side="left")
        ttk.Button(row, text="Copy to group", command=self.copy_to_same_root).pack(side="left")
        ttk.Button(f, text="Complete chains (tips and forks)", command=self.complete_chains).pack(fill="x", pady=(4, 0))

    def build_colliders(self):
        f = self.tab_colliders
        cols = ("n", "joint", "x", "y", "z", "r")
        self.col_tree = ttk.Treeview(f, columns=cols, show="headings", height=9, selectmode="extended")
        heads = {"n": "#", "joint": "Joint", "x": "X", "y": "Y", "z": "Z", "r": "Radius"}
        for c, w in zip(cols, (30, 50, 50, 50, 50, 50)):
            self.col_tree.heading(c, text=heads[c])
            self.col_tree.column(c, width=w, anchor="w")
        self.col_tree.pack(fill="x")
        self.col_tree.bind("<<TreeviewSelect>>", self.on_col_select)
        self.col_note = ttk.Label(f, text="", wraplength=410, justify="left")
        self.col_note.pack(anchor="w", pady=2)
        self.scrubs = {}
        top = max(1, self.lab.model.joints - 1)
        for key, label, lo, hi, step, per_pixel, fmt, integer in (("joint", "Joint", 0, top, 1, 0.25, "{:.0f}", True), ("x", "Offset x", -4.0, 4.0, 0.001, 0.002, "{:.3f}", False),
                                                                  ("y", "Offset y", -4.0, 4.0, 0.001, 0.002, "{:.3f}", False), ("z", "Offset z", -4.0, 4.0, 0.001, 0.002, "{:.3f}", False),
                                                                  ("r", "Radius", 0.005, 2.0, 0.001, 0.001, "{:.3f}", False)):
            box = Scrub(f, label, PALETTE, lo, hi, step, per_pixel, fmt, integer, command=lambda new, old, k=key: self.on_col_scrub(k, new, old))
            box.pack(fill="x", pady=1)
            self.scrubs[key] = box
        row = ttk.Frame(f)
        row.pack(fill="x", pady=(6, 0))
        ttk.Button(row, text="New at selected joint", command=self.new_collider).pack(side="left")
        ttk.Button(row, text="Delete", command=self.delete_collider).pack(side="left", padx=4)
        ttk.Button(row, text="Select all", command=lambda: self.col_tree.selection_set(self.col_tree.get_children())).pack(side="left")
        ttk.Label(f, text="Drag a value left or right to change it. Hold Shift for fine steps and Ctrl for coarse steps.\nThe mouse wheel works too. Double click a value to type it.\nJoint and offset are in the rest pose. The sphere follows its joint.", justify="left").pack(anchor="w", pady=6)

    def build_weights(self):
        f = self.tab_weights
        ttk.Label(f, text="Select vertices with a tool of the top bar:\nBox (S): drag a box.  Brush (B): a ball that follows the surface.\nPiece (L): click a lock of hair or a sleeve to take all of it.\nShift adds to the selection. Ctrl takes from it.", justify="left").pack(anchor="w")
        row = ttk.Frame(f)
        row.pack(fill="x", pady=2)
        for text, op in (("Piece", "linked"), ("Grow", "grow"), ("Shrink", "shrink"), ("Invert", "invert"), ("All", "all")):
            ttk.Button(row, text=text, width=7, command=lambda o=op: self.lab.conn.send(("sel_op", o))).pack(side="left", padx=1)
        row = ttk.Frame(f)
        row.pack(fill="x", pady=2)
        ttk.Label(row, text="Show").pack(side="left", padx=(0, 4))
        for text, op in (("Hide selected (H)", "hide"), ("Only selected (I)", "isolate"), ("Show all", "show")):
            ttk.Button(row, text=text, command=lambda o=op: self.show_op(o)).pack(side="left", padx=1)
        self.v_brush = tk.DoubleVar(value=round(self.lab.brush_radius * 100))
        row, _ = self.slider(f, "Brush radius", self.v_brush, 1, 30, 1, lambda: setattr(self.lab, "brush_radius", float(self.v_brush.get()) / 100.0), "{:.0f} cm", length=200, label_width=10)
        row.pack(fill="x")
        self.v_front = tk.BooleanVar(value=True)
        ttk.Checkbutton(f, text="Brush and Piece take only the vertices in front (Ctrl+wheel: brush radius)", variable=self.v_front, command=lambda: setattr(self.lab, "front_only", self.v_front.get())).pack(anchor="w")
        self.v_joint = tk.IntVar(value=0)
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="Joint").pack(side="left", padx=(0, 4))
        ttk.Spinbox(row, from_=0, to=self.lab.model.joints - 1, textvariable=self.v_joint, width=6, command=self.on_joint_spin).pack(side="left")
        self.v_show_weight = tk.BooleanVar(value=False)
        ttk.Checkbutton(row, text="Show weight of joint", variable=self.v_show_weight, command=self.on_show_weight).pack(side="left")
        self.v_amount = tk.DoubleVar(value=1.0)
        row, _ = self.slider(f, "Amount", self.v_amount, 0.05, 1.0, 0.05, None, "{:.2f}", length=200)
        row.pack(fill="x", pady=2)
        self.sel_label = ttk.Label(f, text="0 vertices selected")
        self.sel_label.pack(anchor="w")
        ttk.Button(f, text="Give the amount to the joint", command=self.give_weight).pack(fill="x")
        ttk.Button(f, text="Undo the last edit", command=self.undo_weight).pack(fill="x")
        ttk.Button(f, text="Clear selection", command=self.clear_selection).pack(fill="x")
        ttk.Button(f, text="Make the selection swing (new joints and chain)", command=self.rig_selection).pack(fill="x")
        ttk.Label(f, text="A vertex keeps its 4 strongest joints.\nThe weights are made to sum to 1 when you save.", justify="left").pack(anchor="w")

    def build_joints(self):
        f = self.tab_joints
        self.joint_tree = ttk.Treeview(f, show="tree", height=30, selectmode="browse")
        self.joint_tree.pack(fill="both", expand=True)
        self.joint_tree.bind("<<TreeviewSelect>>", self.on_joint_tree)
        row = ttk.Frame(f)
        row.pack(fill="x", pady=(4, 0))
        ttk.Button(row, text="Add child joint...", command=self.add_joint).pack(side="left")
        ttk.Button(row, text="Remove joint...", command=self.remove_joint).pack(side="left", padx=4)
        ttk.Label(f, text="The game allows 256 joints. These two buttons write the model files at once\n(a backup is made first) and the model opens again.", justify="left").pack(anchor="w", pady=4)

    TOOLS = (("orbit", "Orbit"), ("select", "Box"), ("brush", "Brush"), ("linked", "Piece"), ("pick joint", "Pick joint"), ("move collider", "Move collider"))

    def build_view(self):
        """What the picture shows and how opaque each part is."""
        f = self.tab_view
        self.view_vars = {}
        rows = (("Model", "show_model", "model_opacity"), ("Colliders", "show_colliders", "collider_opacity"), ("Chains", "show_chains", "chain_opacity"), ("Skeleton bones", "show_bones", "bones_opacity"))
        for label, show, opacity in rows:
            box = ttk.LabelFrame(f, text=label, padding=(8, 4))
            box.pack(fill="x", padx=6, pady=4)
            shown = tk.BooleanVar(value=getattr(self.lab, show))
            level = tk.DoubleVar(value=int(round(100 * getattr(self.lab, opacity))))
            self.view_vars[show], self.view_vars[opacity] = shown, level
            ttk.Checkbutton(box, text="Show", variable=shown, command=lambda k=show, v=shown: setattr(self.lab, k, v.get())).pack(side="left")
            row, _ = self.slider(box, "Opacity", level, 0, 100, 5, lambda k=opacity, v=level: setattr(self.lab, k, float(v.get()) / 100.0), "{:.0f}%", length=170, label_width=8)
            row.pack(side="left", fill="x", expand=True, padx=(12, 0))
        box = ttk.LabelFrame(f, text="Other", padding=(8, 4))
        box.pack(fill="x", padx=6, pady=4)
        for text, key in (("Selected joint ring", "show_joint"), ("Show only the selected chain", "only_selected_chain"), ("Show only the colliders of the selected chain", "only_chain_colliders"), ("Colliders show through the model (x-ray)", "collider_xray")):
            var = tk.BooleanVar(value=getattr(self.lab, key))
            self.view_vars[key] = var
            ttk.Checkbutton(box, text=text, variable=var, command=lambda k=key, v=var: setattr(self.lab, k, v.get())).pack(anchor="w")
        box = ttk.LabelFrame(f, text="Slice (show only a part of the model)", padding=(8, 4))
        box.pack(fill="x", padx=6, pady=4)
        row = ttk.Frame(box)
        row.pack(fill="x")
        ttk.Label(row, text="Cut along", width=11).pack(side="left")
        self.v_slice_axis = tk.StringVar(value="Off")
        axis = ttk.Combobox(row, textvariable=self.v_slice_axis, values=("Off", "Left-right", "Up-down", "Front-back", "Camera depth"), state="readonly", width=14)
        axis.pack(side="left")
        axis.bind("<<ComboboxSelected>>", lambda e: setattr(self.lab, "slice_axis", self.v_slice_axis.get()))
        self.v_slice_lo, self.v_slice_hi = tk.DoubleVar(value=-100), tk.DoubleVar(value=100)
        for text, var, key in (("From", self.v_slice_lo, "slice_lo"), ("To", self.v_slice_hi, "slice_hi")):
            row, _ = self.slider(box, text, var, -100, 100, 1, lambda k=key, v=var: setattr(self.lab, k, float(v.get())), "{:.0f} cm", length=170, label_width=11)
            row.pack(fill="x")
        ttk.Label(box, text="The numbers are the distance from the middle of the body.\n Camera depth cuts from the front of the picture, so you see inside.", justify="left").pack(anchor="w")
        box = ttk.LabelFrame(f, text="Parts (the files of the model)", padding=(8, 4))
        box.pack(fill="x", padx=6, pady=4)
        self.part_vars = []
        for i, part in enumerate(self.lab.model.parts):
            var = tk.BooleanVar(value=True)
            self.part_vars.append(var)
            ttk.Checkbutton(box, text=part.path.stem, variable=var, command=lambda i=i, v=var: self.lab.conn.send(("part", i, v.get()))).pack(side="left", padx=4)
        ttk.Button(f, text="Reset these settings", command=self.reset_view_settings).pack(fill="x", padx=6, pady=6)

    def reset_view_settings(self):
        defaults = {"show_model": True, "model_opacity": 1.0, "show_colliders": True, "collider_opacity": 1.0, "show_chains": True, "chain_opacity": 1.0, "show_bones": False, "bones_opacity": 0.4,
                    "show_joint": True, "only_selected_chain": False, "only_chain_colliders": False, "collider_xray": True}
        for key, value in defaults.items():
            setattr(self.lab, key, value)
            var = self.view_vars[key]
            var.set(int(round(100 * value)) if key.endswith("opacity") else value)

    def build_history(self):
        """The list of edits (click one to go there) and the backups."""
        f = self.tab_history
        row = ttk.Frame(f)
        row.pack(fill="x", padx=6, pady=(6, 2))
        ttk.Button(row, text="Undo", command=self.lab.undo_weights).pack(side="left")
        ttk.Button(row, text="Redo", command=self.lab.redo).pack(side="left", padx=4)
        ttk.Label(f, text="Edits. Click one to go to that state.\n* marks the state that you saved.").pack(anchor="w", padx=6)
        self.hist_list = tk.Listbox(f, height=14, exportselection=False, activestyle="none")
        self.hist_list.pack(fill="x", padx=6)
        self.hist_list.bind("<<ListboxSelect>>", self.on_history_click)
        self.hist_busy = False
        ttk.Separator(f).pack(fill="x", pady=8, padx=6)
        ttk.Label(f, text="Backups of this model").pack(anchor="w", padx=6)
        self.backup_list = tk.Listbox(f, height=6, exportselection=False)
        self.backup_list.pack(fill="x", padx=6)
        self.backups = []
        row = ttk.Frame(f)
        row.pack(fill="x", padx=6, pady=4)
        ttk.Button(row, text="Back up now", command=lambda: self.conn.send(("backup_now",))).pack(side="left")
        ttk.Button(row, text="Refresh list", command=lambda: self.conn.send(("list_backups",))).pack(side="left", padx=4)
        ttk.Button(row, text="Restore selected", command=self.restore_backup).pack(side="left")
        row = ttk.Frame(f)
        row.pack(fill="x", padx=6)
        ttk.Label(row, text="Back up every").pack(side="left")
        self.v_backup = tk.StringVar(value="3")
        spin = ttk.Spinbox(row, from_=0, to=60, width=4, textvariable=self.v_backup, command=self.on_backup_minutes)
        spin.pack(side="left", padx=4)
        spin.bind("<Return>", lambda e: self.on_backup_minutes())
        ttk.Label(row, text="minutes (0 turns it off)").pack(side="left")
        ttk.Label(f, text="A backup is a copy of the whole model folder state.\nIt is made only when something changed. The tool keeps the last 20.\nTo go back, restore one. The restore is an edit too: you can undo it.", justify="left").pack(anchor="w", padx=6, pady=6)

    def show_history(self, labels, index, saved):
        self.hist_busy = True
        self.hist_list.delete(0, "end")
        for i, text in enumerate(labels):
            self.hist_list.insert("end", f"{'*' if i == saved else ' '} {i:3d}  {text}")
        self.hist_list.selection_clear(0, "end")
        self.hist_list.selection_set(index)
        self.hist_list.see(index)
        self.hist_busy = False

    def on_history_click(self, _e):
        if self.hist_busy or not self.hist_list.curselection():
            return
        self.lab.jump(self.hist_list.curselection()[0])

    def show_backups(self, items):
        self.backups = items
        self.backup_list.delete(0, "end")
        for _path, text in items:
            self.backup_list.insert("end", text)

    def restore_backup(self):
        sel = self.backup_list.curselection()
        if not sel:
            messagebox.showinfo("Restore a backup", "Click a backup in the list first. Use Refresh list if the list is empty.")
            return
        path, text = self.backups[sel[0]]
        if messagebox.askyesno("Restore a backup", f"Go back to the backup of {text}?\nThis is an edit. You can undo it."):
            self.conn.send(("restore_backup", path))

    def on_backup_minutes(self):
        try:
            minutes = max(0.0, float(self.v_backup.get()))
        except ValueError:
            return
        self.lab.conn.send(("set", {"backup_minutes": minutes}))

    def build_bar(self):
        """Top bar: tool, view, draw mode, Save. Bottom bar: playback, motion, speed, flags. Last row: the status."""
        top = ttk.Frame(self.root, padding=(4, 3))
        top.grid(row=0, column=0, columnspan=2, sticky="we")
        ttk.Label(top, text="Tool").pack(side="left", padx=(0, 4))
        for value, text in self.TOOLS:
            ttk.Radiobutton(top, text=text, value=value, variable=self.tool, style="Toolbutton", command=self.send_tool).pack(side="left", padx=1)
        ttk.Separator(top, orient="vertical").pack(side="left", fill="y", padx=8)
        ttk.Label(top, text="View").pack(side="left", padx=(0, 4))
        for text, az, el in (("Side", 90, 0), ("Front", 0, 0), ("Back", 180, 0), ("Top", 90, 85)):
            ttk.Button(top, text=text, command=lambda a=az, e=el: self.set_view(a, e)).pack(side="left", padx=1)
        ttk.Separator(top, orient="vertical").pack(side="left", fill="y", padx=8)
        ttk.Label(top, text="Draw").pack(side="left", padx=(0, 4))
        self.v_draw = tk.StringVar(value="points")
        for value in ("points", "solid", "textured"):
            ttk.Radiobutton(top, text=value.capitalize(), value=value, variable=self.v_draw, style="Toolbutton", command=lambda: setattr(self.lab, "draw_mode", self.v_draw.get())).pack(side="left", padx=1)
        # The file and edit buttons are on the right. Their keys (Ctrl+S, Ctrl+O, Ctrl+Z, Ctrl+Y) are in the README.
        ttk.Button(top, text="Save", width=6, command=self.save).pack(side="right")
        ttk.Button(top, text="Open...", width=8, command=self.open_other).pack(side="right", padx=4)
        ttk.Separator(top, orient="vertical").pack(side="right", fill="y", padx=8)
        ttk.Button(top, text="Redo", width=6, command=self.lab.redo).pack(side="right")
        ttk.Button(top, text="Undo", width=6, command=self.lab.undo_weights).pack(side="right", padx=4)

        bottom = ttk.Frame(self.root, padding=(4, 3))
        bottom.grid(row=2, column=0, columnspan=2, sticky="we")
        # Row 1: the playback and the position in the animation.
        bar = ttk.Frame(bottom)
        bar.pack(fill="x")
        self.v_play = tk.StringVar(value="Pause")
        ttk.Button(bar, textvariable=self.v_play, width=8, command=self.toggle_play).pack(side="left")
        ttk.Button(bar, text="Step", width=6, command=lambda: self.step_once()).pack(side="left", padx=4)
        ttk.Button(bar, text="Restart", width=8, command=self.restart).pack(side="left")
        self.v_pos = tk.DoubleVar(value=0.0)
        row, self.pos_scale = self.slider(bar, "Position", self.v_pos, 0.0, POSITION_MAX, 0.05, None, "{:.2f} s", length=300, label_width=11, expand=True)
        row.pack(side="left", fill="x", expand=True, padx=(14, 0))
        self.scrubbing = False
        self.pos_scale.bind("<ButtonPress-1>", lambda e: setattr(self, "scrubbing", True))
        self.pos_scale.bind("<ButtonRelease-1>", self.on_scrub_end)
        self.pos_scale.bind("<B1-Motion>", lambda e: self.lab.seek(float(self.v_pos.get())))
        # Row 2: the settings of the motion.
        bar = ttk.Frame(bottom)
        bar.pack(fill="x", pady=(4, 0))
        ttk.Label(bar, text="Motion").pack(side="left", padx=(0, 4))
        self.v_motion = tk.StringVar(value=self.lab.motion)
        box = ttk.Combobox(bar, textvariable=self.v_motion, values=ls.MOTIONS, width=16, state="readonly")
        box.pack(side="left")
        box.bind("<<ComboboxSelected>>", lambda e: self.set_motion())
        self.v_speed = tk.DoubleVar(value=self.lab.speed)
        row, _ = self.slider(bar, "Body speed", self.v_speed, 1, 14, 0.5, self.set_speed, "{:.1f}", length=130)
        row.pack(side="left", padx=(16, 0))
        self.v_time = tk.DoubleVar(value=1.0)
        row, _ = self.slider(bar, "Time scale", self.v_time, 0.05, 1.5, 0.05, self.set_time, "{:.2f}x", length=130)
        row.pack(side="left", padx=(16, 0))
        for factor in (1.0, 0.5, 0.25, 0.1):
            ttk.Button(bar, text=f"{factor:g}x", width=5, command=lambda f=factor: self.set_time(f)).pack(side="left", padx=1)
        self.v_floor = tk.BooleanVar(value=True)
        self.v_back = tk.BooleanVar(value=False)
        self.v_freeze = tk.BooleanVar(value=False)
        ttk.Checkbutton(bar, text="Freeze body (F)", variable=self.v_freeze, command=lambda: setattr(self.lab, "freeze_body", self.v_freeze.get())).pack(side="left", padx=(16, 0))
        ttk.Checkbutton(bar, text="Floor", variable=self.v_floor, command=self.set_flags).pack(side="left", padx=(8, 0))
        ttk.Checkbutton(bar, text="Face -z", variable=self.v_back, command=self.set_flags).pack(side="left", padx=8)
        self.status = ttk.Label(self.root, text="", relief="sunken", anchor="w", padding=(6, 2))
        self.status.grid(row=3, column=0, columnspan=2, sticky="we")
        self.root.bind_all("<KeyPress>", self.on_key)
        self.root.bind_all("<Control-s>", lambda e: self.save())
        self.root.bind_all("<Control-z>", lambda e: self.lab.undo_weights())
        self.root.bind_all("<Control-y>", lambda e: self.lab.redo())
        self.root.bind_all("<Control-Shift-Z>", lambda e: self.lab.redo())
        self.root.bind_all("<Control-o>", lambda e: self.open_other())

    def set_time(self, value=None):
        """The speed of the simulation, as a part of real time. The step of the physics stays the same, only fewer steps run each second."""
        if value is not None:
            self.v_time.set(value)
        self.lab.timescale = float(self.v_time.get())

    def on_scrub_end(self, _e):
        self.lab.seek(float(self.v_pos.get()))
        self.scrubbing = False

    def open_other(self):
        """Open another model. The new window starts as a new program, and this one closes."""
        if not messagebox.askyesno("Open another model", "Close this model and open another one?\nChanges that you did not save are lost."):
            return
        subprocess.Popen([sys.executable, "-P", str(ls.HERE / "lab.py")], cwd=str(ls.ROOT))
        self.close()

    def send_tool(self):
        self.lab.send_tool(self.tool.get())

    def on_key(self, e):
        """Shortcuts. They do nothing while a text field has the focus."""
        if e.widget.winfo_class() in ("TEntry", "Entry", "TSpinbox", "Spinbox", "TCombobox", "Text", "Listbox"):
            return
        key = e.keysym.lower()
        views = {"1": (90, 0), "2": (0, 0), "3": (180, 0), "4": (90, 85)}
        tools = {"o": "orbit", "s": "select", "b": "brush", "l": "linked", "j": "pick joint", "m": "move collider"}
        if key == "space":
            self.toggle_play()
        elif key == "r":
            self.restart()
        elif key == "h":
            self.show_op("hide")
        elif key == "i":
            self.show_op("isolate")
        elif key == "f":
            self.v_freeze.set(not self.v_freeze.get())
            self.lab.freeze_body = self.v_freeze.get()
        elif key in ("bracketleft", "bracketright"):
            steps = [0.05, 0.1, 0.25, 0.5, 1.0, 1.5]
            now = float(self.v_time.get())
            nearest = min(range(len(steps)), key=lambda i: abs(steps[i] - now))
            self.set_time(steps[max(0, min(len(steps) - 1, nearest + (1 if key == "bracketright" else -1)))])
        elif key == "period":
            self.step_once()
        elif key in views:
            self.set_view(*views[key])
        elif key in tools:
            self.tool.set(tools[key])
            self.send_tool()

    # ---- the picture inside this window, same process and same thread ----
    def start_embedded(self):
        import lab_view
        self.holder = tk.Frame(self.root, width=640, height=480, bg="#181818")
        self.holder.grid(row=1, column=0, sticky="nsew")
        self.root.update()
        self.viewer = lab_view.Viewer(self.embed_folder, self.embed_conn, parent=self.holder.winfo_id())
        self.holder.bind("<Configure>", lambda e: self.viewer.resize(e.width, e.height))
        self.viewer.resize(self.holder.winfo_width(), self.holder.winfo_height())
        self.pump()

    def pump(self):
        if self.viewer.frame():
            self.root.after(1, self.pump)
        else:
            self.viewer.close()
            self.root.destroy()

    # ---- the loop ----
    def tick(self):
        """Read what the viewer says. The panel does no drawing, so this is cheap."""
        try:
            while self.conn.poll():
                self.on_message(self.conn.recv())
        except (EOFError, OSError):
            self.root.destroy()
            return
        self.root.after(30, self.tick)

    def on_message(self, msg):
        name = msg[0]
        if name == "status":
            _, self.lab.t, self.lab.worst, self.lab.error = msg
            bad = ", ".join(f"{i}:{w:.3f}" for i, w in sorted(self.lab.worst.items()) if w > 0.003)
            err = f"  FILE REFUSED: {self.lab.error}" if self.lab.error else ""
            if not self.scrubbing:
                self.v_pos.set(min(self.lab.t, POSITION_MAX))
            note = f"     {self.note}" if time.time() < self.note_until else ""
            self.status.configure(text=f"Time {self.lab.t:5.2f} s     Deepest hit: {bad or 'none'}{err}{note}")
        elif name == "joint":
            self.select_joint(msg[1])
        elif name == "collider":
            self.col_tree.selection_set(str(msg[1]))
        elif name == "colliders":
            self.lab.model.colliders[:] = msg[1]
            self.refresh_colliders(msg[2])
            self.refresh_chains(self.current())
            self.on_col_select(None)
        elif name == "parts_shown":
            for var in self.part_vars:
                var.set(True)
        elif name == "reload":
            subprocess.Popen([sys.executable, "-P", str(ls.HERE / "lab.py"), msg[1]], cwd=str(ls.ROOT))
            self.close()
        elif name == "skeleton_error":
            messagebox.showerror("Joint", msg[1] + "\nNothing was changed.")
        elif name == "brush":
            self.v_brush.set(round(msg[1] * 100))
        elif name == "selected":
            self.sel_label.configure(text=f"{msg[1]} vertices selected")
        elif name == "saved":
            if msg[1]:
                messagebox.showerror("Save", f"The game would refuse this model:\n{msg[1]}\nNothing was written.")
            else:
                messagebox.showinfo("Save", "Saved to every part. The first save of a part also made a copy named NAME.csm.bak.")
        elif name == "history":
            self.show_history(msg[1], msg[2], msg[3])
        elif name == "restored":
            self.lab.model.chains[:] = msg[1]
            self.lab.model.colliders[:] = msg[2]
            keep = self.current()
            self.refresh_chains(keep)
            self.refresh_colliders(self.lab.selected_collider)
            self.on_chain_select(None)
            self.on_col_select(None)
        elif name == "backups":
            self.show_backups(msg[1])
        elif name == "note":
            self.note, self.note_until = msg[1], time.time() + 6.0
        elif name == "closed":
            self.root.destroy()

    def close(self):
        try:
            self.conn.send(("quit",))
        except (OSError, BrokenPipeError):
            pass
        self.root.destroy()

    def step_once(self):
        self.playing = False
        self.v_play.set("Play")
        self.lab.play(False)
        self.lab.advance(1.0 / 60.0)

    def toggle_play(self):
        self.playing = not self.playing
        self.v_play.set("Pause" if self.playing else "Play")
        self.lab.play(self.playing)

    def restart(self):
        self.lab.reset()

    def set_motion(self):
        self.lab.motion = self.v_motion.get()
        self.lab.reset()

    def set_speed(self):
        self.lab.speed = float(self.v_speed.get())

    def set_flags(self):
        self.lab.use_floor = self.v_floor.get()
        self.lab.forward = -1.0 if self.v_back.get() else 1.0
        self.lab.reset()

    def set_view(self, az, el):
        self.lab.set_view(az, el)

    # ---- joints and weights ----
    def select_joint(self, j):
        self.lab.selected_joint = j
        self.v_joint.set(j)
        if self.joint_tree.exists(str(j)):
            self.joint_tree.selection_set(str(j))
            self.joint_tree.see(str(j))

    def on_joint_spin(self):
        self.select_joint(int(self.v_joint.get()))

    def on_joint_tree(self, _e):
        sel = self.joint_tree.selection()
        if sel:
            self.lab.selected_joint = int(sel[0])
            self.v_joint.set(int(sel[0]))

    def selected_joint_text(self):
        j = int(self.lab.selected_joint)
        return j, self.lab.model.joint_label(j)

    def rig_selection(self):
        if messagebox.askyesno("Make the selection swing", "For each piece in the selection: new joints along it, the weights of its vertices spread over them, and a chain that hangs from the joint that held it (the head, for hair).\nUse it on a strand that has no joint of its own.\nThis writes the model files now. The edits that you did not save are saved too.\nA backup is made first, and the model opens again."):
            self.lab.conn.send(("skeleton", "rig"))

    def complete_chains(self):
        if messagebox.askyesno("Complete chains", "Put the joints that hang under a chain, and are in no chain, into a chain:\n- a joint at the tip goes to the end of the chain;\n- a joint at a fork gets a chain of its own (its parent becomes the first joint of the chain above, and it stays where it is at rest).\nThis writes the model files now. The edits that you did not save are saved too.\nA backup is made first, and the model opens again."):
            self.lab.conn.send(("skeleton", "complete"))

    def add_joint(self):
        """Ask for the name and the place, then let the picture process write the files."""
        j, label = self.selected_joint_text()
        if self.lab.model.joints >= 128:
            messagebox.showinfo("Add child joint", "The model has 256 joints, the most that the game allows.\nRemove a joint that does nothing first (select it, then Remove joint).")
            return
        win = tk.Toplevel(self.root)
        win.title("Add child joint")
        win.transient(self.root)
        win.configure(bg=PALETTE["bg"])
        box = ttk.Frame(win, padding=10)
        box.pack()
        ttk.Label(box, text=f"The new joint is a child of joint {label}.\nIts place is the distance from the parent, in centimeters.", justify="left").grid(row=0, column=0, columnspan=2, sticky="w", pady=(0, 6))
        fields = {}
        for r, (key, text, start) in enumerate((("name", "Name", "ahoge"), ("x", "Right (x)", "0"), ("y", "Up (y)", "5"), ("z", "Forward (z)", "0")), start=1):
            ttk.Label(box, text=text).grid(row=r, column=0, sticky="w", pady=1)
            var = tk.StringVar(value=start)
            ttk.Entry(box, textvariable=var, width=18).grid(row=r, column=1, pady=1)
            fields[key] = var
        result = {}

        def ok():
            try:
                result["place"] = [float(fields[k].get().replace(",", ".")) / 100.0 for k in "xyz"]
            except ValueError:
                messagebox.showerror("Add child joint", "The place needs numbers.", parent=win)
                return
            result["name"] = fields["name"].get()
            win.destroy()

        row = ttk.Frame(box)
        row.grid(row=5, column=0, columnspan=2, pady=(8, 0), sticky="e")
        ttk.Button(row, text="Add", command=ok).pack(side="left", padx=2)
        ttk.Button(row, text="Cancel", command=win.destroy).pack(side="left")
        win.grab_set()
        self.root.wait_window(win)
        if "place" not in result:
            return
        if messagebox.askyesno("Add child joint", "This writes the model files now. The edits that you did not save are saved too.\nA backup is made first, and the model opens again.\nGo on?"):
            self.lab.conn.send(("skeleton", "add", j, result["place"], result["name"]))

    def remove_joint(self):
        j, label = self.selected_joint_text()
        if messagebox.askyesno("Remove joint", f"Remove joint {label}?\nThe vertices that it moves follow its parent. Its children and colliders move to the parent.\nThis writes the model files now. The edits that you did not save are saved too.\nA backup is made first, and the model opens again."):
            self.lab.conn.send(("skeleton", "remove", j))

    def on_show_weight(self):
        self.lab.show_weight = self.v_show_weight.get()

    def give_weight(self):
        self.lab.assign(None, int(self.v_joint.get()), float(self.v_amount.get()))

    def undo_weight(self):
        self.lab.undo_weights()

    def show_op(self, op):
        self.lab.conn.send(("show_op", op))

    def clear_selection(self):
        self.lab.clear_selection()

    def refresh_joints(self):
        m = self.lab.model
        self.joint_tree.delete(*self.joint_tree.get_children())
        for j in range(m.joints):
            self.joint_tree.insert("" if m.parent[j] < 0 else str(m.parent[j]), "end", iid=str(j), text=m.joint_label(j), open=j < 12)

    # ---- chains ----
    def chain_row(self, i, c):
        m = self.lab.model
        return (i, m.names.get(c["joints"][1], "") or "-".join(map(str, c["joints"])), f"{c['stiffness']:.2f}", f"{c['drag']:.2f}", f"{c['gravity']:.1f}", bin(c["mask"]).count("1"))

    def refresh_chains(self, keep=None):
        """Show the chains in the list. When the number of chains is the same, the rows change in place, so the selection of many chains stays."""
        m = self.lab.model
        tree = self.chain_tree
        if len(tree.get_children()) == len(m.chains):
            for i, c in enumerate(m.chains):
                tree.item(str(i), values=self.chain_row(i, c))
            if keep is not None and not tree.selection() and tree.exists(str(keep)):
                tree.selection_set(str(keep))
            return
        old = self.chain_ids()
        tree.delete(*tree.get_children())
        for i, c in enumerate(m.chains):
            tree.insert("", "end", iid=str(i), values=self.chain_row(i, c))
        pick = [keep] if keep is not None else [i for i in old if i < len(m.chains)]
        tree.selection_set([str(i) for i in pick if tree.exists(str(i))])

    def current(self):
        """The first selected chain."""
        ids = self.chain_ids()
        return ids[0] if ids else None

    def chain_ids(self):
        return sorted(int(x) for x in self.chain_tree.selection())

    def select_all_chains(self):
        self.chain_tree.selection_set(self.chain_tree.get_children())

    def select_group(self):
        """Select the chains that start at the same pivot as the first selected chain (the strands of one lock of hair)."""
        i = self.current()
        if i is None:
            return
        pivot = self.lab.model.chains[i]["joints"][0]
        self.chain_tree.selection_set([str(n) for n, c in enumerate(self.lab.model.chains) if c["joints"][0] == pivot])

    def on_chain_select(self, _e):
        ids = self.chain_ids()
        self.lab.selected_chains = ids
        self.lab.selected_chain = ids[0] if ids else None
        self.multi_label.configure(text=f"{len(ids)} chains selected. A change applies to all of them." if len(ids) > 1 else "Click a chain. Ctrl+click and Shift+click select many: a change then applies to all of them.")
        if not ids:
            return
        c = self.lab.model.chains[ids[0]]
        self.busy = True
        self.v_stiff.set(c["stiffness"])
        self.v_drag.set(c["drag"])
        self.v_grav.set(c["gravity"])
        self.v_angle.set(c.get("max_angle", 0.0))
        self.v_joints.set(",".join(map(str, c["joints"])))
        self.mask_list.delete(0, "end")
        for k, cl in enumerate(self.lab.model.colliders):
            self.mask_list.insert("end", f"{k}: {self.lab.model.joint_label(cl['joint'])} r {cl['radius']:.3f}")
            if (c["mask"] >> k) & 1:
                self.mask_list.selection_set(k)
        self.busy = False

    def on_chain_edit(self, key):
        """One slider changed. Only this value goes to every selected chain, so the other values of each chain stay as they are."""
        ids = self.chain_ids()
        if not ids or self.busy:
            return
        var = {"stiffness": self.v_stiff, "drag": self.v_drag, "gravity": self.v_grav, "max_angle": self.v_angle}[key]
        value = float(var.get())
        if key == "max_angle" and value < 5.0:
            value = 0.0
        for i in ids:
            self.lab.model.chains[i][key] = value
        self.changed_spring(ids[0], label=f"Chain {self.chain_name(ids)}: {key.replace('_', ' ')}")

    @staticmethod
    def chain_name(ids):
        return str(ids[0]) if len(ids) == 1 else f"{ids[0]} and {len(ids) - 1} more"

    def on_mask_edit(self):
        ids = self.chain_ids()
        if not ids or self.busy:
            return
        mask = 0
        for k in self.mask_list.curselection():
            mask |= 1 << k
        for i in ids:
            self.lab.model.chains[i]["mask"] = mask
        self.changed_spring(ids[0], label=f"Chain {self.chain_name(ids)}: colliders")

    def set_mask(self, on):
        ids = self.chain_ids()
        if not ids:
            return
        n = len(self.lab.model.colliders)
        for i in ids:
            self.lab.model.chains[i]["mask"] = (1 << n) - 1 if on else 0
        self.changed_spring(ids[0], label=f"Chain {self.chain_name(ids)}: {'all' if on else 'no'} colliders")
        self.on_chain_select(None)

    def apply_joints(self):
        ids = self.chain_ids()
        if not ids:
            return
        if len(ids) > 1:
            messagebox.showinfo("Joints", "The joints are different for each chain. Select one chain to change its joints.")
            return
        i = ids[0]
        try:
            joints = [int(x) for x in self.v_joints.get().replace(" ", "").split(",") if x != ""]
        except ValueError:
            messagebox.showerror("Joints", "Write the joint numbers with commas. Example: 40,52,74")
            return
        self.lab.model.chains[i]["joints"] = joints
        self.changed_spring(i, label=f"Chain {i}: joints")

    def new_chain(self):
        m = self.lab.model
        j = self.lab.selected_joint
        kids = [k for k in range(m.joints) if m.parent[k] == j]
        joints = [j]
        while kids and len(joints) < 4:
            joints.append(kids[0])
            kids = [k for k in range(m.joints) if m.parent[k] == joints[-1]]
        if len(joints) < 2:
            messagebox.showinfo("New chain", "The selected joint has no child. Pick a joint that has children, or write the joints by hand.")
            return
        m.chains.append({"joints": joints, "stiffness": 0.5, "drag": 0.2, "gravity": 2.0, "mask": 0, "max_angle": 0.0})
        self.changed_spring(len(m.chains) - 1, structure=True, label="New chain")

    def delete_chain(self):
        ids = self.chain_ids()
        if not ids:
            return
        for i in reversed(ids):
            del self.lab.model.chains[i]
        self.lab.selected_chain, self.lab.selected_chains = None, []
        self.changed_spring(None, structure=True, label=f"Delete chain {self.chain_name(ids)}")

    def copy_to_same_root(self):
        """Give the values and the mask of this chain to every chain that starts at the same pivot and is named by the same bone group (same pivot)."""
        i = self.current()
        if i is None:
            return
        m = self.lab.model
        src = m.chains[i]
        for c in m.chains:
            if c is not src and c["joints"][0] == src["joints"][0]:
                c.update(stiffness=src["stiffness"], drag=src["drag"], gravity=src["gravity"], mask=src["mask"], max_angle=src.get("max_angle", 0.0))
        self.changed_spring(i, label=f"Chain {i}: copy to group")

    def changed_spring(self, keep, structure=False, label="Edit chains"):
        self.lab.model.dirty_spring = True
        self.lab.rebuild(label)
        self.refresh_chains(keep)

    # ---- colliders ----
    def refresh_colliders(self, keep=None):
        self.col_tree.delete(*self.col_tree.get_children())
        for k, c in enumerate(self.lab.model.colliders):
            self.col_tree.insert("", "end", iid=str(k), values=(k, c["joint"], *(f"{v:.3f}" for v in c["offset"]), f"{c['radius']:.3f}"))
        if keep is not None and self.col_tree.exists(str(keep)):
            self.col_tree.selection_set(str(keep))

    def col_ids(self):
        return sorted(int(x) for x in self.col_tree.selection())

    def on_col_select(self, _e):
        ids = self.col_ids()
        if not ids:
            return
        self.lab.selected_collider = ids[0]
        c = self.lab.model.colliders[ids[0]]
        self.scrubs["joint"].set(c["joint"])
        for name, v in zip("xyz", c["offset"]):
            self.scrubs[name].set(v)
        self.scrubs["r"].set(c["radius"])
        self.col_note.configure(text=f"{len(ids)} colliders selected. A change moves the offsets and the radius of all of them by the same amount." if len(ids) > 1 else "")

    def on_col_scrub(self, key, new, old):
        """A value was dragged. For one collider the value is exact. For many colliders every one gets the same change, so they keep their places relative to each other. A joint is the same joint for all."""
        ids = self.col_ids()
        if not ids:
            return
        for k in ids:
            c = self.lab.model.colliders[k]
            if key == "joint":
                c["joint"] = int(new)
            elif key == "r":
                c["radius"] = new if len(ids) == 1 else max(0.005, c["radius"] + (new - old))
            else:
                n = "xyz".index(key)
                offset = list(c["offset"])
                offset[n] = new if len(ids) == 1 else max(-4.0, min(4.0, offset[n] + (new - old)))
                c["offset"] = offset
        self.update_collider_rows()
        self.lab.model.dirty_spring = True
        self.lab.rebuild(f"Collider {ids[0] if len(ids) == 1 else str(ids[0]) + ' and ' + str(len(ids) - 1) + ' more'}: {'joint' if key == 'joint' else 'radius' if key == 'r' else 'offset ' + key}")

    def update_collider_rows(self):
        """Change the numbers in the list in place. A new list in the middle of a drag would lose the selection."""
        for k, c in enumerate(self.lab.model.colliders):
            if self.col_tree.exists(str(k)):
                self.col_tree.item(str(k), values=(k, c["joint"], *(f"{v:.3f}" for v in c["offset"]), f"{c['radius']:.3f}"))

    def new_collider(self):
        m = self.lab.model
        if len(m.colliders) >= 32:
            messagebox.showinfo("Colliders", "A model has at most 32 colliders.")
            return
        m.colliders.append({"joint": self.lab.selected_joint, "offset": [0.0, 0.0, 0.0], "radius": 0.08})
        self.after_collider_change(len(m.colliders) - 1, "New collider")

    def delete_collider(self):
        ids = self.col_ids()
        if not ids:
            return
        for k in reversed(ids):
            self.lab.model.remove_collider(k)
        self.lab.selected_collider = None
        self.after_collider_change(None, f"Delete {len(ids)} collider{'s' if len(ids) > 1 else ''}")

    def after_collider_change(self, keep, label="Edit colliders"):
        self.lab.model.dirty_spring = True
        self.lab.rebuild(label)
        self.refresh_colliders(keep)
        self.refresh_chains(self.current())
        self.on_chain_select(None)

    # ---- save ----
    def save(self):
        self.lab.save()

    def run(self):
        self.root.mainloop()


def run_embedded(folder):
    """The default. One window, one process, one thread: Tk and the OpenGL picture share the loop."""
    ctx = multiprocessing.get_context("spawn")
    mine, theirs = ctx.Pipe()
    App.embed_conn = theirs
    App(RemoteLab(folder, mine), mine, embed_folder=folder).run()


def run(folder):
    """Start the picture process, then the panel in this process."""
    import lab_view
    ctx = multiprocessing.get_context("spawn")
    mine, theirs = ctx.Pipe()
    viewer = ctx.Process(target=lab_view.main, args=(folder, theirs), daemon=True)
    viewer.start()
    App(RemoteLab(folder, mine), mine).run()
    viewer.join(timeout=2)
    if viewer.is_alive():
        viewer.terminate()
