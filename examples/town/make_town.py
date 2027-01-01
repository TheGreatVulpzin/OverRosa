#!/usr/bin/env python3
"""Make the map of the example mod demo.town: a small town with its own streets, buildings and blocks.

Usage: python -I examples/town/make_town.py [folder]
  [folder]  where to write (the default is the folder of this script). The files go in <folder>/data

No byte comes from the files of the game. The buildings use names of textures of the game, and each player has those.
docs/formatos.md has the formats, and docs/mod-keys.md (Records in a map file) has the keys of the lights.
"""
import random
import struct
import sys
import zlib
from pathlib import Path

CELL = 4.0          # m, the side of a cell
CITY_VERSION, BUILDING_VERSION, BLOCK_VERSION = 1006, 1010, 1002
TILES = 1024        # the side of the list of tiles
GROUND = 6          # the level of cells that stands on the ground
SOLID, ROOM = 0x40000000, 0xFFFF
WALL, OPENING, DOOR = 9, 10, 12     # the kinds of a wall. 1 to 8 are the windows of the style of the cell
HOUSE, OFFICE, GLASS, PARKING = range(4)  # the styles of windows

TEXTURES = ["concrete", "brick", "redbricks", "lightbrick", "whiteconcrete", "greyroof", "shingleroof0", "lightplaster",
            "ceiling0", "carpet", "greycarpet", "marble", "woodpanels0", "cinder", "red", "blackroof", "brickwork-texture", "town_metal"]
BLOCKS = ["town_lamp", "town_lamp_square", "town_stairs", "town_canopy", "town_roofsign", "town_bench", "town_tank"]


def chunk(tag, data):
    return tag + struct.pack("<I", len(data)) + data


def records(text):
    """The chunk with the text of the records."""
    raw = text.encode("utf-8")
    return chunk(b"RECS", struct.pack("<2I", 1, len(raw)) + raw)


def shop_role(kind, label, title):
    """The chunk that makes a building a shop: 14 is a gun store."""
    return chunk(b"ROLE", struct.pack("<3I", 1, kind, 16) + struct.pack("B", len(label)) + label.encode() +
                 struct.pack("<H", len(title)) + title.encode())


def picture(color, side=16):
    """A PNG with one color."""
    def part(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    rows = (b"\0" + bytes(color) * side) * side
    return (b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", side, side, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))


def name64(text):
    return text.encode("ascii").ljust(64, b"\0")


# ---- blocks

def box(x0, y0, z0, x1, y1, z1, slot=0, top=None):
    """A box in m. "top" is another rectangle (x0, z0, x1, z1) for the upper side, for a box that gets thinner."""
    a, b, c, d = top or (x0, z0, x1, z1)
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (a, y1, b), (c, y1, b), (c, y1, d), (a, y1, d)]
    data = b"".join(struct.pack("<3f", *(v / CELL for v in p)) for p in corners)
    return data + struct.pack("<7i", slot, 0, 0, 0, 0, 0, 63)


def beam(x0, x1, y0, y1, z0, z1, width, height):
    """A bar of the arm of a lamp, from the height y0 at z0 to the height y1 at z1."""
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1),
               (x0, y0 + height, z0), (x1, y0 + height, z0), (x1, y1 + height, z1), (x0, y1 + height, z1)]
    return b"".join(struct.pack("<3f", *(v / CELL for v in p)) for p in corners) + struct.pack("<7i", 1, 0, 0, 0, 0, 0, 63)


def block(size, boxes, text="", walls=(0, 0, 0, 0, 0, 0)):
    """walls: the floor, the ceiling, and the walls at z1, x0, z0 and x1."""
    data = struct.pack("<I10i", BLOCK_VERSION, *size, *walls, 0) + struct.pack("<I", len(boxes)) + b"".join(boxes)
    return data + (records(text) if text else b"")


# The lamps of the 1980s: high pressure sodium in the streets and in the warehouse, fluorescent tubes (4100 K) at work, and bulbs (2700 K) at home.
SODIUM, TUBE, BULB = "#FFB74C", "#EAF5E4", "#FFC58F"

# The place is from the middle of the block: under the head, over the street.
LAMP = f"""[bulb]
type=light
position=0, 7.55, -3.9
condition=night
delay=0s..20s
color={SODIUM}
range=30m
brightness=2
flare_size=1.8m
"""


def lamp_block():
    """A street lamp as in the photos of a US street: a thin pole of 8 m, an arm of 2.6 m and a flat head. It stands on its own piece of sidewalk."""
    c, h = 2.0, 0.07
    return block((1, 2, 1), [
        box(0, 0, 0, 4, 0.25, 4),
        box(c - 0.22, 0.25, 0.48, c + 0.22, 0.85, 0.92, 1, (c - 0.16, 0.54, c + 0.16, 0.86)),
        box(c - 0.11, 0.85, 0.59, c + 0.11, 7.6, 0.81, 1, (c - 0.06, 0.64, c + 0.06, 0.76)),
        beam(c - h / 2, c + h / 2, 7.4, 7.9, 0.7, -0.5, h, h),
        beam(c - h / 2, c + h / 2, 7.9, 7.95, -0.5, -1.5, h, h),
        box(c - 0.16, 7.82, -2.25, c + 0.16, 8.02, -1.35, 1, (c - 0.1, -2.1, c + 0.1, -1.4)),
        box(c - 0.12, 7.76, -2.15, c + 0.12, 7.82, -1.6, 2)], LAMP)


def square_lamp_block():
    """A street lamp in the style of the traffic lights of the game: straight square bars with one dark color, and a box at the end of the arm."""
    c = 2.0
    return block((1, 2, 1), [
        box(0, 0, 0, 4, 0.25, 4),
        box(c - 0.1875, 0.25, 0.5125, c + 0.1875, 7.5, 0.8875, 1),
        box(c - 0.125, 7.375, -2.3, c + 0.125, 7.625, 0.7, 1),
        box(c - 0.25, 7.3, -2.5, c + 0.25, 7.7, -1.5, 1),
        box(c - 0.19, 7.24, -2.42, c + 0.19, 7.3, -1.58, 2)], LAMP.replace("7.55, -3.9", "7.1, -4"))


def stairs_block():
    """Two cells long and one floor high, with 16 steps. They go up to the far end (z = 0)."""
    steps = [box(0.1, 0.0, 8 - 0.5 * (i + 1), 3.9, 0.25 * (i + 1), 8 - 0.5 * i) for i in range(16)]
    return block((1, 1, 2), steps, walls=(0, 0, 0, 1, 0, 1))


def canopy_block():
    """The roof of a gas station: 5 by 3 cells, four columns, two pumps and a light under the roof."""
    parts = [box(0, 4.6, 0, 20, 5.3, 12, 1), box(-0.1, 4.75, -0.1, 20.1, 5.05, 12.1, 2)]
    parts += [box(x - 0.2, 0, z - 0.2, x + 0.2, 4.6, z + 0.2, 1) for x in (3, 17) for z in (2, 10)]
    for x in (7, 13):
        parts += [box(x - 0.6, 0, 4.5, x + 0.6, 0.2, 7.5), box(x - 0.3, 0.2, 5.5, x + 0.3, 1.8, 6.5, 2), box(x - 0.32, 1.2, 5.7, x + 0.32, 1.6, 6.3, 1)]
    text = "\n".join(f"[tube{i}]\ntype=light\n" + (f"condition=night\ncolor={TUBE}\nrange=18m\nbrightness=1.6\nflare_size=0.8m\n" if i == 0 else "parent=tube0\n") +
                     f"position={x}, 4.3, 0\n" for i, x in enumerate((-5, 5)))
    return block((5, 2, 3), parts, text)


def roof_sign_block():
    """A board on two legs, with a red light at its front."""
    return block((3, 1, 1), [box(1, 0, 1.9, 1.2, 1, 2.1, 1), box(10.8, 0, 1.9, 11, 1, 2.1, 1), box(0.3, 0.8, 1.8, 11.7, 3.4, 2.2, 0),
                             box(0.5, 1.0, 1.7, 11.5, 3.2, 1.8, 2)],
                 "[glow]\ntype=light\nposition=0, 2, -2.2\ncondition=night\ncolor=#FF3020\nrange=14m\nbrightness=1.8\nflare_size=1.2m\n")


def bench_block():
    return block((1, 1, 1), [box(0.8, 0, 1.6, 1.0, 0.45, 2.2, 1), box(3.0, 0, 1.6, 3.2, 0.45, 2.2, 1), box(0.5, 0.45, 1.5, 3.5, 0.55, 2.3),
                             box(0.5, 0.75, 2.25, 3.5, 1.15, 2.35)])


def tank_block():
    """A water tank on four legs, for a roof."""
    legs = [box(x - 0.1, 0, z - 0.1, x + 0.1, 2, z + 0.1, 1) for x in (1.2, 6.8) for z in (1.2, 6.8)]
    return block((2, 2, 2), legs + [box(0.8, 2, 0.8, 7.2, 5.4, 7.2), box(0.8, 5.4, 0.8, 7.2, 6.8, 7.2, 1, (3.6, 3.6, 4.4, 4.4))])


# ---- buildings

class Building:
    """A grid of cells. wall_row is the wall at the north of a cell (its small z), wall_col is the wall at the west (its small x)."""

    def __init__(self, name, width, depth, floors, outside, inside, floor, roof="greyroof", style=HOUSE):
        self.name, self.width, self.depth, self.floors, self.style = name, width, depth, floors, style
        self.outside, self.inside, self.floor, self.roof = outside, inside, floor, roof
        self.cells, self.rows, self.cols, self.placed, self.open = set(), {}, {}, {}, set()
        self.lamps, self.extra, self.text = [], b"", ""

    def room(self, f, x0, z0, x1, z1, wall=WALL):
        """Fill the cells of a floor and put a wall around them."""
        for z in range(z0, z1):
            for x in range(x0, x1):
                self.cells.add((f, z, x))
        for x in range(x0, x1):
            self.rows[f, z0, x] = self.rows[f, z1, x] = wall
        for z in range(z0, z1):
            self.cols[f, z, x0] = self.cols[f, z, x1] = wall

    def wall_x(self, f, x0, x1, z, doors=()):
        for x in range(x0, x1):
            self.rows[f, z, x] = OPENING if x in doors else WALL

    def wall_z(self, f, x, z0, z1, doors=()):
        for z in range(z0, z1):
            self.cols[f, z, x] = OPENING if z in doors else WALL

    def put(self, f, z, x, block_name, turn=0, outside=False):
        """Put a block in a cell: in a room, or outside of the walls."""
        self.placed[f, z, x] = (0x80000000 | turn << 24 | BLOCKS.index(block_name), outside)

    def stairs(self, f, x, z):
        """Stairs from the floor f to the next one, from the south (z + 1) to the north (z). The floor above is open there."""
        self.put(f, z, x, "town_stairs")
        self.open |= {(f + 1, z, x), (f + 1, z + 1, x)}

    def lamp(self, f, x, z, height=3.3):
        """A lamp at the cells x, z, which may be fractions."""
        self.lamps.append(((x - self.width / 2) * CELL, f * CELL + height, (z - self.depth / 2) * CELL))

    def light_text(self, color, reach, brightness):
        """One record for each lamp. Under a roof with a block on it, the lamps shine down, so the block stays dark."""
        out, top = [], (self.floors - 2) * CELL if any(outside and key[0] for key, (_, outside) in self.placed.items()) else 1e9
        for i, place in enumerate(self.lamps):
            head = f"color={color}\nrange={reach}m\nbrightness={brightness}\ninside_only=true\n" if i == 0 else "parent=lamp0\n"
            if place[1] > top:
                head += "cone_angle=170\ndirection=0, -1, 0\n"
            out.append(f"[lamp{i}]\ntype=light\n{head}position={place[0]:g}, {place[1]:g}, {place[2]:g}\n")
        return "\n".join(out)

    def data(self):
        t = TEXTURES.index
        out = [struct.pack("<I", BUILDING_VERSION), name64(self.name), struct.pack("<4I", self.width, self.depth, self.floors, len(TEXTURES))]
        out += [name64(n) for n in TEXTURES] + [struct.pack("<I", len(BLOCKS))] + [name64(n) for n in BLOCKS]
        side, wall = t(self.outside), t(self.inside)
        outer = (t("concrete"), side, side, side, side, t(self.roof), 0, 0)
        inner = (t(self.floor), wall, wall, wall, wall, t("ceiling0"), 0, 0)
        for f in range(self.floors):
            for z in range(self.depth + 1):
                for x in range(self.width + 1):
                    key = (f, z, x)
                    a, b = (SOLID, ROOM) if key in self.cells else (0, 0)
                    used = outer
                    if key in self.placed:
                        word, outside = self.placed[key]
                        a, b = (word, 0) if outside else (a, word)
                        if outside:
                            used = (t("concrete"), t("town_metal"), t("whiteconcrete"), 0, 0, 0, 0, 0)
                    out.append(struct.pack("<2I4i8H8H4i", a, b, self.style, self.rows.get(key, 0), self.cols.get(key, 0), int(key not in self.open),
                                           *used, *inner, 0, 0, 0, 0))
        out.append(bytes(16 * 24))
        return b"".join(out) + self.extra + (records(self.text) if self.text else b"")


def store():
    """A shop with one floor, a glass front and a sign on its roof. It is a gun store for the game."""
    b = Building("town_store", 9, 7, 2, "redbricks", "lightplaster", "woodpanels0", "blackroof", GLASS)
    b.room(0, 0, 0, 9, 7)
    for x in range(9):
        b.rows[0, 0, x] = 1
    b.rows[0, 0, 4] = DOOR
    b.wall_x(0, 0, 9, 5, doors=(2, 6))
    b.put(1, 0, 3, "town_roofsign", outside=True)
    for x in (2, 4.5, 7):
        b.lamp(0, x, 2.5)
    b.lamp(0, 4.5, 6)
    b.text = b.light_text(TUBE, 13, 1.8)
    b.extra = shop_role(14, "", "Town Guns")
    return b


def flats():
    """Four floors: a hall with the stairs in the middle and a flat in each corner."""
    b = Building("town_flats", 13, 9, 5, "brickwork-texture", "lightplaster", "carpet", "greyroof", HOUSE)
    for f in range(4):
        b.room(f, 0, 0, 13, 9, 1)
        b.wall_z(f, 5, 0, 9, doors=(1, 7))
        b.wall_z(f, 8, 0, 9, doors=(1, 7))
        b.wall_x(f, 0, 5, 4)
        b.wall_x(f, 8, 13, 4)
        for z in range(0, 9):
            if z == 4:
                b.cols[f, z, 5] = b.cols[f, z, 8] = WALL
        if f < 3:
            b.stairs(f, 5 if f % 2 == 0 else 7, 3)
        for x in (2.5, 10.5):
            for z in (2, 6.5):
                b.lamp(f, x, z)
        for z in (1.5, 4, 7.5):
            b.lamp(f, 6.5, z)
    b.rows[0, 0, 6] = DOOR
    b.rows[0, 9, 6] = DOOR
    b.put(4, 5, 2, "town_tank", outside=True)
    b.text = b.light_text(BULB, 12, 1.7)
    return b


def office():
    """Ten floors with long windows. The stairs stand in the middle, and some floors are dark."""
    b = Building("town_office", 14, 12, 11, "whiteconcrete", "lightplaster", "greycarpet", "greyroof", OFFICE)
    rng = random.Random(7)
    for f in range(10):
        b.room(f, 0, 0, 14, 12, 4)
        b.wall_z(f, 5, 4, 8, doors=(7,))
        b.wall_z(f, 9, 4, 8, doors=(4,))
        b.wall_x(f, 5, 9, 4)
        b.wall_x(f, 5, 9, 8)
        if f < 9:
            b.stairs(f, 6 if f % 2 == 0 else 7, 5)
        b.lamp(f, 7, 4.6)
        b.lamp(f, 7, 7.4)
        if f in (0, 1) or rng.random() < 0.7:
            for x in (2.5, 7, 11.5):
                for z in (2, 10):
                    b.lamp(f, x, z)
            for x in (2.5, 11.5):
                b.lamp(f, x, 6)
    for x in range(14):
        b.rows[0, 0, x] = 4
    b.rows[0, 0, 6] = b.rows[0, 0, 7] = DOOR
    b.put(10, 4, 5, "town_tank", outside=True)
    b.text = b.light_text(TUBE, 13, 1.0)
    return b


def warehouse():
    """One hall two floors high, with an upper floor at one end and stairs to it."""
    b = Building("town_warehouse", 16, 10, 2, "cinder", "cinder", "concrete", "blackroof", PARKING)
    b.room(0, 0, 0, 16, 10)
    b.room(1, 0, 0, 16, 10, 1)
    for x in (3, 4, 11, 12):
        b.rows[0, 0, x] = OPENING
    b.open |= {(1, z, x) for z in range(10) for x in range(4, 16)}
    b.stairs(0, 3, 6)
    for x in (4.5, 8, 12):
        for z in (2.5, 7.5):
            b.lamp(1, x + 1, z, 3.2)
    b.lamp(0, 2, 3)
    b.text = b.light_text(SODIUM, 18, 1.9)
    return b


def single(name, width, depth, floors, block_name):
    """A building that is only one block of this map."""
    b = Building(name, width, depth, floors, "concrete", "concrete", "concrete")
    b.put(0, 0, 0, block_name, outside=True)
    return b


# ---- the town

XS, ZS = (128, 160, 192, 224), (224, 256, 288, 320)  # the streets, in cells
HALF, WALK = 3, 2   # half a street and a sidewalk, in cells
POSTS = (4, 12, 19, 27)  # the cells of the lamps between two crossings: about 30 m, and one near each corner
WALKWAY, LOT, GRASS = 16, 17, 18


def city():
    crossings = [(x, z) for z in ZS for x in XS]
    number = {p: i for i, p in enumerate(crossings)}
    streets, tiles, buildings = [], bytearray(TILES * TILES), []
    names = ("Harbor", "Main", "Union", "Station")
    for i, x in enumerate(XS):
        streets += [(number[x, a], number[x, b], 1, names[i] + " Ave") for a, b in zip(ZS, ZS[1:])]
    for i, z in enumerate(ZS):
        streets += [(number[a, z], number[b, z], 0, f"{i + 1}{('st', 'nd', 'rd', 'th')[i]} Street") for a, b in zip(XS, XS[1:])]

    # A demo starts at the first end of the first street.
    start = streets.index(next(s for s in streets if s[0] == number[160, 256] and s[2] == 1))
    streets.insert(0, streets.pop(start))

    def fill(x0, z0, x1, z1, tile):
        for z in range(z0, z1):
            tiles[z * TILES + x0:z * TILES + x1] = bytes([tile]) * (x1 - x0)

    edge = 10
    fill(XS[0] - HALF - edge, ZS[0] - HALF - edge, XS[-1] + HALF + edge, ZS[-1] + HALF + edge, GRASS)
    fill(XS[0] - HALF - WALK, ZS[0] - HALF - WALK, XS[-1] + HALF + WALK, ZS[-1] + HALF + WALK, WALKWAY)
    for x0, x1 in zip(XS, XS[1:]):
        for z0, z1 in zip(ZS, ZS[1:]):
            park = (x0, z0) == (160, 256)
            fill(x0 + HALF + WALK, z0 + HALF + WALK, x1 - HALF - WALK, z1 - HALF - WALK, GRASS if park else LOT)
    for x in XS:
        fill(x - HALF, ZS[0] - HALF, x + HALF, ZS[-1] + HALF, 0)
    for z in ZS:
        fill(XS[0] - HALF, z - HALF, XS[-1] + HALF, z + HALF, 0)

    # A pair of lamps on each side of a street, one facing the other. The arm is over the street: the block has it at its small z.
    posts = set()
    for z in ZS:
        for a in XS[:-1]:
            for x in (a + step for step in POSTS):
                posts |= {(x, z + HALF, 0), (x, z - HALF - 1, 2)}
    for x in XS:
        for a in ZS[:-1]:
            for z in (a + step for step in POSTS):
                posts |= {(x + HALF, z, LAMP_WEST), (x - HALF - 1, z, LAMP_EAST)}
    buildings += [("town_post_square", x, z, turn) for x, z, turn in sorted(posts)]

    def block_of(column, row, *entries):
        x0, z0 = XS[column] + HALF + WALK, ZS[row] + HALF + WALK
        buildings.extend((name, x0 + dx, z0 + dz, turn) for name, dx, dz, turn in entries)

    # A block has 22 by 22 cells inside of its sidewalks.
    block_of(0, 0, ("town_flats", 0, 0, 0), ("town_store", 13, 0, 0), ("town_warehouse", 3, 12, 2))
    block_of(1, 0, ("town_office", 0, 0, 0), ("town_store", 13, 0, 0), ("town_flats", 9, 13, 2))
    block_of(2, 0, ("town_warehouse", 0, 0, 0), ("town_flats", 4, 13, 2))
    block_of(0, 1, ("town_store", 0, 0, 0), ("town_office", 8, 10, 2), ("town_flats", 9, 0, 0))
    block_of(1, 1, *[("town_seat", x, z, t) for x, z, t in ((4, 4, 0), (10, 4, 0), (16, 4, 0), (4, 17, 2), (10, 17, 2), (16, 17, 2))],
             *[("town_post_square", x, z, 0) for x, z in ((6, 10), (15, 10), (10, 7), (10, 15))])
    block_of(2, 1, ("town_gas", 3, 3, 0), ("town_store", 12, 14, 2), ("town_flats", 0, 13, 2))
    block_of(0, 2, ("town_office", 4, 0, 0), ("town_store", 2, 15, 2), ("town_store", 12, 15, 2))
    block_of(1, 2, ("town_flats", 0, 0, 0), ("town_store", 13, 0, 0), ("town_office", 4, 10, 2))
    block_of(2, 2, ("town_warehouse", 0, 0, 0), ("town_office", 8, 10, 2))

    out = [struct.pack("<2I", CITY_VERSION, len(crossings))] + [struct.pack("<3i", x, 0, z) for x, z in crossings]
    out += [struct.pack("<I", len(streets))] + [struct.pack("<5i", a, b, kind, HALF, HALF) + n.encode().ljust(32, b"\0") for a, b, kind, n in streets]
    out += [bytes(tiles), struct.pack("<I", len(buildings))]
    out += [name64(n) + struct.pack("<4i", x, GROUND, z, turn) for n, x, z, turn in buildings]
    text = ("; The record of the game leads to a bar of its own map, and this map has none.\n"
            "[start]\ntype=patch\npatch=overrosa:world_start\nlocation=none\nposition=640, 24.5, 1060\nradius=6m\n")
    return b"".join(out) + records(text), len(posts), len(buildings)


LAMP_WEST, LAMP_EAST = 3, 1


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parent) / "data"
    (root / "building").mkdir(parents=True, exist_ok=True)
    (root / "block").mkdir(exist_ok=True)
    (root / "texture").mkdir(exist_ok=True)
    (root / "texture" / "town_metal.png").write_bytes(picture((33, 33, 33)))
    blocks = {"town_lamp": lamp_block, "town_lamp_square": square_lamp_block, "town_stairs": stairs_block, "town_canopy": canopy_block, "town_roofsign": roof_sign_block,
              "town_bench": bench_block, "town_tank": tank_block}
    for name, make in blocks.items():
        (root / "block" / f"{name}.sbl").write_bytes(make())
    houses = [store(), flats(), office(), warehouse(), single("town_post", 1, 1, 2, "town_lamp"), single("town_post_square", 1, 1, 2, "town_lamp_square"), single("town_gas", 5, 3, 2, "town_canopy"),
              single("town_seat", 1, 1, 1, "town_bench")]
    for b in houses:
        (root / "building" / f"{b.name}.sbb").write_bytes(b.data())
    data, posts, buildings = city()
    (root / "city.sbc").write_bytes(data)
    print(f"{len(blocks)} blocks, {len(houses)} building files, {buildings} buildings on the map, {posts} street lamps")


if __name__ == "__main__":
    main()
