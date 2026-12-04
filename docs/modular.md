# Modular content: the plan after 0.1

Status: plan, 2026-12-04. S1 and S2 (the part marked "built") are built on the branch `modular-s1`. The rest is a plan. The owner decides the questions in section 9 before the work on a slice starts.

## 1. The goal

OverRosa 0.1 replaces files. A mod can swap a sound, a texture, a model or a map, but only at a slot that the client already knows. The goal of this plan: a mod adds things that the game does not support today. These are items, weapons, vehicles and other entities, with their sounds, pictures and models.

The game builds all of these from code. So the plan has two kinds of work:

- **Content by data.** The game already has the rules. A mod gives numbers and files. Example: a new gun that fires the bullets of the base game, a new car with the physics of the base game.
- **Content by code.** The thing needs a rule that the game does not have. Example: a gun with a new effect, an entity with its own behavior. A data file cannot say this. It needs a plugin of the server (SubVulpes) and, for the screen, a client script (later).

This plan builds the first kind fully. For the second kind it builds the way to connect: a plugin of the server calls the data that a mod brings. Section 4 lists what each slice can and cannot do.

## 2. What the code has today

Checked in the code on 2026-12-04:

- The asset layer finds a file by its game path (`asset_core.c`). A new file name resolves like a replaced one. Name lists exist only for the world slots (blocks, buildings, materials), through `asset_core_add_names`.
- Sounds, textures and models have fixed names (`asset_slots.c`). A model slot is a row of code (`model_slots.c`) with a name, an item and a builder. A new model name has no row.
- Tables of the game: 256 sound buffers, 4096 textures, 64 item types (0x198 bytes each, 27 used by the base), 128 object types (0x828c bytes each), 1024 objects, 256 city object types (doors, elevators), 512 human looks.
- **The item table shares its memory** with the packet workspace and the kick list on the server (`SrPacketWorkspace` in `sr_storage_types.h`). The client has its own array of 64. Each record has one `fits_in` entry for each of the 64 types, so more types also change the record. The first step of S3 moves the table to its own array of 256 records (`modular-audit.md`, "Item types").
- **Vehicles are data in the making.** An object type is a set of particles, bonds, faces and wheels, plus a header (name, price, mass, power). The code builds each type at start with helpers (`objecttype_addparticle`, `objecttype_addbond`, `objecttype_addface`, `objecttype_addwheel`, `setupobjecttypeweight`). The cars use a shared builder with parameters (`setup_car16` and a record `Car16`). A car has at most 64 particles, 32 wheels and 16 driven wheels. The engine has three kinds of state: car (1), helicopter (2), train car (3).
- The server and the client run the same game code (`src/game`). Both build the same tables from the same setups. A new type must give the same table on both sides, or the simulation drifts.
- The wire carries an object type number and an item type number. It carries no definition. A new type of UDP packet is free, and a vanilla client ignores it (`protocol.md`).

## 3. Rules for every slice

1. **Names have a namespace.** A new asset is `<mod id>:<name>`. Two mods never take the same name.
2. **The number comes from the offer order.** The server and every client sort the mods in the order of the offer and give numbers in that order, so both sides get the same number. A vanilla client never sees a new number.
3. **A mod holds data only.** No code, no script. The folder `scripts/` stays refused.
4. **Limits.** A kind has a limit of free slots (the table size minus the base use). An offer over the limit is refused as a whole.
5. **The shared file rules stay.** A new kind of file gets its rule in `src/common` first. The host, the pack tool and the client use it. A rule checks counts, ranges and finite numbers. For physics it also checks that the values are in the range where the solver is stable.
6. **A vanilla client keeps playing when the change is cosmetic.** A change that alters the simulation (items, vehicles, maps) refuses or holds that client.
7. **A server turns it on.** In SubVulpes, one option, "OverRosa compatibility", is off by default. When it is off, the server runs the host with no mod, sends no OverRosa packet and shows nothing new in the launcher. When it is on, the server runs the host, and the launcher shows the new parts (the mod list, the host policy, the map notice). Every call and packet from S2 on sits behind this option. The host library has its own switch (`host.ini` and the mod folder), so a server that is not SubVulpes can do the same.
8. **A hostile file must not break the simulation.** A server owner picks the mods, but a hostile server can send a file to a client. The client checks every record before it enters a table. A record that fails leaves the whole mod out.

## 4. The slices

| Slice | What it adds | Vanilla client | Needs the server of SubVulpes | Status |
| --- | --- | --- | --- | --- |
| S1 | Registries for sounds, textures, models and human looks | Plays as before | No | Built |
| S2 | Presentation API: sounds and HUD widgets | Ignores the packets | Yes, to call them | Built |
| S2b | Presentation API: effects, entity looks, camera | Ignores the packets | Yes | Not started |
| S3 | Items and weapons as data (`items/<name>.ini`) | Refused or held | Yes, for the shop and rules | Not started |
| S4 | Cars from templates (`vehicles/<name>.ini`) | Refused or held | Yes, to spawn and sell | Not started |
| S5 | Generic objects as data: props and custom vehicles | Refused or held | Yes | Not started |
| S6 | Options, description and tags in `mod.ini`, and a Workshop tab | Not affected | No | Not started |
| S6b | An example mod and a preview mode | Not affected | No | Not started |
| S7 | The list of accepted optional mods, and a stand-in | Not affected | Yes | Not started |

### Done and missing (2026-12-04)

Done:

- S1: the registry core, and the registries of sounds, textures and models in the client. A new human look uses the texture registry.
- S2: the packets of a sound and of a HUD widget, the host calls, the budget for each client and each second, the welcome of the reference server, the fuzz target `wire`.
- The plan of S2b, S6b, the acceptance demo, the platform and the scripting design. The audit of the item table.

Missing:

- S1: a way to apply a new human look to a human (it needs S2b, the entity look).
- S2: the host sends a packet of an optional mod also to a client that did not take the mod (the client ignores it). S7 removes this. After a reload of the catalog, a client in the game gets no packet until it joins again.
- S2b, S3 (first step: the item table of 256 records), S4, S5, S6, S6b, S7, the acceptance demo, the budgets of each mod, `requires=` in `mod.ini`, the scripting design in code.
- The owner decides the name of the dependency key (`requires=` or `depends=`) and the start values of the budgets.
- `instrumentation/tests/test_server_host.py` is unstable: it reads the log before the host starts. The base fails in the same way.

### S1. Registries

Status: built. Sounds use 47 to 255, pictures 1024 to 2047, models 485 to 1023 (`modular-audit.md`). A new human look is a picture of the texture registry: the table of looks has one entry for each human and no free entry. Tests: `test_registry` (the numbers), `test_assets` (the local mods and a session), the smoke scenarios `assets` (load, reload and empty for each kind) and `modregistry`.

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

Status: built for the sounds and the widgets. Types 0x42 (a sound at a place), 0x43 (a sound to the player) and 0x44 (a widget: a message, a bar or an icon in one of 4 slots), see `protocol.md`. Tests: `test_host_proto` (the readers, the writers and the host calls, with the numbers of the client), `test_join_flow` (the flag of the answer), the fuzz target `wire` of `tools/overfuzz.ps1`, `tools/ring_ignore_test.py` (the original server and the OpenSubRosa server ignore the three types) and the smoke scenario `modregistry`. The host sends a packet for an optional mod also to a client that did not take the mod: the client ignores it. S7 removes this.

- Two OverRosa packet types from the free ones: "play sound N at this place" and "play sound N to this player". One more for a short UI widget (a message, a bar, an icon) with a fixed set of widgets.
- The host gives the server a call such as `host_play_sound(client, "<mod id>:<name>", place)`. The host sends the packet only to clients that have the mod.
- The packet carries a number from rule 2, so the client resolves it with the registry.
- Test: a fake server sends the packet and the client plays the sound. A fuzz target for the packet reader.
- Risk: a client that refused an optional mod must get no packet that uses it. This needs S7.

### S2b. More presentation primitives

Not built. Each primitive is one more packet type of the free values, with an exact size, a budget and a fuzz target, like S2.

- **Effect.** `kind` (1 byte) from a fixed list (smoke, sparks, blood, dust, explosion flash), a place (3 floats), a direction (3 floats), a scale and a count with limits. The client draws it with its own particle code.
- **Entity look.** An entity (a human, an item or an object by its number in the game), and a model or a texture number of a registry. The client draws the entity with that file until the server sends the base look again or the entity goes. It never changes the collision or the simulation.
- **Camera.** `kind` shake or fade, a strength, a time in tenths of a second, and a color for a fade. The client adds the effect on top of its own camera.

### S3. Items and weapons

- First step: move the item table to its own array of 256 records on the client and the server, with a `fits_in` entry for each of the 256 types. The wire already carries a type of 9 bits (`item_key`) or 8 bits (the inventory and the shop list). Every user of `sr_data_itemtype` follows (`modular-audit.md`).
- A file `items/<name>.ini` gives one item type: name, price, mass, fire delay, bullet type, ammo, muzzle, grip, size, and the model, texture and sounds by name. The fields come from the record `ItemType` (`sr_types.h`).
- The id of a new item comes after the base ids, in the order of the offer. With 64 records and 27 in use, a server has at most 37 new items. More needs the layout change of section 2.
- A new bullet type (mass, drag, caliber, length) is a data record too (`BulletType`, 0x18 bytes). A gun can point at a base bullet or at a new one.
- The server and the client read the same file, because the shop, the fire delay and the bullets are part of the simulation. The clean game code must read the records from the table and must not use fixed ids for the new range.
- A gun that uses the bullet types and the behavior of the base needs no code. A new behavior is by code (section 1).
- Test: a mod with one gun. A test compares the record that the server reads with the record that the client reads. A smoke scenario buys the gun and fires it. A synthetic test in the game checks with a new item.
- Risk: this slice touches the simulation of the game. Run the checks of the shared game code.

### S4. Cars from templates

- A file `vehicles/<name>.ini` gives the parameters of the `Car16` builder: name, price, mass, power, the size of the body, the roof points, the wheel size and mass, the number of seat rows, and the model and textures by name.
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
- Do S5 only after S4 works. S4 shows which parts of the object type the data must cover.

### S6. Mod options, description and tags

- Planned already in `plan.md` ("The packaging system of the mods"). Three new `mod.ini` keys: `description`, `tags`, and a section of options (on or off, a number, a choice from a list). The panel DETAILS of the Mod Manager shows them. The value that the player picks stays on the disk.
- The tab `Workshop` stays a shell until the pack source of SubVulpes can give mods.

### S6b. An example mod and the preview mode

- An example mod in the repository: the folder of the acceptance demo (section 6), with a `README` that a modder can copy.
- A preview mode of the client: it shows one model or plays one sound of a local mod with no server, so a modder sees a file before a server offers it. It uses the same loaders and the same rules as a game.

### S7. Accepted mods and the stand-in

- The client sends a second small call after the choice on the consent screen: the ids of the accepted optional mods, checked against the offer. `HostClient` gets the list.
- With the list, the server can give a client that refused a mod a stand-in (a base gun in place of the new one, a base car in place of the new car). The server never sends a packet that uses the refused mod.

## 5. What a data mod can and cannot do

| Wish | By data | Needs code |
| --- | --- | --- |
| A new gun that fires like a base gun | Yes (S3) | No |
| A gun with a new effect (an explosion, a new rule) | The look and the numbers | The effect: a plugin of the server |
| A new car with base physics | Yes (S4) | No |
| A van, a truck or a trailer | Later (own builder) | No |
| A new helicopter or train | No | New state and builder |
| A prop or a ramp | Yes (S5) | No |
| A new kind of entity with its own behavior (AI, rules) | Only the look and the objects | The behavior: a plugin of the server |
| A new screen or menu | No | A client script (later) |

## 6. Acceptance demo

The target: one mod adds a gun with its own model, its own texture and its own sound. A player buys the gun on a game server and fires it. S1, S2 and S3 exist to make this work.

- The mod is a folder in the repository: `demo/mods/demo-gun`, with `mod.ini`, `model/demo_gun.csm`, `texture/demo_gun.png`, `sound/demo_gun_fire.wav` and the item record `items/demo_gun.ini` (S3).
- The item record names its files by key: `model=demo-gun:demo_gun`, `texture=demo-gun:demo_gun`, `sound=demo-gun:demo_gun_fire`. The registries of S1 resolve a key to a number on the server and on the client in the same way (`asset_registry_find_key`). So S3 needs no change of S1 or S2 for the files.
- The test: a smoke scenario joins a game server with the mod, buys the gun, fires it, and checks that the sound number and the model number of the shot are the numbers of the mod.
- The demo waits for S3. It is not built now.

## 7. Platform

- **Dependencies.** A key `requires=<mod id> <minimum version>` in `mod.ini`, one line for each mod. A mod whose dependency is missing or older is left out with an issue. The name is close to the key `required=` (a mod that a client must take). The owner can choose another name, for example `depends=`.
- **Load order and conflicts.** The order of the offer decides. A later mod wins a slot or a path. The log of the host and of the client names each conflict: the path, the mod that wins and the mod that loses.
- **An example mod and a preview mode.** Slice S6b.
- **Budgets for each mod.** The shared rules in `src/common` check them, so the host, the pack tool and the client agree. Start values: 8192 vertices and 8192 triangles for each model (the rule of today), 32 particles and 20 sounds for each second, 8 widgets for each second. We will measure them with real mods. A mod above a budget is left out with an issue, like a full registry.
- **Room in the registry.** A registry entry can get cost fields (vertices, triangles, seconds of sound) next to its number. The registry then refuses an offer over a budget of a kind, in the same way as it refuses an offer over its size today.

## 8. Scripting design

Design only. No code is built, and the folder `scripts/` stays refused until this design is built. It fixes the shape of `mod.ini` and `scripts/` before anyone depends on them.

- **Where it runs.** Lua 5.4 in a sandbox on the client. One state for each mod. The sandbox has no `io`, `os`, `debug`, `package`, `require`, `load` of bytecode, or `ffi`. The client gives only its own small API.
- **What `scripts/` holds.** Text files `scripts/<name>.lua`, at most 64 files and 256 KB for a mod. `mod.ini` names the entry file (`script=main`) and the capabilities (`capabilities=hud,sound`). No binary file, no bytecode.
- **Capabilities.** A script asks for capabilities, and the player accepts them on the consent screen, with the mods. Examples: `hud` (draw on the HUD), `sound` (play a sound of the registries), `input` (read keys while a menu of the mod is open), `menu` (a screen of the mod). No capability gives files, the network, other mods or the memory of the game.
- **Budgets.** A time budget for each frame (start value 1 ms for all scripts) and a memory budget for each mod (start value 16 MB). A script above a budget stops, the log says why, and the game goes on. We will measure the values.
- **The plugins of SubVulpes.** A plugin runs on the server and owns the rules. A script runs on the client and owns only the look: it draws, plays and reads the input of its own menu. A plugin talks to a script through the presentation API (S2) and a small message packet with an exact size and a budget.
- **What stays impossible.** A script cannot change the simulation, read or write files, open a socket, load native code, read another mod, or see the memory of the game. The server stays the only authority for the game.

## 9. Questions for the owner

1. **Order.** I recommend S1, S2, S3, S4, then S5. S1 and S2 keep vanilla clients in the game. From S3 on, a server with the mod refuses or holds a vanilla client. Is this the order you want?
2. **First target.** S3 (guns and items) or S4 (cars) gives the first visible new content. Items cost less, because the record exists. Cars give a bigger effect. I recommend S3 first.
3. **The 64 item limit.** Decided (2026-12-04): the first step of S3 moves the table to 256 records.
4. **A new entity.** Section 5 says that new behavior is code. SubVulpes plugins can give that behavior, with the data of a mod for the look. Do you accept this split for 0.2 to 0.4?
5. **Naming of the releases.** S1 and S2 can ship as 0.2. S3 and S4 are large and can each be a version. The tag text is yours.

## 10. Host API changes

All old calls work as before. A server that uses the host library adds `src/common/asset_registry.c` to its build.

- New: `host_play_sound` and `host_show_widget` with `HostWidget` (`host.h`). They make the packets of S2, within a budget for each client and each second.
- New: the answer flag `WIRE_ANSWER_GAME_PACKETS` and the readers and writers of the game packets (`wire.h`).
- New: the host drops a packet of the types 0x42 to 0x44 that a peer sends, as it drops a ring. The game never sees one.
- New in the reference server: the keys `welcome_sound`, `welcome_message` and `welcome_icon` of `host.ini` (`server-host.md`).
- `Host` holds the registries of the last set of offered mods, about 400 KB more memory.

## 11. What this plan does not do

- No scripts, no Lua on the client, and no code in a mod.
- No new state of object (a new kind of helicopter or train).
- No change to the vanilla UDP packets of the game.
- No new game rules in the core. A rule is a plugin of the server (SubVulpes).
- No models with bones. They need a check of the `.csm` format first.
