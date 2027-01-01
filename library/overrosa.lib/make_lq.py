"""Make the low quality explosions: python -I library/overrosa.lib/make_lq.py

It reads the other files of content/ and writes content/lq.ini and the pictures in texture/. Each layer with a model gets a second one with the end
"_lq": the same colors, times and forces, but flat squares that look at the camera. Run it again after a change of a layer or a blast.

A square covers less than a model, so there are more of them. A square is never half transparent: where a layer gets thin, its squares get small.
"""
import math
import pathlib
import random
import re
import struct
import sys
import zlib

HERE = pathlib.Path(__file__).resolve().parent
END = "_lq"
CELLS = 16  # the cells on a side of a picture
CELL = 16   # the pixels on a side of a cell
CURVE_MAX, COUNT_MAX, RATE_MAX = 8, 64, 900

# For the models of a layer: the side of a square against the side of the model, and how many squares come for one model.
SMOKE, FIRE, PIECE = (0.56, 2.4), (0.62, 2.0), (0.8, 1)
GIANT = (0.62, 1.9)
# Without these keys a model has another value than a picture.
OF_A_MODEL = {"gravity": "1", "drag": "0.14", "collision": "bounce"}


def read():
    records = {}
    for name in ("effects", "types", "giants", "blasts"):
        for line in (HERE / "content" / f"{name}.ini").read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line.startswith("["):
                record = records[line[1:-1]] = {"file": name}
            elif line and not line.startswith(";"):
                key, value = line.split("=", 1)
                record[key.strip()] = value.strip()
    return records


def with_parents(records, name):
    """The keys of a record with the ones of its parents. "sub_effects-=" and "sub_effects+=" change the list of the parent."""
    own = records[name]
    full = dict(with_parents(records, own["parent"])) if "parent" in own else {}
    for key, value in own.items():
        names = [x.strip() for x in full.get(key[:-1], "").split(",")]
        if key.endswith("-"):
            full[key[:-1]] = ", ".join(x for x in names if x != value)
        elif key.endswith("+"):
            full[key[:-1]] = ", ".join([*names, value])
        else:
            full[key] = value
    return full


def numbers(curve):
    """A curve such as "0.5m > 1m..2m" as [(0.5, 0.5), (1, 2)]."""
    steps = [[float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", step)] for step in curve.split(">")]
    return [(step[0], step[-1]) for step in steps]


def at(steps, place):
    place *= len(steps) - 1
    low = min(int(place), max(len(steps) - 2, 0))
    high = min(low + 1, len(steps) - 1)
    return [a + (b - a) * (place - low) for a, b in zip(steps[low], steps[high])]


def sizes(size, alpha, factor):
    """The sizes of the squares. A square of a layer with an alpha of 0.25 has half of the side, so it covers a quarter."""
    size, alpha = numbers(size), numbers(alpha)
    count = max(len(size), len(alpha))
    if min(len(size), len(alpha)) > 1 and len(size) != len(alpha):
        count = CURVE_MAX
    out = []
    for i in range(count):
        place = i / max(count - 1, 1)
        clear = [math.sqrt(x) for x in at(alpha, place)]
        low, high = [f"{side * factor * part:.3g}" for side, part in zip(at(size, place), clear)]
        out.append("0" if float(high) == 0 else f"{low}m" if low == high else f"{low}m..{high}m")
    return " > ".join(out)


def amounts(record, more):
    """More parts. Past the limit of "count" the rest comes in the first moment."""
    rate = float(record.get("rate", 0))
    count = int(record.get("count", 0 if rate else 1))
    if more == 1 or (count == 1 and not rate):
        return {}
    if not count:
        return {"rate": f"{rate * more:g}"}
    long = seconds(record["duration"]) if rate else 0
    rest = (count + rate * long) * more - COUNT_MAX
    if rest <= 0:
        return {"count": str(round(count * more))}
    long = max(long, 0.1, rest / RATE_MAX)
    return {"count": str(COUNT_MAX), "rate": str(round(rest / long)), "duration": f"{long:.2g}s"}


def seconds(value):
    return float(value[:-1]) if value.endswith("s") else float(value) / 60


def look(name, record):
    """The keys that turn the models of a layer into flat pictures."""
    models = record["model"]
    keys = {"model": "none", "texture": "square", "glow": "false", "follow": "false", "spin": "0", "angle": "0"}
    keys.update({key: value for key, value in OF_A_MODEL.items() if key not in record})
    if "vortex" in record:
        keys.pop("collision", None)
    if record.get("shading", "smooth") != "none":
        keys["shading"] = "flat"
    factor, more = GIANT if record["file"] == "giants" else FIRE if "chunk" in models else SMOKE
    if "splat" in models or "streaks" in models:
        keys["texture"] = "square_stain"
        return keys
    if "sphere" in models or "oval" in models:
        keys.update(texture="square_disc", shading="none", facing="camera")
        return keys
    if "bolt" in models:
        keys["texture"] = "square_bolt"
        return keys
    if "spike" in models:
        factor, more = 0.16, 1
        keys.setdefault("stretch", record.get("stretch", "0.1"))
    elif "debris" in models or "shard" in models:
        factor, more = PIECE
    elif int(record.get("count", 0 if "rate" in record else 1)) == 1:
        factor, more = 0.9, 1
    keys["size"] = sizes(record["size"], record.get("alpha", "1"), factor)
    if "alpha" in record:
        keys["alpha"] = "1"
    keys.update(amounts(record, more))
    return keys


def make(records):
    effects = [name for name in records if records[name]["type"] == "effect"]
    full = {name: with_parents(records, name) for name in effects}
    links = ("sub_effects", "trail_effect", "land_effect", "end_effect")
    names = {name: [x.strip() for key in links for x in full[name].get(key, "").split(",")] for name in effects}
    changed = {name for name in effects if "model" in full[name]}
    while True:
        more = {name for name in effects if name not in changed and changed.intersection(names[name])}
        if not more:
            break
        changed |= more
    out = ["; make_lq.py writes this file: do not change it by hand. README.md says what the end _lq means."]
    for name in effects:
        if name not in changed:
            continue
        keys = look(name, full[name]) if "model" in full[name] else {}
        for key in links:
            here = [x.strip() for x in full[name].get(key, "").split(",") if x.strip()]
            if changed.intersection(here):
                keys[key] = ", ".join(x + END if x in changed else x for x in here)
        out += ["", f"[{name}{END}]", "type=effect", f"parent={name}"] + [f"{key}={value}" for key, value in keys.items()]
    for name, record in records.items():
        if record["type"] == "action" and record.get("effect") in changed:
            out += ["", f"[{name}{END}]", "type=action", f"parent={name}", f"effect={record['effect']}{END}"]
    return "\n".join(out) + "\n"


def picture(name, cells, inside):
    """A white picture. "inside" says for each cell if it shows."""
    side = cells * CELL
    rows = []
    for y in range(cells):
        row = b"".join((b"\xff" * 4 if inside(x, y) else b"\xff\xff\xff\x00") * CELL for x in range(cells))
        rows.append((b"\x00" + row) * CELL)
    data = b"\x89PNG\r\n\x1a\n"
    for kind, body in ((b"IHDR", struct.pack(">IIBBBBB", side, side, 8, 6, 0, 0, 0)), (b"IDAT", zlib.compress(b"".join(rows), 9)), (b"IEND", b"")):
        data += struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    (HERE / "texture" / f"{name}.png").write_bytes(data)


def far(x, y):
    middle = (CELLS - 1) / 2
    return math.hypot(x - middle, y - middle) / (CELLS / 2)


def pictures():
    (HERE / "texture").mkdir(exist_ok=True)
    chance = random.Random(4)
    edge = [[chance.random() * 0.55 for _ in range(CELLS)] for _ in range(CELLS)]
    way, bolt = 7, []
    for _ in range(CELLS):
        way = max(3, min(CELLS - 4, way + chance.choice((-2, -1, 1, 2))))
        bolt.append(way)
    picture("square", 1, lambda x, y: True)
    picture("square_disc", CELLS, lambda x, y: far(x, y) <= 1)
    picture("square_stain", CELLS, lambda x, y: far(x, y) + edge[y][x] < 1.02)
    picture("square_bolt", CELLS, lambda x, y: min(bolt[y], bolt[y - 1] if y else bolt[y]) <= x <= max(bolt[y], bolt[y - 1] if y else bolt[y]))


def main():
    """With --check it writes nothing, and it says if content/lq.ini is old."""
    file, text = HERE / "content" / "lq.ini", make(read())
    if "--check" in sys.argv[1:]:
        return 0 if file.read_text(encoding="utf-8") == text else "content/lq.ini is old: run make_lq.py"
    file.write_text(text, encoding="utf-8", newline="\n")
    pictures()
    return 0


sys.exit(main())
