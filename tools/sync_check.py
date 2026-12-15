#!/usr/bin/env python3
"""Check an update from the base (OpenSubRosa24) before it is merged.

The check lists the new commits of the base, tries the merge in a scratch checkout, and reports the files
that would conflict and the new commits that touch a file that OverRosa changed (tools/base_delta.py).
Your files stay as they are. A person decides each conflict: see docs/base.md.

Usage:
    python -I tools/sync_check.py                 fetch upstream, then check upstream/main
    python -I tools/sync_check.py --no-fetch      do not fetch
    python -I tools/sync_check.py --upstream REF  check another commit of the base
Exit code: 0 when there is nothing new or the merge is clean, 1 when files conflict.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import base_delta  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent


def run(root, *args, check=True):
    done = subprocess.run(["git", "-c", "user.name=sync_check", "-c", "user.email=sync@example.com", *args], cwd=root, capture_output=True,
                          check=False)
    if check and done.returncode != 0:
        raise SystemExit(f"sync_check: git {' '.join(args)} failed: {done.stderr.decode(errors='replace').strip()}")
    return done


def check(root, upstream, head="HEAD"):
    """Return a dict: commits [(sha, subject)], touched (files that the new commits change), risky (touched and
    changed by OverRosa), conflicts (files that the trial merge could not merge)."""
    log = run(root, "log", "--format=%h\t%s", f"{head}..{upstream}").stdout.decode(errors="replace").splitlines()
    commits = [tuple(line.split("\t", 1)) for line in log]
    result = {"commits": commits, "touched": [], "risky": [], "conflicts": []}
    if not commits:
        return result
    base = run(root, "merge-base", head, upstream).stdout.decode().strip()
    result["touched"] = sorted(set(run(root, "diff", "--name-only", base, upstream).stdout.decode().splitlines()))
    changed = {path for _, path, _, _ in base_delta.delta(root, base, head)[0]}
    result["risky"] = [path for path in result["touched"] if path in changed]
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder) / "trial"
        run(root, "worktree", "add", "--detach", "-q", str(work), head)
        try:
            merged = run(work, "merge", "--no-commit", "--no-ff", upstream, check=False)
            if merged.returncode != 0:
                result["conflicts"] = run(work, "diff", "--name-only", "--diff-filter=U").stdout.decode().splitlines()
                result["merge_error"] = merged.stdout.decode(errors="replace").strip()[-300:] if not result["conflicts"] else ""
            run(work, "merge", "--abort", check=False)
        finally:
            run(root, "worktree", "remove", "--force", str(work), check=False)
    return result


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--upstream", default="upstream/main")
    parser.add_argument("--no-fetch", action="store_true")
    args = parser.parse_args(argv)
    if not args.no_fetch and args.upstream.startswith("upstream/"):
        run(ROOT, "fetch", "-q", "upstream")
    result = check(ROOT, args.upstream)
    if not result["commits"]:
        print(f"sync_check: {args.upstream} has nothing new. OverRosa is up to date.")
        return 0
    print(f"sync_check: {len(result['commits'])} new commit(s) in {args.upstream}")
    for sha, subject in result["commits"]:
        print(f"  {sha} {subject}")
    print(f"files touched: {len(result['touched'])}; also changed by OverRosa: {len(result['risky'])}")
    for path in result["risky"]:
        print(f"  watch: {path}")
    if result["conflicts"] or result.get("merge_error"):
        print(f"the merge conflicts in {len(result['conflicts'])} file(s):")
        for path in result["conflicts"]:
            print(f"  conflict: {path}")
        if result.get("merge_error"):
            print(result["merge_error"])
        return 1
    print("the merge is clean. Run: git merge upstream/main on a branch, build, test, then commit (docs/base.md).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
