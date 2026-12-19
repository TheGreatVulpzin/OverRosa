"""The window of the spring lab (tkinter). The logic is in lab.py, lab_model.py and lab_sim.py."""
import tkinter as tk
from tkinter import messagebox, ttk

import numpy as np
from PIL import ImageTk

import lab_sim as ls
from lab import IMAGE


class App:
    def __init__(self, lab):
        self.lab = lab
        self.root = tk.Tk()
        self.root.title("Spring lab")
        self.playing = True
        self.tool = tk.StringVar(value="orbit")
        self.drag = None
        self.box = None
        self.selection = np.zeros(0, int)
        self.busy = False
        self.build()
        self.refresh_chains()
        self.refresh_colliders()
        self.refresh_joints()
        self.tick()

    # ---- layout ----
    def build(self):
        r = self.root
        left = ttk.Frame(r)
        left.grid(row=0, column=0, sticky="ns")
        self.canvas = tk.Canvas(r, width=IMAGE, height=IMAGE, bg="#181818", highlightthickness=0)
        self.canvas.grid(row=0, column=1)
        self.canvas.bind("<ButtonPress-1>", self.on_press)
        self.canvas.bind("<B1-Motion>", self.on_move)
        self.canvas.bind("<ButtonRelease-1>", self.on_release)
        self.canvas.bind("<MouseWheel>", self.on_wheel)
        self.canvas.bind("<ButtonPress-3>", self.on_press_pan)
        self.canvas.bind("<B3-Motion>", self.on_move_pan)
        self.photo = None
        self.image_id = self.canvas.create_image(0, 0, anchor="nw")
        book = ttk.Notebook(left)
        book.pack(fill="both", expand=True)
        self.tab_chains, self.tab_colliders, self.tab_weights, self.tab_joints = (ttk.Frame(book) for _ in range(4))
        book.add(self.tab_chains, text="Chains")
        book.add(self.tab_colliders, text="Colliders")
        book.add(self.tab_weights, text="Weights")
        book.add(self.tab_joints, text="Joints")
        self.build_chains()
        self.build_colliders()
        self.build_weights()
        self.build_joints()
        self.build_bar()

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
        self.chain_tree = ttk.Treeview(f, columns=cols, show="headings", height=7, selectmode="browse")
        for c, w in zip(cols, (30, 90, 50, 50, 50, 40)):
            self.chain_tree.heading(c, text=c)
            self.chain_tree.column(c, width=w, anchor="w")
        self.chain_tree.pack(fill="x")
        self.chain_tree.bind("<<TreeviewSelect>>", self.on_chain_select)
        self.v_stiff, self.v_drag, self.v_grav, self.v_joints = tk.DoubleVar(), tk.DoubleVar(), tk.DoubleVar(), tk.StringVar()
        self.v_angle = tk.DoubleVar()
        for label, var, lo, hi in (("stiffness", self.v_stiff, 0, 4.0), ("drag", self.v_drag, 0, 1.0), ("gravity", self.v_grav, 0, 20.0), ("max angle", self.v_angle, 0, 120.0)):
            row = ttk.Frame(f)
            row.pack(fill="x")
            ttk.Label(row, text=label, width=10).pack(side="left")
            tk.Scale(row, from_=lo, to=hi, resolution=1.0 if label == "max angle" else 0.01, orient="horizontal", variable=var, length=170, command=lambda _v: self.on_chain_edit()).pack(side="left")
        self.entry_row(f, "joints", self.v_joints, 24)
        ttk.Button(f, text="Apply joints", command=self.apply_joints).pack(fill="x")
        ttk.Label(f, text="Colliders this chain hits (select many):").pack(anchor="w")
        self.mask_list = tk.Listbox(f, selectmode="multiple", height=5, exportselection=False)
        self.mask_list.pack(fill="x")
        self.mask_list.bind("<<ListboxSelect>>", lambda e: self.on_mask_edit())
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Button(row, text="All", command=lambda: self.set_mask(True)).pack(side="left")
        ttk.Button(row, text="None", command=lambda: self.set_mask(False)).pack(side="left")
        ttk.Button(row, text="New chain", command=self.new_chain).pack(side="left")
        ttk.Button(row, text="Delete", command=self.delete_chain).pack(side="left")
        ttk.Button(row, text="Copy to rest of group", command=self.copy_to_same_root).pack(side="left")

    def build_colliders(self):
        f = self.tab_colliders
        cols = ("n", "joint", "x", "y", "z", "r")
        self.col_tree = ttk.Treeview(f, columns=cols, show="headings", height=10, selectmode="browse")
        for c, w in zip(cols, (30, 50, 50, 50, 50, 50)):
            self.col_tree.heading(c, text=c)
            self.col_tree.column(c, width=w, anchor="w")
        self.col_tree.pack(fill="x")
        self.col_tree.bind("<<TreeviewSelect>>", self.on_col_select)
        self.cv = {k: tk.StringVar() for k in ("joint", "x", "y", "z", "r")}
        for k, label in (("joint", "joint"), ("x", "offset x"), ("y", "offset y"), ("z", "offset z"), ("r", "radius")):
            self.entry_row(f, label, self.cv[k])
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Button(row, text="Apply", command=self.apply_collider).pack(side="left")
        ttk.Button(row, text="New at joint", command=self.new_collider).pack(side="left")
        ttk.Button(row, text="Delete", command=self.delete_collider).pack(side="left")
        ttk.Label(f, text="Joint and offset are in the rest pose.\nThe sphere follows its joint.").pack(anchor="w")

    def build_weights(self):
        f = self.tab_weights
        ttk.Label(f, text="Tool \"select\": drag a box on the picture to choose\nvertices (all that show in the box, front and back).", justify="left").pack(anchor="w")
        self.v_joint = tk.IntVar(value=0)
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="joint").pack(side="left")
        ttk.Spinbox(row, from_=0, to=self.lab.model.joints - 1, textvariable=self.v_joint, width=6, command=self.on_joint_spin).pack(side="left")
        self.v_show_weight = tk.BooleanVar(value=False)
        ttk.Checkbutton(row, text="show weight of joint", variable=self.v_show_weight, command=self.on_show_weight).pack(side="left")
        self.v_amount = tk.DoubleVar(value=1.0)
        row = ttk.Frame(f)
        row.pack(fill="x")
        ttk.Label(row, text="amount").pack(side="left")
        tk.Scale(row, from_=0.05, to=1.0, resolution=0.05, orient="horizontal", variable=self.v_amount, length=170).pack(side="left")
        self.sel_label = ttk.Label(f, text="0 vertices selected")
        self.sel_label.pack(anchor="w")
        ttk.Button(f, text="Give the amount to the joint", command=self.give_weight).pack(fill="x")
        ttk.Button(f, text="Undo", command=self.undo_weight).pack(fill="x")
        ttk.Button(f, text="Clear selection", command=self.clear_selection).pack(fill="x")
        ttk.Label(f, text="A vertex keeps its 4 strongest joints.\nThe weights are made to sum to 1 when you save.", justify="left").pack(anchor="w")

    def build_joints(self):
        f = self.tab_joints
        self.joint_tree = ttk.Treeview(f, show="tree", height=30, selectmode="browse")
        self.joint_tree.pack(fill="both", expand=True)
        self.joint_tree.bind("<<TreeviewSelect>>", self.on_joint_tree)

    def build_bar(self):
        bar = ttk.Frame(self.root)
        bar.grid(row=1, column=0, columnspan=2, sticky="we")
        ttk.Label(bar, text="motion").pack(side="left")
        self.v_motion = tk.StringVar(value=self.lab.motion)
        box = ttk.Combobox(bar, textvariable=self.v_motion, values=ls.MOTIONS, width=16, state="readonly")
        box.pack(side="left")
        box.bind("<<ComboboxSelected>>", lambda e: self.set_motion())
        ttk.Label(bar, text="draw").pack(side="left")
        self.v_draw = tk.StringVar(value="points")
        draw_box = ttk.Combobox(bar, textvariable=self.v_draw, values=["points", "solid", "textured"], width=8, state="readonly")
        draw_box.pack(side="left")
        draw_box.bind("<<ComboboxSelected>>", lambda e: setattr(self.lab, "draw_mode", self.v_draw.get()))
        ttk.Label(bar, text="speed").pack(side="left")
        self.v_speed = tk.DoubleVar(value=self.lab.speed)
        tk.Scale(bar, from_=1, to=14, resolution=0.5, orient="horizontal", variable=self.v_speed, length=110, command=lambda v: self.set_speed()).pack(side="left")
        self.v_play = tk.StringVar(value="Pause")
        ttk.Button(bar, textvariable=self.v_play, command=self.toggle_play).pack(side="left")
        ttk.Button(bar, text="Step", command=lambda: self.step_once()).pack(side="left")
        ttk.Button(bar, text="Restart", command=self.restart).pack(side="left")
        self.v_floor = tk.BooleanVar(value=True)
        self.v_back = tk.BooleanVar(value=False)
        self.v_bones = tk.BooleanVar(value=False)
        ttk.Checkbutton(bar, text="floor", variable=self.v_floor, command=self.set_flags).pack(side="left")
        ttk.Checkbutton(bar, text="face -z", variable=self.v_back, command=self.set_flags).pack(side="left")
        ttk.Checkbutton(bar, text="bones", variable=self.v_bones, command=self.set_flags).pack(side="left")
        for text, az, el in (("side", 90, 0), ("front", 0, 0), ("back", 180, 0), ("top", 90, 85)):
            ttk.Button(bar, text=text, width=5, command=lambda a=az, e=el: self.set_view(a, e)).pack(side="left")
        for text in ("orbit", "select", "pick joint", "move collider"):
            ttk.Radiobutton(bar, text=text, value=text, variable=self.tool).pack(side="left")
        ttk.Button(bar, text="Save", command=self.save).pack(side="right")
        self.status = ttk.Label(bar, text="", width=60)
        self.status.pack(side="right")

    # ---- the loop ----
    def tick(self):
        if self.playing:
            self.lab.advance(1.0 / 60.0)
        self.draw()
        self.root.after(16, self.tick)

    def draw(self):
        im = self.lab.render(self.box)
        self.photo = ImageTk.PhotoImage(im)
        self.canvas.itemconfigure(self.image_id, image=self.photo)
        worst = self.lab.worst
        bad = ", ".join(f"{i}:{w:.3f}" for i, w in sorted(worst.items()) if w > 0.003)
        err = f"  FILE REFUSED: {self.lab.error}" if self.lab.error else ""
        self.status.configure(text=f"t {self.lab.t:5.2f} s  deepest hit: {bad or 'none'}{err}")

    def step_once(self):
        self.playing = False
        self.v_play.set("Play")
        self.lab.advance(1.0 / 60.0)

    def toggle_play(self):
        self.playing = not self.playing
        self.v_play.set("Pause" if self.playing else "Play")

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
        self.lab.show_bones = self.v_bones.get()
        self.lab.reset()

    def set_view(self, az, el):
        self.lab.view.az, self.lab.view.el = az, el

    # ---- the mouse ----
    def on_press(self, e):
        tool = self.tool.get()
        self.drag = (e.x, e.y)
        if tool == "pick joint":
            self.select_joint(self.lab.pick_joint(e.x, e.y))
        elif tool == "move collider":
            k = self.lab.pick_collider(e.x, e.y)
            if k is not None:
                self.col_tree.selection_set(str(k))
                self.moving = k
        elif tool == "select":
            self.box = (e.x, e.y, e.x, e.y)

    def on_move(self, e):
        tool = self.tool.get()
        if tool == "orbit" and self.drag:
            v = self.lab.view
            v.az -= (e.x - self.drag[0]) * 0.5
            v.el = max(-89, min(89, v.el + (e.y - self.drag[1]) * 0.5))
            self.drag = (e.x, e.y)
        elif tool == "select" and self.box:
            self.box = (self.box[0], self.box[1], e.x, e.y)
        elif tool == "move collider" and self.drag and getattr(self, "moving", None) is not None:
            self.lab.move_collider(self.moving, e.x - self.drag[0], e.y - self.drag[1])
            self.drag = (e.x, e.y)

    def on_release(self, e):
        if self.tool.get() == "move collider" and getattr(self, "moving", None) is not None:
            k, self.moving = self.moving, None
            self.after_collider_change(k)
            self.on_col_select(None)
        if self.tool.get() == "select" and self.box:
            ids = self.lab.vertices_in(self.box)
            self.selection = ids
            self.sel_label.configure(text=f"{len(ids)} vertices selected")
            self.box = None
            self.lab.selection_marks = ids
        self.drag = None

    def on_press_pan(self, e):
        self.pan0 = (e.x, e.y)

    def on_move_pan(self, e):
        self.lab.view.pan += np.array([e.x - self.pan0[0], e.y - self.pan0[1]])
        self.pan0 = (e.x, e.y)

    def on_wheel(self, e):
        self.lab.view.zoom *= 1.1 if e.delta > 0 else 1 / 1.1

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

    def on_show_weight(self):
        self.lab.show_weight = self.v_show_weight.get()

    def give_weight(self):
        self.lab.assign(self.selection, int(self.v_joint.get()), float(self.v_amount.get()))

    def undo_weight(self):
        self.lab.undo_weights()

    def clear_selection(self):
        self.selection = np.zeros(0, int)
        self.sel_label.configure(text="0 vertices selected")

    def refresh_joints(self):
        m = self.lab.model
        self.joint_tree.delete(*self.joint_tree.get_children())
        for j in range(m.joints):
            self.joint_tree.insert("" if m.parent[j] < 0 else str(m.parent[j]), "end", iid=str(j), text=m.joint_label(j), open=j < 12)

    # ---- chains ----
    def refresh_chains(self, keep=None):
        m = self.lab.model
        self.chain_tree.delete(*self.chain_tree.get_children())
        for i, c in enumerate(m.chains):
            hits = bin(c["mask"]).count("1")
            self.chain_tree.insert("", "end", iid=str(i), values=(i, m.names.get(c["joints"][1], "") or "-".join(map(str, c["joints"])), f"{c['stiffness']:.2f}", f"{c['drag']:.2f}", f"{c['gravity']:.1f}", hits))
        if keep is not None and self.chain_tree.exists(str(keep)):
            self.chain_tree.selection_set(str(keep))

    def current(self):
        sel = self.chain_tree.selection()
        return int(sel[0]) if sel else None

    def on_chain_select(self, _e):
        i = self.current()
        self.lab.selected_chain = i
        if i is None:
            return
        c = self.lab.model.chains[i]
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

    def on_chain_edit(self):
        i = self.current()
        if i is None or self.busy:
            return
        c = self.lab.model.chains[i]
        c["stiffness"], c["drag"], c["gravity"] = float(self.v_stiff.get()), float(self.v_drag.get()), float(self.v_grav.get())
        angle = float(self.v_angle.get())
        c["max_angle"] = 0.0 if angle < 5.0 else angle
        self.changed_spring(i)

    def on_mask_edit(self):
        i = self.current()
        if i is None or self.busy:
            return
        mask = 0
        for k in self.mask_list.curselection():
            mask |= 1 << k
        self.lab.model.chains[i]["mask"] = mask
        self.changed_spring(i)

    def set_mask(self, on):
        i = self.current()
        if i is None:
            return
        n = len(self.lab.model.colliders)
        self.lab.model.chains[i]["mask"] = (1 << n) - 1 if on else 0
        self.changed_spring(i)
        self.on_chain_select(None)

    def apply_joints(self):
        i = self.current()
        if i is None:
            return
        try:
            joints = [int(x) for x in self.v_joints.get().replace(" ", "").split(",") if x != ""]
        except ValueError:
            messagebox.showerror("Joints", "Write joint numbers with commas, for example 40,52,74")
            return
        self.lab.model.chains[i]["joints"] = joints
        self.changed_spring(i)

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
        self.changed_spring(len(m.chains) - 1, structure=True)

    def delete_chain(self):
        i = self.current()
        if i is None:
            return
        del self.lab.model.chains[i]
        self.lab.selected_chain = None
        self.changed_spring(None, structure=True)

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
        self.changed_spring(i)

    def changed_spring(self, keep, structure=False):
        self.lab.model.dirty_spring = True
        self.lab.rebuild()
        self.refresh_chains(keep)

    # ---- colliders ----
    def refresh_colliders(self, keep=None):
        self.col_tree.delete(*self.col_tree.get_children())
        for k, c in enumerate(self.lab.model.colliders):
            self.col_tree.insert("", "end", iid=str(k), values=(k, c["joint"], *(f"{v:.3f}" for v in c["offset"]), f"{c['radius']:.3f}"))
        if keep is not None and self.col_tree.exists(str(keep)):
            self.col_tree.selection_set(str(keep))

    def on_col_select(self, _e):
        sel = self.col_tree.selection()
        if not sel:
            return
        k = int(sel[0])
        self.lab.selected_collider = k
        c = self.lab.model.colliders[k]
        self.cv["joint"].set(str(c["joint"]))
        for name, v in zip("xyz", c["offset"]):
            self.cv[name].set(f"{v:.4f}")
        self.cv["r"].set(f"{c['radius']:.4f}")

    def apply_collider(self):
        sel = self.col_tree.selection()
        if not sel:
            return
        k = int(sel[0])
        try:
            c = {"joint": int(self.cv["joint"].get()), "offset": [float(self.cv[a].get()) for a in "xyz"], "radius": float(self.cv["r"].get())}
        except ValueError:
            messagebox.showerror("Collider", "A number is not valid.")
            return
        self.lab.model.colliders[k] = c
        self.after_collider_change(k)

    def new_collider(self):
        m = self.lab.model
        if len(m.colliders) >= 32:
            messagebox.showinfo("Colliders", "A model has at most 32 colliders.")
            return
        m.colliders.append({"joint": self.lab.selected_joint, "offset": [0.0, 0.0, 0.0], "radius": 0.08})
        self.after_collider_change(len(m.colliders) - 1)

    def delete_collider(self):
        sel = self.col_tree.selection()
        if sel:
            self.lab.model.remove_collider(int(sel[0]))
            self.lab.selected_collider = None
            self.after_collider_change(None)

    def after_collider_change(self, keep):
        self.lab.model.dirty_spring = True
        self.lab.rebuild()
        self.refresh_colliders(keep)
        self.refresh_chains(self.current())
        self.on_chain_select(None)

    # ---- save ----
    def save(self):
        try:
            self.lab.save()
        except ValueError as error:
            messagebox.showerror("Save", f"The game would refuse this model:\n{error}\nNothing was written.")
            return
        messagebox.showinfo("Save", "Saved to every part. A copy of each first file is NAME.csm.bak.")

    def run(self):
        self.root.mainloop()


def run(lab):
    App(lab).run()
