"""Run a command while busy workers use the CPU, to see how a program reacts to other load.

Use: python -I tools/cpu_load.py WORKERS -- COMMAND [ARGS]
WORKERS busy processes start before the command and stop after it. Only the processes that this tool starts are stopped.
"""
import multiprocessing
import subprocess
import sys


def busy():
    x = 0
    while True:
        x = (x * 31 + 7) % 1000003


def main():
    if len(sys.argv) < 4 or sys.argv[2] != "--":
        print(__doc__)
        return 2
    workers = [multiprocessing.Process(target=busy, daemon=True) for _ in range(int(sys.argv[1]))]
    for w in workers:
        w.start()
    try:
        return subprocess.call(sys.argv[3:])
    finally:
        for w in workers:
            w.terminate()
        for w in workers:
            w.join()


if __name__ == "__main__":
    multiprocessing.freeze_support()
    sys.exit(main())
