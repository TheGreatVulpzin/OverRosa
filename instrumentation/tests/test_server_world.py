"""Test of the map files of a mod inside the real game server (docs/server-host.md, "The map").

It starts opensubrosa_server.exe with a mod that brings its own city (data/city.sbc) and checks that the server
loads the file of the mod, that a mod with a broken city is left out and the server keeps the city of the game, and
that a map mod that appears while the server runs is not offered (the server cannot change its map). It needs the
game data in build/client_test, as the smoke test does.

Usage: python -I instrumentation/tests/test_server_world.py
Run build\\native_build of the targets subvulpes-server and host_probe first.
"""
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "instrumentation/client"))
import smoke  # noqa: E402

PORT = smoke.SMOKE_PORT
GAME = ROOT / "build/client_test"
failures = 0

def check(name, ok, detail=""):
    global failures
    print(("PASS " if ok else "FAIL ") + name + (" " + detail if detail and not ok else ""), flush=True)
    if not ok:
        failures += 1


city_with_buildings = smoke.city_with_buildings


def write_mod(folder, mod_id, city):
    mod = folder / "overrosa/mods" / mod_id
    (mod / "data").mkdir(parents=True, exist_ok=True)
    (mod / "data/city.sbc").write_bytes(city)
    (mod / "mod.ini").write_text(f"id={mod_id}\nname={mod_id}\nversion=1.0\nformat=2\nrequired=true\n", encoding="ascii")


def start_server(mods):
    """A new server folder with the data of the game and the given map mods (id -> city bytes). Return (process, folder)."""
    folder = ROOT / "build/world_server"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    exe = ROOT / "build/hook/opensubrosa_server.exe"
    shutil.copy2(exe, folder / exe.name)
    data = folder / "data"
    data.mkdir()
    shutil.copy2(GAME / "data/city.sbc", data / "city.sbc")
    for name in ("block", "building", "texture", "weapon"):
        shutil.copytree(GAME / "data" / name, data / name)
    config = [f"servername=World test", f"serverpassword={secrets.token_hex(8)}", f"port={PORT}",
              "servermaxbytespersecond=100000", "gametype=3", "maxnumofplayers=16", "roundtime=7", "setcpuaffinity=0"]
    (folder / "config.txt").write_text("\n".join(config) + "\n", encoding="ascii")
    (folder / "overrosa/mods").mkdir(parents=True)
    for mod_id, city in mods.items():
        write_mod(folder, mod_id, city)
    log = (folder / "server.out").open("w")
    process = subprocess.Popen([str(folder / exe.name)], cwd=folder, stdout=log, stderr=subprocess.STDOUT)
    # The start takes 5 to 7 seconds on a busy machine: wait for the line of the host, not for a fixed time.
    wait_for(folder, "the host runs on port", 40)
    time.sleep(1)
    if process.poll() is not None:
        raise SystemExit(f"the server stopped at start (see {folder / 'server.out'})")
    return process, folder


def log_text(folder):
    return (folder / "server.out").read_text(encoding="utf-8", errors="replace")


def wait_for(folder, text, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if text in log_text(folder):
            return True
        time.sleep(0.5)
    return False


def probe_mods():
    """Run host_probe and return (ok, number of mods in the offer)."""
    result = subprocess.run([str(ROOT / "build/hook/host_probe.exe"), str(PORT), "ok", "1"], capture_output=True,
                            text=True, timeout=120)
    count = -1
    for line in result.stdout.splitlines():
        if "PROBE offer: status ok," in line:
            count = int(line.split(",")[1].split()[0])
    return result.returncode == 0, count


def stop(process):
    process.terminate()
    try:
        process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def main():
    original = (GAME / "data/city.sbc").read_bytes()
    game_buildings, small = city_with_buildings(original, 3)
    check("the city of the game has more than 3 buildings", game_buildings > 3, str(game_buildings))

    # 1. A mod with its own city: the server loads it.
    process, folder = start_server({"world.small": small})
    try:
        text = log_text(folder)
        check("the log says that the mod brings map files", "world.small brings map files" in text, text[-400:])
        check("the server loads the city of the mod (3 buildings)", "3 buildings." in text, text[-400:])
        ok, mods = probe_mods()
        check("the offer has the map mod and the client takes it", ok and mods == 1)

        # A client without OverRosa gets a map that it does not have: the host refuses it. It sends a join and never
        # answers the ring, as the original client does.
        udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        udp.settimeout(0.1)
        join = b"7DFP" + bytes([2]) + bytes(41)
        end = time.time() + 12
        while time.time() < end and "vanilla client" not in log_text(folder):
            udp.sendto(join, ("127.0.0.1", PORT))
            try:
                udp.recvfrom(256)
            except socket.timeout:
                pass
        udp.close()
        text = log_text(folder)
        check("a client without OverRosa is refused on a map server", "vanilla client 127.0.0.1" in text and "-> refuse" in text, text[-300:])
        check("the log tells why", "cannot play this map" in text)

        # 2. A map mod that appears while the server runs is not offered, and the server asks for a restart.
        _, other = city_with_buildings(original, 5)
        write_mod(folder, "world.second", other)
        check("a new map mod is held back", wait_for(folder, "the map files of the mods changed", 15))
        ok, mods = probe_mods()
        check("the offer still has the old mods only", ok and mods == 1, str(mods))
        check("the server is still running", process.poll() is None)
    finally:
        stop(process)

    # 3. A mod with a broken city is left out. The server keeps the city of the game.
    process, folder = start_server({"world.broken": small[:100]})
    try:
        text = log_text(folder)
        check("a broken city is refused", "world.broken" in text and "refused" in text, text[-500:])
        check("the server keeps the city of the game", f"{game_buildings} buildings." in text, text[-500:])
    finally:
        stop(process)

    print(f"{failures} checks failed" if failures else "server world test passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
