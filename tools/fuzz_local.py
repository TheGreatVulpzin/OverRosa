"""Run a fuzz target on a machine with no clang (Windows, Visual Studio build tools).

Usage: python -I tools/fuzz_local.py [target] [iterations]      (default: media 200000)

tools/overfuzz.py is the real fuzzer (libFuzzer and AddressSanitizer, clang). This tool is the stand in for a PC that has no clang: it
builds the same harness and the same sources of the target with cl, adds a guard allocator (instrumentation/fuzz_local/guard_alloc.h: a
block ends at the end of a page and the next page cannot be read, so a read or a write past a heap block stops the program), and feeds
it random changes of the seed files (instrumentation/fuzz_local/fuzz_driver.c). The seeds are those of overfuzz.py. A static array is not
guarded. Output and corpus go to build/fuzz_local. Exit code 0 means no crash.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import overfuzz  # noqa: E402

VCVARS = [
    r"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
]


def find_vcvars(x86=False):
    for path in VCVARS:
        if x86:
            path = path.replace("vcvars64", "vcvars32")
        if Path(path).exists():
            return path
    raise SystemExit("fuzz_local: vcvars64.bat not found. Install the Visual Studio build tools.")


def main(argv):
    name = argv[0] if argv else "media"
    iterations = int(argv[1]) if len(argv) > 1 else 200000
    if name not in overfuzz.TARGETS:
        raise SystemExit(f"fuzz_local: the targets are {', '.join(overfuzz.TARGETS)}")
    target = overfuzz.TARGETS[name]
    folder = ROOT / "build" / "fuzz_local" / name
    (folder / "corpus").mkdir(parents=True, exist_ok=True)
    (folder / "obj").mkdir(exist_ok=True)
    overfuzz.add_seeds(name, folder)
    exe = folder / f"fuzz_{name}.exe"
    sources = [str(ROOT / "instrumentation" / "fuzz_local" / "fuzz_driver.c"), str(ROOT / "instrumentation" / "tests" / target.harness)]
    sources += [str(ROOT / s) for s in target.sources]
    # The build has no optimization, so a recursion of a script needs a large stack.
    # A batch file avoids the quote rules of "cmd /c" with a long line.
    guard = ROOT / "instrumentation" / "fuzz_local" / "guard_alloc.h"
    lines = ["@echo off", f'call "{find_vcvars(target.x86)}" >nul 2>nul',
             f'cl /nologo {"/std:c11 " if target.x86 else ""}/FI"{guard}" /Od /W3 /D_CRT_SECURE_NO_WARNINGS /I"{ROOT / "src" / "common"}" /I"{ROOT / "src" / "host"}" '
             + "".join(f'/I"{ROOT / i}" ' for i in target.includes) + "".join(f'/D{d} ' for d in target.defines)
             + " ".join(f'"{s}"' for s in sources) + f' /Fe:"{exe}" "/Fo{(folder / "obj").as_posix()}/" /link /MAP /STACK:16777216']
    script = folder / "build.bat"
    script.write_text("\r\n".join(lines) + "\r\n")
    build = subprocess.run(["cmd", "/c", str(script)], cwd=ROOT, capture_output=True, text=True, errors="replace")
    if not exe.exists():
        print(build.stdout[-3000:], build.stderr[-1000:])
        raise SystemExit("fuzz_local: the build failed")
    seeds = sorted(p for p in (folder / "corpus").iterdir() if p.is_file())[:64]
    print(f"{name}: {len(seeds)} seeds, {iterations} mutations")
    result = subprocess.run([str(exe), str(iterations)] + [str(p) for p in seeds])
    return result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
