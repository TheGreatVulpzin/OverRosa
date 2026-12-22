"""Compares the movement of the local player in two frame logs (slice S13).

Usage: python -I tools/movement_compare.py A.csv B.csv [--skip N] [--max-pos U] [--max-percent P] [--max-air-frames N]

Run both logs with the same script, seed and fixed tick clock (see tools/smoke_script.py), and with SR_FRAME_LOG=1. The columns pl_x to pl_ground of each
log hold the position, the velocity and the ground flag of the human of the local player. A hash only says that two runs differ. These numbers say by how
much, and the limits below decide if the movement is the same for a person.

What it checks, with the default limit:
  position error   the largest distance between the two positions in one frame           at most 0.02 units
  speed            the largest horizontal step in one frame                                         at most 1 percent apart
  distance walked  the sum of the horizontal steps                                        at most 1 percent apart
  jump height      the largest rise above the lowest point of the run                     at most 1 percent apart
  air time         the number of frames with no ground under the feet                     at most 1 frame apart
Exit code: 0 when every check passes, 1 when one fails, 2 when a log has no usable data.
"""
import argparse
import csv
import math
import sys

COLUMNS = ("pl_x", "pl_y", "pl_z", "pl_vx", "pl_vy", "pl_vz", "pl_ground")
SKIP_DEFAULT = 30


class Track:
    """The rows of one log, as lists of numbers."""

    def __init__(self, rows):
        self.pos = [(r[0], r[1], r[2]) for r in rows]
        self.vel = [(r[3], r[4], r[5]) for r in rows]
        self.ground = [int(r[6]) for r in rows]

    def __len__(self):
        return len(self.pos)


def load(path, skip):
    """Reads a log. A frame in which the player has no human (all zero) is left out."""
    with open(path, newline="") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames is None or any(c not in reader.fieldnames for c in COLUMNS):
            raise ValueError(f"{path}: no columns {COLUMNS[0]} to {COLUMNS[-1]} (run the game with a build that has them)")
        rows = []
        for index, row in enumerate(reader):
            if index < skip:
                continue
            values = [float(row[c]) for c in COLUMNS]
            if all(v == 0 for v in values[:6]):
                continue
            rows.append(values)
    return Track(rows)


def distance_walked(track):
    return sum(math.hypot(b[0] - a[0], b[2] - a[2]) for a, b in zip(track.pos, track.pos[1:]))


def jump_height(track):
    heights = [p[1] for p in track.pos]
    return max(heights) - min(heights)


def max_speed(track):
    """The largest horizontal step between two frames. The velocity column is not used: the field vel of the human does not follow the position in
    this client, so it stays zero."""
    return max((math.hypot(b[0] - a[0], b[2] - a[2]) for a, b in zip(track.pos, track.pos[1:])), default=0.0)


def air_frames(track):
    return sum(1 for g in track.ground if g == 0)


def percent_apart(a, b):
    """The difference as a percent of the larger value. Two zeros are 0 percent apart."""
    top = max(abs(a), abs(b))
    return 0.0 if top == 0 else 100.0 * abs(a - b) / top


def position_error(a, b):
    """The largest and the root mean square distance between the positions of the common frames, and the frame of the largest."""
    count = min(len(a), len(b))
    if count == 0:
        return 0.0, 0.0, -1
    worst, worst_at, total = 0.0, 0, 0.0
    for i in range(count):
        d = math.dist(a.pos[i], b.pos[i])
        total += d * d
        if d > worst:
            worst, worst_at = d, i
    return worst, math.sqrt(total / count), worst_at


def compare(a, b, max_pos, max_percent, max_air_frames):
    """Returns the lines of the report and the number of failed checks."""
    worst, rms, at = position_error(a, b)
    checks = [
        ("position error", worst, f"{worst:.5f} units at frame {at}, rms {rms:.5f}", worst <= max_pos),
    ]
    for name, fa, fb in (
        ("speed", max_speed(a), max_speed(b)),
        ("distance walked", distance_walked(a), distance_walked(b)),
        ("jump height", jump_height(a), jump_height(b)),
    ):
        p = percent_apart(fa, fb)
        checks.append((name, p, f"{fa:.4f} and {fb:.4f}, {p:.3f} percent apart", p <= max_percent))
    da = abs(air_frames(a) - air_frames(b))
    checks.append(("air time", da, f"{air_frames(a)} and {air_frames(b)} frames, {da} apart", da <= max_air_frames))
    lines = [f"frames compared: {min(len(a), len(b))} (A has {len(a)}, B has {len(b)})"]
    failed = 0
    for name, _, text, ok in checks:
        lines.append(f"  {'ok  ' if ok else 'FAIL'} {name:<16} {text}")
        failed += 0 if ok else 1
    if len(a) != len(b):
        lines.append("  note: the logs have a different number of frames, so the frames after the shorter log are not compared")
    return lines, failed


def main(argv=None):
    parser = argparse.ArgumentParser(description="Compare the movement of the local player in two frame logs.")
    parser.add_argument("a")
    parser.add_argument("b")
    parser.add_argument("--skip", type=int, default=SKIP_DEFAULT, help="frames left out at the start (default 30)")
    parser.add_argument("--max-pos", type=float, default=0.02, help="the limit of the position error, in units")
    parser.add_argument("--max-percent", type=float, default=1.0, help="the limit for speed, distance and jump height")
    parser.add_argument("--max-air-frames", type=int, default=1, help="the limit for the air time")
    args = parser.parse_args(argv)
    try:
        a, b = load(args.a, args.skip), load(args.b, args.skip)
    except (OSError, ValueError) as error:
        print(f"FAIL {error}", file=sys.stderr)
        return 2
    if len(a) == 0 or len(b) == 0:
        print("FAIL a log has no frame with a human for the local player", file=sys.stderr)
        return 2
    lines, failed = compare(a, b, args.max_pos, args.max_percent, args.max_air_frames)
    print("\n".join(lines))
    print("PASS" if failed == 0 else f"FAIL {failed} check(s)")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
