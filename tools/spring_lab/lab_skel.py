"""Edit the skeleton of a model: add a joint, or remove one.

A joint of a part is 36 bytes in the chunk SKEL: parent (i32), bone (u32), local place (3 floats), local rotation (4 floats). The place is
relative to the parent. Every part of a model has the same skeleton, so every part changes the same way.

The game allows 256 joints at most (the joint number of a vertex is one byte). A new joint needs a free place when a model has all 256: remove a joint that does
nothing first. Removing a joint merges it into its parent, as the converter does for the joints that it cuts.
"""
import struct

import numpy as np

JOINT_SIZE = 36
MAX_JOINTS = 256
NO_BONE = 0xFFFFFFFF
IDENTITY = (0.0, 0.0, 0.0, 1.0)


def entries(skel):
    """[(parent, bone, (x, y, z), (qx, qy, qz, qw))] from the bytes of a SKEL chunk."""
    n = struct.unpack_from("<I", skel, 0)[0]
    out = []
    for j in range(n):
        parent, bone = struct.unpack_from("<iI", skel, 4 + JOINT_SIZE * j)
        values = struct.unpack_from("<7f", skel, 4 + JOINT_SIZE * j + 8)
        out.append((parent, bone, values[:3], values[3:]))
    return out


def build(items):
    out = bytearray(struct.pack("<I", len(items)))
    for parent, bone, place, rotation in items:
        out += struct.pack("<iI", parent, bone) + struct.pack("<7f", *place, *rotation)
    return bytes(out)


def set_skel(part, skel):
    """Put new SKEL bytes in a part, in the chunk list too (the chunk list is what the part writes)."""
    part.skel = skel
    part.chunks = [(tag, skel if tag == b"SKEL" else body) for tag, body in part.chunks]


def set_names(model, names):
    """Keep joint_names.txt in step with the joints. A model that has no such file and no name needs none."""
    model.names = {k: v for k, v in names.items() if v}
    path = model.folder / "joint_names.txt"
    if model.names or path.exists():
        path.write_text("\n".join(model.names.get(i, "") for i in range(model.joints)) + "\n", encoding="utf-8")


def add_joint(model, parent, place, name=""):
    """A new joint at the end, a child of parent, at "place" (meters, in the rest axes of the parent). Returns its number."""
    n = model.joints
    if n >= MAX_JOINTS:
        raise ValueError(f"The model has {MAX_JOINTS} joints, the most that the game allows.\nRemove a joint that does nothing first (the Joints tab, Remove joint).")
    if not 0 <= parent < n:
        raise ValueError("The parent joint does not exist.")
    if not all(abs(v) <= 4.0 for v in place):
        raise ValueError("The place is too far from the parent (4 meters at most).")
    for part in model.parts:
        set_skel(part, build(entries(part.skel) + [(parent, NO_BONE, tuple(float(v) for v in place), IDENTITY)]))
    model.joints = n + 1
    model.parent.append(parent)
    model.bone.append(NO_BONE)
    names = dict(model.names)
    names[n] = name.strip()
    set_names(model, names)
    return n


def why_not_remove(model, j):
    """None when joint j can go, or the reason that it cannot."""
    if not 0 < j < model.joints:
        return "The root joint cannot be removed." if j == 0 else "That joint does not exist."
    if model.bone[j] != NO_BONE:
        return f"Joint {j} is bone {model.bone[j]} of the human body of the game. It must stay."
    if any(j in c["joints"] for c in model.chains):
        return f"Joint {j} is in a chain. Take it out of the chain first (the Chains tab)."
    if any(tag == b"CLIP" for part in model.parts for tag, _ in part.chunks):
        return "This model has animation clips. A clip has a track for each joint, so a joint cannot be removed."
    if tuple(round(v, 6) for v in entries(model.parts[0].skel)[j][3]) != IDENTITY:
        return f"Joint {j} has a rest rotation. Only joints with no rotation can be merged."
    for k, (_, _, _, q) in enumerate(entries(model.parts[0].skel)):
        if model.parent[k] == j and tuple(round(v, 6) for v in q) != IDENTITY:
            return f"A child of joint {j} has a rest rotation. Only joints with no rotation can be merged."
    return None


def remove_joint(model, j):
    """Merge joint j into its parent. The vertices that it moved follow the parent. Its children and its colliders go to the parent too, at the same place."""
    why = why_not_remove(model, j)
    if why:
        raise ValueError(why)
    items = entries(model.parts[0].skel)
    p = items[j][0]
    lost = np.array(items[j][2])

    def renumber(k):
        return k - 1 if k > j else k

    new_items = []
    for k, (parent, bone, place, rotation) in enumerate(items):
        if k == j:
            continue
        if parent == j:
            # The child keeps its place in the model, so the place of the removed joint is added to its own.
            place = tuple(float(a + b) for a, b in zip(place, lost))
            parent = p
        new_items.append((renumber(parent) if parent >= 0 else -1, bone, place, rotation))
    skel = build(new_items)
    for part in model.parts:
        set_skel(part, skel)
        joint, weight = part.joint.copy(), part.weight.copy()
        joint[joint == j] = p
        joint = np.where(joint > j, joint - 1, joint)
        # A vertex may now hold the parent twice. The weights add up in the first slot, and the second slot keeps a valid joint with weight 0.
        for k in range(1, 4):
            for m in range(k):
                same = (joint[:, k] == joint[:, m]) & (weight[:, k] > 0)
                weight[same, m] += weight[same, k]
                weight[same, k] = 0.0
        part.joint, part.weight = joint, weight
    for chain in model.chains:
        chain["joints"] = [renumber(k) for k in chain["joints"]]
    for collider in model.colliders:
        if collider["joint"] == j:
            collider["offset"] = [float(a + b) for a, b in zip(collider["offset"], lost)]
            collider["joint"] = p
        collider["joint"] = renumber(collider["joint"])
    model.joints -= 1
    model.parent = [item[0] for item in new_items]
    model.bone = [b for k, b in enumerate(model.bone) if k != j]
    names = {renumber(k): v for k, v in model.names.items() if k != j}
    set_names(model, names)
    model.dirty_spring = model.dirty_skin = True


def snapshot(model):
    """What a skeleton edit changes, so that a refused edit can go back."""
    return {"parts": [(p.skel, list(p.chunks), p.joint.copy(), p.weight.copy()) for p in model.parts], "joints": model.joints, "parent": list(model.parent), "bone": list(model.bone),
            "names": dict(model.names), "chains": [dict(c, joints=list(c["joints"])) for c in model.chains], "colliders": [dict(c, offset=list(c["offset"])) for c in model.colliders]}


def restore(model, state):
    for p, (skel, chunks, joint, weight) in zip(model.parts, state["parts"]):
        p.skel, p.chunks, p.joint, p.weight = skel, chunks, joint, weight
    model.joints, model.parent, model.bone, model.names = state["joints"], state["parent"], state["bone"], state["names"]
    model.chains[:] = state["chains"]
    model.colliders[:] = state["colliders"]


MAX_CHAIN_JOINTS = 16
MAX_CHAINS = 64


def world_places(items):
    """The rest place of every joint in the model. The rest rotations are the identity in the models that this tool edits, so a place is the sum of the local places."""
    world = []
    for parent, _, place, _ in items:
        base = world[parent] if parent >= 0 else (0.0, 0.0, 0.0)
        world.append(tuple(a + b for a, b in zip(base, place)))
    return world


def complete_chains(model):
    """Bring the joints that hang under a spring chain into a chain. Returns (extended, forked): lists of joint numbers.

    A joint whose parent is the last joint of a chain goes to the end of that chain (the tip of a lock of hair).
    A joint whose parent is a joint in the middle of a chain is a fork. The game refuses a chain whose first joint moves in another chain, so the fork gets
    a chain of its own: its parent becomes the first joint of the chain above (which does not move), and its place is changed so that it stays where it was
    at rest. It takes the numbers of the chain above. A joint that has a rest rotation, or a bone of the game, is left alone."""
    items = entries(model.parts[0].skel)
    owner = {j: i for i, chain in enumerate(model.chains) for j in chain["joints"][1:]}
    extended, forked = [], []
    for j in range(1, len(items)):
        parent, bone, place, rotation = items[j]
        if j in owner or bone != NO_BONE or parent not in owner or tuple(round(v, 6) for v in rotation) != IDENTITY:
            continue
        i = owner[parent]
        chain = model.chains[i]
        if chain["joints"][-1] == parent:
            if len(chain["joints"]) < MAX_CHAIN_JOINTS:
                chain["joints"].append(j)
                owner[j] = i
                extended.append(j)
            continue
        if len(model.chains) >= MAX_CHAINS:
            continue
        pivot = chain["joints"][0]
        world = world_places(items)
        items[j] = (pivot, bone, tuple(float(a - b) for a, b in zip(world[j], world[pivot])), rotation)
        model.parent[j] = pivot
        model.chains.append(dict(chain, joints=[pivot, j]))
        owner[j] = len(model.chains) - 1
        forked.append(j)
    if forked:
        skel = build(items)
        for part in model.parts:
            set_skel(part, skel)
    if extended or forked:
        model.dirty_spring = model.dirty_skin = True
    return extended, forked


def rig_strands(model, groups, verts):
    """Make each group of vertices (a lock of hair, a ribbon) swing. For each group: joints along its long axis, the weights of its vertices blended
    between them, and a chain that hangs from the joint that held the group before. verts are the rest places of all the vertices of the model.
    Returns the number of strands that were rigged."""
    items = entries(model.parts[0].skel)
    joint = np.concatenate([p.joint for p in model.parts])
    weight = np.concatenate([p.weight for p in model.parts])
    moving = {j for chain in model.chains for j in chain["joints"][1:]}
    numbers = [(c["stiffness"], c["drag"], c["gravity"]) for c in model.chains]
    stiffness, drag, gravity = (float(np.median([n[k] for n in numbers])) for k in range(3)) if numbers else (0.5, 0.3, 1.0)
    names = dict(model.names)
    made = 0
    for ids in groups:
        ids = np.asarray(ids, int)
        if len(ids) < 6:
            continue
        pts = verts[ids]
        center = pts.mean(axis=0)
        axis = np.linalg.svd(pts - center, full_matrices=False)[2][0]
        votes = np.bincount(joint[ids].reshape(-1), weights=weight[ids].reshape(-1), minlength=len(items))
        root = int(votes.argmax())
        while root in moving and items[root][0] >= 0:
            root = items[root][0]
        world = world_places(items)
        along = (pts - center) @ axis
        order = np.argsort(along)
        end = max(1, len(ids) // 20)
        # The root end of the strand is the end that is nearer to the joint that held it.
        if np.linalg.norm(pts[order[-end:]].mean(axis=0) - world[root]) < np.linalg.norm(pts[order[:end]].mean(axis=0) - world[root]):
            along = -along
        low, high = along.min(), along.max()
        length = high - low
        if length < 0.03:
            continue
        t = (along - low) / length
        count = int(np.clip(round(length / 0.07), 2, 6))
        if len(items) + count > MAX_JOINTS:
            raise ValueError(f"The model would have more than {MAX_JOINTS} joints.")
        chain, previous = [root], root
        for k in range(1, count + 1):
            near = np.abs(t - k / count) <= 0.5 / count
            place = pts[near].mean(axis=0) if near.any() else pts[np.abs(t - k / count).argmin()]
            home = world_places(items)[previous]
            items.append((previous, NO_BONE, tuple(float(a - b) for a, b in zip(place, home)), IDENTITY))
            names[len(items) - 1] = f"Strand{made}_{k}"
            chain.append(len(items) - 1)
            previous = len(items) - 1
        scaled = t * count
        low_index = np.minimum(scaled.astype(int), count - 1)
        share = scaled - low_index
        joint[ids] = 0
        weight[ids] = 0.0
        joint[ids, 0] = np.array(chain)[low_index]
        joint[ids, 1] = np.array(chain)[low_index + 1]
        weight[ids, 0] = 1.0 - share
        weight[ids, 1] = share
        mask = 0
        for other in model.chains:
            if other["joints"][0] == root:
                mask |= other["mask"]
        model.chains.append({"joints": chain, "stiffness": stiffness, "drag": drag, "gravity": gravity, "mask": mask, "max_angle": 0.0})
        made += 1
    if made:
        skel = build(items)
        at = 0
        for part in model.parts:
            n = len(part.verts)
            part.joint, part.weight = joint[at:at + n].copy(), weight[at:at + n].copy()
            set_skel(part, skel)
            at += n
        model.joints = len(items)
        model.parent = [item[0] for item in items]
        model.bone = [item[1] for item in items]
        set_names(model, names)
        model.dirty_spring = model.dirty_skin = True
    return made


def facing(model):
    """Which way the front of the body points in the model: 1.0 for +z, -1.0 for -z, None when the model has no toe and foot joints to tell it.
    The motions of the lab walk the body toward +z, so a model that faces -z needs the turn. A VRM that is not turned by the converter faces -z."""
    names = {n.lower(): j for j, n in model.names.items()}
    pairs = [(names[n], names[n.replace("toes", "foot").replace("toe", "foot")]) for n in names if n.startswith("toe") and n.replace("toes", "foot").replace("toe", "foot") in names]
    if not pairs:
        return None
    world = world_places(entries(model.parts[0].skel))
    dz = sum(world[toe][2] - world[foot][2] for toe, foot in pairs)
    if abs(dz) < 0.02 * len(pairs):
        return None
    return 1.0 if dz > 0 else -1.0
