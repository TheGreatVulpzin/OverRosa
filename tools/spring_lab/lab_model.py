"""Read and write the parts of a skinned model for the spring lab (slice S5c).

A model is a folder with model/NAME_n.csm files (tools/skin_convert.py --split). Every part has the same chunks SKEL and SPRG. Each part has its own
VERT, TRIS and SKIN. The tool keeps the chains and the colliders once and writes them to every part. The layouts are in src/common/media_check.h.
"""
import shutil
import struct
from pathlib import Path

import numpy as np

MAX_CHAINS, MAX_CHAIN_JOINTS, MAX_COLLIDERS = 64, 16, 32


def read_chunks(data):
    if len(data) < 8 or data[:4] != b"CSMo" or struct.unpack_from("<I", data, 4)[0] != 2:
        raise ValueError("not a CSMo file of version 2")
    at, out = 8, []
    while at < len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        if at + 8 + size > len(data):
            raise ValueError("a chunk is cut")
        out.append((data[at:at + 4], data[at + 8:at + 8 + size]))
        at += 8 + size
    return out


def write_chunks(chunks):
    out = bytearray(b"CSMo" + struct.pack("<I", 2))
    for tag, body in chunks:
        out += tag + struct.pack("<I", len(body)) + body
    return bytes(out)


def parse_spring(body):
    """(chains, colliders). A chain is a dict with joints, stiffness, drag, gravity, mask. A collider is a dict with joint, offset, radius."""
    count = struct.unpack_from("<I", body, 0)[0]
    at, chains = 4, []
    for _ in range(count):
        n, stiff, drag, grav, mask = struct.unpack_from("<IfffI", body, at)
        joints = list(struct.unpack_from(f"<{n}I", body, at + 20))
        chains.append({"joints": joints, "stiffness": stiff, "drag": drag, "gravity": grav, "mask": mask})
        at += 20 + 4 * n
    k = struct.unpack_from("<I", body, at)[0]
    at += 4
    colliders = []
    for i in range(k):
        j, x, y, z, r = struct.unpack_from("<Ifff", body, at + 20 * i) + struct.unpack_from("<f", body, at + 20 * i + 16)
        colliders.append({"joint": j, "offset": [x, y, z], "radius": r})
    return chains, colliders


def build_spring(chains, colliders):
    out = struct.pack("<I", len(chains))
    for c in chains:
        out += struct.pack("<IfffI", len(c["joints"]), c["stiffness"], c["drag"], c["gravity"], c["mask"])
        out += struct.pack(f"<{len(c['joints'])}I", *c["joints"])
    out += struct.pack("<I", len(colliders))
    for c in colliders:
        out += struct.pack("<Ifff", c["joint"], *c["offset"]) + struct.pack("<f", c["radius"])
    return out


def find_model_folder(path):
    """The folder that holds model/*.csm, found from the folder that the user chose. It takes the folder itself, the folder model, or a folder
    with one model inside. A ValueError carries a message that says what is wrong and what to choose."""
    path = Path(path)
    if not path.is_dir():
        raise ValueError(f"The folder does not exist:\n{path}")
    if list((path / "model").glob("*.csm")):
        return path
    if list(path.glob("*.csm")):
        return path.parent
    inside = sorted(d for d in path.iterdir() if d.is_dir() and list((d / "model").glob("*.csm")))
    if len(inside) == 1:
        return inside[0]
    if len(inside) > 1:
        names = ", ".join(d.name for d in inside[:6])
        raise ValueError(f"This folder holds {len(inside)} models ({names}).\nChoose the folder of one model.")
    raise ValueError("This folder has no model.\nChoose the folder that holds a folder named model, with the .csm files in it.\nExample: work\\avatar\\fit24")


class Part:
    def __init__(self, path, textures=True):
        self.path = Path(path)
        self.chunks = read_chunks(self.path.read_bytes())
        body = dict(self.chunks)
        self.verts = np.frombuffer(body[b"VERT"], dtype="<f4").reshape(-1, 3).astype(np.float64)
        self.tris = np.frombuffer(body[b"TRIS"], dtype="<u4").reshape(-1, 3) if b"TRIS" in body else np.zeros((0, 3), np.uint32)
        raw = np.frombuffer(body[b"SKIN"], dtype=np.uint8).reshape(-1, 8)
        self.joint = raw[:, :4].astype(np.int64)
        self.weight = raw[:, 4:].astype(np.float64) / 255.0
        self.skel = body[b"SKEL"]
        self.uv = np.frombuffer(body[b"TEXC"], dtype="<f4").reshape(-1, 3, 2).astype(np.float64) if b"TEXC" in body and len(body[b"TEXC"]) == 24 * len(self.tris) else None
        self.texture = None
        png = self.path.parent.parent / "data" / "texture" / (self.path.stem + ".png")
        if textures and png.exists():
            from PIL import Image
            self.texture = np.asarray(Image.open(png).convert("RGB"))

    def skin_bytes(self):
        """The SKIN chunk. The weights are made to sum to 255, and a weight of 0 keeps a joint number that exists."""
        w = np.clip(self.weight, 0.0, None)
        total = w.sum(axis=1, keepdims=True)
        w = np.where(total > 0, w / np.where(total > 0, total, 1), np.array([1.0, 0, 0, 0]))
        q = np.floor(w * 255.0 + 0.5).astype(np.int64)
        diff = 255 - q.sum(axis=1)
        q[np.arange(len(q)), q.argmax(axis=1)] += diff
        return np.concatenate([self.joint.astype(np.uint8), q.astype(np.uint8)], axis=1).tobytes()

    def to_bytes(self, spring, limits=None):
        out = []
        for tag, body in self.chunks:
            if tag in (b"SPRG", b"SPLM"):
                continue
            out.append((tag, self.skin_bytes() if tag == b"SKIN" else body))
        if spring is not None:
            out.append((b"SPRG", spring))
            if limits is not None:
                out.append((b"SPLM", limits))
        return write_chunks(out)


class Model:
    def __init__(self, folder, textures=True):
        self.folder = Path(folder)
        files = sorted((self.folder / "model").glob("*.csm"))
        if not files:
            raise ValueError("no model/*.csm file in the folder")
        self.parts = [Part(f, textures) for f in files]
        sp = dict(self.parts[0].chunks).get(b"SPRG")
        self.chains, self.colliders = parse_spring(sp) if sp else ([], [])
        limits = dict(self.parts[0].chunks).get(b"SPLM")
        for i, c in enumerate(self.chains):
            c["max_angle"] = struct.unpack_from("<f", limits, 4 + 4 * i)[0] if limits and len(limits) >= 8 + 4 * i else 0.0
        n = struct.unpack_from("<I", self.parts[0].skel, 0)[0]
        self.joints = n
        self.parent = [struct.unpack_from("<i", self.parts[0].skel, 4 + 36 * j)[0] for j in range(n)]
        self.bone = [struct.unpack_from("<I", self.parts[0].skel, 4 + 36 * j + 4)[0] for j in range(n)]
        self.names = {}
        names = self.folder / "joint_names.txt"
        if names.exists():
            for i, line in enumerate(names.read_text(encoding="utf-8").splitlines()):
                self.names[i] = line.strip()
        self.dirty_spring = False
        self.dirty_skin = False

    def joint_label(self, j):
        name = self.names.get(j, "")
        bone = "" if self.bone[j] == 0xffffffff else f" bone{self.bone[j]}"
        return f"{j}{bone}{(' ' + name) if name else ''}"

    def spring_bytes(self):
        return build_spring(self.chains, self.colliders) if self.chains else None

    def limit_bytes(self):
        """The chunk SPLM, or None when every chain uses the default angle."""
        if not self.chains or not any(c.get("max_angle", 0.0) for c in self.chains):
            return None
        return struct.pack("<I", len(self.chains)) + b"".join(struct.pack("<f", c.get("max_angle", 0.0)) for c in self.chains)

    def remove_collider(self, k):
        del self.colliders[k]
        for c in self.chains:
            low = c["mask"] & ((1 << k) - 1)
            high = c["mask"] >> (k + 1)
            c["mask"] = low | (high << k)

    def save(self, check):
        """Write every part. check(bytes) returns None or the reason that the game refuses the file. Nothing is written when a part is refused."""
        spring = self.spring_bytes()
        limits = self.limit_bytes()
        files = [p.to_bytes(spring, limits) for p in self.parts]
        for part, data in zip(self.parts, files):
            why = check(data)
            if why:
                raise ValueError(f"{part.path.name}: {why}")
        for part, data in zip(self.parts, files):
            backup = part.path.with_suffix(".csm.bak")
            if not backup.exists():
                shutil.copy2(part.path, backup)
            part.path.write_bytes(data)
        self.dirty_spring = self.dirty_skin = False
