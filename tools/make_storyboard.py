"""Make a storyboard (one PNG with a grid of captures) and a GIF from the PNG captures of smoke runs (needs Pillow).

Usage:
  python -P tools/make_storyboard.py OUT_PREFIX ROW_FOLDER [ROW_FOLDER ...] [--crop X0,Y0,X1,Y1] [--scale 0.5] [--ms 250]

Each ROW_FOLDER holds the captures of one run (the files NN-name.png that tools/smoke_script.py writes). A folder is a row of the storyboard, and
the captures are the columns, in the order of their names. The GIF shows the rows side by side, one frame for each column. The folder name is
written on the row. Use --crop to cut the part of the screen that matters (for example the character).
"""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw


def frames_of(folder):
    return sorted(Path(folder).glob("*.png"))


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
    parser.add_argument("--ms", type=int, default=250, help="the time of a frame of the GIF")
    args = parser.parse_args(argv)
    crop = tuple(int(v) for v in args.crop.split(",")) if args.crop else None
    rows = []
    for folder in args.folders:
        names = frames_of(folder)
        if not names:
            print(f"make_storyboard: no PNG in {folder}", file=sys.stderr)
            return 1
        rows.append([label(load(n, crop, args.scale), f"{Path(folder).name} {n.stem}") for n in names])
    columns = min(len(r) for r in rows)
    width, height = rows[0][0].size
    sheet = Image.new("RGB", (width * columns, height * len(rows)))
    for y, row in enumerate(rows):
        for x in range(columns):
            sheet.paste(row[x], (x * width, y * height))
    sheet.save(f"{args.prefix}_storyboard.png")
    frames = []
    for x in range(columns):
        frame = Image.new("RGB", (width * len(rows), height))
        for y, row in enumerate(rows):
            frame.paste(row[x], (y * width, 0))
        frames.append(frame.convert("P", palette=Image.ADAPTIVE, colors=128))
    frames[0].save(f"{args.prefix}.gif", save_all=True, append_images=frames[1:], duration=args.ms, loop=0)
    print(f"{args.prefix}_storyboard.png {sheet.size[0]}x{sheet.size[1]}, {args.prefix}.gif {columns} frames")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
