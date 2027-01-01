"""Run window and editor smoke scenarios in separate client processes."""
import argparse
from collections import Counter
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import subprocess
import struct
import time

ROOT = Path(__file__).resolve().parents[2]
SCENARIOS = {"menus": 360,"play": 600, "crash": 360, "buildings": 1800, "level": 360, "model": 300, "rejoin": 900, "rejoinbuy": 1200, "rejoinworld": 1200, "windowmodes": 600, "masterip": 360, "playername": 360, "keys": 600, "joinflood": 360, "lanscan": 360, "badfiles": 300, "assets": 300, "dllmodels": 300, "showcase": 300, "fuzzfiles": 7200, "consent": 600, "consentrefuse": 300, "consentinfo": 300, "consenturls": 300, "consentmany": 300, "consentbad": 300, "consentgame": 600, "mapgame": 600, "modregistry": 600, "rejoinvanilla": 900, "modmanager": 300, "blockparts": 300}
READY_SECONDS = 15
SMOKE_PORT = 27584  # the Direct IP field takes no port: the client uses the port of its options (the default)
SMOKE_SERVER_NAME = "SmokeServer"


MAP_MOD_BUILDINGS = 3


def city_with_buildings(original, keep):
    """The city file of the game with only the first "keep" placed buildings. Return (buildings of the game, bytes)."""
    import struct
    intersection, street, tiles, building = 12, 52, 0x100000, 80
    at = 4
    (count,) = struct.unpack_from("<I", original, at)
    at += 4 + count * intersection
    (streets,) = struct.unpack_from("<I", original, at)
    at += 4 + streets * street + tiles
    (buildings,) = struct.unpack_from("<I", original, at)
    assert len(original) == at + 4 + buildings * building
    body = original[at + 4:at + 4 + buildings * building]
    return buildings, original[:at] + struct.pack("<I", keep) + body[:keep * building]


def write_game_server_mods(folder, game_folder=None, world=False, registry=False):
    """The folder overrosa/mods of a game server: the same two mods as the host program offers (one optional, one required).
    With "registry" a third mod brings a new sound and a new picture, and host.ini sends them to each client as a welcome
    (slice S2)."""
    mods = folder / "overrosa/mods"
    for mod_id, name, required, files in (
            ("smoke.look", "Smoke Look", 0, {"texture/desert01.png": png_file(64, 64, (200, 160, 90)), "sound/shot.wav": wav_file()}),
            ("smoke.must", "Smoke Must", 1, {"texture/smoke_extra.png": png_file(32, 32, (40, 90, 200))})):
        for path, data in files.items():
            target = mods / mod_id / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        (mods / mod_id / "mod.ini").write_text(f"id={mod_id}\nname={name}\nversion=1.0\nformat=2\nrequired={'true' if required else 'false'}\n", encoding="ascii")
    if world:
        # A map mod: its city has fewer buildings than the city of the game. The server loads it, and a client that
        # takes the offer loads the same file.
        _, city = city_with_buildings((game_folder / "data/city.sbc").read_bytes(), MAP_MOD_BUILDINGS)
        target = mods / "smoke.map/data/city.sbc"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(city)
        (mods / "smoke.map/mod.ini").write_text("id=smoke.map\nname=Smoke Map\nversion=1.0\nformat=2\nrequired=true\n", encoding="ascii")
    if registry:
        files = {"sound/smoke_bell.wav": wav_file(0.5), "texture/smoke_flag.png": png_file(32, 32, (220, 40, 40))}
        for path, data in files.items():
            target = mods / "smoke.reg" / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        # A record of an item type is a world file, so the mod is required (slice S3). The price is a field of the server: the
        # client must not get it. The files load in the order of their names, so the guns get the first item numbers.
        target = mods / "smoke.reg/content/smoke_guns.ini"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text("[smoke_gun]\ntype=item\ntitle=Smoke Gun\nmass=2.5\nsize=0.0625,0.09375,0.625\ngun.bullet=overrosa:ak47_bullet\n"
                          "gun.fire_delay=9\ngun.bullet_speed=10\nammo=25\nprice=777\nfire_effect=smoke_shot\nload_effect=none\n"
                          "texture=smoke_flag\n"
                          "[smoke_gun_mag]\ntype=item\nmass=0.5\nsize=0.0625,0.125,0.25\nammo=25\nfits_in=smoke_gun, overrosa:ak47\n",
                          encoding="ascii")
        # A file of content/ holds sections of more than one type (slice S4): a car, an effect and an item.
        target = mods / "smoke.reg/content/smoke_mixed.ini"
        target.write_text("[smoke_car]\ntype=vehicle\nparent=overrosa:metro\ntitle=Smoke Car\nmass=650\nscale=1,1,1.25\nwheel.radius=0.45\n"
                          "texture=smoke_flag\nprice=555\nshop=overrosa:cars\n"
                          "[smoke_shot]\ntype=effect\nsound=smoke_bell\nsub_effects=overrosa:flash\n"
                          "[smoke_knife]\ntype=item\nmass=0.4\nsize=0.05,0.02,0.2\nprice=15\n"
                          "[smoke_patch]\ntype=patch\npatch=overrosa:ak47\ngun.fire_delay=6\nprice*=2\n"
                          "[smoke_town]\ntype=patch\npatch=overrosa:town\nmass*=2\n"
                          "[smoke_gold]\ntype=item\nparent=overrosa:9mm\ntitle=Smoke Gold\ngun.fire_delay=$gold_delay\n"
                          "[smoke_wedge]\ntype=vehicle\nparent=overrosa:custom\ntitle=Smoke Wedge\nmass=20\nframe=4\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\n"
                          "b0=0,1\nb1=0,2\nb2=0,3\nb3=1,2\nb4=1,3\nb5=2,3\nt0=0,1,2,1,0\nt1=0,1,3,1,0\nt2=0,2,3,1,0\nt3=1,2,3,1,0\n", encoding="ascii")
        (mods / "smoke.reg/mod.ini").write_text("id=smoke.reg\nname=Smoke Registry\nversion=1.0\nformat=2\nrequired=true\n"
                                                "[option.gold_delay]\ntitle=Delay of the gold gun\nkind=int\ndefault=5\nmin=1\nmax=60\n", encoding="ascii")
        # The owner of the server changes the option, and the client must get this value. The second line gives a warning in the log.
        (folder / "overrosa/mod_options.ini").write_text("[smoke.reg]\ngold_delay=21\ngold_dela=3\n", encoding="ascii")
        (folder / "overrosa/host.ini").write_text("welcome_sound=smoke.reg:smoke_bell\nwelcome_message=Welcome to the smoke test\n"
                                                  "welcome_icon=smoke.reg:smoke_flag\nwelcome_scene=1\n", encoding="ascii")
    (folder / "overrosa/motd.txt").write_text("Welcome to the game server of the smoke test.\n", encoding="ascii")


def start_smoke_server(game_folder, gametype=3, with_mods=False, with_world=False, with_registry=False):
    """A dedicated server for the rejoin scenario: a new folder with the data of the game folder and
    a config of public defaults (a new admin password). With "with_mods" the folder overrosa/mods is there, so the
    server offers mods to a client with OverRosa. Returns (process, folder)."""
    import shutil
    import secrets
    folder = ROOT / "build/smoke_server"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    exe = ROOT / "build/hook/opensubrosa_server.exe"
    shutil.copy2(exe, folder / exe.name)
    data = folder / "data"
    data.mkdir()
    shutil.copy2(game_folder / "data/city.sbc", data / "city.sbc")
    for name in ("block", "building", "texture", "weapon"):
        shutil.copytree(game_folder / "data" / name, data / name)
    config = [f"servername={SMOKE_SERVER_NAME}", f"serverpassword={secrets.token_hex(8)}", f"port={SMOKE_PORT}",
              "servermaxbytespersecond=100000", f"gametype={gametype}", "maxnumofplayers=16", "roundtime=7", "setcpuaffinity=0"]
    (folder / "config.txt").write_text("\n".join(config) + "\n", encoding="ascii")
    if with_mods:
        write_game_server_mods(folder, game_folder, with_world, with_registry)
    log = (folder / "server.out").open("w")
    process = subprocess.Popen([str(folder / exe.name)], cwd=folder, stdout=log, stderr=subprocess.STDOUT)
    time.sleep(5)
    if process.poll() is not None:
        raise SystemExit(f"the smoke server stopped at start (see {folder / 'server.out'})")
    return process, folder


def png_file(width, height, color):
    """A small valid PNG of one color."""
    import struct
    import zlib

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xffffffff)

    rows = b"".join(b"\x00" + bytes(color) * width for _ in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def wav_file(seconds=0.1):
    """A small valid WAV of silence (16 bit, mono, 22050 Hz)."""
    import struct
    samples = int(22050 * seconds)
    data = b"\x00\x00" * samples
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, 22050, 44100, 2, 16) +
            b"data" + struct.pack("<I", len(data)) + data)


def start_overrosa_host(policy, with_mods=True, with_urls=False, many=False, tamper=False):
    """overrosa_host.exe with two mods (one optional, one required), a message and an image, on the port that
    the client uses. Without mods the folder is empty and the host only has information. Returns the process."""
    import shutil
    folder = ROOT / "build/smoke_host"
    if folder.exists():
        shutil.rmtree(folder)
    mods = folder / "mods"
    mods.mkdir(parents=True, exist_ok=True)
    offered = (
        ("smoke.look", "Smoke Look", 0, {"texture/desert01.png": png_file(64, 64, (200, 160, 90)), "sound/shot.wav": wav_file()}),
        ("smoke.must", "Smoke Must", 1, {"texture/smoke_extra.png": png_file(32, 32, (40, 90, 200))}))
    if many:
        # The most that the host takes (8): the table of the consent screen shows 6 rows and scrolls. The last one is required.
        offered = tuple((f"many.m{n}", f"Many Mod {n}", int(n == 8), {f"texture/many_{n}.png": png_file(16 + n, 16 + n, (30 * n, 120, 255 - 30 * n))})
                        for n in range(1, 9))
    for mod_id, name, required, files in offered:
        if not with_mods:
            break
        for path, data in files.items():
            target = mods / mod_id / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        text = f"id={mod_id}\nname={name}\nversion=1.0\nformat=2\nrequired={'true' if required else 'false'}\n"
        (mods / mod_id / "mod.ini").write_text(text, encoding="ascii")
        if with_urls and mod_id == "smoke.look":
            (mods / mod_id / "urls.txt").write_text("sound/shot.wav https://untrusted.example/shot.wav\n", encoding="ascii")
        if with_urls and mod_id == "smoke.must":
            # A second website that is not GitHub: the host drops it too.
            (mods / mod_id / "urls.txt").write_text("texture/smoke_extra.png https://other.example/smoke_extra.png\n", encoding="ascii")
    (folder / "icon.png").write_bytes(png_file(64, 64, (180, 40, 60)))
    env = dict(os.environ, OVERROSA_HOST_NAME=SMOKE_SERVER_NAME, OVERROSA_HOST_ICON=str(folder / "icon.png"),
               OVERROSA_HOST_MOTD="Welcome to the smoke test host. Two mods are offered: one optional and one required.",
               OVERROSA_HOST_PLUGINS="Bans:0.1.0,Chat Filter:2.3.1,Shop:1.0.0",
               OVERROSA_HOST_DETAILS="Map:Sunny City,Rules:PvP only", OVERROSA_HOST_PLAYERS="Ann,Bob,Cy,Dee")
    exe = ROOT / "build/hook/overrosa_host.exe"
    log = (folder / "host.out").open("w")
    process = subprocess.Popen([str(exe), str(mods), str(SMOKE_PORT), policy], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT)
    time.sleep(2)
    if process.poll() is not None:
        raise SystemExit(f"overrosa_host stopped at start (see {folder / 'host.out'})")
    if tamper:
        # Same size, other bytes: the hash in the offer no longer fits the file that the host serves.
        target = mods / "smoke.look/texture/desert01.png"
        data = bytearray(target.read_bytes())
        data[-20] ^= 0xff
        target.write_bytes(bytes(data))
    return process


def set_player_name(folder):
    """Give the player a name with an accent, in the letters of the fonts of the game. The scenario checks the name that the server sends back."""
    settings = folder / "Sub Rosa/config.txt"
    settings.parent.mkdir(parents=True, exist_ok=True)
    data = settings.read_bytes() if settings.exists() else b""
    lines = [line for line in data.splitlines() if line.split(b"=", 1)[0] != b"name"]
    settings.write_bytes(b"\r\n".join([*lines, b"name=Jo\xe3o"]) + b"\r\n")


def make_local_mods(folder):
    """Three mods of the player for the Mod Manager scenario: two good ones and one with a scripts folder."""
    import shutil
    mods = folder / "overrosa/mods"
    shutil.rmtree(mods, ignore_errors=True)
    for mod_id, name, path, data in (("smoke.blue", "Smoke Blue", "texture/desert01.png", png_file(32, 32, (40, 90, 200))),
                                     ("smoke.red", "Smoke Red", "texture/smoke_red.png", png_file(32, 32, (200, 40, 40))),
                                     ("smoke.scripted", "Smoke Scripted", "texture/smoke_s.png", png_file(32, 32, (40, 200, 40)))):
        target = mods / mod_id / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        (mods / mod_id / "mod.ini").write_text(f"id={mod_id}\nname={name}\nversion=1.0\nformat=2\n", encoding="ascii")
    scripts = mods / "smoke.scripted/scripts"
    scripts.mkdir(parents=True, exist_ok=True)
    (scripts / "main.lua").write_text("print(1)\n", encoding="ascii")


def gyro_model():
    """A model file (version 2) with about 1300 triangles inside a cube of side 1: a sphere, a ring around it and a spire on top.
    The file has a UV pair for each corner (TEXC) and a smooth normal for each vertex (NORM). Every triangle has its own three
    vertices, so the normals come from the shape, not from the triangles."""
    import math
    import struct

    def sphere(cy, radius, rings, sectors):
        def point(r, s):
            lat, lon = math.pi * r / rings, 2 * math.pi * s / sectors
            return ((radius * math.sin(lat) * math.cos(lon), cy + radius * math.cos(lat), radius * math.sin(lat) * math.sin(lon)),
                    (math.sin(lat) * math.cos(lon), math.cos(lat), math.sin(lat) * math.sin(lon)), (4.0 * s / sectors, 2.0 * r / rings))
        out = []
        for r in range(rings):
            for s in range(sectors):
                a, b, c, d = point(r, s), point(r, s + 1), point(r + 1, s + 1), point(r + 1, s)
                out += [(a, d, b), (b, d, c)]
        return out

    def torus(cy, major, minor, around, tube):
        def point(i, j):
            u, v = 2 * math.pi * i / around, 2 * math.pi * j / tube
            ring = major + minor * math.cos(v)
            return ((ring * math.cos(u), cy + minor * math.sin(v), ring * math.sin(u)),
                    (math.cos(v) * math.cos(u), math.sin(v), math.cos(v) * math.sin(u)), (8.0 * i / around, 1.0 * j / tube))
        out = []
        for i in range(around):
            for j in range(tube):
                a, b, c, d = point(i, j), point(i + 1, j), point(i + 1, j + 1), point(i, j + 1)
                out += [(a, b, d), (b, c, d)]
        return out

    def cone(base, top, radius, sectors):
        slope = radius / (top - base)
        out = []
        for s in range(sectors):
            ends = []
            for k in (s, s + 1):
                angle = 2 * math.pi * k / sectors
                ends.append(((radius * math.cos(angle), base, radius * math.sin(angle)), (math.cos(angle), slope, math.sin(angle)),
                             (4.0 * k / sectors, 0.0)))
            middle = 2 * math.pi * (s + 0.5) / sectors
            out.append((ends[0], ends[1], ((0.0, top, 0.0), (math.cos(middle), slope, math.sin(middle)), (4.0 * (s + 0.5) / sectors, 1.0))))
        return out

    triangles = sphere(0.5, 0.28, 12, 20) + torus(0.5, 0.42, 0.07, 32, 12) + cone(0.78, 1.0, 0.1, 24)
    count = len(triangles)
    vert = tris = texc = norm = b""
    for index, triangle in enumerate(triangles):
        for corner, (position, normal, uv) in enumerate(triangle):
            length = math.sqrt(sum(x * x for x in normal)) or 1.0
            vert += struct.pack("<3f", *position)
            norm += struct.pack("<3f", *(x / length for x in normal))
            texc += struct.pack("<2f", *uv)
        tris += struct.pack("<3I", 3 * index, 3 * index + 1, 3 * index + 2)
    data = b"CSMo" + struct.pack("<I", 2)
    for tag, body in ((b"VERT", vert), (b"TRIS", tris), (b"TEXC", texc), (b"NORM", norm)):
        data += tag + struct.pack("<I", len(body)) + body
    assert len(texc) == count * 24
    return data


def blockparts_parts():
    """The parts of the blockparts scenario: a list of (name, model bytes, picture bytes or None). SR_SMOKE_PARTS names a folder
    of the owner with files <name>.csm, each with an optional <name>.png or <name>.dds: the picture becomes a material of the game with the same
    name, and the part uses it. Without the variable there is one built in part with the brick material."""
    folder = os.environ.get("SR_SMOKE_PARTS")
    if not folder:
        return [("gyro", gyro_model(), None)]
    def picture(path):
        # A compressed picture (.dds) is used in place of a PNG when the folder has both.
        for suffix in (".dds", ".png"):
            if path.with_suffix(suffix).exists():
                return path.with_suffix(suffix).read_bytes()
        return None

    return [(path.stem, path.read_bytes(), picture(path)) for path in sorted(Path(folder).glob("*.csm"))]


def blockparts_scale():
    """The scale of the parts (SR_SMOKE_SCALE, in cells of the block, 0.7 when it is not set) and the place of their corner.
    A model fills a cube of side 1. The part is centred over the middle of the cell when it is small, and starts at the corner
    of the cell when it is larger, because a place cannot be below 0. The scenario in client_smoke_blockparts.inc has the same rule."""
    scale = float(os.environ.get("SR_SMOKE_SCALE", "0.7"))
    corner = max(0.0, 0.5 - 0.5 * scale)
    return scale, corner


def blockparts_materials(parts):
    """The material names of the building: the name of the picture of a part, or the brick material for a part with no picture."""
    names = []
    for name, _, picture in parts:
        material = name if picture is not None else "redbricks"
        if material not in names:
            names.append(material)
    return names


def make_blockparts_mod(folder):
    """A mod of the player for the blockparts scenario: the models of blockparts_parts and the block files of the game with version 3
    and one part for each model. The part of a model with a picture takes the slot of its material in the building."""
    import shutil
    import struct
    mods = folder / "overrosa/mods"
    shutil.rmtree(mods, ignore_errors=True)
    mod = mods / "smoke.blk"
    (mod / "model").mkdir(parents=True)
    (mod / "data/block").mkdir(parents=True)
    parts = blockparts_parts()
    materials = blockparts_materials(parts)
    scale, corner = blockparts_scale()
    chunk = struct.pack("<II", 1, len(parts))
    for name, model, picture in parts:
        (mod / f"model/{name}.csm").write_bytes(model)
        if picture is not None:
            (mod / "data/texture").mkdir(parents=True, exist_ok=True)
            (mod / f"data/texture/{name}.{'dds' if picture[:4] == b'DDS ' else 'png'}").write_bytes(picture)
        key = f"smoke.blk:{name}".encode("ascii")
        slot = materials.index(name if picture is not None else "redbricks")
        chunk += bytes([len(key)]) + key + bytes([slot]) + struct.pack("<3f", corner, 0.1, corner) + bytes([0]) + struct.pack("<f", scale)
    for source in (folder / "data/block").glob("*.sbl"):
        block = bytearray(source.read_bytes())
        if struct.unpack_from("<I", block, 0)[0] != 2:
            continue
        struct.pack_into("<I", block, 0, 3)
        (mod / "data/block" / source.name).write_bytes(bytes(block) + b"MESH" + struct.pack("<I", len(chunk)) + chunk)
    (mod / "mod.ini").write_text("id=smoke.blk\nname=Smoke Block\nversion=1.0\nformat=2\n", encoding="ascii")
    (mods / "active.txt").write_text("smoke.blk\n", encoding="ascii")


def make_blockparts_building(folder):
    """A building for the blockparts scenario: 8 by 8 cells, 2 floors, and one special block in the middle of the ground floor. The block is the inner block of the cell (second word), which the game draws as part of the interior.
    The cells have the layout of version 9, like the garage that comes with the game, which gives the texture names and a cell to copy."""
    import struct
    import sys
    sys.path.insert(0, str(ROOT / "tools/formats"))
    import subrosa_formats
    garage = subrosa_formats.read_sbb((folder / "data/building/parkinggarage.sbb").read_bytes())
    template = next(cell for cell in garage.cells.values() if cell.a == -2147483647)
    size, floors, middle = 8, 2, (0, 4, 4)

    def name(text):
        return text.encode("ascii").ljust(64, b"\0")

    data = struct.pack("<i", 9) + name("blockpart") + struct.pack("<3i", size, size, floors)
    # The materials of the building are the slots of the parts, in order: a picture of a part, or a brick wall so the UV pairs show.
    materials = blockparts_materials(blockparts_parts())
    data += struct.pack("<i", len(materials)) + b"".join(name(text) for text in materials)
    data += struct.pack("<i", 1) + name("rooftop")
    for floor in range(floors):
        for row in range(size + 1):
            for column in range(size + 1):
                if (floor, row, column) == middle:
                    cell = template
                    data += struct.pack("<iI", 0, 0x80000000) + struct.pack("<i", cell.c) + struct.pack("<3i", cell.d, cell.e, cell.f)
                    # The first 8 numbers are for the outside of the cell and the next 8 for the inside: slot k is material k.
                    shorts = [0] * 8 + list(range(len(materials))) + [0] * (8 - len(materials))
                    data += struct.pack("<16h", *shorts) + struct.pack("<2i", cell.g, cell.h)
                else:
                    data += bytes(0x40)
    data += bytes(16 * 6 * 4)
    (folder / "data/building/blockpart.sbb").write_bytes(data)


def clean_overrosa_files(folder):
    """The cache and the remembered choices that a consent scenario made in the game folder."""
    import shutil
    shutil.rmtree(folder / "overrosa/cache", ignore_errors=True)
    shutil.rmtree(folder / "overrosa/mods", ignore_errors=True)
    for name in ("remember.txt", "trusted.txt"):
        try:
            (folder / "overrosa" / name).unlink()
        except OSError:
            pass


def last_error(text):
    errors = [line.strip() for line in text.splitlines() if line.startswith(
        ("SMOKE FAIL ", "SMOKE TIMEOUT ", "exception ", "no C function ", "import "))]
    if not errors:
        return "no error line"
    modules = [line.removeprefix("exception module: ") for line in errors if line.startswith("exception module: ")]
    specific = [line for line in errors if not line.endswith(": incomplete run")]
    last = (specific or errors)[-1]
    return f"{modules[-1]} | {last}" if modules and last.startswith("exception 0x") else last


def run_process(command, scenario, cwd, env, log, timeout, ready_seconds=READY_SECONDS):
    """Require a completion marker and a successful process exit."""
    start = time.monotonic()
    reason = ""
    stage = "startup"
    with log.open("w", encoding="utf-8") as output:
        try:
            process = subprocess.Popen(command, cwd=cwd, env=env, stdout=output, stderr=subprocess.STDOUT)
        except OSError as error:
            return {"scenario": scenario, "ok": False, "error": str(error), "stage": stage,
                    "timeout": False, "seconds": 0, "exit_code": None, "log": str(log)}
        try:
            while True:
                try:
                    process.wait(timeout=0.2)
                    break
                except subprocess.TimeoutExpired:
                    text = log.read_text(encoding="utf-8", errors="replace")
                    elapsed = time.monotonic() - start
                    if elapsed >= ready_seconds and f"SMOKE READY {scenario}\n" not in text:
                        reason = "SR_SMOKE unavailable: no READY marker"
                    elif elapsed >= timeout:
                        reason = f"process timeout after {timeout:g} seconds"
                    if reason:
                        process.kill()
                        process.wait(timeout=10)
                        break
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=10)
    text = log.read_text(encoding="utf-8", errors="replace")
    stages = [line.removeprefix("SMOKE STAGE ") for line in text.splitlines() if line.startswith("SMOKE STAGE ")]
    if stages:
        stage = stages[-1]
    timeouts = [line.removeprefix("SMOKE TIMEOUT ") for line in text.splitlines() if line.startswith("SMOKE TIMEOUT ")]
    if timeouts:
        stage = timeouts[-1]
    failed = "SMOKE FAIL " in text or bool(timeouts)
    complete = f"SMOKE READY {scenario}\n" in text and f"SMOKE PASS {scenario}\n" in text
    ok = process.returncode == 0 and complete and not failed and not reason
    if not ok and not reason:
        reason = last_error(text)
        if reason == "no error line":
            reason = f"exit {process.returncode}; missing completion marker" if not complete else f"exit {process.returncode}"
    return {"scenario": scenario, "ok": ok, "error": reason, "stage": stage,
            "timeout": bool(timeouts) or reason.startswith("process timeout"),
            "seconds": round(time.monotonic() - start, 2), "exit_code": process.returncode, "log": str(log)}


@contextmanager
def preserve_inputs(folder):
    """Restore files that the client can save when an editor closes."""
    paths = {folder / "config.txt", folder / "client.srk", folder / "Sub Rosa/config.txt", folder / "Sub Rosa/client.srk", folder / "user/server.srk", folder / "data/city.sbc"}
    paths.update((folder / "data/building").glob("*.sbb"))
    paths.update(folder.glob("*.srk"))
    paths.update((folder / "user").glob("*.srk"))
    paths.update((folder / "Sub Rosa").rglob("*.srk"))
    before_buildings = set((folder / "data/building").glob("*.sbb"))
    saved = {path: path.read_bytes() if path.exists() else None for path in paths}
    try:
        yield
    finally:
        for path in set((folder / "data/building").glob("*.sbb")) - before_buildings:
            path.unlink()
        for path, data in saved.items():
            if data is None:
                path.unlink(missing_ok=True)
            elif not path.exists() or path.read_bytes() != data:
                path.write_bytes(data)


def read_bitmap(path):
    """Read the uncompressed 24 bit BMP files from the driver."""
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise ValueError("invalid BMP header")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height, planes, bits, compression = struct.unpack_from("<iiHHI", data, 18)
    if not 0 < width <= 8192 or not 0 < abs(height) <= 8192 or planes != 1 or bits != 24 or compression:
        raise ValueError("unsupported BMP format")
    stride = (width * 3 + 3) & ~3
    if offset < 54 or len(data) != offset + stride * abs(height):
        raise ValueError("incomplete BMP pixels")
    rows = [data[offset + y * stride:offset + y * stride + width * 3] for y in range(abs(height))]
    if height > 0:
        rows.reverse()
    return width, abs(height), b"".join(rows)


def image_metrics(path):
    width, height, pixels = read_bitmap(path)
    colors = Counter(pixels[i:i + 3] for i in range(0, len(pixels), 3))
    count = width * height
    mean = [sum(color[channel] * number for color, number in colors.items()) / count for channel in (2, 1, 0)]
    black = colors[b"\0\0\0"] / count
    return {"width": width, "height": height, "black_fraction": black, "distinct_colors": len(colors),
            "mean_rgb": mean, "ok": black < 1 and len(colors) > 1}


def pixel_difference(first, second):
    aw, ah, a = read_bitmap(first)
    bw, bh, b = read_bitmap(second)
    if (aw, ah) != (bw, bh):
        return 100.0
    different = sum(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 3))
    return 100.0 * different / (aw * ah)


def collect_artifacts(directory, result):
    """Validate saved pixels even when the client crashes before completion."""
    shots, errors = [], []
    manifest = directory / "shots.jsonl"
    if manifest.exists():
        for line in manifest.read_text(encoding="utf-8").splitlines():
            try:
                entry = json.loads(line)
                relative = Path(entry["path"])
                path = (directory / relative).resolve()
                if relative.is_absolute() or not path.is_relative_to((directory / "shots").resolve()):
                    raise ValueError("capture path outside shots")
                metrics = image_metrics(path)
                entry.update(metrics)
                if not entry["ok"]:
                    errors.append(f"{entry['name']}: image is all black or one color")
                shots.append(entry)
            except (OSError, ValueError, KeyError, TypeError) as error:
                errors.append(f"invalid capture: {error}")
    if not shots:
        errors.append("no framebuffer captures; executable needs SR_SMOKE_OUTPUT support")
    text = Path(result["log"]).read_text(encoding="utf-8", errors="replace")
    checks = [line.removeprefix("SMOKE ASSERT ") for line in text.splitlines() if line.startswith("SMOKE ASSERT ")]
    result.update(shots=shots, checks=checks, artifact_errors=errors, index=str(directory / "index.md"))
    if errors:
        result["ok"] = False
        result["error"] = "; ".join(filter(None, [result["error"], *errors]))
    write_index(directory, result)


def write_index(directory, result):
    lines = [f"# {result['scenario']}", "", f"Result: {'PASS' if result['ok'] else 'FAIL'}.", "",
             result.get("error", ""), "", "[Process log](run.log). [Menu controls](screens.json).", ""]
    for shot in result.get("shots", []):
        mean = ", ".join(f"{channel:.2f}" for channel in shot["mean_rgb"])
        lines.extend([f"- [{shot['name']}]({shot['path']})", f"  Black: {shot['black_fraction']:.6%}. "
                      f"Colors: {shot['distinct_colors']}. Mean RGB: {mean}."])
    if result.get("checks"):
        lines.extend(["", "Checks:", "", *[f"- {check}" for check in result["checks"]]])
    if result.get("comparison"):
        lines.extend(["", "Comparison warnings:", "", *[f"- {warning}" for warning in result["comparison"]]])
    (directory / "index.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def compare_results(first, second):
    comparisons = []

    def by_name(shots):
        occurrences, indexed = Counter(), {}
        for shot in shots:
            occurrences[shot["name"]] += 1
            indexed[shot["name"], occurrences[shot["name"]]] = shot
        return indexed

    for a, b in zip(first, second):
        a_dir, b_dir = Path(a["index"]).parent, Path(b["index"]).parent
        a_shots, b_shots = by_name(a.get("shots", [])), by_name(b.get("shots", []))
        warnings = []
        for key in sorted(a_shots.keys() | b_shots.keys()):
            name, occurrence = key
            entry = {"scenario": a["scenario"], "name": name, "occurrence": occurrence}
            if key not in a_shots or key not in b_shots:
                entry.update(different_percent=None, warning="missing counterpart")
                warnings.append(f"{name}[{occurrence}]: missing counterpart")
            else:
                first_path, second_path = a_shots[key]["path"], b_shots[key]["path"]
                difference = pixel_difference(a_dir / first_path, b_dir / second_path)
                entry.update(path=first_path, compare_path=second_path, different_percent=difference)
                if difference:
                    warnings.append(f"{name}[{occurrence}]: {difference:.6f}% different pixels")
            comparisons.append(entry)
        a["comparison"] = warnings
        write_index(a_dir, a)
    return comparisons

@contextmanager
def client_lock():
    """Reject concurrent clients started by this executor."""
    import msvcrt
    path = ROOT / "build/client_smoke/.client.lock"
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a+b") as lock:
        lock.write(b"0")
        lock.flush()
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError as error:
            raise RuntimeError("another smoke executor owns the client window") from error
        try:
            yield
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def run_suite(exe, scenarios, output, timeout, points):
    folder = ROOT / "build/client_test"
    output.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    for key in ("SR_SAMPLE", "SR_DENORM"):
        env.pop(key, None)
    env.update(SR_TRACE=os.environ.get("SR_TRACE", "3"), SR_DEBUGIT=os.environ.get("SR_SMOKE_DEBUGIT", "1"), SR_SMOKE_SHOTS=points)
    env["PATH"] = str(ROOT / "build/client_deps") + os.pathsep + env.get("PATH", "")
    driver_present = b"SR_SMOKE" in exe.read_bytes()
    results, stalled = [], Counter()
    for index, scenario in enumerate(scenarios):
        directory = output / scenario
        directory.mkdir(parents=True, exist_ok=True)
        shots = directory / "shots"
        shots.mkdir(exist_ok=True)
        # Remove prior artifacts so a crash cannot reuse a successful capture.
        for path in shots.glob("*.bmp"):
            path.unlink()
        for name in ("shots.jsonl", "screens.json", "index.md"):
            (directory / name).unlink(missing_ok=True)
        env.update(SR_SMOKE=scenario, SR_SMOKE_OUTPUT=str(directory))
        log = directory / "run.log"
        if not driver_present:
            reason = "SR_SMOKE unavailable: executable has no smoke driver"
            log.write_text(reason + "\n", encoding="utf-8")
            result = {"scenario": scenario, "ok": False, "error": reason, "stage": "preflight",
                      "timeout": False, "seconds": 0, "exit_code": None, "log": str(log)}
        else:
            with preserve_inputs(folder):
                if scenario == "play":
                    settings = folder / "Sub Rosa/config.txt"
                    settings.parent.mkdir(parents=True, exist_ok=True)
                    data = settings.read_bytes() if settings.exists() else b""
                    values = {b"voicechat": b"1", b"voiceholdtotalk": b"1", b"voicekey": b"25", b"voicemb": b"0"}
                    lines = [line for line in data.splitlines() if line.split(b"=", 1)[0] not in {*values, b"voiceboost"}]
                    lines.extend(key + b"=" + value for key, value in values.items())
                    settings.write_bytes(b"\r\n".join(lines) + b"\r\n")
                server = None
                if scenario == "rejoinvanilla":
                    # A client that ignores the rings (overrosa=0) is a client without OverRosa for the host of the server.
                    settings = folder / "Sub Rosa/config.txt"
                    settings.parent.mkdir(parents=True, exist_ok=True)
                    data = settings.read_bytes() if settings.exists() else b""
                    lines = [line for line in data.splitlines() if line.split(b"=", 1)[0] != b"overrosa"]
                    lines.append(b"overrosa=0")
                    settings.write_bytes(b"\r\n".join(lines) + b"\r\n")
                    set_player_name(folder)
                    server, _ = start_smoke_server(folder, 3, with_mods=True)
                    env.update(SR_SMOKE_JOIN="127.0.0.1", SR_SMOKE_SERVER_NAME=SMOKE_SERVER_NAME)
                if scenario in ("rejoin", "rejoinbuy", "rejoinworld", "lanscan"):
                    server, _ = start_smoke_server(folder, 4 if scenario == "rejoinworld" else 3)
                    set_player_name(folder)
                    env.update(SR_SMOKE_JOIN="127.0.0.1", SR_SMOKE_SERVER_NAME=SMOKE_SERVER_NAME)
                if scenario in ("consentgame", "mapgame", "modregistry"):
                    clean_overrosa_files(folder)
                    server, _ = start_smoke_server(folder, 3, with_mods=True, with_world=scenario == "mapgame",
                                                   with_registry=scenario == "modregistry")
                    set_player_name(folder)
                    env.update(SR_SMOKE_JOIN="127.0.0.1", SR_SMOKE_SERVER_NAME=SMOKE_SERVER_NAME)
                if scenario in ("consent", "consentrefuse", "consentinfo", "consenturls", "consentmany", "consentbad"):
                    clean_overrosa_files(folder)
                    server = start_overrosa_host("refuse" if scenario == "consentrefuse" else "accept", scenario != "consentinfo", scenario == "consenturls", scenario == "consentmany", scenario == "consentbad")
                    env.update(SR_SMOKE_JOIN="127.0.0.1", SR_SMOKE_SERVER_NAME=SMOKE_SERVER_NAME)
                if scenario == "modmanager":
                    clean_overrosa_files(folder)
                    make_local_mods(folder)
                if scenario == "blockparts":
                    clean_overrosa_files(folder)
                    make_blockparts_mod(folder)
                    make_blockparts_building(folder)
                try:
                    result = run_process([str(exe), "--run"], scenario, folder, env, log, timeout or SCENARIOS[scenario])
                finally:
                    if server is not None and server.poll() is None:
                        server.kill()
                        server.wait(timeout=10)
                    if scenario in ("consent", "consentrefuse", "consentinfo", "consenturls", "consentmany", "consentbad", "consentgame", "mapgame", "modregistry", "modmanager", "blockparts"):
                        clean_overrosa_files(folder)
                if scenario in ("masterip", "playername") and result["ok"]:
                    # The options file must hold the text that the scenario typed.
                    line = b"masterserverip=127.0.0.1:27599" if scenario == "masterip" else b"name=Jo\xe3o \xc9"
                    try:
                        valid = line in (folder / "Sub Rosa/config.txt").read_bytes().splitlines()
                    except OSError:
                        valid = False
                    with log.open("a", encoding="utf-8") as output_log:
                        output_log.write(f"SMOKE ASSERT {scenario}-save {'PASS' if valid else 'FAIL'}\n")
                    if not valid:
                        result.update(ok=False, error=f"{scenario}: the typed text was not saved in config.txt")
                if scenario == "play" and result["ok"] and not env.get("SR_SMOKE_ROUND_ONLY"):
                    try:
                        data = settings.read_bytes()
                        saved = dict(line.split(b"=", 1) for line in data.splitlines() if b"=" in line)
                        expected = {**values, b"voiceboost": b"100"}
                        valid = all(saved.get(key) == value for key, value in expected.items()) and b"\r\r\n" not in data
                    except OSError:
                        valid = False
                    with log.open("a", encoding="utf-8") as output_log:
                        output_log.write(f"SMOKE ASSERT voice-save {'PASS' if valid else 'FAIL'}\n")
                    if not valid:
                        result.update(ok=False, error="voice settings were not saved with CRLF lines")
        collect_artifacts(directory, result)
        results.append(result)
        print(f"{exe.stem}/{scenario}: {'ok' if result['ok'] else 'FAILED'} | {result['error'] or '-'}", flush=True)
        if result["timeout"]:
            stalled[result["stage"]] += 1
            if stalled[result["stage"]] >= 2:
                for remaining in scenarios[index + 1:]:
                    directory = output / remaining
                    directory.mkdir(exist_ok=True)
                    skipped = {"scenario": remaining, "ok": False, "error": "not run: same stage failed twice",
                               "shots": [], "index": str(directory / "index.md")}
                    write_index(directory, skipped)
                    results.append(skipped)
                break
    (output / "summary.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return results


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("scenarios", nargs="*", metavar="scenario")
    parser.add_argument("--timeout", type=float, help="Process limit in seconds for each scenario.")
    parser.add_argument("--output", type=Path, help="Root folder for logs, captures and summary.json.")
    parser.add_argument("--compare", type=Path, help="Run the same scenarios with a second executable.")
    parser.add_argument("--shots", default="*", help="Comma-separated capture names. The default selects all names.")
    args = parser.parse_args(argv)
    scenarios = args.scenarios or list(SCENARIOS)
    if any(name not in SCENARIOS for name in scenarios):
        parser.error("Choose " + ", ".join(SCENARIOS) + ".")
    if args.timeout is not None and (not math.isfinite(args.timeout) or args.timeout <= 0):
        parser.error("The timeout must be positive.")
    if not args.shots or (args.shots != "*" and any(not name or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789-" for c in name)
                                                   for name in args.shots.split(","))):
        parser.error("Capture names must use lowercase letters, digits or hyphens.")
    executables = [args.exe.resolve()] + ([args.compare.resolve()] if args.compare else [])
    for exe in executables:
        if not exe.is_file():
            parser.error(f"File not found: {exe}")
    if len(executables) > 1 and executables[0].stem == executables[1].stem:
        parser.error("Comparison executables need different names.")
    if not (ROOT / "build/client_test/SDL2.dll").is_file():
        parser.error("SDL2.dll not found in build/client_test.")
    root = (args.output or ROOT / "build/client_smoke").resolve()
    try:
        with client_lock():
            suites = [run_suite(exe, scenarios, root / exe.stem, args.timeout, args.shots) for exe in executables]
    except RuntimeError as error:
        parser.error(str(error))
    if len(suites) > 1:
        comparisons = compare_results(*suites)
        (root / "comparison.json").write_text(json.dumps(comparisons, indent=2) + "\n", encoding="utf-8")
        (root / executables[0].stem / "summary.json").write_text(json.dumps(suites[0], indent=2) + "\n", encoding="utf-8")
    print(f"Results: {root}", flush=True)
    return 0 if all(result["ok"] for suite in suites for result in suite) else 1


if __name__ == "__main__":
    raise SystemExit(main())