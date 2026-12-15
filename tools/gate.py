#!/usr/bin/env python3
"""The gate: run on this PC the same steps that the CI runs, in the same order.

The steps come from .github/workflows/ci.yml, so the gate and the CI cannot drift apart: a new test
that is added to the CI is in the gate at once. A step that only sets up the CI (a "uses:" step) is
left out. The jobs "fuzz" and "docker" need clang or a container, so the default jobs are
repo, windows and native. Use --job to pick others.

Usage:
    python -I tools/gate.py                  run the default jobs, stop at the first failure
    python -I tools/gate.py --keep-going     run every step and list all the failures
    python -I tools/gate.py --list           show the steps and run nothing
    python -I tools/gate.py --job repo       run one job (the option can repeat)
    python -I tools/gate.py --from 12        start at step 12 of the list (after a fix)

Never run it while the game is open: the build replaces the executables.
"""
import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORKFLOW = ROOT / ".github" / "workflows" / "ci.yml"
DEFAULT_JOBS = ["repo", "windows", "native"]


def parse_workflow(text):
    """Return [(job, step name, shell, command)] for every step that has a run: key."""
    steps = []
    job = None
    current = None
    block = None  # (indent, lines) while a run: | block is open

    def close():
        nonlocal current, block
        if block is not None and current is not None:
            current["run"] = "\n".join(block[1]).strip()
        block = None
        if current is not None and current.get("run"):
            steps.append((job, current.get("name", "(no name)"), current.get("shell"), current["run"]))
        current = None

    for line in text.splitlines():
        if block is not None:
            if line.strip() == "" or len(line) - len(line.lstrip()) >= block[0]:
                block[1].append(line[block[0]:] if line.strip() else "")
                continue
            current["run"] = "\n".join(block[1]).strip()
            block = None
        m = re.match(r"^  ([A-Za-z0-9_-]+):\s*$", line)
        if m and not line.startswith("   "):
            close()
            job = m.group(1)
            continue
        m = re.match(r"^      - (name|uses|run|shell): ?(.*)$", line)
        if m:
            close()
            current = {m.group(1): m.group(2).strip()}
            continue
        m = re.match(r"^        (name|uses|run|shell|with|if): ?(.*)$", line)
        if m and current is not None:
            key, value = m.group(1), m.group(2).strip()
            if key == "run" and value in ("|", ">"):
                block = (10, [])
            else:
                current[key] = value
    close()
    return steps


def command_for(shell, run):
    """The program and the arguments for a step on this system."""
    if shell == "pwsh":
        exe = "pwsh" if os.name != "nt" else "powershell"
        return [exe, "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", run]
    if os.name == "nt":
        return ["cmd", "/c", run.replace("\n", " & ")]
    return ["bash", "-c", run]


def select(steps, jobs):
    return [s for s in steps if s[0] in jobs]


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--job", action="append", help="a job of the workflow (repeat to run several)")
    parser.add_argument("--keep-going", action="store_true", help="do not stop at the first failure")
    parser.add_argument("--list", action="store_true", help="show the steps and run nothing")
    parser.add_argument("--from", dest="start", type=int, default=1, help="the number of the first step to run")
    args = parser.parse_args(argv)
    steps = select(parse_workflow(WORKFLOW.read_text(encoding="utf-8")), args.job or DEFAULT_JOBS)
    if not steps:
        print("gate: no step found in the workflow", file=sys.stderr)
        return 2
    if args.list:
        for number, (job, name, shell, run) in enumerate(steps, 1):
            print(f"{number:3} [{job}] {name}")
        return 0
    results = []
    began = time.time()
    for number, (job, name, shell, run) in enumerate(steps, 1):
        if number < args.start:
            continue
        print(f"--- {number}/{len(steps)} [{job}] {name}", flush=True)
        t = time.time()
        code = subprocess.run(command_for(shell, run), cwd=ROOT).returncode
        results.append((number, job, name, code, time.time() - t))
        if code != 0:
            print(f"FAILED with code {code}", flush=True)
            if not args.keep_going:
                break
    print("\n=== gate summary")
    failed = [r for r in results if r[3] != 0]
    for number, job, name, code, seconds in results:
        print(f"{'PASS' if code == 0 else 'FAIL'} {number:3} [{job}] {name} ({seconds:.0f} s)")
    print(f"{len(results) - len(failed)} passed, {len(failed)} failed, {time.time() - began:.0f} s")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
