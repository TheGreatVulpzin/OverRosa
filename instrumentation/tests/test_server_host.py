"""Test of the host module inside the real game server (docs/server-host.md).

It starts opensubrosa_server.exe with a folder overrosa/mods and checks, with host_probe.exe and plain
sockets: the offer and the downloads, a new mod that the server finds while it runs, the policy file
host.ini (and a bad one), silent peers that must not delay a client, and the cap of the connections of
one address. The game server needs the game data: the folder build/client_test (as the smoke test).

Usage: python -I instrumentation/tests/test_server_host.py
Run build\\native_build of the targets subvulpes-server and host_probe first.
"""
from pathlib import Path
import socket
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "instrumentation/client"))
import smoke  # noqa: E402

PORT = smoke.SMOKE_PORT
failures = 0


def check(name, ok, detail=""):
    global failures
    print(("PASS " if ok else "FAIL ") + name + (" " + detail if detail and not ok else ""), flush=True)
    if not ok:
        failures += 1


def probe(expect, maps=1):
    result = subprocess.run([str(ROOT / "build/hook/host_probe.exe"), str(PORT), expect, str(maps)],
                            capture_output=True, text=True, timeout=120)
    return result.returncode == 0, result.stdout


def log_text(folder):
    return (folder / "server.out").read_text(encoding="utf-8", errors="replace")


def wait_for(folder, text, seconds):
    """Wait until the log has the text. Return 1 when it came."""
    end = time.time() + seconds
    while time.time() < end:
        if text in log_text(folder):
            return True
        time.sleep(0.5)
    return False


def wait_reloads(folder, count):
    """Wait until the server has read its folder "count" times since it started."""
    end = time.time() + 15
    while time.time() < end:
        if log_text(folder).count("the folder changed") >= count:
            return True
        time.sleep(0.5)
    return False


def add_mod(folder, mod_id, size):
    mod = folder / "overrosa/mods" / mod_id
    (mod / "texture").mkdir(parents=True, exist_ok=True)
    (mod / "texture/desert01.png").write_bytes(smoke.png_file(size, size, (10, 200, 30)))
    (mod / "mod.ini").write_text(f"id={mod_id}\nname={mod_id}\nversion=1.0\nmin_api=1\n", encoding="ascii")


def main():
    process, folder = smoke.start_smoke_server(ROOT / "build/client_test", 3, with_mods=True)
    try:
        # The server writes its log while it starts. Wait for the line of the host before the checks read it.
        wait_for(folder, "the host runs on port", 30)
        text = log_text(folder)
        check("the log says that the host runs", "the host runs on port" in text, text[-400:])
        check("the log counts the 2 mods", "2 mods in overrosa" in text)

        ok, out = probe("ok")
        check("the offer and the downloads work", ok, out[-600:])

        # A new mod while the server runs: the watcher reads the folder again.
        add_mod(folder, "smoke.late", 48)
        check("a new mod is found while the server runs", wait_for(folder, "3 mods now in overrosa", 15))
        ok, out = probe("ok")
        check("the offer after the reload works", ok, out[-600:])

        # The policy file.
        (folder / "overrosa/host.ini").write_text("overrosa = ignore\n", encoding="ascii")
        check("host.ini is read again", wait_reloads(folder, 2))
        ok, out = probe("none")
        check("policy overrosa=ignore: the offer has no mod", ok, out[-600:])

        (folder / "overrosa/host.ini").write_text("overrosa=refuse\nrefusal=Closed for the test\n", encoding="ascii")
        wait_reloads(folder, 3)
        ok, out = probe("incompatible")
        check("policy overrosa=refuse: the client is refused", ok, out[-600:])

        (folder / "overrosa/host.ini").write_text("overrosa=maybe\nstrange=1\nno equal sign\n", encoding="ascii")
        wait_reloads(folder, 4)
        text = log_text(folder)
        check("a bad host.ini is told in the log, and the default stays",
              "overrosa must be accept, ignore or refuse" in text and "unknown key strange" in text and
              "has no" in text)
        ok, out = probe("ok")
        check("a bad host.ini gives the default policy (accept)", ok, out[-600:])

        # Silent peers do not delay a client, and the seventh connection of one address is turned away.
        # The limit for one address comes from host.ini, and the server reads it again while it runs.
        # The limit is 6 and 3 peers are silent, so the client has room for its call and for the call before it:
        # the server frees the slot of a call a moment after it sends the answer, and the client may connect
        # again before that moment.
        (folder / "overrosa/host.ini").write_text("connections_per_ip=6\nconnections=0\n", encoding="ascii")
        wait_reloads(folder, 5)
        text = log_text(folder)
        check("a connections value of 0 is told and the default stays", "connections must be from 1 to" in text)
        silent = []
        for _ in range(3):
            peer = socket.create_connection(("127.0.0.1", PORT), timeout=5)
            silent.append(peer)
        start = time.time()
        ok, out = probe("ok")
        check("a client is served while 3 peers are silent", ok and time.time() - start < 20, out[-600:])
        for _ in range(3):
            time.sleep(0.3)
            silent.append(socket.create_connection(("127.0.0.1", PORT), timeout=5))
        time.sleep(0.3)
        extra = socket.create_connection(("127.0.0.1", PORT), timeout=5)
        extra.settimeout(3)
        try:
            answer = extra.recv(64)
        except OSError:
            answer = b""
        check("the seventh connection of one address gets 503", answer.startswith(b"HTTP/1.1 503"), repr(answer))
        for peer in silent + [extra]:
            peer.close()
        time.sleep(0.5)
        ok, out = probe("ok")
        check("the slots are free again after the peers leave", ok, out[-600:])

        # A crowd: 40 clients at the same time, all from this PC (one address), must all get their files.
        (folder / "overrosa/host.ini").write_text("connections_per_ip=64\n", encoding="ascii")
        wait_reloads(folder, 6)
        # The joins come 0.1 s apart: the table of peers lets 16 joins from one address wait for their handshake.
        crowd = []
        for _ in range(40):
            crowd.append(subprocess.Popen([str(ROOT / "build/hook/host_probe.exe"), str(PORT), "ok", "1"],
                                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
            time.sleep(0.1)
        results = [(p.wait(timeout=120), p.stdout.read()) for p in crowd]
        failed = [out[-300:] for code, out in results if code != 0]
        check("40 clients at the same time all get their files", not failed, " | ".join(failed[:2]))
        check("the server is still running", process.poll() is None)
    finally:
        process.terminate()
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    print(f"{failures} checks failed" if failures else "server host test passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
