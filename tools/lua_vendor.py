"""Check and update the Lua of third_party/lua.

third_party/lua/src is the source of a release of Lua with two patches on it: 1-fixes.patch has the corrections of the Lua authors that came
after the release, and 2-overrosa.patch has the changes of OverRosa. The check takes both patches off again and compares each file with
ORIGINAL.sha256, the hashes of the files of the release. So a change that is in no patch fails, and the check needs no download.

Usage:
    python -I tools/lua_vendor.py                     check
    python -I tools/lua_vendor.py --write ORIGINAL    after a change in src: make 2-overrosa.patch again
    python -I tools/lua_vendor.py --update ORIGINAL   for a new release: put both patches on it and write src and the hashes

ORIGINAL is the folder src of the unpacked archive of lua.org. For a new release first check the SHA-256 of the archive, empty 1-fixes.patch,
and add the corrections that https://www.lua.org/bugs.html lists after that release.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LUA = ROOT / "third_party" / "lua"
FIXES, OURS = "1-fixes.patch", "2-overrosa.patch"
HASHES = "ORIGINAL.sha256"
# The programs, and the libraries that a script must not have.
LEFT_OUT = {"lua.c", "luac.c", "linit.c", "liolib.c", "loslib.c", "ldblib.c", "loadlib.c"}


def git(folder, *arguments, input_bytes=None, good=(0,)):
    """Run git outside of a repository, with no setting of the user that changes the ends of the lines."""
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(Path(folder).parent), GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)
    for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
        env.pop(name, None)
    result = subprocess.run(["git", "-c", "core.autocrlf=false", *arguments], cwd=folder, env=env, input=input_bytes, capture_output=True)
    if result.returncode not in good:
        raise SystemExit(f"lua_vendor: git {arguments[0]}: {result.stderr.decode(errors='replace').strip()}")
    return result.stdout


def read_text_bytes(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def copy_sources(source, target):
    target.mkdir(parents=True, exist_ok=True)
    for path in sorted(source.iterdir()):
        if path.suffix in (".c", ".h") and path.name not in LEFT_OUT:
            (target / path.name).write_bytes(read_text_bytes(path))


def apply(folder, patch, reverse=False):
    data = read_text_bytes(patch)
    if data.strip():
        git(folder, "apply", "--whitespace=nowarn", *(["-R"] if reverse else []), "-", input_bytes=data)


def hashes(folder):
    return {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(folder.iterdir())}


def saved_hashes():
    lines = (LUA / HASHES).read_text(encoding="utf-8").splitlines()
    return {name: value for value, name in (line.split() for line in lines if line and not line.startswith("#"))}


def check(work):
    copy_sources(LUA / "src", work / "src")
    present = {path.name for path in (LUA / "src").iterdir()}
    apply(work / "src", LUA / OURS, reverse=True)
    apply(work / "src", LUA / FIXES, reverse=True)
    found, expected = hashes(work / "src"), saved_hashes()
    bad = sorted(name for name in expected.keys() | found.keys() | present if found.get(name) != expected.get(name))
    for name in bad:
        print(f"third_party/lua/src/{name}: not the file of the release after the patches come off")
    print(f"lua_vendor: {len(expected)} files, {len(bad)} problem(s)")
    return 1 if bad else 0


def write(work, original):
    copy_sources(original, work / "a")
    if hashes(work / "a") != saved_hashes():
        raise SystemExit("lua_vendor: this is not the release of ORIGINAL.sha256")
    apply(work / "a", LUA / FIXES)
    copy_sources(LUA / "src", work / "b")
    patch = git(work, "diff", "--no-index", "--no-color", "--no-renames", "a", "b", good=(0, 1))
    # "a/a/lvm.c" and "b/b/lvm.c" become the usual names.
    patch = patch.replace(b" a/a/", b" a/").replace(b" b/b/", b" b/").replace(b" a/b/", b" a/").replace(b" b/a/", b" b/")
    (LUA / OURS).write_bytes(patch)
    print(f"lua_vendor: wrote {OURS}, {patch.count(b'diff --git')} files")
    return 0


def update(work, original):
    copy_sources(original, work / "src")
    lines = [f"{value}  {name}" for name, value in hashes(work / "src").items()]
    apply(work / "src", LUA / FIXES)
    apply(work / "src", LUA / OURS)
    shutil.rmtree(LUA / "src", ignore_errors=True)
    copy_sources(work / "src", LUA / "src")
    head = "# SHA-256 of the files of the release of Lua, before the patches. Made by tools/lua_vendor.py.\n"
    (LUA / HASHES).write_bytes((head + "\n".join(lines) + "\n").encode())
    print(f"lua_vendor: wrote {len(lines)} files")
    return 0


def main():
    parser = argparse.ArgumentParser(description="Check and update the Lua of third_party/lua.")
    choice = parser.add_mutually_exclusive_group()
    choice.add_argument("--write", metavar="ORIGINAL", type=Path)
    choice.add_argument("--update", metavar="ORIGINAL", type=Path)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="lua_vendor_") as name:
        work = Path(name)
        if options.write:
            return write(work, options.write)
        if options.update:
            return update(work, options.update)
        return check(work)


if __name__ == "__main__":
    sys.exit(main())
