# M0: facts from the base client

Status: M0 result, 2026-12-01. The facts come from OpenSubRosa24 at the tag `v0.3.1` (commit `999b24b`), the base of OverRosa. Paths are paths of that repository. "Checked" means that a test or a read of the code gave the fact. Everything else is marked.

## 1. What the client loads from files

| Kind | Where in the code | When | Files | Untrusted input today |
| --- | --- | --- | --- | --- |
| Textures (files) | `setup/client_setup.c` (`load_file_textures`), `setup/main.c` | Once, at start | 14 PNG in `texture/`: `desert01`, `twitter01`, `mic`, `cash_dollar`, `cash_five`, `cash_ten`, `cash_twenty`, `cash_fifty`, `cash_hundred`, `cash_thousand`, `font01`, `dotmatrixfont`, `times`, `mouse01` | Yes: PNG reader (`image/png.c`, `image/load.c`) |
| Textures (materials) | `setup/identifiers.c` (`add_file_materials`), `setup/client_setup.c` | Once, at start | One PNG in `data/texture/` for each material, named by the file (18 files in the original game) | Yes: same reader |
| Sounds | `setup/client_setup.c` (`load_sounds`), `audio/wav.c` | Once, at start | 25 WAV in `sound/` (list in section 3) | Yes: `SDL_LoadWAV_RW` of SDL |
| Models | `setup/client_setup.c` (`make_models`) | Once, at start | None. Every model is built by code. | No file is read |
| Model files | `textures/model_files.c` (`loadmodelcsm`) | Never | `model/*.csm` (the function exists, **no caller**) | Yes, if a caller is added |
| City | `game/block_mesh.c` (`leveleditor_load`), called from `menu/front.c` | Once, at start | `data/city.sbc` | Yes: checked reader |
| Buildings | `game/buildings.c` (`building_load`), called by `createlevel` | At each `createlevel`, so at each new game | `data/building/<name>.sbb`, the names come from the city | Yes: checked reader |
| Blocks | `game/block_mesh.c` (`loadblock`), called by `area_createinteriorblocks` | Once, at start | `data/block/<name>.sbl`, one for each file of the folder | Yes: checked reader |
| Shaders | `render/source.c` | Once, at start | `shader/*.glvs` and `shader/*.glfs` | Yes, and the worst kind: the driver compiles them |
| Settings | `setup/options.c` | At start | `config.txt`, `user/server.srk` | Local files of the player |

Also loaded: the editors read `data/building/*.sbb` and `data/city.sbc` too (`editor/level.c`, `editor/menus.c`). The editors and the debug model viewer are not part of normal play (`SR_DEBUGIT`).

Results for the plan:

1. **The client has no model file today.** Every model, including the guns, is built by code at start. `loadmodelcsm` is dead code with no caller. The original client folder holds one file, `data/weapon/ak47.csm`, that nothing loads. A model slot in OverRosa is therefore new work in the client (a loader at start and a way to put the model into a slot), not a change of an existing path. The plan must say this clearly (see section 5).
2. **Shaders must never be a slot.** They are code. A server must not be able to send one, in any version. The slot table has no shader entry.
3. **Everything is loaded once at start**, except the buildings. A replaced texture, sound or model needs a reload function at run time (milestone M3). The city and the blocks need more (section 4).

## 2. The map

Checked in the code:

- `leveleditor_load` reads `data/city.sbc` once, when the client starts (`menu/front.c`), into the editor record `g_level_editor`: intersections, streets, tiles and the list of building placements.
- `createlevel` (`game/level.c`) builds the world. It runs at each `resetgame` (`game/game_setup.c`), so at each new round. It starts with `os_srand(0)`. It uses `g_level_editor` and it reads each placed building from `data/building/<name>.sbb`.
- The blocks (`.sbl`) come from the file list of `data/block/`. `block_ids` gives each file a group of 4 block numbers by position in the sorted list (`identifiers.c`, `block_mesh.c`), and `area_createinteriorblocks` builds their geometry, once, at start.
- The server runs the same functions on its own files (`server/main_loop.c` calls `leveleditor_load`).

What this means:

1. **The level comes only from the data files.** The first plan said that a seed in the state packet shapes the level. That is wrong. The level has a fixed seed (`os_srand(0)`), and the protocol has no seed field. The client and the server must hold identical files, and **the protocol has no way to detect a difference**. A difference gives a desync with no message. For OverRosa the hash of each map file in the offer is the only check. "Ready" from a client is not a proof (Trust rule 7), so the server cannot know that the files match.
2. **A map swap at join has three levels.**
   - New buildings only (new `.sbb` files with the same names or new names that the city lists): the next `createlevel` reads them. No special reload.
   - A new `city.sbc`: the client must run `leveleditor_load` again, then `createlevel`. This is a small function call, but it must happen before the round starts and with the old level torn down.
   - New or removed block files: the block numbers shift (the list is by position), so every block number after the change moves. The client must run the block setup again (`block_ids` and `area_createinteriorblocks`). This is the large case. Version 0.1 may limit a map mod to **the same set of block names** (it can change the content of a block, not the list), and add the rebuild later.

   **Why the numbering depends on the list.** The numbers are not a feature, they are a shared dictionary. A block number goes on the wire: the events 15 (`updateblock_interior`) and 16 (`updateblock_quad`) carry the block word of a cell that changes during play (`net/events.c`). The client and the server never exchange a table. Each side builds the same numbers from the same folder: the fixed blocks first (edges, slabs, slopes, turns), then 4 numbers for each `.sbl` file in the order of the sorted file list (`game/block_mesh.c`, `block_ids`), then `corner_up` and the generated blocks that follow. Same folder, same numbers. A file added in the middle of the sorted list moves every number after it, **including the fixed ranges that come after the files** (`corner_up`, `turn_end`).

   **A backward compatible numbering.** Keep every number of the base set exactly as today, and give the blocks of mods a **new range after the last base number**, in the order of the offer. The base set is the file names of the original game (a fixed list in the code), numbered as today. Every other `.sbl` file gets its numbers at the end. Then: (1) the original files give the same numbers as the original game, which the gate of the base can check; (2) a vanilla client and a vanilla server never see a mod number; (3) two OverRosa sides get the same mod numbers because the offer fixes their order, and the offer is hashed. The cost: a change in `block_ids` and in the places that go from a file index to a number (`area_createinteriorblocks`, the editor menu), in shared code, so it goes to OpenSubRosa24 first. The material list has the same shape (a sorted file list that gives numbers), but no network code uses material numbers, so it needs less care.
3. The material list has the same property: it is a list of file names (section 3), so a new texture file for a new material shifts the ids that come after it. A building names its materials, so a new material works for a building, but the client must rebuild the list.

## 3. The slot table (from the start code)

A slot is a name that the client knows. A mod replaces the file of a slot. A mod can also add new names (a new sound, texture or model) through a registry of the client, and new item types. The decision of 2026-12-02 is in `plan.md`, section "New content".

| Slot kind | Path in a mod | Names |
| --- | --- | --- |
| Texture, file | `texture/<name>.png` | the 14 names in section 1 |
| Texture, material | `data/texture/<name>.png` | the 18 names of the original game (`blackroof`, `brickwork-texture`, `ceilinglights0`, `dealershipsign1`, `greycarpet`, `greyroof`, `gunshopsign1`, `lightbrick`, `lightplaster`, `lightplaster2`, `red`, `redbricks`, `shingleroof0`, `shitwood`, `uglyfloor0`, `whiteconcrete`, `whiteconcretegrid`, `woodpanels0`) |
| Sound | `sound/<name>.wav` | `44magnum`, `submachinegun01`, `rifle01`, `4cylinder`, `tiresqueal`, `ricochet01` to `ricochet08`, `carcrash01`, `carcrash02`, `bullethitbody01`, `bullethitbody02`, `bullethitmetal01`, `bullethitmetal02`, `glassbreak01`, `phonering01`, `reload01`, `shell_hit_cement`, `gearshift01`, `helicopter02` (25 files; only mono files load) |
| Map: city | `data/city.sbc` | one file |
| Map: building | `data/building/<name>.sbb` | any name that follows the name rule (the city lists them) |
| Map: block | `data/block/<name>.sbl` | any name that follows the name rule |
| Model | `model/<slot>.csm` | new names, one for each model slot (section 5) |

The sounds `train01.wav` and `submachinegun01.sfk` of the original folder are not loaded. The telephone digits and the train engine are made by code (`createwav`), so they are not slots.

The material names come from the folder, so they are a list that can grow (section 2, point 3). The slot table of 0.1 fixes the 18 names. A map mod that needs a new material is a question for the owner (section 7).

The model slots come from `make_models` (`setup/client_setup.c`): the items (`ITEM_AK47`, `ITEM_M16`, `ITEM_MP5`, the magazines, the bullets, the cash, the briefcases, the disks, the bandage, the key, the door, the newspaper, the cell phone), the wheels, the rotor, the sunglasses, the vehicles (`createtypemodel`, one for each vehicle type), the human body, the bullets, the city objects, the head and the hair. The slot names for OverRosa are new names that the table in the client gives to these model numbers. The table is part of M3.

## 4. What `.csm` holds

Checked on the one file of the original client (`data/weapon/ak47.csm`, 19,928 bytes) and in `textures/model_files.c`:

- Header: `CSMo`, version 1 (4 bytes), vertex count, render vertex width, triangle count. For the ak47 file: 332 vertices, width 8, 221 triangles. The size of the file is exactly the header plus the six arrays: `20 + 4 * (3 * 332 * 3 + 3 * 221 * 3)` = 19,928.
- Six arrays of 4 byte words: vertex positions, vertex normals, vertex tangents, triangles (3 vertex numbers each), triangle normals, triangle neighbors.
- **No texture coordinates, no bones, no texture or material name.** The texture coordinates of a model live in the model in work (`vert_texcoords`, `tri_texcoords`) and `loadmodelcsm` never reads or writes them, so they keep the values that the model in work held before the load.
- Limits of the model in work (`ModelTemp`): 8192 vertices and 8192 triangles in the arrays. The render vertices of the original program hold only 8192 triangles, so `setupmodel` uses an array of its own for a model above that. The loader reads the counts from the file without a check.

Decisions for the converter and the format:

1. A model without texture coordinates cannot carry a texture. A weapon mod needs them. **Proposal: CSM version 2 follows the industry pattern.** The standard for models is glTF 2.0 (Khronos, ISO/IEC 12113:2022): an indexed triangle mesh with one position, one texture coordinate set and optional normals and tangents for each **vertex** (a vertex at a texture seam is split), meters, Y up, right handed. The binary container of glTF (GLB) and the formats PNG and RIFF share one idea that fits a file from an untrusted source: a header, then **chunks** with a tag and a length. The plan:
   - **Authoring and exchange: glTF or GLB.** A mod author exports from Blender or any tool. The pack tool on the host converts it. The client never reads glTF (JSON and extensions are a large surface).
   - **Runtime file: `CSMo` version 2, in chunks.** Required chunks: positions (3 floats), triangle indices, texture coordinates (2 floats for each vertex). Optional chunks: normals and tangents (when absent, the client computes them). A chunk that the reader does not know is skipped by its length. This is how bones can come later (skin and weight chunks) with no new version. Every length is checked against the file, every count against a fixed limit (for example 65,535 vertices, so the indices fit 16 bits), and every index against the vertex count.
   - **Version 1 stays readable** for the old file layout (its texture coordinates stay as they are today).
   - **No compression.** Meshopt and Draco exist for glTF, but a game model here is about 20 KB, so a decoder only adds attack surface.
   - The earlier idea of three corners for each triangle is dropped: the game stores corners, but the file stores vertices (the standard way) and the loader builds the corners.
2. Bones are out of 0.1 (the human body is built by code and uses bone numbers in the vertex data of the build, not in a file). A model of a gun or an item needs no bone.
3. The tangents and neighbors are derived data. The pack tool can compute them from positions and triangles, and the client can compute them too. **Proposal: the client computes normals, tangents and neighbors itself** (it already does it in `setupmodel`), and the file holds positions, triangles and texture corners only. This makes the file smaller and takes three arrays out of the data that a server controls. The reader still accepts the full version 1 layout for old files. The decision is for M2 and M3, with the owner.

**Built (2026-12-02): `CSMo` version 2** (`src/client/textures/model_chunks.c`). The file is the 4 letters `CSMo`, the number 2 and then chunks until the end of the file. A chunk is a tag of 4 letters, a length in bytes and the data. All numbers are 4 bytes, low byte first.

| Tag | Data | Need |
| --- | --- | --- |
| `VERT` | 3 floats for each vertex | required |
| `TRIS` | 3 vertex numbers for each triangle | required |
| `TEXC` | 6 floats for each triangle: u and v of its three corners | optional, default 0 |
| `SHAD` | 1 number for each triangle: -2 flat, -1 smooth, 0 to 2 the normal of that corner | optional, default flat |
| `NORM` | 3 floats for each vertex | optional, made from the triangles when a triangle is not flat |

A chunk with another tag is skipped by its length. A tag may come once. The reader refuses the whole file for a length past the end of the file, a count that does not match the others (`TEXC` and `SHAD` need one entry for each triangle, `NORM` one for each vertex), a float that is not finite, a vertex number past the vertices, a shading outside -2 to 2, more than 8192 vertices or 8192 triangles, or a file over one megabyte. The client computes the normals of the triangles, the neighbors and the render vertices itself (`setupmodel`). The reader of version 1 stays as it was. `badfiles` has 25 checks for version 2.

## 5. The readers: what they check

| Reader | Where | Checks today | Missing |
| --- | --- | --- | --- |
| `.sbl` block | `game/block_mesh.c` `loadblock` | Name rules (no path, no `..`, under 64), version 1 or 2, surface count at most 1024, box count at most 1024, each read is checked for the count, the block stays as it was until all reads pass | None found in this pass. Float values are not checked for NaN (see security list) |
| `.sbb` building | `game/buildings.c` `building_load` | Name rules, version 6 to 10, size at most 63 in each axis, floors at most 63, material and block counts at most 256, header reads checked, the building stays at its defaults after a bad header | The cell reads (`outer`, `inner`, wall and texture fields) are not checked one by one, and the **values are not checked** (a short file leaves old values). The code that uses a cell value as an index into a table is not read yet. M2 reads the use sites and fuzzes the reader |
| `.sbc` city | `game/block_mesh.c` `leveleditor_load` | Version 6, one read for the whole file, each count against its limit (1024, 512, 1024), exact file size, nothing is copied until every range is checked | None found in this pass |
| `.csm` model | `textures/model_files.c` `loadmodelcsm` | Magic and version | **Counts, indices, and every array** (writes into a global of 8192 entries with sizes from the file; the multiplication `count * 3` is an `int`) |
| PNG | `image/png.c` | Signature, chunk types, bit depth 8, width and height up to 2^24, total bytes up to 2^30 (1 GB), zlib length checks | The limit of 4096 pixels. The limit of 1 GB is far above any texture. The CRC is not checked (not a safety problem). The palette index is not checked against the palette size |
| Other images | `image/jpeg.c`, `bmp.c`, `tga.c`, `psd.c`, `hdr.c` | Same loader family (`stbi_load` tries each type by content) | `stbi_load` accepts JPEG, BMP, PSD, HDR and TGA too. TGA is tried last and accepts many files. The slot table says PNG only, so the client must check the signature first, and the other readers must not run on a file from a server |
| WAV | `audio/wav.c` | `SDL_LoadWAV_RW` parses the file. Mono only. | Length: `alBufferData` gets any length. The limit of 30 seconds is not enforced |

The first plan said that the map readers have the same defect as `loadmodelcsm`. **That is not true for the base at `v0.3.1`.** The three map readers already check their counts, and a bad file leaves the old data. Only `loadmodelcsm` is open, and the image and sound paths lack the size limits of the plan. The M2 work shrinks to: harden `loadmodelcsm` (or replace it), add the size limits, and fuzz every reader to confirm. The fuzz run stays, because "no defect found by reading" is not a proof.

## 6. Wire facts

Checked on 2026-12-01.

- **Join packet size.** A join (type 2) has 4 bytes of magic, 1 byte of type, 1 byte of version, 32 bytes of name and 8 bytes of account id: **46 bytes** (`net/packet.c` `packet_complete` checks 41 bytes after the type). The ring of the plan has 4 + 1 + 16 = 21 bytes, so it is shorter than the join. The rule "not longer than the join" holds with room (the largest ring that the rule allows is 46 bytes).
- **The client repeats the join.** The connect screen (`menu/front.c` `connectmenu`) sends the join every 100 ms, with no limit on the number of tries, until a type 6 arrives or the player presses Cancel. It reads every datagram and acts only on type 6, so any other type is ignored (`read_connect_replies`). A server that holds the type 6 keeps the player on the "Connecting..." screen, and the player can cancel. The plan limit of 5 rings is the server's choice, and the client does not stop by itself.
- **Types 0x40 and 0x41 are free.** The types in use are 0, 1, 2, 4, 5, 6, 7, 8 (game) and 0x20, 0x21 (master). `docs/protocol.md` of the base lists the unused ones.
- **The original server ignores them. Tested.** Test of 2026-12-01: the original dedicated server `subrosadedicated024d.exe` and the OpenSubRosa server ran in fresh folders with a new config. Each got a query (type 0) and gave a reply of 49 bytes. Then each got 12 datagrams of type 0x40 and 0x41 with different bodies (empty, 1 byte, 16 bytes, 41 bytes, 1300 bytes, all 0xff) and a burst of 400 random ones. Each then answered a query again with a reply of the same layout, and both processes were still running. The script is `tools/ring_ignore_test.py` of this repository.
- **The native client ignores them. Tested.** On 2026-12-01 the smoke scenario `rejoin` of the native client (the build of `v0.3.1`, `opensubrosa_client_native_smoke.exe`) joined a real server through `tools/ring_inject_proxy.py`. The proxy sent a valid ring before the first type 6, and 94 packets of types 0x40 and 0x41 with random bodies (0 to 1200 bytes) to the client during the game, and 11 to the server. The client joined, played, left and started the demo with its own player (`SMOKE PASS rejoin`). The older smoke build (`opensubrosa24_client_native_smoke.exe`, 2026-11-28) has no `rejoin` scenario, so it was not run. Not run: the original `subrosa.exe` (see section 8). Read in the code: the in-game receive loop (`net/client.c` `clientrecv`) acts on types 5, 6 and 8 only. The connect screen acts on type 6 only. The server list (`menu/front.c`) reads types 1 and 0x21. A type 0x40 or 0x41 does nothing in all three places. This is the code of OpenSubRosa, and the base keeps the behavior of the original client for these paths, but the original `subrosa.exe` itself was not run for this fact. A live test with it stays open (section 8, question 4).
- **The server must keep the waiting joins out of the game tables.** The original and the OpenSubRosa server create the player and the connection when they get the join (`handle_join`). A server that holds the join must run the ring before it calls that function, so the hold lives in the code that calls the game, not in the game. This is for the host module and SubVulpes.

## 7. Downloads: domains and WinHTTP

Checked on 2026-12-01 with a release of OpenSubRosa24 (`v0.3.1`, the checksum file of the client zip, 96 bytes):

- The first request goes to `github.com/<owner>/<repo>/releases/download/<tag>/<file>` and gets **302**. The `Location` is on **`release-assets.githubusercontent.com`**, with a signed query (`sp`, `sv`, `sr` and more, so a time limited address). That host answers **200** with `application/octet-stream` and a `Content-Length`.
- The first plan named `objects.githubusercontent.com`. GitHub uses `release-assets.githubusercontent.com` today. The default list of trusted domains must hold both (the older name may still appear), and the list is a configuration, not code.
- WinHTTP works for this. A WinHTTP request with automatic redirects **off** shows each hop to the caller: the status, the `Location`, and the host. The system trust store checks the certificate of each host. The client can therefore apply the rule "each redirect target must be in the trusted list" by following the hops itself. The test used the COM object of WinHTTP; the C code uses `WinHttpSetOption` with `WINHTTP_OPTION_DISABLE_FEATURE` and `WINHTTP_DISABLE_REDIRECTS`.
- The signed address expires. A download that gets 403 or 404 on the second hop asks the first address again (plan, "Where files come from").

## 8. Decisions of the owner and open questions

Decided on 2026-12-01:

1. **Scope of a mod.** A mod may bring many new things (textures, sounds, models, blocks, buildings, a map). The default scope stays small, and the mod author decides how far to go. So new material names and new block files are allowed. This needs the virtual file layer of section 10.
2. **The model file.** Follow the industry pattern (section 4): glTF or GLB for authoring, a chunked `CSMo` version 2 for the client. The details of the chunks are fixed in M3.
3. **Block numbers.** Option B: the files keep the block **names** (the `.sbb` files already do), and a table that the server builds from the offer gives the numbers of the mod blocks. The numbers of the base blocks never change. This lives only in OverRosa (and in the host module that the server uses), not in OpenSubRosa24: it is a new feature and it changes a function that the gate of the base checks. Fixes for security still go to OpenSubRosa24 first.
4. **The test of the ring packets.** Done with the native client (section 6).

Open:

- The original `subrosa.exe` stays untested. The proxy of section 6 can run it (it needs a display and the original folder).
- Whether the model chunks hold bones in a later version (the chunk design allows it).

## 9. What changed in the plan

The plan is corrected where the facts differ: the seed, the map readers, the model files, the shader rule and the trusted domains. See the commit that adds this file.

## 10. How the files reach the game

The client downloads the files into the cache (`overrosa/cache/<sha256>`). The loaders of the game open fixed paths (`data/block/<name>.sbl`, `texture/<name>.png`) after `os_chdir` into a folder, and the lists of blocks and of materials come from `listfiles` on a folder. So the game cannot read the cache directly.

Decision of the owner (2026-12-01): change the loaders. About 9 places open a file or list a folder: the image loader (`image/load.c`), `loadwav`, `loadmodelcsm`, `loadblock`, `building_load`, `leveleditor_load`, and the two lists (`*.sbl` and the material textures). Each one calls two new functions of OverRosa instead:

1. `asset_open(game_path)` (and `asset_path(game_path)`, which gives only the path): gives the file of the active mod that provides the slot, or the base file. The built form takes the game path, not a kind and a name, because every caller already holds the game path. The layer finds the slot from the folder and the extension.
2. `asset_list(folder, list)`: fills a name list with the names of the base files and then the names that only the active mods hold, in the order of the mods.

Why not hook `os_fopen` and `listfiles` instead: the loaders change folder with `os_chdir` and open relative names, so a hook needs a virtual current folder, and `loadwav` opens its file through SDL, outside `os_fopen`. Why not copy the files into a session folder: it copies tens of MB at each join and needs a clean up. The loaders are small and M2 hardens them anyway, so the change costs little.

The mods are active for one session. When the player leaves the server, the lists return to the base. The numbers of the mod blocks are made in `asset_list`, from the order of the offer, after all base numbers (section 2).
