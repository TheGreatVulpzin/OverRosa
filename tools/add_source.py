"""Add a new .c file of src/common to every build list that has its sibling (a helper for the slices that add a reader).

Usage:
    python -I tools/add_source.py NEW.c AFTER.c [--dry-run]

Each list that names AFTER.c (CMakeLists.txt, instrumentation/targets.cmake, tools/overfuzz.py, tools/overfuzz.ps1) also gets NEW.c right after
it, unless it has NEW.c already. Give the paths as they are written in the lists, for example src/common/body_records.c. The tool changes only
the text of those lists and prints each file that it changed. Check the build after it: a list that has AFTER.c but needs no NEW.c is rare, and
a target that links code that calls NEW.c but has no AFTER.c is not found by this tool.
"""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LISTS = ["CMakeLists.txt", "instrumentation/targets.cmake", "tools/overfuzz.py", "tools/overfuzz.ps1"]


def spell(path, style):
    """The path as one list writes it: python uses quotes and commas, powershell uses backslashes."""
    if style == "ps1":
        return path.replace("/", "\\")
    return path


def patch_text(text, new, after, style):
    """Return (new text, number of places changed)."""
    after_s, new_s = spell(after, style), spell(new, style)
    if new_s in text:
        return text, 0
    if style == "py":
        old = f"'{after_s}'"
        return text.replace(old, f"{old}, '{new_s}'"), text.count(old)
    return text.replace(after_s, f"{after_s} {new_s}"), text.count(after_s)


def run(new, after, dry=False, root=ROOT, log=print):
    changed = 0
    for name in LISTS:
        path = Path(root) / name
        if not path.exists():
            continue
        data = path.read_bytes().decode("utf-8")
        text, places = patch_text(data, new, after, "py" if name.endswith(".py") else ("ps1" if name.endswith(".ps1") else "cmake"))
        if places and not dry:
            path.write_bytes(text.encode("utf-8"))
        if places:
            changed += 1
            log(f"{name}: {places} place(s)")
    return changed


def main(argv):
    parser = argparse.ArgumentParser(description="Add a .c file to the build lists that have its sibling.")
    parser.add_argument("new")
    parser.add_argument("after")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    if not (ROOT / args.new).exists():
        print(f"add_source: {args.new} does not exist", file=sys.stderr)
        return 1
    if run(args.new, args.after, args.dry_run) == 0:
        print("add_source: no list needed a change")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
