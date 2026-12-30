"""Tests of tools/pack_mod.py: a source folder becomes a mod folder, a model is converted, a bad input stops the tool.

Usage: python -I tools/test_pack_mod.py
The last test runs build/hook/overrosa_pack.exe when it exists (build the target overrosa_pack first).
"""
from pathlib import Path
import hashlib
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "instrumentation/client"))
import pack_mod  # noqa: E402
import smoke  # noqa: E402

failures = 0
SQUARE = b"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf 1/1 2/2 3/3 4/4\n"


def check(name, ok):
    global failures
    print(("PASS " if ok else "FAIL ") + name, flush=True)
    if not ok:
        failures += 1


def run(*arguments):
    try:
        return pack_mod.main([str(a) for a in arguments])
    except SystemExit as stop:
        return stop.code if isinstance(stop.code, int) else 2


def make_source(folder, mod_id="test.pack", obj=SQUARE):
    (folder / "texture").mkdir(parents=True)
    (folder / "model").mkdir()
    (folder / "mod.ini").write_text(f"id={mod_id}\nname=Test\nversion=1\nformat=2\n", encoding="ascii")
    (folder / "texture/desert01.png").write_bytes(smoke.png_file(16, 16, (1, 2, 3)))
    (folder / "model/crate.obj").write_bytes(obj)
    (folder / "readme.txt").write_text("not a slot", encoding="ascii")


def test_record_slots():
    """The folder content/ is a slot: a record file is packed, a file of another kind there is left out. items/ is no slot."""
    check("items is not a slot", pack_mod.slot_of(Path("items/gun.ini")) is None)
    check("content is a slot", pack_mod.slot_of(Path("content/body.ini")) == "content")
    check("a png in content is not a slot", pack_mod.slot_of(Path("content/a.png")) is None)


def main():
    test_record_slots()
    work = Path(tempfile.mkdtemp(prefix="packtest_"))
    try:
        source, mods = work / "source", work / "mods"
        make_source(source)
        check("the build works", run(source, mods, "--no-check") == 0)
        mod = mods / "test.pack"
        check("the model is converted to .csm", (mod / "model/crate.csm").is_file() and not (mod / "model/crate.obj").exists())
        check("the model file is a CSMo version 2 file", (mod / "model/crate.csm").read_bytes()[:8] == b"CSMo\x02\x00\x00\x00")
        check("the picture is copied as it is", (mod / "texture/desert01.png").read_bytes() == (source / "texture/desert01.png").read_bytes())
        check("a file with no slot is left out", not (mod / "readme.txt").exists())
        listing = (mod / "files.txt").read_text(encoding="ascii").splitlines()
        picture = (mod / "texture/desert01.png").read_bytes()
        check("files.txt lists the size and the hash of each file",
              len(listing) == 2 and f"{hashlib.sha256(picture).hexdigest()} {len(picture)} texture/desert01.png" in listing)
        check("a mod folder that exists is not replaced", run(source, mods, "--no-check") != 0)
        check("--force replaces it", run(source, mods, "--no-check", "--force") == 0)
        (mods / "other").mkdir()
        check("a folder that is not a mod is never removed", run(source, work / "mods2", "--no-check") == 0 and (mods / "other").is_dir())
        # A folder with the id of the mod that has no mod.ini stays.
        (mods / "plain").mkdir()
        (mods / "plain/keep.txt").write_text("keep", encoding="ascii")
        plain = work / "plain_source"
        make_source(plain, "plain")
        check("a folder with no mod.ini stays even with --force", run(plain, mods, "--no-check", "--force") != 0 and (mods / "plain/keep.txt").is_file())

        bad = work / "bad_source"
        make_source(bad, "test.bad", b"v 0 0 0\nf 1 2 3\n")
        check("a bad model stops the tool", run(bad, work / "mods3", "--no-check") != 0)
        no_ini = work / "no_ini"
        no_ini.mkdir()
        check("a source with no mod.ini stops the tool", run(no_ini, work / "mods4", "--no-check") != 0)
        weird = work / "weird_source"
        make_source(weird, "../escape")
        check("an id with .. stops the tool", run(weird, work / "mods5", "--no-check") != 0)

        needs = work / "needs_source"
        make_source(needs, "test.needs")
        with open(needs / "mod.ini", "a", encoding="ascii") as text:
            text.write("requires=overrosa.lib 1.0, test.other\n")
        check("a mod that needs the library builds", run(needs, work / "mods8", "--no-check") == 0)
        check("the library comes along", (work / "mods8/overrosa.lib/content/effects.ini").is_file()
              and (work / "mods8/overrosa.lib/model/ball.csm").is_file() and not (work / "mods8/test.other").exists())
        check("a mod with no need gets no library", not (mods / "overrosa.lib").exists())

        check("content/lq.ini of the library is new", subprocess.run([sys.executable, "-I", str(ROOT / "library/overrosa.lib/make_lq.py"), "--check"]).returncode == 0)
        checker = ROOT / "build/hook/overrosa_pack.exe"
        if checker.is_file():
            check("the pack tool accepts the mod", run(source, work / "mods6", "--check", checker) == 0)
            check("the pack tool accepts the library", run(ROOT / "library/overrosa.lib", work / "mods9", "--check", checker) == 0)
            damaged = work / "damaged"
            make_source(damaged, "test.damaged")
            (damaged / "texture/desert01.png").write_bytes(smoke.png_file(16, 16, (1, 2, 3))[:-5])
            check("the pack tool refuses a cut picture", run(damaged, work / "mods7", "--check", checker) != 0)
        else:
            print("SKIP the tests that need build/hook/overrosa_pack.exe")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print(f"{failures} checks failed" if failures else "pack_mod tests passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
