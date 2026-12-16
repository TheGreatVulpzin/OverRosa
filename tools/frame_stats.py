"""The median, the 95th percentile and the worst of the columns of a frame_log.csv (slice S13).

Usage: python -I tools/frame_stats.py frame_log.csv [--skip N]
The first N frames (default 30) are left out, because a game loads its things in them. The columns are in milliseconds."""
import csv
import statistics
import sys


def main(argv):
    if not argv:
        print(__doc__)
        return 1
    skip = int(argv[argv.index("--skip") + 1]) if "--skip" in argv else 30
    with open(argv[0], newline="") as handle:
        rows = list(csv.DictReader(handle))[skip:]
    if not rows:
        print("no frames")
        return 1
    print(f"{len(rows)} frames")
    print(f"{'column':<24}{'median':>9}{'p95':>9}{'worst':>9}")
    for name in rows[0]:
        values = sorted(float(r[name]) for r in rows)
        print(f"{name:<24}{statistics.median(values):>9.2f}{values[int(len(values) * 0.95)]:>9.2f}{values[-1]:>9.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
