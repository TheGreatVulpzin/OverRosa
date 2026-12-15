"""The rule that puts the pose of the 15 bones of the game on a skeleton of a model (slice S5c). Reference code and tests for the client.

The game gives, for each of the 15 bones, a world turn R (the identity at rest: all the frames of the bones of the game are the same at
rest, with the arms and the legs hanging along -y) and a position for the hips. A model has its own rest pose (a T pose, for example) and its
own lengths. For each bone the model gets one fixed turn D, the smallest turn that takes the direction of the limb in the model at rest
onto the direction of the same limb in the game at rest. The world turn of a joint with a bone is then R * D * (its world turn at rest).
A joint with no bone follows its parent as in the file. Only the hips take a position from the game. A model is scaled once so that its legs
have the length of the legs of the game (tools/skin_fit.py).

Prior art: docs/modular.md, S5c (Mecanim, VRM Animation, Unreal, Gleicher 1998).
"""
import math
import re
from pathlib import Path

NO_BONE = 0xFFFFFFFF
# parent, position of the bone and position of the joint, both in the frame of the parent bone. From body_table in src/game/human_body.c.
GAME_BONES = [
    (0, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
    (0, (0.0, 0.375, 0.0), (0.0, 0.125, 0.0)),
    (1, (0.0, 0.375, 0.0), (0.0, 0.1875, 0.0)),
    (1, (-0.25, 0.0, 0.0), (-0.25, 0.1875, 0.0)),
    (3, (0.0, -0.375, 0.0), (0.0, -0.1875, 0.0)),
    (4, (0.0, -0.1875, 0.0), (0.0, -0.1875, 0.0)),
    (1, (0.25, 0.0, 0.0), (0.25, 0.1875, 0.0)),
    (6, (0.0, -0.375, 0.0), (0.0, -0.1875, 0.0)),
    (7, (0.0, -0.1875, 0.0), (0.0, -0.1875, 0.0)),
    (0, (-0.09375, -0.25, 0.0), (-0.09375, -0.0625, 0.0)),
    (9, (0.0, -0.5, 0.0), (0.0, -0.25, 0.0)),
    (10, (0.0, -0.25, 0.0), (0.0, -0.1875, 0.0)),
    (0, (0.09375, -0.25, 0.0), (0.09375, -0.0625, 0.0)),
    (12, (0.0, -0.5, 0.0), (0.0, -0.25, 0.0)),
    (13, (0.0, -0.25, 0.0), (0.0, -0.1875, 0.0)),
]
# The next bone down the limb, for the direction of a limb. The hands, the feet and the head have none: they take the turn of their parent.
NEXT_BONE = {0: 1, 1: 2, 3: 4, 4: 5, 6: 7, 7: 8, 9: 10, 10: 11, 12: 13, 13: 14}
TURN_FROM = {2: 1, 5: 4, 8: 7, 11: 10, 14: 13}
FOOT_BONES = (11, 14)


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def norm(a):
    n = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 0 else a


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qconj(q):
    return (-q[0], -q[1], -q[2], q[3])


def qrot(q, v):
    p = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), qconj(q))
    return (p[0], p[1], p[2])


def qnorm(q):
    n = math.sqrt(sum(c * c for c in q)) or 1.0
    return tuple(c / n for c in q)


IDENTITY_Q = (0.0, 0.0, 0.0, 1.0)


def arc(a, b):
    """The smallest turn that takes the direction a onto the direction b."""
    a, b = norm(a), norm(b)
    d = dot(a, b)
    if d < -0.999999:
        axis = cross(a, (1.0, 0.0, 0.0))
        if dot(axis, axis) < 1e-6:
            axis = cross(a, (0.0, 1.0, 0.0))
        axis = norm(axis)
        return (axis[0], axis[1], axis[2], 0.0)
    c = cross(a, b)
    return qnorm((c[0], c[1], c[2], 1.0 + d))


def game_rest():
    """(center, pivot) of each bone of the game at rest, hips at the origin."""
    centers, pivots = [], []
    for k, (parent, pos, joint) in enumerate(GAME_BONES):
        if k == 0:
            centers.append((0.0, 0.0, 0.0))
            pivots.append((0.0, 0.0, 0.0))
        else:
            centers.append(add(centers[parent], pos))
            pivots.append(add(centers[parent], joint))
    return centers, pivots


def game_direction(bone):
    """The direction of the limb of a bone in the game at rest: the pivot of the bone to the pivot of the next bone down the limb."""
    _, pivots = game_rest()
    return norm(sub(pivots[NEXT_BONE[bone]], pivots[bone]))


def world_rest(joints):
    """The world (rotation, position) of each joint at rest. joints: (parent, bone, position, rotation) in the file order."""
    out = []
    for parent, _, t, q in joints:
        if parent < 0:
            out.append((q, t))
        else:
            qp, tp = out[parent]
            out.append((qnorm(qmul(qp, q)), add(tp, qrot(qp, t))))
    return out


def bone_joints(joints):
    where = {}
    for k, (_, bone, _, _) in enumerate(joints):
        if bone != NO_BONE and bone not in where:
            where[bone] = k
    return where


def offsets(joints):
    """The fixed turn D of each bone, {bone: quaternion}. Needs the 15 bones."""
    where = bone_joints(joints)
    if len(where) != 15:
        raise ValueError("the skeleton does not have the 15 bones of the game")
    rest = world_rest(joints)
    turns = {}
    for bone in NEXT_BONE:
        here = rest[where[bone]][1]
        there = rest[where[NEXT_BONE[bone]]][1]
        turns[bone] = arc(sub(there, here), game_direction(bone))
    for bone, source in TURN_FROM.items():
        turns[bone] = turns[source]
    return turns


def leg_scale(joints):
    """The number that makes the legs of the model as long as the legs of the game: the height from the hips to the feet."""
    where = bone_joints(joints)
    rest = world_rest(joints)
    _, pivots = game_rest()
    game = sum(pivots[0][1] - pivots[b][1] for b in FOOT_BONES) / 2.0
    model = sum(rest[where[0]][1][1] - rest[where[b]][1][1] for b in FOOT_BONES) / 2.0
    if not model > 0.0:
        raise ValueError("the feet of the model are not below the hips")
    return game / model


def qpow(q, share):
    """The turn q done for the part "share" of the way (0 gives no turn, 1 gives q), by the shortest way."""
    x, y, z, w = q
    if w < 0:
        x, y, z, w = -x, -y, -z, -w
    length = math.sqrt(x * x + y * y + z * z)
    if length < 1e-9:
        return IDENTITY_Q
    half = math.atan2(length, w) * share
    scale = math.sin(half) / length
    return (x * scale, y * scale, z * scale, math.cos(half))


def clavicles(joints):
    """{joint: arm bone} for each joint that has no bone and is the parent of the joint of the upper arm (bone 3 or 6): the shoulder girdle."""
    where = bone_joints(joints)
    out = {}
    for bone in (3, 6):
        k = where.get(bone)
        if k is not None and joints[k][0] >= 0 and joints[joints[k][0]][1] == NO_BONE:
            out[joints[k][0]] = bone
    return out


def pose(joints, bone_turns, hips_position, shoulder_share=0.0):
    """The world (rotation, position) of each joint for a pose of the game. bone_turns: {bone: world turn from the rest}.
    shoulder_share: the part of the turn of an upper arm that its clavicle joint follows (0 to 1). A real shoulder lifts when the arm goes up,
    and the cloth that is bound to it goes with the arm. The game has no clavicle, so without this the cloth stays with the chest."""
    where = bone_joints(joints)
    rest = world_rest(joints)
    d = offsets(joints)
    girdle = clavicles(joints) if shoulder_share > 0 else {}
    out = []
    for k, (parent, bone, t, q) in enumerate(joints):
        if bone != NO_BONE and where.get(bone) == k:
            rot = qnorm(qmul(qmul(bone_turns.get(bone, IDENTITY_Q), d[bone]), rest[k][0]))
        elif parent < 0:
            rot = rest[k][0]
        else:
            rot = qnorm(qmul(out[parent][0], q))
            if k in girdle:
                rot = qnorm(qmul(qpow(bone_turns.get(girdle[k], IDENTITY_Q), shoulder_share), rot))
        if parent < 0:
            position = rest[k][1]
        else:
            position = add(out[parent][1], qrot(out[parent][0], t))
        out.append((rot, position))
    shift = sub(hips_position, out[where[0]][1])
    return [(rot, add(position, shift)) for rot, position in out]


def local_joints(joints, worlds):
    """The joints with the local poses that give these world poses."""
    out = []
    for k, (parent, bone, _, _) in enumerate(joints):
        rot, position = worlds[k]
        if parent < 0:
            out.append((parent, bone, position, rot))
        else:
            qp, tp = worlds[parent]
            out.append((parent, bone, qrot(qconj(qp), sub(position, tp)), qnorm(qmul(qconj(qp), rot))))
    return out


def skin_move(world, rest, point):
    """A point at rest to the same point in a pose: pose * rest^-1."""
    qr, tr = rest
    qa, ta = world
    return add(qrot(qa, qrot(qconj(qr), sub(point, tr))), ta)


def fit(joints, scale=None):
    """The skeleton scaled to the legs of the game, with the hips at the origin. Returns (joints, the scale)."""
    number = leg_scale(joints) if scale is None else scale
    where = bone_joints(joints)
    rest = world_rest(joints)
    origin = rest[where[0]][1]
    out = []
    for parent, bone, t, q in joints:
        out.append((parent, bone, tuple(c * number for c in t), q))
    # The root may be above the hips: move the whole skeleton so that the hips joint stands at the origin.
    moved = world_rest(out)
    shift = tuple(-c for c in moved[where[0]][1])
    first = next(k for k, j in enumerate(out) if j[0] < 0)
    parent, bone, t, q = out[first]
    out[first] = (parent, bone, add(t, shift), q)
    return out, number, origin


def source_table(path):
    """The (parent, pos, joint) rows of body_table in src/game/human_body.c, to test GAME_BONES against."""
    text = Path(path).read_text(encoding="utf-8")
    start = text.index("body_table[NUM_BONES] = {")
    rows = []
    pattern = re.compile(r"\{\s*(\d+),\s*\{([^}]*)\},\s*\{([^}]*)\},")
    for match in pattern.finditer(text[start:text.index("};", start)]):
        pos = tuple(float(x.strip().rstrip("f")) for x in match.group(2).split(","))
        joint = tuple(float(x.strip().rstrip("f")) for x in match.group(3).split(","))
        rows.append((int(match.group(1)), pos, joint))
    return rows
