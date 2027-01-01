# The host module

The host module is the server side of the OverRosa API. A game server links it (`server-host.md` for the game server of this repository). It holds new players for a short time, finds out if a player has OverRosa, asks the policy of the server what to do, and serves the offer and the files. It has no dependency on the game and no socket of its own: the server passes the packets in and sends the replies out.

Files: `src/host/` (`host.c`, `host_catalog.c`, `host_offer.c`, `host_request.c`) and, shared with the client, `src/common/` (`wire.c`, `offer.c`, `json_read.c`, `sha256.c`, `asset_slots.c`, `mod_manifest.c`, `name_rules.c`). The protocol is in `protocol.md`.

## Ports

| Port | Protocol | Use |
| --- | --- | --- |
| The game port | UDP | The game, the ring and the answer. |
| `http_port` (the game port by default) | TCP | The offer and the files. |

A server that is behind a router opens both. UDP and TCP are separate, so the same number works for both. A host that cannot open TCP offers no mod: the client then plays with the default files.

## How to use it

1. Make a `HostFs`. It has two functions: `list` (the entries of a folder) and `read_file` (a whole file, up to a limit). The server gives the module its disk this way, so a test can give a fake disk.
2. Fill a `HostConfig` (the folder with the mods, the HTTP port, the policy, a source of random bytes) and call `host_create`. The module scans the folder at once. `host_catalog` tells which mods are in and why others were left out (`issues`). Write these issues in the log of the server.
3. For each UDP datagram, call `host_on_packet` **before** the game reads it. When the answer is `HOST_PACKET_HOST`, the game must not see the packet. When `reply.length` is above 0, send `reply.data` to the address of the packet. This is the only way to hold a join: the hold must happen before the game makes the player and the connection.
4. For each HTTP request on the port of the ring, parse the text of the request (method, path, the header `X-OverRosa-Session`, the body) and call `host_http`. Send the status, the type and the body of the reply, then free the body.
5. Call `host_reload` when the mod folder or the image changes. A client that holds an old offer gets 404 for the files and must ask again.
6. Call `host_destroy` at the end.

All calls come from one thread. The module never calls the policy twice for one client. The module waits for the policy and cannot stop it, so the function must answer at once and must not block (no network, no lock that another thread holds). A value that is not one of the four decisions is read as REFUSE.

## The message and the image

`HostConfig.motd` is the message of the day (plain UTF-8, at most 256 characters) and `icon_path` is a PNG (at most 256 KB) for the image of the server. The module checks both at `host_create` and `host_reload`: a message that is too long or not plain text, and a file that is missing or is not a PNG, are left out, and the catalog says why. They go into every offer, also for a client that gets no mod or is refused. The image is served by its hash like a file, to any client with a session. `overrosa_host.exe` takes them from the environment variables `OVERROSA_HOST_MOTD` and `OVERROSA_HOST_ICON`.

## The overrides

The owner of a server can set the final `required` mark of a mod and add download addresses without a change to `mod.ini` or `urls.txt`. `HostConfig.overrides` is an array of `HostModOverride` (`id`, `required`, `urls`, `url_count`) and `override_count` is its length. An override applies to the mod with the same id (case does not matter).

- `required` is 1 (required), 0 (optional) or -1 (keep the value of `mod.ini`).
- Each entry of `urls` is a line of `urls.txt`: the path of a file, a space and the address. The same rules apply (at most 4 addresses for a file, `offer_url_ok` and `offer_url_github`: only GitHub addresses).
- A mod with a world file stays required. An override that makes it optional leaves the mod out, with an issue.
- An override that names no mod, and an address that names no file or breaks the rules, leave an issue in the catalog.
- The module keeps the pointers of `overrides`. The caller keeps the array and its strings alive until `host_destroy`.

## The policy

The server gives a function that runs once for each client, when its answer arrives (a client with OverRosa) or when the rings end with no answer (a vanilla client).

| Decision | Client with OverRosa | Vanilla client |
| --- | --- | --- |
| `HOST_ACCEPT` | Gets the offer with the mods that fit it. Joins the game. | Joins the game. |
| `HOST_IGNORE` | Gets an offer with no mod. Joins the game with the default files. | Joins the game. |
| `HOST_HOLD` | Gets an offer with no mod. Its join does not reach the game (a server can send it to a holding game of its own). | The join does not reach the game. |
| `HOST_REFUSE` | Gets "incompatible" with the reason of the policy. Its join does not reach the game. | The join does not reach the game. |

The function gets the address, the API version, the client version and whether the client can load maps. A value that is not one of the four refuses the client.

## Files of records (slices S3 to S6)

A file `content/<file>.ini` is a world file. It holds sections of the types `item`, `bullet`, `vehicle`, `prop`, `body`, `effect`, `action`, `status`, `shop`, `location`, `spawn_point` and `placement`. These files stay on the server. `host_scan` makes one text from all of them (`src/host/host_records.c`, `src/common/mod_build.c`): it applies the options, the parents and the patches, and gives each record its number. A section that is wrong is left out with an issue, and the rest of the mod stays. The catalog has two texts. `records->server` has all the keys. `records->client` has no key of the server (`traffic`, or the action of an event), and the offer names it by its hash and its size (`records_sha256`). The game of the server makes the same text from the same mods in the order of the catalog. `modular.md` (S14) has the form of the text. The key `shop` is a list of labels: `overrosa:guns`, `overrosa:cars`, `overrosa:clothes` or the label of a building of a map, such as `toy_store`. The key `traffic` of a vehicle is a weight from 0 to 100.

## Type numbers of the records (slices S3 to S5)

`src/host/host_content.c` gives a server the type number of an item, a vehicle or a prop of a mod, so a server that does not use the game code of OverRosa can create one. `host_content_build(catalog)` reads the records of the catalog and builds the item, vehicle and prop catalogs of `src/common`. `host_content_item(content, "<mod id>:<name>")`, `host_content_vehicle(content, key)` and `host_content_prop(content, key)` return the number that the game and the clients use, or -1. The number of a vehicle or a prop goes to `createobject`. `host_content_status(content, key)` returns the number of a status for `host_set_status`, and `host_content_shop(content, key)` the number of a shop for `host_set_shop`. The records are world rules, so the numbers are the same for every client. Build the module again after `host_reload`. The host needs these files of `src/common` in its build: `mod_build.c`, `game_records.c`, `mod_resolve.c`, `mod_package.c`, `mod_options.c`, `mod_lines.c`, `mod_records.c`, `mod_keys.c`, `mod_names.c`, `mod_parts.c`, `mod_types.c`, `prop_records.c`, `prop_catalog.c`, `status_records.c`, `shop_records.c`, `shop_catalog.c`, `status_catalog.c`, `mod_condition.c`, `mod_message.c`, `entity_look.c`, the five `*_records.c` files (item, bullet, vehicle, body and effect), `item_catalog.c` and `vehicle_catalog.c`. Test: `test_host_content`.

## The API of the files

`ASSET_API` is 4. The host finds from the files the API that a mod needs, so `mod.ini` does not say it. API 2 reads a building of version 1010, a city of version 1006 and a block of version 1002 (the chunks of `modular.md`, S5b). API 4 is needed when such a file has records. API 4 reads the records file of the offer. `HostMod.min_api` holds the value. The offer says the highest value of its mods in the field `api`. A client that asks with an older `api` gets an incompatible answer with a reason such as "This server needs OverRosa API 4. Update OverRosa to join." instead of an offer that it cannot read. The request of the client says its own API. Tests: `test_host` (the rule of the catalog) and `test_host_proto` (the gate of the offer).

## Game packets (slice S2)

`host_play_sound` and `host_show_widget` make a game packet for one client (`protocol.md`). The caller sends the bytes to the address of the client on the game socket. A sound or an icon is named by a key `<mod id>:<name>`, for example `radio:alarm` for the file `sound/alarm.wav` of the mod `radio`. The module gives the key the number that the client gives to the same file.

A call returns 0, and the server sends nothing, when the client did not set the game packet flag in its answer (a vanilla client or an older OverRosa), when the policy did not accept it, when its offer is from an older catalog (after a reload it must join again), when the mods of its offer have no such key, when a value is outside the limits, or when the client already got its budget of the second (20 sounds and 8 widgets). A client that did not take an optional mod has no file for the number and ignores the packet.

`host_show_effect`, `host_set_camera`, `host_set_world`, `host_set_marker`, `host_set_status`, `host_set_shop`, `host_set_tag`, `host_show_tags` and `host_set_text` (slice S2b) work the same way for the scene packets 0x45 to 0x4E. A `HostStyle` (font, size, flags, alpha, box alpha) styles a tag or a text message, and NULL means the plain style. A look names its files by key. The color, the kind and the time of each call are checked against the limits of `wire.h`: a number outside a byte is refused, not cut. The effects have a budget of 20, the tags (and the tag show) 240, the text messages 20, and camera, world, marker, status, shop and appearance share a budget of 60 in one second, with a burst of 256 after a quiet time.

The calls take the lock of the module like the other calls. The module builds the registries of a set of offered mods once and keeps them until the catalog or the set changes.

## What the module checks

- **The addresses.** A mod folder may have a file `urls.txt`: one line for each address, with the path of a file of the mod, a space and the address (`texture/desert01.png https://github.com/a/b/tex.png`). The host puts the addresses in the offer, at most 4 for a file, in the order of the lines. A line that names a file that the mod does not have, an address that breaks the rules of `protocol.md`, an address on a host that is not GitHub (`github.com`, `raw.githubusercontent.com`, `release-assets.githubusercontent.com`, `objects.githubusercontent.com`), or a fifth address is left out, and `issues` says why. The host does not check that the address works: the client checks the hash of what it gets.
- **The catalog.** A mod folder has a `mod.ini` with an `id` that is the name of the folder, a `name`, a `version` and `format=2`. It has no `scripts` folder. The name and the version are plain UTF-8. Each file is in a slot, inside the limits, and has the content of its type (a PNG signature, a RIFF and WAVE header, `CSMo`). With `HostConfig.deep_check` set to 1 (the game server sets it), the scan also runs the full rules of the client on each model, sound and picture (`pack.md`). A mod with a world file says `required=true`. A mod that breaks a rule is left out, and `issues` says why. The module never offers a file that it did not hash.
- **The answer to the ring.** The packet must have the exact size, a known API version, and the number and the session of a ring that the module sent to the same address and port. Anything else gets no reaction.
- **The offer request.** The text is at most 16 KB and is read by a strict reader. The module takes the limits and the file kinds of the client, and leaves out each mod that does not fit them. A required mod that does not fit makes the offer "incompatible" with a reason. A client that cannot load maps never gets a world mod.
- **The files.** A file is served only if the mod is in the last offer of that session. The module reads the file again and checks the hash before it sends it, so a file that changed on the disk gets 404.

## Limits of the module

- 1024 peers in the table. An entry stays for 10 minutes, so the table counts the joins of the last 10 minutes, not the players that are online. A server with 128 players has room for all of them.
- Two kinds of limit, for each IP address and for each network block (a /24 for IPv4, a /48 for IPv6). The total limits (128 for an IP, 128 for a block) count every entry. The waiting limits (16 for an IP, 32 for a block) count only the peers whose handshake is not over. A real peer leaves that state in about a second, and a flood stays in it, so a LAN party of 128 players behind one address gets in in small groups, and a flood from one block cannot hold more than 32 places. A peer over a limit gets no ring and no entry, and it sends its join again.
- A server can change the four limits in `HostConfig` (`limit_per_ip`, `limit_per_block`, `limit_waiting_per_ip`, `limit_waiting_per_block`). 0 is the default, and a value stays between 1 and the size of the table. Keep the waiting limits small.
- When the table is full, one peer of the block with the most peers goes: a peer whose handshake is over first, then the oldest. A flood from a few blocks drops its own peers, not the peers of other blocks. The count of each block uses a hash with a secret key, so a peer cannot choose a block that shares a bucket with another.
- A flood from about 1000 different blocks or more (spoofed source addresses, one packet for each block) can still push out a real peer, because each block then holds one peer and the oldest goes. A real peer sends its join again every 100 ms, so it comes back at the next try. Only the join of that peer is delayed: the flood does not reach the game.
- A peer that sends nothing for 10 minutes starts again.
- 5 rings for each peer. A ring is 21 bytes and a join is 46, so a faked address cannot use the host to hit a third machine with a bigger packet.
- The session token and the ring number come from the random source that the server gives. It must be the secure source of the system, never the random function of the game.

## The service program

`overrosa_host.exe` (`src/host/host_service.c`) is the proof that the module works over real sockets. It serves a folder of mods on one port (UDP for the handshake, TCP for HTTP) and writes what it does to the console.

    overrosa_host <mod folder> [port] [accept|ignore|hold|refuse] [seconds]

It listens on 127.0.0.1 only. Set `OVERROSA_HOST_ANY=1` to listen on every address. It answers one HTTP connection at a time, with a time limit on each call, so it is a tool for tests and for a small host, not a server for many players. A game server links the module and uses its own network code.

`host_probe.exe` (`instrumentation/tests/host_probe.c`) is a test client. It joins, reads the ring, answers, asks for the offer, reads it with the same reader as the client and downloads every file with a hash check. `instrumentation/tests/test_host_service.ps1` starts the service with each policy and runs the probe against it.

## Tests

`instrumentation/tests/test_host.c` (the catalog and the offer writer, every offer goes through `offer_parse`), `test_host_proto.c` (the handshake, the policy, the HTTP calls, the reader of the request, the reader of the HTTP head, and the game packets with the same numbers as the client) and the fuzzers `fuzz_request.c`, `fuzz_head.c`, `fuzz_media.c` (the rules for models, sounds and pictures), `fuzz_wire.c` (the readers of the game packets) and `fuzz_host.c`, which run in `tools/overfuzz.ps1`.

The reader of the HTTP head is `src/host/host_head.c`. It takes the text that a peer sent before the body and gives the method, the path, the session and the length of the body, or the status to send (400, 413). `host_service.c` reads the socket and calls it. A game server that has its own network code can call it too.
