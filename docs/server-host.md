# The host inside the game server

The game server (`opensubrosa_server.exe`) runs the host module (`host.md`). A server with a folder `overrosa/mods` offers its mods to every client that has OverRosa. A client without OverRosa joins as before.

## How to turn it on

1. Make the folder `overrosa/mods` in the folder of the server (next to `config.txt`).
2. Put one folder for each mod in it. A mod folder has a `mod.ini`, its files, and a `urls.txt` if its files are also on a website (`host.md`).
3. Start the server. The log (`server.log`) says `OverRosa: the host runs on port <port> (UDP and TCP)`, how many mods it found, and why it left a mod out.
4. Open the game port for UDP and for TCP. The HTTP service of the offer and the files uses the TCP port with the same number.

Without the folder `overrosa/mods` the host is off, the log says so, and the server runs as before.

Optional files in `overrosa/`:

| File | Use |
| --- | --- |
| `motd.txt` | The message of the day on the consent screen (plain text, at most 256 characters). |
| `icon.png` | The image of the server on the consent screen (a PNG, at most 256 KB). |

The module checks both files. A bad file is left out, and the log says why.

## What happens

- **Packets.** `recvpacket` (`src/net/packet.c`) gives each datagram to a filter (`sr_packet_filter`) before the game reads it. The filter calls `host_on_packet`. The module answers the rings and holds the join of a new client until its handshake is over. The game never sees a packet that the host used. When the filter is not set, every packet goes to the game.
- **HTTP.** A thread (`src/server/overrosa_server.c`) listens on the TCP port and serves the offer and the files, one connection at a time with time limits (`src/host/host_net.c`). A lock makes each call of the module exclusive, because the game thread and the HTTP thread both call it.
- **Policy.** The server accepts every client. A client with OverRosa gets the offer. A client without it joins with the default files.
- **A vanilla client** waits for the rings to end before its join reaches the game. It sends the join again every 100 ms, so it joins after a short time.

## Limits

- The HTTP thread answers one connection at a time. A slow client delays the others for at most a few seconds. A server with many players that all join at once is not the use case of this version.
- A file is read from the disk and hashed for each request, with the lock held. A big file holds the game thread for the time of the hash.
- The mod folder is read once, when the server starts. A change needs a restart.
- The policy is fixed. A server cannot refuse or hold a client yet.

## Tests

- `consentgame` (smoke scenario): a game server with `overrosa/mods` and a client with OverRosa. The client gets the consent screen, downloads, joins the game with both mods in use, and the session ends when it leaves.
- `rejoin`: a game server with no `overrosa/mods` (the host is off). The join works as before.
- `rejoinvanilla`: the same server with the host on, and a client with `overrosa=0`. The client joins the game.
- `instrumentation/tests/test_host_service.ps1` runs the host module over real sockets (the service program uses the same code as the server for the disk and for HTTP).
