# Modular content: the plan after 0.1

Status: 2026-12-13. S1, S2, S2b, the first parts of S3 and S4, the first part of S5 (custom bodies) and steps 1 to 3 of S5b are built. The table in section 4 has the state of each slice. The rest is a plan. The owner decisions of 2026-12-09 (D1 to D7) are in section 9. The owner decides the open questions of section 9 before the work on a slice starts.

## 1. The goal

OverRosa 0.1 replaces files. A mod can swap a sound, a texture, a model or a map, but only at a slot that the client already knows. The goal of this plan: a mod adds things that the game does not support today. These are items, weapons, vehicles and other entities, with their sounds, pictures and models.

The game builds all of these from code. So the plan has two kinds of work:

- **Content by data.** The game already has the rules. A mod gives numbers and files. Example: a new gun that fires the bullets of the base game, a new car with the physics of the base game.
- **Content by code.** The thing needs a rule that the game does not have. Example: a gun with a new effect, an entity with its own behavior. A data file cannot say this. It needs a plugin of the server (SubVulpes) and, for the screen, a client script (later).

This plan builds the first kind fully. For the second kind it builds the way to connect: a plugin of the server calls the data that a mod brings, and a script of the mod (section 8) adds new rules and new types.

Two kinds of server use the same system:

- **A compatible server.** It adds things on top: other models, textures and sounds, a welcome, a widget. A vanilla client still plays, with the base files. Where a mod changes more, a bridge can keep the vanilla client in: a stand-in (S7) gives it a base gun or a base car in place of the new one.
- **A server of its own kind.** It changes the game as much as it wants, like a mode of Garry's Mod: police, new character models, many new weapons, new vehicles, a new UI and new rules. A vanilla client cannot play there, so the host refuses or holds it. This is allowed. Every client in the game has the same mods, so they all play the same game.

Section 4 lists what each slice can and cannot do.

## 2. What the code has today

Checked in the code on 2026-12-04:

- The asset layer finds a file by its game path (`asset_core.c`). A new file name resolves like a replaced one. Name lists exist only for the world slots (blocks, buildings, materials), through `asset_core_add_names`.
- Sounds, textures and models have fixed names (`asset_slots.c`). A model slot is a row of code (`model_slots.c`) with a name, an item and a builder. A new model name has no row.
- Tables of the game: 256 sound buffers, 4096 textures, 64 item types (0x198 bytes each, 27 used by the base), 128 object types (0x828c bytes each), 1024 objects, 256 city object types (doors, elevators), 512 human looks.
- **The item table.** In the original layout it shares its memory with the packet workspace and the kick list of the server (`SrPacketWorkspace` in `sr_storage_types.h`). The native client and the native server now hold it in its own array of `CONTENT_ITEM_TYPES` records, and the kick list of the server in its own array (`modular-audit.md`, "Item types"). Each record has one `fits_in` entry for each type, so the cost grows with the square of the size.
- **The limits of the world.** Buildings, streets, objects of the city and the tables of the network keep their original size. `world-limits.md` lists them, with the crash that many buildings caused and what a higher limit needs.
- **Vehicles are data in the making.** An object type is a set of particles, bonds, faces and wheels, plus a header (name, price, mass, power). The code builds each type at start with helpers (`objecttype_addparticle`, `objecttype_addbond`, `objecttype_addface`, `objecttype_addwheel`, `setupobjecttypeweight`). The cars use a shared builder with parameters (`setup_car16` and a record `Car16`). A car has at most 64 particles, 32 wheels and 16 driven wheels. The engine has three kinds of state: car (1), helicopter (2), train car (3).
- The server and the client run the same game code (`src/game`). Both build the same tables from the same setups. A new type must give the same table on both sides, or the simulation drifts.
- The wire carries an object type number and an item type number. It carries no definition. A new type of UDP packet is free, and a vanilla client ignores it (`protocol.md`).

## 3. Rules for every slice

1. **Names have a namespace.** A new asset is `<mod id>:<name>`. Two mods never take the same name.
2. **The number comes from the offer order.** The server and every client sort the mods in the order of the offer and give numbers in that order, so both sides get the same number. A vanilla client never sees a new number.
3. **A mod holds data and scripts, never native code.** A script is Lua text that runs in the sandbox of section 8, on the server and on the client. No DLL, no executable, no bytecode. The folder `scripts/` stays refused until S8 is built.
4. **Limits.** A kind has a limit of free slots (the table size minus the base use). An offer over the limit is refused as a whole.
5. **The shared file rules stay.** A new kind of file gets its rule in `src/common` first. The host, the pack tool and the client use it. A rule checks counts, ranges and finite numbers. For physics it also checks that the values are in the range where the solver is stable.
6. **The mods decide if a vanilla client can play.** A cosmetic mod (files, widgets, sounds) keeps the vanilla client in. A mod that alters the simulation (items, vehicles, maps, a script of the simulation) refuses or holds it, unless the server gives a bridge (a stand-in, S7). The host knows the kind of each mod from its content, so the owner of the server does not have to say it. A held vanilla client gets the hold screen that tells the player where to download the client (D3). This behavior stays. The text of that screen is not decided.
7. **A server turns it on.** In SubVulpes, one option, "OverRosa compatibility", is off by default. When it is off, the server runs the host with no mod, sends no OverRosa packet and shows nothing new in the launcher. When it is on, the server runs the host, and the launcher shows the new parts (the mod list, the host policy, the map notice). Every call and packet from S2 on sits behind this option. The host library has its own switch (`host.ini` and the mod folder), so a server that is not SubVulpes can do the same.
8. **A hostile file must not break the simulation.** A server owner picks the mods, but a hostile server can send a file to a client. The client checks every record before it enters a table. A record that fails leaves the whole mod out.
9. **The client can resync.** The server is the authority for items and inventories (S3) and for what each client sees (S7). When a client asks, or when the server or the client finds a mismatch, the server sends the full state again: the item types in use and the inventory of the player. A mod or a plugin can also send the full state itself through the same call. A resync never changes the state of the server. It only replaces the copy of the client.
10. **Every limit has a name in one file.** Every table size, budget and count limit is a named constant in `src/common/content_limits.h` (D4). The name is not `limits.h`, because that name hides the standard header. The host, the pack tool, the client, the server and the benchmark tool read the same constants. No limit is a bare number in the code. A change of a limit is a change of one line, then a build and the tests.

## 4. The slices

| Slice | What it adds | Vanilla client | Needs SubVulpes | Built | Missing |
| --- | --- | --- | --- | --- | --- |
| S1 | Registries for sounds, textures, models and human looks | Plays as before | No | All | Nothing |
| S2 | Presentation API: sounds and HUD widgets | Ignores the packets | Yes, to call them | All | Nothing |
| S2b | Presentation API: effects, entity looks, camera, tint, sky, marker, tags and text | Ignores the packets | Yes | All (2026-12-10) | Nothing |
| S3 | Items and weapons as data (`items/<file>.ini`, or `content/` with `type=item`) | Refused or held | Yes, for the shop and rules | Records, catalog, table, draw, bullets, shop labels, `fits_in`, tests of the simulation | A smoke scenario that buys and fires (optional). A new behavior is a script (S8) |
| S4 | Cars from templates (`content/<file>.ini`, `type=vehicle`) | Refused or held | Yes, to spawn and sell | Records, catalog, table, models, car market, traffic; bases: 7 cars, van, minivan, truck, trailer; custom bodies; the drop test (`overrosa_drop`) | Nothing planned. Behavior of a car is a script (S8) |
| S5 | Generic objects as data: props and custom vehicles | Refused or held | Yes | Custom bodies in `content/` (`base=custom`, 2026-12-11), the drop test | Nothing planned. The generic file format of the first idea is not needed |
| S5b | Map formats with chunks: roles, shops, anchors, props and meta | Refused or held | Yes | Steps 1 to 3 | See S5b |
| S5c | Models with bones and animation (first release: steps 1 and 2, owner 2026-12-15) | Refused or held | Yes | Plan, prior art, and the rules of the chunks SKEL, SKIN and CLIP in `media_check` (layouts in `media_check.h`, 30 tests), the converter `tools/skin_convert.py` (GLB and VRM, bone maps, parts with one skeleton, 9 tests), `tools/skin_report.py` (weights and pose error, tested on a real VRM), `tools/skin_retarget.py` and `tools/skin_fit.py` (the rule of the offsets, the scale to the legs of the game and the optional bake of the pose, 14 tests) `src/common/skin_pose.c` (the pose rule in C, tested against the Python reference), and the client draw `src/client/textures/skin_body.c`: a real VRM avatar (6 parts, 128 joints) draws in the game with its texture, posed by the 15 bones (capture with the scenario `skinbody`, body name in `SR_SKIN_BODY`, until S5d lets a server choose). Each part must pass `tools/skin_fit.py --scale auto` first: the converter output has the size of the source (height 1.0 here), and the client draws the file as it is, so without the fit the body is half the size of the human of the game. The file `model/<name>.ini` sets `first_person` (hidden, full, or a list of arms, legs, torso, head), `hands` (none, fit, follow) and `shoulder` (0 to 1, the part of the turn of an arm that a clavicle joint follows, default 0.3). In first person the shadow comes from a whole hidden body. `tools/skin_draw.py` draws a model offline in a pose (rest or arms up), colored by group, with linear or dual quaternion skinning. The skin of the arm showed through the sleeve when the arm went up (the skin and the cloth follow slightly different weights). Cures, all in the tools: `skin_fit.py --repair-arms` moves weight of torso cloth to the arm joints, `skin_shrink.py` pulls covered skin inward, and `skin_hide.py` writes the chunk HIDE (one byte for each triangle, the cloth part that covers it) so the client does not draw the covered skin. Taking a part off with `unworn=N` in the `.ini` brings the skin back. The shadow comes from a whole hidden body for each human whenever a part has HIDE. The size of a skinned model is limited to 8 units along an axis (`MEDIA_SKIN_MAX_EXTENT`). Skinning can be `dual` (dual quaternion). Clips on props (step 2): a model with a skeleton, a skin and a clip named `idle` moves by it, in any place that the game draws the model (`skin_clip.c` samples the clip, `prop_clips.c` writes the pose). All users of a model slot show the same pose. A state for a moving thing (a door that opens when a player is near) is not built. Spring bones (chunk `SPRG`, `skin_spring.c`): the check and the verlet step are built and tested (VRM model: stiffness, drag, gravity, fixed length). The client runs the chains of the body of each human in `skin_body.c` (the pose is in world space, so a human that moves leaves the hair behind). `tools/skin_spring.py` reads VRM 0.x bone groups, `VRMC_springBone` and the VRM colliders (spheres and capsules, fixed to joints) and writes the chunk into converted parts (every chain is taken with its numbers; a file of the person who makes the model, `--file springs.ini`, tunes it with `[rule WORD]` sections, and the tool has no rule of its own, because a name that fits one model fits no other). A model that is not VRM gives its chains and colliders in the same file (`[chain]` and `[collider]` sections: chains by root or by a list of nodes, colliders by node, offset and radius; the format is in `skin_convert.spring_file_roots`). The chains hit the colliders and a floor under the feet. A joint that is inside a collider at rest (a tail that starts inside the hips) does not hit that collider. A segment turns at most 70 degrees from its rest direction, as the pivot holds it, so a tail in front of a body that walks back or hair in a jump swings to the side and does not fold through the body. A `[rule WORD]` section can add a `[collider NAME]` of the file (the collider of a piece of clothing) with `colliders = NAME`. The smoke script `springs_walk.txt` (steps `keys`, `look`, `view third`) walks, jumps and lands in the Demo, seen from the side. Later idea (owner, 2026-12-15): a window tool or a Blender add on to draw the chains and the colliders and write that file. Up to 64 chains of up to 16 joints. Not built: colliders of the clothes that the tool finds by itself (the VRM has only body colliders, so the maker of the model adds the colliders of a skirt in the file), a fork in a chain (the other branch follows its parent), spring bones on props. Emotes for a human must move the hitbox (owner 2026-12-15): they are a clip as the target of the muscles, run by the server too, and need the clip number and the time in the state packet (step 3, layout to the owner first). A visual only emote is not planned, because a hitbox that does not follow the picture is not fair. Close views: the scenarios `aimup` and `shoulder` of `tools/smoke` (steps `look`, `aim`, `view`, `sweep`, `freecam`) Found by play (2026-12-15) and fixed: the colliders of `tools/skin_spring.py` were in the size of the conversion while `skin_fit.py` had scaled the parts (1.989 times for the DS avatar), so the spheres were half size and too near the joint and hair went through the body. The tool now reads the size of the parts and scales the colliders. A joint that starts inside a collider (hair on a head) now stays no deeper than it was (`SPRING_DEPTH_KEEP`), and does not ignore the sphere. A frame with less time than a step (the rounding of a clock) still runs the step, a frame with no step does not move the chain, and a slow frame with several steps moves the pivot in parts, so a slow frame does not look like a strong wind. The option `SR_SPRING_LOG=1` writes `spring_log.csv` in the client (time of the frame, steps, joints inside a collider, speed of the hips) to look at a real game. Open: the skirt does not bend with the legs when the player looks far down (it is the same with the spring bones off, so it comes from the weights of the cloth and the pose of the torso), when the player looks up, the bangs fall back on the head, hit the small head sphere (the VRM gives 0.082) and bounce between the collider and the length, so only the forehead shows (owner, 2026-12-15; to try: a larger head sphere and less gravity for the bangs in the file of the maker, then a push out that does not fight the length), and the check with the log in a real game. Tools of the smoke client: steps `mark`, `record start N` and `record stop`, `hold`, `leave editor`, and `springs_spin`, `springs_pitch` and `springs_editor` (a light world, with `SR_DEBUGIT=1`); the options `--crop`, `--keep-bmp` of `tools/smoke_script.py` and `--parts`, `--fps`, `--pad` of `tools/make_storyboard.py`. A smoke run sets `SR_SEED` and `SR_FIXED_FRAME_MS`, so the seed, the clock of the props and the clock of the ticks are fixed (one tick for each frame). Two runs of one script were not the same before the clock of the ticks was fixed (0 of 411 pictures the same), and the check after the fix is not done. A replay system would also need the input of each tick. | The choice of the body by the server (S5d), a human of the server with `look` parts, props with clips, the spring bones (later) |
| S5d | Body size and hitbox of humans (three hit modes: base, model, manual; owner 2026-12-15) | Refused or held | Yes | The record `type=body` (model, `hit_mode`, `hit<n>`, `unworn`, `first_person`, `hands`, `shoulder`), one body for the whole server, no packet change. The chunk `HITS` and `tools/skin_hits.py`. The hit radii of the game are a table (`collide.c`). `pack_mod` takes `items/` and `content/` | A body for each human (needs the state packet, owner review of the layout), `scale`, `size<n>` and `mass<n>` (the bone tree of the game changes with them), the groups of level 4, the check of the extent of the body |
| S6 | Options, description and tags in `mod.ini`, and a Workshop tab | Not affected | No | Nothing | Everything |
| S6b | An example mod, the preview mode and the test room of OverRosa | Not affected | No | Nothing | Everything |
| S7 | The accepted mods and the stand-in: `fallback=`, `host_stand_in`, the hook of SubVulpes | Keeps playing where each new thing has a stand-in | Yes, for the hook | Nothing | Everything. It lets a vanilla client play with a mod that changes the simulation |
| S8 | Scripts: all the code of a mod that runs outside the server is Lua in a sandbox. It reuses the Lua runtime of SubVulpes (section 8) | Refused or held, except a mod with a UI script only | Yes | Design only | Everything |
| S9 | The SDK for a person and for an AI | Not affected | No | `model_split --list/--skip/--settings`, `dds_encode`, `pack_mod` | The one command, the JSON output, the schemas, the MCP server |
| S10 | A tool for modders (a window of its own, over the SDK of S9) | Not affected | No | Look and structure decided | Everything. After S9 |
| S11 | The compatibility pipeline: OpenSubRosa, OverRosa and SubVulpes move together and nothing breaks | Not affected | Yes, for the conformance run | Gate, API snapshot, packet golden bytes, delta list, sync check, base patches, anchor | The build in base mode, the conformance kit for SubVulpes |
| S12 | Texts of the game as data: names of weapons, items and other things, and companies | Refused or held | Yes | Idea only (2026-12-14) | Everything |
| S13 | Speed: the game is slow on a good PC too (owner, 2026-12-15) | Not affected | No | Frame log (`SR_FRAME_LOG=1`, `frame_log.c`, `tools/frame_stats.py`), zones for the tick, the physics and the bond solver, hash of the physical state (`SR_PHYS_HASH=1`), `tools/cpu_load.py`, scripts `perf_editor.txt` and `perf_demo.txt`. The bond solver reads only the slots in use (35 ms to 2.4 ms for 5 ticks, same physics: 379 of 379 frames with the same hash). | The draw (`raycast` is half of it), a bigger scene (cars, humans, bots), the GPU with a screen share on, the options for a weak device |

The status table is the one place that says what is built. Update it in the same commit as the work. Details of a slice go in its section below, and a note that is no longer true goes to `docs/modular-history.md` or is deleted.

### S1. Registries

Status: built. Sounds use 47 to `CONTENT_SOUND_TABLE`, pictures `CONTENT_TEXTURE_FIRST` to `CONTENT_TEXTURE_REGISTRY_END`, models 485 to `CONTENT_MODEL_REGISTRY_END` (the tables hold more: the slots of the humans above the base) (`modular-audit.md`; every table size is in `content_limits.h`). A new human look is a picture of the texture registry: the table of looks has one entry for each human and no free entry. Tests: `test_registry` (the numbers), `test_assets` (the local mods and a session), the smoke scenarios `assets` (load, reload and empty for each kind) and `modregistry`.

- One registry for each kind: sound, texture, model, human look. A registry maps `<mod id>:<name>` to a number and loads the file once.
- The sound registry uses the free buffers of the 256. The texture registry uses the free entries of the 4096. The model registry needs a table, because models are code today (`model_slots.c`): add a second table for models that come from a file only.
- A reload by number: when the active mods change, load again only the files whose path changed. The base code does this for the model slots.
- Test: a mod with a new sound and a new texture. A test program asks the registry for the number. A smoke scenario checks that the file loads and that the number is the same on a second run.
- Risk: the code may use some texture entries by a fixed index. Read every user of `cl_data_texture` before the first change.

### S2. Presentation API

The server sends generic primitives, and the client only draws them. The client never runs a rule of the game for them. The primitives:

- play a sound at a place, or to a player,
- spawn a particle or an effect by name (S2b),
- set the model or the texture of an entity by registry name (S2b),
- HUD widgets: a message, a bar, an icon,
- camera effects: shake and fade (S2b).

Every packet has an exact size, a budget for each client and each second, and a fuzz target. Start values of the budget: 20 sounds and 8 widgets in one second. The host does not make a packet above the budget, and the client ignores a packet above it. We will measure these values in real games.

Status: built for the sounds and the widgets. Types 0x42 (a sound at a place), 0x43 (a sound to the player) and 0x44 (a widget: a message, a bar or an icon in one of 4 slots), see `protocol.md`. Tests: `test_host_proto` (the readers, the writers and the host calls, with the numbers of the client), `test_join_flow` (the flag of the answer), the fuzz target `wire` of `tools/overfuzz.ps1`, `tools/ring_ignore_test.py` (the original server and the OpenSubRosa server ignore the three types) and the smoke scenario `modregistry`. Two limits stay, both safe. First, the host sends a packet for an optional mod also to a client that did not take the mod: the client ignores it, and S7 removes it. Second, after a reload of the catalog a client in the game gets no packet until it joins again: the client never gets a packet that the new catalog does not name, so this fails closed.

- Two OverRosa packet types from the free ones: "play sound N at this place" and "play sound N to this player". One more for a short UI widget (a message, a bar, an icon) with a fixed set of widgets.
- The host gives the server a call such as `host_play_sound(client, "<mod id>:<name>", place)`. The host sends the packet only to clients that have the mod.
- The packet carries a number from rule 2, so the client resolves it with the registry.
- Test: a fake server sends the packet and the client plays the sound. A fuzz target for the packet reader.
- Risk: a client that refused an optional mod must get no packet that uses it. This needs S7.

### S2b. More presentation primitives

Built (2026-12-10), with three more primitives that the owner asked for: a camera that holds a place (with the menu key as the way out), a tint, a sky (fog, ambient color, hour) and a marker or an arrow. The packets are 0x45 to 0x4A (`protocol.md`, "Scene packets"), each with an exact size, a budget and a fuzz target. The host calls are in `host.h` (`host_show_effect`, `host_set_look`, `host_set_camera`, `host_set_tint`, `host_set_sky`, `host_set_marker`, `host_set_tag`, `host_show_tags`, `host_set_text`) and the client is `src/client/setup/scene_packets.c`. Tests: `test_host_proto`, the fuzz target `wire`, `tools/ring_ignore_test.py`, and the scenario `modregistry` (`welcome_scene=1`). What the client does in this first version:

- The effects use the particles of the game: sparks, stains (blood) and debris. Smoke and dust are debris that fly less far, and a flash is large sparks. An effect with a texture of a mod draws flat pictures that turn to the camera instead.
- A tag is a line of text over a human, an item, an object or a place. It extends the name tags of the game and goes with its entity. It has a style (font, size, shadow, outline, box, blink, bob, pulse), 4096 slots, and rules that the client applies by itself: a distance range, a view cone and a fade. A tag show packet hides or shows a range of slots.
- A text message is a title, a subtitle, an action bar line, a toast or a feed line, with the same style. The code that draws a style is one module (`scene_text.c`): a new look for a tag or a message is a new flag there, with no new packet.
- A look changes the model and the texture of an item and an object, and the texture of a human (the model of a human comes from its skeleton).
- A fog is a nearer far plane. A sky color is the color of the ambient light. An hour moves the sun. All three are for the draw only.
- The plan of the primitives follows. It stays as the design.
- **Ideas for later** (owner, 2026-12-10; the S2b closes with the tag and the textured effect):
  - More fonts, and a font that comes from a mod file (a new entry of the font table and a bitmap check).
  - Color runs inside one text, and a small picture before a text (a registry texture).
  - A tag over a building or a city object, and a label by item type from the record (`tag=1` in `items/*.ini`), which needs no packet for each item.
  - A real fog and a real sky color (they need the shaders).
  - A model for a human (it comes from the skeleton).
  - A glow or an outline for an entity.
  - Music in a stream by registry, with a fade between areas.
  - A field of view and a zoom (a scope, a cutscene, a speed effect).
  - A visual-only animation of an entity (a spin, a float, a swinging door).
  - A trail, or a line between two points (a laser, a rope, a line of aim).
  - Richer widgets: a counter, a simple minimap, a score list.
  - Weather as visual particles (rain, snow).
  Each one follows the same mold: a packet type with an exact size, limits, a budget, a fuzz target, and a client that only draws.

- **Effect.** `kind` (1 byte) from a fixed list (smoke, sparks, blood, dust, explosion flash), a place (3 floats), a direction (3 floats), a scale and a count with limits. The client draws it with its own particle code.
- **Entity look.** An entity (a human, an item or an object by its number in the game), and a model or a texture number of a registry. The client draws the entity with that file until the server sends the base look again or the entity goes. It never changes the collision or the simulation.
- **Camera.** `kind` shake or fade, a strength, a time in tenths of a second, and a color for a fade. The client adds the effect on top of its own camera.

### S3. Items and weapons

- First step, built (2026-12-09): move the item table to its own array on the client and on the server (D2). The size is `CONTENT_ITEM_TYPES` in `src/common/content_limits.h`, with a `fits_in` entry for each type. The move also ends the overlap of the item table with the packet workspace and the kick list of the server. Every user of `sr_data_itemtype` follows (`modular-audit.md`). The owner wants a very high size. The wire is wide between two OverRosa peers of protocol version 2 (`protocol.md`, "Versions"), so the size depends on the memory only: 1024 types cost 4.3 MB in each table, 4096 types cost 67 MB. A vanilla peer gets the original narrow fields.
- SubVulpes follows the move later. `svs-followups.md` lists what it must change.
- A file `items/<file>.ini` holds one or more item types, each in a section `[<name>]` (D8): name, price, mass, fire delay, bullet type, ammo, muzzle, grip, size, and the model, texture and sounds by name. The fields come from the record `ItemType` (`sr_types.h`).
- The fields of a record are in two groups (D9). The shared group is what the simulation and the draw code need: mass, size, fire delay, bullet, ammo, muzzle, grip, and the model, texture and sounds by name. The server group is what only the server uses: price, shop rules and balance values. The client gets the shared group only. The server keeps the other group, and the shop rows reach the client in the state packet as today.
- The id of a new item comes after the base ids, in the order of the offer. The free ids are the table size minus the base use (27).
- A new bullet type (mass, drag, caliber, length) is a data record too (`BulletType`, 0x18 bytes). A gun can point at a base bullet or at a new one.
- The server and the client read the same file, because the shop, the fire delay and the bullets are part of the simulation. The clean game code must read the records from the table and must not use fixed ids for the new range.
- A gun that uses the bullet types and the behavior of the base needs no code. A new behavior is by code (section 1).
- Built (2026-12-10), first part: `src/common/item_records.c` reads the sections and checks every field (tests: `test_item_records`). `src/common/item_catalog.c` gives the numbers, from `CONTENT_ITEM_TYPES_BASE`, in the order of the mods and of the files (tests: `test_item_catalog`). `src/game/item_mods.c` puts the records in the item type table on the server (at the start, with the map rule) and on the client (at the start, at the start and the end of a session, and when the local mods change) (test: `test_item_mods`). The slot `items/*.ini` is a world slot, so the host checks each file (`test_host`) and a mod with records is a world mod. The new types end at `CONTENT_ITEM_TYPES_WIRE` (256), because the shop rows and the HUD hold a type in 8 bits. The draw code takes the model and the texture of a new type from the registries (`frame_item_model`), and a type with no model shows the briefcase.
- Built, second part (2026-12-10): the host serves a file of item records without the keys of the server group (`host_read_for_client`): the size and the hash in the offer, the batch and the single download all use these bytes, and the game of the server reads the whole file from its own disk (test: `test_host`). The key `fits_in=` gives the row of a new type: names of base types (by their names in the game) or of other records of the same mod. The sound of the shot comes from `sound_fire=` when the file is loaded. The scenario `modregistry` has a mod with two records and checks the numbers, the fields, that the client has no price, the files, the `fits_in` rows, and that the types go when the player leaves.
- Built, third part (2026-12-10): the key `shop=1` (server group) puts the type in every gun store, after the 10 rows of the base game, up to 16 rows (`economy_gunmarket`). The client reads a shop of at most 16 rows and drops a shop of a building that the city does not have. The keys `bullet_mass`, `bullet_drag`, `bullet_caliber` and `bullet_length` (shared group, all four or none) give the item its own bullet type, numbered from `BULLET_TYPES_BASE` (4). A bullet number that no table holds gives type 0, also for a number that a server sends in event 1 (tests: `test_item_mods`, `test_item_records`).
- Built (2026-12-15), fourth part: a shop label already puts an item in a shop of another kind (`shop=<label>`, and the label of the building comes from the map, S5b), so the rule that was missing here exists. `test_item_mods` now also runs the simulation of the server with new types: `createitem` takes the mass, the ammo, the inertia and `client_param` of the record, and `linkitemtoitem` follows `fits_in` for new types and for base types (a gun holds one magazine, a type that the record does not name is refused).
- What stays outside S3: an item with a new behavior (a heal, a tool, a container with its own rules) is by code. The behavior is a Lua script that the client and the server both run (S8). The server may also do it with a plugin of its owner. The data record gives a new gun, a new magazine, a new prop and a new item with an own model, texture, sounds, price and shop. The smoke scenario that buys and fires a gun with a real server is still open, and it is optional: the unit tests cover each step.
- Test: a mod with one gun. A test compares the record that the server reads with the record that the client reads. A smoke scenario buys the gun and fires it. A synthetic test in the game checks with a new item.
- Risk: this slice touches the simulation of the game. Run the checks of the shared game code.

### S4. Cars from templates

- Built (2026-12-10), first part. The files of one folder, `content/<file>.ini` (owner, 2026-12-10), hold sections of more than one type. Each section has the key `type=`: `item` or `vehicle`. `src/common/content_file.c` gives each reader its own sections and keeps the line numbers (tests: `test_content`). A section with no type, with an unknown type or with two type lines refuses the file. The folder `items/` still works: its sections are items with no `type=`. A new type of record is a new reader and a new name for `type=`, with no new folder.
- A car section: `base` (one of `town`, `town2`, `metro`, `limo`, `turbo`, `turbo_s`, `beamer`: the cars of the table of `Car16`), `title`, `mass` (100 to 20000), `power` (0.1 to 4), `scale` (width, height and length, each 0.5 to 2), and the server group `price` and `shop` (`src/common/vehicle_records.c`). A key that is not there keeps the value of the base car. The scale moves the particles, the roof, the wheelbase and the seats together. The bonds, the faces and the wheels are the ones of the base car, so the physics are the ones that the game tests. `vehicletype_setup_mod` makes the type.
- The type of a new car is `CONTENT_OBJECT_TYPES_BASE` (128) plus its place in the catalog (`vehicle_catalog.c`), up to `CONTENT_NEW_VEHICLE_TYPES` (64). A peer of the original game gets such a type as type 0. The client makes a model for each type from its particles, in the slots after the models of the humans (`CONTENT_MODEL_VEHICLE_FIRST`), and the draw code asks `vehicle_model_of(type)` and not the fixed list of 32 models. A car with `shop=1` gets a row in every car market, up to 16 rows (tests: `test_vehicle_mods`, with a drop of the new car, and the scenario `modregistry`).
- Built (2026-12-10), second part. More bases: `van` and `minivan` (the 7 cars use the 16 point builder, the vans their own builder; both take the same scale). The key `size=width,height,length` gives the body in meters in place of `scale` (the base sizes are in `vehicle_base_size`, and a test compares them with the particles; the result must stay between 0.5 and 2 times the base). More keys: `wheel_mass` (4 to 200), `wheel_radius` (0.2 to 1), `cabin` (1 to 5, one of the cabin shapes of the base game) and `body` (1 to 4, the body shapes of the base cars), both for the 16 point cars only. The keys `model=` and `texture=` name a file of the same mod: the draw code uses the registry model in place of the model that it makes from the particles, and the texture in place of the paint (`vehicle_mods_model`, `vehicle_mods_texture`).
- How to port a car: convert the model with `tools/model_convert.py` (a `.glb` or `.obj`, at most 8192 vertices and 8192 triangles), put it in `model/<name>.csm` of the mod, measure the body of the model and write it in `size=`, then name the model and the texture in the section. The physics and the hits use the body of particles (the size and the base), not the mesh. The windows follow the generated body, so the glass of a ported mesh does not break by itself. The mesh does not bend in a crash.
- Built (2026-12-11), fourth part. The keys `axle_front` and `axle_rear` (0 to 1) set where the front and the rear wheels sit on the line between the two body particles of the base (the part of the way from the first particle to the second), and `wheel_ride` (-1 to 1) sets the height of the wheels. A mesh with the axles in other places needs these three keys with `size`. The model of a type of a mod now takes the cabin and the closed back face of its base (`createtypemodel_as`).
- Built (2026-12-11), third part. The base `truck` (the builder of the truck takes the same scale, `wheel_mass` and `wheel_radius`; the trailer stays as it is). The keys `wheel_model` and `wheel_texture` name a model and a texture of the mod for every wheel of the car: the draw code uses them in place of the wheel of the game (a flat tire keeps the game model, and the model must fit `wheel_radius`). The key `traffic=1` (server group) lets the bots of the city traffic drive the car: one car of eight that the traffic makes is a car of this list. With no such car, the traffic makes the same random numbers as before (`vehicle_mods_traffic_type`, `scenario_createtraffic2`). The bot driver (`ai_car.c`) works with any type, because it writes only the input axes.
- Built (2026-12-15), fifth part: the base `trailer` (the trailer of the game with a scale, `mass`, `wheel_mass` and `wheel_radius`; state 0, so a record with `power`, `shop` or `traffic` is refused). A car from loose particles, bonds and faces is `base=custom` (S5), built.
- Built (2026-12-15), sixth part: the drop test as a tool of the pack, `overrosa_drop.exe` (`src/tools/overrosa_drop.c`, `docs/pack.md`). It moves the frame points a little, drops each vehicle for 120 ticks and checks that the particles are finite and that the shape comes back. A body of a base may change as much as its base does. The CI runs it on a stable fixture (must pass) and on a loose body (must fail).
- Planned before the first part (kept for the later steps): a file `vehicles/<file>.ini` holds one or more sections `[<name>]` (D8). Each section gives the parameters of the `Car16` builder: name, price, mass, power, the size of the body, the roof points, the wheel size and mass, the number of seat rows, and the model and textures by name.
- The builder is the code that exists. The file only fills its parameters. So the physics, the bonds and the wheels are the ones that the base game already tests.
- A new object type gets the next free number after the base types, in the order of the offer. The server and the client run the same builder with the same parameters.
- A limit on each parameter keeps the car in the range where the solver is stable (rule 5). The pack tool tests this with a drop test: the check builds the car and runs a few hundred ticks of the solver on flat ground, and refuses a car that gives a non-finite value.
- Vans, trucks and trailers have their own builders (`setup_van`, `setup_truck`, `setup_trailer`). A template for each is a later step. Helicopters and trains stay out of S4.
- Test: a mod with one car. The server spawns it, a bot drives it, and the client shows the same position. Compare with a base car of the same parameters: the result must match the base car.
- Risk: the mesh and the textures of the car come from the type. The client must draw a type that the base never had. Read the draw code for fixed type numbers first.

### S5. Generic objects

- A file `objects/<name>.ini` or a small binary gives a full object type: the particles, the bonds, the faces and the wheels. It is the most general form. A prop (a crate, a ramp, a barrel), a new kind of vehicle or a ragdoll-like thing can be written in it.
- This is a large format with a large attack surface. The limits come from the records: 64 particles, 32 wheels and the bond and face counts of the base builders. The rules check every index, every finite number and the mass ranges. A fuzz target is part of the slice.
- The state of the object (car, helicopter, train) stays one of the three. A new state is code.
- S5 is the last slice (D5). Reason: it has the largest attack surface of the plan. A full object type from a file reaches the solver with many indexes and numbers. No work starts on S5 before the other slices are done.
- S4 shows which parts of the object type the data must cover.
- Built (2026-12-11), first part. The format is `base=custom` in a section of `content/<file>.ini` with `type=vehicle`: a custom body uses the same catalog, numbers (128 and up, 64 in all), shop row, traffic list, model and texture keys as a car. The body is in indexed keys. Each list is dense and in order (the first key is 0): `p<n>=x,y,z,mass` (a particle, 64 at most, each number in -16 to 16, the mass 0.1 to 1000), `b<n>=a,b` (a bond, 256), `f<n>=a,b,c,d,armor,window` (a quad face) and `t<n>=a,b,c,armor,window` (a triangle face), at most 256 faces together, `w<n>=a,b,at,radius,mass,ride` (a wheel on the line from particle a to particle b, `at` is 0 to 1, 8 at most) and `s<n>=x,y,z` (a seat, 7 at most). More keys: `frame` (how many first particles make the frame, 4 to 64, default all), `state` (0 a prop, 1 a car), `axle_width`, `wheelbase`, `mass` (1 or more), `power`, and `scale` for the whole body. The record needs 4 particles, 3 bonds and a face. Every index must be inside its list, a bond and the particles of a wheel need a length of 0.1 or more, and a face uses each particle once. `shop` and `traffic` need `state=1`. The keys of a base car (`size`, `cabin`, `body`, `wheel_*`, `axle_*`) are refused, and the keys of a body are refused with another base. Tests: `test_vehicle_mods` (a crate of 8 particles and 28 bonds falls and keeps its edges, a cart with wheels and a seat, six refused bodies), `test_content` (20000 changes of one good text), the scenario `modregistry`.
- The parts that decide whether a body is stable are the bonds and the masses. The reader checks the numbers and the indexes, not the physics: a body with too few bonds folds. The drop test of the pack (`overrosa_drop`) finds a body that folds, but it does not drive it, so test the body in the game.
- To put such an object in the world the server calls `createobject(type, ...)` with the number from `vehicle_mods_find("<mod>", "<name>")`. A prop has no shop row. The type number for a server with no game code comes from `host_content_vehicle` (`docs/host.md`). A call that spawns the object belongs to the simulation of that server.

### S5b. Map formats with chunks: roles, shops, anchors, props and meta

- Status: step 1 built (2026-12-11): the chunk reader, the building file of version 11 with `ROLE`, `ANCH` and `META`, API 2, and the shop labels. Step 2 (the city, version 7) is built: the file, the check, the roles and the objects of `PLCE`. Step 3 (the block, version 3) is built: the file, the check and the parts, which join the mesh of the block with collision. The layouts are below.
- Check of 2026-12-11. The list of shadow vertices has its end check and a named size (`CONTENT_SHADOW_VERTICES`), so the old crash with 1024 small buildings is closed. The limits of `world-limits.md` stay: 1024 buildings, 1024 intersections, 512 streets.

**What exists and stays**

- `src/common/map_check.c` is the one validator of the three formats for the host and the pack tool. Each new version goes in it. No second validator.
- A shop of the base game is a building with a fixed `building_type`: car market (2), clothes (4), gun store (7) and the bank (5) and others. `createlevel` takes the type from the file name with a table of five names. The menu 9 and 10 and the buy code (`logic.c`, `client/menu/player.c`) work by that type. `economy_gunmarket` already gives up to 16 rows of mod items to the gun stores.
- A new shop does not need a new building type. It uses one of the existing behaviors (`items`, `cars`, `clothes`) with a label and a title.

**One rule for the three formats: a version with chunks**

- The new version keeps the old body byte for byte and adds a trailer of chunks. A chunk is a tag of 4 letters, a length in bytes and the data. The reader skips a chunk with an unknown tag by its length, so a later change adds a tag and not a version. A tag may come once. The first number of the data of each chunk is its own version, so a chunk can grow with new fields at its end.
- A text is a length and plain UTF-8 bytes. A name that a registry resolves (a model, a texture, an object type) is the key `<mod id>:<name>` or a name of the base game. A name that does not resolve skips that entry with an issue, and does not refuse the file.
- One reader for all of them in `src/common/chunk_file.c` (tag, length, unknown tag skipped, duplicate refused, every length checked against the file). `map_check.c`, the game loaders and later the `.csm` reader use it. The reader of `model_chunks.c` moves to it in a later step.
- The rule of the editors: an editor that rewrites a file keeps the chunks that it does not know, byte for byte. The partner editor must do this, or it will drop data of a newer file.
- The old versions still load, and a file with no chunk behaves as today. A server of the original game and its clients are not touched.

**`.sbb` version 11 (building)**

- `ROLE`: the behavior (`items`, `cars`, `clothes`, or `none`), a label (`restaurant`), the title that the menu shows and the most rows (0 to 16). The label is the name that a record uses in `shop=<label>`. The value `shop=1` stays and means the label `gun` for an item and `cars` for a car. The table of five names in `createlevel` stays as the fallback for a file with no `ROLE`.
- `ANCH`: named points inside the building (at most 64): a name, a position in building cells, a turn and an optional kind (`counter`, `seat`, `spawn`). The server and the scripts find a place by its name.
- `META`: a list of key and value texts (title, author, tags, description), with a limit on the count and the size. Unknown keys are kept.

**`.sbl` version 3 (block)**

- `MESH`: the parts of a block that are a model of the registry: for each part a model key, a texture slot, a place, a turn and a scale. The triangles of the model join the mesh of the block, so the draw code, the shadow list and the collision take them like the other loose triangles. The slots and the Bézier surfaces of version 2 stay.
- `META`: as above.

**`.sbc` version 7 (city)**

- `ROLE`: a role for one placed building (by its index in the list). It replaces the role of its file, so the same building file can be a restaurant in one place and a house in another.
- `PLCE`: objects of the registry that stand in the map: a key (a prop or a car of a mod), a place, a turn and a state. At most 256, so the objects of the game keep their room. The server creates them when it makes the level.
- `SPWN`: named spawn points (a kind such as `human`, `vehicle` or `item`, a place, a turn and a name). At most 256.
- `META`: the name, the author, the tags, the description and the default sky and hour.

**Rules and cost**

- Same rules as the other records: the server sends no code and no file. The reader checks every count, size, name and number, and a bad chunk is dropped with an issue. The vanilla UDP packets do not change. A prop of a mod that a vanilla client cannot see is type 0 for it, as for every new type.
- The SVS has its own buy code. It reads `ROLE` to accept the label and the rows. This goes to the S8 work with the other session.
- Tests: the chunk reader (a cut at every byte, every changed length, an unknown tag, a repeated tag), each chunk in `map_check`, a building with a restaurant label that sells a mod item in the smoke scenario, and the old files that still load.

**Compatibility, as for the limits (2026-12-11)**

- A new version is used only where it is needed. The base game files stay version 6 to 10. A tool or editor writes the new version only when the file has a chunk, and writes the old version when it has none, so such a file still loads in an old build.
- A file with chunks lives in a mod. The mod says `min_api=2` in `mod.ini`, and `ASSET_API` becomes 2 with the first reader. A client or a host with API 1 cannot turn that mod on and leaves it out with a reason, as it does for any `min_api` it does not know. The host check (`map_check.c`) refuses a file with chunks in a mod that says `min_api=1`.
- The world hash and the rule 6 hold as before: a mod with a map file is a world mod and a vanilla client is refused or held.
- The new readers never write into the old record layouts (`City`, `Building` of the original game). The roles and the anchors live in tables of their own, so the packets and the layouts of the original game do not change.

**Layout of step 1 (`.sbb` version 11)**

All numbers are little endian. The body of the file is the one of version 10. After the last byte of the body comes a list of chunks up to the end of the file. A chunk is a tag of 4 letters, a 4 byte length of its data and the data. The data starts with a 4 byte chunk version (1 for all chunks here). A name is a byte of length (1 to 31) and the letters `a` to `z`, digits and `_`. A text is a 2 byte length (at most 256) and plain UTF-8.

| Chunk | Data after the chunk version | Limits |
| --- | --- | --- |
| `ROLE` | `kind` (4 bytes: 9 plain, 10 office, 11 car market, 12 bank, 13 clothes, 14 gun store, 15 hospital: the numbers that `createlevel` and `finish_building` use), `max_rows` (4 bytes), `label` (a name, length 0 for none), `title` (a text of at most 47 bytes) | `kind` 9 to 15, `max_rows` 0 to 16, a `label` or a `title` with a bad byte refuses the chunk |
| `ANCH` | `count` (4 bytes), then for each point: `name`, `kind` (1 byte: 0 generic, 1 counter, 2 seat, 3 spawn), `x`, `y`, `z` (4 byte floats, in cells of the building, finite and from 0 to 64), `turn` (1 byte, 0 to 3) | 64 points, a name once |
| `META` | `count` (4 bytes), then for each pair: a name (the key) and a text (the value) | 32 pairs, a key once |

**Built in step 1**

- `src/common/chunk_file.c` (the reader of the chunks), `src/common/building_chunks.c` (`ROLE`, `ANCH`, `META`), and `map_check_building` (version 6 to 11; a bad chunk is a problem for the host, and the loader of the game drops that chunk). Tests: `test_chunk_file`, `test_building_chunks`, and the loader in `test_item_mods`.
- API 2: `ASSET_API` is 2, `HostMod.min_api`, the check of the catalog, and the offer that says the API that its mods need. An older client gets a clear reason. Tests: `test_host`, `test_host_proto`.
- The roles: `building_load` reads the chunks of a version 11 file (`building_loaded_chunks`), `createlevel` lets the role pick the kind of a building that is not a base of a team, and `src/game/building_roles.c` keeps the label, the title and the points in a table of its own. The record of the city is not changed.
- The labels: `shop=<label>` in an item or a car record (`shop=1` keeps its meaning: the label `gun` for an item and `cars` for a car, and `shop=0` means no shop). A shop sells the items and the cars of its label. The base rows belong to the default store only. The most rows of the role (0 to 16) limits the shop. Tests: `test_item_mods` (a restaurant and a plain gun store in one city), `test_item_records`, `test_vehicle_mods`.
- The menu of the shop needs no change: a shop with the behavior of a gun store shows the names of the item types that the server sends. The title of the role is kept for the scripts and is not drawn yet.
- Not done: the debug editor of buildings writes version 10 and drops the chunks of a file that it loads. The partner editor must keep them (see the rule above). The SVS must read the label to sell in a shop of a mod.

A chunk with another tag is skipped by its length. A tag that comes twice, a length past the end of the file, or a bad value refuses that chunk with an issue, and the building loads with no role. The plan for the other formats fills in the same way, one step at a time.

**Layout of step 2 (`.sbc` version 7)**

The body of the file is the one of version 6. After the last building comes a list of chunks up to the end of the file, as in step 1. The trailer has at most 128 KB, because the game reads the file in one buffer. A name is as in step 1. A key is a name of the base game, or `<mod id>:<name>`: a byte of length (1 to 63), letters `a` to `z`, digits and `_`, and at most one colon with a letter on each side. A place is three finite floats from 0 to 2048. A turn is a finite float in radians, from -100 to 100.

| Chunk | Data after the chunk version | Limits |
| --- | --- | --- |
| `ROLE` | `count` (4 bytes), then for each role: `building` (4 bytes, the index in the list of buildings of the city), `kind`, `max_rows`, `label` and `title` as in the `ROLE` of a building | 256 roles, a building once, the same ranges as the building `ROLE` |
| `PLCE` | `count` (4 bytes), then for each object: `key`, `x`, `y`, `z`, `turn` (floats), `state` (4 bytes) | 256 objects |
| `SPWN` | `count` (4 bytes), then for each point: `name`, `kind` (1 byte: 0 human, 1 vehicle, 2 item), `x`, `y`, `z`, `turn` | 256 points, a name may come more than once |
| `META` | as in the building | 32 pairs, a key once |

**Built in step 2**

- `src/common/city_chunks.c` (the reader), `chunk_key` in `chunk_file.c`, and `map_check_city` (version 6 or 7; a bad chunk is a problem for the host). The host catalog treats a city of version 7 as API 2, like a building of version 11, so the mod needs `min_api=2`.
- The loader of the city (`leveleditor_load`) reads version 7 and keeps the chunks (`city_loaded_chunks`). A bad chunk is dropped with an issue.
- `createlevel` lets the `ROLE` of the city replace the role of the building file, for a building that is not a base of a team. The label, the title and the rows go to the table of `building_roles.c`. The points of the file stay.
- Tests: `test_city_chunks` (the key, each chunk, the framing, the check of the city), and the loader of the city in `test_item_mods`.
- `PLCE`: after the level is made, the server creates each object with a key `<mod id>:<name>`: a car or a prop of a mod (`createobject`), else an item of a mod (`createitem`). A key with no colon names the base game and a key that does not resolve is skipped. `state` is kept for later and is not used. `SPWN`: `city_chunks_spawn` gives the points by name, for the server and the scripts (S8).
- Not done: the game does not use the points of `SPWN` for its own spawns. The editor of the city (`leveleditor_save`) writes version 6 and drops the chunks of a file that it loads, as the editor of buildings does. `META` of the city is kept in the reader only.

**Layout of step 3 (`.sbl` version 3)**

The body of the file is the one of version 2 (surfaces and boxes). After the last box comes a list of chunks up to the end of the file, as in step 1. The trailer has at most 32 KB. A place is in cells of the block, from 0 to 16.

The mesh of a block is shared by the server and the client, and it knows texture slots only. So a part names a slot (0 to 15) and not a texture. The building gives a material to each slot, and a mod can add a material, so a texture of a mod comes in that way. A turn is a number of quarter turns about the Y axis, as for the blocks, and the model is turned about its own origin, then scaled, then moved.

| Chunk | Data after the chunk version | Limits |
| --- | --- | --- |
| `MESH` | `count` (4 bytes), then for each part: `model` (a key), `slot` (1 byte, 0 to 15), `x`, `y`, `z` (floats), `turn` (1 byte, 0 to 3), `scale` (a float above 0 and up to 16) | 64 parts, a place from 0 to 16 |
| `META` | as in the building | 32 pairs, a key once |

**Built in step 3**

- `src/common/block_chunks.c` (the reader), `map_check_block` (version 1 to 3; a bad chunk is a problem for the host), and `loadblock` (reads version 3 and keeps the chunks in `block_loaded_chunks`; a bad chunk is dropped). The host catalog treats a block of version 3 as API 2.
- `src/game/block_parts.c`: `area_createsblocks` calls `block_parts_add` for each block. It finds the file of the model with `asset_core_registry_file`, checks it as the host does (`media_check_csm`, version 1 or 2), and adds the triangles to the mesh in work with the slot of the part. The server and the client run the same code, so the collision and the drawing agree. A part is skipped (with no error) when its model is not in the registry, when the file is bad, or when it does not fit in the mesh (16384 vertices or triangles). Each triangle has its own 3 vertices, because the texture coordinates are for each corner. The normal is the normal of the face.
- Tests: `test_block_chunks`, and in `test_item_mods` a real block of version 3 with a model of a mod (the triangle is turned, scaled and moved, and takes the slot).
- Not done: nobody has seen the result in a running client. The model vectors of the file of version 1 (the meaning of "vector B" and "vector C") are not used, so the shading is flat. `loadblock` keeps the chunks of the last block only, and the editors do not keep the chunks.

### S5c. Models with bones and animation

- Goal: an author makes the model, the bones and the animation in another program (Blender and others) and exports a standard file. The pack tool converts it to the client format. This is an expansion of what the game already has: the human of the game is a body of 15 bones. The same path also gives a way to import VRM models.
- Status: planned. No code. The format and the limits below are a proposal for review.

**What the standards say** (sources: the Khronos glTF 2.0 specification and tutorials, the VRM 1.0 specification of the VRM Consortium, `vrm.dev`)

- glTF 2.0 skin: a `skin` has a list of joint nodes and one inverse bind matrix for each joint. A mesh vertex has `JOINTS_0` (4 joint numbers) and `WEIGHTS_0` (4 weights). An animation has samplers (times and values) and channels that point to the translation, rotation or scale of a node. The interpolation is `STEP`, `LINEAR` or `CUBICSPLINE`.
- VRM 1.0 is a glTF file with the extension `VRMC_vrm`. Its `humanoid` part gives each node a fixed bone name (`hips`, `spine`, `head`, `leftUpperArm` and so on, 55 names in all). The required bones are the hips, the spine, the head, and for each side the upper and lower leg, the foot, the upper and lower arm and the hand. The chest, the neck, the shoulders, the toes, the eyes, the jaw and the fingers are optional. A model for other uses of VRM adds expressions, look at, spring bones and a material type (MToon). VRM Animation (`.vrma`) uses the same bone names for the clips.

**Decisions of the owner (2026-12-15)**

- The first release of this slice has steps 1 and 2: a body model with the 15 bones and a skin (VRM models included), and props and items with clips. Step 3 (a clip as a pose for the muscles) and the spring bones come later, and step 3 needs a new decision.
- Two uses to serve from the start: a variant of the human of the base game (for example a female body, or more customization of the same body), and a full conversion (a complete avatar that replaces the look of the humans).

**Decisions of the owner (2026-12-15)**

- The hit shape has three modes, chosen by the server: `base` (the default: the hit shapes of the base game, whatever the model looks like), `model` (the shapes of the `HITS` chunk of the model) and `manual` (the numbers of a `type=body` record). The default is `base`.
- The body model is chosen by the server: it can set one body for everybody, or leave the choice to the players. The first version has one body for the whole server, so that we can test. The design must not block a body for each player later.
- Use cases: expand what the game has (a human like the original with another look, for example a female body), or replace the look with a full conversion (an avatar such as the DS model of the owner).

**Prior art (checked 2026-12-15)**

- Limits on bones and cost. Source models cap the bones at `MAXSTUDIOBONES` (128 in Source 2013, 256 in Garry's Mod), and Garry's Mod says the bones are the main cost on a server with many players, so it uses LODs that cut bones at a distance ([Valve: Skeleton](https://developer.valvesoftware.com/wiki/Skeleton), [Garry's Mod: player model LOD](https://wiki.facepunch.com/gmod/Player_model_LOD_settings)). VRChat ranks an avatar by counts (skinned meshes, material slots, bones, particle systems) and a count over the limit of a rank moves the avatar to the next rank ([VRChat: performance ranks](https://creators.vrchat.com/avatars/avatar-performance-ranking-system/)). Our proposal of 64 joints, one budget for each count and a refusal over the limit follows this. We add the rule that the client skins only the models near the camera.
- Skinning method. Linear blend skinning (LBS) is the method of glTF and VRM, so the file needs no other data. It has the "candy wrapper" collapse at large twists. Dual quaternion skinning (Kavan and others, I3D 2007) removes the collapse, but it flips on some poses and needs extra work for scale ([Kavan: skinning with dual quaternions](https://users.cs.utah.edu/~ladislav/kavan07skinning/kavan07skinning.html)). Decision: LBS first, because it is the standard of the files. Dual quaternions are an option of the client now (built 2026-12-15): `skinning=dual` in `model/<name>.ini` or in the body record, `skin_apply_dual` in `skin_pose.c`, tested against the linear blend (one joint gives the same result, a twist of 180 degrees keeps the volume). No change of the file.
- Standard bone names. VRM fixes the names of the humanoid bones, so a model maps to the 15 bones of the game by name, as in the Source and Unity humanoid mapping.

**What the game has**

- A human has 15 bones (`docs/game/humans.md`): the hip, the chest, the head, for each side 3 bones of the arm and 3 bones of the leg. The tree is in `body_table` (`human_body.c`). The bones are rigid bodies. The muscles hold each one at a target angle, so the pose comes from the simulation and not from a clip. The packet of the human sends the position and two orientations of bone 0 and 3 angles for each other bone (`game-protocol.md`).
- The 15 bones of the game are the same set as the required bones of VRM: hips, spine (the chest of the game), head, and for each side the upper arm, the lower arm, the hand, the upper leg, the lower leg and the foot. The game has no neck, shoulder, finger or toe bone. These are the optional bones of VRM, so a VRM model maps to the game with no loss of the required part.

**Differences that decide the design**

| Point | glTF and VRM | The game |
| --- | --- | --- |
| Pose | A clip sets the transform of each joint by time. | The muscles move bones to target angles. The physics gives the real pose. |
| Joints | Any tree, any number. | 15 fixed bones, 3 angles each. |
| Skin | 4 influences for each vertex. | The human mesh is built by code with a bone number in the vertex data (`bonevert`). |
| Units | Meters, Y up, right handed. | To check with the model viewer (as in `model-convert.md`). |

**How the client draws a human today, and the design for the skinned body (2026-12-15)**

- The base builds the body of each human every frame: `buildhumanmodel` (`src/client/render/frame_models.c`) puts each corner of a triangle on one of the 15 bones (`cl_data_cornervert`: a bone number and a local position), then `add_model` draws it with the skin texture. The head, the hair, the sunglasses and the two feet are separate rigid models on their bones (`add_humans`, `src/client/render/frame_list.c`).
- A skinned body fits this: for each part (one for each material) the client keeps a dynamic model with its own texture, and each frame it moves every vertex with the matrices of the joints that carry a bone of the game. Joints with no bone stay at rest on their parent until clips or spring bones move them. The head, hair and sunglasses models of the base are not drawn for a skinned human (the avatar has its own).
- The pose of the game is the pose of 15 bones. An avatar is made in a T pose and at another size, so the pose of the game cannot go straight on its joints (the arms would stay out). This is the retarget problem. Prior art (checked 2026-12-15):
  - Unity Mecanim keeps the model as it is and stores a map of the humanoid bones in the avatar. A pose becomes "muscles" and goes onto any avatar at run time ([Unity blog, Mecanim humanoids](https://unity.com/blog/engine-platform/mecanim-humanoids)).
  - The VRM Animation guide and the glTF proposal EXT_skeleton_humanoid move only the rotations, from a common T pose. The model keeps its own bone lengths and the hips are the one place that moves ([EXT_skin_humanoid](https://github.com/takahirox/EXT_skin_humanoid), [bevy_vrm1, the rotation math of the VRM guide](https://docs.rs/crate/bevy_vrm1/0.1.2/source/src/vrma/retarget/bone.rs), [Khronos forum, rotation-only retarget](https://community.khronos.org/t/skeleton-animation-retargeting-orientation-only-same-skeleton/75872)).
  - Unreal takes the rotation from the animation and the translation from the bind pose of the target. The hips scale with the proportions. A big difference between two rest poses stays a known cause of bad results ([Unreal retargeting](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-retargeting-in-unreal-engine)). Godot also requires a T pose as the reference ([Godot retargeting](https://docs.godotengine.org/en/4.4/tutorials/assets_pipeline/retargeting_3d_skeletons.html)).
  - Source makes the animations of the game fit a model that has other proportions ("proportion trick"), and a model keeps the bone names of the game ([Valve, Player Models](https://developer.valvesoftware.com/wiki/Player_Models)).
  The common pattern: the model keeps its own rest pose and its own lengths. A fixed offset for each bone (the turn from the rest frame of the bone of the model to the rest frame of the bone of the game) goes with the avatar. At run time the offset is applied to the pose, and only the hips follow the position of the game.
  Wider sources (the same check, 2026-12-15):
  - Papers. Gleicher, "Retargeting motion to new characters" (SIGGRAPH 98), is the base of the field: a motion made for one body goes to another body with other lengths, and the features that matter (a foot on the floor) stay true ([paper page](https://graphics.cs.wisc.edu/Papers/1998/Gle98/)). It means a retarget is more than rotations: the contact of the feet needs one more rule. Aberman et al., "Skeleton-aware networks for deep motion retargeting" (SIGGRAPH 2020), moves motion between skeletons with a different structure by a trained network ([paper](https://arxiv.org/abs/2005.05732)). It is too heavy for a game client and needs a training set, so OverRosa does not use it. "Contact-aware retargeting of skinned motion" shows that other body shapes make parts of the body go into each other, such as a hand into a wide skirt ([paper](https://arxiv.org/pdf/2109.07431)). A UCL paper on online retargeting for games says the cost per frame is the limit in a game, and a rule that needs no forward kinematics for most joints is cheap ([paper](https://discovery.ucl.ac.uk/id/eprint/10219287/1/Ultrafast%20and%20Controllable%20Online%20Motion%20Retargeting%20for%20Game%20Scenarios.pdf)).
  - Second Life (a virtual world where the player brings the body). The avatar has a fixed standard skeleton. Mesh made by a player is rigged to it, and the viewer only draws it. The "collision volumes" of the skeleton give a rough shape for picking with the mouse and are not the physics, which runs on the server ([Mesh/Rigging Fitted Mesh](https://wiki.secondlife.com/wiki/Mesh/Rigging_Fitted_Mesh), [Avatar deformation](https://wiki.secondlife.com/wiki/Avatar_deformation)). This is the same split as OverRosa: a fixed set of bones with a model on top, and the game decides the shape that counts.
  - Roblox. The game maker can force all avatars to the same height and the same collision box ("Consistent Gameplay"), and a uniform scale brings a body into the allowed height range ([Avatar Settings](https://create.roblox.com/docs/studio/avatar-settings), [AvatarBodyRules](https://create.roblox.com/docs/reference/engine/classes/AvatarBodyRules.md)). Developers who tried to make hit boxes that follow a free avatar met parts that move wrong on odd bodies, and a hit box that shows another size than the avatar looks unfair ([forum thread](https://devforum.roblox.com/t/is-there-any-way-to-achieve-consistent-playerhitbox-sizes-with-r15/1459943)). Roblox also reports that a marketplace avatar can pass the size check by a geometric trick ([announcement](https://devforum.roblox.com/t/update-to-avatar-body-validation-ensuring-consistent-scaling-for-avatars/4817186)). This supports the default of S5d (`base`: the shapes of the game, the model is the look only) and a size check that looks at the real extent of the vertices.
  - VRChat. The scale of an avatar is the eye height, sent as a quantized number. A world can limit the range, but a player can swap to another avatar to go around a limit unless the world checks again ([Player Avatar Scaling](https://creators.vrchat.com/worlds/udon/players/player-avatar-scaling), [rig requirements](https://creators.vrchat.com/avatars/rig-requirements)). A humanoid rig needs the head, hands and feet mapped, and a rig that is not humanoid is allowed.
  What this changes in the plan: (1) the scale is one uniform number fitted to the height of the game human, and the extent of the vertices has a limit in the check of the file (`media_check`), so a model cannot be a giant or hide a view; (2) the feet need their own rule because the physics of the game puts the feet where the body of the game has them, so the legs of the avatar are scaled to the legs of the game and the model may not float or sink more than a small limit; (3) a model that has wide parts (a skirt, wings) may go through the body, and this is accepted and written in `docs/pack.md` as a limit of the look.
- Decision (this replaces an earlier idea that the converter would bake the avatar into the rest pose of the game, which is the "enforce T pose" repair that the sources above name as a source of bad results, and which also breaks clips that were made for the original rest pose). The file keeps the avatar at its own rest pose. The client works out the offset of each of the 15 bones when it loads the model, from the skeleton of the file: the direction of the limb at rest (the joint to the next joint that has a bone) against the direction of the same limb in the rest pose of the game (the arms and legs hang along -y, the spine and the head go up along +y), as the smallest turn, plus the forward direction for the roll. The world turn of a joint is then the world turn of its game bone times its offset. A joint with no bone follows its parent as in the file (until clips or spring bones move it). The hips take the position of the game bone, and the converter scales the model by one number so that the length of the legs of the avatar is the length of the legs of the game (the same idea as the root scale of Mecanim). The same code in Python is the reference of the tests: `tools/skin_verify.py` will compare the client rule on a pose against the glTF file.
- Why runtime offsets and not a bake: it is the proven pattern, the file stays the model that the author made (a mod author can look at it, and clips and spring bones that were made for the original rest pose still fit), and the cost is small (15 turns for each human each frame). The price is a little more code in the client, kept apart in `src/client/textures/skin_pose.c` with a test.

**Other models, other physics and other animation (owner, 2026-12-15: plan all of it and add it step by step)**

- The chunks do not know VRM. Any glTF or GLB with a skin works. VRM only helps the converter, because it names the humanoid bones. For another model the converter takes a bone map: a small file `bones.ini` with lines `<name of the joint>=<bone of the game>` (the bones are `hips`, `chest`, `head`, and for each side `upper_arm`, `lower_arm`, `hand`, `upper_leg`, `lower_leg`, `foot`), and it knows the usual names of Mixamo, Rigify, Unity humanoid and VRM without a file. The side of a bone (the game has bones 3 to 5 and 9 to 11 on one side, 6 to 8 and 12 to 14 on the other) comes from the place of the joints after the axes are mapped, so no one has to guess left and right. A format that has no skin or that is not glTF (FBX, BVH, Collada) goes through Blender or another tool to glTF first. A direct reader for one of them is a later step if many authors ask.
- Props and items need no map: a joint with no bone is a free joint. A clip plays by time or by a state number.
- Four levels of animation and physics, from what is planned to what is large:
  1. The look of the human (step 1): the pose comes from the physics of the game.
  2. Clips on props and items (step 2).
  3. A clip as the pose of the muscles of a human (a new walk, a dance): it changes the simulation and the packet, so it needs a protocol version and a decision of the owner.
  4. Another physics or another skeleton (a creature, a ragdoll, a human of other proportions): the walk, the arms and the muscles of the game assume a biped of 15 bones. Until S8 exists the way is a custom body of S5. With S8 the mod can drive the clips, the speed and the blend from Lua, and a body of S5 gives the physics. A new human skeleton in the code stays outside S5c and S5d.

**First play test (owner, 2026-12-15, the avatar `DS.vrm` in the debug client)**

- The body works: size, texture, pose and the walk are right. Problems that the test showed, to do:
  1. The held item floats away from the hand. The game fixes an item to the hand bone with an offset made for the arm of the game, and the arms of a model have another length and another hand place after the fit (the fit matches the legs only). Planned: a fit of the arm length (a second number, or a scale for each limb), and an offset of the grip that the model or the `type=body` record can give for each hand. The magazine has the same cause.
  2. The first person view shows no body. Planned: the modes in S5d (arms, legs, full).
  3. The walk looks stiff. This is the animation of the game (the same 15 bones, the same muscles), so it is not a fault of the skin. A model with its own clips (the step before S8) can change it.

**Built so far (2026-12-15):** the layouts and the rules of the chunks `SKEL`, `SKIN` and `CLIP` are in `src/common/media_check.h` and `media_check.c`, and the host and the client reader already refuse a bad file with them (`test_media_check`). The layouts differ a little from the proposal below: a vertex has 4 joints of 8 bits and 4 weights of 8 bits that sum to 255 (8 bytes), and a joint carries the number of its bone of the game (0 to 14) so that no name table is needed in the file. Next: the client loader, the skinned draw of a human, then the clips of props.

**Proposal**

- The runtime file stays `CSMo` version 2 and gets optional chunks (a reader that does not know a chunk skips it, so old clients keep working): `SKEL` (for each joint: the parent number, which must be lower than the number of the joint, and the rest transform), `SKIN` (for each vertex up to 4 joint numbers and 4 weights) and `CLIP` (a name, a length in time and, for each joint, keys of time and rotation, and optional keys of position for the root). The client uses linear interpolation only. The pack tool resamples the `CUBICSPLINE` and `STEP` clips of glTF to the keys that it keeps.
- Limits (measured on a real VRM, 2026-12-15, the cost of a joint is small and 128 holds 97.6% of the weight of a 183 joint avatar): 128 joints, 4 influences, 16 clips, 256 keys for each track, and the 1 MB of the file. The reader checks every count, every joint number against the joints, the parent order, that each time rises, that each number is finite, and that the weights of a vertex are not negative and sum to 1 within a small error. A bad file is refused whole.
- The pack tool reads GLB and VRM. For VRM it reads only the humanoid bone names (to build the joint list and the mapping to the 15 bones). It ignores expressions, spring bones, MToon and the metadata. It reports each ignored part to the author.
- The client never reads glTF or VRM. This keeps the rule of `model-convert.md`.

**Where the data is used (three steps, each can ship alone)**

1. A body model for the human (the look). A mod gives a mesh with the bones of the 15 bone map, and the draw code skins it with the pose that the game already has. No new packet. The rules of the humans stay: the physics, the hits and the packet are the same. This is the step that serves VRM models.
2. A prop or an item with clips. A clip plays by time or by a state number. The state number comes from the S2 packets or from a script of the client (S8). The simulation of the server does not change.
3. A clip as a pose for the muscles of a human (a new walk, a dance). This changes the simulation and the packet, so it needs a decision of the owner and a protocol version.

**Spring bones (a visual step, after step 1)**

- Spring bones are possible in the game. They are a secondary motion that only the draw code runs, so the simulation, the hits and the packets do not change.
- A chunk `SPRG` lists chains of joints. Each chain has the stiffness, the drag, the gravity and a hit radius. Each frame the client moves the tip of the chain toward where the parent holds it, with a fixed step and a clamp so that a jump or a teleport cannot throw the chain away. The pack tool reads the spring data of VRM (`VRMC_springBone`) and writes the chunk.
- Limits (proposal): 16 chains, 8 joints in a chain, 8 sphere colliders on the body. The reader checks the joint numbers, that each chain follows the parent order, and that every number is finite and in range.
- The client runs it only for the models near the camera, so the cost stays small.

**Open questions for the owner**

- Is step 1 enough for the first release of this slice?
- Which VRM bones to ask for in the pack tool: only the 15 required, or also the optional ones (neck, shoulders) to keep for a later body?
- The scale of a human of the game against a human of VRM (about 1.6 m in VRM): the converter applies one factor, and a check with the model viewer sets it.

### S5d. Body size and hitbox of humans

- Status: first part built (2026-12-15): the record `type=body` chooses the body of the whole server and its settings, the hit radii come from the base game, the model (`HITS`) or the keys of the record, and a mod can carry the record (`pack_mod` takes `content/`). Not built: a body for each human (the state packet), `scale`, `size<n>` and `mass<n>`, groups. The numbers below that are not built are a proposal for review.

**Prior art (checked 2026-12-15)**

- Where the hit shapes live. A Source model file lists the hit boxes, one set of boxes bound to bones, in the model source (`$hboxset`, [Valve: $hbox](https://developer.valvesoftware.com/wiki/$hbox)), and a server that wants other boxes has to patch them in memory, which is a known fragile hack. This confirms that the shapes go in the model file and that the server must read the same data, as proposed.
- Scale and fairness. Roblox keeps the hit shape of an avatar tied to its body parts, so a scaled body changes the hit shape, and its answer for fair games is the setting "Consistent Gameplay": all avatars get the same height and the same box collider ([Roblox: avatar settings](https://create.roblox.com/docs/studio/avatar-settings)). Developers also report that a static hitbox is the way to get equal hits ([Roblox DevForum](https://devforum.roblox.com/t/is-there-any-way-to-achieve-consistent-playerhitbox-sizes-with-r15/1459943)).
- Decision for OverRosa: the mode `base` is the default (the owner chose three modes, see above). With it, every human has the hit shapes of the base game whatever the model looks like, and the model scale is a look only. A mod model with a big body cannot give its player a bigger or smaller target on a server that did not choose `model` or `manual`.

**What the code does today**

- A bullet tests a human with `lineintersecthuman` (`src/game/collide.c`): one sphere around the position of each of the 15 bones. The radii are a fixed table inside that function (hip 0.375, chest 0.25, head 0.1875, the arms 0.125 and 0.0625 at the hands, the legs 0.125). The bone positions come from the simulation. The nearest sphere gives the hit, and the head takes more damage (`bullet_human_hit`, `src/game/bullet_sim.c`).
- The hit radii are not the physics size of a bone. The physics size is `half_size` in `body_table` (`src/game/human_body.c`), a box with a radius of 0.0625, and it serves the floor, the vehicles and the other humans.
- The mesh does not take part. A model of another shape with the same 15 bones draws a different look and keeps the same hitbox, so the hitbox can sit away from the model.

**What this means for other proportions**

- A human of another size needs the bone tree, the box sizes, the masses and the hit radii to change together. Today they are constants, so a bigger model is a bigger picture on the same small body.
- A creature with another skeleton (a wolf) does not fit the tree of 15 bones. The code of the walk, the arms and the muscles assumes a biped. A creature is a new kind of human, which is a large change and is not in this slice.
- A thing with a free shape can be a custom body of S5 (`base=custom`). A bullet tests the faces of an object, so the hitbox follows the faces of the record.

**Proposal**

- Other engines keep the hit shapes with the model: a Source model file lists a hit box for each bone, and an Unreal skeletal mesh has a Physics Asset with a shape for each bone. A shape that is far from the model (a single box in Minecraft Bedrock) is the known cause of a hitbox that does not match. So the shapes go in the model file.
- A chunk `HITS` of the `.csm` (version 2, optional, skipped by a reader that does not know it) gives for each bone `n` from 0 to 14 the radius of its hit sphere (0.05 to 0.75). A model with no `HITS` chunk keeps the radii of the game, scaled by the model scale of the body.
- The pack tool writes `HITS` from the model. With the skin weights of S5c it takes, for each bone, the vertices that the bone moves most, and it sets the radius of the sphere that holds them, inside the limits. It reports each bone where the model is far from the sphere. The author can change the numbers by hand.
- An optional record `type=body` in `content/<file>.ini` sets the rules of the server for a body: `scale` (one factor from 0.5 to 2 for the whole body), `size<n>=x,y,z` (the physics half size, 0.03 to 0.5 each), `mass<n>` (0.5 to 100) and `hit<n>` (a radius that replaces the one of the model, same limits). A missing key keeps the value of the model or of the base body times `scale`. The record also has `bones=15`. The value is fixed at 15 in the first version. A later slice for creatures can open it with no new format.
- The bone tree and the joints stay the ones of the game, scaled. The client uses the same data for the skin, the physics and the hit effects. The server decides the damage, so a client that does not know the data cannot change a hit.
- The reader checks every number and every index, and refuses the whole file or record on one bad value. The limits keep a body from being so small that a bullet never hits it.
- The OverRosa client keeps working on a server of the original game. The reverse is not a goal for this slice: a server can write a body number in the state packet and require a protocol version that the client of the original game does not have (as S3 did for the item type). The owner accepted this on 2026-12-11.

**Looks of the body: groups, accessories, colors (owner, 2026-12-15, planned, no code)**

- The goal is to extend what the game has, not only to replace the body. A server may want a "vanilla plus": the human of the game with a new hair style, a hat, a tie, a color or a jacket, and nothing else changed. Replacing the whole body is the largest of the options, and it is not the first one to build.
- The game already has the pieces. The head, the hair and the sunglasses are rigid models fixed to a bone, and the body has colors for each human. A look of the server (S2b) gives a human a texture.
- Planned levels, from small to large:
  1. A color or a texture for a part of the game body (skin, shirt, trousers, hair).
  2. An accessory: a plain model with a bone and an offset. It has no skin and any format of the converter can make it. A hat, a pair of glasses or a backpack are of this kind.
  3. A part that bends with the body (a tie, a jacket, a skirt): a model with a skin on the 15 bones, drawn together with the body of the game or with a skinned body.
  4. Groups, as the bodygroups of Source and Garry's Mod: a part has a group name and a variant name, and the server or the look chooses one variant for each group (for example `hair`: `short`, `long`, none).
  5. A whole skinned body (S5c, built): the parts are the same list, so the groups of level 4 work on it too.
- First person view (owner, 2026-12-15, planned): what the player sees of its own body is a choice of the mod author, not a fixed rule. Today the client hides every part of a skinned body when the camera is inside the human (the rule of the head of the game), so the first version has one mode. The planned modes, set for each part or group in the body file or in the `type=body` record: `hidden` (the default), `full`, `legs` (the legs and feet only, as the "legs" addons of Garry's Mod give a body under the camera) and `arms` (arms and hands only, a view model like the hands of Source games). The game has its own first person view of held items, and a mod must be able to keep it, replace it or draw the arms of its body next to it. To do: look at how the game draws the held item in first person before the design, and study the prior art (Source view models, Garry's Mod legs, shadow-only bodies in shooters).
- Limits, as for every slot: a fixed number of parts, groups and variants for each body, a limit of triangles for each human, and a server sends only the choice (a number for each group), never a file or code.
- To do when the work starts: study the prior art first (the wide search of the rule of this repository: VRChat avatar parameters and toggles, Source bodygroups, Second Life attachments and layers, Roblox accessories and layered clothing, and the papers on clothing fit), then write it here with the links.

**Rules and cost**

- A body record is a world rule, like the item records: the server and the client read the same file. A mod with a `type=body` record is a world mod.
- Choosing the body of a human needs a host call and a number in the state packet, so each client knows which body a human has. The owner accepts the change of the packet, with a negotiated protocol version. The exact layout goes to the owner for review before code. A server of the original game and its clients are not touched. The first version may use one body for every human of a server.
- The check that remains open: the base client, in the guard build, with a changed body (the physics tests of the humans and the smoke scenarios).

**Open questions for the owner**

- Is one body for the whole server enough for the first version?
- Does a creature with another skeleton (a wolf as a human-like player) belong to a later slice, or is a custom body (S5) enough for it?

### S6. Mod options, description and tags

- Planned already in `plan.md` ("The packaging system of the mods"). Three new `mod.ini` keys: `description`, `tags`, and a section of options (on or off, a number, a choice from a list). The panel DETAILS of the Mod Manager shows them. The value that the player picks stays on the disk.
- The tab `Workshop` stays a shell until the pack source of SubVulpes can give mods.

### S6b. An example mod and the preview mode

- An example mod in the repository: the folder of the acceptance demo (section 6), with a `README` that a modder can copy. The examples folder of S9 holds it.
- A preview mode of the client: it shows one model or plays one sound of a local mod with no server, so a modder sees a file before a server offers it. It uses the same loaders and the same rules as a game.

### S7. Accepted mods and the stand-in

The bridge for a vanilla client is part of the platform. The author of a bundle only names a stand-in in the data, and writes no code for it.

- **The accepted mods.** The client sends a second small call after the choice on the consent screen: the ids of the accepted optional mods, checked against the offer. `HostClient` gets the list. A vanilla client accepted no mod.
- **The stand-in in the data.** A new item, vehicle or look names a base type: `fallback=ak47` in `items/<name>.ini`, `fallback=towncar` in `vehicles/<name>.ini`, and a base look for a character model. The shared rules check that the base type exists. The pack tool reports each new thing that has no stand-in.
- **The call of the host library.** `host_stand_in(host, client, kind, number)` gives the number that a client can see: the new number when the client has the mod, else the number of the stand-in, or -1 when there is none. Every server that links the host library can use it, not only SubVulpes.
- **The hook of SubVulpes.** The server of SubVulpes calls `host_stand_in` when it writes the state, the events and the inventory for each client (`packevent`, the objects, the inventory slots). The simulation stays one on the server. Only what each client receives changes. The game packets of S2 for a mod go only to the clients that accepted the mod.
- **No bridge.** A thing with no stand-in (a vehicle of a new kind, a script of the simulation, a map) cannot reach a vanilla client. The host then refuses or holds that client, and the pack tool says so to the author.
- **Limit.** The stand-in is a picture of the new thing, not a copy. A stand-in gun shows the base model, but it fires with the rate of the new gun, because the server computes the shots. The game stays playable, not equal.

### S9. The SDK for a person and for an AI

Goal: a modder, or an AI that helps a modder, makes a mod without reading the source of each tool. The SDK is the folder that `tools/release/make_sdk_package.ps1` builds. This slice changes tools and docs only. It changes no packet, no file format and no rule of the client.

Built already: `model_split.py` has `--list` (the materials as JSON), `--skip` (leave a part out) and `--settings` (the choices of a person in a JSON file that the tool checks as data).

Steps, in this order:

1. **One command.** A program `overrosa` with the subcommands `split`, `convert`, `pack`, `check` and `encode`. Each subcommand calls the code of the tool that exists, so a rule lives in one place. The old programs stay and give the same results.
2. **JSON output and stable errors.** Every subcommand takes `--json`. The result is one JSON object with `ok`, the files that it wrote, the warnings and the errors. An error has a stable `code` (a short word, for example `texture_not_power_of_two`), the file, and one sentence that says what to change. The exit code is 0 for ok and 1 for an error. A tool with a screen and an AI read this and do not parse text.
3. **A check with the rules of the client.** `overrosa check <mod folder>` runs the rules of `media_check`, `pack_mod` and the record parsers on every file, and the limits of `content_limits.h`. It reports what a server would refuse, and it says which client kind the mod needs (the kinds of the request, `dds` included). The C rules are the single source: the command calls a small program that is built from `src/common`, so the Python side does not copy a rule.
4. **Schemas.** A JSON Schema for the settings file of `model_split`, and a description of the keys of `mod.ini`, `items/<file>.ini` and `content/<file>.ini` (the key, the type, the range, the default). A schema is generated or checked against the code in a test, so it cannot drift.
5. **Examples that run.** A folder `examples/` in the SDK: the smallest mod (one sound), a mod with a texture and a model, an avatar split with `--dds`, an item and a vehicle. A test builds each example with `overrosa pack` and checks it with `overrosa check`. This is the example mod of S6b.
6. **A start page and a page for an AI.** `START.md` shows the whole flow in about 10 lines and lists the limits in one table (triangles, sides of a picture, power of two, sizes of files, number of slots). A short file for agents (`AGENTS.md`) tells an AI which command to run for each job, to read the JSON result, and which limits never move. It names the rules of this file that a mod can never break (no code from a server, no arbitrary file).
7. **A setup check.** `overrosa doctor` checks Python, numpy (needed for `--dds` and for fast PNG), and the folders, and says what is missing in one line for each item. It downloads nothing.

8. **An MCP server (after steps 1 to 3).** A small program that gives the commands of step 1 as MCP tools, so an AI client calls `check`, `split` and `pack` directly and reads the JSON of step 2. It has no logic of its own. Rules for it: it works only inside the folder that the person names, it never runs a file of a mod, it never opens the network, and a tool that writes (`split`, `pack`) says in its description which folder it writes. The tools `list` and `check` only read. The server is a second front for the same commands, so a person and an AI get the same answer.
9. **One launcher for SubVulpes and OverRosa (decision first).** The idea of the owner: one launcher in the SDK for both projects. Plan it so that `overrosa` is a launcher with subcommands that other projects can add (a subcommand is a program that follows the JSON rules of step 2). SubVulpes then adds its own subcommands, for example for its server and plugins, and nothing in OverRosa depends on SubVulpes. The shared part is only the launcher, the JSON format and the MCP server. This needs a talk about the layout of the SubVulpes tools before any code, because this repository does not hold them.

Gate: the tests of the tools pass, `overrosa check` and the host agree on every file of the examples (a test feeds the same files to both), and a person who has only the SDK folder and `START.md` builds the example mod without help.

Risk: the JSON output becomes an API that a screen and scripts depend on. Give it a `version` field from the start, and change it only by adding keys.

### S10. A tool for modders (idea, after S9)

A program with a screen for OverRosa and SubVulpes, to make mods and plugins. The model is the launcher of the Source SDK: one window that holds projects, shows every tool, opens the editors, starts the game and builds the package. It has no logic of its own. It calls the commands of S9 and shows the JSON results, so the screen, an AI and a script do the same work.

Parts, in the order that gives value early:

1. **Projects.** A project is a folder with a small file (`project.json`: the id of the mod, the version, the paths, the settings of each tool, the server and the client to test with). The tool opens a project, lists the recent ones and makes a new one from a template (the examples of S9). A project is data only. The tool never runs a file of a project.
2. **The file view.** A tree of the folder of the mod with the slots as folders (`texture`, `sound`, `model`, `items`, `content`, `data`). Each file shows the result of `overrosa check` and its size against the limits. A file that no slot takes is marked. A button adds a file to the right slot, and refuses a wrong name or kind.
3. **The launcher of tools.** A list of the programs, as in the launcher of the Source SDK: the model splitter, the model converter, the encoder of pictures, the checker, the packer, the map editor of the game, and later the tools of SubVulpes (the shared launcher of S9). Each entry has a name, a short text, a command and the settings that it needs from the project. A tool of a person can be added to the list. The list is a data file, so an AI or a script can read it.
4. **Settings by tool.** A form for each tool from the schemas of S9 (for the model splitter: the parts, the budgets, `--dds`, the texture budget). The values go to the settings file of the project, and the command line shows what will run, so a person learns the tool.
5. **Editors.** Open a file in the editor of the person: a picture in the picture editor, a sound in the sound editor, a model in the program that made it, an `.ini` in a text editor. The map and the building editors of the game start with the local mod loaded. The setting for each editor stays in the project, with a default for each file type.
6. **Test in the game.** One button starts the client (and, if wanted, a local server with the host) with the mod loaded, with the folder of the project as a mod folder, and shows the log. The preview of S6b shows one model or one sound with no server. A watch mode repacks and reloads when a file changes. The tool never copies the original game data, and it never writes to the folder of the game outside the mod folder.
7. **The package builder.** One button runs `overrosa pack`: it checks the project, writes the package with the manifest and the hashes, and shows the size of each part and the limits. It can write the package for the Workshop tab (S6) and for a server folder. The build is repeatable: the same project gives the same bytes.
8. **Plugins and scripts, with S8.** A script editor with the API that the sandbox gives, and a test against a local host.

Look and structure (decided with the owner, 2026-12-14):

- **A window of its own, not a terminal.** The look is a handheld computer: phosphor green on dark glass, a monospace font, a frame with a slight curve, scan lines that can be turned off, and the tabs along the top. It is a style for the whole ecosystem (the launcher of tools, the site and the logo take the same look). The window can show a picture or a model beside the text, which a real terminal cannot. The names and the pictures are our own: the look is an inspiration, and no name, logo or art of another game is used.
- **The structure follows the work of game design.** The tabs are the parts of a design document that a team really keeps, and each tab is data that a tool and an AI can read:
  - `OVERVIEW`: the goal and the pillars of the mod (a short text), the version, the versions of the tools that the project pins, the health of the project (the result of `overrosa check`) and the milestones with their tasks.
  - `ASSETS`: the files of the slots, with the check, the size and the budget of each one.
  - `CONTENT`: the tables of the data files (items, weapons, vehicles, looks), as rows and columns with the limits, and a column for the balance numbers that the designer wants to compare (price, damage, speed). A change shows the old value and the new one.
  - `WORLD`: maps, buildings, roles, shops, spawn points and anchors, with the list of what each map needs.
  - `TOOLS`: the launcher of programs (part 3).
  - `TEST`: start the client and the server, show the log, and keep the notes of a playtest (what was tried, what broke, a link to the capture).
  - `BUILD`: the package builder (part 7) and the changelog of the version, written for the player and for the host.
- **Everything is a file in the project.** The text of the overview, the milestones, the balance notes and the playtest notes are plain text or JSON files in the project folder, so a person, a version control tool and an AI all read and write the same thing, and the window is only a view.
- **The toolkit is not decided.** The choice follows the owner decision on the name and on where the tool ships. A first version needs the tabs, the file list with the checks, the table view and the buttons that run the commands of S9.

Safety rules for the tool: it works only inside the project folder and the folders that the person names; it does not execute a file of a mod, a downloaded file or a script of a project; a tool in the launcher list starts only when the person clicks it; and nothing goes to the network.

Open questions for the owner: the language and the toolkit of the screen (a desktop program, or a page that runs on the machine of the modder), whether it ships inside the SDK package, whether it also manages the plugins of SubVulpes, and the name. These stay open. Nothing of S10 is built before S9 is done. The first useful step is parts 1 to 3 on top of `overrosa check`.

### S11. The compatibility pipeline

Goal: three projects move together. OpenSubRosa24 (OSR) is the base game code. OverRosa (OR) adds the mod layer on top of it. SubVulpes (SVS) is a server that takes the shared code from both. A change in one must not break the others, and a change in OR must not break a vanilla client. This slice adds checks and a routine. It adds no feature.

The fear that this slice answers: an update that takes a week, because each project has its own copy and a person moves every change by hand. The answer has two halves. The concept makes the work small, and the tools make the small work automatic.

The concept (how a change travels):

1. **One direction.** A change moves OSR, then OR, then SVS. A fix that SVS needs in a shared file is made in OR (or in OSR, if the file is a base file) and flows down. SVS never edits a shared file by hand, so its copy never drifts, and a new version replaces the copy as a whole.
2. **One owner for each file.** A file list (`docs/ownership.md`, made by a script) names for each shared file the owner (OSR, OR or SVS) and the projects that take it. The owner is the only place where it changes. A file with no owner is a review item.
3. **A small shared core.** What SVS must take is a fixed list (the manifest of the export, part 9), and it stays small. New OR logic goes in OR files, and a base file gets only a one-line hook behind a define. A small hook merges by itself when OSR changes the file around it.
4. **Often and small.** A sync from OSR is a routine each week, not an event. A nightly job runs the sync check (part 2), so a conflict shows on the day it appears. An update of SVS is the export (part 9) plus a run of the conformance kit (part 6).
5. **A version for each handshake.** OR names the version of OSR that it is based on, and SVS names the version of OR that it took. A person reads two numbers and knows if the three fit.

The tools of the parts below make each step of the concept one command. The target: a normal update of OSR into OR, or of OR into SVS, is two commands and a review of the conflicts that the tools listed, not a hunt through files.

Layers and owners:

- **OSR.** The game, the original packets and the base data. OR takes fixes from it (`git fetch upstream`, then a merge or a cherry-pick).
- **OR.** `src/common`, `src/host`, the files of `src/client/overrosa` and the tools. In files that OSR also has, every OR change stays small and sits behind a define (as `SR_OVERROSA_TABLES`) or a clear block.
- **SVS.** Takes the files that `svs-followups.md` lists, and gives plugins an API.

Parts:

1. **The delta list. Built: `tools/base_delta.py` and `docs/base-delta.md`; the sync check (part 2) is `tools/sync_check.py`. Both have tests in `tools/test_sync_check.py`.** A script (`tools/base_delta.py`) lists every file of the base that OR changed since the import (`docs/base.md`: tag `v0.3.1` of OSR, commit `999b24b`), with the size of the change. It writes `docs/base-delta.md`. A change in a base file that is not in the list is a review item. The list is the map of where an update from OSR can conflict.
2. **The sync check.** `tools/sync_check.py` fetches `upstream`, lists the new commits of OSR since the last sync (the commit is in a marker file), and tries each one in a scratch worktree: it reports a clean pick, a conflict (and the files), or a commit that touches a file of the delta list. After a sync, the marker moves. A person decides on each conflict, and the check shows where to look first.
3. **The contract.** What SVS and other hosts rely on is frozen and checked:
   - **The API snapshot.** A script reads the public declarations of `host.h` and of the headers that SVS takes (`wire.h`, `content_limits.h` names) and compares them to a saved snapshot. A new name is fine. A removed or changed name fails, unless the version of the API went up and the change is in the changes file. The snapshot lives in the repository.
   - **The packet vectors.** Golden bytes for the packets of a vanilla client and server (the join, the state, the shop, event 5) and for each OR packet. A test fails when a golden byte changes. The vanilla goldens prove that a server without OverRosa support keeps working.
   - **The negotiated bits.** A new feature gets a capability bit. A peer that does not know the bit never gets the feature. The bits are a table in `protocol.md`, with the version that added each one.
4. **The base mode.** The build with the OR defines off (the verification build that keeps the 64 item union) must still pass the base tests. This proves that OR does not change the game when it is off.
5. **The gate. Built (2026-12-14): `tools/gate.py` runs the steps of `.github/workflows/ci.yml` in order, so the gate and the CI cannot drift (`--list`, `--job`, `--keep-going`, `--from`). The Python tests of the tools are now CI steps. The API snapshot (`tools/api_snapshot.py`, `docs/api-snapshot.txt`) and the golden bytes of the OverRosa packets (`test_wire_golden`) are CI steps too, and `docs/changes-for-hosts.md` holds the rules and the first entry. Still to add: the base mode build.** One command (`tools/gate.py`) runs what must pass before a merge: the unit tests, the smoke scenarios (never while the game is open), the replay of the fuzz corpus, the API snapshot, the packet vectors, the base mode build, the check that no original data or `config.txt` is in the commit, and the check of the style of the docs. CI runs the same command, so the local result and the CI result match. A new feature adds its own tests to the gate in the same change.
6. **The conformance kit for SVS.** A small program and a list that SVS runs in its own tree: it loads the host library with a test mod, joins a test client, and checks the offer, the download, the registry numbers, the presentation packets and the vanilla join. When it passes, the port is right. The first version works against the files of `svs-followups.md`. SVS adds a CI job that runs it.
7. **The release train and the changes file.** One changes file for integrators (`docs/changes-for-hosts.md`): for each OR version, what was added, what is deprecated and what SVS must do. A name stays for at least one version after it is marked deprecated. A new tag of OR names the version of OSR that it is based on, and `svs-followups.md` is updated in the same change.
9. **The host module for SVS (exists in SVS, to be fed here).** SVS already vendors the host module of OR in `src/overrosa/`, with a pin (`PIN.txt`: the OR commit and the SHA-256 of each file), an update script (`tools/overrosa/update.ps1`) and a CI check that fails on a hand edit (`tools/ci/check_overrosa_pin.py`). This slice keeps that system and does not build a second one. What OR adds: the list of files is a manifest that OR owns (`docs/svs-manifest.txt`, the include closure of the host, checked by a test here so a new include cannot leave the list), and the update script of SVS reads it. A new `common/*.c` that the host needs reaches SVS with no edit of the script. `files.c` of OR is never vendored (SVS has its own `files.h` and `files.c`; the clash is solved by the include order of its CMake).
10. **The base files that OR changed (patches). Built: `tools/export_base_patches.py` (tests in `tools/test_export_base_patches.py`).** SVS has its own copy of the game server code and edits the same files as OR (the item table, the protocol width, the packet code). A merge cannot serve here, because SVS must not take the client. OR exports the changes to the server files as patches (`tools/export_base_patches.py`: `git diff` from the base commit of OSR, for the files of a list, one patch for each topic, for example the item table, the wide protocol and the packet filter). SVS applies them with a three way apply (`git apply --3way`), which finds a conflict only where SVS changed the same lines, and `rerere` remembers a resolution. The list of the files and the topics is `svs-followups.md`, which becomes the index of the patches.
11. **The plugin API stays manual, by design.** SVS has its own plugin API (the tables `Sv*`, the ABI rules, a Lua runtime). A change of the host or of the limits reaches the plugin API only through a person, who reads the changes file (part 7). The tools make everything around it mechanical, and the ABI snapshot test of SVS (`tests/abi_snapshot`) tells that person what moved.
12. **The OSR side of SVS.** SVS imported the base as a snapshot (`svs-base`), so it has no common history with OSR, as OR had. The same anchor is made once (a merge with the strategy `ours` of the last commit of OSR that SVS took), then `git merge upstream` brings new commits. SVS removed the verification folders of the base, so each merge reports "deleted by us" for files in them. A small script resolves those files by keeping them deleted.
8. **The two-way rule.** A fix to a shared parser goes to OSR first (`docs/base.md`). A change that SVS needs goes through the changes file, never through a private edit of a shared file in SVS.

Gate for the slice: a change that removes a host call, or changes a vanilla packet, fails the gate, and a clean update from OSR with no conflict passes it with no manual work.

Risk: the SVS tree is not in this repository. The conformance kit and the snapshot are written here, and SVS must adopt them. Until SVS runs the kit, the promise holds only for OSR and OR.

Order for the work before OR rests (decided with the owner, 2026-12-14): S11 first, in small steps (the gate, the API snapshot and the packet vectors, then the delta list and the sync check), so that every later change is checked. Then the rest of S3 (items of any kind), the rest of S4 (cars), the models of players (S5c and S5d, the looks of humans), and last S8 (scripts), the largest. S6, S6b, S9 and S10 come after, as the owner decides.

### S12. Texts of the game as data (idea, written 2026-12-14)

The owner wants a better way to change the texts of the game. A mod must be able to:

- change and show the name of a weapon, an item, and other things that have a name in the game (a car, a place, a menu line);
- add companies, rename them, or remove them. The companies are part of the map (S5b): the map says which buildings belong to a company, so a mod that removes a company must also say what its buildings become;
- other texts of the game, such as the lines of the mission screen that now say "Megacorp" and "corporation".

Draft of the design, to settle before any code:

- One file kind, `text/<file>.ini` (a new slot of the fixed table, with limits), with a section for each group of texts: `[names]`, `[companies]`, `[lines]`. The key is a stable id (for an item, its record name from S3), the value is the text.
- Every text has a size limit and a character set (the font of the game), and the client checks each one. A text is data only, never code.
- A name from a record (`name=` in `items/*.ini`) stays the first choice. S12 covers the base things that have no record: the 27 base items, the base cars, and the fixed lines.
- A language is a mod. Two mods that change the same text follow the order of the offer (the later wins).
- Companies need a company table with a limit, like the item table. The map (S5b meta chunk) points at a company by number, and a map with a removed company needs a stand-in rule (S7).
- A vanilla client keeps the base texts, so a server with this mod holds or refuses it, like S3.

Open questions: where the game keeps each text today (the hook list in `docs/hooks.md`), how many companies the code allows, and whether a name change must reach the plugin API of SubVulpes.

### S13. Speed and memory (idea, written 2026-12-15)

The owner wants the game to run on a weak device in the end. The test target is a Galaxy Pocket (an old, small Android phone). Plan for later, after the formats and the API are stable (S5c, S5d, S8):

- Measure first: the time of a frame (CPU and GPU) and the memory in a full match, with a smoke script. No change before a number.
- Cheap wins first: skip the skinning and the spring bones of humans that are far or off screen, fewer triangles and joints for a far human, no work for a model that does not change.
- Memory: the 2 GB limit of a 32 bit process, and the real limit of a small phone (much lower). Check the size of the tables and of the skin models.
- Bigger steps only if the numbers ask for them: a 64 bit build of the native client, a new renderer (Vulkan or GLES), and a port to Android. The hook path cannot go 64 bit, because the original game is 32 bit.
Prior art for the fixes (2026-12-15), and what OverRosa takes from it. The search was wide first (voxel games, physics engines, culling papers) and then narrow (the exact loops that the numbers point at):

- The walk of a ray through a grid, one cell at a time, with two compares and one add for each cell: [Amanatides and Woo, 1987](https://www.eecs.yorku.ca/~amana/research/grid.pdf). The `raycast` of the game takes fixed steps of 1/256 block and looks up a sector at each step, so one block is looked up about 1.5 times. A cache of the last block of a ray gives the same marks, but it did not make the `raycast` faster (see the measure below), so it was not kept. A real walk by cell changes which blocks a ray marks (it never skips a corner), so it is a change of behavior and needs the owner to see it.
- Visibility by a graph of sections that is walked from the camera, in place of rays: the cave culling of Minecraft ([Tommo, 2014](https://tomcc.github.io/2014/08/31/visibility-1.html), [part 2](https://tomcc.github.io/2014/08/31/visibility-2.html), 50 to 99 percent of the geometry culled), and the graph culling of [Sodium](https://modrinth.com/mod/sodium/changelog?l=fabric), which reports 25 to 45 percent faster culling in one release and an asynchronous graph culling in the last one. The weak point of the method is a path that light could not take, so it culls less, never more. The sectors of the game (8 blocks) are the same kind of unit. It replaces 10240 rays with one walk over sectors, so it is the larger step, not the first.
- Hidden geometry on the CPU: the hierarchical Z-buffer ([Greene, Kass and Miller, 1993](https://www.cs.princeton.edu/courses/archive/spring01/cs598b/papers/greene93.pdf)), the software depth buffer of Intel for the same job ([GDC 2013, up to 8 times in their scene](https://www.intel.com/content/www/us/en/develop/articles/software-occlusion-culling.html)), and its masked form ([Hasselgren, Andersson and Akenine-Moller, 2016](https://diglib.eg.org/handle/10.2312/hpg20161189), used by Frostbite and Umbra, according to the paper). The Demo spends 14 ms in `renderinterior` and 13 ms in `renderdepth`: this is where it would help. I found no source on a shipped game of 2023 or 2024 that uses Hi-Z, only a 2025 voxel paper ([Aokana](https://arxiv.org/html/2505.02017v1)).
- A solver that skips what is at rest: [Box2D 3.0](https://box2d.org/posts/2024/08/releasing-box2d-3.0) (soft step solver, sleeping by islands, graph coloring that is kept between steps, [SIMD](https://box2d.org/posts/2024/08/simd-matters/)) and [Jolt in Horizon Forbidden West](https://guerrilla-games.com/read/architecting-jolt-physics-for-horizon-forbidden-west) (islands built each step, a whole island sleeps when all its bodies rest). The list of slots in use is the cheap first part of the same idea. A body that sleeps changes the physics, so it needs a test that is not a hash.
- The cost of the layout: a loop that strides through memory can miss the cache at almost each step ([Android, 2015](https://android-developers.googleblog.com/2015/07/game-performance-data-oriented.html)). A record of the game is large (human 0x2b64 bytes, object 0x8230, item 0x1ac), and the solver reads a few fields of each.
- A loop that falls behind: [Fiedler, fix your timestep](https://gafferongames.com/post/fix_your_timestep/) names the spiral of death and the usual limits (a cap on steps for a frame, a cap on the delta). A client that plays on a server cannot drop ticks, because its clock follows the server, so the cure here is a cheaper tick, not a cap.
- Draw calls: [AZDO](https://www.slideshare.net/slideshow/gl-efficiency/32590355) and multi draw indirect ([NVIDIA sample](https://docs.nvidia.com/gameworks/content/gameworkslibrary/graphicssamples/opengl_samples/multidrawindirectsample.htm), 0.4 ms against 5.6 ms of CPU for 44 thousand objects in their test). Not measured here: first count the draw calls of a frame.
- A screen share or a capture program and the frame time: the sources found are indirect. OBS reports that the method of capture and vsync change the stutter ([forum](https://obsproject.com/forum/threads/obs-causes-stutter-in-my-games-when-set-to-game-or-window-capture-but-not-when-using-display-capture.184465/)), and NVIDIA shows that a gap in the GPU queue is a stutter ([GPUView](https://developer.nvidia.com/content/are-you-running-out-video-memory-detecting-video-memory-overcommitment-using-gpuview)). No source on Parsec itself. The NVIDIA note of the client README ("Prefer layered on DXGI Swapchain") is the one measure that exists. The next step is a run with the share on and a tool that shows the time of the present ([PresentMon](https://www.tomshardware.com/uk/reviews/presentmon-performance-directx-opengl-vulkan,4740-3.html)).
- Not used: the ray marching of Teardown ([Wittens, a frame of Teardown](https://acko.net/blog/teardown-frame-teardown/)) is a renderer for voxel volumes, not for the sectors of this game.

Measured on 2026-12-15 (light editor world, real clock, no avatar; the PC has 4 cores):

- A tick cost 7.5 ms and the game ran about 5 ticks in each frame of 73 ms. Of a tick, 85 percent was the bond solver. The world had only 252 bonds and 48 particles, so the cost was not the bonds: each of the 32 passes of a tick read all the slots of the pools (1024 items, 1024 objects, 512 humans), most of them empty. The solver now builds a list of the slots in use once for each tick (`bond_active_objects` and two lists in `bonds.c`), in the same order. Result: 35 ms to 2.4 ms for a frame of 5 ticks, a tick of 2 ms, a frame of 50 ms. The hash of the physical state of 379 frames of the Demo is the same before and after, and the same in two runs (`SR_PHYS_HASH=1`, seed and tick clock fixed).
- A slow frame makes more ticks in the next frame, and each tick costs time: a small loss of time can grow. The tick clock of the game is the reason for the feel of a fast game at a low frame rate.
- Other load on the CPU does little: 4 busy processes on 4 cores add 16 percent to the median frame (`tools/cpu_load.py`). The spikes that the owner saw with a screen share come from the GPU and the compositor (the swap of the buffers took 100 to 500 ms), not from the CPU. Not yet measured with a share on, in a clean run.
- The `raycast` gives 281 thousand steps in a frame (80 by 128 rays, most of them end before 48 steps) and each step costs 63 to 75 ns, about 200 cycles. That is the cost of waiting for memory: each step reads the chunk index, the chunk, and then a sector record that is larger than a page, and a ray jumps from one record to another. Two changes that keep the result the same (a cache of the last block of a ray, and one float to int conversion for each ray instead of three for each step) gave no gain beyond the noise (20.3 to 19.0 ms in the Demo, 17.1 to 18.4 ms in the light world), so they were not kept. The hash of the sectors that the rays mark (`ray_hash`, with `SR_PHYS_HASH=1`) was the same in all the frames, but the camera of the scripts hardly moves (1 to 3 different values), so the check proves little for a camera that moves. A gain needs less memory traffic: a walk over the graph of sectors from the camera (it never misses a sector, but it marks more of them), or a small summary of each block that fits in the cache. Fewer rays is not safe: a sector that no ray crosses is not drawn.
- The table of the blocks between the rays (`SR_RAY_CACHE`, on by default): the rays next to each other cross the same blocks, so a block that a ray already marked with the same or a wider set of marks is not looked up again. The check `SR_RAY_CACHE=2` casts the rays twice from the same state, with and without the table, and compares the marks of all sectors: 0 sectors different in 758 frames with 226 different views of the camera (a walk and a turn, `perf_demo_move.txt`). The `raycast` went from 20.8 to 8.3 ms, and the frame from 61 to 49 ms in the Demo. The check of two runs of the same script does not work for a script that walks: the physics of the run differs from the 76th frame on, in both builds.
- The PC of the owner has an Intel HD Graphics 5500 (a graphic chip inside the CPU) and 4 logical CPUs. The GPU takes 22 ms for a frame of the Demo (p95 31 ms, with a timer query of OpenGL, column `gpu_ms`), the CPU about 25 ms, in parallel. For 60 frames a second both must be below 16 ms, so the CPU work alone is not enough. A chip inside the CPU shares memory and heat with it, and a screen share that encodes video uses the same chip. During one test run the system was at 85 to 97 percent of the CPU while the game used about 1.5 CPUs: the rest was other programs (a chat program took 76 percent of one CPU).
- The option "Set CPU affinity" (`setcpuaffinity` in `system.c`) puts the whole process on CPU 0. The native client has no button for it and never calls it (the key stays in `config.txt` so that the file reads the same). The game applied it only when the options screen closed, never at start, so a PC with `setcpuaffinity=1` ran on all CPUs until the first visit to that screen. The original game needed it for its clock by CPU cycles (`rdtsc`), and the clients of OverRosa use the clock of the system. The owner has it on (`setcpuaffinity=1` in the config). The log writes the mask (`affinity`) and the priority class (`priority`) of each frame, to see whether it is active in a real game. The client now runs at above normal priority (`process_priority.c`, `SR_PRIORITY=high` or `normal` to change it).
- The log of a real game: `tools/play_logged.ps1` starts the client with `SR_FRAME_LOG=1`, writes `work/logs/play_<time>.csv` and prints the table and the slowest frames when the game closes. New columns: time (`t_ms`), `gpu_ms`, CPU of the process and of the system, memory, page faults, window size, full screen, the affinity and the priority, and the window events (minimize, maximize, restore, resize, focus) of each frame. Not in the log yet: the number of draw calls and triangles (the draw calls are made in 64 places of the adopted files, so a count needs a change in each), the heat and the clock of the CPU, and the use of the GPU by other programs.
- A real game of the owner (12 minutes, `play_logged.ps1`, 14000 frames): the Demo costs 2.5 ms for a tick. A game of rounds (game type 3, the Start button) is a lobby of 224 bonds for one minute, then the round builds a world of 3508 bonds and 584 particles, and a tick costs 5.5 to 8 ms (bonds 3.3, objects 1.9, humans 0.7, wheels 0.6). `tools/smoke/perf_round.txt` makes the same scene with no socket (the click on Host turns the network off, so nothing goes to the master server): 6.5 ms for a tick, frame 43.5 ms, GPU 28.5 ms, like the real game.
- In that scene the frame is serial on the CPU: 23 ms to build the draws (`work_ms`: renderdepth 4.3, rendersectorshadow 4.6, renderlandscape 4.2, renderinteriorwindows 3.1, renderatmosphere 1.6) plus 19 ms of ticks (3 ticks). The GPU (28.5 ms) runs under the ticks and is not the limit there. When another program uses the CPU or the GPU, everything gets 1.3 to 2.5 times slower, and a slow frame runs more ticks in the next one (after a frame over 100 ms the next frame has a median of 102 ms), so the game stays in the slow state. The cure is a cheaper tick and cheaper draws, not a cap on the ticks.
- The tick of a round, per tick (`perf_round.txt`, new zones of the frame log): bonds 3.3 ms, objects 2.0 (move 1.4: contacts with the level 0.8, wheels 0.4; contacts between objects 0.45; update 0.14), humans 0.7. In the bond loop, by type (a throw away counter of cycles): the springs between two particles (type 0) are about 54 percent of the loop, 17600 runs for a tick at 66 cycles each; the wheels against the level (type 5) are 29 percent, 2800 runs at 220 cycles; the rest is under 7 percent each. A bond with a mode of two bits runs in 8 of the 32 passes, so most springs run 8 times for a tick.
- A switch for tests of the draw, with no new build: `SR_AB_SKIP=name,name` skips passes in all frames, and `SR_AB_ALT=name,name` skips one pass for a block of frames (`SR_AB_BLOCK`, 30 by default), then none, then the next one. The log has the column `ab_state`. `tools/ab_stats.py` pairs each test block with the blocks of full cost on both sides (a drift of the PC cancels), and prints the mean change and two standard errors, with an optional SVG chart. The scene is `tools/smoke/perf_round_ab.txt` (about 3 minutes). The passes are in `src/client/setup/ab_switch.h`. The CPU timers around GL calls are not a cost: when the GPU is slow, the driver waits in the next call, so the wait shows in that timer (the sector shadow draw skipped gave the same 5.7 ms in its timer). Only the GPU time of the log and this switch measure a cost.
- Result of the switch in the round scene (1024x640, GPU ms that the pass costs, mean of 4 to 8 pairs): the whole depth pass 10 to 19 (a third to a half of the frame); inside it, the shadow of the models 1 to 5, the depth of the interiors 4 to 7, the shadow of the interiors 1 to 5 (uncertain); the shadow of the sectors 0 to 2, the depth of the landscape 0, the copies of depth, the two full screen quads and the blur 0. The color pass: the sectors, the landscape, the interiors and the models 0 to 3 each. Another run on the same code gave bars of more than 5 ms, so a result under 3 ms needs more pairs. The draw of the 182000 vertices of the sector shadow volumes (12972 volumes, 462 in the view) is cheap, so a cull by frustum is not worth it now.
- Prior art for the physics side (read before the design, as the rule asks): the broad phase of other engines is sweep and prune (Bullet, PhysX, Havok; [Buss, enhanced sweep and prune](https://mathweb.ucsd.edu/~sbuss/ResearchWeb/EnhancedSweepPrune/SAP_paper_online.pdf)), a hash grid ([GPU Gems 3, chapter 32](https://developer.nvidia.com/gpugems/gpugems3/part-v-physics-simulation/chapter-32-broad-phase-collision-detection-cuda)) or a tree of boxes (Box2D, Bullet `btDbvtBroadphase`, the quad tree of [Jolt](https://github.com/jrouwe/JoltPhysics/discussions/139)). All of them also let a resting island sleep: Box2D keeps sleeping islands in their own solver sets and makes no contact for them, Jolt puts an island to sleep when every body is at rest and wakes it when an awake body touches it, Bullet has a deactivation time and thresholds ([Box2D source](https://github.com/erincatto/box2d), [Jolt documentation](https://jrouwe.github.io/JoltPhysics), [Umbra devlog on an AABB tree and sleep](https://pavankrao-qlp.github.io/portfolio/blog/custom-engine-devlog-5--umbra--physics-part-4-aabb-tree-broadphase-and-sleep-optimization)). Not read yet: the Jolt slides of GDC 2022 and the blog of Box2D 3.0. What this means here: the broad phase is not the problem (the pairs of objects cost 0.45 ms and have a box test already). The cost is the solver work for bonds that do not move, so sleeping is the standard answer. But sleeping changes the physics (a sleeping island does not run, so the bits differ), and the client and the server must agree, so it needs a test that is not the hash.
- A frame of 1 to 12 seconds, 90000 page faults and 5 to 7 s of CPU: the load of a map or a server (5 in 12 minutes, in the log of the owner). Not studied yet.
- What is left (light world, per frame): `raycast` 18 to 22 ms (80 rows of 128 rays, up to 48 steps each, one sector search for each step), `renderlandscape` 5 ms, `renderdepth` 4 ms, `rendersectors` 2.5 ms. In the Demo: `renderinterior` 14 ms, `renderdepth` 13 ms, `rendersectors` 11 ms, `buildsectorshadow` 5 ms.

- Keep a quality setting (for example: spring bones, shadow bodies and dual quaternion skinning off) so that a weak device can turn off the costly parts.

Prior art for the measuring (2026-12-15), and what OverRosa does with it:

- A frame time in milliseconds, with the median and the percentiles (p95, p99), not the mean and not the FPS: [Unity](https://unity.com/how-to/best-practices-for-profiling-game-performance), [Intel](https://www.intel.com/content/www/us/en/developer/articles/technical/unreal-engine-optimization-profiling-fundamentals.html), [Android](https://developer.android.com/games/optimize/framerate). The log `frame_log.csv` (`SR_FRAME_LOG=1`, `src/client/setup/frame_log.c`) keeps each frame, and the numbers are read as median, p95 and worst.
- A scripted scene and the same run every time, with a gate on p99 only after a baseline exists: [a guide for CI](https://bugnet.io/blog/how-to-test-game-performance-regression-in-ci). The smoke scripts `perf_editor.txt` (light world) are the first scenes. More scenes are needed, because one scene does not say which part got slower.
- Marked zones for the cost of each step of a frame, and a sampling profiler for the inside of a step: [Tracy](https://github.com/wolfpld/tracy) has both (instrumented zones and sampled ghost zones, and GPU zones for OpenGL). The game already has timers by step (`starttimer` and `stoptimer`), so the log uses them first.
- The GPU time: the loop ends each frame with `glFinish`, so the time of the GPU hides in the wait. A timer query of OpenGL is the usual cure, and it is added only if the CPU does not explain the time.
- For a weak mobile GPU: few draw calls, bind once and draw many, opaque before transparent, and a test with a small window to see if the game is limited by the fill rate: [Arm](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/it-s-just-criminal-examples-of-performance-thrown-away-in-real-apps-part-1), [Godot](https://docs.godotengine.org/en/stable/tutorials/performance/gpu_optimization.html).

## 5. What a mod can do

| Wish | By data | By a script (S8) |
| --- | --- | --- |
| A new gun that fires like a base gun | Yes (S3) | Not needed |
| A gun with a new effect (an explosion, a new rule) | The look and the numbers | The effect |
| Two versions of a base car, one faster | Yes (S4) | Not needed |
| A van, a truck or a trailer | Later (own builder) | Possible |
| A new helicopter or train, a vehicle of a new kind | No | Yes, through the physics API of S8 |
| A prop or a ramp | Yes (S5) | Not needed |
| A new kind of entity with its own behavior (police, an animal, AI) | The look and the objects | The behavior. A plugin of SubVulpes can do it on the server too |
| New character models | Yes (S1, S2b) | Not needed |
| A new screen, menu or HUD | Widgets (S2) | Yes |

### Data and scripts: one contract (D6)

Data comes first. A script is for the advanced work. Both use one shared contract: the same records, the same names and the same registries.

- **What data does well.** A record has a fixed shape, so the shared rules check every field and every limit before it enters a table. The host, the pack tool and the client check it in the same way. It is fast, it has no state, and a hostile file can only fail a check. Most content is data: a gun like a base gun, a car from a template, a sound, a look.
- **What needs a script.** A rule that the game does not have: a new effect, a new behavior, AI, a new UI, a new kind of entity. A record cannot say "when". A script costs more: a sandbox, a time budget, a memory budget and an API to keep stable.
- **The shared contract.** A script never makes its own kind of item or asset. It reads and changes the records of the data (an item type, a vehicle template) and uses the keys `<mod id>:<name>` of the registries. So a mod can start as data and add a script later with no change of its records. The limits of `content_limits.h` apply to both.
- No Lua code is built now. Section 8 is the design.

## 6. Acceptance demo

The target: one mod adds a gun with its own model, its own texture and its own sound. A player buys the gun on a game server and fires it. S1, S2 and S3 exist to make this work.

- The mod is a folder in the repository: `demo/mods/demo-gun`, with `mod.ini`, `model/demo_gun.csm`, `texture/demo_gun.png`, `sound/demo_gun_fire.wav` and the item record `items/demo_gun.ini` (S3).
- The item record names its files by key: `model=demo-gun:demo_gun`, `texture=demo-gun:demo_gun`, `sound=demo-gun:demo_gun_fire`. The registries of S1 resolve a key to a number on the server and on the client in the same way (`asset_registry_find_key`). So S3 needs no change of S1 or S2 for the files.
- The test: a smoke scenario joins a game server with the mod, buys the gun, fires it, and checks that the sound number and the model number of the shot are the numbers of the mod.
- The demo waits for S3. It is not built now.

## 7. Platform

- **Dependencies.** A key `requires=<mod id> <minimum version>` in `mod.ini`, one line for each mod. A mod whose dependency is missing or older is left out with an issue. The name is close to the key `required=` (a mod that a client must take). Decided by the owner (2026-12-08): the name stays `requires=`.
- **Overrides from the config of the server.** The owner of a server sets the final `required` mark of a mod and adds download addresses in the config of the server, not in the files of the mod. The host takes them as `HostModOverride` (section 10). A mod that a Workshop item brings stays as the author made it. SubVulpes uses this in place of a copy of the mod with rewritten files.
- **Load order and conflicts.** The order of the offer decides. A later mod wins a slot or a path. The log of the host and of the client names each conflict: the path, the mod that wins and the mod that loses.
- **An example mod and a preview mode.** Slice S6b.
- **Budgets for each mod.** The shared rules in `src/common` check them, so the host, the pack tool and the client agree. No budget has a fixed value yet (D4). Each budget is a named constant in `src/common/content_limits.h`. The values of today (8192 vertices and 8192 triangles for each model, 20 sounds and 8 widgets for each second) are only the first values of those constants. A mod above a budget is left out with an issue, like a full registry.
- **Benchmark.** A tool makes mods with N items, N sounds, N textures and N models (N from the command line). A script runs them on a server and a client at the limits of `content_limits.h` and measures the tick time, the frame time and the memory. The owner picks the budgets from these numbers.
- **Files from websites.** Decided (2026-12-08, for 0.2): the client downloads from the four hosts of GitHub only. The list of the player, the question about websites and the tab `Trusted Websites` are removed, and the host leaves out any address that is not on GitHub (`protocol.md`, `consent-screen.md`).
- **Plugins that use OverRosa without a mod.** Decided (2026-12-08): a plugin of the server (SubVulpes) may call the OverRosa API (sounds, widgets and the later calls) even when it ships no mod. Such a plugin makes the server depend on OverRosa: it needs a host with OverRosa on, and a vanilla client gets no effect from its calls. This is allowed. The docs must say it: the manifest of the plugin names the capability `overrosa`, and the page of the plugin says that OverRosa is required. Without OverRosa the calls return `SV_UNAVAILABLE`, so the plugin does not crash.
- **A bridge that removes the dependency (idea, 2026-12-08).** Like ViaVersion in Minecraft, the host can translate a call for a client that cannot use it. The plugin makes one call. The bridge sends the OverRosa effect to a client with OverRosa, and the vanilla equivalent to any other client. A sound maps to a base sound, a widget to a chat line or a base HUD text, and a new item or look to its stand-in (S7). A call with no vanilla equivalent is dropped, and the call returns `SV_UNAVAILABLE`. The manifest of the plugin then names the capability as `overrosa=optional`, not required, and the server needs no OverRosa to run the plugin. The limit is the one of the stand-in: the vanilla client sees a picture of the effect, not the effect. The bridge needs a table of the vanilla equivalents for each call. Build it with S7, after S3.
- **Room in the registry.** A registry entry can get cost fields (vertices, triangles, seconds of sound) next to its number. The registry then refuses an offer over a budget of a kind, in the same way as it refuses an offer over its size today.

## 8. Scripting design

Design only, slice S8. No code is built, and the folder `scripts/` stays refused until S8 is built. It fixes the shape of `mod.ini` and `scripts/` before anyone depends on them.

- **Where it runs (owner, 2026-12-15).** Every piece of code that a mod brings and that runs outside the server is Lua 5.4 in a sandbox: the UI, and also the simulation that the client computes (the behavior of a weapon, of an item, of a car). One state for each mod. The client never runs native code from a mod. The server may run the same Lua files, or a native plugin of the owner of the server (SubVulpes), because the owner trusts his own server. The server stays the authority.
- **One Lua runtime, shared with SubVulpes (owner, 2026-12-15).** SubVulpes already runs Lua 5.4 for its plugins (`src/plugins/runtime_lua.c`, `docs/sdk-lua.md` of SubVulpes): the source is fetched with a fixed SHA-256 (`tools/sdk/fetch_runtimes.py`), the pattern matcher of the string library is changed to spend from the work budget, and the limits are counted four ways (instructions, patterns, allocations, a clock check). It removes `io`, `os`, `package`, `debug`, `require`, `print`, `string.dump`, `math.random` and `math.randomseed`. OverRosa does not write a second sandbox. S8 starts with this step: move the core of that runtime (the state, the limits, the hooks, the fetch tool with its hash) to `src/common` of OverRosa as one shared file set, and SubVulpes takes it back through its pin (`src/overrosa/`), like the host module. The direction stays OSR to OR to SVS. The API of each side (the plugin API on the server, the API of the mod on the client) stays on top of the core. This needs the session of SubVulpes to agree, because the file moves. The limits of a mod (memory, work for each tick and each frame) are a decision for the owner and start from the values of `docs/sdk-lua.md`, then we measure.
- **What it can do.** Change the simulation: new rules, new item and vehicle behavior, new kinds of entity, AI, forces on the physics, a new UI. The API grows by areas: entities, physics, items, players, HUD and menus, sounds and effects.
- **The same script on both sides.** The simulation runs on the server and on the client, so a script of the simulation runs on both, from the same file. The API gives the time of the game tick and a random source with the seed of the round. A script has no clock and no random source of the system, so both sides compute the same result.
- **The server is the authority.** When the client computes something else, the state of the server wins, as for the base game today. A client with a changed script gets no advantage. A script can also run only on the server (AI, rules) or only on the client (a menu, the HUD).
- **What `scripts/` holds.** Text files `scripts/<name>.lua`, at most 64 files and 256 KB for a mod. `mod.ini` names the entry files (`server=main`, `client=ui`, `shared=rules`) and the capabilities. No binary file, no bytecode.
- **Capabilities.** The consent screen shows what the scripts of a mod can do on the computer of the player: `hud`, `sound`, `input` (keys while a menu of the mod is open), `menu`. A script of the simulation needs no capability: it acts only inside the game.
- **Budgets.** A time budget for each tick and each frame (start value 2 ms for all scripts) and a memory budget for each mod (start value 64 MB). A script above a budget stops, the log says why, and the server or the client goes on without it. We will measure the values.
- **The plugins of SubVulpes.** A plugin is native code of the owner of the server, on the server only. A script comes with a mod and runs on both sides. A plugin can call the scripts of a mod and the other way round, through a small API with checked values.
- **A vanilla client.** A mod with a script of the simulation refuses or holds a vanilla client. A mod with a client script only (a HUD) keeps it in.
- **What stays impossible.** A script cannot read or write files, open a socket, load native code, read another mod without its API, or see the memory of the game or of the computer.

## 9. Questions for the owner

1. **Order.** Decided (2026-12-08): S1, S2, S3, S4, then S5. S1 and S2 keep vanilla clients in the game. From S3 on, a server with the mod refuses or holds a vanilla client.
2. **First target.** S3 (guns and items) first. Items cost less, because the record exists. Cars follow in S4.
3. **The 64 item limit.** Decided (2026-12-04), changed by D2 and D4 (2026-12-09): the first step of S3 moves the table to its own array with the size of `content_limits.h`.
4. **A new entity.** Section 5 says that new behavior is code. SubVulpes plugins can give that behavior, with the data of a mod for the look. Partly decided (2026-12-08): a plugin may depend on OverRosa without a mod (section 7). The split of the look and the behavior for 0.2 to 0.4 is still open.
5. **Naming of the releases.** S1 and S2 can ship as 0.2. S3 and S4 are large and can each be a version. The tag text is yours.

### Decisions of 2026-12-09

- **D1. The plugin API.** The existing calls of the plugin API of SubVulpes get wider number limits when OverRosa is on. When OverRosa is off, a call over the old limit returns the same error as today. A new table `SvOverRosa` holds only what is really new (register an item, a model, a sound of a mod). The plugin API lives in SubVulpes. This plan only records the decision.
- **D2. The item table.** The move of the item table to its own array is done here first, in the `opensubrosa_server` and the client of this repository, so it can be tested. SubVulpes follows later (`svs-followups.md`).
- **D3. The hold of a vanilla client.** A held vanilla client keeps the screen that lets it download the client. The text of that screen is not decided.
- **D4. Budgets and limits.** No fixed values now. Every limit and every table size is a named constant in `src/common/content_limits.h`. The item table gets a very high size by default, within the limit of the wire (1024 today, see `modular-audit.md`). The benchmark tool (section 7) measures the cost.
- **D5. S5.** It stays in the plan as the last slice, because of its attack surface.
- **D6. Data and scripts.** Data first, scripts for the advanced work, one shared contract (section 5).
- **D7. Versions.** Only the owner and the team use these versions. The plan does not depend on a version number.
- **D8. Records in sections (2026-12-10).** A data file holds many records, each in a section `[<name>]`, so a mod with thousands of items needs few files. A file with one section is the same case. The record is named `<mod id>:<name>`, and the order of the sections in the offer gives the numbers. A bad section is refused with its reason and the other sections stay. The limits of size, count and name rules apply to each section and to the file. This holds for `items/`, `vehicles/` and the objects of S5.
- **D9. Two groups of fields (2026-12-10).** A data record has shared fields and server fields (S3, S4, S5). The offer and the download carry the shared fields only. The server group never reaches a client, so a client cannot read the balance of a server. The reader checks each field against its limit on both sides.

## 10. Host API changes

All old calls work as before. A server that uses the host library adds `src/common/asset_registry.c` to its build. The plugin API of SubVulpes is not part of the host library: D1 (section 9) applies to it.

- New (S5): `host_content_build`, `host_content_item`, `host_content_vehicle` and `host_content_free` (`src/host/host_content.h`): the type number of an item, a car or a prop of a mod, for a server that has no game code. It is a module of its own, so a server that does not call it adds no file to its build.
- New: `host_play_sound` and `host_show_widget` with `HostWidget` (`host.h`). They make the packets of S2, within a budget for each client and each second.
- New: the answer flag `WIRE_ANSWER_GAME_PACKETS` and the readers and writers of the game packets (`wire.h`).
- New: the host drops a packet of the types 0x42 to 0x4A that a peer sends, as it drops a ring. The game never sees one.
- New (S2b): `host_show_effect`, `host_set_look`, `host_set_camera`, `host_set_tint`, `host_set_sky` and `host_set_marker` with the structs `HostEffect`, `HostLook`, `HostCamera`, `HostTint`, `HostSky` and `HostMarker` (`host.h`). They make the packets 0x45 to 0x4A. The plugin API of SubVulpes can wrap them one to one.
- New in the reference server: the keys `welcome_sound`, `welcome_message`, `welcome_icon` and `welcome_scene` of `host.ini` (`server-host.md`).
- `Host` holds the registries of the last set of offered mods, about 400 KB more memory.
- New: `sr_wide_allowed` (`net/packet.h`, default 1). A server that sets it to 0 never uses an item, object or human index above the tables of the original game, so a client of the original game can always join. The reference server sets it to 1 only when `vanilla=refuse` (`host.ini`). A server that uses the host library sets it from its own policy (for example SubVulpes-SVS from `vanilla` of `host.ini`).
- New (pull request 17, branch `host-overrides`): `HostConfig.overrides` and `override_count` (`HostModOverride`: id, required, urls). `host_catalog_scan` and `host_catalog_scan_deep` take two more parameters (`overrides`, `override_count`). A caller that has no overrides passes NULL and 0. This answers request 1 of SubVulpes.

## 11. What this plan does not do

- No native code in a mod. A mod brings data and Lua text only.
- No change to the vanilla UDP packets of the game.
- No new game rules in the core code of the engine. A rule comes from a script of a mod (S8) or a plugin of the server (SubVulpes).
- No models with bones. They need a check of the `.csm` format first.
