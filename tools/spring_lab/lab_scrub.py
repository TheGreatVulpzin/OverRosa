"""A number field that you change by dragging it, as in CorelDRAW, Blender and Figma.

Press on the field and drag left or right: the value follows the mouse. Hold Shift for fine steps and Ctrl for coarse steps. The mouse wheel
also changes the value. A double click opens a text box for a typed number (Enter keeps it, Escape cancels).
"""
import tkinter as tk


class Scrub(tk.Frame):
    def __init__(self, parent, label, palette, lo, hi, step, per_pixel, fmt="{:.3f}", integer=False, command=None, label_width=10):
        """command(new, old) runs on each change. per_pixel is the change of the value for one pixel of the drag."""
        super().__init__(parent, bg=palette["bg"])
        self.palette, self.lo, self.hi, self.step, self.per_pixel = palette, lo, hi, step, per_pixel
        self.fmt, self.integer, self.command = fmt, integer, command
        self.value = self.raw = 0.0
        self.last_x = 0
        self.editor = None
        self.name = tk.Label(self, text=label, width=label_width, anchor="w", bg=palette["bg"], fg=palette["fg"])
        self.box = tk.Label(self, anchor="e", bg=palette["field"], fg=palette["fg"], padx=8, pady=3, cursor="sb_h_double_arrow")
        self.name.pack(side="left")
        self.box.pack(side="left", fill="x", expand=True)
        for w in (self.name, self.box):
            w.bind("<ButtonPress-1>", self.on_press)
            w.bind("<B1-Motion>", self.on_motion)
            w.bind("<MouseWheel>", self.on_wheel)
            w.bind("<Double-Button-1>", self.on_double)
            w.configure(cursor="sb_h_double_arrow")
        self.box.bind("<Enter>", lambda e: self.box.configure(bg=palette["panel"]))
        self.box.bind("<Leave>", lambda e: self.box.configure(bg=palette["field"]))
        self.show()

    # ---- the value ----
    def clean(self, v):
        """Clamp to the range and snap to the step, so the display has no float noise."""
        v = max(self.lo, min(self.hi, v))
        if self.integer:
            return int(round(v))
        return round(round(v / self.step) * self.step, 6)

    def set(self, value):
        """Set the value with no call of the command (the program shows a value that it read)."""
        self.value = self.clean(value)
        self.raw = float(self.value)
        self.show()

    def show(self):
        self.box.configure(text=self.fmt.format(self.value))

    def change(self, raw):
        self.raw = max(self.lo, min(self.hi, raw))
        new = self.clean(self.raw)
        if new != self.value:
            old, self.value = self.value, new
            self.show()
            if self.command:
                self.command(new, old)

    # ---- the mouse ----
    @staticmethod
    def multiplier(state):
        return 0.1 if state & 0x1 else (10.0 if state & 0x4 else 1.0)

    def on_press(self, e):
        self.last_x = e.x_root
        self.raw = float(self.value)

    def on_motion(self, e):
        dx = e.x_root - self.last_x
        self.last_x = e.x_root
        if dx:
            self.change(self.raw + dx * self.per_pixel * self.multiplier(e.state))

    def on_wheel(self, e):
        self.change(float(self.value) + (1 if e.delta > 0 else -1) * self.step * self.multiplier(e.state))

    def on_double(self, _e):
        if self.editor:
            return
        self.editor = tk.Entry(self.box, justify="right", bg=self.palette["field"], fg=self.palette["fg"], insertbackground=self.palette["fg"], relief="flat")
        self.editor.insert(0, self.fmt.format(self.value))
        self.editor.place(relx=0, rely=0, relwidth=1, relheight=1)
        self.editor.focus_set()
        self.editor.select_range(0, "end")
        self.editor.bind("<Return>", self.finish_edit)
        self.editor.bind("<Escape>", lambda e: self.close_editor())
        self.editor.bind("<FocusOut>", lambda e: self.close_editor())

    def finish_edit(self, _e):
        text = self.editor.get().replace(",", ".").replace("x", "").replace("%", "").strip()
        self.close_editor()
        try:
            self.change(float(text))
        except ValueError:
            pass

    def close_editor(self):
        if self.editor:
            editor, self.editor = self.editor, None
            editor.destroy()
