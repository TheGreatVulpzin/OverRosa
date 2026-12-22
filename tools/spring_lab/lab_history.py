"""The edit history and the backups of Rosa Avatar Lab.

The history is a list of states of the model: the chains, the colliders and the skin weights. Each edit adds a state. Undo and redo move a
pointer in the list. A new edit after an undo drops the states ahead of the pointer. A state is a full copy, so a jump to any state is one
step and cannot drift. The weights are the large part, so two states that have the same weights share one pair of arrays.

A backup is a folder that has the same layout as a model folder (model/*.csm). The tool can open it like any model. The backups of a model
are in work/spring_lab/backups/MODEL_NAME/STAMP/. The tool keeps the newest ones and removes the older ones.
"""
import copy
import json
import shutil
import threading
import time
from pathlib import Path

import numpy as np

import lab_model as lm

BACKUP_ROOT = Path(__file__).resolve().parent.parent.parent / "work" / "spring_lab" / "backups"
KEEP_BACKUPS = 20
COALESCE_SECONDS = 1.0


def capture(lab, previous=None):
    """A state of the model as it is now. The weights are shared with the previous state when they did not change."""
    joint = lab.joint.astype(np.uint8)
    weight = lab.weight.astype(np.float32)
    if previous is not None and np.array_equal(previous["joint"], joint) and np.array_equal(previous["weight"], weight):
        joint, weight = previous["joint"], previous["weight"]
    return {"chains": copy.deepcopy(lab.model.chains), "colliders": copy.deepcopy(lab.model.colliders), "joint": joint, "weight": weight}


def restore(lab, state):
    """Put a state into the lab. The caller starts a new simulation afterwards."""
    lab.model.chains[:] = copy.deepcopy(state["chains"])
    lab.model.colliders[:] = copy.deepcopy(state["colliders"])
    lab.joint = state["joint"].astype(np.int64)
    lab.weight = state["weight"].astype(np.float64)
    lab.store_arrays()
    lab.model.dirty_spring = True
    lab.model.dirty_skin = True


class History:
    def __init__(self, limit=100):
        self.limit = limit
        self.entries = []
        self.index = -1
        self.saved = None
        self.edits = 0

    def start(self, lab, label="Open"):
        self.entries = [{"label": label, "time": time.time(), **capture(lab)}]
        self.index = 0
        self.saved = 0
        self.edits = 0

    def push(self, lab, label, now=None):
        """Add the state after an edit. Many edits of the same kind in a short time (a slider drag) become one entry."""
        now = time.time() if now is None else now
        del self.entries[self.index + 1:]
        top = self.entries[-1]
        state = capture(lab, top)
        if label == top["label"] and now - top["time"] < COALESCE_SECONDS and self.index > 0:
            top.update(state)
            top["time"] = now
        else:
            self.entries.append({"label": label, "time": now, **state})
            if len(self.entries) > self.limit:
                drop = len(self.entries) - self.limit
                del self.entries[:drop]
                if self.saved is not None:
                    self.saved = self.saved - drop if self.saved >= drop else None
            self.index = len(self.entries) - 1
        self.edits += 1

    def can_undo(self):
        return self.index > 0

    def can_redo(self):
        return self.index < len(self.entries) - 1

    def jump(self, index):
        """The state at index, or None when index is not valid. The pointer moves."""
        if not 0 <= index < len(self.entries):
            return None
        self.index = index
        self.edits += 1
        return self.entries[index]

    def undo(self):
        return self.jump(self.index - 1) if self.can_undo() else None

    def redo(self):
        return self.jump(self.index + 1) if self.can_redo() else None

    def mark_saved(self):
        self.saved = self.index

    def summary(self):
        """(labels, index, saved index) for the list in the panel."""
        return [e["label"] for e in self.entries], self.index, self.saved


# ---- backups ----

def backup_dir(model_folder):
    return BACKUP_ROOT / Path(model_folder).resolve().name


def backup_files(lab, history):
    """The bytes of a backup: one file for each part, and a text list of the edits. Built in the main thread, written in another."""
    lab.store_arrays()
    spring, limits = lab.model.spring_bytes(), lab.model.limit_bytes()
    files = {f"model/{p.path.name}": p.to_bytes(spring, limits) for p in lab.model.parts}
    labels, index, _ = history.summary()
    files["edits.json"] = json.dumps({"source": str(lab.model.folder), "edits": labels[: index + 1]}, indent=1).encode("utf-8")
    return files


def write_backup(model_folder, files, stamp=None):
    """Write a backup folder, then remove the oldest ones. Returns the folder."""
    stamp = stamp or time.strftime("%Y%m%d_%H%M%S")
    root = backup_dir(model_folder)
    target = root / stamp
    for name, data in files.items():
        path = target / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    prune(root)
    return target


def write_backup_async(model_folder, files, done=None):
    def work():
        try:
            target = write_backup(model_folder, files)
            if done:
                done(str(target))
        except OSError as why:
            if done:
                done(None, str(why))
    thread = threading.Thread(target=work, daemon=True)
    thread.start()
    return thread


def list_backups(model_folder):
    """Newest first: (folder, text). Only folders that hold a model/*.csm file."""
    root = backup_dir(model_folder)
    if not root.is_dir():
        return []
    out = []
    for d in sorted((x for x in root.iterdir() if x.is_dir() and list((x / "model").glob("*.csm"))), reverse=True):
        try:
            when = time.strptime(d.name, "%Y%m%d_%H%M%S")
            text = time.strftime("%Y-%m-%d %H:%M:%S", when)
        except ValueError:
            text = d.name
        out.append((str(d), text))
    return out


def prune(root, keep=KEEP_BACKUPS):
    """Remove the oldest backup folders. It touches only the folders of this list: the ones that have the name of a stamp."""
    stamps = []
    for d in root.iterdir():
        try:
            time.strptime(d.name, "%Y%m%d_%H%M%S")
        except ValueError:
            continue
        if d.is_dir():
            stamps.append(d)
    for d in sorted(stamps)[:-keep] if keep > 0 else []:
        shutil.rmtree(d, ignore_errors=True)


def state_from_backup(folder):
    """The chains, the colliders and the weights of a backup folder, as a state for restore()."""
    model = lm.Model(folder, textures=False)
    joint = np.concatenate([p.joint for p in model.parts]).astype(np.uint8)
    weight = np.concatenate([p.weight for p in model.parts]).astype(np.float32)
    return {"chains": model.chains, "colliders": model.colliders, "joint": joint, "weight": weight}
