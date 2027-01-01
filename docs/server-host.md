# The host inside the game server

The game server (`opensubrosa_server.exe`) runs the host module (`host.md`). A server with a folder `overrosa/mods` offers its mods to every client that has OverRosa. A client without OverRosa joins as before.

## How to turn it on

1. Make the folder `overrosa/mods` in the folder of the server (next to `config.txt`).
2. Put one folder for each mod in it. A mod folder has a `mod.ini`, its files, and a `urls.txt` if its files are also on a website (`host.md`).
3. Start the server. The log (`server.log`) says `OverRosa: the host runs on port <port> (UDP and TCP)`, how many mods it found, and why it left a mod out.
4. Open the game port for UDP and for TCP. The HTTP service of the offer and the files uses the TCP port with the same number.

Without the folder `overrosa/mods`, or with only a library in it (`library=true`) and no `overrosa/host.ini`, the host is off, the log says so, and the server runs as before.

Optional files in `overrosa/`:

| File | Use |
| --- | --- |
| `motd.txt` | The message of the day on the consent screen (plain text, at most 256 characters). |
| `icon.png` | The image of the server on the consent screen (a PNG, at most 256 KB). |
| `host.ini` | The policy: what the server does with each client (see "The policy file"). |
| `mod_options.ini` | The values of the owner for the options of the mods (see "The options of the mods"). |

The module checks `motd.txt` and `icon.png`. A bad file is left out, and the log says why.

The server also checks every file of every mod with the rules that the client uses to load it (models, sounds and pictures, `docs/pack.md`). A mod with a file that the client would refuse is left out, and the log says which file and why. Run `overrosa_pack.exe` on the folder first to see every bad file at once.

## The policy file

`overrosa/host.ini` has one `key=value` on each line. A line that starts with `#` or `;` is a comment. Without the file, the server accepts every client.

| Key | Values | Use |
| --- | --- | --- |
| `overrosa` | `accept` (default), `ignore`, `refuse` | What a client with OverRosa gets. `accept`: the offer with the mods. `ignore`: an offer with no mod, and the client joins with the default files. `refuse`: the client sees "incompatible" with the `refusal` text, and its join does not reach the game. |
| `vanilla` | `accept` (default), `refuse` | What a client without OverRosa gets. `refuse`: its join does not reach the game, and it sees only "Connecting...". With `accept` the server keeps the tables of the original game (512 humans, 1024 items, 1024 objects), so such a client can always join. With `refuse` the server uses the wide tables (`docs/world-limits.md`). |
| `refusal` | plain text, at most 128 characters | The reason that a refused client sees. |
| `connections` | 1 to 256 (default 64) | The most HTTP connections at the same time. |
| `connections_per_ip` | 1 to 256 (default 16) | The most HTTP connections from one IP address. |
| `allow_unsafe_limits` | `true`, `false` (default) | `true`: the server takes a mod with `unsafe_limits=true` in its `mod.ini`. Such a mod can throw players out of the city or kill them with one shot. With `false` the mod stays out, and the log says so. |
| `welcome_sound` | a key `<mod id>:<name>` | A new sound of a mod that each client hears 2 seconds after it joins the game. |
| `welcome_message` | printable ASCII, at most 47 characters | A message on the screen of each client for 8 seconds. |
| `welcome_icon` | a key `<mod id>:<name>` | A new picture of a mod as an icon, for 8 seconds. |
| `welcome_scene` | `1` | A demo of the scene packets of slice S2b, once: sparks, a blue tint, an hour of 6, a short shake, two markers, a tag at a place, and (with `welcome_icon`) a look of item 0 and a textured effect. |

The welcome goes once to each client that reads the game packets and got the mod of the key (`protocol.md`). A vanilla client gets nothing.

A line with a wrong value, an unknown key, or no `=` is left out, and the log says so. The default stays for that key.

## The options of the mods

A mod can have options, for example the price of a gun. Its `mod.ini` has a section `[option.<name>]` for each one, with a title, a default and limits. The owner sets the values in `overrosa/mod_options.ini`:

```ini
[demo.guns]
rifle_price=500
```

The section is the id of the mod. The file is outside the folder of the mod, so an update of the mod keeps the values.

- An option with no line has the default of the mod.
- With a wrong value, the option keeps its default. The log says what the mod expects: `demo.guns: option rifle_price: invalid value "9999", expected a whole number from 100 to 5000, using "700"`.
- An option or a mod that is not there gives a warning with the closest name.
- The log shows each option that the owner changed when the server starts.
- A new value counts after a restart of the server.

## The map of a mod

A mod may bring map files: a city (`data/city.sbc`), buildings (`data/building/<name>.sbb`) and blocks (`data/block/<name>.sbl`). Such a mod needs `required=true` in its `mod.ini`. The map decides where things are in the world, so the server and every player must load the same files.

- **The server loads the files of the mods.** Before the game reads its map, the server sets the mods of `overrosa/mods` as the mod layer of the game (`overrosa_server_prepare_world`), in the order of the offer. The city, the buildings and the blocks of a later mod replace the ones of the game and the ones of an earlier mod. The log says `the mod <id> brings map files` and `Level: <n> intersections, <n> streets, <n> buildings.`.
- **A client with OverRosa loads the same files.** It takes them from the offer, in the same order, and puts its own city back when it leaves.
- **A client without OverRosa cannot play such a map.** It would have the city of the game, and the world would not match. The host refuses it, and `vanilla=accept` in `host.ini` does not change that. The same holds for an OverRosa client that cannot load maps. The player sees "Connecting..." (a client without OverRosa cannot be told why).
- **The map does not change while the server runs.** The game loads it once at start. The same holds for the records of the mods and for their options. When one of these changes (a new map mod, a changed file), the watcher keeps the old offer and writes `the map files, the records or the options of the mods changed ... Restart the server to use the new ones`. Other changes (sounds, pictures, models) are read as before.
- **A bad map file leaves its mod out.** The host checks each file with the rules of `src/common/map_check.c` (`pack.md`). A mod with a broken city is not offered and the server keeps the city of the game.

## Changes while the server runs

A thread of the server looks at `overrosa/mods`, `mod_options.ini`, `motd.txt`, `icon.png` and `host.ini` every second. When one of them changed and the state is the same in two looks in a row (so a mod that is still being copied is not read half done), the server reads everything again. The scan of the folder runs with no lock. The game waits only for the swap of the result, which is quick. The log says `the folder changed, <n> mods now`, and why a mod was left out.

A client that asked for an offer before the change gets "not found" for the files, and must ask for a new offer. A client that joins after the change gets the new mods.

## What happens

- **Packets.** `recvpacket` (`src/net/packet.c`) gives each datagram to a filter (`sr_packet_filter`) before the game reads it. The filter calls `host_on_packet`. The module answers the rings and holds the join of a new client until its handshake is over. The game never sees a packet that the host used. When the filter is not set, every packet goes to the game.
- **HTTP.** A thread (`src/server/overrosa_server.c`) listens on the TCP port. Each connection gets its own thread (`src/host/host_net.c`), with time limits. A lock makes each call of the module exclusive, because the game thread and the HTTP threads all call it. The lock is held only for the decision. The thread reads the file from the disk and hashes it after the unlock, so a big file never stops the game.
- **Policy.** The file `host.ini` sets what each client gets (see above).
- **A vanilla client** waits for the rings to end before its join reaches the game. It sends the join again every 100 ms, so it joins after a short time.

## Limits

- The server takes at most 64 HTTP connections at the same time, and at most 16 from one IP address. Another connection gets "503" at once. The client waits 2 seconds and asks again, up to 30 times for one request (`JOIN_BUSY_RETRIES` in `join_flow.h`), so a crowd that joins together goes through in turns. A client from before this change does not ask again: the player sees that the download failed and uses the retry button. The two numbers are set in `host.ini` (`connections`, `connections_per_ip`, from 1 to 256). Players behind one address (a LAN party, a shared line) need `connections_per_ip` as high as the number of players that join at the same time. A client uses one connection at a time.
- The server does not queue connections. It queues the big files instead: the files that the threads hold in memory at the same time have a budget of 256 MB. A thread that would pass the budget waits for the others for up to 8 seconds, and then answers 503 (the client then asks again). A crowd that downloads small files all goes at once. A crowd that downloads big files goes in turns, and the memory stays small.
- A peer that sends nothing holds its connection for at most 5 seconds for the request. A peer that reads the answer slowly holds it for at most 2 minutes. Both hold only their own slot. A client with a very slow line can lose a big download to this limit, and it then asks again.
- The table of peers lets 16 joins wait for their handshake from one address (`limit_waiting_per_ip`, `host.md`). More than 16 players that join in the same second from one address lose some joins, and they try again after a moment.
- A scan of the mod folder reads every file of every mod, and a big folder takes seconds. The game does not wait for it, but the new mods appear only after it ends.
- `vanilla=refuse` drops the join of a client without OverRosa. The client shows "Connecting..." and does not know why.
- The table of peers has the limits of `host.md`. A flood of joins from thousands of spoofed addresses can still push out a real peer.

## Tests

- `consentgame` (smoke scenario): a game server with `overrosa/mods` and a client with OverRosa. The client gets the consent screen, downloads, joins the game with both mods in use, and the session ends when it leaves.
- `modregistry` (smoke scenario): the same server with a third mod that brings a new sound and a new picture, and a welcome in `host.ini`. The client joins, the new files get their numbers, the server plays the sound and shows a message and the icon by game packets, and the numbers are empty again when the client leaves.
- `rejoin`: a game server with no `overrosa/mods` (the host is off). The join works as before.
- `rejoinvanilla`: the same server with the host on, and a client with `overrosa=0`. The client joins the game.
- `instrumentation/tests/test_host_service.ps1` runs the host module over real sockets (the service program uses the same code as the server for the disk, for HTTP and for the pool of connections). It also checks three silent peers (a client is still served) and the cap of 4 connections for one address.
- `instrumentation/tests/test_server_host.py` starts the real game server and checks the offer, a mod added while it runs, the policy file (`ignore`, `refuse`, a bad file), silent peers and the cap of connections. Build `subvulpes-server` and `host_probe` first. The game data comes from `build/client_test`.
- `instrumentation/tests/test_server_world.py` starts the real game server with a map mod. It checks that the server loads the city of the mod, that a client without OverRosa is refused, that a map mod that appears while the server runs is held back, and that a broken city leaves its mod out.
- `mapgame` (smoke scenario): a game server with a map mod (a city with 3 buildings) and a client with OverRosa. The client joins, loads the same city, and puts the city of the game back when it leaves.
- `test_media_check` checks the rules for models, sounds and pictures, and the deep scan of the catalog (54 checks).
- `test_host_proto` checks the two steps of a request (the first reads no file) and the two steps of a reload.
