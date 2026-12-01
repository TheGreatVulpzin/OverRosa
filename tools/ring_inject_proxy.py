"""A UDP proxy between a game client and a game server that adds packets of the types 0x40 and 0x41.

Use it to check that a client and a server ignore the packets of the OverRosa handshake. Run a server
on the upstream port, then run the proxy on the port that the client uses, then start the client.

Usage: python ring_inject_proxy.py <listen port> <upstream port> <stats file> [seconds]

For each join (type 2) from the client, the proxy first sends a valid ring (type 0x40) and some
random packets of types 0x40 and 0x41 to the client, as an OverRosa server would. It also adds
random 0x40 and 0x41 packets in both directions while the game runs. It writes its counters to the
stats file once a second. It handles one client at a time and talks to 127.0.0.1 only."""
import os
import random
import select
import socket
import struct
import sys
import time

MAGIC = b"7DFP"
HOST = "127.0.0.1"


def ring():
    # api 1, flags 1, number (4), session (8), http port (2): the layout of docs/protocol.md
    return MAGIC + b"\x40" + bytes([1, 1]) + os.urandom(12) + struct.pack("<H", 27584)


def noise(kind):
    return MAGIC + bytes([kind]) + os.urandom(random.choice((0, 1, 5, 16, 21, 46, 200, 1200)))


def udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    return s


def main():
    listen_port, upstream_port, stats_path = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
    seconds = float(sys.argv[4]) if len(sys.argv) > 4 else 600.0
    front = udp()
    front.bind((HOST, listen_port))
    back = udp()
    back.bind((HOST, 0))
    client = None
    stats = {"to_client": 0, "to_server": 0, "rings": 0, "joins": 0, "state_packets": 0, "other": 0}
    last = 0.0
    end = time.time() + seconds
    while time.time() < end:
        ready, _, _ = select.select([front, back], [], [], 0.2)
        for sock in ready:
            try:
                data, addr = sock.recvfrom(4096)
            except ConnectionResetError:
                # Windows reports an ICMP error of an earlier send here. It is not a packet.
                stats["resets"] = stats.get("resets", 0) + 1
                continue
            if sock is front:
                client = addr
                kind = data[4] if len(data) > 4 else -1
                if kind == 2:
                    stats["joins"] += 1
                    front.sendto(ring(), client)
                    stats["rings"] += 1
                    for _ in range(3):
                        front.sendto(noise(random.choice((0x40, 0x41))), client)
                        stats["to_client"] += 1
                elif kind == 4 and random.random() < 0.2:
                    back.sendto(noise(random.choice((0x40, 0x41))), (HOST, upstream_port))
                    stats["to_server"] += 1
                back.sendto(data, (HOST, upstream_port))
            elif client is not None:
                kind = data[4] if len(data) > 4 else -1
                if kind == 5:
                    stats["state_packets"] += 1
                else:
                    stats["other"] += 1
                if random.random() < 0.2:
                    front.sendto(noise(random.choice((0x40, 0x41))), client)
                    stats["to_client"] += 1
                front.sendto(data, client)
        if time.time() - last > 1.0:
            last = time.time()
            with open(stats_path, "w") as f:
                f.write(" ".join("%s=%d" % kv for kv in stats.items()) + "\n")


if __name__ == "__main__":
    main()
