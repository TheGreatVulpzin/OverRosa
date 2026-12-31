"""Build the folder of a mod from a source folder, then check it.

    python -I tools/pack_mod.py <source folder> <mods folder> [--scale S] [--map x,y,z] [--flip-v] [--smooth]
                                [--check <overrosa_pack.exe>] [--force]

The source folder holds a mod.ini and the files of the mod in the folders of the slots (texture, sound, model, content,
data/city.sbc, data/building, data/block). The tool writes the mod to <mods folder>/<id>, where <id> is the id in
mod.ini:

  - a model that is a .glb or an .obj file becomes a .csm file (tools/model_convert.py, docs/model-convert.md),
  - every other file of a slot is copied as it is,
  - CREDITS.txt, LICENSE.txt, README.md, icon.png and preview.png are copied, and they are not in files.txt,
  - a file that names no slot is left out and the tool says so,
  - files.txt lists the size and the SHA-256 of each file.

Then it runs overrosa_pack on the mods folder (the rules that the host and the client use). The exit code is 0 when
the check passes. A mod folder that exists is never replaced unless --force is given.

A mod can need a library of OverRosa ("requires=overrosa.lib 1.0"). When the mods folder does not have it, or with
--force, the tool puts it there too, from the folder "library" next to the tool or of the repository.
"""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_convert  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SLOT_FOLDERS = {
    "texture": {".png", ".dds"},
    "data/texture": {".png", ".dds"},
    "sound": {".wav", ".ogg"},
    "model": {".csm", ".glb", ".obj", ".png"},
    "data": {".sbc"},
    "data/building": {".sbb"},
    "data/block": {".sbl"},
    # The records of items, vehicles and bodies (slices S3, S4 and S5d). The client and the host check them with their readers.
    "content": {".ini"},
}
# The files for people at the top of a mod. The host keeps them and gives them to no client (host_catalog.c, is_mod_document).
DOCUMENTS = {"credits.txt", "license.txt", "readme.md", "icon.png", "preview.png"}
# The SDK has the pack tool and the libraries next to this file.
CHECKERS = [Path(__file__).resolve().parent / "overrosa_pack.exe", ROOT / "build/hook/overrosa_pack.exe"]
LIBRARIES = [Path(__file__).resolve().parent / "library", ROOT / "library"]
ID_RULE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,62}$")


def read_needs(source):
    """The ids of the mods in "requires" and "optional"."""
    ids = []
    for line in (source / "mod.ini").read_text(encoding="utf-8", errors="replace").splitlines():
        key, _, value = line.partition("=")
        if key.lstrip().startswith("["):
            break
        if key.strip() in ("requires", "optional"):
            ids += [one.split()[0] for one in value.split(",") if one.strip()]
    return ids


def add_libraries(source, mods, options):
    """Build each library that the mod needs and that the mods folder does not have."""
    for mod_id in read_needs(source):
        library = next((folder / mod_id for folder in LIBRARIES if (folder / mod_id / "mod.ini").is_file()), None)
        if library is None or ((mods / mod_id).exists() and not options.force):
            continue
        # The options of the command line are for the models of the author.
        plain = argparse.Namespace(scale=1.0, map="x,y,z", flip_v=False, smooth=False, force=options.force)
        _, target, count = build(library, mods, plain)
        print(f"pack_mod: {mod_id}: {count} files in {target} (a library that the mod needs)")
        add_libraries(library, mods, options)


def read_id(source):
    manifest = source / "mod.ini"
    if not manifest.is_file():
        raise SystemExit(f"pack_mod: {manifest} is missing")
    for line in manifest.read_text(encoding="utf-8", errors="replace").splitlines():
        key, _, value = line.partition("=")
        if key.strip() == "id":
            value = value.strip()
            if not ID_RULE.match(value) or ".." in value:
                raise SystemExit(f"pack_mod: the id '{value}' is not a plain name")
            return value
    raise SystemExit("pack_mod: mod.ini has no id")


def slot_of(relative):
    """The folder of the slot of a path such as 'data/block/a.sbl', or None."""
    parent = relative.parent.as_posix()
    if parent in SLOT_FOLDERS and relative.suffix.lower() in SLOT_FOLDERS[parent]:
        return parent
    return None


def build(source, mods, options):
    mod_id = read_id(source)
    target = mods / mod_id
    if target.exists():
        if not options.force:
            raise SystemExit(f"pack_mod: {target} exists. Use --force to replace it.")
        # Only a folder that holds a mod.ini is a mod folder that this tool may replace.
        if not (target / "mod.ini").is_file():
            raise SystemExit(f"pack_mod: {target} is not a mod folder, it stays")
        shutil.rmtree(target)
    target.mkdir(parents=True)
    written = []
    for path in sorted(source.rglob("*")):
        if not path.is_file() or path.is_symlink():
            continue
        relative = path.relative_to(source)
        if relative.as_posix() == "mod.ini":
            shutil.copy2(path, target / "mod.ini")
            continue
        if relative.as_posix().lower() in DOCUMENTS:
            shutil.copy2(path, target / relative)
            continue
        slot = slot_of(relative)
        if slot is None:
            print(f"pack_mod: skipped {relative.as_posix()} (not a mod file)")
            continue
        out_relative = relative
        data = path.read_bytes()
        if slot == "model" and path.suffix.lower() in (".glb", ".obj"):
            try:
                data, verts, tris = model_convert.convert(data, path.name, options.scale, options.map, options.flip_v, options.smooth)
            except model_convert.ConvertError as error:
                raise SystemExit(f"pack_mod: {relative.as_posix()}: {error}")
            out_relative = relative.with_suffix(".csm")
            print(f"pack_mod: {relative.as_posix()} -> {out_relative.as_posix()} ({verts} vertices, {tris} triangles)")
        destination = target / out_relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        written.append((out_relative.as_posix(), data))
    lines = [f"{hashlib.sha256(data).hexdigest()} {len(data)} {name}" for name, data in written]
    (target / "files.txt").write_text("\n".join(lines) + ("\n" if lines else ""), encoding="ascii")
    return mod_id, target, len(written)


def main(argv):
    parser = argparse.ArgumentParser(description="Build the folder of a mod and check it.")
    parser.add_argument("source")
    parser.add_argument("mods")
    parser.add_argument("--scale", type=float, default=1.0)
    parser.add_argument("--map", default="x,y,z")
    parser.add_argument("--flip-v", action="store_true")
    parser.add_argument("--smooth", action="store_true")
    parser.add_argument("--check", metavar="EXE", default=str(next((exe for exe in CHECKERS if exe.is_file()), CHECKERS[1])),
                        help="the pack tool that checks the result (the default is the one next to this file, or build/hook/overrosa_pack.exe)")
    parser.add_argument("--no-check", action="store_true", help="do not run the check")
    parser.add_argument("--force", action="store_true", help="replace a mod folder that exists")
    options = parser.parse_args(argv)
    source, mods = Path(options.source), Path(options.mods)
    if not source.is_dir():
        raise SystemExit(f"pack_mod: {source} is not a folder")
    mods.mkdir(parents=True, exist_ok=True)
    mod_id, target, count = build(source, mods, options)
    print(f"pack_mod: {mod_id}: {count} files in {target}")
    add_libraries(source, mods, options)
    if options.no_check:
        return 0
    checker = Path(options.check)
    if not checker.is_file():
        print(f"pack_mod: check skipped: {checker} not found (build the target overrosa_pack)")
        return 0
    result = subprocess.run([str(checker), str(mods)])
    return result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
