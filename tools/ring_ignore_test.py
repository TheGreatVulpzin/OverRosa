"""Send the OverRosa packet types to a dedicated server and check that it keeps answering queries.

0x40 and 0x41 are the ring and the answer. 0x42, 0x43 and 0x44 are the packets of slice S2: a sound at a place, a
sound to the player and a screen widget. 0x45 to 0x4D are the packets of slice S2b: an effect, a look, a camera, a
tint, a sky, a marker, a tag, a text message and a tag show. A host sends them only to a client, but a server must ignore them too.

Usage: python -I ring_ignore_test.py <server exe> <data folder> <port> <work folder>
The script copies the data folder into the work folder, writes a fresh config and starts the server there.
It never reads or copies the config of any real server."""
import os
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import time

MAGIC = b"7DFP"
KINDS = (0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D)


def query(sock, port, version=24):
    nonce = struct.pack("<I", secrets.randbits(32))
    sock.sendto(MAGIC + bytes([0, version]) + nonce, ("127.0.0.1", port))
    try:
        data, _ = sock.recvfrom(2048)
    except socket.timeout:
        return None
    if data[:4] == MAGIC and data[4] == 1:
        return data
    return None


def main():
    exe, data, port, work = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    if os.path.exists(work):
        raise SystemExit("work folder exists: " + work)
    os.makedirs(work)
    shutil.copy2(exe, work)
    shutil.copytree(data, os.path.join(work, "data"))
    config = ["servername=RingIgnoreTest", "serverpassword=" + secrets.token_hex(8), "port=%d" % port,
              "servermaxbytespersecond=100000", "gametype=3", "maxnumofplayers=16", "roundtime=7",
              "setcpuaffinity=0"]
    with open(os.path.join(work, "config.txt"), "w") as f:
        f.write("\n".join(config) + "\n")
    log = open(os.path.join(work, "server.out"), "w")
    proc = subprocess.Popen([os.path.join(work, os.path.basename(exe))], cwd=work, stdout=log, stderr=subprocess.STDOUT)
    result = 1
    try:
        time.sleep(6)
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.settimeout(2.0)
        first = query(sock, port)
        print("query before:", "reply %d bytes" % len(first) if first else "NO REPLY")
        if not first:
            return 2
        bodies = {"empty": b"", "1 byte": b"\x00", "ring 16": bytes(range(16)), "ring max": bytes(41),
                  "big": bytes(1300), "all ff": b"\xff" * 64,
                  # The exact sizes of the S2 packets after the type byte.
                  "sound at": bytes(22), "sound to": bytes(10), "widget": bytes(54),
                  # The exact sizes of the S2b packets after the type byte.
                  "effect": bytes(32), "look": bytes(7), "camera": bytes(34), "tint": bytes(6), "sky": bytes(10),
                  "marker": bytes(35), "tag": bytes(65), "text": bytes(108), "tag show": bytes(5)}
        for kind in KINDS:
            for name, body in bodies.items():
                sock.sendto(MAGIC + bytes([kind]) + body, ("127.0.0.1", port))
        # a burst, to look for a slow leak or a crash
        for _ in range(200):
            for kind in KINDS:
                sock.sendto(MAGIC + bytes([kind]) + secrets.token_bytes(secrets.randbelow(128)), ("127.0.0.1", port))
        time.sleep(1.5)
        after = query(sock, port)
        print("query after:", "reply %d bytes" % len(after) if after else "NO REPLY")
        alive = proc.poll() is None
        print("server process alive:", alive)
        same = bool(after) and first[5:] [:1] == after[5:][:1]
        print("same reply layout:", same)
        result = 0 if (after and alive) else 1
    finally:
        proc.kill()
        log.close()
    return result


if __name__ == "__main__":
    sys.exit(main())
