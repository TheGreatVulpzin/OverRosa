"""Turn the BMP captures of the smoke scenarios into PNG files, so that a viewer can read them.

Usage: python -I tools/bmp_to_png.py file.bmp [file.bmp ...]      (the PNG goes next to each BMP)
Reads 24 and 32 bit BMP files with no compression."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_split as ms  # noqa: E402


def convert(path):
    data = Path(path).read_bytes()
    if data[:2] != b"BM":
        raise SystemExit(f"{path}: not a BMP file")
    offset, = struct.unpack_from("<I", data, 10)
    width, height, _, bits, compression = struct.unpack_from("<iiHHI", data, 18)
    if compression not in (0, 3) or bits not in (24, 32):
        raise SystemExit(f"{path}: only 24 and 32 bit BMP files with no compression")
    top_down = height < 0
    height = abs(height)
    step = bits // 8
    stride = (width * step + 3) // 4 * 4
    out = bytearray()
    for y in range(height):
        row = data[offset + (y if top_down else height - 1 - y) * stride:][:width * step]
        for x in range(width):
            b, g, r = row[x * step], row[x * step + 1], row[x * step + 2]
            out += bytes((r, g, b, 255))
    target = Path(path).with_suffix(".png")
    target.write_bytes(ms.png_encode(width, height, bytes(out)))
    print(target)


if __name__ == "__main__":
    for name in sys.argv[1:]:
        convert(name)
