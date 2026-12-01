# Security list and first review pass

Status: first pass of M0, 2026-12-01. It covers the threat model, the parsers that exist in the base (`v0.3.1` of OpenSubRosa24), the planned network service, the cache and the host module. The second pass is the security gate of M7. The rules behind this list are the "Trust rules" of `plan.md`. The facts behind the parser findings are in `m0-facts.md`.

What "reviewed" means here: the code was read, and a finding is a place where the code or the plan fails a rule. A reader that is not in the list was not read. A finding is not a proof of an exploit. A reader with no finding is not proven safe: M2 fuzzes each one.

## 1. Threat model

| Actor | What it can do | What it wants |
| --- | --- | --- |
| Hostile server | Send any file, any offer, any packet, any text, any URL, at any speed. Hold the join. | Run code on the client, crash it, fill the disk, track the player, show a false text, make the player download from a site it picked |
| Hostile client | Send any join, answer, offer request, HTTP request, in any number. Lie about its version and its files. Reconnect as a new identity. | Crash or slow the server, fill the waiting table, use the server to hit a third host, take a privilege that "OverRosa client" does not give |
| Host on the network (off path) | Send datagrams with a faked source address. Flood. | Use the server as a reflector, fill its tables, break a join of someone else |
| Host on the network (on path) | Read and change the plain UDP and HTTP traffic | Change a file in transit, read the session token |
| Mod author | Publish a mod with hostile files or a hostile `mod.ini` | Same as a hostile server, through a Workshop or a release |
| Web host named in `urls` | Answer any request, redirect, serve slowly, serve a huge file | Same as a hostile server. It also sees the IP address of the player |
| Other program on the player's PC | Change the cache, the settings, the trusted list | Run its file through the client, widen the trusted list |

Assets to protect, in order: the player's PC (memory safety, files, code execution), the server process, the player's identity and address, the disk, the time and the bandwidth of both sides.

What the plan does not defend against: a player who chooses to trust a server and a domain and then plays a mod with a bad idea in it (for example a very loud sound). The client limits size and format. It does not judge content.

## 2. Surface 1: the parsers of the client

Each row is a reader that a hostile server could reach once OverRosa downloads files. The "Now" column says if the reader can be reached today (before OverRosa).

| ID | Reader | Finding | Severity | Now | Fix and milestone |
| --- | --- | --- | --- | --- | --- |
| P1 | `loadmodelcsm` | The three counts come from the file and are not checked. `ModelTemp` holds 8192 vertices and 8192 triangles, so a count above that writes past each array into the next ones and past the structure. The size `count * 3` is an `int` multiplication that can overflow or go negative. The triangle indices are not checked against the vertex count, so the next step (`setupmodel`) reads outside the arrays. | **High** | No (no caller) | Replace it with a reader that checks the file size against the counts, the counts against 8192 (or lower), and every index against the vertex count. Fuzz. M2. **Status: the reader is replaced. The 52 checks of `badfiles` pass (counts, file size, indices, finite floats, names, the real `ak47.csm`). The old reader accepted counts of zero and above the limit, then the process died with a stack error on a huge count. The fuzz run is still open.** |
| P2 | `loadmodelcsm` (format) | The file carries tangents and neighbors that the client can compute. More data from the server means more to check. | Low | No | Compute them in the client and read only positions, triangles and corners. M2 and M3 |
| P3 | PNG reader (`image/png.c`) | The size limit is 2^24 for each side and 1 GB in total, far above the plan (4096 and 16 MB for a file). A small file can ask for a large allocation. The limit of the zlib output against the size that the header promises was not read. The palette index is not checked against the palette size (reads inside the 256 entry buffer, so a wrong color and not a memory write). | Medium | Yes (the textures in `texture/` and the material files are read) | Check the size of the image against the offer limit before the decode. Check that the zlib output cannot pass the expected size. M2 |
| P4 | `stbi_load` | The loader tries JPEG, PNG, BMP, PSD, HDR, registered loaders and TGA, by content. The slot table says PNG only. The other readers are large and come from `stb_image`, which has a history of memory defects in the less common formats (PSD, HDR, GIF, TGA). A hostile file named `.png` can be a PSD. | **High** | Yes, as a local file | The client checks the PNG signature (8 bytes) before it calls the loader, and calls the PNG path only. A file of another type is refused. M2. **Status: `load_png_limited` (`src/client/image/load_limited.c`) takes PNG only, reads the size from the header and checks it before the decode. 18 checks of `badfiles` pass. Nothing calls it yet: the asset layer of M3 must use it for every image that comes from outside. The fuzz run is still open.** |
| P5 | WAV (`audio/wav.c`) | `SDL_LoadWAV_RW` parses the file. The loader checks only "mono". The length, the sample rate and the format are not limited, so a file can be very long or use a rate that stops the audio. The limit of 30 seconds in the plan does not exist in the code. | Medium | Yes (local files) | Read the RIFF header first, check the format (PCM, 8 or 16 bit, mono), the rate and the length before the load. Keep SDL up to date (2.32.10 in the base). M2 |
| P6 | `.sbb` building (`building_load`) | The header and the counts are checked, the cell reads are not checked one by one, and the **values are not checked**. The code that uses a cell value as an index into a table was not read. | **High until read** | Yes | Read every use site of `outer`, `inner`, the wall and texture fields, and check each index at the reader or at the use. Fuzz. M2 |
| P7 | `.sbl` block (`loadblock`) | Counts and reads are checked. The floats are not checked for NaN or infinity. A NaN in a surface can reach the mesh code and the collision code. Not read past the reader. | Medium | Yes | Reject a non finite float at the reader. Fuzz with NaN. M2 |
| P8 | `.sbc` city (`leveleditor_load`) | The reader is the best of the set: one read, every range checked, exact size, copy at the end. The record fields (tiles, building names, turns) are not checked after the copy. A building name goes to `building_load` (P9). The tile values choose a block (`g_blocklist.edge[mask]`, `slab[kind - 2]`, `fence[kind - 8]`): the kinds are bounded by the code, which was read for the lines in `createlevel` and looks safe. | Medium | Yes | Fuzz. Check the `turns` and the position fields of a building record. M2 |
| P9 | Name rule in `building_load` and `loadblock` | The rule refuses `/`, `\` and `..` and a length of 64. It accepts `:` (a stream name on NTFS), `*`, `?`, control characters, and the reserved device names (`con`, `nul`, `aux`, `com1`) with a `.sbb` or `.sbl` suffix. The plan rule is letters, digits and underscore. A name in `city.sbc` or in an `.sbb` is data from the server. | Medium | Yes | One whitelist function for every name that comes from a file or a packet. Fix in OpenSubRosa24 first (PR). M2 |
| P10 | Shader loader (`render/source.c`) | It loads GLSL source from `shader/`. The driver compiles it. | **High if it is ever a slot** | Yes, as a local file | A rule, not a code change: shaders are never in the slot table and the client never loads a shader from a mod. A test checks that a path under `shader/` is refused. M3 |
| P11 | Text from the server | The mod name, the reason, the plugin list and every JSON string are shown on the consent screen. Control characters, bidirectional marks and very long lines can fake a different text. | Medium | New code | Cut, and remove control and bidirectional characters, before the text is drawn. Show the id and the domain next to a name. M4 |

### Findings of the first fuzz run (M2): the PNG and the zlib reader

The fuzzer (`tools/fuzz_files.py`, scenario `fuzzfiles`) found these in less than a minute. All are fixed. The valid files of the game decode as before.

| ID | Finding | Severity | Fix |
| --- | --- | --- | --- |
| Z1 | `compute_huffman_codes`: the repeat code 16 as the first code read `sizes[-1]` (a stack byte). The value then indexed `frequency[17]` in `zbuild_huffman`: a write outside the stack array. | **High** | The repeat code 16 at index 0 is refused, the repeat may not pass the declared total, and every code length above 15 is refused. |
| Z2 | The checks of the decoder were `_wassert`. A hostile stream with a bad code tree killed the client. | Medium | Each one returns a failure. |
| Z3 | The output buffer grew with no limit, and the growth loop could go on for ever. A small file could ask for gigabytes (a zip bomb), and the 16 MB limit of the header did not reach it. | **High** | `zlib_set_output_limit`: `load_png_limited` sets the most that the header allows. The growth loop is bounded. |
| Z4 | The length symbols 286 and 287 and the distance symbols 30 and 31 were accepted. A distance of 0 copied bytes that were not written yet (heap contents into the image). | Medium | They are refused. |
| Z5 | In memory mode `stbi_skip`, `stbi_getn` and the copy of an IDAT chunk had no bounds. A chunk length above 2 GB moved the cursor backwards (a hang or a wild read), and `used + length` could wrap, which wrote past the buffer. | **High** | The cursor stops at the end. A chunk is at most 2^31 - 1 bytes, the compressed data at most 256 MB, the sum is checked before it is added, and a chunk longer than the rest of the buffer is refused. |

Tests: `badfiles` has 23 cases for the PNG reader (5 of them for the chunk lengths). The fuzz run of 2 workers for 20 minutes made about 86,000 cases with no crash, no hang and no guard. This is not a proof: the fuzzer changes bytes and does not follow the coverage. The next run starts from the real textures of the mods that the milestone M6 collects.

The pixels of the game screens are the same as before the fixes (the `menus` scenario compared with the build of OpenSubRosa: 0.0 percent of different pixels, except the title of the main menu, which says OverRosa now).

## 3. Surface 2: the network

| ID | Item | Finding | Severity | Fix and milestone |
| --- | --- | --- | --- | --- |
| N1 | The ring (UDP) | A ring goes to the source address of a join. A faked source makes the server send to a third host. The ring has 21 bytes and the join has 46, so the factor is below 1 and a reflection gives no gain. The limit of rings for each address stays, to protect the third host from a flood of joins. | Low | Rule is in `protocol.md`. Test with a flood. M5 |
| N2 | The answer (UDP) | A guess of the number and the token (12 random bytes) needs about 2^96 tries. The token must come from a secure random source, not from the game `rand`. | Medium if the source is weak | The host module uses the operating system source (`BCryptGenRandom`). M5 |
| N3 | The waiting table | A flood of joins from many addresses fills the table. The plan says the oldest entries go first. A flood can then push out a real player who waits. | Medium | Limit by address and by network block. Drop the oldest of the same block first. Test. M5 |
| N4 | Type 0x40 and 0x41 on the original servers | A vanilla server must ignore them. Tested on 2026-12-01 for the original 024d server and the OpenSubRosa server: no reply, no crash, queries still answered. | Done | `tools/ring_ignore_test.py` |
| N5 | HTTP service | New code, open to the Internet on a TCP port. Slowloris, large headers, request smuggling, path tricks, many connections. | **High** (new surface) | The plan rules (small, exact paths, no folder list, find by hash in an index, limits on size, time, connections and speed). Use a minimal parser with fixed buffers. Fuzz the parser. Test with a slow client. M5 |
| N6 | The session token | The token links the answer to the HTTP calls. A token seen on the network can be used from another host. The server checks the TCP address against the join address. Behind a NAT or a VPN the two addresses can differ for a legitimate player. | Medium | Check the address, and be lenient with a different source port and with the same address block. The token ends with the connection. M5 |
| N7 | JSON | Strict parser with limits: size (16 KB request, 256 KB offer), depth (at most 8), number of fields and array items, string length. No duplicate keys. Numbers are range checked. | **High** if the parser is loose | Write one small parser for both sides, with a test set of bad inputs. M4 and M5 |
| N8 | `urls` | The server tells the client where to download. Risks: a plain `http` address, an IP literal, `localhost`, a private address, a very long address, a redirect to another domain, a redirect to `http`. | **High** | HTTPS only, with the certificate check of the system, no certificate error override. The host name must be in the trusted list, and the list is names only. Refuse IP literals, `localhost` and names that resolve to a private or loopback address (a check after the name lookup). Each redirect is a new request that follows the same rules, at most 3 hops. Send no cookie, no token, no player name. M6 |
| N9 | The trusted list | A mod can ask for a new domain. The player says yes once. The default list holds the GitHub release domains. | Medium | The list is a text file in the config, with one domain for each line. Another program on the PC can edit it, which is the same level as the cache (L2). Show the domain on the question. M4 and M6 |
| N10 | Download limits | A server or a web host that sends a very large or a very slow file. | Medium | Read at most `size + 1` bytes, a time limit for the whole download and a limit for the time without data, a limit for the number of files. Stop on the first violation. M6 |
| N11 | A downgrade of the trust | A hostile server offers a mod, the player says "always for this server", and the server later offers other files. | Medium | The approval covers the exact ids, versions and hashes (plan, "Safety"). Anything new asks again. M4 |

## 4. Surface 3: the disk

| ID | Item | Finding | Severity | Fix and milestone |
| --- | --- | --- | --- | --- |
| L1 | Paths | The server sends a slot name and a hash. The client builds every path. A mod folder `overrosa/mods/<id>/` uses an id from the offer. | **High** if the id builds a path | The id passes the same whitelist as the names (letters, digits, `.`, `-` and `_`, no leading dot, at most 64), and the client does not use it to build a path at all: it uses the hash for the cache and a counter for the folders. M3 |
| L2 | The cache | Another program can change a file in `overrosa/cache/`. The client checks the hash before each use. The hash check costs time on each start. | Medium | Check at the first use in each run, and at each use of a model or a map file (the larger parsers). Keep the check on all files by default. M3 |
| L3 | Disk space | A server that offers 256 MB for each of many servers fills the disk. | Medium | A total limit of the cache (256 MB default) with the removal of the oldest unused file. Refuse to start a download when the free space is below the size plus a reserve. M3 |
| L4 | Windows names | Reserved names, trailing dots and spaces, long paths, case, 8.3 names, alternate data streams. | Medium | The cache path is `<sha256 hex>` only, so no name from the server touches the file system. The map folder uses the whitelist and a prefix. M3 |
| L5 | `overrosa_auto=1` | It skips the consent screen. A hostile server then loads its files with no question. | Medium | Off by default. The docs say what it does. The limits and the hash checks stay. A setting that only a person can make: the server cannot send it, and the client never sets it from a packet or a file of a mod. M4 |
| L6 | Archives | The wire carries files one by one, so there is no archive to unpack. A mod from the Workshop (a `.svmod`) is unpacked by the pack tool on the host, not by the client. | Low | The client never unpacks an archive. The pack tool refuses links, absolute paths and `..`. M7 |

## 5. Surface 4: the host module (server side)

| ID | Item | Finding | Severity | Fix and milestone |
| --- | --- | --- | --- | --- |
| H1 | `host_on_packet` | It gets a datagram from the network and a source address from the game server. It must treat both as hostile. A short or long datagram, a wrong size, an unknown `api`: no reaction. | **High** (new input path) | Exact size checks, no allocation that depends on the datagram. Fuzz. M5 |
| H2 | The policy callback | The host gets "allow", "refuse" or "hold" from the game server. A wrong answer must fail closed: no answer in time means "hold" and then the vanilla rule of the server. | Medium | Time limit on the callback. M5 |
| H3 | The thread | The HTTP service runs on its own thread and must not touch the game state. | Medium | The thread has no pointer to the game state, only to the index of files. The index is built before the thread starts and is read only. M5 |
| H4 | The index of files | The host finds a file by hash in an index. A request with any other form gets 404. The index holds the hash, the size and a path that the pack tool built. | Medium | The request never reaches a path. The pack tool checks that each path is inside the pack folder (real path check, links refused). M5 |
| H5 | The pack tool | It reads a folder from a mod author or from the Workshop. It hashes, converts models and checks the map. It runs the same parsers as the client (the hardened ones). | **High** | Run the hardened parsers. A file that fails refuses the whole mod. Never run a script from a mod in 0.1 (`scripts/` is reserved and refused). M5 |
| H6 | The map files of the server | The server loads the same map files. A bad map file crashes the server at the start of a round. | Medium | The pack tool runs the readers on each map file before it offers the mod. The server runs them at load. M2 |
| H7 | A client that cheats with its own files | A client with a different map or model files sees a different world. The simulation is on the server, and the protocol carries no hash of the level, so a client with different files desyncs. It gains nothing the server does not already decide. | Low | None needed. The "ready" signal is not a proof (Trust rule 7). Check in M5 that the server simulation never uses a client file. |

## 6. First review pass: results

- The three **map readers** are in much better shape than the plan feared. They check their counts, and a bad file leaves the old data. The open items are the building cell values (P6), the NaN values (P7) and the name rule (P9).
- The **model reader** is the one real defect (P1). It has no caller today, so it is latent. It must be replaced before the first download of a model.
- The **image path** is the largest surface (P3, P4): the stb readers for other formats are reachable by a file with a wrong name. This one can be closed in a small change (check the signature, call only the PNG reader) and it is a fix for OpenSubRosa24 too.
- The **name rule** (P9) is a fix for OpenSubRosa24 that should go first.
- The **network surface** is all new code (N1 to N11, H1 to H7). The plan rules are right. They need tests, listed in the milestones.
- **Order of work** that follows: P9, P4 and P1 (small and shared, go to OpenSubRosa24 as pull requests), then P3 and P5 (limits), then P6, P7, P8 (read the use sites, fuzz). Nothing downloads before M2 is done.

## 7. Items the first pass did not cover

- The use sites of the values that the map readers load (P6, P8). M2 reads them.
- The JPEG, BMP, TGA, PSD and HDR readers. They are reachable only until P4 is closed. After P4 the client does not call them on a file from a server. They stay in the base for the files of the game.
- `SDL_LoadWAV_RW` and OpenAL: the code is outside this repository. Keep both up to date, and limit the input (P5).
- The build: compiler flags (`/GS`, `/DYNAMICBASE`, `/NXCOMPAT`, `/guard:cf`) of the native client. M1.
- The Workshop and the `.svmod` format on the SubVulpes side.
- The second pass of M7 repeats this list against the real code.
