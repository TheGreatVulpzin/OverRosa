"""The mean and the tail of the frame time for each state of a log made with SR_AB_ALT (slice S13).

Usage: python -I tools/ab_tails.py LABEL=frame_log.csv:MIN_BONDS ... [--column period_ms] [--names vanilla] [--stages] [--pool]

State 0 is everything on. State 1 is the first name of SR_AB_ALT, for example nocache+nocacheis (the vanilla cost). Each log gives one block of lines:
the mean, and the 50th, 95th and 99th percentile of the column over all the frames of the state. The first frames of each block are dropped, because
the change of state makes a jump. With --pool, a last block gives the mean over all the runs, each run with the same weight, and the saving of state 0 over state 1 with two standard errors (from the paired blocks of each run). With --stages, a second table gives the mean time of each CPU stage (columns c_*) and each GPU stage (g_*). MIN_BONDS drops the frames of the menus and of the lobby (they have no bonds).
"""
import csv
import os
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ab_stats  # noqa: E402


def frames_of(path, min_bonds, state, column):
    with open(path, newline="") as handle:
        rows = [r for r in csv.DictReader(handle) if int(r["n_bonds"]) >= min_bonds]
    values = []
    for block_state, part in ab_stats.blocks_of(rows, 8):
        if block_state == state:
            values.extend(float(r[column]) for r in part)
    return values


STAGE_NAMES = {
    "c_menus": "CPU menus", "c_textures": "CPU textures", "c_shadowbuild": "CPU shadow build", "c_camera": "CPU camera", "c_framelist": "CPU lists and rays",
    "c_depth": "CPU depth calls", "c_color": "CPU color calls", "c_sound": "CPU sound", "c_display": "CPU HUD", "c_flush": "CPU flush", "c_ticks": "CPU ticks",
    "c_finish": "CPU wait for GPU", "c_swap": "CPU swap", "g_prep": "GPU start", "g_depth": "GPU depth", "g_sectorshadow": "GPU sector shadow",
    "g_interiorshadow": "GPU interior shadow", "g_modelshadow": "GPU model shadow", "g_shadowmask": "GPU mask and copies", "g_opaque": "GPU opaque",
    "g_alpha": "GPU sun, sky, glass", "g_colorrest": "GPU effects", "g_display": "GPU HUD",
}


def stage_means(path, min_bonds, state):
    with open(path, newline="") as handle:
        rows = [r for r in csv.DictReader(handle) if int(r["n_bonds"]) >= min_bonds]
    kept = []
    for block_state, part in ab_stats.blocks_of(rows, 8):
        if block_state == state:
            kept.extend(part)
    return {name: statistics.mean(float(r[name]) for r in kept) for name in STAGE_NAMES} if kept else {}


def paired_costs(path, min_bonds, column):
    """Each block of state 1 minus the mean of the blocks of state 0 around it, in ms. A positive value is the time that the switches cost."""
    with open(path, newline="") as handle:
        rows = [r for r in csv.DictReader(handle) if int(r["n_bonds"]) >= min_bonds]
    return ab_stats.pairs(ab_stats.blocks_of(rows, 8), column).get(1, [])


def percentile(values, fraction):
    return sorted(values)[min(len(values) - 1, int(len(values) * fraction))]


def main(argv):
    column = argv[argv.index("--column") + 1] if "--column" in argv else "period_ms"
    names = {0: "all on", 1: argv[argv.index("--names") + 1] if "--names" in argv else "state 1"}
    runs = [a for a in argv if "=" in a and ":" in a and not a.startswith("--")]
    if not runs:
        print(__doc__)
        return 1
    print("%-10s %-10s %7s %8s %8s %8s %8s %8s" % ("run", "state", "frames", "mean", "p50", "p95", "p99", "FPS"))
    for run in runs:
        label, rest = run.split("=", 1)
        path, bonds = rest.rsplit(":", 1)
        for state in (1, 0):
            values = frames_of(path, int(bonds), state, column)
            if not values:
                continue
            mean = statistics.mean(values)
            print("%-10s %-10s %7d %8.1f %8.1f %8.1f %8.1f %8.1f" % (label, names[state], len(values), mean, percentile(values, 0.5),
                                                                     percentile(values, 0.95), percentile(values, 0.99), 1000.0 / mean))
    if "--pool" in argv:
        means = {0: [], 1: []}
        diffs, errors = [], []
        for run in runs:
            label, rest = run.split("=", 1)
            path, bonds = rest.rsplit(":", 1)
            for state in (0, 1):
                values = frames_of(path, int(bonds), state, column)
                if values:
                    means[state].append(statistics.mean(values))
            cost = paired_costs(path, int(bonds), column)
            if len(cost) >= 2:
                diffs.append(statistics.mean(cost))
                errors.append(statistics.stdev(cost) / len(cost) ** 0.5)
        if means[0] and means[1] and diffs:
            runs_n = len(diffs)
            saving = statistics.mean(diffs)
            error = (sum(e * e for e in errors) ** 0.5) / runs_n
            slow, fast = statistics.mean(means[1]), statistics.mean(means[0])
            print()
            print("over all %d runs, each with the same weight:" % runs_n)
            print("  %s: mean %.1f ms (%.1f FPS)" % (names[1], slow, 1000.0 / slow))
            print("  all on: mean %.1f ms (%.1f FPS)" % (fast, 1000.0 / fast))
            print("  saving of the switches: %.1f +- %.1f ms (two standard errors), %.1f percent of the %s time" % (saving, 2 * error, 100.0 * saving / slow, names[1]))
    if "--stages" in argv:
        print()
        print("mean ms of each stage (the CPU stages add up to the period, the GPU stages run in parallel with them)")
        tables = []
        for run in runs:
            label, rest = run.split("=", 1)
            path, bonds = rest.rsplit(":", 1)
            for state in (1, 0):
                means = stage_means(path, int(bonds), state)
                if means:
                    tables.append(("%s %s" % (label, names[state]), means))
        print("%-22s" % "stage" + "".join("%18s" % title for title, _ in tables))
        for key, name in STAGE_NAMES.items():
            print("%-22s" % name + "".join("%18.1f" % means[key] for _, means in tables))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
