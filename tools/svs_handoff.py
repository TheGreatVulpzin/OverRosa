"""Make the patches and the notes that SubVulpes needs after a change of OverRosa.

Usage:
    python -I tools/svs_handoff.py [--head COMMIT]

It runs tools/export_base_patches.py into work/svs-patches (with --check, so a patch that does not fit the base is found here), runs the API
snapshot check, and prints what the SVS session must do: the patches to apply and the command that updates the copy of the host module. It does
not touch the SubVulpes folder. SubVulpes has its own session and its own rules.
"""
import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def run(*args):
    return subprocess.run([sys.executable, "-I", *args], cwd=ROOT, check=False)


def main(argv):
    parser = argparse.ArgumentParser(description="Make the patches and notes for SubVulpes.")
    parser.add_argument("--head", default="HEAD")
    args = parser.parse_args(argv)
    out = ROOT / "work" / "svs-patches"
    if run("tools/export_base_patches.py", str(out), "--head", args.head, "--check").returncode != 0:
        return 1
    if run("tools/api_snapshot.py").returncode != 0:
        return 1
    print()
    print(f"Patches: {out}  (INDEX.txt lists the files)")
    print("In the SVS session, from the SubVulpes folder:")
    print(f"  git apply --3way {out}\\simulation.patch   (and tables.patch, protocol.patch when they exist)")
    print("  tools\\overrosa\\update.ps1   (copies the host module and writes PIN.txt)")
    print("Read docs/changes-for-hosts.md for the API lines of this change.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
