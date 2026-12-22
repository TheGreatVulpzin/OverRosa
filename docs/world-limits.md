# The limits of the world

Notes for a later slice. No limit of this file is changed yet. Every number here comes from the code of this repository, except where the text says "estimate".

## What we found

- **A client crash with many buildings.** A map of 1024 small buildings crashed the client in `draw_alpha`. The cause was the list of shadow vertices (`cl_data_sector_shadow_vertices`, 262144 entries): `emit_shadow_face` wrote past its end, over the variables that follow it, and one of them is `cl_data_selected_item`. The list now has the size `CONTENT_SHADOW_VERTICES` and a full list drops the faces that do not fit. The same kind of check is now in `add_windows` (`CONTENT_WINDOW_QUADS`). The method that found it: read the crash address from the benchmark log, name the function with `tools/re/map_address.py`, disassemble the instruction with `dumpbin /disasm`, then look at the neighbors of the variable in the link map.
- **A bigger map does not crash the server, it is refused.** The loaders (`leveleditor_load`, `level_transfer` in `block_mesh.c`, and `map_check.c` for the host) refuse a city file with more than 1024 intersections, 512 streets or 1024 buildings. The server then starts with an empty level (0 buildings), with no crash.
- **Very big buildings are slow, not broken.** With `skyscraper1` (1 MB for each building) the server needs many minutes to make the level at 250 buildings. At 100 it works.
- **Join time, many files.** Two loops that cost the square of the file count are fixed (the check for a path twice in the host, and the list of missing files in the client). The time that remains in the game for each file is not measured by phase yet.

## The limits that we did not touch

| Limit | Value | Where | Note |
| --- | --- | --- | --- |
| Buildings in a map | 1024 | `LevelEditor.buildings`, `level_transfer`, `leveleditor_load`, `map_check.c` | The record `City` holds about 4096 (estimate: stride 0x9dc in a record of 0xa0b99c bytes). |
| Intersections, streets | 1024, 512 | `LevelEditor`, `City`, `map_check.c` | |
| Blocks of the city | 512 | `City.blocks` | |
| Objects of the city (doors, elevators) | 256 | `sr_data_cityobject`, `NUM_CITYOBJECTS` | Part of the simulation and of the network. |
| Sectors to draw | 8192, list of 1024 | `MAX_SECTORS`, `cl_data_sector_list`, `cl_data_sector_entries` | The list holds only the sectors with an interior near the camera. Check it first with a dense map. |
| Blocks of area | 65536 | `sr_data_area_block` | Each building uses several. |
| Bullets, particles, bonds | 16384 each | `sr_data_bullet`, `sr_data_particle`, `sr_data_bond` | Memory only, if the loops use the constant. |
| Players, connections | 256 | `SR_MAX_PLAYER` | The player number is in the game packets. Not audited. |
| Humans, human looks | 512 | `SR_MAX_HUMAN`, `cl_data_texture_human` | The table is not the real limit: see "What really limits a human". |
| Items in the world | 1024 | `SR_MAX_ITEM` | The item key of the packet has 11 bits. |
| Objects, object types | 1024, 128 | `SR_MAX_OBJECT`, `SR_MAX_OBJECTTYPE` | A record of an object type has 0x828c bytes. |
| Events | 65536 | `sr_data_event` | A queue of the network. |

## What really limits a human

The table of 512 humans is the loosest of three limits. The other two are in the code of the original game, and they come first.

| Layer | Limit | Where |
| --- | --- | --- |
| Network | 128 humans are scored and sent | `NUM_NET_HUMANS` in `netpack.c` (objects and city objects have the same 128). Each packet carries the 8 best (`BEST_HUMANS`). |
| Drawing | 256 humans are drawn | `HUMANS` in `frame_list.c`, `ModelList.human[256]`. |
| Table | 512 humans exist | `sr_data_human`, `BondHuman`, `BondHumanClient`, and about 30 loops with the literal 512. |

A human with an index of 128 or more exists on the server but no client gets it. A human with an index of 256 or more is never drawn. So a table of 1023 humans changes nothing that a player sees, unless the network and the drawing change too.

Status: built for the native build (`CONTENT_HUMANS`, 1023). The server scores and sends all humans to a wide peer, the client draws all of them, and a server uses an index of 512 or more only while every peer is wide (`update_entity_limits`). Tests: `test_humans` (the table, its limit and its end) and the check `human-*` of the smoke scenario `assets` (the slots of the model and of the texture). What stays: a player index has 8 bits in the packets, so a server holds at most 256 players, and every human belongs to a player. The extra places are for bodies and for bots that stay after a player leaves. A voice slot carries the human with 8 bits (`server.c`, `send_voice`), so the voice of a human above 255 goes to the wrong human. That is a limit of the original packet.

Facts for a change of this limit:

- The wire already holds 1023. The id of a human has 10 bits in the object packet and in the events, and `Connection.human_priority` has 1024 entries. The value 1023 means "none" in the 10 bit fields (`read_or_none`), so the highest usable id is 1022.
- The client does not check the id of a human in the object packet (`unpack_objects.c`, `read_humans`). A hostile server can write outside `sr_data_human` today. This needs a check on its own.
- A vanilla peer has 512 humans. A server must use an index of 512 or more only when every connected peer talks protocol version 3, and must refuse a vanilla join while such a human exists. The version 3 does not exist yet.
- The drawing needs a model and a texture for each human. Both sit in fixed records (`ModelList.human[256]`, `TextureList.human_textures[512]`), and `asset_ids.c` numbers the next ids after them. The humans above them use `human_model_id` and `human_texture_id`, with the slots above the registries (`CONTENT_MODEL_HUMAN_FIRST`, `CONTENT_TEXTURE_HUMAN_FIRST`).
- The looks table (`cl_data_texture_human`) has one entry for each human texture.

## Status: items and objects (vehicles)

Built for the native build: `CONTENT_ITEMS` 4095 and `CONTENT_OBJECTS` 2048. A wide peer (protocol version 2) gets 12 bits for the index in every field (docs/protocol.md), including the `vehicle_id` of a human, and the voice slot has 10 bits for the human and 12 bits for the item. The network scores every object of the table for such a peer (the original game scores the first 128). The tables, the loops of the game and of the client, the `obj_priority` of each connection, and the key of event 5 in memory (`SR_ITEM_KEY_BITS`) follow `SR_ITEM_CAPACITY` and `SR_OBJECT_CAPACITY`. A server uses an index of 1024 or more only while every peer is wide (`update_entity_limits`). The client now checks every index that a server sends (events 0, 3, 4, 5 and 6, the object packet and the `vehicle_id`), and the type of a new object, and the face and the wheel of event 4. A packet holds at most 255 items: the count has 8 bits and the old list could pass its 256 places. Tests: `test_humans` (the three tables, their limits and their ends), the smoke scenarios with the guard build. Object types: `CONTENT_OBJECT_TYPES` 512 (17 MB), 12 bits in event 3 for a wide peer. A peer of the original game gets a type of 128 or more as type 0, and the client ignores a type outside its table. Nothing makes a type above 13 yet: the base game builds 14 types in code, and a loader of object types from a mod is not written. What stays: the players (256), at most 8 humans and objects in a packet, and 255 items in a packet.

Cost, measured with `bench_entities` (`instrumentation/tests/`, not in CI): the time of `packobjectpacket` for one connection, on the development machine, with the items in a block of 20 by 20 units around the camera (the worst place for the packet). The median of 400 runs, in 3 runs of the program (the machine was busy, so the values move from run to run):

| Load | Peer | Time | Packet |
| --- | --- | --- | --- |
| 100 items, 40 objects | original | 0.08 ms | 473 bytes |
| 1023 items, 1024 objects | original | 0.22 to 0.38 ms | 1111 bytes |
| 1023 items, 1024 objects | wide | 0.45 to 0.81 ms | 1113 bytes |
| 4094 items, 2048 objects | wide | 0.7 to 2.0 ms | 1025 bytes (3225 before the byte budget below) |

Two things follow. The wide peer scores every object (1024 against 128), so the same load costs about twice as much. The full tables cost 1.3 to 2.0 ms for each connection and each tick, so a server with 8 to 12 clients and the tables full would pass the 16.6 ms of a tick. Such a load is not a normal game. The sum of the time is the square root and the power of the score of each item and object, so a cache of the score or of the cells would be the way to lower it. A state packet of 3225 bytes passes the size of an Ethernet frame (about 1400 bytes of data) and the network splits it. So a wide peer has a budget of bytes (`WIDE_PACKET_BYTES`, 1200). The server writes the humans and the objects first, then picks as many items as the room allows (28 bytes for each, at most 80 and at least 8). The scan of the items goes on where the last packet stopped (`item_cursor` of the connection), so every item goes out in a few packets. A wide peer also gets a parked object (nobody drives it, no speed) only 1 packet in 32 when it competes with others, because its score grows slower. The format of the packet does not change. The test `test_entity_wire` checks the limit of items, that every item goes out, and the parked object. The cost of the score of the objects (the power and the root of each one) is not lowered yet.

The audit below is the reading that came before this work.

## Audit: items, objects, object types, players, voice

Read only. No code changed for this section. The sizes of the records come from `sr_types.h`.

| Thing | Table | Record | Width on the wire | What else limits it |
| --- | --- | --- | --- | --- |
| Item in the world | 1024 | 0x1ac | 10 bits: item key of event 5 (`ITEM_KEY_INDEX_MASK`), the item list of the object packet, the parent item of event 5. 16 bits in the HUD inventory and event 6. | 1023 means "none" in `read_or_none` fields, so the last usable index is 1022. A packet sends at most 256 items (`ObjectPacket.items`). About 30 places use `MAX_ITEMS`, `SR_MAX_ITEM` or the literal 1024. |
| Object (vehicle) | 1024 | 0x8230 | 10 bits: the object list of the object packet, events 3 and 4. 8 bits: `vehicle_id` of a human in the object packet (`netpack.c`, `client.c`). | A human can sit only in an object with an index below 255, even now. The network scores 128 objects (`NUM_NET_OBJECTS`) and sends the 8 best of humans and objects together. About 28 places use the literal 1024 or 0x400. |
| Object type | 128 | 0x828c | 8 bits: `attach_type` of event 3 (the type of a new object). | The client takes that number as an index of `sr_data_objecttype[128]` without a check (`event_object` in `events.c`). A server can send 128 to 255 and the client reads and writes outside the table. This needs a check on its own, with no change of limit. |
| City object type | 256 | 0x2418 | n/a | A separate table from the object types. Not audited further. |
| Player | 256 | 0x2408 | 8 bits in about 10 fields: event 7 (the player is the low 8 bits of `param`, the flags are the bits above it), events 8, 14 and 17, `sr_view` and `p` of the state packet, `spectate` of the input packet, the voice slot, the action argument. | `Connection` is about 62 KB, so 1024 players cost about 64 MB for the connections and 9 MB for the players. 43 loops use the literal 256 or 0x100 and 15 places use `SR_MAX_PLAYER` or `SR_MAX_CONNECTION`. The client keeps its own voice in `sr_data_connection[255]`. `maxnumofplayers` is one byte in the information packet, and the server list of the original client reads 8 bits. |
| Voice slot | n/a | n/a | 8 bits for the human and for the item (`send_voice` in `server.c`, `client.c`). | The voice of a human or an item above 255 goes to the wrong one. This is one field in each direction and is wider for a wide peer now (10 bits and 12 bits). |

What follows from it:

1. Items, objects and players all need the same work as the item type of version 2: a wider field for a wide peer, the table moved to a constant, the loops moved to the constant, and a test with a guard build. They share the fields and the tests, so one slice is cheaper than three.
2. Raising a table without the network does nothing a player sees, as for humans. For objects the network limit (128) comes first.
3. Memory is not the problem: 4096 objects cost about 136 MB and 4096 items about 2 MB. The 8 bit `vehicle_id` and the 128 scored objects are the limits to move first.
4. The check of the object type in `event_object` is a defect of today, and it is small. It goes first, with the check of the voice width.

## Why it is not a number to change

The buildings, intersections and streets are arrays inside `LevelEditor` (0x1c6898 bytes) and `City` (0xa0b99c bytes). Both have fixed offsets that a `static_assert` checks. A higher limit needs the same work as the move of the item table:

1. Move each array out of the fixed record, into an array of its own, with its size in `content_limits.h`.
2. Replace each literal 1024 or 512 of a loop with the constant. There are at least 13 places for the buildings alone (`block_mesh.c`, `map_check.c`, `buildings.c`, `level.c`, `collide.c`, `pool_queries.c`).
3. Run the smoke set with the guard build and the big maps again.

The map has a physical limit too. The tiles are a grid of 1024 by 1024, and only x and z from 1 to 510 are in use. With buildings of about 10 by 10 cells, a map holds a little more than 2000. A bigger world needs a bigger grid, and that is another slice.

A map with more than 1024 buildings opens only on a client and a server that both have OverRosa, like any map of a mod. No UDP packet changes.

## How to test a limit

- The generator of test maps: take `data/city.sbc` of the game, keep the intersections, the streets and the tiles, and write a new list of buildings (the format is in `block_mesh.c`, `level_transfer`). The test copies of the original data stay in `build/`, never in a commit.
- Run the benchmark with `--game <folder>` and a small `--sounds 5 --textures 5 --models 5`. Compare the join time and the frame times. Build the client first: `tools\bench\build.bat` only copies the client that already exists.
- On a crash, name the function with the link map and disassemble the instruction. Do not guess the array.

## Order that we suggest

1. Bullets, particles and bonds (small, memory only).
2. The world: buildings, intersections, streets, blocks of the city, sectors and blocks of area, in one slice with its own branch.
3. The network limits (players, items, events, objects) last. Tell the owner before a packet changes.
