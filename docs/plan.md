# OverRosa plan

OverRosa is the Sub Rosa client that loads assets from the server. This file is the plan for version 0.1.
Status: draft, written 2026-12-01. Nothing in it is built yet.

## Goal

A server host can offer custom textures, sounds and models. The OverRosa client downloads them when the player joins, checks them, and uses them in place of the files of the game.

Three rules decide the design:

1. A server without OverRosa support keeps working. The OverRosa client then plays like the OpenSubRosa client.
2. The server never sends an arbitrary file. It sends only files for a fixed list of slots, with size limits, through the OverRosa API.
3. The client never runs code from a server. The files are data only.

## Not in 0.1

- Plugins, scripts or any code from the server. Plugins stay in SubVulpes.
- Custom maps and level geometry. The server simulates the map, so a different map on the client would desync. The decision is open (see "Open questions").
- Changes to the vanilla UDP protocol. The game packets stay as they are.
- Quality of life features of the client (window modes and so on). They come from the base through upstream merges.

## Base and repository

- GitHub: `TheGreatVulpzin/OverRosa`, public, GPL-3.0 like the base.
- The repository starts as a copy of the client files of OpenSubRosa24 at one commit. It has its own history, like SubVulpes. The base commit goes in the first commit message.
- The remote `upstream` points to OpenSubRosa24. Security fixes and crash fixes come in by cherry-pick or merge. The base keeps the vanilla behavior. OverRosa has no gate and no bit-exact rule.
- A GitHub fork is not possible: GitHub does not fork a repository into the same account, and a fork would keep the server, the instrumentation and the data that OverRosa does not use.
- No game data in git, as in the base. The client data release `client-data-0.24` stays the source of the data.
- Product name in text: OverRosa. Executable: `overrosa.exe`. It uses its own config folder so it can live beside OpenSubRosa.

What the first import holds: the files that the native client target needs (`src/client`, `src/common`, `src/game`, `src/net`, `src/include`, `src/platform`, parts of `src/standalone` for the smoke driver), `third_party`, the build scripts and the smoke test. It leaves out `src/server`, `src/lifted`, `instrumentation`, `analysis`, `original` and `data`. The exact list comes from the CMake target in milestone 1.

## Design

### Where the files are used

The client loads each asset through a few functions: `loadwav` (`src/client/audio/wav.c`), `loadtexture`, `loadtexture2`, `loadtexturesetalpha`, `loadtexturepartial` (`src/client/textures/loaders.c`) and `loadmodelcsm` (`src/client/textures/model_files.c`). Each one changes the working folder and opens a relative path. The startup code in `src/client/setup/client_setup.c` calls them with fixed names.

OverRosa adds one resolver in front of them: `asset_open(kind, name)`. It checks the override table first and falls back to the normal file. The override table maps a slot name (for example `texture/desert01.png`) to a file in the cache. A name that is not a known slot never resolves. This is the only change in the loaders, so a game without overrides behaves like the base.

Slot rules:

- A slot is a name in a fixed table made from the names the client loads at startup. The table lists the kind, a size limit and, for a texture, a size limit in pixels.
- The server cannot add a slot. A name that is not in the table is ignored.
- A slot gets replaced when the player joins and goes back to the default when the player leaves.

### Discovery and the API

The OverRosa API is a small HTTP/1.1 service over TCP on the same port number as the game (the game uses UDP, so the two do not collide).

- Discovery. After the player picks a server, the client opens a TCP connection to the game port. A vanilla server has no TCP socket: the connection is refused at once, and the client plays without OverRosa. If a firewall drops the packets, the client waits at most 2 seconds. The option `overrosa=0` in `config.txt` turns the probe off.
- `GET /overrosa/v1/manifest` returns the manifest: the API version, the pack id and a list of entries (slot, SHA-256, size).
- `GET /overrosa/v1/asset/<sha256>` returns the bytes of one file.
- The client checks the size and the hash of every file. A file that fails is dropped, and the slot keeps the default file.

This design needs no change in the vanilla server or in the game packets. The host runs the OverRosa service next to any server: the original, OpenSubRosa or SubVulpes. SubVulpes can embed the same service later and build the pack from the `assets/` folder of its packages (`docs/plugins.md` of the base calls this a mod).

The draft of the format is in [protocol.md](protocol.md).

### Cache

- The cache folder is `overrosa/cache/<sha256>`. One file is stored once, however many servers offer it.
- A total limit (default 256 MB) with removal of the oldest unused files.
- A file in the cache is checked again by hash before use.

### Safety

The client parsers were written for files of the game, so they trust the data. A file from a server is not trusted. Example: `loadmodelcsm` reads the counts from the file and does not compare them with the size of the model in work, so a bad file writes past the buffer.

Rules for 0.1:

- Hardening comes before the first download. Each parser (`loadmodelcsm`, the PNG decode path, `loadwav`) checks every count and size against its buffer. A test with bad files must show a clean refusal.
- Limits by default: 32 MB for one file, 128 MB for a pack, 512 slots, 4096 by 4096 pixels for a texture, 30 seconds for a sound. A host can ask for less, never more.
- A consent screen the first time a server offers files: "This server offers N files (X MB). Use them?" with Yes, No and "always for this server". The default for an unknown server is No until the player says Yes. `overrosa_auto=1` skips the screen.
- No path from the server touches the file system. The server sends a hash and a slot name. The client builds every path.
- The download is limited in time and in speed of reading. A server that is slow or that sends too much gets dropped.

### Display

- A progress screen while files download, with a Cancel button. Cancel joins the server with the default files.
- The server list shows nothing new in 0.1. The game cannot tell before the join if a server has files.

## Milestones

### M0. Facts and spec (no code)

1. List every call that loads a file in the client (textures, sounds, models, and the other readers) and mark which ones are untrusted-input candidates.
2. Write the slot table from the startup code.
3. Read the PNG decode path and the WAV path for the same checks as `loadmodelcsm`.
4. Settle the open questions below with the owner.
5. Finish `protocol.md`.

### M1. Repository and build

1. Make the tag `overrosa-base` in OpenSubRosa24 (with the owner's yes) and import the files at that tag.
2. A root `CMakeLists.txt` with the client target only. Rename the executable and the config folder.
3. `tools/build_client.bat`, the smoke driver and the `menus` and `level` scenarios pass.
4. CI: the `windows` and `native` jobs of the base.
5. `README.md`, `CONTRIBUTING.md`, `SECURITY.md`. Set the remote `upstream`.
6. Done when a release zip of the unchanged client runs next to OpenSubRosa.

### M2. Parser hardening

1. Bounds checks in `loadmodelcsm` and the other readers.
2. A test program with bad files: counts too large, short files, bad magic, huge images. Each case must refuse and not crash.
3. A fuzz run on each reader (libFuzzer or a small mutation script) with no crash.
4. Done when the test and the fuzz run pass in CI.

### M3. Asset layer without a network

1. The slot table and `asset_open`.
2. A local folder `overrosa/override/` that works as a fake pack. This gives a way to test the loaders and the slot reload without a server, and it is useful for players who make their own textures.
3. Reload of one slot at run time (texture, sound, model), and back to the default.
4. A smoke scenario: put a changed texture in the folder, join, check the frame.
5. Done when every slot kind loads from the folder and returns to the default.

### M4. Network client

1. The TCP probe, the manifest, the download with the checks and the limits, the cache.
2. The consent screen and the progress screen.
3. A test server host for the tests (see M5). Tests: vanilla server (no TCP), slow host, host that sends too much, bad hash, wrong size, host that closes in the middle.
4. Done when the client joins a vanilla server with no delay beyond the probe time, and joins a host with a pack and shows the files.

### M5. Reference host

1. A small program that serves a folder as a pack: it builds the manifest, hashes the files and answers the two requests.
2. It lives in this repository (`tools/host/`) and uses the same limits.
3. Docs for hosts: how to run it beside a server and which ports to open (the game port for UDP and TCP).
4. Done when the owner runs a server with a pack and two clients get the files.

M5 can start after the format is frozen in M0. M4 and M5 test each other.

### M6. Release 0.1.0

1. Full tests, a real game test with a friend, the docs.
2. Release notes in the owner's words. The tag text is the owner's.
3. A client zip like the base, and a host zip.

### Later

- A SubVulpes module that serves the pack of its packages.
- Maps, if the owner wants them (see below).
- A list of servers with OverRosa support, if the master server lets it.

## Open questions

1. **Maps.** A map is part of the simulation: the server and the client must load the same geometry. Two ways: (a) the server offers a map file and the client uses it for display and collision, and the server must run the same file, or (b) maps stay out of 0.1. The plan assumes (b).
2. **Models.** Does a model change the shape that the server simulates (collision)? If so, a custom model must keep the same collision shape or the slot needs a flag. Check in M0.
3. **TCP on the game port.** Some hosts open only UDP. A host must open TCP on the same port too. The other choice is a separate port that the client learns from a UDP query, but that needs a change in the vanilla protocol (a new packet type). The plan uses the same port.
4. **Consent default.** The plan asks the player the first time. Some players want it off. Check with testers.
5. **Name of the config folder and the executable.** The plan uses `overrosa.exe` and a folder `OverRosa`.
