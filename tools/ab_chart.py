"""Pixel sharp PNG charts for the frame log (slice S13). No library: the PNG and the 5x7 pixel font are made here.

Usage: python -I tools/ab_chart.py stages frame_log.csv out.png [--min-bonds N] [--pt]
       python -I tools/ab_chart.py cpu frame_log.csv out.png [--min-bonds N]
       python -I tools/ab_chart.py both frame_log.csv out.png [--min-bonds N]
       python -I tools/ab_chart.py ab frame_log.csv name,name,... out.png [--min-bonds N] [--column period_ms] [--pt]
       python -I tools/ab_chart.py threads threads.csv out.png [--title T]
       python -I tools/ab_chart.py pie out.png [--title T] [--subtitle T] --slice NAME:MS ...
       python -I tools/ab_chart.py modes out.png [--title T] --run LABEL:frame_log.csv:MIN_BONDS ...
The "modes" chart has one pair of bars for each run: state 0 of the log (everything on) and state 1 (the switches of SR_AB_ALT that turn the
optimizations off, the vanilla cost). The bar is the mean of the period over all the frames of the state, and the P95 is written under it.
The "stages" chart shows the GPU time of the stages (columns g_*) as one bar that adds up to gpu_ms.
The "ab" chart shows, for each pass skipped with SR_AB_ALT, the change of a column and two standard errors (see ab_stats.py).
The colors are the Okabe-Ito set, which stays clear for color blind readers, on a dark paper.
"""
import csv
import math
import os
import statistics
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ab_stats  # noqa: E402

PAPER, INK, DIM, GRID = (18, 21, 28), (232, 230, 227), (140, 146, 158), (48, 54, 66)
OKABE = [(230, 159, 0), (86, 180, 233), (0, 158, 115), (240, 228, 66), (0, 114, 178), (213, 94, 0), (204, 121, 167)]
REAL, NOISE = (255, 107, 74), (110, 118, 132)

GLYPHS = {
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 10000 11110 10000 10000 11111", "F": "11111 10000 10000 11110 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111", "H": "10001 10001 10001 11111 10001 10001 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110", "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 10100 11000 10100 10010 10001", "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001", "N": "10001 11001 10101 10011 10001 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110", "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101", "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110", "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110", "V": "10001 10001 10001 10001 10001 01010 00100",
    "W": "10001 10001 10001 10101 10101 11011 10001", "X": "10001 10001 01010 00100 01010 10001 10001",
    "Y": "10001 10001 01010 00100 00100 00100 00100", "Z": "11111 00001 00010 00100 01000 10000 11111",
    "0": "01110 10001 10011 10101 11001 10001 01110", "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00010 00100 01000 11111", "3": "11110 00001 00001 01110 00001 00001 11110",
    "4": "00010 00110 01010 10010 11111 00010 00010", "5": "11111 10000 11110 00001 00001 10001 01110",
    "6": "00110 01000 10000 11110 10001 10001 01110", "7": "11111 00001 00010 00100 01000 01000 01000",
    "8": "01110 10001 10001 01110 10001 10001 01110", "9": "01110 10001 10001 01111 00001 00010 01100",
    ".": "00000 00000 00000 00000 00000 01100 01100", ",": "00000 00000 00000 00000 01100 00100 01000",
    "-": "00000 00000 00000 11111 00000 00000 00000", "+": "00000 00100 00100 11111 00100 00100 00000",
    "%": "11001 11010 00010 00100 01000 01011 10011", "(": "00010 00100 01000 01000 01000 00100 00010",
    ")": "01000 00100 00010 00010 00010 00100 01000", ":": "00000 01100 01100 00000 01100 01100 00000",
    "/": "00001 00010 00010 00100 01000 01000 10000", "_": "00000 00000 00000 00000 00000 00000 11111",
    "=": "00000 00000 11111 00000 11111 00000 00000", " ": "00000 00000 00000 00000 00000 00000 00000",
}


# A letter with a mark: the base glyph and the rows of the mark, above (negative first row) or below the 7 rows of the glyph.
ACCENTS = {"\u00c3": ("A", -2, ["01001", "10010"]), "\u00c7": ("C", 7, ["00100", "01100"]), "\u00c1": ("A", -2, ["00010", "00100"]),
           "\u00c9": ("E", -2, ["00010", "00100"]), "\u00cd": ("I", -2, ["00010", "00100"]), "\u00d3": ("O", -2, ["00010", "00100"]),
           "\u00ca": ("E", -2, ["00100", "01010"]), "\u00d5": ("O", -2, ["01001", "10010"])}


class Canvas:
    def __init__(self, width, height, color):
        self.width, self.height = width, height
        self.pixels = bytearray(bytes(color) * (width * height))

    def rect(self, x, y, w, h, color):
        x0, y0 = max(0, int(x)), max(0, int(y))
        x1, y1 = min(self.width, int(x + w)), min(self.height, int(y + h))
        if x1 <= x0:
            return
        row = bytes(color) * (x1 - x0)
        for yy in range(y0, y1):
            start = (yy * self.width + x0) * 3
            self.pixels[start:start + len(row)] = row

    def stripes(self, x, y, w, h, color):
        """A bar of diagonal stripes: the color and a darker copy of it, four pixels wide."""
        dark = tuple(int(c * 0.45) for c in color)
        for yy in range(int(y), int(y + h)):
            for xx in range(int(x), int(x + w)):
                self.rect(xx, yy, 1, 1, color if ((xx + yy) // 5) % 2 == 0 else dark)

    def text(self, x, y, value, color=INK, scale=2, anchor="start"):
        value = value.upper()
        advance = 6 * scale
        if anchor == "end":
            x -= len(value) * advance
        for ch in value:
            mark = None
            if ch in ACCENTS:
                ch, first_row, mark = ACCENTS[ch]
            glyph = GLYPHS.get(ch, GLYPHS[" "]).split()
            for row, bits in enumerate(glyph):
                for col, bit in enumerate(bits):
                    if bit == "1":
                        self.rect(x + col * scale, y + row * scale, scale, scale, color)
            for row, bits in enumerate(mark or []):
                for col, bit in enumerate(bits):
                    if bit == "1":
                        self.rect(x + col * scale, y + (first_row + row) * scale, scale, scale, color)
            x += advance

    def save(self, path):
        raw = b"".join(b"\x00" + bytes(self.pixels[y * self.width * 3:(y + 1) * self.width * 3]) for y in range(self.height))

        def chunk(kind, data):
            body = kind + data
            return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

        with open(path, "wb") as handle:
            handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", self.width, self.height, 8, 2, 0, 0, 0)) +
                         chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def read(path, min_bonds):
    with open(path, newline="") as handle:
        return [r for r in csv.DictReader(handle) if int(r["n_bonds"]) >= min_bonds]


STRONG_RED, STRONG_BLUE, STRONG_GRAY, STRONG_GREEN = (255, 59, 48), (10, 132, 255), (150, 156, 168), (48, 209, 88)

NAMES_PT = {
    "wholedepth": "PASSE DE PROFUNDIDADE INTEIRO", "interiordepth": "PROFUNDIDADE DOS INTERIORES", "landscapedepth": "PROFUNDIDADE DA PAISAGEM",
    "ssbuild": "MONTAR SOMBRA DOS SETORES", "ssupload": "ENVIAR SOMBRA DOS SETORES", "sectorshadow": "DESENHAR SOMBRA DOS SETORES",
    "isbuild": "MONTAR SOMBRA DOS INTERIORES", "isdraw": "DESENHAR SOMBRA DOS INTERIORES", "msbuild": "MONTAR SOMBRA DOS MODELOS",
    "msdraw": "DESENHAR SOMBRA DOS MODELOS", "depthcopy": "COPIAS DE PROFUNDIDADE", "maskquads": "QUADROS DA MASCARA DE SOMBRA",
    "scissor": "CORTAR PARA 1 PIXEL (TESTE)", "windows": "JANELAS DOS INTERIORES", "atmosphere": "ATMOSFERA", "sectors": "SETORES (COR)",
    "landscape": "PAISAGEM (COR)", "interior": "INTERIORES (COR)", "models": "MODELOS (COR)", "sprites": "SPRITES",
}


def legend(canvas, y, items):
    x = 24
    for color, label in items:
        canvas.rect(x, y, 20, 20, color)
        canvas.text(x + 30, y + 3, label, INK, 2)
        x += 30 + len(label) * 12 + 30


STAGE_ROWS = [
    ("g_prep", "INICIO DO FRAME", 2), ("g_depth", "PRE-PASSE DE PROFUNDIDADE", 1), ("g_sectorshadow", "SOMBRA DOS SETORES", 0),
    ("g_interiorshadow", "SOMBRA DOS INTERIORES", 0), ("g_modelshadow", "SOMBRA DOS MODELOS", 0), ("g_shadowmask", "MASCARA DE SOMBRA E COPIAS", 1),
    ("g_opaque", "COR: GEOMETRIA OPACA", 1), ("g_alpha", "COR: SOL, ATMOSFERA E VIDROS", 1), ("g_colorrest", "COR: EFEITOS E NOMES", 1),
    ("g_display", "MENUS E HUD", 2),
]
GROUPS = [STRONG_RED, STRONG_BLUE, STRONG_GREEN]


def stages(rows, out, pt):
    items = [(name, statistics.median(float(r[column]) for r in rows), GROUPS[group]) for column, name, group in STAGE_ROWS]
    total = sum(v for _, v, _ in items)
    items = [t for t in items if t[1] >= 0.05]
    items.sort(key=lambda t: -t[1])
    top = items[0][1]
    canvas = Canvas(1000, 150 + 40 * len(items), PAPER)
    canvas.text(24, 20, f"TEMPO DA GPU POR FRAME: {total:.1f} MS", INK, 3)
    canvas.text(24, 56, "MENOS E MELHOR", INK, 2)
    for i, (name, value, shade) in enumerate(items):
        y = 96 + 40 * i
        canvas.text(24, y + 8, name, INK, 2)
        width = max(3, round(value / top * 300))
        canvas.rect(560, y, width, 28, shade)
        canvas.text(560 + width + 12, y + 7, f"{value:.1f} MS", INK, 2)
    names = {id(STRONG_RED): "SOMBRAS", id(STRONG_BLUE): "PROFUNDIDADE E COR", id(STRONG_GREEN): "INICIO E MENUS"}
    used = [g for g in GROUPS if any(shade is g for _, _, shade in items)]
    legend(canvas, 110 + 40 * len(items), [(g, names[id(g)]) for g in used])
    canvas.save(out)


CPU_ROWS = [
    ("c_menus", "MENUS DO FRAME ANTERIOR", 2), ("c_textures", "TEXTURAS DO FRAME", 1), ("c_shadowbuild", "MONTAR SOMBRA DOS SETORES", 1),
    ("c_camera", "CAMERA", 2), ("c_framelist", "LISTAS DO FRAME E RAIOS", 1), ("c_depth", "CHAMADAS DA PROFUNDIDADE", 1),
    ("c_color", "CHAMADAS DE COR", 1), ("c_sound", "SOM E VOZ", 2), ("c_display", "HUD E TEXTOS", 1), ("c_flush", "FLUSH", 2),
    ("c_ticks", "TICKS (FISICA E LOGICA)", 0), ("c_finish", "ESPERA DA GPU (FINISH)", 2), ("c_swap", "TROCA DE BUFFERS", 2),
]
CPU_GROUPS = [STRONG_RED, STRONG_BLUE, STRONG_GREEN]
CPU_NAMES = {0: "TICKS", 1: "DESENHO", 2: "OUTROS"}


def cpu(rows, out, pt):
    items = [(name, statistics.mean(float(r[column]) for r in rows), CPU_GROUPS[group], group) for column, name, group in CPU_ROWS]
    total = sum(v for _, v, _, _ in items)
    items = [t for t in items if t[1] >= 0.05]
    items.sort(key=lambda t: -t[1])
    top = items[0][1]
    canvas = Canvas(1000, 150 + 40 * len(items), PAPER)
    canvas.text(24, 20, f"TEMPO DA CPU POR FRAME: {total:.1f} MS (MEDIA)", INK, 3)
    canvas.text(24, 56, "MENOS E MELHOR", INK, 2)
    for i, (name, value, shade, _) in enumerate(items):
        y = 96 + 40 * i
        canvas.text(24, y + 8, name, INK, 2)
        width = max(3, round(value / top * 300))
        canvas.rect(560, y, width, 28, shade)
        canvas.text(560 + width + 12, y + 7, f"{value:.1f} MS", INK, 2)
    groups = sorted({g for _, _, _, g in items})
    legend(canvas, 110 + 40 * len(items), [(CPU_GROUPS[g], CPU_NAMES[g]) for g in groups])
    canvas.save(out)


BOTH_ORANGE = (255, 159, 10)
# group: 0 shadows, 1 drawing, 2 ticks, 3 the rest
BOTH_COLORS = [STRONG_RED, STRONG_BLUE, BOTH_ORANGE, STRONG_GREEN]
BOTH_NAMES = {0: "SOMBRAS", 1: "DESENHO", 2: "TICKS", 3: "OUTROS"}
GPU_GROUP = {"g_prep": 3, "g_depth": 1, "g_sectorshadow": 0, "g_interiorshadow": 0, "g_modelshadow": 0, "g_shadowmask": 1, "g_opaque": 1,
             "g_alpha": 1, "g_colorrest": 1, "g_display": 3}
CPU_GROUP = {"c_menus": 3, "c_textures": 1, "c_shadowbuild": 0, "c_camera": 3, "c_framelist": 1, "c_depth": 1, "c_color": 1, "c_sound": 3,
             "c_display": 1, "c_flush": 3, "c_ticks": 2, "c_finish": 3, "c_swap": 3}


HARDWARE = "SUBROSA/OVERROSA/OPENSUBROSA A24: INTEL I3 5005U, 16GB"


def both(rows, out, pt, title="TEMPO DE QUADROS DO SUBROSA"):
    items = []
    for column, name, _ in STAGE_ROWS:
        items.append((name, statistics.mean(float(r[column]) for r in rows), GPU_GROUP[column], True))
    for column, name, _ in CPU_ROWS:
        items.append((name, statistics.mean(float(r[column]) for r in rows), CPU_GROUP[column], False))
    gpu_total = sum(v for _, v, _, is_gpu in items if is_gpu)
    cpu_total = sum(v for _, v, _, is_gpu in items if not is_gpu)
    period = statistics.mean(float(r["period_ms"]) for r in rows)
    items = [t for t in items if t[1] >= 0.05]
    items.sort(key=lambda t: -t[1])
    top = items[0][1]
    canvas = Canvas(1160, 340 + 38 * len(items), PAPER)
    scale = 500.0 / max(period, gpu_total)  # one scale for every bar, the totals included
    canvas.text(24, 20, title, INK, 3)
    canvas.text(24, 56, HARDWARE, INK, 2)
    # The total is the CPU stages stacked by group. What the stages do not cover (the start of the loop) is part of the group OUTROS, so the bar
    # adds up to the frame. The GPU works at the same time as the CPU, so its bar is a separate line and is not part of the sum.
    cpu_groups = [0.0] * 4
    for column, _, _ in CPU_ROWS:
        cpu_groups[CPU_GROUP[column]] += statistics.mean(float(r[column]) for r in rows)
    cpu_groups[3] += period - cpu_total
    gpu_groups = [0.0] * 4
    for column, _, _ in STAGE_ROWS:
        gpu_groups[GPU_GROUP[column]] += statistics.mean(float(r[column]) for r in rows)
    order = (2, 1, 0, 3)
    y = 96
    canvas.text(24, y + 7, f"TOTAL DO FRAMETIME ({1000.0 / period:.0f} FPS)", INK, 2)
    x = 520.0
    for g in order:
        w = cpu_groups[g] * scale
        if w >= 1:
            canvas.stripes(round(x), y, round(w), 28, BOTH_COLORS[g])
        x += w
    canvas.text(round(x) + 12, y + 7, f"{period:.1f} MS", INK, 2)
    y += 38
    canvas.text(24, y + 7, "GPU (EM PARALELO)", INK, 2)
    x = 520.0
    for g in order:
        w = gpu_groups[g] * scale
        if w >= 1:
            canvas.rect(round(x), y, round(w), 28, BOTH_COLORS[g])
        x += w
    canvas.text(round(x) + 12, y + 7, f"{gpu_total:.1f} MS", INK, 2)
    y += 38
    canvas.rect(24, y + 2, 1112, 2, STRONG_GRAY)
    canvas.text(24, y + 22, "BREAKDOWN", INK, 2)
    top_y = y + 56
    for i, (name, value, group, is_gpu) in enumerate(items):
        y = top_y + 38 * i
        canvas.text(24, y + 7, name, INK, 2)
        width = max(3, round(value * scale))
        if is_gpu:
            canvas.rect(520, y, width, 28, BOTH_COLORS[group])
        else:
            canvas.stripes(520, y, width, 28, BOTH_COLORS[group])
        label = f"{value:.1f} MS"
        if value >= 3.0:
            # The FPS that the frame would gain without this item. The CPU stages run one after the other, so they all count. A GPU stage counts
            # only when the GPU is the slower side; here the GPU waits for the CPU, so it counts for nothing.
            if is_gpu and gpu_total <= period:
                lost = 0.0
            else:
                lost = 1000.0 / (period - value) - 1000.0 / period
            label += f" ({lost:.0f} FPS)"
        canvas.text(520 + width + 12, y + 7, label, INK, 2)
    y = top_y + 38 * len(items) + 14
    x = 24
    for group in sorted({g for _, _, g, _ in items}):
        canvas.rect(x, y, 20, 20, BOTH_COLORS[group])
        canvas.text(x + 30, y + 3, BOTH_NAMES[group], INK, 2)
        x += 30 + len(BOTH_NAMES[group]) * 12 + 30
    y += 34
    # The second row uses the same size, the same text offset and the same columns as the first, so the squares line up.
    canvas.stripes(24, y, 20, 20, STRONG_GRAY)
    canvas.text(54, y + 3, "CPU", INK, 2)
    canvas.rect(168, y, 20, 20, STRONG_GRAY)
    canvas.text(198, y + 3, "GPU", INK, 2)
    canvas.save(out)


def state_periods(path, min_bonds, state):
    """The period of every frame of a state, without the first frames of each block (the change of state makes a jump)."""
    values = []
    for block_state, part in ab_stats.blocks_of(read(path, min_bonds), 8):
        if block_state == state:
            values.extend(float(r["period_ms"]) for r in part)
    return values


def centered(canvas, middle, y, value, color, scale):
    canvas.text(middle - len(value) * 6 * scale // 2, y, value, color, scale)


def modes(runs, out, title, as_fps=False):
    """runs: list of (label, csv path, min bonds). Two bars for each: vanilla (state 1) and OverRosa (state 0)."""
    data = []
    for label, path, min_bonds in runs:
        data.append((label, state_periods(path, min_bonds, 1), state_periods(path, min_bonds, 0)))
    # The last pair is the mean over the runs, each run with the same weight. It has no P95, as it is not one set of frames.
    pooled = ("MEDIA GERAL", [statistics.mean(a) for _, a, _ in data], [statistics.mean(b) for _, _, b in data])
    data.append(pooled)
    # With as_fps the bar is the FPS of the mean frame time (1000 / mean ms), so a taller bar is better.
    def height_value(mean):
        return 1000.0 / mean if as_fps else mean
    top = max(height_value(statistics.mean(v)) for _, a, b in data for v in (a, b) if v)
    width, height, base, tall = 1960, 560, 470, 300
    canvas = Canvas(width, height, PAPER)
    canvas.text(24, 20, title, INK, 3)
    canvas.text(24, 56, HARDWARE, INK, 2)
    bar_w, gap, group_gap = 110, 16, 60
    x = 70
    for label, vanilla, ours in data:
        group_x = x
        for values, color, name in ((vanilla, STRONG_GRAY, "SUBROSA VANILLA"), (ours, STRONG_GREEN, "OVERROSA")):
            mean = statistics.mean(values)
            p95 = sorted(values)[int(len(values) * 0.95)] if label != "MEDIA GERAL" else None
            h = tall * height_value(mean) / top
            canvas.rect(x, base - h, bar_w, h, color)
            if as_fps:
                centered(canvas, x + bar_w // 2, base - h - 50, "%.1f FPS" % (1000.0 / mean), INK, 2)
                centered(canvas, x + bar_w // 2, base - h - 26, "(%.1f MS)" % mean, INK, 2)
            else:
                centered(canvas, x + bar_w // 2, base - h - 50, "%.1f MS" % mean, INK, 2)
                centered(canvas, x + bar_w // 2, base - h - 26, "(%d FPS)" % round(1000.0 / mean), INK, 2)
            centered(canvas, x + bar_w // 2, base + 10, name, INK, 1)
            if p95 is not None:
                centered(canvas, x + bar_w // 2, base + 24, "P95 %.0f MS" % p95, DIM, 1)
            x += bar_w + gap
        canvas.text(group_x + (2 * bar_w + gap) // 2 - len(label) * 6, base + 52, label, INK, 2, "start")
        x += group_gap
    canvas.rect(40, base, width - 80, 2, GRID)
    canvas.save(out)


# A chart of the time of the vanilla game (the original code, with no change of OverRosa) names only the original game and the PC.
HARDWARE_VANILLA = "OPENSUBROSA/SUBROSA: INTEL I3 5005U"
THREAD_LABELS = {"4 threads": "4 THREADS", "2 cores": "2 THREADS", "1 core": "1 THREAD"}


def threads(path, out, title):
    """Vanilla (the ticks on the main thread) against multithreading (the ticks on a thread of their own), on 4, 2 and 1 CPU. The file has one
    line for each run: label,async,median ms,p95 ms,result. The bar is the FPS of the median frame, the mean of the runs of the same label.
    A taller bar is better."""
    runs = {}
    for line in open(path):
        parts = line.strip().split(",")
        if len(parts) < 5 or parts[4] != "PASS":
            continue
        runs.setdefault((parts[0], int(parts[1])), []).append((float(parts[2]), float(parts[3])))
    labels = []
    for label, _ in runs:
        if label not in labels:
            labels.append(label)
    values = {key: (statistics.mean(m for m, _ in v), statistics.mean(p for _, p in v), len(v)) for key, v in runs.items()}
    top = max(1000.0 / v[0] for v in values.values())
    width, height, base, tall = 1300, 580, 480, 300
    canvas = Canvas(width, height, PAPER)
    canvas.text(24, 20, title, INK, 3)
    canvas.text(24, 62, "OVERROSA/OPENSUBROSA A24: INTEL I3 5005U", INK, 2)
    bar_w, gap, group_gap = 170, 14, 50
    x = 70
    for label in labels:
        group_x = x
        for flag, color, name in ((0, STRONG_GRAY, "VANILLA"), (1, STRONG_GREEN, "MULTITHREADING")):
            if (label, flag) not in values:
                continue
            median, p95, count = values[(label, flag)]
            h = tall * (1000.0 / median) / top
            canvas.rect(x, base - h, bar_w, h, color)
            centered(canvas, x + bar_w // 2, base - h - 50, "%.1f FPS" % (1000.0 / median), INK, 2)
            centered(canvas, x + bar_w // 2, base - h - 26, "(%.1f MS)" % median, INK, 2)
            centered(canvas, x + bar_w // 2, base + 10, name, INK, 2)
            centered(canvas, x + bar_w // 2, base + 34, "P95 %.0f MS" % p95, DIM, 1)
            x += bar_w + gap
        shown = THREAD_LABELS.get(label, label.upper())
        canvas.text(group_x + (2 * bar_w + gap) // 2 - len(shown) * 9, base + 62, shown, INK, 3, "start")
        x += group_gap
    canvas.rect(40, base, width - 80, 2, GRID)
    canvas.save(out)


def pie(out, title, detail, slices):
    """A pie of the time of one frame of the vanilla game. slices: list of (name, ms). The shares add up to 100 percent of the frame. The line
    under the title is HARDWARE_VANILLA, then the detail (the scene) when there is one."""
    subtitle = HARDWARE_VANILLA + (", " + detail if detail else "")
    colors = [STRONG_RED, STRONG_BLUE, STRONG_GRAY, STRONG_GREEN]
    total = sum(ms for _, ms in slices)
    width, height, radius = 1300, 560, 190
    cx, cy = 260, 340
    canvas = Canvas(width, height, PAPER)
    canvas.text(24, 20, title, INK, 3)
    canvas.text(24, 62, subtitle, INK, 2)
    edges, running = [], 0.0
    for _, ms in slices:
        running += ms / total
        edges.append(running)
    for yy in range(cy - radius, cy + radius + 1):
        for xx in range(cx - radius, cx + radius + 1):
            dx, dy = xx - cx, yy - cy
            if dx * dx + dy * dy > radius * radius:
                continue
            # The angle runs clockwise from the top.
            turn = (math.atan2(dx, -dy) / (2 * math.pi)) % 1.0
            index = next((i for i, edge in enumerate(edges) if turn < edge), len(slices) - 1)
            canvas.rect(xx, yy, 1, 1, colors[index % len(colors)])
    y = 150
    for (name, ms), color in zip(slices, colors):
        canvas.rect(560, y, 36, 36, color)
        canvas.text(616, y, name, INK, 2)
        canvas.text(616, y + 22, "%.1f MS (%.0f%%)" % (ms, 100.0 * ms / total), DIM, 2)
        y += 80
    canvas.text(560, y + 10, "TOTAL: %.1f MS" % total, INK, 2)
    canvas.save(out)


def ablation(rows, names, out, column, pt):
    blocks = ab_stats.blocks_of(rows, 5)
    table = []
    for state, name in enumerate(names, 1):
        diffs = ab_stats.pairs(blocks, column).get(state, [])
        if len(diffs) >= 2:
            # The cost of a pass is the time that the frame loses when the pass runs: the opposite of the change.
            table.append((NAMES_PT.get(name, name.upper()), -statistics.mean(diffs), 2 * statistics.stdev(diffs) / math.sqrt(len(diffs))))
    table.sort(key=lambda t: -t[1])
    limit = max([abs(m) + e for _, m, e in table] + [1.0])
    zero, half = 620, 200
    canvas = Canvas(1000, 140 + 38 * len(table), PAPER)
    what = "FRAME" if column == "period_ms" else "GPU"
    canvas.text(24, 20, f"CUSTO DE CADA PASSE NO TEMPO DE {what} (MS)", INK, 3)
    canvas.text(24, 56, "MENOS E MELHOR", INK, 2)
    canvas.rect(zero, 84, 2, 38 * len(table) + 6, DIM)
    for i, (name, cost, err) in enumerate(table):
        y = 92 + 38 * i
        end = zero + round(cost / limit * half)
        real = abs(cost) > err
        canvas.text(24, y + 6, name, INK, 2)
        canvas.rect(min(zero, end), y, max(3, abs(end - zero)), 26, STRONG_RED if real else STRONG_GRAY)
        low, high = zero + round((cost - err) / limit * half), zero + round((cost + err) / limit * half)
        canvas.rect(low, y + 12, max(2, high - low), 3, INK)
        canvas.rect(low, y + 6, 3, 15, INK)
        canvas.rect(high, y + 6, 3, 15, INK)
        canvas.text(976, y + 6, f"{cost:+.1f} MS", INK if real else DIM, 2, "end")
    legend(canvas, 106 + 38 * len(table), [(STRONG_RED, "CUSTO REAL"), (STRONG_GRAY, "DENTRO DO RUIDO, SEM CONCLUSAO")])
    canvas.save(out)


def main(argv):
    min_bonds = int(argv[argv.index("--min-bonds") + 1]) if "--min-bonds" in argv else 0
    column = argv[argv.index("--column") + 1] if "--column" in argv else "period_ms"
    pt = "--pt" in argv
    state = int(argv[argv.index("--state") + 1]) if "--state" in argv else None

    def read_state(path):
        # With --state only the frames of that state of SR_AB_ALT count (1 is vanilla), without the first frames of each block.
        rows = read(path, min_bonds)
        if state is None:
            return rows
        return [r for block_state, part in ab_stats.blocks_of(rows, 8) if block_state == state for r in part]
    if len(argv) >= 4 and argv[0] == "both":
        both(read_state(argv[1]), argv[2], pt, argv[argv.index("--title") + 1] if "--title" in argv else "TEMPO DE QUADROS DO SUBROSA")
    elif argv and argv[0] == "modes" and len(argv) >= 2 and "--run" in argv:
        runs = []
        for i, token in enumerate(argv):
            if token == "--run":
                label, path, bonds = argv[i + 1].rsplit(":", 2)
                runs.append((label, path, int(bonds)))
        modes(runs, argv[1], argv[argv.index("--title") + 1] if "--title" in argv else "TEMPO DE QUADROS DO SUBROSA", "--fps" in argv)
    elif len(argv) >= 3 and argv[0] == "threads":
        threads(argv[1], argv[2], argv[argv.index("--title") + 1] if "--title" in argv else "SUBROSA EM MULTITHREADING (SIMULA\u00c7\u00c3O SEPARADA DA RENDERIZA\u00c7\u00c3O)")
    elif len(argv) >= 3 and argv[0] == "pie" and "--slice" in argv:
        slices = []
        for i, token in enumerate(argv):
            if token == "--slice":
                name, ms = argv[i + 1].rsplit(":", 1)
                slices.append((name, float(ms)))
        pie(argv[1], argv[argv.index("--title") + 1] if "--title" in argv else "TEMPO DE UM QUADRO",
            argv[argv.index("--subtitle") + 1] if "--subtitle" in argv else "", slices)
    elif len(argv) >= 4 and argv[0] == "cpu":
        cpu(read(argv[1], min_bonds), argv[2], pt)
    elif len(argv) >= 4 and argv[0] == "stages":
        stages(read(argv[1], min_bonds), argv[2], pt)
    elif len(argv) >= 5 and argv[0] == "ab":
        ablation(read(argv[1], min_bonds), argv[2].split(","), argv[3], column, pt)
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
