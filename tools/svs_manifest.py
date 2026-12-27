"""List the files of the host module that another server (SubVulpes) takes, and the owner of each shared file.

The list is the include closure of src/host: each header that a file of the host reads, and the C file next to that header, and so on. A C file
with no header of its own comes from the build: the sources that the tests of the conformance kit link. So a new include or a new source can not
leave the list, because the CI runs the check.

The conformance kit is the list KIT: test programs that need only the files of the host module. A server builds them with its own copy and runs
them. When they pass, the copy is whole and it talks the same bytes as OverRosa.

Usage:
    python -I tools/svs_manifest.py            compare docs/svs-manifest.txt and docs/ownership.md with the code
    python -I tools/svs_manifest.py --write    write both files
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import export_base_patches  # noqa: E402

MANIFEST = "docs/svs-manifest.txt"
OWNERSHIP = "docs/ownership.md"
# A server has its own files.c (the reads and writes of its own disk layer).
OWN_OF_THE_SERVER = {"files.c"}
# The host as a program of its own, for the tests of this repository.
NOT_FOR_A_SERVER = {"host_service.c"}
TARGETS = "instrumentation/targets.cmake"
KIT = ("test_host_proto", "test_wire_golden", "test_media_check")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.MULTILINE)


def with_lists(root, text):
    """Return the text with each list of CMakeLists.txt, such as ${MOD_RECORD_SOURCES}, in the place of its name."""
    lists = root / "CMakeLists.txt"
    for name, value in re.findall(r"^set\((MOD_\w+_SOURCES)\s([^)]*)\)", lists.read_text(encoding="utf-8") if lists.is_file() else "", re.MULTILINE):
        text = text.replace("${" + name + "}", value)
    return text


def kit_sources(root):
    """Return (the files of the tests of the kit, the sources of src/ that they link)."""
    text = with_lists(root, (root / TARGETS).read_text(encoding="utf-8"))
    tests, sources = set(), set()
    for name in KIT:
        found = re.search(r"add_executable\(" + name + r"\s([^)]*)\)", text)
        if not found:
            raise SystemExit(f"svs_manifest: {TARGETS} has no program {name}")
        for path in found.group(1).split():
            (sources if path.startswith("src/") else tests).add(path)
    waiting = sorted(tests)
    while waiting:
        path = root / waiting.pop()
        for name in INCLUDE.findall(path.read_text(encoding="utf-8")):
            near = path.parent / name
            if "/" not in name and near.is_file() and near.relative_to(root).as_posix() not in tests:
                tests.add(near.relative_to(root).as_posix())
                waiting.append(near.relative_to(root).as_posix())
    return sorted(tests), sorted(sources)


def closure(root):
    """Return the paths from src/ of the files of the host module, in order."""
    src = root / "src"
    waiting = sorted(p for p in (src / "host").iterdir() if p.suffix in (".c", ".h") and p.name not in NOT_FOR_A_SERVER)
    waiting += [root / name for name in kit_sources(root)[1]]
    found = set()
    while waiting:
        path = waiting.pop()
        if path in found:
            continue
        found.add(path)
        for name in INCLUDE.findall(path.read_text(encoding="utf-8")):
            for folder in (path.parent, src / "host", src / "common"):
                header = folder / name
                if header.is_file():
                    break
            else:
                raise SystemExit(f"svs_manifest: {path.relative_to(root).as_posix()} includes {name}, which is not in src/host or src/common")
            waiting.append(header)
            code = header.with_suffix(".c")
            if code.is_file() and code.name not in OWN_OF_THE_SERVER:
                waiting.append(code)
    return sorted(p.relative_to(src).as_posix() for p in found)


def manifest_text(files):
    head = ["# The files of the host module that a server takes from OverRosa. Paths start at src/.",
            "# Made by tools/svs_manifest.py. Do not edit by hand. The server has its own files.c."]
    return "\n".join(head + files) + "\n"


def ownership_text(files, groups, tests):
    lines = ["# The owner of each shared file", "",
             "Made by `tools/svs_manifest.py`. Do not edit by hand. A shared file changes only in the project of its owner (`docs/modular.md`, S11).", "",
             "| Files | Owner | Who takes them | How |", "| --- | --- | --- | --- |",
             "| The game and its packets: all the files that OpenSubRosa24 has | OSR | OR | `git merge upstream/main` |",
             "| The files of the game server that OR changed (list 1) | OSR, and OR for its blocks | SVS | the patches of `tools/export_base_patches.py` |",
             "| The host module (list 2, `docs/svs-manifest.txt`) | OR | SVS | the update script of SVS |",
             "| The script machine (`src/script`, `third_party/lua`, `test_script_vm.c`) | OR | SVS, with step 3 of S8 | the update script of SVS |",
             "| The client of OverRosa (`src/client/overrosa`) and the tools | OR | nobody | |",
             "| The plugin API and `files.c` of the server | SVS | nobody | |", "",
             "## List 1: the files of the game server that OR changed", ""]
    for group, paths in groups:
        lines += [f"- {group}: " + ", ".join(f"`{p}`" for p in paths)]
    lines += ["", "## List 2: the host module", ""]
    lines += [f"- `src/{name}`" for name in files]
    lines += ["", "## The conformance kit", "",
              "Test programs that need only list 2. A server builds them with its own copy and runs them after each update. Programs: " +
              ", ".join(f"`{name}`" for name in KIT) + ". Files:", ""]
    lines += [f"- `{name}`" for name in tests]
    return "\n".join(lines) + "\n"


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args(argv)
    files = closure(ROOT)
    wanted = {MANIFEST: manifest_text(files), OWNERSHIP: ownership_text(files, sorted(export_base_patches.GROUPS.items()), kit_sources(ROOT)[0])}
    old = 0
    for name, text in wanted.items():
        path = ROOT / name
        if args.write:
            path.write_text(text, encoding="utf-8", newline="\n")
        elif not path.is_file() or path.read_text(encoding="utf-8") != text:
            print(f"svs_manifest: {name} is old. Run: python -I tools/svs_manifest.py --write")
            old = 1
    print(f"svs_manifest: {len(files)} files of the host module")
    return old


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
