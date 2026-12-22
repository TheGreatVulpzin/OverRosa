"""The median, the 95th percentile and the worst of the columns of a frame_log.csv (slice S13).

Usage: python -I tools/frame_stats.py frame_log.csv [--skip N] [--worst N] [--only WORD]
The first N frames (default 30) are left out, because a game loads its things in them. The columns are in milliseconds.
--worst N     the N slowest frames: the time (t_ms), the period, and the biggest steps of each frame.
--only WORD   only the columns whose name has WORD.
The line "ticks per second" tells whether the game keeps its speed (60). The window events (minimize, maximize, focus, resize) are listed with the median period of the 3 seconds before and after each one."""
import csv
import statistics
import sys


def numbers(rows, name):
    try:
        return [float(r[name]) for r in rows]
    except ValueError:
        return None


def window_events(rows):
    found = [(float(r["t_ms"]), r["events"]) for r in rows if r.get("events")]
    if not found:
        return
    print("\nwindow events")
    for t, text in found:
        before = [float(r["period_ms"]) for r in rows if t - 3000 <= float(r["t_ms"]) < t]
        after = [float(r["period_ms"]) for r in rows if t < float(r["t_ms"]) <= t + 3000]
        b = f"{statistics.median(before):.1f}" if before else "-"
        a = f"{statistics.median(after):.1f}" if after else "-"
        print(f"  t={t / 1000:8.1f} s  {text:<44} period before {b:>7} ms, after {a:>7} ms")


def worst_frames(rows, count):
    print(f"\n{count} slowest frames")
    skip = {"period_ms", "work_ms", "t_ms", "win_w", "win_h", "fullscreen", "swap_interval", "ws_mb", "cpu_system_pct", "n_bonds", "n_dynamic_bonds",
            "n_particles", "pl_x", "pl_y", "pl_z", "pl_vx", "pl_vy", "pl_vz", "pl_ground", "phase", "h_particles", "h_humans", "h_items", "h_objects", "phys_hash", "ray_hash", "ray_steps", "ray_diff", "page_faults", "ticks_run"}
    for r in sorted(rows, key=lambda r: -float(r["period_ms"]))[:count]:
        parts = []
        for name, value in r.items():
            if name in skip or name == "events":
                continue
            try:
                parts.append((float(value), name))
            except ValueError:
                pass
        parts.sort(reverse=True)
        top = ", ".join(f"{n} {v:.0f}" for v, n in parts[:4])
        extra = f" events={r['events']}" if r.get("events") else ""
        print(f"  t={float(r['t_ms']) / 1000:8.1f} s period {float(r['period_ms']):7.1f} ms ticks {r['ticks_run']:>2} faults {r['page_faults']:>5}  top: {top}{extra}")


def main(argv):
    if not argv:
        print(__doc__)
        return 1
    skip = int(argv[argv.index("--skip") + 1]) if "--skip" in argv else 30
    worst = int(argv[argv.index("--worst") + 1]) if "--worst" in argv else 0
    only = argv[argv.index("--only") + 1] if "--only" in argv else None
    with open(argv[0], newline="") as handle:
        rows = list(csv.DictReader(handle))[skip:]
    if not rows:
        print("no frames")
        return 1
    print(f"{len(rows)} frames")
    if "ticks_run" in rows[0] and "t_ms" in rows[0]:
        # The game must run 60 ticks a second. A lower number means that the game runs slow, whatever the frame rate is.
        seconds = (float(rows[-1]["t_ms"]) - float(rows[0]["t_ms"])) / 1000.0
        if seconds > 0:
            print(f"ticks per second: {sum(float(r['ticks_run']) for r in rows) / seconds:.1f} (60 is the rate of the game)")
    print(f"{'column':<24}{'median':>9}{'p95':>9}{'worst':>9}")
    for name in rows[0]:
        if only and only not in name:
            continue
        values = numbers(rows, name)
        if values is None:
            continue
        values.sort()
        print(f"{name:<24}{statistics.median(values):>9.2f}{values[int(len(values) * 0.95)]:>9.2f}{values[-1]:>9.2f}")
    if "events" in rows[0] and not only:
        window_events(rows)
    if worst and "t_ms" in rows[0]:
        worst_frames(rows, worst)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
