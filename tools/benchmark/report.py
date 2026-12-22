"""The report of OVERROSA BENCHMARK: numbers and charts from the logs of one benchmark run (slice S13).

Usage: python -I report.py RESULTS_FOLDER

The folder has meta.json (the name of the person, the hardware, the date, the modes, the parts of the scene), jobs.csv (one line for each run of the
game: id, scene, mode, workers, seconds, ok, hash) and one frame log for each job (<id>.csv). The program writes REPORT.txt, stats.csv and the charts
(PNG) in the same folder. The scene is one script with parts (a "mark" step of the script sets the column "phase" of the log). The report gives the
numbers of the whole scene, of the stress part and of each part, and a profile of where the time of a frame goes. Nothing here reads a file of the game.
"""
import csv
import json
import math
import os
import re
import statistics
import sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.path.insert(0, os.path.join(here, ".."))  # in the repository ab_chart.py is one folder up
import ab_chart as ch  # noqa: E402

MODE_NAMES = {"vanilla": "VANILLA", "plus": "VANILLA PLUS", "multi": "MULTITHREADING", "auto": "MULTI + SOLVER THREADS"}
MODE_COLORS = {"vanilla": ch.STRONG_GRAY, "plus": ch.STRONG_BLUE, "multi": ch.STRONG_GREEN, "auto": (255, 159, 10)}
EXTRA_COLORS = [(191, 90, 242), (255, 214, 10), (100, 210, 255), (255, 105, 180)]
MODE_ORDER = ["vanilla", "plus", "multi", "auto"]
DEFAULT_PHASES = ["demo_first", "demo_third", "setup", "best", "median", "worst"]  # phase 1 is the first name; phase 0 is the start
UNCOUNTED = ("setup",)  # the menus and the load of the round: they are not the game running
STRESS = ("worst",)
SKIP_FRAMES = 12  # the first frames of the log are the start of the program


def phase_names(meta):
    return meta.get("phases") or DEFAULT_PHASES


def load_rows(path):
    with open(path, newline="") as handle:
        return list(csv.DictReader(handle))[SKIP_FRAMES:]


def percentile(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(len(values) * p))]


def summary(periods):
    """The numbers of a set of frames, from the time of each frame in ms."""
    if len(periods) < 5:
        return None
    mean = statistics.mean(periods)
    return {"frames": len(periods), "mean": mean, "fps": 1000.0 / mean, "median": statistics.median(periods), "p95": percentile(periods, 0.95),
            "p98": percentile(periods, 0.98), "p99": percentile(periods, 0.99), "max": max(periods),
            "low1": 1000.0 / percentile(periods, 0.99), "under30": 100.0 * sum(1 for p in periods if p > 1000.0 / 30.0) / len(periods)}


def read_jobs(folder):
    with open(os.path.join(folder, "jobs.csv"), newline="") as handle:
        return list(csv.DictReader(handle))


def short_cpu(name):
    name = re.sub(r"\((R|TM)\)", "", name, flags=re.I)
    name = re.sub(r"@.*$", "", name)
    name = re.sub(r"\bCPU\b", "", name, flags=re.I)
    return re.sub(r"\s+", " ", name).strip()


def machine_line(meta):
    """One line: the CPU with its cores and threads, the memory and the graphics card."""
    hw = meta["hardware"]
    return "%s  %d CORES %d THREADS  %d GB RAM  GPU %s" % (short_cpu(hw["cpu"]).upper(), hw["cores"], hw["threads"], round(hw["ram_gb"]), hw.get("gpu", "?").upper())


def subtitle(canvas, meta, width=1300):
    """The line under the title. A long name gets a smaller letter, so the line never breaks and never leaves the chart."""
    text = machine_line(meta)
    scale = 2 if len(text) * 6 * 2 <= width - 48 else 1
    canvas.text(24, 62, text, ch.INK, scale)


class Runs:
    """All the frames of the timing jobs that passed, by (mode, workers), and the same frames split by part."""

    def __init__(self, folder, jobs, meta):
        self.names = phase_names(meta)
        self.frames = {}  # (mode, workers) -> rows (dict) of the counted frames, in order, of all rounds
        self.first = {}   # (mode, workers) -> rows of the first round only (the timeline shows one run)
        for job in jobs:
            if job["ok"] != "1" or job["hash"] != "0":
                continue
            rows = load_rows(os.path.join(folder, job["id"] + ".csv"))
            key = (job["mode"], int(job["workers"]))
            rows = [r for r in rows if self.counted(int(r.get("phase") or 0))]
            self.frames.setdefault(key, []).extend(rows)
            self.first.setdefault(key, rows)

    def name_of(self, phase):
        return self.names[phase - 1] if 1 <= phase <= len(self.names) else "start"

    def counted(self, phase):
        return 1 <= phase <= len(self.names) and self.names[phase - 1] not in UNCOUNTED

    def periods(self, key, names=None):
        rows = self.frames.get(key, [])
        return [float(r["period_ms"]) for r in rows if names is None or self.name_of(int(r["phase"])) in names]

    def rows(self, key, name):
        return [r for r in self.frames.get(key, []) if self.name_of(int(r["phase"])) == name]

    def best_key(self, mode, names=None):
        """The run of a mode with the best mean (a sweep of workers keeps its best count)."""
        keys = [k for k in self.frames if k[0] == mode]
        scored = [(summary(self.periods(k, names)), k) for k in keys]
        scored = [(s, k) for s, k in scored if s]
        return min(scored, key=lambda t: t[0]["mean"])[1] if scored else None


def first_difference(a, b):
    """The index of the first frame where two hash lists differ, or None."""
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return i
    return None


def player_start(rows):
    """The first frame where the player has a position. The round start of a run can land one frame earlier or later than in another run
    (the host and the client talk through the network), so the hash of two runs is compared from this frame on."""
    for i, r in enumerate(rows):
        try:
            if float(r.get("pl_x", 0) or 0) != 0.0:
                return i
        except ValueError:
            pass
    return 0


def aligned_difference(a, b):
    """The first difference of two runs counted from the start of the player, and the shift of that start in frames: (index, shift)."""
    sa, sb = player_start(a), player_start(b)
    return first_difference([r["phys_hash"] for r in a[sa:]], [r["phys_hash"] for r in b[sb:]]), sb - sa


def hash_verdicts(folder, jobs):
    """For each scene: the original game against itself (the noise of the run), then each faster mode against the original."""
    by_scene = {}
    for job in jobs:
        if job["ok"] == "1" and job["hash"] == "1":
            with open(os.path.join(folder, job["id"] + ".csv"), newline="") as handle:
                by_scene.setdefault(job["scene"], []).append((job["mode"], list(csv.DictReader(handle))))
    lines = []
    for scene, runs in by_scene.items():
        originals = [h for m, h in runs if m == "vanilla"]
        if len(originals) < 1 or len(runs) < 2:
            continue
        base = originals[0]
        noise = None
        if len(originals) > 1:
            noise, shift = aligned_difference(base, originals[1])
            note = "" if shift == 0 else " (the round started %d frame%s %s)" % (abs(shift), "" if abs(shift) == 1 else "s", "later" if shift > 0 else "earlier")
            lines.append("  %-7s original against original: %s%s" % (scene, "SAME in every frame from the start of the player" if noise is None else
                         "differs from frame %d after the start of the player (the run is not exact on this PC)" % noise, note))
        for mode, rows in runs:
            if mode == "vanilla":
                continue
            # The original does not always repeat itself on this PC, so a mode passes when it equals any run of the original.
            results = [aligned_difference(o, rows) for o in originals]
            same = [i for i, (w, _) in enumerate(results) if w is None]
            frames = min(len(base), len(rows))
            if same:
                shift = results[same[0]][1]
                note = "" if shift == 0 else ", the round started %d frame%s %s" % (abs(shift), "" if abs(shift) == 1 else "s", "later" if shift > 0 else "earlier")
                lines.append("  %-7s %-6s against original: SAME in every frame from the start of the player (%d frames, as the original run %d%s)" % (scene, mode, frames, same[0] + 1, note))
            else:
                where = max(w for w, _ in results)
                lines.append("  %-7s %-6s against original: differs from frame %d after the start of the player%s" % (scene, mode, where,
                             "  (the original differs from itself at frame %d after it, so this can be noise)" % noise if noise is not None else ""))
    return lines


def ladder_chart(title, runs, names, meta, out):
    """The modes as bars of the mean FPS of a set of parts (a taller bar is better). Under each bar: the 1% low, P95, P98 and the share under 30 FPS."""
    entries = []
    for m in MODE_ORDER:
        key = runs.best_key(m, names)
        if key is not None:
            entries.append((m, summary(runs.periods(key, names))))
    if not entries:
        return False
    top = max(e["fps"] for _, e in entries)
    width, height, base, tall = 1300, 640, 480, 290
    canvas = ch.Canvas(width, height, ch.PAPER)
    canvas.text(24, 20, "OVERROSA BENCHMARK: " + title, ch.INK, 3)
    subtitle(canvas, meta)
    bar_w = 200
    gap = (width - 120 - bar_w * len(entries)) // max(1, len(entries))
    x = 70
    first = entries[0][1]["fps"]
    for mode, e in entries:
        h = tall * e["fps"] / top
        canvas.rect(x, base - h, bar_w, h, MODE_COLORS[mode])
        ch.centered(canvas, x + bar_w // 2, base - h - 74, "%.1f FPS" % e["fps"], ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base - h - 50, "(%.1f MS)" % e["mean"], ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base - h - 26, "%+.0f%%" % (100.0 * (e["fps"] / first - 1.0)), ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base + 12, MODE_NAMES[mode], ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base + 38, "1%% LOW %.1f FPS" % e["low1"], ch.DIM, 1)
        ch.centered(canvas, x + bar_w // 2, base + 52, "P95 %.0f MS   P98 %.0f MS" % (e["p95"], e["p98"]), ch.DIM, 1)
        ch.centered(canvas, x + bar_w // 2, base + 66, "%.0f%% OF FRAMES UNDER 30 FPS" % e["under30"], ch.DIM, 1)
        x += bar_w + gap
    canvas.text(40, base + 96, "BARS: MEAN FPS OF THE FRAMES (1000 / MEAN TIME OF A FRAME). A TALLER BAR IS BETTER. THE PERCENT IS THE CHANGE AGAINST THE FIRST BAR.", ch.DIM, 1)
    canvas.rect(40, base, width - 80, 2, ch.GRID)
    canvas.save(out)
    return True


def timeline_chart(runs, meta, out, log=True):
    """FPS of every frame of the scene, one line for each mode, with the parts of the scene named on top. The scale is a log scale, or a plain scale from 0 to 200 FPS."""
    modes = [m for m in MODE_ORDER if runs.best_key(m) is not None]
    if not modes:
        return False
    width, height, left, right, top, base = 1300, 640, 90, 30, 130, 560
    canvas = ch.Canvas(width, height, ch.PAPER)
    canvas.text(24, 20, "OVERROSA BENCHMARK: FPS THROUGH THE SCENE", ch.INK, 3)
    subtitle(canvas, meta)
    hi = 2.3  # log10 of the FPS: 1 at the bottom, 200 at the top
    plot_w, plot_h = width - left - right, base - top

    def y_of(fps):
        if not log:
            return base - plot_h * max(0.0, min(200.0, fps)) / 200.0
        return base - plot_h * math.log10(max(1.0, min(200.0, fps))) / hi
    for fps in ((1, 2, 5, 10, 20, 50, 100) if log else (0, 25, 50, 75, 100, 125, 150, 175, 200)):
        canvas.rect(left, y_of(fps), plot_w, 1, ch.GRID)
        canvas.text(left - 8 - 6 * len(str(fps)), y_of(fps) - 4, str(fps), ch.DIM, 1)
    keys = {m: runs.best_key(m) for m in modes}
    ref = runs.first[keys[modes[0]]]
    count = len(ref)
    edges = []  # (first frame index of a part, name)
    for i, r in enumerate(ref):
        name = runs.name_of(int(r["phase"]))
        if not edges or edges[-1][1] != name:
            edges.append((i, name))
    for n, (i, name) in enumerate(edges):
        x = left + plot_w * i / count
        canvas.rect(x, top, 1, plot_h, ch.DIM)
        canvas.text(x + 4, top + 4 + 12 * (n % 2), name.upper(), ch.INK, 1)
    for m in modes:
        rows = runs.first[keys[m]]
        n = min(len(rows), count)
        prev = None
        for px in range(plot_w):
            a, b = px * n // plot_w, max(px * n // plot_w + 1, (px + 1) * n // plot_w)
            part = [float(r["period_ms"]) for r in rows[a:b]]
            if not part:
                continue
            y = y_of(1000.0 / statistics.mean(part))
            top_y, bottom_y = (min(y, prev), max(y, prev)) if prev is not None else (y, y)
            canvas.rect(left + px, top_y, 2, max(2, bottom_y - top_y + 1), MODE_COLORS[m])
            prev = y
    x = left
    for m in modes:
        canvas.rect(x, 98, 14, 14, MODE_COLORS[m])
        canvas.text(x + 20, 101, MODE_NAMES[m], ch.INK, 1)
        x += 40 + 7 * len(MODE_NAMES[m])
    canvas.text(40, base + 24, "ONE LINE FOR EACH MODE: THE FPS OF THE FRAMES OF ONE RUN, ON A %s SCALE. A HIGHER LINE IS BETTER." % ("LOG" if log else "PLAIN"), ch.DIM, 1)
    canvas.rect(left, base, plot_w, 2, ch.GRID)
    canvas.save(out)
    return True


def profile_charts(runs, meta, folder):
    """The chart of the profile of the game (where the time of a frame goes) for each mode and each part of the scene after the Demo."""
    made = []
    ch.HARDWARE = machine_line(meta)[:88]
    for m in MODE_ORDER:
        key = runs.best_key(m)
        if key is None:
            continue
        for name in runs.names:
            if name in UNCOUNTED or name.startswith("demo"):
                continue
            rows = runs.rows(key, name)
            if len(rows) < 5:
                continue
            out = "profile_%s_%s.png" % (m, name)
            ch.both(rows, os.path.join(folder, out), False, "PROFILE: %s, %s" % (MODE_NAMES[m], name.upper()))
            made.append(out)
    return made


def scaling_chart(runs, meta, out):
    """The time of a frame of the worst part against the number of solver workers (a lower bar is better)."""
    best = {}
    for key in runs.frames:
        mode, workers = key
        if mode not in ("multi", "auto"):
            continue
        s = summary(runs.periods(key, STRESS))
        if s and (workers not in best or s["mean"] < best[workers]["mean"]):
            best[workers] = s
    points = sorted(best.items())
    auto_workers = next((k[1] for k in runs.frames if k[0] == "auto"), None)
    if len(points) < 2:
        return False
    top = max(s["mean"] for _, s in points)
    width, height, base, tall = 1300, 600, 500, 300
    canvas = ch.Canvas(width, height, ch.PAPER)
    canvas.text(24, 20, "OVERROSA BENCHMARK: TIME OF A FRAME, WORST PART", ch.INK, 3)
    subtitle(canvas, meta)
    bar_w = min(130, (width - 140) // len(points) - 14)
    x = 70
    one = points[0][1]["mean"]
    for workers, s in points:
        h = tall * s["mean"] / top
        canvas.rect(x, base - h, bar_w, h, ch.STRONG_GRAY if workers == 0 else ch.STRONG_GREEN)
        ch.centered(canvas, x + bar_w // 2, base - h - 50, "%.1f MS" % s["mean"], ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base - h - 26, "%.2fX" % (one / s["mean"]), ch.INK, 2)
        ch.centered(canvas, x + bar_w // 2, base + 12, "SERIAL" if workers == 0 else "+%d" % workers, ch.INK, 2)
        if workers == auto_workers:
            ch.centered(canvas, x + bar_w // 2, base + 38, "AUTO", (255, 159, 10), 2)
        x += bar_w + 14
    canvas.text(40, base + 76, "BARS: MEAN TIME OF A FRAME (LOWER IS BETTER). +N: N WORKER THREADS BESIDE THE THREAD OF THE TICK. THE BAR MARKED AUTO IS WHAT THE GAME CHOOSES BY ITSELF ON THIS CPU.", ch.DIM, 1)
    canvas.rect(40, base, width - 80, 2, ch.GRID)
    canvas.save(out)
    return True


def table(runs, label, names, lines, csv_rows):
    """One block of the report: the numbers of the modes over a set of parts."""
    lines.append(label)
    lines.append("%-30s %8s %8s %8s %8s %8s %8s %9s %8s" % ("mode", "FPS", "mean ms", "P50 ms", "P95 ms", "P98 ms", "max ms", "1% low", "<30 FPS"))
    for m in MODE_ORDER:
        for key in sorted(k for k in runs.frames if k[0] == m):
            s = summary(runs.periods(key, names))
            if not s:
                continue
            name = MODE_NAMES.get(m, m.upper()) + ("" if key[1] == 0 else " +%d" % key[1])
            lines.append("%-30s %8.1f %8.1f %8.1f %8.1f %8.1f %8.1f %9.1f %7.0f%%" % (name, s["fps"], s["mean"], s["median"], s["p95"], s["p98"], s["max"], s["low1"], s["under30"]))
            csv_rows.append([label.split("(")[0].strip(), name, s["frames"], "%.2f" % s["fps"], "%.2f" % s["mean"], "%.2f" % s["median"], "%.2f" % s["p95"], "%.2f" % s["p98"],
                             "%.2f" % s["p99"], "%.2f" % s["max"], "%.2f" % s["low1"], "%.1f" % s["under30"]])
    lines.append("")


def write_report(folder, meta, runs, verdicts):
    hw = meta["hardware"]
    lines = ["OVERROSA BENCHMARK", "", "Name:     " + meta["name"], "Date:     " + meta["date"],
             "CPU:      %s (%d cores, %d threads)" % (hw["cpu"], hw["cores"], hw["threads"]), "Memory:   %.1f GB" % hw["ram_gb"],
             "Graphics: " + hw.get("gpu", "?"), "System:   " + hw.get("os", "?"), "",
             "The scene is one script from calm to insane. FPS is the mean over the frames (1000 / the mean time of a frame). P95 and P98 are the time that 95%",
             "and 98% of the frames stay under. 1% low is the FPS of the slowest 1% of the frames. A higher FPS is better, a lower time is better.", ""]
    csv_rows = []
    counted = [n for n in runs.names if n not in UNCOUNTED]
    table(runs, "WHOLE SCENE (all the parts that count: %s)" % ", ".join(counted), None, lines, csv_rows)
    table(runs, "STRESS (the worst part: %s)" % ", ".join(STRESS), STRESS, lines, csv_rows)
    for name in counted:
        table(runs, "PART %s" % name.upper(), (name,), lines, csv_rows)
    lines += ["PHYSICS CHECK: the hash of the whole physical state in each frame, the original solver against the faster modes."] + (verdicts or ["  no hash run"])
    with open(os.path.join(folder, "REPORT.txt"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    with open(os.path.join(folder, "stats.csv"), "w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["part", "mode", "frames", "fps", "mean_ms", "median_ms", "p95_ms", "p98_ms", "p99_ms", "max_ms", "low1_fps", "under30_pct"])
        writer.writerows(csv_rows)
    return lines


def apply_modes(meta):
    """The order, the names and the colors of the modes come from the runlist (meta.json). A mode that the report does not know gets a new color."""
    global MODE_ORDER
    listed = meta.get("modes")
    if not listed:
        return
    MODE_ORDER = [m["id"] for m in listed]
    extra = iter(EXTRA_COLORS * 4)
    for m in listed:
        MODE_NAMES[m["id"]] = m["label"]
        if m["id"] not in MODE_COLORS:
            MODE_COLORS[m["id"]] = next(extra)


def main(argv):
    folder = argv[1]
    with open(os.path.join(folder, "meta.json")) as handle:
        meta = json.load(handle)
    apply_modes(meta)
    jobs = read_jobs(folder)
    runs = Runs(folder, jobs, meta)
    verdicts = hash_verdicts(folder, jobs)
    counted = [n for n in runs.names if n not in UNCOUNTED]
    made = []
    for title, names, out in (("WHOLE SCENE", None, "chart_overall.png"), ("STRESS, THE WORST PART", STRESS, "chart_stress.png")):
        if ladder_chart(title, runs, names, meta, os.path.join(folder, out)):
            made.append(out)
    for name in counted:
        if name.startswith("demo"):
            continue
        out = "chart_part_%s.png" % name
        if ladder_chart("PART " + name.upper(), runs, (name,), meta, os.path.join(folder, out)):
            made.append(out)
    for fn, out in ((timeline_chart, "chart_timeline.png"), (lambda r, m, o: timeline_chart(r, m, o, False), "chart_timeline_linear.png"),
                    (scaling_chart, "chart_threads.png")):
        if fn(runs, meta, os.path.join(folder, out)):
            made.append(out)
    made += profile_charts(runs, meta, folder)
    lines = write_report(folder, meta, runs, verdicts)
    print("\n".join(lines))
    print("\nCharts: " + ", ".join(made))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
