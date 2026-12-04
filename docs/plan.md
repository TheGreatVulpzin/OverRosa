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
| Host module | A C library with a plain API. A server links it. It answers the handshake, holds the mods, serves the offer and the files, and checks what the client can accept. | `host/` |

The host module does not depend on the client code. It has no dependency on the game code either, except for a small callback table that the server fills (see "Host module"). The handshake is a UDP packet on the game port, so the server must pass that packet to the module: the module cannot answer from a separate program. A server with its source can use it: SubVulpes (embedded as a module) or OpenSubRosa. The original server program cannot, because nothing in it answers the handshake. A client then treats it as a vanilla server.

## What SubVulpes already decided

SubVulpes has its own plan for mods (`docs/plugin-store.md` in the SubVulpes repository). OverRosa follows it. Where this plan differs, the next list says so. Facts taken from it:

- Words: a plugin is server code, a mod is client data, a bundle is both. A mod holds data only. This plan uses "mod" for the unit that a server offers.
- A mod is a folder with a manifest (id, version, list of files with SHA-256). The server keeps it in `mods/`, packed as `.svmod`. The manifest keys `kind=mod` and `side=client` are reserved in `plugin.ini`. The format of a mod manifest is open in SubVulpes. OverRosa has its own neutral format (see "Mod format") and does not depend on the manifest of SubVulpes.
- The server keeps a list of its mods: id, version, SHA-256, size, `required` or `optional`, and an optional address (Workshop, GitHub).
- Limits (start values): 16 MB for a file, 64 MB for a mod, 256 MB for all mods of one server. The client checks the type by the content, not by the name. It refuses executables, libraries and archives inside archives.
- Paths are relative, with no `..`, no drive letter, no link and no reserved Windows name. One bad path refuses the whole mod.
- The client never writes into the game folder. It keeps mod files in its own cache by hash and puts them in a layer above the base files while the player is on that server. When two mods replace the same file, the order of the list decides and the client warns the player.
- The download uses its own channel and not the upload limit of the game (`servermaxbytespersecond`). SubVulpes names a side port with HTTP as the simple way.
- A map mod replaces `city.sbc` and the building files with the files that the server uses. It is always `required`. The level comes only from these data files (`createlevel` uses a fixed seed and the protocol carries no seed), so the client does not receive the map, and the protocol cannot detect a client with other files. The hash of each file in the offer is the only check. M0 verified this (`m0-facts.md`, section 2).
- Open in SubVulpes: how a saved world reacts to a different map. A different map needs a different saved world, so the server treats it as a new world. This is server work in SubVulpes.
- Client scripts (Lua, in a sandbox, with capabilities) come later, after the server Lua. They are not in 0.1.
- SubVulpes wants to mark each connection as OverRosa or original, and notes that the protocol may have no field for it. The handshake answers this (see "Negotiation").
- The Workshop (`SubVulpes-Workshop`) holds the mods, and the card of a mod offers Download for the player. So the client also loads mods from a local folder, not only from a server.

Changes that this plan makes to that text:

- The wire carries files, by hash, one by one. A `.svmod` is the form on the host side. The client never unpacks an archive.
- The offer says where to download: the side port of the host (the first version) or an address of the mod (later).
- A mod file path is the path of the base file that it replaces. The client accepts only paths of its slot table and the map names.

## Not in 0.1

- Plugins, scripts or any code from the server. Plugins stay in SubVulpes.
- Client scripts (Lua). A server may run data on the client only as a Lua script, later. The mod format reserves a `scripts/` folder. The 0.1 client refuses it.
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
- Map files use the paths of the base files: `city.sbc`, `building/<name>.sbb` and `block/<name>.sbl`. The file names in `city.sbc` and in each `.sbb` decide which files the map needs. The client checks that every file a map names is in the mod or in the base game.
- A mod can add content (see "New content" below), but only through the registries of the client. A name that is not in the table of a registry, or does not match the name rules, is ignored.
- A slot name is the path of the base file inside the data folder, so the table and the mod paths use one name.
- A mod layer is for one session. It starts when the player joins and the base files come back when the player leaves. A local mod (the folder `overrosa/mods/`) is a layer that is always on, under the layer of the server.

### Negotiation

The server asks, the client answers. The client starts to join as usual, and an OverRosa server holds it until it knows what kind of client it is. The handshake is named ring (the server) and answer (the client).

1. Join. The client starts to join as usual. The join packet repeats every 100 ms until the game starts (the new game packet, type 6).
2. Ring. A server with OverRosa holds a join from an address and port that it does not know, and answers the join with a ring packet: "do you have OverRosa?". The ring is a new packet type that a vanilla client ignores. The server sends the ring again for each repeat of the join, up to 5 times. The ring holds a random number and a session token.
3. Answer. A client with OverRosa answers with the answer packet. It repeats the number and the token, and tells the API version, the client version and whether it can load maps. A server accepts only an answer that repeats its number and token, so a faked address cannot link a stranger.
4. Decision. A valid answer makes the connection an OverRosa client. If no answer comes after the last ring, the server treats the connection as a vanilla client and applies its policy: `allow`, `refuse` or `hold` (see below).
5. Offer. The client asks the HTTP service of the server for the offer (see [protocol.md](protocol.md)): the list of the mods that the server has, made for this client. Each mod is `required` or `optional`, and has the list of its files with the path, the SHA-256 and the size. A map mod is always `required`. A file above the limits of the client is not in the offer. If a required mod cannot be offered (for example the client cannot load maps and the map mod is required), the answer says `incompatible` and gives a short reason. The client shows the reason and leaves.
6. Download. After the consent screen the client downloads each file, first from an external address in its list of trusted domains, then from the HTTP service of the server (see "Where the files come from"). The hash of the offer decides. A required mod that the player refuses means that the player cannot join. An optional mod can be refused.
7. Ready. The client loads the files, tells the server that it is ready, and the server lets the game start for it (it sends the new game packet).

The client side is simple. A client that gets the new game packet with no ring before it is on a vanilla server and plays as usual. This adds no wait on a vanilla server. The option `overrosa=0` in `config.txt` makes the client ignore the ring, so the server sees a vanilla client.

A vanilla server needs no change. A vanilla client ignores a ring, and a vanilla server never sends one. M0 tested that the original dedicated server and the OpenSubRosa server ignore the new types, and read in the code that the client ignores them. A run with the original `subrosa.exe` is still open (`m0-facts.md`, section 8). The packets of the game do not change.

The server must hold the join without using a slot of the game. A separate small table (with a limit) keeps the waiting connections. The server does not create a player until the decision is made. A connection that waits for a download does not drop for idle time while the client keeps sending the join. This is work for the server core (SubVulpes).

The server list has no OverRosa mark in 0.1, because the client does not talk to the server before the join. A mark can come with the own master server of SubVulpes (later).

### Clients without OverRosa

Most players will use a client that has no OverRosa support: the original game or OpenSubRosa. Such a client cannot receive anything, and it cannot load a custom map. The server must handle it, and the module only gives the server the facts.

- The module keeps a short table of waiting connections: address, port, number, token, the count of rings and the time. A connection that never answers the ring is a client without OverRosa.
- The module tells the server this through the policy callback, with the answer of the server: `allow`, `refuse` or `hold`.
- `allow`: the client plays as usual. The server has no custom map for it, or the custom pack is only visual (textures, sounds, models), which a vanilla client simply does not see.
- `refuse`: the server drops the join.
- `hold`: the server puts the client in a holding game. The game shows the original map, accepts no input, and the client stays frozen. The only thing it shows is a chat message such as "This server needs the OverRosa client". The player can read why and leave. The holding game is a server feature (SubVulpes), because only the server core can make a game for one connection. The module gives the server the facts and the default text.
- `translate`: the server keeps playing with the client, and the module changes what it sends to that connection, as the version translators of other games do. The vanilla client is not changed. The translation lives on the server, in the output path of the packets for each connection. The module keeps a profile for each connection (vanilla or OverRosa with its capabilities). What it can translate: an item type above the base range becomes the base item that the mod names as its `fallback` (a new rifle looks like the AK-47 to a vanilla client); a custom sound is dropped or becomes a base sound that the mod names; a UI widget becomes a chat line. What it cannot translate: a map (the files are on the client, so the simulation would split), a new bullet type, and a rule that the client must run. A pack with such entries still needs `hold` or `refuse`.
- A pack with `sim` entries (maps) makes `hold` or `refuse` the right answer for a client without OverRosa. A visual pack allows `allow`.
- The answer comes from the same UDP address and port as the join, so two players behind one address do not look the same. A bad network can lose the ring or the answer. The ring repeats with each join, so a client with OverRosa gets several tries before the server decides.

### Models

- The client format stays `.csm` (CSMo). The client reads only `.csm`. This keeps one hardened reader.
- A host may build a pack from `.glb` (glTF 2.0) or `.obj` files. The pack tool converts them to `.csm` before it hashes them. The conversion runs on the host, never on the client.
- The client folder of the original game has one model file, `data/weapon/ak47.csm`, and **nothing loads it**: every model of the client is built by code at start, and `loadmodelcsm` has no caller. So a model slot is new work in the client: a name for each model number (a table in the client) and a loader that fills the slot after the start code. The first use is a different weapon model. The slots and the facts are in `m0-facts.md`, sections 1 and 3.
- The format `CSMo` version 1 has no texture coordinates, so a textured model needs a new version. The proposal is in `m0-facts.md`, section 4. The owner decides.
- A new model with a new slot name is not possible in 0.1: the client loads only the names in its table. The pack replaces a model of the table.
- Version 0.1 supports static models such as weapons, items and props. Models with bones (the human body) need a check of what the `.csm` format holds. This is a task of M0, and the plan assumes bones come after 0.1.
- Texture maps for a model go in the texture slots.

### Host module

The module is a C library in `host/` and a small service program that uses it.

- Input: a pack source and a limits file. The pack tool hashes the files, converts the models, checks the map and builds the manifest.
- Pack sources. The module reads the files through a small interface (`list`, `open`, `version`), so a host can use any layout. Two sources come with the module: the **SubVulpes package** (a folder with a manifest of name, version and hash, and an `assets/` folder, as in the package plan of SubVulpes) and a **plain folder** (the files in the slot layout). A host with its own layout writes a source of its own, in C, or builds a plain folder from it. The SubVulpes source is the first one tested, so SubVulpes works with no glue code.
- API of the library: start, stop, `set_pack`, `set_policy` (a callback that gets the client capabilities and the IP address and returns offer, refuse or ignore), and a log callback.
- A callback table that the server fills: where the server loads its map files from. This is how the server and the client use the same map. In SubVulpes the module gives the folder of the map mod to the level loader.
- The packet entry: the server calls `host_on_packet(bytes, address, port)` for each datagram of the new type, and the module returns the bytes of the answer. The server sends them from its own socket. A function `host_is_overrosa(address, port)` tells the server if a join comes from a client that completed the handshake.
- The module opens a TCP port for the HTTP service (the offer and the downloads). The host sets the port (the default is the game port), with its own speed limit, so a download does not slow the game. It runs on its own thread and does not touch the game state.
- No dependency on the client. The code is portable C: Windows and Linux.

### Where the files come from

The preferred way is an external service, such as a GitHub release. The host server does not carry the traffic, and the download does not touch the game. The Workshop is one possible source, not the only one.

- Each file in the offer can carry a list of addresses (`urls`). The client tries them in order. The last choice is the HTTP service of the game server (the fallback), if the server offers it.
- The client downloads from an address only when its domain is in the list of trusted domains. The default list holds the domains of GitHub (the domain of a release and the domain that it redirects to). The player can edit the list in `config.txt`.
- The client uses HTTPS only for an external address. A redirect counts as a new request: its domain must be in the list too, and a redirect to another domain stops the download. A redirect from GitHub goes to a temporary signed address on another domain (checked in M0: `release-assets.githubusercontent.com` today, `objects.githubusercontent.com` before), so the default list holds both. If a signed address has expired, the client asks the first address again.
- The SHA-256 of the offer decides, not the source. A file from any address is used only when its hash is the hash of the offer.
- A domain that is not in the list is never used without the player. The client asks, for a `required` mod and for an optional mod: "This server wants to download from example.com. Allow this time?" with Yes, No and "add to my trusted list". The client asks once for each domain of the offer, on the consent screen, and lists the mods that use it, so the player answers all of them together. The question shows the domain, so the player knows who will see the address of the player.
- No, for an optional mod, means that the client uses the next source of the file (the server itself, if it offers the file) and skips the mod if there is none. No, for a `required` mod, means the same, and the player cannot join if no source is left. A mod is never dropped without the player seeing it: the consent screen shows what was skipped and why.
- The host can put a mod on any compatible place: a repository release, a file server, a CDN. A host that wants its domain trusted for everyone asks to be added to the default list (a change in the repository), and the player can add it alone.
- The download of an external file never sends the session token, the name or the account of the player. It sends only what the address needs.
- M0 checked which domains a GitHub release uses and tested a real release download with WinHTTP (manual redirects, certificate check by the system). See `protocol.md`, "Downloads from `urls`".

### Cache

- The cache folder is `overrosa/cache/<sha256>`. One file is stored once, however many servers offer it.
- A total limit (default 256 MB) with removal of the oldest unused files.
- A file in the cache is checked again by hash before use.

### Safety

The client parsers were written for files of the game, so they trust the data. A file from a server is not trusted. Example: `loadmodelcsm` reads the counts from the file and does not compare them with the size of the model in work, so a bad file writes past the buffer. M0 read the map readers (`.sbc`, `.sbb`, `.sbl`): they check their counts already, with open items on values, NaN and names. The list is in `security.md`. The server reads the map files too.

Rules for 0.1:

- Hardening comes before the first download. Each parser (`loadmodelcsm`, the PNG path, `loadwav`, and the map readers) checks every count and size against its buffer. A test with bad files must show a clean refusal. The host module and the server use the same hardened readers.
- Limits by default (the start values of SubVulpes): 16 MB for one file, 64 MB for one mod, 256 MB for all mods of one server, 4096 by 4096 pixels for a texture, 30 seconds for a sound. A host can ask for less, never more. M6 measures them with real assets (the ak47 model of the base is 19,928 bytes, so 16 MB is far above a model).
- The client checks the type of each file by its content, and refuses executables, libraries and archives. It refuses a whole mod when one path breaks the path rules.
- A consent screen the first time a server offers files: "This server offers N files (X MB). Use them?" with Yes, No and "always for this server". The default for an unknown server is No until the player says Yes. An approval covers the exact mods that the player saw: the id, the version and the hash of each file. A new mod, a new version, a changed hash or a bigger total asks again. The address of a server is not an identity (a host can change hands), so an approval never covers new content. `overrosa_auto=1` skips the screen, is off by default and the docs warn about it. The limits and the hash checks still apply with it.
- No path from the server touches the file system. The server sends a hash and a slot name. The client builds every path.
- The download is limited in time and in speed of reading. A server that is slow or that sends too much gets dropped.
- A model or a map file that the client cannot load refuses the whole mod, so the client never plays with half a map.

### Trust rules

Assume the worst about every peer, on both sides. The rules follow the usual zero trust rules: all input is hostile, a failure closes the door, and a peer gets the least it needs.

1. **A claim is not a proof.** "I am an OverRosa client" is a claim. The server uses it only to choose what to offer and which policy to apply. It never gives a privilege, it never replaces a check of the server, and it is not an identity or an anti-cheat mark. A vanilla client that lies gets a broken view for itself and nothing more.
2. **No memory across connections.** Every join starts as a vanilla client with no link. The server does not remember that an address, a name or an account used OverRosa before. The link lives only for one connection: it needs the ring and the answer again at each join, and it ends with the disconnect or the timeout. The client does not remember that a server had OverRosa before either: it reads the ring at each join.
3. **Fail closed on danger, be lenient on noise.** A rule that protects memory, files or the server is strict: a bad hash, a bad path, a count that does not fit, a type that does not match. The case is refused and there is no second chance. A network that only loses or delays packets is not an attack, and a legitimate player must not pay for it. For this noise the code is lenient: the ring repeats with each join, a late or repeated packet is ignored with no penalty, a short silence is not a verdict, a download that stops continues from where it was or tries the next source, and an optional mod that fails does not stop the join. The server gives a grace time before it decides that a client is vanilla, and it tells the player why when it refuses. A client that still does not answer correctly after the grace time is treated as a vanilla client, then the server applies its policy. A rejection never bans anyone by itself.
4. **Check every field.** The server reads the answer and the offer request as hostile input: exact sizes, known values, strict JSON with limits on the size, the depth and the number of fields. It keeps its own limits and clamps what the client says. It never trusts the limits or the version that the client declares.
5. **The token is not a login.** The session token links the answer to the HTTP calls of the same connection. The server also checks that the TCP address is the address of the join, limits the calls for each token and ends the token with the connection. The token gives access to the offer and to files by hash, and to nothing else.
6. **The HTTP service is a small hostile surface.** It answers only the paths of the API. It finds a file by hash in an index that the host built before, never by a path of the request. It limits the size of the request, the time, the connections for each address and the speed. It never lists a folder.
7. **"Ready" is not a proof.** The server cannot know if the client really has the files. It uses "ready" only to let the game start for that client. A client that lies only breaks its own view.
8. **The server is hostile too.** The client treats everything from a server as hostile (see "Safety"). A consent never covers content that the player has not seen.
9. **The local disk is not safe.** Another program can change the cache. The client checks a cache file by hash before each use.

Where a security fix goes:

- A fix in code that OverRosa shares with OpenSubRosa (the parsers, the map readers, the packet readers) is made in OpenSubRosa24 first, as a pull request there (with the owner's yes). OverRosa then takes it through `upstream`. The fix must keep every result for a valid file, because the base keeps the vanilla behavior. It only changes what happens with an invalid file.
- Everything that exists only in OverRosa stays here: the handshake, the asset layer, the cache, the consent screen and the host module.

Security review: Claude does it. The review has two passes. The first one comes after M0 and checks the threat model and the list of parsers. The last one is the "security gate" of M7: the parsers, the network service, the cache, the paths and the host module. Nothing ships before the findings are closed or written down with a reason.

### Display

- The screens use the style of the game (its own menu look, buttons and fonts), not a system window.
- The consent screen (text and rules in [consent-screen.md](consent-screen.md)) shows what the server will load: the list of mods with name, version, size and `required` or `optional` (the player can turn an optional mod off), and the total size. When the server also sends the list of its plugins (SubVulpes), the screen shows them under "Server plugins" as information only: name, version and the capabilities they use. The client never downloads or runs a plugin. A server that does not send the list shows nothing there.
- A progress screen while files download, with a Cancel button. Cancel joins the server with the default files if no mod is `required`, and returns to the menu if one is.
- The server list shows nothing new in 0.1. The game cannot tell before the join if a server has files.

## Milestones

### M0. Facts and spec (no code)

Status: **done on 2026-12-01**, with four questions for the owner (`m0-facts.md`, section 8). Results: `m0-facts.md` (items 1 to 5), `protocol.md` (item 6) and `security.md` (item 7, first review pass). A small test script, `tools/ring_ignore_test.py`, is the only code.

1. List every call that loads a file in the client (textures, sounds, models, maps) and mark which ones read untrusted input.
2. Find where the client loads the map and when (at start, or at each new game id). A map swap at join needs a clean reload of the level.
3. Write the slot table from the startup code.
4. Check what `.csm` holds (bones, normals, tangents, texture names) and decide what the converter must write.
5. Read the PNG path, the WAV path and the map readers for the same missing checks as `loadmodelcsm`.
6. Finish `protocol.md`.
7. Write the security list (threat model, parsers, network service, cache, host module) and run the first review pass on it.

### M1. Repository and build

Status: in progress. Steps 1, 2, 3 and 5 are done on the branch `m1-base` (see `base.md`): the base `v0.3.1` is imported, the client is renamed, the smoke scenarios `menus` and `level` pass, `upstream` is set. Open: step 4 (CI) and step 6 (a release zip next to OpenSubRosa).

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
4. Done when the test and the fuzz run pass in CI.
5. Make the fixes for shared code in OpenSubRosa24 first (see "Safety"). M2 can come before the import of M1, so that the tag `overrosa-base` already holds them. If the import comes first, the fixes come in through `upstream`.

Status (2026-12-02): the code is done on the branch `m2-hardening`. Readers: `.csm` model, PNG and zlib, WAV, `.sbl` block, `.sbb` building, `.sbc` city, the file name rule, and the size of the shared image. JPEG, BMP, PSD, HDR and TGA are removed. `badfiles` has 164 checks, the guard build reports no write past an object, and the fuzzer (`tools/fuzz_files.py`) covers the model, PNG, block, building, WAV, name and city readers. The shared fixes go to OpenSubRosa24 in one pull request first. The `badfiles` scenario cannot run on GitHub: the client needs an OpenGL window to reach its main menu, and the runner has none (a try on 2026-12-02 built the client and the guard build, then stopped at the start menu). It stays a local test. The CI builds the smoke targets only. The menus and the level editor match the base client pixel for pixel. Open: a longer fuzz run that starts from real mod files (M6).

### M3. Asset layer without a network

1. The slot table, `asset_open` and `asset_list`. The loaders call them instead of opening a path (about 9 places, see `m0-facts.md`, section 10).
2. A local folder `overrosa/mods/<id>/` with the layout of a mod (see "Mod format"). This gives a way to test the loaders and the reload without a server, and it is how a player uses a mod from the Workshop.
3. Reload of one slot at run time (texture, sound, model), and back to the default.
4. Load of a map from the folder: a clean reload of the level.
5. A smoke scenario: put a changed texture in the folder, join, check the frame.
6. Done when every slot kind loads from the folder and returns to the default.

Status (2026-12-02): steps 1 and 2 are done on the branch `m3-assets`. The layer is `src/common/assets.c`. The final form of the call is `asset_open(game_path)` and `asset_path(game_path)`, not `asset_open(kind, name)`: every caller already holds the game path (`data/block/x.sbl`), and the layer finds the slot from the folder and the extension. A path that names no slot is never replaced. `asset_list(folder, list)` fills a name list: the game names first, then the names that only the mods hold. The tables that the lists fill have a limit (128 file materials), and the list stops there. The active mods come from `overrosa/mods/active.txt` at the start of the client (`asset_mods_set` is the call for the network code of M5). A mod needs `mod.ini` with `id` equal to its folder and `min_api` from 1 to the API of the build, and no `scripts` folder. Loaders that use it: image, sound, model, block, building and city, and the two lists (blocks, materials). The editors still list the buildings of the game folder only. The smoke scenario `assets` has 139 checks and the guard build reports no write past an object.

Update (2026-12-02, branch `m3-models`): the session layer (files by hash from `overrosa/cache/`), the world and cosmetic classes of the slots, and the reload at run time (step 3) are done for textures, sounds and models. The models have a slot table (`src/client/textures/model_slots.c`): the guns, the magazines and the cell phone. A file `model/item_<name>.csm` of a mod replaces the default model, and the default comes back when the mod stops. The default models are built through the same table.

What the model files lack: the `.csm` version 1 holds no texture coordinates, so a loaded model has every triangle at (0, 0). A model with two colors (for example a gun with a wooden part) needs `CSMo` version 2 with a texture coordinate chunk (see `m0-facts.md`, section 4). The local tool `dllmodels` makes sample models from a mod DLL (see `docs/client/smoke.md`). Its output stays out of git until its author allows it.

`CSMo` version 2 is done (chunks for the places, the triangles, the texture coordinates and the shading; `m0-facts.md`, section 4). Step 4 is done for the city: `world_reload_changed` (`src/client/setup/world_reload.c`) loads `data/city.sbc` again when its file changes, and the buildings need nothing because each round reads them. A change in the list of the blocks or of the material pictures cannot be applied at run time, because their numbers are made at the start, so the call reports it (`-1`) and changes nothing. The caller runs it between rounds. The smoke scenario `assets` has 154 checks.

Open: the smoke scenario of step 5 with a frame check (a changed texture or model in the frame), and the rebuild of the block numbers for a changed block list (a new start of the level code).

### MA. Audit of limits and load (after M3)

One audit gives both the real limits of the game and the places where it is slow. Run the game with growing counts (buildings, blocks, materials, textures, sounds, models, items, players, vehicles) and measure each run.

1. **Limits.** Make a `city.sbc` with more and more buildings and run the level scenario on the guard build. The guard names the object that gets a write past its end. The result is a table: each limit, its number, and what happens past it. This includes the crash that testers see with many buildings (the cause is not known yet).
2. **Load.** Profile the server (sampler, bots) and the client (frame time, draw calls, texture uploads, time to the menu). List the largest data objects that are rarely used. The result is a list of the hot places, in order.
3. **Fixes.** Shared simulation code goes to OpenSubRosa24 first, with the gate as proof, and comes in by `upstream`. Code of the client only (render, audio, UI) stays here, with a measure before and after. A change stays only when the measure shows a gain.
4. **Bigger limits.** After the audit, a limit that matters goes up, tables that stand alone become growable (heap, with a capacity that the offer sets), and each raised limit is a capability that the ring negotiates, so a vanilla peer never sees it. New ids on the wire use a variable length number or a name with a table that both sides build at the start of the session.
5. **Dynamic memory.** The goal is that the game has no fixed array that a mod or a server can fill. The plan has three steps. (a) Sort every data object by how the code uses it: an array that code only indexes (textures, models, sounds, item types, materials, block lists, name lists), a table inside a large record with fixed offsets (`Building`, `City`, `BuildingType`, `LevelEditor`), and a table that the network layer sizes by a fixed number of players. (b) Convert the first group with one small helper (a pointer, a capacity and a grow function, with the same index syntax at the call sites), so a table grows when a mod needs more and a hard cap from the offer stops a hostile server. (c) For the second group, split the table out of the record into its own heap block, one record at a time, with the layout test of each record updated. The guard build learns to check the heap tables too, and the audit numbers decide the order. Memory that nobody uses today (for example the 16 MB interior cache) also moves to the heap and shrinks, which helps the 32 bit limit before any 64 bit work.
6. Done when the table of limits and the list of hot places are in `docs/` with numbers, and each fix has its measure.

### M4. Host module and the API

1. `host/`: the pack tool, the library, the service and the policy callback.
2. The protocol: handshake, offer, download. Fix `protocol.md` to the code.
3. Docs for hosts: how to link the library, how to call `host_on_packet`, which ports to open (the game port for UDP, and the HTTP port for TCP).
4. Tests: policy accept, refuse and ignore. A client that is too small for the pack. A required entry that the client cannot load.
5. Done when the service serves a folder and a test client reads the offer.

Status (2026-12-02): done. `docs/host.md` describes the module. The service `overrosa_host.exe` serves a folder and `host_probe.exe` reads the offer and downloads the files (test script `instrumentation/tests/test_host_service.ps1`). The pack tool (item 1): a checker (2026-12-03): `overrosa_pack.exe` runs the rules of the client on each file of a mod folder (`docs/pack.md`). It does not convert glTF or write `files.txt` yet. The host reads a mod folder as it is, and the catalog hashes the files.

### M5. Network client

1. The handshake with its tries, the offer, the download with the checks and the limits, the cache.
2. The consent screen, the progress screen and the message for an incompatible server.
3. Tests against a vanilla server (no TCP), a slow host, a host that sends too much, a bad hash, a wrong size and a host that closes in the middle.
4. Done when the client joins a vanilla server with no delay beyond the handshake tries, and joins a host with a mod and shows the files.
5. Status (2026-12-03): steps 1 and 2 are done, and so are the tabs of the consent screen, the download from the addresses of the offer (`url_fetch.c`, tested on a real GitHub release), the websites screen with `trusted.txt`, `urls.txt` in the host and the Mod Manager (`mod-manager.md`). The branch is `m5-urls` and it depends on the pull request of the tabs. Open: the full test on a real server with a friend, other window sizes, a list of more than 6 mods on the screen, and the vanilla info screen.

### M6. Maps and models end to end

Status (2026-12-03): steps 1 and 2 are done on the branch `m8-server-host`. A mod brings `data/city.sbc`, `data/building/*.sbb` and `data/block/*.sbl`. The game server loads them before it reads its map, the client takes the same files from the offer, and the checks are in `src/common/map_check.c` (`docs/server-host.md`, "The map of a mod"). The scenario `mapgame` plays on a real game server with a map mod. `tools/pack_mod.py` builds the folder of a mod from a source folder and converts models (`docs/pack.md`). Step 3 is done in the part that is a rule: a client without OverRosa is refused on a map server (`test_server_world.py`). A play test with two real clients is the owner step.

1. A map pack: the host serves it, the server loads the same files, the client loads them and the two stay in sync (play test, same positions, same buildings).
2. The converter from `.glb` and `.obj` to `.csm` and a model pack.
3. A play test with two clients, one OverRosa and one without OverRosa. The second must get the `hold` game or a refusal, as the server policy says (the holding game itself belongs to SubVulpes).

### M7. Security gate and release 0.1.0

Status (2026-12-03): step 1 is done as far as the evidence goes (`security.md`, section 9). Step 4 is done: the workflows `ci.yml` and `release.yml` build the server zip, the client zip and the SDK zip (`tools/release/make_sdk_package.ps1`); the data comes from the data releases of OpenSubRosa24. Left for the owner: the real game test with a friend, the release notes and the tag text.

1. The last review pass of the security list. Close each finding or write down why it stays.
2. Full tests, a real game test with a friend, the docs.
3. Release notes in the owner's words. The tag text is the owner's.
4. A client zip like the base, and a host zip.

### Later

- The SubVulpes module that wraps the host library and reads the mods from its `mods/` folder. The core parts (map load from a mod, the holding game, the saved world) are SubVulpes work.
- Install of a Workshop mod from the OverRosa client, and mod addresses (Workshop, GitHub) in the offer.
- The packaging system of the mods (decided 2026-12-03). It comes with the pack tool of M4 (item 1, not built) and it adds three things to the Mod Manager:
  - The options of a mod: a section of `mod.ini` that the author writes. The panel `DETAILS` shows them for the selected mod, and the value that the player picks stays on the disk. A mod with many options can bring its own screen, but that is a script, so it waits for Lua. The simple kinds come first: on or off, a number, and a choice from a list.
  - A description and tags of the mod: two new keys of `mod.ini`. `DETAILS` shows them. The tags are for a filter in the list.
  - A tab `Workshop` in the Mod Manager. It does not work at first, because the Workshop is SubVulpes work. It becomes a real list when the pack source of SubVulpes can give mods to the client.
- Weapon and item models of our own, to replace the local test models that come from a third party DLL (those are internal only and never go in a release or a demo mod).
- Models with bones.
- A 64 bit build, if the audit shows that the memory of 32 bits is a limit. Work: find every pointer stored in an `int`, check each size assert of a record that holds a pointer, build SDL2, OpenAL and Speex for 64 bits, and decide about the float math (the 32 bit build uses x87, a 64 bit build uses SSE, so the last bits of some results change). The clean native client has no lifted code, so it is the first target.
- A Vulkan renderer, only if a profile shows that the client is limited by the OpenGL driver. The first step is a small renderer interface in front of the GL calls (this also helps a 64 bit build and the tests). A run of the OpenGL client on a translation layer (for example Zink) costs no code and shows if Vulkan would help.
- A list of servers with OverRosa support, if the master server lets it.
- New content with new rules (weapons, entities, anything the base game does not have). The 0.1 API carries files for fixed slots only, so it cannot describe a rule. The server must handle a client that does not have the mod in one of two ways: it refuses the client (a `required` mod, or the policy answer REFUSE), or it gives that client a stand-in (for example a base weapon in place of the new one). The stand-in is server work. It needs one fact that the host does not have today: which optional mods the player accepted on the consent screen. The offer request is sent before the consent screen, so it cannot carry that. A second small call from the client after the choice (the list of accepted mod ids, checked against the offer) would give it, and `HostClient` would get the list. Decided 2026-12-03: leave a place for this in the API, and build it when SubVulpes needs it.

## Mod format

OverRosa has its own mod format. It does not depend on SubVulpes, so OverRosa works with any server and any pack source. SubVulpes and its Workshop reach it through an adapter (a pack source), not through a change in the format.

- A mod is a folder. Its manifest is `mod.ini`, with the keys `id`, `name`, `version`, `author`, `license`, `icon` and `min_api` (the lowest OverRosa API that the mod needs). The style is the same as `plugin.ini`, so a tool of SubVulpes can read both.
- The files of the mod sit at their game paths, for example `weapon/ak47.csm` or `texture/desert01.png`.
- A list `files.txt` gives the SHA-256 and the size of each file. The pack tool of the host writes it, and a publisher can write it too.
- The folder `scripts/` is reserved for Lua scripts. The 0.1 client refuses a mod that has it.
- Use with SubVulpes: the pack source of SubVulpes reads an `.svmod` or a Workshop item, finds the mod folder inside it (or maps its manifest to `mod.ini`) and gives it to the module. The Workshop can keep its own manifest and its catalog. A bundle (plugin and mod) gives the module only its mod part.
- Another system writes its own pack source, or builds a plain mod folder.

## Decisions of 2026-12-02

1. **Leaving a server.** When the player leaves a server, the layer of that server goes away and every slot goes back to its default file (or to the local mods that are always on). The demo and the menu use the default game.
2. **Client mods in the answer.** The answer packet (step 3 of "Negotiation") carries a manifest of the client side mods that the player has turned on: for each mod the id, the version and the hash of its file list. The manifest holds only the cosmetic mods (texture, sound, model). The client always sends it. The consent screen shows the list under "YOUR MODS" as information (decided on 2026-12-03: there is no switch to turn the sending off).
3. **The server decides.** The policy callback of the host module gets the manifest. The server can accept all client mods, accept only some (a list of ids or of hashes), or refuse any client mod. A refusal tells the client which mod to turn off, and the client can leave or play without that mod. The server keeps the list of the client mods of each player as long as the connection lasts, and may log it (id, version, hash). It never stores files of the client.
4. **Two kinds of mod, by file.** A mod with a world file (`data/city.sbc`, `data/block`, `data/building`) is a world mod. It counts only when the server offers it and the hash is the same. The client ignores the world files of a local mod on any other server. The other files are cosmetic.
5. **No limit on the servers.** The client joins any server, as the game does. No master server list is required. The protection is on the side of the files: consent for each server, hard limits on size and rate, a quota for the cache, and a local list of servers that the player blocks or trusts.
6. **A debug executable.** The normal build ignores `SR_DEBUGIT`. A second executable has the editors and the model viewer and cannot join a server: it starts the game and the demo only.
7. **Editors.** The editors of the game stay as they are. A map editor from outside writes the formats that the game reads (`.sbb` versions 6 to 10, `.sbl` versions 1 and 2, `.sbc` version 6) into a folder of a mod.
8. **Settings of a mod (decided 2026-12-03).** The mod author gives the options of the mod, not the client. The Mod Manager shows them for the selected mod and the player changes them there. A mod with many options can bring its own screen instead. That screen is a script, so it waits for the Lua system (the `scripts/` folder is refused in 0.1). The options are declared in a section of `mod.ini`. The keys of that section are not decided yet.

## New content

A mod does not only replace files. It can add sounds, textures, models, items and effects that a plugin of the server then uses. This is part of the design from the start, because it decides the shape of the asset layer.

What the client already has: the layer finds a file by its game path, so a new file name resolves like a replaced one (`sound/siren2.wav` from a mod). What it needs on top is a registry for each kind, which gives a new name a number at run time:

| Kind | Table in the game | Used by the base | Free for mods | How a mod adds one |
| --- | --- | --- | --- | --- |
| Sound | 256 buffers | 0 to 46 | 47 to 255 | A file `sound/<name>.wav`. The registry gives the next free buffer. |
| Texture | 4096 | 0 to 847, and fixed entries from 990 to 1010 and 4095 | 1024 to 2047 | A file `texture/<name>.png`. |
| Model | 1024 | 0 to 484 | 485 to 1023 | A file `model/<name>.csm`. |
| Item type | 64 records (256 after the first step of S3) | 27 | 37 | A data file `items/<name>.ini` (see below). The id comes after the base ids, in the order of the offer. |

Rules:

1. **Names have a namespace.** A new asset is named `<mod id>:<name>` in a plugin call, so two mods never take the same name. The number is made from the order of the offer, so the server and every client get the same numbers (as for the blocks). A vanilla client never sees such a number.
2. **An item is data and code apart.** An item type has a record of numbers and a name (price, mass, fire delay, bullet type, ammo, muzzle, grip, size, name) and the files for its look (model, texture, sounds, icon). The record is data. A gun that uses the bullet types and the behavior of the base (a new rifle, a new pistol, a new magazine, a tool with a price and a size) needs no code, only a data file in the mod. The server and the client read the same record, because the shop, the fire delay and the bullets are part of the simulation. A new behavior (an item that changes the screen, a gun with a special rule) is code, so it is a plugin of the server (SubVulpes) plus a client script (later).
3. **A sound that a plugin calls.** The base has no packet that plays a sound by number from the server. A new packet type (from the free types, for OverRosa clients only) carries "play sound N at this place" and "play sound N for you". A vanilla client ignores it. The host module gives the plugin a call such as `play_sound("<mod id>:<name>", place)`.
4. **UI effects.** A plugin may ask the client to show a short text, an icon or a bar, through a small fixed set of widgets (a message on the screen, a bar, an icon). A mod gives the pictures and the text. A free UI (a new layout, a new screen) is Lua on the client, later.
5. **Vanilla clients.** New items change the wire (an item type number above the base range), so a server with such items must refuse or hold a client without OverRosa. The ring and the policy callback already do this (see "Clients without OverRosa"). A sound or a picture alone does not change the wire, and a vanilla client plays without it.
6. **The limits stay.** The number of new assets of one kind has a limit (the table size above), and the offer is refused when it is too large.

Status (2026-12-04): the registries of sounds, textures and models (slice S1) and the packets of a sound and of a widget with their host calls (slice S2) are built. The work after 0.1 follows `modular.md`, which lists what is done and what is missing. The numbers of the table come from `modular-audit.md`.

## Open questions

1. **The handshake packet.** A new UDP packet type that a vanilla server must ignore. M0 tests it with the original server and with the group server, and picks the type byte (the base protocol document lists the unused values). The number of tries and the delay are start values.
2. **Bones in models.** Needs the check of M0.
3. **TCP for the offer and the downloads.** The handshake is UDP, on the game port. The offer and the downloads use HTTP over TCP on a port that the answer names (the game port by default). A host must open that port for TCP. A host that opens only UDP can offer nothing.
6. **Mod format.** The format is neutral (`mod.ini`). The adapter for the Workshop and `.svmod` is SubVulpes work, and the section "Mod format" says how it maps. Check with the SubVulpes side before the format freezes.
7. **Map check on the client.** (Answered in M0.) The client reads `city.sbc` once at start and the buildings at each new game, with a fixed seed and no seed on the wire. A swap of the block files is the large case (`m0-facts.md`, section 2).
9. **HTTPS in the client.** Decided: the client uses WinHTTP, which comes with Windows. It needs no new dependency and uses the certificate store of the system. M0 tests a real download from a GitHub release with it. The Linux and macOS builds are not a goal of 0.1.
10. **The default trusted domains.** (Answered in M0.) `github.com`, `release-assets.githubusercontent.com` and `objects.githubusercontent.com`. The list may grow with the owner's yes.
8. **Saved world.** A different map needs a different saved world. This is SubVulpes work, but the host module must tell the server when a map mod is active.
4. **Consent default.** The plan asks the player the first time. Some players want it off. Check with testers.
5. **Name of the config folder and the executable.** The plan uses `overrosa.exe` and a folder `OverRosa`.
