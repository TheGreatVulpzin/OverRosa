# What SubVulpes must follow

The server of this repository (`opensubrosa_server`) now holds the item table and the kick list in their own arrays and talks a wider protocol to OverRosa clients. SubVulpes has its own copy of the server code and its own plugin API. This file lists what SubVulpes must change to follow. The order is the order of the work. No code of SubVulpes changes here.

Decisions: D1 and D2 of `modular.md` (section 9). The facts are in `modular-audit.md` ("Where the item number travels") and `protocol.md` ("Versions").

## 0. The patches

`python -I tools/export_base_patches.py <folder> --check` writes the changes of OverRosa to the server files of the base as three patches: `tables` (`src/include`, `src/server/data`), `protocol` (`src/net`) and `simulation` (`src/game`), and an `INDEX.txt` with the two commits and the list of files. `--check` applies each patch to a clean checkout of the base, so a patch that does not fit is found here. SubVulpes applies a patch with `git apply --3way` and resolves the conflicts at the lines that it also changed. The host module is not in the patches: SubVulpes vendors it with its pin (`src/overrosa/PIN.txt`). The sections below say what each patch holds and what to check by hand.

## 1. One file for the limits

- Copy `src/common/content_limits.h`. Every table size and every budget of the content is a name in this file. A server owner changes one line.
- `CONTENT_ITEM_TYPES` is the size of the item table (now 1024). The file also holds the offer limits, the sizes of the sound, model and texture tables, the registry ranges and the download settings (`CONTENT_BATCH_FILES`, `CONTENT_DOWNLOAD_THREADS`). `CONTENT_ITEM_TYPES_BASE` (27) is the number of types that the base game sets up.
- The capacities of the original game stay in `src/include/sr_limits.h`. The tools of the reverse engineering check that file against the original image, so it must not change.
- `wire.h` and `asset_registry.h` read the new file. SubVulpes takes both with it.

## 2. The item table moves out of the packet workspace

- The define `SR_OVERROSA_TABLES` turns on the new layout. It is set for the server and for every native client in `CMakeLists.txt`. The verification builds do not set it and keep the original 64 record union.
- Files to take: `src/include/sr_types.h` (`SR_ITEMTYPE_CAPACITY`, `SR_ITEMTYPE_HEAD_SIZE`, the size of `lf_raw`), `src/include/sr_storage.h`, `src/include/sr_storage_types.h`, `src/server/data/game.c` and `game.h`.
- `ItemType sr_data_itemtype[SR_ITEMTYPE_CAPACITY]` is now an array of its own. Each type holds a head of 0x98 bytes and one `fits_in` entry for each type, so the table grows with the square of the size: 0.3 MB at 256, 4.3 MB at 1024, 67 MB at 4096.
- Every user of the item table follows by name. Search for `sr_data_itemtype` and for the old union member. In this repository the users are `net/server.c`, `net/commands.c`, `net/server.h` and the server data files.
- A loop that used the constant 64 as the number of item types must use `SR_ITEMTYPE_CAPACITY`. A type above `CONTENT_ITEM_TYPES_BASE` has no `fits_in` row from the base data: the code that fills the table must fill the new rows, or leave them empty on purpose.

## 3. The packet workspace and the kick list

- In the original layout the kick list (`kickedip`, 41368 words) overlaps the object packet from word 2064 and the item types from offset 0xee60. More than 2064 kicked addresses damage the object packet. More than 15256 damage the item table.
- With `SR_OVERROSA_TABLES` the server keeps `sr_data_kickedip[SR_MAX_KICKEDIP]` and `sr_data_numofkicked` as separate variables. SubVulpes has its own kick list and its own packet workspace. It must check that its own layout has the same overlap, and end it the same way.
- Do not widen the workspace to hide the overlap. Move the array.

## 4. The protocol version 2

- `WIRE_API` was 2 here and is 3 now. The item type is 16 bits wide in the rows of a shop and in event 5 between two peers of version 2 (`WIRE_API_WIDE_ITEMS`). Any other peer gets the original fields.
- Files to take: `src/net/packet.h` and `packet.c` (`PeerApi`, `sr_peer_api`, `sr_wide_items`), `src/net/netpack.c` (`write_item_param`), `src/net/server.c` (`write_shop`, `send_state`), `src/net/client.c`, `src/host/host.c` (`host_peer_api`), `src/server/overrosa_server.c` (`peer_api`).
- The wide format has a number since 2026-12-22 (`docs/changes-for-hosts.md`). Take it before a new client joins: a server with the wide format of the pin 71ee703 sends no number, and the client drops its state packets.
- `host_peer_api` is new in the host API. Old calls keep working. The ring and the answer already carry the version, so an older host or client keeps talking version 1.
- A vanilla client gets a type above `CONTENT_ITEM_TYPES_BASE` as type 0 until the stand-in of S7. SubVulpes must not send a new type to a client that did not accept the mod.
- The table of humans is wide in the native build (`CONTENT_HUMANS`, 1023). The same version 2 covers it: the server scores all humans for a wide peer (`net_humans` in `netpack.c`) and sets `sr_human_limit` (`update_entity_limits` in `server.c`). A human above `SR_HUMAN_NARROW` exists only while every peer is wide, and `handle_join` ignores a narrow peer while one exists. Files to take: `src/common/content_limits.h`, `src/include/sr_types.h` (`SR_HUMAN_CAPACITY`), `src/game/human_body.c`, `src/game/humans.h`, `src/game/asset_ids.c` and `.h` (`human_model_id`, `human_texture_id`), the loops of `src/game` and `src/client` that used 512, `unpack_objects.c` and `events.c` (the checks of a human id from the server), `models.c` (`createhumanmodel`), and the arrays of `src/client/data` and `src/server/data`.
- Items (4095) and objects (2048) are wide in the same way, with 12 bit indexes in version 2 (docs/protocol.md). To take: `SR_ITEM_CAPACITY`, `SR_OBJECT_CAPACITY` and `SR_ITEM_KEY_BITS` in `sr_types.h`, the `Connection.obj_priority` array, `wire_index_bits` in `net/packet.h`, `net_objects`, `pick_items` and the event writers in `netpack.c`, the readers in `net/client.c` and `client/setup/unpack_objects.c`, `read_voice`, `send_voice`, `update_entity_limits` in `server.c`, and the checks of the indexes in `client/setup/events.c`.
- The UDP packets of a vanilla client do not change. A test must prove it: the smoke scenario `rejoinvanilla` and the unit tests `test_host_proto` and `test_join_flow` are the model.

## 5. The plugin API (D1)

- The existing calls of the plugin API get wider number limits when OverRosa is on. When OverRosa is off, a call over the old limit returns the same error as today.
- Search the plugin API for every call that takes an item type, an item number or a table index. Each one has a limit from the original game (64 items, 8 bit shop types, 9 bit event types). Change each limit to the name in `content_limits.h`, and keep the old limit when OverRosa is off.
- A new table `SvOverRosa` holds only what is new: register an item, a model, a sound of a mod. Do not put an old call in it.
- A call that uses OverRosa without a mod returns `SV_UNAVAILABLE` when OverRosa is off (`modular.md`, section 7).

## 6. Tests to run after the change

- The unit tests of this repository: `test_host_proto`, `test_join_flow`, `test_registry`, `test_assets`, `test_media_check`, `check_types`.
- The smoke scenarios with the guard build: `modregistry` (it asserts the wide mode), `rejoinvanilla`, `rejoinbuy`, `rejoin`, `consentgame`. No guard may fire.
- A test with an item type above 255 does not exist yet. It comes with S3 (new items). Add it to SubVulpes when S3 lands here.

## 7. The tables and the download

- The sound buffers, the model slots and the textures are arrays that take their size from `content_limits.h` (`CONTENT_SOUND_TABLE`, `CONTENT_MODEL_TABLE`, `CONTENT_TEXTURE_END`). The macros `SR_SOUND_BUFFERS`, `SR_MODEL_SLOTS`, `SR_GL_TEXTURES` and `SR_TEXTURE_SLOTS` in `sr_types.h` carry them. Take the users in `audio.c`, `render.c`, `wav.c`, `sound_create.c` and `main.c` of the client.
- The host serves `POST /overrosa/v1/assets` and keeps connections open, and the client downloads with threads (`protocol.md`, "Connections"). SubVulpes takes `host.c`, `host_net.c`, `host_head.c`, `fetch.c`, `join_flow.c` and `fetch_winsock.c` with the new tests.

## 8. The script machine

The server and the client use the same Lua (`docs/modular.md`, section 8, step 3). The machine is `src/script` with `third_party/lua`. The API `sv`, the events, the services and the plugins in C of the server do not change.

1. Copy `src/script/`, `third_party/lua/` and `instrumentation/tests/test_script_vm.c` with the pin. Add `tools/lua_vendor.py` to the CI, or keep the hash of each file.
2. Build `third_party/lua/src/*.c` in place of the Lua 5.4.9 that the build fetches. The patch of `lstrlib.c` in `tools/sdk/fetch_runtimes.py` goes away.
3. In `runtime_lua.c`, take away `allocate`, `count_hook`, `guarded`, `open_safe` and the budget of `protected_call`. Use `script_vm_open`, `script_vm_load` and `script_vm_enter`.
4. `lua_getextraspace` belongs to the machine now. Get the plugin with `script_vm_user(script_vm_of(state))`.
5. Push the arguments of an event inside `script_vm_enter`. Today the server pushes them outside `lua_pcall`, so a plugin that filled its memory can end the server.
6. Choose the budgets again. The server counts instructions (200000 for a call), and the machine counts calls and jumps back.
7. The machine does not give `load`, `collectgarbage` and `coroutine.close`. The server gives the first two today in a safe form. Decide if a plugin still needs them.
8. Run `test_script_vm` and the tests of `tests/test_lua_*.py`.

The version of today has a fault that is worth a correction before this change: tables with weak keys can make one collection take 17 seconds, and the limits do not stop it.
