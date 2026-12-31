"""The demo of OverRosa: demo mods, a host with ready profiles, and the zips for a test with other people.

    python -I tools/demo.py host [profile]     start overrosa_host.exe with a profile and wait (Ctrl+C stops it)
    python -I tools/demo.py mods <folder> [profile]   write the mods of a profile into a folder
    python -I tools/demo.py package [--game <folder>] [--host-address <ip:port>]   make the two zips in build/package

Profiles: normal, many, refuse, ignore, urls, tamper (see PROFILES). All the files of the demo mods are made
here by code. Nothing of the game is copied into a mod. A mod that replaces a texture or a sound of the game
uses the name of its slot and a generated picture or tone.
"""
import math
import os
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOST_EXE = ROOT / "build/hook/overrosa_host.exe"
CLIENT_EXE = ROOT / "build/hook/overrosa_client_native.exe"
DEMO_PORT = 27584
DEMO_NAME = "OverRosa Demo"

# ---- the files ----


def png_file(width, height, pixel):
    """A PNG (8 bit RGB). pixel(x, y) gives the color of a point."""
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xffffffff)

    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(pixel(x, y))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def checker(width, height, size, one, two):
    return png_file(width, height, lambda x, y: one if ((x // size) + (y // size)) % 2 == 0 else two)


def stripes(width, height, size, one, two):
    return png_file(width, height, lambda x, y: one if ((x + y) // size) % 2 == 0 else two)


def solid(width, height, color):
    return png_file(width, height, lambda x, y: color)


def wav_file(seconds, hertz=0.0):
    """A mono WAV (16 bit, 22050 Hz): silence, or a tone that fades out."""
    rate = 22050
    count = int(rate * seconds)
    data = b"".join(struct.pack("<h", int(9000 * math.sin(2 * math.pi * hertz * n / rate) * (1 - n / count))) if hertz else b"\x00\x00"
                    for n in range(count))
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) +
            b"data" + struct.pack("<I", len(data)) + data)


# ---- the mods ----
# A mod: (id, name, required, files). The real ones replace a file of the game (with the same size of picture), so the
# change shows in the game.
# The dummy ones add files that no slot uses.


def real_mods():
    return [
        ("demo.core", "Demo Core", 1, {"data/texture/greycarpet.png": checker(256, 256, 16, (70, 70, 90), (95, 95, 120))}),
        ("demo.cash", "Pink Cash", 0, {f"texture/cash_{name}.png": stripes(512, 512, 32, (255, 105, 180), (255, 182, 220))
                                       for name in ("five", "ten", "twenty", "fifty", "hundred")}),
        ("demo.bricks", "Purple Bricks", 0, {"data/texture/redbricks.png": checker(256, 256, 32, (110, 40, 160), (160, 90, 210))}),
        ("demo.beep", "Beep Reload", 0, {"sound/reload01.wav": wav_file(0.4, 880.0)}),
    ]


def own_bricks_mods(one, two):
    """The real mods, but the bricks have their own picture: a file in the cache of the client needs no download, so
    the bricks of the profile normal would never reach the screens that only a download shows."""
    return [(mod_id, name, required, {"data/texture/redbricks.png": checker(256, 256, 32, one, two)})
            if mod_id == "demo.bricks" else (mod_id, name, required, files) for mod_id, name, required, files in real_mods()]


def urls_mods():
    return own_bricks_mods((230, 120, 30), (250, 175, 80))


def tamper_mods():
    return own_bricks_mods((40, 150, 70), (110, 210, 130))


def dummy_mods(count):
    return [(f"dummy.m{n}", f"Dummy Mod {n}", int(n == count), {f"texture/dummy_{n}.png": solid(16 + n, 16 + n, (30 * n % 256, 120, 255 - 30 * n % 256))})
            for n in range(1, count + 1)]


# The profile: the mods, the policy of the host, and the extras.
PROFILES = {
    "normal": dict(mods=real_mods, policy="accept", note="4 mods: one required and three that change the game."),
    "many": dict(mods=lambda: dummy_mods(8), policy="accept", note="8 mods: the table of the consent screen has a scroll bar."),
    "refuse": dict(mods=real_mods, policy="refuse", note="the host refuses the client: the screen 'You cannot join this server'."),
    "ignore": dict(mods=real_mods, policy="ignore", note="the host gives no mod: the client joins with the game files."),
    "urls": dict(mods=urls_mods, policy="accept", urls=True, note="a file is on a website that the client does not trust."),
    "tamper": dict(mods=tamper_mods, policy="accept", tamper=True,
                   note="a file changes on the disk after the offer: the host will not serve it, and the client shows Download failed."),
}


def write_mods(folder, mods, urls=False):
    for mod_id, name, required, files in mods:
        for path, data in files.items():
            target = folder / mod_id / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        (folder / mod_id / "mod.ini").write_text(f"id={mod_id}\nname={name}\nversion=1.0\nformat=2\nrequired={'true' if required else 'false'}\n", encoding="ascii")
        if urls and mod_id == "demo.bricks":
            (folder / mod_id / "urls.txt").write_text("data/texture/redbricks.png https://untrusted.example/redbricks.png\n", encoding="ascii")


def host_environment(folder, address_any):
    icon = folder / "icon.png"
    icon.write_bytes(png_file(64, 64, lambda x, y: (200, 60 + 2 * y, 120)))
    env = dict(os.environ, OVERROSA_HOST_NAME=DEMO_NAME, OVERROSA_HOST_ICON=str(icon),
               OVERROSA_HOST_MOTD="Welcome to the OverRosa demo. Pick the mods you want, then Join.",
               OVERROSA_HOST_PLUGINS="Chat Filter:1.0.0,Shop:2.1.0",
               OVERROSA_HOST_DETAILS="Map:Sunny City,Rules:Demo", OVERROSA_HOST_PLAYERS="Ann,Bob,Cy")
    if address_any:
        env["OVERROSA_HOST_ANY"] = "1"
    return env


def run_host(profile_name, any_address=False, host_exe=HOST_EXE, folder=None, port=DEMO_PORT):
    profile = PROFILES[profile_name]
    folder = folder or ROOT / "build/demo" / f"host-{profile_name}"
    if folder.exists():
        shutil.rmtree(folder)
    mods = folder / "mods"
    mods.mkdir(parents=True)
    chosen = profile["mods"]()
    write_mods(mods, chosen, profile.get("urls", False))
    print(f"profile {profile_name}: {profile['note']}")
    process = subprocess.Popen([str(host_exe), str(mods), str(port), profile["policy"]], cwd=folder,
                               env=host_environment(folder, any_address))
    time.sleep(1.5)
    if process.poll() is not None:
        raise SystemExit("overrosa_host stopped at start")
    if profile.get("tamper"):
        # Same size, other bytes: the hash in the offer no longer fits the file.
        target = mods / "demo.bricks/data/texture/redbricks.png"
        data = bytearray(target.read_bytes())
        data[-20] ^= 0xff
        target.write_bytes(bytes(data))
        print("a file of demo.bricks was changed after the start")
    return process


def command_host(arguments):
    name = arguments[0] if arguments else "normal"
    if name not in PROFILES:
        raise SystemExit("profiles: " + ", ".join(PROFILES))
    any_address = "--any" in arguments
    process = run_host(name, any_address)
    print(f"host on port {DEMO_PORT} ({'every address' if any_address else '127.0.0.1 only; add --any for other machines'}). Ctrl+C stops it.")
    try:
        process.wait()
    except KeyboardInterrupt:
        process.terminate()
    return 0


def command_mods(arguments):
    if not arguments:
        raise SystemExit("usage: demo.py mods <folder> [profile]")
    name = arguments[1] if len(arguments) > 1 else "normal"
    write_mods(Path(arguments[0]), PROFILES[name]["mods"](), PROFILES[name].get("urls", False))
    return 0


# ---- the zips ----

DLLS = ("SDL2.dll", "OpenAL32.dll", "wrap_oal.dll", "libspeex.dll", "libspeexdsp.dll")
DIRS = ("data", "shader", "sound", "texture")
DATA_EXTENSIONS = {".png", ".sbl", ".sbb", ".sbc", ".csm", ".wav", ".ogg", ".glvs", ".glfs", ".sfk"}


def find_game_folder(given):
    for candidate in ([Path(given)] if given else []) + [ROOT / "original/client", ROOT.parent / "SubVulpes/original/vanilla/0.24b/Sub Rosa 0.24b"]:
        if (candidate / "data/city.sbc").exists():
            return candidate
    raise SystemExit("no game folder: give --game <folder with data, shader, sound, texture>")


def write_text_crlf(path, text):
    """A text file with Windows line ends, whatever the system is."""
    with open(path, "w", newline="\r\n", encoding="ascii") as handle:
        handle.write(text)


def command_package(arguments):
    game = find_game_folder(arguments[arguments.index("--game") + 1] if "--game" in arguments else None)
    address = arguments[arguments.index("--host-address") + 1] if "--host-address" in arguments else None
    if not CLIENT_EXE.exists():
        raise SystemExit(f"build the client first: {CLIENT_EXE}")
    out = ROOT / "build/package"
    stamp = time.strftime("%Y%m%d")
    client_dir = out / f"OverRosa-demo-client-{stamp}"
    host_dir = out / f"OverRosa-demo-host-{stamp}"
    for folder in (client_dir, host_dir):
        if folder.exists():
            shutil.rmtree(folder)
        folder.mkdir(parents=True)
    # The client: the program, the DLL files, and the data of the game (no settings, no accounts).
    shutil.copy2(CLIENT_EXE, client_dir / "overrosa_client.exe")
    for dll in DLLS:
        shutil.copy2(game / dll, client_dir / dll)
    for name in DIRS:
        for item in (game / name).rglob("*"):
            if item.is_file() and item.suffix.lower() in DATA_EXTENSIONS and item.name.lower() != "config.txt":
                target = client_dir / item.relative_to(game)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(item, target)
    write_text_crlf(client_dir / "READ-ME.txt",
        "OverRosa demo client\n\n"
        "1. Extract the whole zip into a new folder.\n"
        "2. Open overrosa_client.exe.\n"
        "3. Click Join. Wait a few seconds: the server OverRosa Demo appears in the list.\n"
        "   The host and you must be on the same network (for example the same Radmin network).\n"
        "4. Click the server.\n\n"
        + ("If the list stays empty, click Direct IP, type this address and press Enter:\n"
           f"   {address}\n\n" if address else
           "If the list stays empty, click Direct IP, type the Radmin address of the host, a colon and 27584, and press Enter.\n\n")
        + "The server shows a screen with the mods it offers. Pick, press Join, wait for the download.\n"
        "Try also: Cancel, Remember my choice, leave and join again, and the Mod Manager (main menu).\n"
        "Tell me what looks wrong. A print of the screen helps.\n")
    # The host: the program, the mods of each profile, and one .bat for each profile.
    shutil.copy2(HOST_EXE, host_dir / "overrosa_host.exe")
    # The profile tamper changes a file after the start, so it needs this script and has no .bat.
    shipped = [name for name in PROFILES if not PROFILES[name].get("tamper")]
    for name in shipped:
        write_mods(host_dir / "profiles" / name / "mods", PROFILES[name]["mods"](), PROFILES[name].get("urls", False))
        write_text_crlf(host_dir / f"host_{name}.bat",
            "@echo off\n"
            "cd /d \"%~dp0\"\n"
            f"rem {PROFILES[name]['note']}\n"
            "set OVERROSA_HOST_ANY=1\n"
            f"set OVERROSA_HOST_NAME={DEMO_NAME}\n"
            "set OVERROSA_HOST_MOTD=Welcome to the OverRosa demo. Pick the mods you want, then Join.\n"
            "set OVERROSA_HOST_PLUGINS=Chat Filter:1.0.0,Shop:2.1.0\n"
            "set OVERROSA_HOST_DETAILS=Map:Sunny City,Rules:Demo\n"
            "set OVERROSA_HOST_PLAYERS=Ann,Bob,Cy\n"
            f".\\overrosa_host.exe profiles\\{name}\\mods {DEMO_PORT} {PROFILES[name]['policy']}\n")
    write_text_crlf(host_dir / "READ-ME.txt",
        "OverRosa demo host\n\n"
        "Run one host_<profile>.bat. Close its window to stop it. Windows may ask to allow the network: allow it.\n"
        f"The port is {DEMO_PORT} for UDP and for TCP. Open it in the router, or use a VPN such as Tailscale or Radmin.\n"
        "The profiles:\n" + "".join(f"  host_{name}.bat  {PROFILES[name]['note']}\n" for name in shipped))
    zips = []
    for folder in (client_dir, host_dir):
        archive = shutil.make_archive(str(folder), "zip", folder.parent, folder.name)
        zips.append(archive)
        print(archive, os.path.getsize(archive) // 1024, "KB")
    return 0


def main():
    commands = {"host": command_host, "mods": command_mods, "package": command_package}
    if len(sys.argv) < 2 or sys.argv[1] not in commands:
        print(__doc__)
        return 2
    return commands[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
