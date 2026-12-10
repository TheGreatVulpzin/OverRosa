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

Status: built for the native build (`CONTENT_HUMANS`, 1023). The server scores and sends all humans to a wide peer, the client draws all of them, and a server uses an index of 512 or more only while every peer is wide (`update_human_limit`). Tests: `test_humans` (the table, its limit and its end) and the check `human-*` of the smoke scenario `assets` (the slots of the model and of the texture). What stays: a player index has 8 bits in the packets, so a server holds at most 256 players, and every human belongs to a player. The extra places are for bodies and for bots that stay after a player leaves. A voice slot carries the human with 8 bits (`server.c`, `send_voice`), so the voice of a human above 255 goes to the wrong human. That is a limit of the original packet.

Facts for a change of this limit:

- The wire already holds 1023. The id of a human has 10 bits in the object packet and in the events, and `Connection.human_priority` has 1024 entries. The value 1023 means "none" in the 10 bit fields (`read_or_none`), so the highest usable id is 1022.
- The client does not check the id of a human in the object packet (`unpack_objects.c`, `read_humans`). A hostile server can write outside `sr_data_human` today. This needs a check on its own.
- A vanilla peer has 512 humans. A server must use an index of 512 or more only when every connected peer talks protocol version 3, and must refuse a vanilla join while such a human exists. The version 3 does not exist yet.
- The drawing needs a model and a texture for each human. Both sit in fixed records (`ModelList.human[256]`, `TextureList.human_textures[512]`), and `asset_ids.c` numbers the next ids after them. The humans above them use `human_model_id` and `human_texture_id`, with the slots above the registries (`CONTENT_MODEL_HUMAN_FIRST`, `CONTENT_TEXTURE_HUMAN_FIRST`).
- The looks table (`cl_data_texture_human`) has one entry for each human texture.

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
