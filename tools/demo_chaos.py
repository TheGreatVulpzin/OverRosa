"""The chaos demo: a real game server with four silly mods. Every file is made here by code.

    python -I tools/demo_chaos.py [--game <folder>] [--exe <server exe>] [--port <n>] [--build-only] [--zip]

It makes the folder build/demo/server-chaos (the game data of the game folder, a config.txt with a new admin
password, and overrosa/mods with the four mods), then starts the server there. Ctrl+C stops it.
With --zip it also writes build/demo/OverRosa-chaos-server.zip (the same folder and a LEIA-ME.txt) and does not start
the server. Each build makes a new admin password, so the zip never holds the password of another run.

The mods:
  chaos.honk   Clown Sounds     shots are boings, a crash is a sad trombone, the phone plays a tune
  chaos.cash   Meme Money       the bills say OOPS, BRRR, LOL, SUS, NO WAY, WOW
  chaos.lava   Disco Lava       the ground is lava and the walls are a party
  chaos.signs  Honest Signs     the gun shop sells FREE HUGS and the car dealer sells NO BRAKES
"""
import colorsys
import math
from pathlib import Path
import secrets
import shutil
import struct
import subprocess
import sys
import time
import zipfile
import zlib

ROOT = Path(__file__).resolve().parent.parent
PORT = 27584
SERVER_NAME = "OverRosa Chaos"

# ---- pictures ----


def png_rows(width, height, row_of):
    """A PNG (8 bit RGB). row_of(y) gives the bytes of a row (3 * width bytes)."""
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xffffffff)

    raw = b"".join(b"\x00" + row_of(y) for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def png_pixels(width, height, pixel):
    return png_rows(width, height, lambda y: b"".join(bytes(pixel(x, y)) for x in range(width)))


def png_tiled(width, height, tile, pixel):
    """A picture that repeats a tile of tile x tile points. It makes a big picture quickly."""
    rows = [b"".join(bytes(pixel(x, y)) for x in range(tile)) * (width // tile) for y in range(tile)]
    return png_rows(width, height, lambda y: rows[y % tile])


def hue(h, s=1.0, v=1.0):
    r, g, b = colorsys.hsv_to_rgb(h % 1.0, s, v)
    return (int(r * 255), int(g * 255), int(b * 255))


# A 5x7 font for the few letters that the signs and the bills use.
FONT = {
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "E": "11111 10000 10000 11110 10000 10000 11111",
    "F": "11111 10000 10000 11110 10000 10000 10000", "G": "01110 10001 10000 10111 10001 10001 01110",
    "H": "10001 10001 10001 11111 10001 10001 10001", "I": "01110 00100 00100 00100 00100 00100 01110",
    "K": "10001 10010 10100 11000 10100 10010 10001", "L": "10000 10000 10000 10000 10000 10000 11111",
    "N": "10001 11001 10101 10011 10001 10001 10001", "O": "01110 10001 10001 10001 10001 10001 01110",
    "P": "11110 10001 10001 11110 10000 10000 10000", "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110", "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110", "W": "10001 10001 10001 10101 10101 11011 10001",
    "Y": "10001 10001 01010 00100 00100 00100 00100", "$": "00100 01111 10100 01110 00101 11110 00100",
    "!": "00100 00100 00100 00100 00100 00000 00100", " ": "00000 00000 00000 00000 00000 00000 00000",
}


def text_points(lines, scale, width, height):
    """The points of some lines of text, centered in a picture. Return a set of (x, y)."""
    points = set()
    line_height = 8 * scale
    top = (height - line_height * len(lines)) // 2
    for row, line in enumerate(lines):
        left = (width - len(line) * 6 * scale) // 2
        for index, letter in enumerate(line):
            for y, bits in enumerate(FONT[letter].split()):
                for x, bit in enumerate(bits):
                    if bit == "1":
                        for dy in range(scale):
                            for dx in range(scale):
                                points.add((left + (index * 6 + x) * scale + dx, top + row * line_height + y * scale + dy))
    return points


def with_text(width, height, background, lines, scale, ink=(20, 20, 20), shadow=(255, 255, 255)):
    points = text_points(lines, scale, width, height)
    offset = max(1, scale // 2)

    def pixel(x, y):
        if (x, y) in points:
            return ink
        if (x - offset, y - offset) in points:
            return shadow
        return background(x, y)
    return png_pixels(width, height, pixel)


def bill(text, scale, base):
    def background(x, y):
        border = min(x, y, 511 - x, 511 - y)
        if border < 14:
            return (30, 90, 30)
        return hue(base + 0.0009 * (x + y) + 0.06 * math.sin(y / 17.0), 0.55, 0.95)
    return with_text(512, 512, background, text, scale)


def lava(x, y):
    # The sines have a period that divides the tile (256), so the tiles join with no seam.
    a = math.sin(2 * math.pi * x / 256) + math.sin(2 * math.pi * y / 128) + math.sin(2 * math.pi * (x + y) / 256)
    b = math.sin(2 * math.pi * (x * 2 - y) / 256)
    heat = (a + b + 4) / 8.0
    return (int(min(255, 120 + 160 * heat)), int(max(0, 255 * heat * heat - 20)), int(40 * heat * heat * heat))


def party(kind, base):
    """A pattern for a wall or a floor of the city."""
    def pixel(x, y):
        if kind == 0:
            return hue(base + (x + y) / 96.0)
        if kind == 1:
            return hue(base + math.sin(x / 9.0) * 0.2 + math.sin(y / 7.0) * 0.2 + (x // 32 + y // 32) * 0.13, 1.0, 1.0)
        if kind == 2:
            return hue(base + math.hypot(x - 128, y - 128) / 60.0, 1.0, 1.0 if (x // 16 + y // 16) % 2 else 0.6)
        return (255, 0, 200) if (x // 24 + y // 24) % 2 == 0 else (0, 255, 80)
    return pixel


# ---- sounds ----

RATE = 22050


def wav_file(seconds, sample):
    """A mono 16 bit WAV. sample(t) gives a value from -1 to 1."""
    count = int(RATE * seconds)
    data = b"".join(struct.pack("<h", int(max(-1.0, min(1.0, sample(n / RATE))) * 20000)) for n in range(count))
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, RATE, RATE * 2, 2, 16) +
            b"data" + struct.pack("<I", len(data)) + data)


def swept(seconds, frequency, envelope, wave=math.sin):
    """A tone whose pitch follows frequency(t). The phase adds up, so a fast change has no click."""
    state = {"phase": 0.0}

    def sample(t):
        state["phase"] += 2 * math.pi * frequency(t) / RATE
        return wave(state["phase"]) * envelope(t)
    return wav_file(seconds, sample)


def saw(phase):
    return sum(math.sin(phase * n) / n for n in range(1, 7)) * 0.6


def square(phase):
    return 1.0 if math.sin(phase) >= 0 else -1.0


def boing(base):
    return swept(0.55, lambda t: base + base * 0.9 * math.exp(-3 * t) * math.sin(2 * math.pi * 9 * t), lambda t: math.exp(-4 * t))


def whistle_down(seconds):
    return swept(seconds, lambda t: 2200 - 1900 * t / seconds, lambda t: min(1.0, t * 40) * (1 - t / seconds))


def squeak():
    return swept(0.12, lambda t: 1500 + 15000 * t, lambda t: math.exp(-14 * t))


def bonk(base):
    return swept(0.25, lambda t: base * math.exp(-5 * t) + 60, lambda t: math.exp(-12 * t))


def tune(notes, step, wave):
    """A list of notes (hertz, or 0 for a rest), each of the same length."""
    def frequency(t):
        return notes[min(int(t / step), len(notes) - 1)] or 1.0

    def envelope(t):
        index = min(int(t / step), len(notes) - 1)
        return 0.0 if notes[index] == 0 else math.exp(-3 * ((t % step) / step)) * 0.9
    return swept(step * len(notes), frequency, envelope, wave)


def trombone():
    notes = [233, 220, 208, 196]
    lengths = [0.32, 0.32, 0.32, 1.0]
    starts = [sum(lengths[:i]) for i in range(4)]
    total = sum(lengths)

    def frequency(t):
        index = max(i for i in range(4) if t >= starts[i])
        wobble = 1 + 0.03 * math.sin(2 * math.pi * 6 * t) if index == 3 else 1.0
        return notes[index] * wobble * (1 - 0.1 * ((t - starts[index]) / lengths[index]) if index == 3 else 1.0)

    def envelope(t):
        index = max(i for i in range(4) if t >= starts[i])
        return min(1.0, (t - starts[index]) * 30) * (1 - 0.7 * (t / total))
    return swept(total, frequency, envelope, saw)


def honk():
    def sample(t):
        return (square(2 * math.pi * 311 * t) + square(2 * math.pi * 370 * t)) * 0.4 * min(1.0, t * 60) * (1 - 0.4 * t)
    return wav_file(0.35, sample)


def ding():
    return wav_file(0.6, lambda t: (math.sin(2 * math.pi * 1318 * t) + 0.5 * math.sin(2 * math.pi * 2637 * t)) * math.exp(-6 * t))


def quack():
    return swept(0.4, lambda t: 420 - 260 * t, lambda t: (0.6 + 0.4 * math.sin(2 * math.pi * 34 * t)) * math.exp(-3 * t), saw)


def sound_files():
    files = {
        "sound/44magnum.wav": whistle_down(0.7),
        "sound/rifle01.wav": boing(260),
        "sound/submachinegun01.wav": swept(0.14, lambda t: 900 + 3500 * t, lambda t: math.exp(-18 * t)),
        "sound/bullethitbody01.wav": squeak(),
        "sound/bullethitbody02.wav": swept(0.15, lambda t: 2600 - 12000 * t, lambda t: math.exp(-12 * t)),
        "sound/bullethitmetal01.wav": bonk(260),
        "sound/bullethitmetal02.wav": bonk(180),
        "sound/carcrash01.wav": trombone(),
        "sound/carcrash02.wav": trombone(),
        "sound/glassbreak01.wav": tune([523, 659, 784, 1046, 784, 659, 523, 0], 0.07, math.sin),
        "sound/gearshift01.wav": ding(),
        "sound/reload01.wav": honk(),
        "sound/tiresqueal.wav": quack(),
        "sound/phonering01.wav": tune([659, 784, 988, 784, 659, 523, 659, 0, 784, 988, 1175, 988, 784, 659, 523, 0] * 2, 0.11, square),
    }
    for number in range(1, 9):
        files[f"sound/ricochet0{number}.wav"] = boing(200 + 45 * number)
    return files


# ---- the mods ----


def chaos_mods():
    cash = {}
    for name, text, scale, base in (("five", ["OOPS"], 14, 0.0), ("ten", ["BRRR"], 14, 0.15), ("twenty", ["LOL"], 18, 0.3),
                                    ("fifty", ["SUS"], 18, 0.5), ("hundred", ["NO", "WAY"], 14, 0.65), ("thousand", ["WOW"], 18, 0.8),
                                    ("dollar", ["$$$"], 18, 0.1)):
        cash[f"texture/cash_{name}.png"] = bill(text, scale, base)

    world = {"texture/desert01.png": png_tiled(2048, 2048, 256, lava)}
    walls = ("redbricks", "greycarpet", "whiteconcrete", "whiteconcretegrid", "uglyfloor0", "woodpanels0", "lightbrick",
             "lightplaster", "lightplaster2", "shingleroof0", "greyroof", "blackroof")
    for index, name in enumerate(walls):
        world[f"data/texture/{name}.png"] = png_pixels(256, 256, party(index % 4, index * 0.083))
    for name in ("brickwork-texture", "shitwood"):
        world[f"data/texture/{name}.png"] = png_pixels(128, 128, party(1, 0.4))

    def sign(lines, scale, one, two):
        return with_text(256, 256, lambda x, y: one if (x // 16 + y // 16) % 2 == 0 else two, lines, scale)

    gun_sign = sign(["FREE", "HUGS"], 8, (255, 140, 190), (255, 200, 225))
    signs = {"data/texture/gunshopsign1.png": gun_sign,
             "data/texture/dealershipsign1.png": sign(["NO", "BRAKES"], 6, (255, 220, 0), (255, 245, 120))}
    return [("chaos.honk", "Clown Sounds", 0, sound_files()), ("chaos.cash", "Meme Money", 0, cash),
            ("chaos.lava", "Disco Lava", 0, world), ("chaos.signs", "Honest Signs", 0, signs)]


def write_mods(folder, mods):
    for mod_id, name, required, files in mods:
        for path, data in files.items():
            target = folder / mod_id / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        (folder / mod_id / "mod.ini").write_text(f"id={mod_id}\nname={name}\nversion=1.0\nformat=2\nrequired={'true' if required else 'false'}\n", encoding="ascii")


# ---- the server ----


def make_server(game, exe, port):
    folder = ROOT / "build/demo/server-chaos"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    shutil.copy2(exe, folder / "opensubrosa_server.exe")
    data = folder / "data"
    data.mkdir()
    shutil.copy2(game / "data/city.sbc", data / "city.sbc")
    for name in ("block", "building", "texture", "weapon"):
        shutil.copytree(game / "data" / name, data / name)
    config = [f"servername={SERVER_NAME}", f"serverpassword={secrets.token_hex(8)}", f"port={port}",
              "servermaxbytespersecond=100000", "gametype=3", "maxnumofplayers=16", "roundtime=7", "setcpuaffinity=0"]
    (folder / "config.txt").write_text("\n".join(config) + "\n", encoding="ascii")
    overrosa = folder / "overrosa"
    write_mods(overrosa / "mods", chaos_mods())
    (overrosa / "motd.txt").write_text("Welcome to the Clown Apocalypse. Keep your honks inside the vehicle.\n", encoding="ascii")
    (overrosa / "icon.png").write_bytes(png_pixels(64, 64, lambda x, y: hue((x + y) / 90.0)))
    (overrosa / "host.ini").write_text("# Chaos server: everybody is welcome.\noverrosa=accept\nvanilla=accept\nconnections_per_ip=64\n", encoding="ascii")
    return folder


README = """OverRosa Chaos server / Servidor OverRosa Chaos

ENGLISH

A game server with four silly mods. Players need the OverRosa client. A player with
the normal game can join too, and sees the normal game.

1. Extract this zip. Keep the files together.
2. Double click opensubrosa_server.exe.
3. Open the port {port} for UDP and for TCP on your router (or use a VPN such as Radmin).
   The players join your address with that port.
4. The admin password of the server is in config.txt (serverpassword). It is new for this
   package. Do not share it. Change the line to use another one.

The mods (folder overrosa/mods):
  chaos.honk   Clown Sounds     shots are boings, a crash is a sad trombone
  chaos.cash   Meme Money       the bills say OOPS, BRRR, LOL, SUS, NO WAY, WOW
  chaos.lava   Disco Lava       the ground is lava and the walls are a party
  chaos.signs  Honest Signs     the gun shop sells FREE HUGS

You can add or remove a mod folder while the server runs. The server reads the folder again
after a few seconds. overrosa/host.ini sets who may join (see docs/server-host.md).
The log is in server.log.

PORTUGUES

Um servidor com quatro mods malucos. Os jogadores precisam do cliente OverRosa. Quem
tem o jogo normal tambem entra, e ve o jogo normal.

1. Extraia este zip. Mantenha os arquivos juntos.
2. De dois cliques em opensubrosa_server.exe.
3. Abra a porta {port} em UDP e em TCP no roteador (ou use uma VPN como o Radmin).
   Os jogadores entram no seu endereco com essa porta.
4. A senha de admin do servidor esta em config.txt (serverpassword). Ela e nova neste
   pacote. Nao compartilhe. Troque a linha para usar outra.

Os mods (pasta overrosa/mods): chaos.honk (sons de palhaco), chaos.cash (notas com
piadas), chaos.lava (chao de lava e paredes de festa), chaos.signs (placas honestas).

Voce pode pôr ou tirar uma pasta de mod com o servidor ligado. O servidor le a pasta
de novo depois de alguns segundos. O log fica em server.log.
"""


def make_zip(folder, port):
    out = ROOT / "build/demo/OverRosa-chaos-server.zip"
    top = "OverRosa-chaos-server"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        text = README.format(port=port).replace("\n", "\r\n")
        archive.writestr(top + "/LEIA-ME.txt", text.encode("cp1252", "replace"))
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                archive.write(path, top + "/" + path.relative_to(folder).as_posix())
    return out


def main(arguments):
    game = ROOT / "build/client_test"
    exe = ROOT / "build/native/opensubrosa_server.exe"
    port = PORT
    build_only = "--build-only" in arguments
    for flag, name in (("--game", "game"), ("--exe", "exe"), ("--port", "port")):
        if flag in arguments:
            value = arguments[arguments.index(flag) + 1]
            if name == "game":
                game = Path(value)
            elif name == "exe":
                exe = Path(value)
            else:
                port = int(value)
    folder = make_server(game, exe, port)
    print(f"server folder: {folder}", flush=True)
    if "--zip" in arguments:
        print(f"zip: {make_zip(folder, port)}", flush=True)
        return 0
    if build_only:
        return 0
    process = subprocess.Popen([str(folder / "opensubrosa_server.exe")], cwd=folder)
    time.sleep(3)
    if process.poll() is not None:
        raise SystemExit("the server stopped at start")
    print(f"the server runs on port {port} (UDP and TCP). Ctrl+C stops it.", flush=True)
    try:
        process.wait()
    except KeyboardInterrupt:
        process.terminate()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
