"""Run a smoke script with the native client, or check its grammar.

Usage:
  python -I tools/smoke_script.py <script.txt> [--game FOLDER] [--exe FILE] [--files FOLDER] [--crop X0,Y0,X1,Y1] [--keep-bmp]
  python -I tools/smoke_script.py --check <script.txt> [...]

The scenario "script" of the smoke client (src/standalone/client_smoke_script.inc) reads the steps from a text file, so a new capture needs no
new build of the client. The grammar is in the header of that file. --check reads the same grammar here without a run, and is part of the CI.

Only one run works at a time: two runs share work/smoke_run, and each one deletes the files of the other. The lock file work/smoke_run.lock holds
the number of the process of the run. A second run stops with an error (exit 2) and names the first. A lock of a process that is gone is dropped.

A run stops with an error when the exe is older than a file of src/ (the build was not done, or it failed). --allow-stale turns the check off.

A run copies the game folder (default build/client_test) to work/smoke_run, adds the files of --files (a folder with model/ and data/ inside,
for example the output of skin_convert --split) and runs the exe (default build/hook/overrosa_client_native_smoke.exe). The captures go to
work/smoke_run/out/shots, as BMP and PNG. Do not run it while the game is open.
"""
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

MAX_STEPS = 256
MAX_LINE = 160
KEYS = ("w", "a", "s", "d", "space", "1", "r", "shift", "e", "g", "h", "j", "c", "tab", "pageup", "pagedown", "fire")


def check_text(text):
    """Return the list of problems (empty when the script is good). The same rules as script_read in client_smoke_script.inc."""
    problems = []
    steps = 0
    for number, raw in enumerate(text.splitlines(), 1):
        if len(raw) >= MAX_LINE:
            problems.append(f"line {number} is too long")
            continue
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        steps += 1
        word, _, rest = line.partition(" ")
        rest = rest.strip()
        ok = False
        if word == "env":
            ok = "=" in rest and not rest.startswith("=")
        elif word == "click":
            ok = bool(rest)
        elif word == "shot":
            ok = bool(rest) and len(rest) < 40 and not re.search(r"[/\\: ]", rest)
        elif word == "spawn_crowd":
            ok = bool(re.fullmatch(r"\d+", rest)) and 0 < int(rest) <= 200
        elif word == "spawn_car":
            parts = rest.split()
            try:
                ok = (len(parts) in (1, 3, 4) and re.fullmatch(r"\d+", parts[0]) and 0 < int(parts[0]) <= 200 and
                      (len(parts) == 1 or (re.fullmatch(r"\d+", parts[1]) and re.fullmatch(r"\d+", parts[2]) and int(parts[2]) >= 1 and
                                          int(parts[1]) + int(parts[2]) <= 13 and (len(parts) == 3 or parts[3] in ("0", "1")))))
            except ValueError:
                ok = False
        elif word == "cruise":
            parts = rest.split()
            try:
                ok = (len(parts) == 4 and re.fullmatch(r"\d+", parts[0]) and 0 < int(parts[0]) <= 10000 and 0 <= float(parts[1]) <= 5 and
                      1 <= float(parts[2]) <= 300 and -90 <= float(parts[3]) <= 90)
            except ValueError:
                ok = False
        elif word == "wreck":
            ok = bool(re.fullmatch(r"\d+", rest)) and 1 <= int(rest) <= 50
        elif word == "explode":
            parts = rest.split()
            try:
                ok = len(parts) == 2 and all(0 <= float(p) <= 1 for p in parts)
            except ValueError:
                ok = False
        elif word == "buy":
            parts = rest.split()
            ok = len(parts) == 2 and all(re.fullmatch(r"\d+", p) for p in parts) and 3 <= int(parts[0]) <= 11 and 1 <= int(parts[1]) <= 20
        elif word == "blast":
            parts = rest.split()
            try:
                ok = len(parts) == 2 and all(0 <= float(p) <= 1 for p in parts)
            except ValueError:
                ok = False
        elif word == "chaos":
            parts = rest.split()
            try:
                ok = (len(parts) in (4, 7) and re.fullmatch(r"\d+", parts[0]) and 0 < int(parts[0]) <= 100000 and
                      all(0 <= float(p) <= 0.05 for p in parts[1:4]) and
                      (len(parts) == 4 or (0 <= float(parts[4]) <= 500 and 0 <= float(parts[5]) <= 500 and 0 < float(parts[6]) <= 50)))
            except ValueError:
                ok = False
        elif word == "teleport":
            parts = rest.split()
            try:
                ok = len(parts) == 3 and all(abs(float(p)) <= 2000 for p in parts)
            except ValueError:
                ok = False
        elif word == "phase":
            ok = rest in ("1", "2", "3")
        elif word in ("wait", "menu_wait"):
            ok = bool(re.fullmatch(r"\d+", rest)) and 0 < int(rest) <= 100000
        elif word == "spawn_human":
            parts = rest.split()
            try:
                a, b = float(parts[0]), float(parts[1])
                ok = len(parts) == 2 and 0.5 < a < 100 and -10 < b < 10
            except (ValueError, IndexError):
                ok = False
        elif word == "look":
            parts = rest.split()
            try:
                ok = len(parts) == 2 and -180 <= float(parts[0]) <= 180 and -90 <= float(parts[1]) <= 90
            except ValueError:
                ok = False
        elif word == "appearance":
            parts = rest.split()
            try:
                ok = 2 <= len(parts) <= 4 and 0 <= int(parts[0]) < 4096 and (0 <= int(parts[1]) <= 8 or int(parts[1]) == 255) and (len(parts) < 3 or 0 <= int(parts[2]) < 8)
                ok = ok and (len(parts) < 4 or 0.5 <= float(parts[3]) <= 2)
            except ValueError:
                ok = False
        elif word == "variants":
            match = re.fullmatch(r"(\d+) (\d+)((?: [a-z0-9_]{1,31}=[a-z0-9_]{1,31})+)", rest)
            ok = match is not None and int(match.group(1)) < 4096 and int(match.group(2)) <= 8
        elif word == "sun":
            try:
                ok = 0 <= float(rest) <= 360
            except ValueError:
                ok = False
        elif word == "timelapse":
            match = re.fullmatch(r"([0-9.]+) ([0-9.]+) (\d{1,6})", rest)
            try:
                ok = match is not None and float(match.group(1)) <= 720 and float(match.group(2)) <= 720 and 0 < int(match.group(3)) <= 100000
            except ValueError:
                ok = False
        elif word == "meteor":
            ok = rest == ""
        elif word in ("moon", "year"):
            try:
                ok = 0 <= float(rest) <= 1
            except ValueError:
                ok = False
        elif word == "shadows":
            ok = bool(re.fullmatch(r"[01] [01] [01]", rest))
        elif word == "list_players":
            ok = rest.isdigit() and 1 <= int(rest) <= 200
        elif word == "gametype":
            ok = bool(re.fullmatch(r"[0-4]", rest))
        elif word == "freecam" and rest.startswith("sky "):
            parts = rest.split()[1:]
            try:
                ok = len(parts) == 3 and -180 <= float(parts[0]) <= 180 and -90 <= float(parts[1]) <= 90 and 0 <= float(parts[2]) <= 2000
            except ValueError:
                ok = False
        elif word == "freecam" and rest.startswith("orbit "):
            parts = rest.split()[1:]
            try:
                ok = (len(parts) == 6 and parts[0].isdigit() and 0 < int(parts[0]) <= 20000 and 0 <= float(parts[1]) <= 1 and abs(float(parts[2])) <= 2000
                      and abs(float(parts[3])) <= 90 and 0 <= float(parts[4]) <= 1 and abs(float(parts[5])) <= 4)
            except ValueError:
                ok = False
        elif word == "freecam" and rest.startswith("fly "):
            parts = rest.split()[1:]
            try:
                ok = (len(parts) in (4, 5) and all(abs(float(v)) <= 4000 for v in parts[:3]) and parts[3].isdigit()
                      and 0 < int(parts[3]) <= 20000 and (len(parts) == 4 or abs(float(parts[4])) <= 3600))
            except ValueError:
                ok = False
        elif word == "freecam":
            parts = rest.split()
            try:
                ok = (len(parts) == 3 and -180 <= float(parts[0]) <= 180 and 0.2 <= float(parts[1]) <= 20
                      and -5 <= float(parts[2]) <= 5)
            except ValueError:
                ok = False
        elif word in ("aim", "destroy", "glass"):
            ok = rest == ""
        elif word == "help":
            ok = rest in ("on", "off")
        elif word == "wheel":
            ok = bool(re.fullmatch(r"-?\d+", rest)) and 1 <= abs(int(rest)) <= 20
        elif word == "view":
            ok = rest in ("first", "third")
        elif word == "sweep":
            parts = rest.split()
            try:
                ok = (len(parts) == 3 and 0 < len(parts[0]) < 40 and not any(c in parts[0] for c in "/\\:")
                      and -180 <= float(parts[1]) <= 180 and 1 <= int(parts[2]) <= 72)
            except ValueError:
                ok = False
        elif word == "turn":
            parts = rest.split()
            try:
                ok = (len(parts) in (3, 5) and -360 <= float(parts[0]) <= 360 and 1 <= int(parts[1]) <= 2000
                      and parts[2] in ("snap", "linear", "smooth"))
                if ok and len(parts) == 5:
                    ok = (0 < len(parts[3]) < 40 and not any(c in parts[3] for c in "/\\:") and 1 <= int(parts[4]) <= int(parts[1]))
            except ValueError:
                ok = False
        elif word == "give":
            ok = bool(re.fullmatch(r"[^\s:]+:[^\s:]+ [01]", rest)) and len(rest) < 80
        elif word == "place":
            ok = bool(re.fullmatch(r"[^\s:]+:[^\s:]+( -?\d+(\.\d+)?){4}", rest)) and len(rest) < 80
        elif word == "effect":
            ok = bool(re.fullmatch(r"[^\s:]+:[^\s:]+( -?\d+(\.\d+)?){3}", rest)) and len(rest) < 80
        elif word == "heard":
            ok = bool(re.fullmatch(r"[^\s:]+:[^\s:]+", rest)) and len(rest) < 80
        elif word == "hold":
            ok = rest == "none" or (bool(rest) and all(k in KEYS for k in rest.split("+")))
        elif word in ("mark", "motion"):
            ok = bool(rest) and len(rest) < 40 and not re.search(r"[/\\: ]", rest)
        elif word == "record":
            ok = rest == "stop" or bool(re.fullmatch(r"start \d+", rest) and 1 <= int(rest.split()[1]) <= 2000)
        elif word == "keys":
            parts = rest.split()
            try:
                ok = (len(parts) in (2, 4) and (parts[0] == "none" or all(k in KEYS for k in parts[0].split("+")))
                      and 1 <= int(parts[1]) <= 2000)
                if ok and len(parts) == 4:
                    ok = (0 < len(parts[2]) < 40 and not any(c in parts[2] for c in "/\\:") and 1 <= int(parts[3]) <= int(parts[1]))
            except ValueError:
                ok = False
        elif word == "cleanup":
            ok = rest == ""
        elif word == "leave":
            ok = rest in ("", "editor")
        if not ok:
            problems.append(f"line {number} is not a step of the grammar")
    if steps == 0:
        problems.append("no step")
    if steps > MAX_STEPS:
        problems.append(f"more than {MAX_STEPS} steps")
    return problems


def stale_source(exe):
    """Return the newest source file that is newer than the exe, or None. A run of an old exe proves nothing about the new code."""
    built = Path(exe).stat().st_mtime
    newest, newest_time = None, built
    paths = [ROOT / "CMakeLists.txt"]
    for pattern in ("*.c", "*.h", "*.inc"):
        paths.extend((ROOT / "src").rglob(pattern))
    for path in paths:
        if path.stat().st_mtime > newest_time:
            newest, newest_time = path, path.stat().st_mtime
    return newest


LOCK = ROOT / "work" / "smoke_run.lock"
LOCK_MAX_AGE = 3600.0  # seconds. A process number can be used again, so a very old lock does not count.


def process_alive(pid):
    """True when a process with this number runs. On Windows os.kill(pid, 0) would END the process, so ask the system."""
    if os.name == "nt":
        import ctypes
        kernel = ctypes.windll.kernel32
        handle = kernel.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            return False
        code = ctypes.c_ulong()
        ok = kernel.GetExitCodeProcess(handle, ctypes.byref(code))
        kernel.CloseHandle(handle)
        return bool(ok) and code.value == 259  # STILL_ACTIVE
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def read_lock():
    """The (pid, start time) in the lock file, or (0, 0.0) when it is empty or not readable."""
    for _ in range(3):
        try:
            parts = LOCK.read_text().split()
            return int(parts[0]), float(parts[1])
        except (OSError, ValueError, IndexError):
            time.sleep(0.2)  # the other run may be writing the file just now
    return 0, 0.0


def take_lock():
    """Take the lock of the runs. Return None when it is ours, or a text that names the run that holds it."""
    LOCK.parent.mkdir(parents=True, exist_ok=True)
    for _ in range(2):
        try:
            handle = os.open(str(LOCK), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
        except FileExistsError:
            pid, started = read_lock()
            if pid and process_alive(pid) and time.time() - started < LOCK_MAX_AGE:
                return f"process {pid}, started {time.strftime('%H:%M:%S', time.localtime(started))}"
            try:
                LOCK.unlink()  # the run that held it is gone
            except OSError:
                return "a lock file that cannot be removed"
            continue
        with os.fdopen(handle, "w") as stream:
            stream.write(f"{os.getpid()} {time.time()}\n")
        return None
    return "a lock that another run took at the same time"


def release_lock():
    if read_lock()[0] == os.getpid():
        try:
            LOCK.unlink()
        except OSError:
            pass


def run(script, game, exe, files, crop=None, keep_bmp=False):
    holder = take_lock()
    if holder is not None:
        print(f"FAIL: another smoke run is active ({holder}). Two runs spoil each other: wait for it, or stop it.")
        return 2
    try:
        return run_locked(script, game, exe, files, crop, keep_bmp)
    finally:
        release_lock()


def run_locked(script, game, exe, files, crop=None, keep_bmp=False):
    import bmp_to_png
    work = ROOT / "work" / "smoke_run"
    if work.exists():
        shutil.rmtree(work)
    shutil.copytree(game, work)
    if files:
        shutil.copytree(files, work, dirs_exist_ok=True)
    out = work / "out"
    (out / "shots").mkdir(parents=True)
    env = os.environ.copy()
    # The seed of the random numbers and the time of a frame are fixed, so two runs of a script are the same, frame by frame (see os_seed_set and
    # prop_clips_fixed_step). A value that is already in the environment wins.
    if crop:
        env["SR_SMOKE_CROP"] = crop
    env.setdefault("SR_SEED", "1")
    env.setdefault("SR_FIXED_FRAME_MS", "16.6667")
    env.update(SR_SMOKE="script", SR_SMOKE_SCRIPT=str(Path(script).resolve()), SR_SMOKE_OUTPUT=str(out), SR_TRACE="3")
    # A value of SR_SMOKE_SHOTS that is already in the environment wins: a run that only times the game sets it to "none", because a capture of each frame costs time.
    env.setdefault("SR_SMOKE_SHOTS", "*")
    log = open(work / "run.log", "w")
    result = subprocess.run([str(exe)], cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=600)
    log.close()
    text = (work / "run.log").read_text(errors="replace")
    passed = "SMOKE PASS script" in text
    for shot in sorted((out / "shots").glob("*.bmp")):
        bmp_to_png.convert(shot)
        # By default only the PNG stays: a run with many captures would fill the disk with BMP files.
        if not keep_bmp:
            shot.unlink()
    print("PASS" if passed else f"FAIL (exit {result.returncode}, see {work / 'run.log'})")
    return 0 if passed else 1


def main(argv):
    if argv and argv[0] == "--check":
        bad = 0
        for name in argv[1:]:
            for problem in check_text(Path(name).read_text(encoding="utf-8")):
                print(f"{name}: {problem}")
                bad += 1
        return 1 if bad else 0
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("script")
    parser.add_argument("--game", default=str(ROOT / "build" / "client_test"))
    parser.add_argument("--exe", default=str(ROOT / "build" / "hook" / "overrosa_client_native_smoke.exe"))
    parser.add_argument("--files", default=None)
    parser.add_argument("--keep-bmp", action="store_true", help="keep the BMP file of each capture (it is deleted after the PNG is made)")
    parser.add_argument("--crop", default=None, help="x0,y0,x1,y1 from the top left: keep only this part of each capture (less disk for a run with many captures)")
    parser.add_argument("--allow-stale", action="store_true", help="run an exe that is older than the sources")
    args = parser.parse_args(argv)
    if not Path(args.exe).exists():
        print(f"FAIL: {args.exe} does not exist. Build it first.")
        return 2
    newer = None if args.allow_stale else stale_source(args.exe)
    if newer is not None:
        print(f"FAIL: {args.exe} is older than {newer.relative_to(ROOT)}. Build it again, or pass --allow-stale.")
        return 2
    problems = check_text(Path(args.script).read_text(encoding="utf-8"))
    if problems:
        print("\n".join(problems))
        return 1
    return run(args.script, args.game, args.exe, args.files, args.crop, args.keep_bmp)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
