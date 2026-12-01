# OverRosa plan

OverRosa is the Sub Rosa client that loads assets from the server, and a host module that any server can use to offer them.
This file is the plan for version 0.1.
Status: draft, updated 2026-12-01. Nothing in it is built yet.

## Goal

A server host can offer custom maps, textures, sounds and 3D models. The OverRosa client asks the server what it can do, downloads the files it accepts, checks them, and uses them in place of the files of the game.

Four rules decide the design:

1. A server without OverRosa support keeps working. The OverRosa client then plays like the OpenSubRosa client.
2. The client tells the server what it can accept. The server decides what to send. It never sends an arbitrary file, only files for a fixed list of slots, with size limits, through the OverRosa API.
3. The client never runs code from a server. The files are data only.
4. A map is part of the simulation. The server and the client load the same files, so both stay in sync.

## Two parts

| Part | What it is | Where |
| --- | --- | --- |
| Client | The game client with the asset layer, the negotiation and the download. | `src/client/overrosa/` and the base files |
| Host module | A C library with a plain API. A server links it, or runs it as a small service next to the server. It holds the pack, answers the client and checks what the client can accept. | `host/` |

The host module does not depend on the client code. It has no dependency on the game code either, except for one small callback table that the server fills (see "Host module"). A server of any kind can use it: SubVulpes (embedded as a module), OpenSubRosa, or the original server (as a service next to it).

## Not in 0.1

- Plugins, scripts or any code from the server. Plugins stay in SubVulpes.
- Changes to the vanilla UDP protocol. The game packets stay as they are.
- Quality of life features of the client (window modes and so on). They come from the base through upstream merges.

## Base and repository

- GitHub: `TheGreatVulpzin/OverRosa`, public, GPL-3.0 like the base.
- The repository starts as a copy of the client files of OpenSubRosa24 at one commit. It has its own history, like SubVulpes. The base commit goes in the first import commit.
- The remote `upstream` points to OpenSubRosa24. Security fixes and crash fixes come in by cherry-pick or merge. The base keeps the vanilla behavior. OverRosa has no gate and no bit-exact rule.
- A GitHub fork is not possible: GitHub does not fork a repository into the same account, and a fork would keep the server, the instrumentation and the data that OverRosa does not use.
- No game data in git, as in the base. The client data release `client-data-0.24` stays the source of the data.
- Product name in text: OverRosa. Executable: `overrosa.exe`. It uses its own config folder so it can live beside OpenSubRosa.

What the first import holds: the files that the native client target needs (`src/client`, `src/common`, `src/game`, `src/net`, `src/include`, `src/platform`, parts of `src/standalone` for the smoke driver), `third_party`, the build scripts and the smoke test. It leaves out `src/lifted`, `instrumentation`, `analysis`, `original` and `data`. It also needs the level code that the server shares (`src/game/city.c`, `level.c`). The exact list comes from the CMake target in milestone 1. Tests need a server: they use the OpenSubRosa server release.

## Design

### Where the files are used

The client loads each asset through a few functions: `loadwav` (`src/client/audio/wav.c`), `loadtexture`, `loadtexture2`, `loadtexturesetalpha`, `loadtexturepartial` (`src/client/textures/loaders.c`) and `loadmodelcsm` (`src/client/textures/model_files.c`). The map comes from `data/city.sbc` (streets, intersections and the list of buildings), the buildings (`data/building/*.sbb`) and the blocks (`data/block/*.sbl`). The formats are in `docs/formatos.md` of the base. Each loader changes the working folder and opens a relative path. The startup code in `src/client/setup/client_setup.c` calls them with fixed names.

OverRosa adds one resolver in front of them: `asset_open(kind, name)`. It checks the override table first and falls back to the normal file. The override table maps a slot name (for example `texture/desert01.png`) to a file in the cache. A name that is not a known slot never resolves. A game without overrides behaves like the base.

Slot rules:

- A slot is a name in a fixed table made from the names the client loads. The table lists the kind, a size limit and, for a texture, a size limit in pixels.
- Maps use a group slot: `map/city.sbc`, `map/building/<name>.sbb`, `map/block/<name>.sbl`. The file names in `city.sbc` and in each `.sbb` decide which files the map needs. The client checks that every file a map names is in the pack.
- The server cannot add a slot to the table. A name that is not in the table, or does not match the map name rules, is ignored.
- A slot gets replaced when the player joins and goes back to the default when the player leaves.

### Negotiation

The client talks to the server before the join. The client sends what it can accept, and the server picks the files.

1. Probe. The client opens a TCP connection to the game port. A vanilla server has no TCP socket, so the connection is refused at once and the client plays without OverRosa. If a firewall drops the packets, the client waits at most 2 seconds. The option `overrosa=0` in `config.txt` turns the probe off.
2. Hello. The client sends its capabilities (see [protocol.md](protocol.md)): the API version, the client version, the limits it accepts, the kinds and formats it can load, and whether it can load maps.
3. Offer. The server answers with a pack made for this client. Each entry has a flag `required` and a flag `sim`. An entry above the limits of the client is not in the offer. If a required entry cannot be offered (for example the client cannot load maps and the map is required), the answer says `incompatible` and gives a short reason. The client then shows the reason and does not join.
4. Download. The client downloads the entries after the consent screen.

This design needs no change in the vanilla server or in the game packets.

### Clients without OverRosa

Most players will use a client that has no OverRosa support: the original game or OpenSubRosa. Such a client cannot receive anything, and it cannot load a custom map. The server must handle it, and the module only gives the server the facts.

- The OverRosa client always sends a hello before the UDP join. The module keeps a short list: IP address, capabilities and time of the last hello (for example 60 seconds).
- A UDP join from an IP address with no recent hello is a client without OverRosa. The module tells the server this through the policy callback, with the answer of the server: `allow`, `refuse` or `hold`.
- `allow`: the client plays as usual. The server has no custom map for it, or the custom pack is only visual (textures, sounds, models), which a vanilla client simply does not see.
- `refuse`: the server drops the join.
- `hold`: the server puts the client in a holding game. The game shows the original map, accepts no input, and the client stays frozen. The only thing it shows is a chat message such as "This server needs the OverRosa client". The player can read why and leave. The holding game is a server feature (SubVulpes), because only the server core can make a game for one connection. The module gives the server the facts and the default text.
- A pack with `sim` entries (maps) makes `hold` or `refuse` the right answer for a client without OverRosa. A visual pack allows `allow`.
- The IP address is the only link between the hello (TCP) and the join (UDP). Two players behind one address, one with OverRosa and one without, look the same: the one without OverRosa gets treated as an OverRosa client and sees a broken map. A new field in the UDP join for OverRosa clients would give a real link. It needs a change in the join packet, so it is a later option.

### Models

- The client format stays `.csm` (CSMo). The client reads only `.csm`. This keeps one hardened reader.
- A host may build a pack from `.glb` (glTF 2.0) or `.obj` files. The pack tool converts them to `.csm` before it hashes them. The conversion runs on the host, never on the client.
- The client folder of the original game has one model file: `data/weapon/ak47.csm`. A model slot is the name of a model file that the client loads (`model/...` or `weapon/...`). The first use is a different weapon model. M0 lists every model the client loads by name, and which ones the code builds without a file.
- A new model with a new slot name is not possible in 0.1: the client loads only the names in its table. The pack replaces a model of the table.
- Version 0.1 supports static models such as weapons, items and props. Models with bones (the human body) need a check of what the `.csm` format holds. This is a task of M0, and the plan assumes bones come after 0.1.
- Texture maps for a model go in the texture slots.

### Host module

The module is a C library in `host/` and a small service program that uses it.

- Input: a pack source and a limits file. The pack tool hashes the files, converts the models, checks the map and builds the manifest.
- Pack sources. The module reads the files through a small interface (`list`, `open`, `version`), so a host can use any layout. Two sources come with the module: the **SubVulpes package** (a folder with a manifest of name, version and hash, and an `assets/` folder, as in the package plan of SubVulpes) and a **plain folder** (the files in the slot layout). A host with its own layout writes a source of its own, in C, or builds a plain folder from it. The SubVulpes source is the first one tested, so SubVulpes works with no glue code.
- API of the library: start, stop, `set_pack`, `set_policy` (a callback that gets the client capabilities and the IP address and returns offer, refuse or ignore), and a log callback.
- A callback table that the server fills: where the server loads its map files from. This is how the server and the client use the same map. In SubVulpes the module gives the pack folder to the level loader. In the original server, the service runs next to it and the host puts the same files in the server folder.
- The module opens its own TCP socket on the game port. It runs on its own thread and does not touch the game state.
- No dependency on the client. The code is portable C: Windows and Linux.

### Cache

- The cache folder is `overrosa/cache/<sha256>`. One file is stored once, however many servers offer it.
- A total limit (default 256 MB) with removal of the oldest unused files.
- A file in the cache is checked again by hash before use.

### Safety

The client parsers were written for files of the game, so they trust the data. A file from a server is not trusted. Example: `loadmodelcsm` reads the counts from the file and does not compare them with the size of the model in work, so a bad file writes past the buffer. The map readers (`.sbc`, `.sbb`, `.sbl`) have the same problem, and the server reads them too.

Rules for 0.1:

- Hardening comes before the first download. Each parser (`loadmodelcsm`, the PNG path, `loadwav`, and the map readers) checks every count and size against its buffer. A test with bad files must show a clean refusal. The host module and the server use the same hardened readers.
- Limits by default: 32 MB for one file, 128 MB for a pack, 512 slots, 4096 by 4096 pixels for a texture, 30 seconds for a sound. A host can ask for less, never more.
- A consent screen the first time a server offers files: "This server offers N files (X MB). Use them?" with Yes, No and "always for this server". The default for an unknown server is No until the player says Yes. `overrosa_auto=1` skips the screen.
- No path from the server touches the file system. The server sends a hash and a slot name. The client builds every path.
- The download is limited in time and in speed of reading. A server that is slow or that sends too much gets dropped.
- A model or a map file that the client cannot load is refused as a whole pack, so the client never plays with half a map.

Security review: after M0 the owner passes the security list (threat model, parsers, network service, cache, host module) to a separate review in Codex. The list is in the milestones as the "security gate". Nothing ships before it is closed.

### Display

- A progress screen while files download, with a Cancel button. Cancel joins the server with the default files if the pack has no required entry, and returns to the menu if it has.
- The server list shows nothing new in 0.1. The game cannot tell before the join if a server has files.

## Milestones

### M0. Facts and spec (no code)

1. List every call that loads a file in the client (textures, sounds, models, maps) and mark which ones read untrusted input.
2. Find where the client loads the map and when (at start, or at each new game id). A map swap at join needs a clean reload of the level.
3. Write the slot table from the startup code.
4. Check what `.csm` holds (bones, normals, tangents, texture names) and decide what the converter must write.
5. Read the PNG path, the WAV path and the map readers for the same missing checks as `loadmodelcsm`.
6. Finish `protocol.md`.
7. Write the security list for Codex.

### M1. Repository and build

1. Make the tag `overrosa-base` in OpenSubRosa24 (with the owner's yes) and import the files at that tag.
2. A root `CMakeLists.txt` with the client target and the host module. Rename the executable and the config folder.
3. `tools/build_client.bat`, the smoke driver and the `menus` and `level` scenarios pass.
4. CI: the `windows` and `native` jobs of the base.
5. `README.md`, `CONTRIBUTING.md`, `SECURITY.md`. Set the remote `upstream`.
6. Done when a release zip of the unchanged client runs next to OpenSubRosa.

### M2. Parser hardening (security gate part 1)

1. Bounds checks in `loadmodelcsm`, the map readers and the other readers.
2. A test program with bad files: counts too large, short files, bad magic, huge images, a map that names a missing file. Each case must refuse and not crash.
3. A fuzz run on each reader (libFuzzer or a small mutation script) with no crash.
4. Done when the test and the fuzz run pass in CI. The fixes also go to OpenSubRosa24 if they apply to its code (the owner decides).

### M3. Asset layer without a network

1. The slot table and `asset_open`.
2. A local folder `overrosa/override/` that works as a fake pack. This gives a way to test the loaders and the slot reload without a server.
3. Reload of one slot at run time (texture, sound, model), and back to the default.
4. Load of a map from the folder: a clean reload of the level.
5. A smoke scenario: put a changed texture in the folder, join, check the frame.
6. Done when every slot kind loads from the folder and returns to the default.

### M4. Host module and the API

1. `host/`: the pack tool, the library, the service and the policy callback.
2. The protocol: probe, hello, offer, download. Fix `protocol.md` to the code.
3. Docs for hosts: how to use the library, how to run the service, which ports to open (the game port for UDP and TCP).
4. Tests: policy accept, refuse and ignore. A client that is too small for the pack. A required entry that the client cannot load.
5. Done when the service serves a folder and a test client reads the offer.

### M5. Network client

1. The probe, hello, the download with the checks and the limits, the cache.
2. The consent screen, the progress screen and the message for an incompatible server.
3. Tests against a vanilla server (no TCP), a slow host, a host that sends too much, a bad hash, a wrong size and a host that closes in the middle.
4. Done when the client joins a vanilla server with no delay beyond the probe time, and joins a host with a pack and shows the files.

### M6. Maps and models end to end

1. A map pack: the host serves it, the server loads the same files, the client loads them and the two stay in sync (play test, same positions, same buildings).
2. The converter from `.glb` and `.obj` to `.csm` and a model pack.
3. A play test with two clients, one OverRosa and one without OverRosa. The second must get the `hold` game or a refusal, as the server policy says (the holding game itself belongs to SubVulpes).

### M7. Security gate and release 0.1.0

1. The Codex review of the security list. Close each finding or write down why it stays.
2. Full tests, a real game test with a friend, the docs.
3. Release notes in the owner's words. The tag text is the owner's.
4. A client zip like the base, and a host zip.

### Later

- The SubVulpes module that wraps the host library and builds the pack from the `assets/` folder of its packages.
- Models with bones.
- A list of servers with OverRosa support, if the master server lets it.

## Open questions

1. **Link between the hello and the join.** The plan uses the IP address (see "Clients without OverRosa"). A new field in the UDP join is the stronger option for later.
2. **Bones in models.** Needs the check of M0.
3. **TCP on the game port.** Some hosts open only UDP. A host must open TCP on the same port too. The other choice is a separate port that the client learns from a UDP query, but that needs a change in the vanilla protocol.
4. **Consent default.** The plan asks the player the first time. Some players want it off. Check with testers.
5. **Name of the config folder and the executable.** The plan uses `overrosa.exe` and a folder `OverRosa`.
