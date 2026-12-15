"""Write instrumentation/tests/skin_pose_golden.inc: the numbers that the C test of src/common/skin_pose.c must reproduce.

Usage: python -I tools/make_skin_golden.py [--check]

The numbers come from the reference rule in tools/skin_retarget.py, for the model of tools/test_skin_retarget.py (a T pose) and a fixed
set of turns. With --check the tool compares the file with what it would write and exits 1 when they differ, so the C test and the
Python rule cannot drift apart.
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin_retarget as rt  # noqa: E402
import test_skin_retarget as fixture  # noqa: E402

TARGET = Path(__file__).resolve().parent.parent / "instrumentation" / "tests" / "skin_pose_golden.inc"
HIPS = (0.3, -0.2, 0.5)


def matrix(q):
    x, y, z, w = q
    return [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
            2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
            2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]


def text():
    joints = fixture.t_pose()
    rng = random.Random(5)
    turns = {b: fixture.random_turn(rng, 1.1) for b in range(15)}
    worlds = rt.pose(joints, turns, HIPS)
    out = ["/* Made by tools/make_skin_golden.py. Do not edit. */",
           f"static const float golden_hips[3] = {{{', '.join('%.8ff' % v for v in HIPS)}}};",
           "static const float golden_turn[15][9] = {"]
    for b in range(15):
        out.append("    {" + ", ".join("%.8ff" % v for v in matrix(turns[b])) + "},")
    out.append("};")
    out.append(f"static const float golden_pos[{len(worlds)}][3] = {{")
    for _, position in worlds:
        out.append("    {" + ", ".join("%.8ff" % v for v in position) + "},")
    out.append("};")
    return "\n".join(out) + "\n"


def main(argv):
    wanted = text()
    if "--check" in argv:
        if not TARGET.exists() or TARGET.read_text(encoding="utf-8").replace("\r\n", "\n") != wanted:
            print("skin_pose_golden.inc is not what tools/make_skin_golden.py writes", file=sys.stderr)
            return 1
        return 0
    TARGET.write_text(wanted, encoding="utf-8", newline="\n")
    print(f"{TARGET}: written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
