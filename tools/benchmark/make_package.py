"""Builds the folder and the zip of OVERROSA BENCHMARK, to give to a person who has a strong PC (slice S13).

Usage: python -I tools/benchmark/make_package.py [--game work/orig_game] [--exe build/hook/overrosa_client_native_smoke.exe]
                                                  [--python C:/Python314] [--out work/package]

The package holds: the game for the test (our build, never the original executable), the folder of the game (data, model, shader, sound, texture and
the DLLs), the runlist (runlist.txt, what to run) and the scenes, the report code, a small Python for the report, and the program (BENCHMARK.cmd and benchmark.ps1). It is written in the
ignored folder work/, because it holds files of the game, and it is never committed. No log, no config.txt and no recording goes in.
"""
import argparse
import os
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
GAME_FOLDERS = ("data", "model", "shader", "sound", "texture")
SKIP_LIB = {"test", "tests", "idlelib", "tkinter", "turtledemo", "ensurepip", "pydoc_data", "lib2to3", "site-packages", "__pycache__", "venv", "distutils"}
PYTHON_DLLS = ("_decimal.pyd", "_ctypes.pyd", "libffi-8.dll", "select.pyd", "_socket.pyd", "_hashlib.pyd", "libcrypto-3.dll")

CMD = """@echo off
rem OVERROSA BENCHMARK: double click this file.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0benchmark.ps1"
pause
"""

README = """OVERROSA BENCHMARK

1. Unzip this folder anywhere (a path with no strange letters is best).
2. Double click BENCHMARK.cmd.
3. Type your name, read the page, and answer Y when it asks to start.
4. Do not use the PC until it ends. Then send back the folder in "results" (zipped).

If ffmpeg is on the PATH, the page of the plan asks if you want a video (MP4) of the scene. It is one extra run at the end and it is not part of the numbers.
The report has the numbers of the best, the middle and the worst case, the charts, and a check that the faster modes give the same physics.

The program runs the game by itself. It writes only inside this folder. It uses no network.
It needs Windows 10 or 11 with PowerShell 5 and a graphics card with OpenGL 3.3.
"""


def copy_game(game, dest):
    for name in GAME_FOLDERS:
        shutil.copytree(game / name, dest / name)
    for dll in game.glob("*.dll"):
        shutil.copy2(dll, dest / dll.name)
    for extra in ("Icon.ico",):
        if (game / extra).exists():
            shutil.copy2(game / extra, dest / extra)
    bad = [p for p in dest.rglob("*") if p.suffix.lower() in (".exe", ".log")]
    if bad:
        raise SystemExit("an executable or a log is in the game folder: " + str(bad[0]))


def build_python(source, dest):
    """A small Python of the embedded kind: the interpreter, the zip of the library, and the few extension modules that the report needs."""
    dest.mkdir(parents=True)
    for name in ("python.exe", "python3.dll", "python314.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        shutil.copy2(source / name, dest / name)
    (dest / "DLLs").mkdir()
    for name in PYTHON_DLLS:
        if (source / "DLLs" / name).exists():
            shutil.copy2(source / "DLLs" / name, dest / "DLLs" / name)
    with zipfile.ZipFile(dest / "python314.zip", "w", zipfile.ZIP_DEFLATED) as archive:
        lib = source / "Lib"
        for folder, dirs, files in os.walk(lib):
            dirs[:] = [d for d in dirs if d not in SKIP_LIB]
            for file in files:
                if file.endswith(".py"):
                    path = Path(folder) / file
                    archive.write(path, path.relative_to(lib))
    (dest / "python314._pth").write_text("python314.zip\nDLLs\n.\n")


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--game", default=str(ROOT / "work" / "orig_game"))
    parser.add_argument("--exe", default=str(ROOT / "build" / "hook" / "overrosa_client_native_smoke.exe"))
    parser.add_argument("--python", default="C:/Python314")
    parser.add_argument("--out", default=str(ROOT / "work" / "package"))
    parser.add_argument("--ffmpeg-dir", default="", help="a folder with ffmpeg.exe and its DLLs to put in the package (it is large, so the default is none)")
    args = parser.parse_args(argv)
    game, exe, python, out = Path(args.game), Path(args.exe), Path(args.python), Path(args.out)
    for path in (game, exe, python / "python.exe"):
        if not path.exists():
            print("missing: " + str(path), file=sys.stderr)
            return 2
    package = out / "OverRosa-Benchmark"
    if package.exists():
        shutil.rmtree(package)
    (package / "bin").mkdir(parents=True)
    shutil.copy2(exe, package / "bin" / "overrosa_client_native_smoke.exe")
    copy_game(game, package / "game")
    (package / "scenes").mkdir()
    for scene in (HERE / "scenes").glob("*.txt"):
        shutil.copy2(scene, package / "scenes" / scene.name)
    (package / "tools").mkdir()
    for name in ("report.py",):
        shutil.copy2(HERE / name, package / "tools" / name)
    for name in ("ab_chart.py", "ab_stats.py"):
        shutil.copy2(ROOT / "tools" / name, package / "tools" / name)
    shutil.copy2(HERE / "benchmark.ps1", package / "benchmark.ps1")
    shutil.copy2(HERE / "runlist.txt", package / "runlist.txt")
    (package / "BENCHMARK.cmd").write_text(CMD, newline="\r\n")
    (package / "README.txt").write_text(README, newline="\r\n")
    source = Path(args.ffmpeg_dir)
    if args.ffmpeg_dir and (source / "ffmpeg.exe").exists():
        # The tool of the video option goes in the package: ffmpeg.exe and the DLLs it loads (no ffplay, no ffprobe).
        target = package / "tools" / "ffmpeg"
        target.mkdir()
        for item in source.iterdir():
            if item.is_file() and (item.name == "ffmpeg.exe" or item.suffix.lower() == ".dll"):
                shutil.copy2(item, target / item.name)
    build_python(python, package / "python")
    zip_path = out / "OverRosa-Benchmark.zip"
    if zip_path.exists():
        zip_path.unlink()
    shutil.make_archive(str(zip_path)[:-4], "zip", out, "OverRosa-Benchmark")
    size = sum(p.stat().st_size for p in package.rglob("*") if p.is_file()) / 1e6
    print("folder: %s (%.0f MB)\nzip:    %s (%.0f MB)" % (package, size, zip_path, zip_path.stat().st_size / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
