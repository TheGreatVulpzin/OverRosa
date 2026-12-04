# Modular content: the plan after 0.1

Status: plan, 2026-12-04. Nothing in it is built. The owner decides the questions in section 5 before work starts.

## 1. The problem

OverRosa 0.1 replaces files. A mod can swap a sound, a texture, a model or a map, but only at a slot that the client already knows. A mod cannot add a new thing that the game uses. A plugin of the server cannot ask for a new sound. A mod cannot add a gun.

Modular content means two parts:

- **Registries.** A new file gets a number at run time. The game tables use numbers, so a new name needs a number first.
- **Users of the numbers.** Something must use the new asset: an item type, a call from a plugin of the server, or a map.

Each part alone gives nothing. The plan builds both, in slices. Each slice ships and works alone.

## 2. What the code has today

Checked in the code on 2026-12-04:

- The asset layer finds a file by its game path (`asset_core.c`). A new file name resolves like a replaced one. The layer has name lists only for the world slots (blocks, buildings, materials), through `asset_core_add_names`.
- The slot table (`asset_slots.c`) has 7 slots. Sounds, textures and models have fixed names. A model slot is a row of code (`model_slots.c`): it has a name, an item and a builder. A new model name has no row.
- The tables of the game: 256 sound buffers (`cl_data_sound_buffers`), 4096 textures (`cl_data_texture`), 64 item types of 0x198 bytes (`sr_data_itemtype`). The base game uses 27 item types.
- The wire carries no sound number and no item definition. A new type of UDP packet is free, and a vanilla client ignores it (`protocol.md`).

## 3. Rules for every slice

1. **Names have a namespace.** A new asset is `<mod id>:<name>`. Two mods never take the same name.
2. **The number comes from the offer order.** The server and every client sort the mods in the order of the offer and give numbers in that order, so both sides get the same number. A vanilla client never sees a new number.
3. **A mod holds data only.** No code, no script. The folder `scripts/` stays refused.
4. **Limits.** A kind has a limit of free slots (the table size minus the base use). An offer over the limit is refused as a whole.
5. **The shared file rules stay.** A new kind of file gets its rule in `src/common` first. The host, the pack tool and the client use it.
6. **A vanilla client keeps playing when the change is cosmetic.** A change that alters the simulation (items, maps) refuses or holds that client.
7. **A server turns it on.** In SubVulpes, one option, "OverRosa compatibility", is off by default. When it is off, the server runs the host with no mod, sends no OverRosa packet and shows nothing new in the launcher. When it is on, the server runs the host, and the launcher shows the new parts (the mod list, the host policy, the map notice). Every call and packet of S2, S3 and S5 sits behind this option. The host library has its own switch for this (`host.ini` and the mod folder), so a server that is not SubVulpes can do the same.

## 4. The slices

| Slice | What it adds | Vanilla client | Needs the server of SubVulpes |
| --- | --- | --- | --- |
| S1 | Registries for sounds, textures and models | Plays as before | No |
| S2 | Packets and host calls: play a sound, show a picture or a bar | Ignores the packets | Yes, to call them |
| S3 | Item types as data (`items/<name>.ini`) | Refused or held | Yes, for shop and rules |
| S4 | Options, description and tags in `mod.ini`, and a Workshop tab | Not affected | No |
| S5 | The list of accepted optional mods, and a stand-in | Not affected | Yes |

### S1. Registries

- Add one registry for each kind: sound, texture, model. A registry maps `<mod id>:<name>` to a number, and loads the file once.
- The sound registry uses the free buffers of the 256. The texture registry uses the free entries of the 4096. The model registry needs a table, because models are code today (`model_slots.c`): add a second table for models that come from a file only.
- A reload by number: when the active mods change, load again only the files whose path changed (the base code already does this for the model slots).
- Test: a mod with a new sound and a new texture. A test program asks the registry for the number, and a smoke scenario checks that the file is loaded and that the number is the same on a second run.
- Risk: the texture table has free entries, but the code may use some by a fixed index. Read every user of `cl_data_texture` before the first change.

### S2. Packets and host calls

- Add two OverRosa packet types from the free ones: "play sound N at this place" and "play sound N to this player". Add one for a short UI widget (a message, a bar, an icon) with a fixed set of widgets.
- The host gives the server a call such as `host_play_sound(client, "<mod id>:<name>", place)`. The host sends the packet only to clients that have the mod.
- The packet carries a number from section 3 rule 2, so the client resolves it with the registry.
- Test: a fake server sends the packet, and the client plays the sound (a smoke scenario that reads the audio state). A fuzz target for the packet reader.
- Risk: the number of a sound must exist on the client. A client that refused an optional mod gets no packet (this needs S5).

### S3. Items as data

- A file `items/<name>.ini` in a mod gives one item type: name, price, mass, fire delay, bullet type, ammo, muzzle, grip, size, and the model, texture and sounds by name. The fields come from the record `ItemType` (`sr_types.h`).
- The id of a new item comes after the base ids, in the order of the offer. The table has 64 records and the base uses 27, so a server has at most 37 new items.
- The server and the client read the same file, because the shop, the fire delay and the bullets are part of the simulation. The clean game code in `src/game` must read the records from the table, and it must not use fixed ids for the new range.
- A gun that uses the bullet types and the behavior of the base needs no code. A new behavior is a plugin of the server (SubVulpes) and, later, a client script.
- A server with new items refuses or holds a client without OverRosa, because the item numbers change the wire.
- Test: a mod with one gun. The server and the client agree on the record (a test that compares the two reads). A smoke scenario buys the gun and fires it.
- Risk: this slice touches the simulation of the game. Run the checks of the shared game code and add a synthetic test with a new item.

### S4. Mod options, description and tags

- Planned already in `plan.md` ("The packaging system of the mods"). Three new `mod.ini` keys: `description`, `tags`, and a section of options (on or off, a number, a choice from a list). The panel DETAILS of the Mod Manager shows them. The value that the player picks stays on the disk.
- The tab `Workshop` stays a shell until the pack source of SubVulpes can give mods.

### S5. Accepted mods and the stand-in

- The client sends a second small call after the choice on the consent screen: the ids of the accepted optional mods, checked against the offer. `HostClient` gets the list.
- With the list, the server can give a client that refused a mod a stand-in (for example a base gun in place of the new one), and it never sends a packet that uses the refused mod.

## 5. Questions for the owner

1. **Order.** I recommend S1, then S2, then S3. S1 and S2 keep vanilla clients in the game, so a server can use them with no risk to its players. S3 changes the simulation, so it comes last and with the most tests. Is this the order you want?
2. **What a mod author writes for an item.** `items/<name>.ini` (my recommendation: simple, the same style as `mod.ini`) or a table inside `mod.ini`. The first is easier to share and to check.
3. **The packet types.** The base protocol lists the unused values (`protocol.md`). I pick the bytes when S2 starts, and I test them against the original server. This is a technical choice, not a question for you, unless you want to reserve a range for SubVulpes.
4. **New models without an item.** A static prop that a plugin places needs a model registry and a call to create it (S2). Do you want props in 0.2, or only items and sounds?
5. **Naming of the release.** S1 and S2 can ship as 0.2. S3 is large enough for 0.3. The tag text is yours.

## 6. What this plan does not do

- No scripts, no Lua on the client, and no code in a mod.
- No models with bones. They need a check of the `.csm` format first.
- No new game rules in the core. A rule is a plugin of the server (SubVulpes).
- No change to the vanilla UDP packets of the game.
