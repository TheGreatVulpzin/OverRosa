"""Run the spring step of the game (the library spring_sim.dll) with a canned motion, for the spring lab (slice S5c)."""
import ctypes
import math
import subprocess
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DLL = ROOT / "work" / "spring_lab" / "spring_sim.dll"
BUILD = ROOT / "tools" / "spring_lab" / "build.cmd"

MOTIONS = ["stand", "run forward", "run and stop", "run and turn", "run backward", "strafe", "jump", "run in a circle", "sway side to side", "sway and turn"]


def load_library():
    if not DLL.exists():
        raise RuntimeError(f"{DLL} is missing. Run {BUILD} first.")
    lib = ctypes.CDLL(str(DLL))
    lib.sim_load.restype = ctypes.c_void_p
    lib.sim_load.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t]
    lib.sim_free.argtypes = [ctypes.c_void_p]
    lib.sim_joints.argtypes = [ctypes.c_void_p]
    lib.sim_chains.argtypes = [ctypes.c_void_p]
    lib.sim_reset.argtypes = [ctypes.c_void_p]
    lib.sim_floor.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_float]
    lib.sim_last_inside.argtypes = [ctypes.c_void_p]
    lib.sim_step.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_float, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    lib.sim_rest.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    return lib


def check_bytes(lib, data):
    """None when the game accepts the file, else the reason."""
    why = ctypes.create_string_buffer(200)
    handle = lib.sim_load(data, len(data), why, 200)
    if not handle:
        return why.value.decode("ascii", "replace") or "refused"
    lib.sim_free(handle)
    return None


class Sim:
    def __init__(self, lib, data):
        self.lib = lib
        why = ctypes.create_string_buffer(200)
        self.handle = lib.sim_load(data, len(data), why, 200)
        if not self.handle:
            raise ValueError(why.value.decode("ascii", "replace"))
        self.joints = lib.sim_joints(self.handle)
        rest = np.zeros((self.joints, 3), np.float32)
        parent = np.zeros(self.joints, np.int32)
        lib.sim_rest(self.handle, rest.ctypes.data, parent.ctypes.data)
        self.rest = rest.astype(np.float64)
        self.parent = parent.tolist()
        self.out = np.zeros((self.joints, 12), np.float32)
        self.down = np.array([0, -1, 0], np.float32)

    def close(self):
        if self.handle:
            self.lib.sim_free(self.handle)
            self.handle = None

    def reset(self):
        self.lib.sim_reset(self.handle)

    def floor(self, height):
        self.lib.sim_floor(self.handle, 0 if height is None else 1, 0.0 if height is None else height)

    def step(self, pose, dt=1.0 / 60.0):
        pose = np.ascontiguousarray(pose, np.float32)
        self.lib.sim_step(self.handle, pose.ctypes.data, dt, None, self.down.ctypes.data, self.out.ctypes.data)
        return self.out.reshape(self.joints, 12)


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def rot_z(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def rot_y(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def motion_state(name, t, speed, forward=1.0):
    """The body at time t: (position, yaw, gait phase, step amount 0..1). The body faces +z when forward is 1 (-z when it is -1)."""
    pos = np.zeros(3)
    yaw = 0.0 if forward > 0 else math.pi
    phase, amount = 0.0, 0.0
    ahead = np.array([math.sin(yaw), 0.0, math.cos(yaw)])
    side = np.array([math.cos(yaw), 0.0, -math.sin(yaw)])
    ramp = min(1.0, max(0.0, (t - 0.4) / 0.5))
    if name == "stand":
        return pos, yaw, 0.0, 0.0
    if name == "run forward":
        # A speed that rises in 0.5 seconds, then stays: the distance is the integral.
        k = t - 0.4
        dist = 0.0 if k <= 0 else speed * k * k if k < 0.5 else speed * (0.25 + (k - 0.5))
        pos = ahead * dist
        amount = ramp
    elif name == "run and stop":
        cycle = t % 4.0
        if cycle < 0.4:
            dist, amount = 0.0, 0.0
        elif cycle < 0.9:
            k = (cycle - 0.4)
            dist, amount = speed * k * k / 1.0, k / 0.5
        elif cycle < 2.4:
            dist, amount = speed * 0.25 + speed * (cycle - 0.9), 1.0
        elif cycle < 2.6:
            k = cycle - 2.4
            dist, amount = speed * 0.25 + speed * 1.5 + speed * (k - 2.5 * k * k), 1.0 - k / 0.2
        else:
            dist, amount = speed * 0.25 + speed * 1.5 + speed * 0.1, 0.0
        pos = ahead * dist
    elif name == "run and turn":
        # The body runs and turns around by 180 degrees every 1.6 seconds, as fast as the game lets a player turn.
        period = 1.6
        n, k = divmod(t, period)
        turn = min(1.0, k / 0.25)
        heading = yaw + math.pi * (n + (turn * turn * (3 - 2 * turn)))
        ahead = np.array([math.sin(heading), 0.0, math.cos(heading)])
        # Integrate the path with small steps: the body always runs toward its heading.
        p, tt = np.zeros(3), 0.0
        while tt < t:
            nn, kk = divmod(tt, period)
            tn = min(1.0, kk / 0.25)
            h = yaw + math.pi * (nn + tn * tn * (3 - 2 * tn))
            p += speed * np.array([math.sin(h), 0.0, math.cos(h)]) * 0.01
            tt += 0.01
        pos, yaw, amount = p, heading, 1.0
    elif name == "run backward":
        v = ramp
        pos = -ahead * speed * 0.5 * max(0.0, t - 0.4)
        amount = v
    elif name == "strafe":
        pos = side * speed * 0.7 * max(0.0, t - 0.4)
        amount = ramp
    elif name == "jump":
        k = t % 1.6
        if k > 0.3:
            u = min(1.0, (k - 0.3) / 0.8)
            pos = np.array([0.0, 4.0 * 0.8 * u * (1 - u), 0.0])
            pos = pos + ahead * speed * 0.5 * (t - 0.3)
        amount = 0.0
    elif name == "sway side to side":
        # The body stays on its place and rocks from side to side. The camera follows the hips, so the picture looks like a camera that rocks
        # around a still body, and the chains swing from the move. The speed sets the rate.
        pos = side * 0.35 * math.sin(2.0 * math.pi * 0.25 * speed * t)
        return pos, yaw, 0.0, 0.0
    elif name == "sway and turn":
        # The body turns left and right on the spot.
        return pos, yaw + 0.9 * math.sin(2.0 * math.pi * 0.25 * speed * t), 0.0, 0.0
    elif name == "run in a circle":
        radius = 4.0
        ang = (speed / radius) * max(0.0, t - 0.4)
        pos = np.array([radius * (1 - math.cos(ang)), 0.0, radius * math.sin(ang)])
        yaw = ang + (0.0 if forward > 0 else math.pi)
        amount = ramp
    phase = 2.0 * math.pi * 2.6 * t
    return pos, yaw, phase, amount


class Rig:
    """Pose matrices for a body that moves and swings its legs. The legs are the joints that carry the bones of the legs (the bones 9 to 14 of the game)."""

    LEGS = {12: (+1, 0.0), 13: (+1, 1.0), 14: (+1, 0.0), 9: (-1, 0.0), 10: (-1, 1.0), 11: (-1, 0.0)}

    # The bones of the arms in the game: 3 4 5 are the left upper arm, the lower arm and the hand. 6 7 8 are the right ones.
    # The model rests in a T pose (arms out). The upper arm turns down to the side of the body, and it swings against the leg of its side.
    ARM_DOWN = 1.15

    def __init__(self, parent, bone, rest):
        self.parent, self.rest = parent, rest
        self.leg = {}
        self.arm = {}
        for j, b in enumerate(bone):
            if b in self.LEGS:
                self.leg[j] = self.LEGS[b]
            elif b in (3, 6):
                # +1 when the arm points to +x at rest. The sign of x says which way "down" turns.
                self.arm[j] = (1.0 if rest[j][0] >= rest[0][0] else -1.0, 0.0 if b == 3 else math.pi)

    def pose(self, pos, yaw, phase, amount):
        n = len(self.parent)
        out = np.zeros((n, 12))
        R = [None] * n
        T = [None] * n
        base_r = rot_y(yaw)
        for j in range(n):
            p = self.parent[j]
            if p < 0:
                rp, tp = base_r, pos
            else:
                rp, tp = R[p], T[p]
            if j in self.arm:
                side, offset = self.arm[j]
                d = rot_x(0.5 * amount * math.sin(phase + offset)) @ rot_z(-side * self.ARM_DOWN)
                c = self.rest[j]
                R[j] = rp @ d
                T[j] = rp @ (c - d @ c) + tp
            elif j in self.leg:
                side, knee = self.leg[j]
                swing = 0.6 * amount * math.sin(phase + (0.0 if side > 0 else math.pi))
                if knee:
                    swing = 0.5 * amount * max(0.0, math.sin(phase + (0.0 if side > 0 else math.pi) + 1.2)) * 1.4
                    swing = -abs(swing)
                d = rot_x(swing)
                c = self.rest[j]
                R[j] = rp @ d
                T[j] = rp @ (c - d @ c) + tp
            else:
                # No swing: the joint has the matrix of its parent, so there is no product to compute.
                R[j], T[j] = (rp, tp) if p >= 0 else (rp, np.asarray(tp, np.float64))
            out[j, :9] = R[j].reshape(9)
            out[j, 9:] = T[j]
        return out
