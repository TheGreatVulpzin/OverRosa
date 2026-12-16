"""Turn the BMP captures of the smoke scenarios into PNG files, so that a viewer can read them.

Usage: python -I tools/bmp_to_png.py file.bmp [file.bmp ...]      (the PNG goes next to each BMP)
Reads 24 and 32 bit BMP files with no compression."""
import struct
import sys
import zlib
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
    # One row at a time with slices of bytes, so a run with hundreds of captures does not wait for a loop over every pixel. The PNG is RGB (the
    # alpha of the BMP is not used) and the compression is light: the time of a run is in this step.
    raw = bytearray()
    for y in range(height):
        row = data[offset + (y if top_down else height - 1 - y) * stride:][:width * step]
        line = bytearray(width * 3)
        line[0::3] = row[2::step]
        line[1::3] = row[1::step]
        line[2::3] = row[0::step]
        raw += b"\0" + line
    target = Path(path).with_suffix(".png")
    target.write_bytes(png_rgb(width, height, bytes(raw)))
    print(target)


def png_rgb(width, height, rows):
    """A PNG file of 8 bit RGB. rows: for each row a filter byte (0) and the width times 3 bytes."""
    def piece(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    return (b"\x89PNG\r\n\x1a\n" + piece(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            piece(b"IDAT", zlib.compress(rows, 3)) + piece(b"IEND", b""))


if __name__ == "__main__":
    for name in sys.argv[1:]:
        convert(name)
