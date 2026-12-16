"""Compare the states of a log made with SR_AB_ALT (slice S13).

Usage: python -I tools/ab_stats.py frame_log.csv name,name,... [--min-bonds N] [--drop N] [--columns a,b,c] [--svg out.svg]

The names are the same list that SR_AB_ALT had. State 0 is the full cost. Each other state skips one pass.
The log is cut into blocks of frames with the same state. A block of a test is paired with the blocks of state 0
on both sides, so a slow drift of the PC (heat, other programs) cancels. The first frames of each block are
dropped, because the change of state makes a jump. The table shows, for each pass, the mean change of the
columns over all the pairs, and the standard error. A change counts as real when it is more than two standard
errors away from zero. A negative change is the time that the pass costs.
"""
import csv
import math
import statistics
import sys

COLUMNS = ["period_ms", "work_ms", "gpu_ms", "ticks_ms"]


def blocks_of(rows, drop):
    out = []
    start = 0
    for i in range(1, len(rows) + 1):
        if i == len(rows) or rows[i]["ab_state"] != rows[start]["ab_state"]:
            part = rows[start + drop:i]
            if len(part) >= 5:
                out.append((int(rows[start]["ab_state"]), part))
            start = i
    return out


def med(part, column):
    return statistics.median(float(r[column]) for r in part)


def pairs(blocks, column):
    """For each state, the list of (test - mean of the two blocks of state 0 around it)."""
    result = {}
    for i, (state, part) in enumerate(blocks):
        if state == 0 or i == 0 or i + 1 >= len(blocks):
            continue
        before, after = blocks[i - 1], blocks[i + 1]
        if before[0] != 0 or after[0] != 0:
            continue
        base = (med(before[1], column) + med(after[1], column)) / 2.0
        result.setdefault(state, []).append(med(part, column) - base)
    return result


def write_svg(path, names, table):
    width, row_h, left = 760, 26, 150
    rows = [(n, table[n]) for n in names if n in table]
    scale = max([abs(v) + e for _, (v, e, _) in rows] + [1.0])
    zero = left + 400 * 0.5
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{40 + row_h * len(rows)}" font-family="sans-serif" font-size="12">',
           f'<text x="10" y="20">Change of gpu_ms when a pass is skipped (ms, mean and 2 standard errors). Left of the line: the pass costs.</text>',
           f'<line x1="{zero}" y1="28" x2="{zero}" y2="{30 + row_h * len(rows)}" stroke="#888"/>']
    for i, (name, (value, err, count)) in enumerate(rows):
        y = 40 + i * row_h
        x = zero + value / scale * 190
        real = abs(value) > 2 * err
        color = "#c0392b" if real and value < 0 else ("#2c7a3f" if real else "#999")
        out.append(f'<text x="10" y="{y + 14}">{name} ({count})</text>')
        out.append(f'<rect x="{min(zero, x)}" y="{y}" width="{abs(x - zero):.1f}" height="16" fill="{color}"/>')
        e = err * 2 / scale * 190
        out.append(f'<line x1="{x - e:.1f}" y1="{y + 8}" x2="{x + e:.1f}" y2="{y + 8}" stroke="#000"/>')
        out.append(f'<text x="{zero + 200}" y="{y + 14}">{value:+.2f} ± {2 * err:.2f}</text>')
    out.append("</svg>")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(out))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    min_bonds = int(argv[argv.index("--min-bonds") + 1]) if "--min-bonds" in argv else 0
    drop = int(argv[argv.index("--drop") + 1]) if "--drop" in argv else 5
    names = argv[1].split(",")
    if "--columns" in argv:
        COLUMNS[:] = argv[argv.index("--columns") + 1].split(",")
    with open(argv[0], newline="") as handle:
        rows = [row for row in csv.DictReader(handle) if int(row["n_bonds"]) >= min_bonds]
    if not rows or "ab_state" not in rows[0]:
        print("no frames, or no column ab_state")
        return 1
    blocks = blocks_of(rows, drop)
    base = [part for state, part in blocks if state == 0]
    print(f"{len(blocks)} blocks, {sum(len(p) for _, p in blocks)} frames. All on: " +
          ", ".join(f"{c} {statistics.median(float(r[c]) for p in base for r in p):.1f}" for c in COLUMNS))
    print(f"{'pass skipped':<18}{'pairs':>6}" + "".join(f"{c:>20}" for c in COLUMNS))
    gpu_table = {}
    for state, name in enumerate(names, 1):
        line = f"{name:<18}"
        count = 0
        for column in COLUMNS:
            diffs = pairs(blocks, column).get(state, [])
            count = len(diffs)
            if len(diffs) < 2:
                cell = "n/a"
            else:
                mean = statistics.mean(diffs)
                err = statistics.stdev(diffs) / math.sqrt(len(diffs))
                cell = f"{mean:+6.2f} +-{2 * err:4.2f}" + ("*" if abs(mean) > 2 * err else " ")
                if column == "gpu_ms":
                    gpu_table[name] = (mean, err, count)
            line += f"{cell:>20}"
        print(line[:18] + f"{count:>6}" + line[18:])
    print("* = more than two standard errors from zero")
    if "--svg" in argv:
        write_svg(argv[argv.index("--svg") + 1], names, gpu_table)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
