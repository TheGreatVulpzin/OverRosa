"""Compare two PNG files pixel by pixel with no library (8 bit RGB or RGBA, no interlace). Print how many pixels differ and the largest
difference of one channel. A tool for the tests of the draw (for example the cache of the sector shadow).

Usage: python -I tools/png_diff.py a.png b.png
"""
import struct
import sys
import zlib


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: not a PNG")
    pos, idat, header = 8, b"", None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    width, height, depth, color, _, _, interlace = header
    if depth != 8 or color not in (2, 6) or interlace != 0:
        raise SystemExit(f"{path}: only 8 bit RGB or RGBA without interlace")
    bpp = 3 if color == 2 else 4
    stride = width * bpp
    raw = zlib.decompress(idat)
    rows, prev = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + b) & 255
            elif kind == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return width, height, bpp, rows


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    wa, ha, bpp, a = read_png(sys.argv[1])
    wb, hb, _, b = read_png(sys.argv[2])
    if (wa, ha) != (wb, hb):
        raise SystemExit("sizes differ")
    count, worst, first = 0, 0, None
    for y in range(ha):
        if a[y] == b[y]:
            continue
        for x in range(wa):
            pa, pb = a[y][x * bpp:x * bpp + 3], b[y][x * bpp:x * bpp + 3]
            if pa != pb:
                count += 1
                worst = max(worst, max(abs(p - q) for p, q in zip(pa, pb)))
                if first is None:
                    first = (x, y)
    print(f"{count} of {wa * ha} pixels differ, largest channel difference {worst}, first at {first}")


main()
