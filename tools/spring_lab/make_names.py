"""Write FOLDER/joint_names.txt for the spring lab: the node names of the VRM or GLB file, one for each joint of the converted model.

Usage: python -I tools/spring_lab/make_names.py in.vrm FOLDER [--file springs.ini]
It makes the same plan as tools/skin_spring.py, so the joint numbers are the ones in the part files.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import model_convert as mc  # noqa: E402
import model_split as ms  # noqa: E402
import skin_convert as sc  # noqa: E402


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    spring = Path(argv[argv.index("--file") + 1]).read_text(encoding="utf-8") if "--file" in argv else None
    doc, binary = ms.read_document(Path(argv[0]).read_bytes())
    rows = mc.parse_map("x,y,z")
    info = {}
    groups = ms.collect(doc, binary, info)
    to_new, factor = ms.fit(groups, None, rows)
    plan = sc.split_plan_factory("", True, 0, False, [], spring)(doc, binary, groups, info, to_new, factor, rows)
    names = [plan.names[i] for i in plan.order]
    out = Path(argv[1]) / "joint_names.txt"
    out.write_text("\n".join(n.replace("\n", " ") for n in names) + "\n", encoding="utf-8")
    print(f"{len(names)} names written to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
