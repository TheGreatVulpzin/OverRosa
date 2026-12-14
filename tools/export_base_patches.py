#!/usr/bin/env python3
"""Write the changes that OverRosa made to the server files of the base as patches, for SubVulpes.

SubVulpes has its own copy of the game server code and edits the same files. A merge cannot serve,
because SubVulpes must not take the client. Each group below becomes one patch file. SubVulpes
applies it with a three way apply (git apply --3way), which reports a conflict only where it
changed the same lines. The host module is not here: SubVulpes vendors it with its pin.

Usage:
    python -I tools/export_base_patches.py OUT_FOLDER [--base COMMIT] [--head COMMIT] [--check]

--check applies every patch to a clean checkout of the base, so a patch that does not fit the
base is found here and not in SubVulpes.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The commit of OpenSubRosa24 that the import started from (docs/base.md).
BASE_COMMIT = "999b24b87e5aaf2065a7f1679c5342aef3b9043f"
# One patch for each group. A group is a name and the paths that it covers.
GROUPS = {
    "tables": ["src/include", "src/server/data"],
    "protocol": ["src/net"],
    "simulation": ["src/game"],
}


def git(*args, cwd=None, check=True):
    done = subprocess.run(["git", *args], cwd=cwd or ROOT, capture_output=True, check=False)
    if check and done.returncode != 0:
        raise SystemExit(f"export_base_patches: git {' '.join(args)} failed: {done.stderr.decode(errors='replace').strip()}")
    return done


def commit_of(name):
    return git("rev-parse", "--verify", name + "^{commit}").stdout.decode().strip()


def build_patch(base, head, paths):
    """Return (patch bytes, list of 'status path' lines) for the paths between two commits."""
    names = git("diff", "--name-status", base, head, "--", *paths).stdout.decode().splitlines()
    patch = git("diff", "--binary", "--no-color", base, head, "--", *paths).stdout
    return patch, names


def export(out, base, head, groups=None):
    """Write the patch files and INDEX.txt. Return {group: file count}."""
    groups = groups or GROUPS
    base, head = commit_of(base), commit_of(head)
    out.mkdir(parents=True, exist_ok=True)
    counts = {}
    lines = [f"base {base}", f"head {head}", ""]
    for name, paths in groups.items():
        patch, names = build_patch(base, head, paths)
        target = out / f"{name}.patch"
        if not names:
            target.unlink(missing_ok=True)
            counts[name] = 0
            continue
        target.write_bytes(patch)
        counts[name] = len(names)
        lines.append(f"[{name}] {len(names)} files")
        lines.extend(f"  {line}" for line in names)
        lines.append("")
    (out / "INDEX.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return counts


def check(out, base):
    """Apply each patch to a clean checkout of the base. Return a list of problems."""
    base = commit_of(base)
    problems = []
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder) / "base"
        git("worktree", "add", "--detach", "-q", str(work), base)
        try:
            for patch in sorted(out.glob("*.patch")):
                done = git("apply", "--check", str(patch.resolve()), cwd=work, check=False)
                if done.returncode != 0:
                    problems.append(f"{patch.name}: {done.stderr.decode(errors='replace').strip()}")
        finally:
            git("worktree", "remove", "--force", str(work), check=False)
    return problems


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("out", help="the folder for the patches")
    parser.add_argument("--base", default=BASE_COMMIT)
    parser.add_argument("--head", default="HEAD")
    parser.add_argument("--check", action="store_true", help="apply every patch to a clean checkout of the base")
    args = parser.parse_args(argv)
    out = Path(args.out)
    counts = export(out, args.base, args.head)
    for name, count in counts.items():
        print(f"{name}: {count} files")
    if args.check:
        problems = check(out, args.base)
        for line in problems:
            print("PROBLEM", line)
        if problems:
            return 1
        print("every patch applies to the base")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
