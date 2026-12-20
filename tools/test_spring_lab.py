"""Test of the spring lab without a window (slice S5c): the file round trip, the edit of a collider, the weights, the save, and a run of the real step.

Needs numpy and the library work/spring_lab/spring_sim.dll (tools/spring_lab/build.cmd). It builds a small model in memory, so it needs no game file.
Run it with: python -P tools/test_spring_lab.py
"""
import shutil
import struct
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "spring_lab"))
import numpy as np  # noqa: E402

import lab as lab_main  # noqa: E402
import lab_history as lh  # noqa: E402
import lab_model as lm  # noqa: E402
import lab_sim as ls  # noqa: E402

failures = 0


def check(what, ok):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


def joint(parent, x, y, z):
    return struct.pack("<iIfff4f", parent, 0xffffffff, x, y, z, 0, 0, 0, 1)


def make_part(path):
    """Root, a pivot above it, and a chain of two joints that hang from it. Three vertices: one on each joint."""
    verts = struct.pack("<9f", 0, 0, 0, 0, 1, 0, 0, 0.5, 0)
    tris = struct.pack("<3I", 0, 1, 2)
    skel = struct.pack("<I", 4) + joint(-1, 0, 0, 0) + joint(0, 0, 1, 0) + joint(1, 0.5, 0, 0) + joint(2, 0.5, 0, 0)
    skin = b"".join(bytes([j, 0, 0, 0, 255, 0, 0, 0]) for j in (1, 2, 3))
    chain = struct.pack("<IfffI", 3, 0.0, 0.1, 9.8, 1) + struct.pack("<3I", 1, 2, 3)
    sprg = struct.pack("<I", 1) + chain + struct.pack("<I", 1) + struct.pack("<I3ff", 0, 0.7, 0.45, 0, 0.25)
    path.write_bytes(lm.write_chunks([(b"VERT", verts), (b"TRIS", tris), (b"SKEL", skel), (b"SKIN", skin), (b"SPRG", sprg)]))


def main():
    if not ls.DLL.exists():
        print("spring_lab test: skipped, the library is not built")
        return 0
    lib = ls.load_library()
    with tempfile.TemporaryDirectory(dir=ROOT / "work") as tmp:
        folder = Path(tmp)
        (folder / "model").mkdir()
        make_part(folder / "model" / "t_0.csm")
        model = lm.Model(folder)
        check("read: one chain", len(model.chains) == 1 and model.chains[0]["joints"] == [1, 2, 3])
        check("read: one collider", len(model.colliders) == 1 and abs(model.colliders[0]["radius"] - 0.25) < 1e-6)
        data = model.parts[0].to_bytes(model.spring_bytes(), model.limit_bytes())
        check("round trip: the game accepts the file", ls.check_bytes(lib, data) is None)
        check("round trip: the bytes are the same", data == (folder / "model" / "t_0.csm").read_bytes())

        # A second collider, then the first is removed: the mask bits shift down.
        model.colliders.append({"joint": 0, "offset": [0.0, 0.0, 0.0], "radius": 0.1})
        model.chains[0]["mask"] = 0b10
        model.remove_collider(0)
        check("remove collider: the mask moves down", model.chains[0]["mask"] == 0b1 and len(model.colliders) == 1)

        # A bad mask (a bit past the collider count) is refused by the game, and the save writes nothing.
        model.chains[0]["mask"] = 0b100
        try:
            model.save(lambda d: ls.check_bytes(lib, d))
            check("save: a bad mask is refused", False)
        except ValueError:
            check("save: a bad mask is refused", True)
            check("save: nothing was written", not (folder / "model" / "t_0.csm.bak").exists())
        model.chains[0]["mask"] = 1
        model.save(lambda d: ls.check_bytes(lib, d))
        check("save: a backup was made", (folder / "model" / "t_0.csm.bak").exists())

        # The largest turn of a chain is written as a chunk SPLM and read back.
        model.chains[0]["max_angle"] = 30.0
        model.save(lambda d: ls.check_bytes(lib, d))
        check("limit: it is saved and read back", abs(lm.Model(folder).chains[0]["max_angle"] - 30.0) < 1e-5)
        model.chains[0]["max_angle"] = 0.0
        model.save(lambda d: ls.check_bytes(lib, d))
        check("limit: 0 writes no chunk", b"SPLM" not in (folder / "model" / "t_0.csm").read_bytes())

        # The weights: a vertex moves to another joint and the sum stays 255.
        model2 = lm.Model(folder)
        part = model2.parts[0]
        part.joint[0] = [3, 0, 0, 0]
        part.weight[0] = [0.4, 0.3, 0.2, 0.1]
        raw = np.frombuffer(part.skin_bytes(), np.uint8).reshape(-1, 8)
        check("weights: the sum is 255", int(raw[0, 4:].sum()) == 255)

        # A run of the real step: the body moves and the chain trails behind it.
        sim = ls.Sim(lib, model2.parts[0].to_bytes(model2.spring_bytes(), model2.limit_bytes()))
        rig = ls.Rig(sim.parent, model2.bone, sim.rest)
        out = None
        for i in range(120):
            out = sim.step(rig.pose(*ls.motion_state("run forward", i / 60.0, 6.0)))
        check("run: the output is finite", bool(np.isfinite(out).all()))
        pos, _yaw, _phase, _amount = ls.motion_state("run forward", 119 / 60.0, 6.0)
        tip = out[3, :9].reshape(3, 3) @ sim.rest[3] + out[3, 9:]
        check("run: the tip of the chain is behind the pivot", tip[2] < pos[2] + 0.05)
        sim.close()

        # The check of the hits runs in one numpy pass. It must give what a plain loop over the segments gives.
        lab = lab_main.Lab(folder)
        lab.advance(1.0)
        places, centers = lab.joint_places(), lab.collider_centers()
        want = 0.0
        for k, cl in enumerate(lab.model.colliders):
            a, b = places[2], places[3]
            d = b - a
            t = np.clip(np.dot(centers[k] - a, d) / max(np.dot(d, d), 1e-12), 0, 1)
            want = max(want, cl["radius"] - np.linalg.norm(a + d * t - centers[k]))
        got = lab.segment_depths()[0][1] if not lab.rest_touch[1, 0] else 0.0
        check("hits: the numpy pass equals the loop", abs(got - want) < 1e-9 or lab.rest_touch[1, 0])
        # The history: an edit, an undo, a redo, and the weights come back too.
        hist = lh.History()
        hist.start(lab)
        lab.model.chains[0]["stiffness"] = 0.9
        hist.push(lab, "stiffness")
        lab.joint[0] = [3, 0, 0, 0]
        hist.push(lab, "weights")
        lh.restore(lab, hist.undo())
        check("history: undo gives back the old weights", int(lab.joint[0][0]) == 1 and abs(lab.model.chains[0]["stiffness"] - 0.9) < 1e-6)
        lh.restore(lab, hist.undo())
        check("history: undo gives back the old chain", abs(lab.model.chains[0]["stiffness"] - 0.0) < 1e-6)
        check("history: nothing before the first state", hist.undo() is None)
        lh.restore(lab, hist.redo())
        lh.restore(lab, hist.redo())
        check("history: redo goes forward", int(lab.joint[0][0]) == 3 and hist.redo() is None)
        lh.restore(lab, hist.undo())
        lab.model.chains[0]["stiffness"] = 0.3
        hist.push(lab, "new edit")
        check("history: a new edit drops the redo states", not hist.can_redo() and len(hist.entries) == 3)
        a = hist.entries[1]["label"]
        hist.push(lab, "new edit", now=hist.entries[-1]["time"] + 0.1)
        check("history: the same edit in a short time makes one entry", len(hist.entries) == 3 and a == "stiffness")

        # A backup is a folder that opens like a model. The oldest backups go away.
        old_root = lh.BACKUP_ROOT
        lh.BACKUP_ROOT = folder / "backups"
        try:
            for stamp in ("20260101_000000", "20260101_000001", "20260101_000002"):
                lh.write_backup(folder, lh.backup_files(lab, hist), stamp)
            lh.prune(lh.backup_dir(folder), keep=2)
            found = lh.list_backups(folder)
            check("backup: the oldest one is removed", len(found) == 2 and found[-1][1].endswith("00:00:01"))
            state = lh.state_from_backup(found[0][0])
            check("backup: the state reads back", abs(state["chains"][0]["stiffness"] - 0.3) < 1e-6 and state["weight"].shape == lab.weight.shape)
        finally:
            lh.BACKUP_ROOT = old_root
        lab.sim.close()
    print("spring_lab test:", "ok" if failures == 0 else f"{failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
