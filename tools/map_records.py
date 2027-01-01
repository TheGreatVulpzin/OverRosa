"""Put records in a map file, show them or take them out. The records are text with the keys of the mods (docs/mod-keys.md).

Usage: python -I tools/map_records.py <file>                            show the records of the file
       python -I tools/map_records.py <file> --put <records.ini>        put the text in the file, in the place of the old one
       python -I tools/map_records.py <file> --clear                    take the records out
  <file>       a city (.sbc), a building (.sbb) or a block (.sbl)
  --out <new>  write a new file and leave <file> as it is

The other data of the file stays as it is. An old version becomes the newest one, and a file with no chunk gets a version of the original game. docs/modular.md (S5b) has the format."""
import argparse
import struct
import sys
from pathlib import Path

CHUNKS_VERSION = 1000
RECORDS_MAX = 256 * 1024
TRAILER_MAX = 512 * 1024
NEWEST = {".sbc": 6, ".sbb": 10, ".sbl": 2}
OLDEST = {".sbc": 6, ".sbb": 6, ".sbl": 1}


class Problem(Exception):
    pass


class Reader:
    def __init__(self, data):
        self.data, self.at = data, 0

    def skip(self, count):
        if count > len(self.data) - self.at:
            raise Problem("unexpected end of file")
        self.at += count

    def number(self):
        self.skip(4)
        return struct.unpack_from("<I", self.data, self.at - 4)[0]


def city_body(r, version):
    r.skip(r.number() * 12)  # intersections
    r.skip(r.number() * 52)  # streets
    r.skip(0x100000)  # tiles
    r.skip(r.number() * 80)  # buildings
    return r.data[4:r.at]


def building_body(r, version):
    """The body in the form of version 10. An old version has no value for some fields, and the game reads them as 0."""
    r.skip(64)
    size_x, size_z, floors = r.number(), r.number(), r.number()
    r.skip(r.number() * 64)  # materials
    r.skip(r.number() * 64)  # blocks
    out, cell = bytearray(r.data[4:r.at]), 60 if version == 6 else 64 if version < 10 else 72
    for _ in range((size_x + 1) * (size_z + 1) * floors):
        r.skip(cell)
        data = r.data[r.at - cell:r.at]
        if version == 6:
            data = data[:8] + bytes(4) + data[8:]
        if version < 8:
            data = data[:60] + bytes(4)
        out += data + bytes(72 - len(data))
    areas = 16 * 6 * 4
    if version < 9:
        return bytes(out) + bytes(areas)
    r.skip(areas)
    return bytes(out) + r.data[r.at - areas:r.at]


def block_body(r, version):
    r.skip(36)
    r.skip(r.number() * (24 + 16 * 5 * 4))  # surfaces
    if version == 1:
        return r.data[4:r.at] + bytes(4)
    r.skip(r.number() * (24 * 4 + 6 * 4 + 4))  # boxes
    return r.data[4:r.at]


BODIES = {".sbc": city_body, ".sbb": building_body, ".sbl": block_body}


def split(path):
    """Return the body of the file with no version, and the list of its chunks (tag, data)."""
    kind = path.suffix.lower()
    if kind not in BODIES:
        raise Problem("expected a .sbc, .sbb or .sbl file")
    data = path.read_bytes()
    reader = Reader(data)
    version = reader.number()
    if not OLDEST[kind] <= version <= NEWEST[kind] and version != NEWEST[kind] + CHUNKS_VERSION:
        raise Problem(f"unsupported version {version}, expected {OLDEST[kind]} to {NEWEST[kind]} or {NEWEST[kind] + CHUNKS_VERSION}")
    body, chunks = BODIES[kind](reader, min(version, NEWEST[kind])), []
    while version > CHUNKS_VERSION and reader.at < len(data):
        reader.skip(4)
        tag = data[reader.at - 4:reader.at]
        size = reader.number()
        reader.skip(size)
        chunks.append((tag, data[reader.at - size:reader.at]))
    return body, chunks


def join(path, body, chunks):
    version = NEWEST[path.suffix.lower()] + (CHUNKS_VERSION if chunks else 0)
    trailer = b"".join(tag + struct.pack("<I", len(data)) + data for tag, data in chunks)
    if len(trailer) >= TRAILER_MAX:
        raise Problem("chunk data too large (max 512 KB)")
    return struct.pack("<I", version) + body + trailer


def text_of(chunks):
    for tag, data in chunks:
        if tag == b"RECS":
            version, length = struct.unpack_from("<II", data) if len(data) >= 8 else (0, 0)
            if version != 1 or length > len(data) - 8:
                raise Problem("invalid RECS chunk")
            return data[8:8 + length]
    return b""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=Path)
    parser.add_argument("--put", type=Path, metavar="records.ini")
    parser.add_argument("--clear", action="store_true")
    parser.add_argument("--out", type=Path, metavar="new")
    args = parser.parse_args()
    try:
        body, chunks = split(args.file)
        if args.put is None and not args.clear:
            sys.stdout.buffer.write(text_of(chunks))
            return 0
        chunks = [c for c in chunks if c[0] != b"RECS"]
        if args.put is not None:
            text = args.put.read_bytes().replace(b"\r\n", b"\n")
            text.decode("utf-8")
            if len(text) > RECORDS_MAX:
                raise Problem("records too large (max 256 KB)")
            chunks.append((b"RECS", struct.pack("<II", 1, len(text)) + text))
        out = args.out or args.file
        if out.suffix.lower() != args.file.suffix.lower():
            raise Problem("--out needs the same kind of file")
        out.write_bytes(join(out, body, chunks))
    except (Problem, OSError, UnicodeDecodeError) as problem:
        print(f"{args.file}: {problem}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
