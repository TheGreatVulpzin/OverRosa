"""Make a storyboard (one PNG with a grid of captures) and a GIF from the PNG captures of smoke runs (needs Pillow).

Usage:
  python -P tools/make_storyboard.py OUT_PREFIX ROW_FOLDER [ROW_FOLDER ...] [--crop X0,Y0,X1,Y1] [--scale 0.5] [--ms 250 | --fps 30] [--parts N] [--pad N]

Each ROW_FOLDER holds the captures of one run (the files NN-name.png that tools/smoke_script.py writes). A folder is a row of the storyboard, and
the captures are the columns, in the order of their names. The GIF shows the rows side by side, one frame for each column. The folder name is
written on the row. With --parts N each part of the script (the captures that a `mark` named, as NAME_0, NAME_1, ...) keeps at most N captures,
spread evenly with the first and the last, and the name of the part is written on them, so a run with `record` needs no list of frame numbers. --pad N holds the first and the last capture of the GIF for N more frames, so a loop does not start and stop in a jump. The picture keeps only the picked captures. The GIF keeps all of them, and --fps F plays them
at F captures a second (the game clock of the smoke client is 60 frames a second, so `record start 2` and --fps 30 play at the speed of the game). Use --crop to cut the part of the screen that matters (for example the character).
"""
import argparse
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw


def frames_of(folder):
    # The number at the start of a name has two digits up to 99 and three after it, so a plain sort puts 100 before 11. Sort by the number.
    return sorted(Path(folder).glob("*.png"), key=lambda p: (int(re.match(r"\d+", p.name).group()) if re.match(r"\d+", p.name) else -1, p.name))


def part_of(path):
    """The name of the part of a capture (NN-name_K.png gives name), or the whole stem when the name has no number."""
    match = re.fullmatch(r"\d+-(.+)[-_]\d+", Path(path).stem)
    return match.group(1) if match else Path(path).stem


def pick_parts(names, count):
    """At most count captures of each part, spread evenly and with the first and the last. The order of the run stays."""
    parts = {}
    for n in names:
        parts.setdefault(part_of(n), []).append(n)
    keep = set()
    for items in parts.values():
        if count >= len(items):
            keep.update(items)
        elif count == 1:
            keep.add(items[0])
        else:
            keep.update(items[round(i * (len(items) - 1) / (count - 1))] for i in range(count))
    return [n for n in names if n in keep]


def load(path, crop, scale):
    image = Image.open(path).convert("RGB")
    if crop:
        image = image.crop(crop)
    if scale != 1.0:
        image = image.resize((max(1, int(image.width * scale)), max(1, int(image.height * scale))), Image.LANCZOS)
    return image


def label(image, text):
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, 8 * len(text) + 8, 16), fill=(0, 0, 0))
    draw.text((4, 2), text, fill=(255, 255, 255))
    return image


def main(argv):
    parser = argparse.ArgumentParser(description="Make a storyboard and a GIF from smoke captures.")
    parser.add_argument("prefix")
    parser.add_argument("folders", nargs="+")
    parser.add_argument("--crop", help="X0,Y0,X1,Y1 of the part to keep")
    parser.add_argument("--scale", type=float, default=1.0)
    parser.add_argument("--fps", type=float, default=0.0, help="the speed of the GIF in captures a second (it replaces --ms)")
    parser.add_argument("--pad", type=int, default=0, help="hold the first and the last frame of the GIF for this many extra frames")
    parser.add_argument("--parts", type=int, default=0, help="keep at most this many captures of each part (a part is a mark of the script)")
    parser.add_argument("--ms", type=int, default=250, help="the time of a frame of the GIF")
    args = parser.parse_args(argv)
    crop = tuple(int(v) for v in args.crop.split(",")) if args.crop else None
    rows = []
    for folder in args.folders:
        names = frames_of(folder)
        if not names:
            print(f"make_storyboard: no PNG in {folder}", file=sys.stderr)
            return 1
        rows.append((names, pick_parts(names, args.parts) if args.parts > 0 else names))

    def tile(n):
        return label(load(n, crop, args.scale), f"{Path(folder_of[n]).name} {part_of(n) if args.parts > 0 else n.stem}")

    folder_of = {n: f for f, (names, _) in zip(args.folders, rows) for n in names}
    sheet_rows = [[tile(n) for n in picked] for _, picked in rows]
    columns = min(len(r) for r in sheet_rows)
    width, height = sheet_rows[0][0].size
    sheet = Image.new("RGB", (width * columns, height * len(sheet_rows)))
    for y, row in enumerate(sheet_rows):
        for x in range(columns):
            sheet.paste(row[x], (x * width, y * height))
    sheet.save(f"{args.prefix}_storyboard.png")
    gif_columns = min(len(names) for names, _ in rows)
    frames = []
    for x in range(gif_columns):
        frame = Image.new("RGB", (width * len(rows), height))
        for y, (names, _) in enumerate(rows):
            frame.paste(tile(names[x]), (y * width, 0))
        frames.append(frame)
    # One palette for the whole GIF. A palette for each frame makes the colors jump from frame to frame (a flicker).
    step = max(1, len(frames) // 24)
    sample = Image.new("RGB", (frames[0].width, frames[0].height * len(frames[::step])))
    for i, frame in enumerate(frames[::step]):
        sample.paste(frame, (0, i * frames[0].height))
    palette = sample.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    frames = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
    if args.pad > 0:
        frames = [frames[0]] * args.pad + frames + [frames[-1]] * args.pad
    duration = int(round(1000.0 / args.fps)) if args.fps > 0 else args.ms
    frames[0].save(f"{args.prefix}.gif", save_all=True, append_images=frames[1:], duration=duration, loop=0, optimize=False)
    print(f"{args.prefix}_storyboard.png {sheet.size[0]}x{sheet.size[1]}, {args.prefix}.gif {gif_columns} frames at {duration} ms")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
