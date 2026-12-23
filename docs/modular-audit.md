# Modular content: audit of the tables (S1)

This audit reads the code before the registries of `modular.md` (slice S1). It gives the numbers that the base uses, the free ranges, and the risks.

## Sounds (`cl_data_sound_buffers[256]`)

- `assign_sound_ids` (`src/game/asset_ids.c`) gives the numbers 0 to 46 in a fixed order. `num_sounds` is 47.
- 25 numbers load a file (`load_sounds` in `client_setup.c`). 11 numbers are made by code (`createwav`: 10 dial tones, the train). 4 are test sounds of the menu (`menu_test`). 7 have no name (`unk_*`) and stay empty.
- `setupsounds` makes an OpenAL buffer for all 256 numbers.
- **Free range: 47 to 255 (209 numbers).**
- Users by number: the `SoundList` fields only. The event of a sound (event 9, `events.c`) carries the number in 8 bits (`net/client.c`), so the wire can name 0 to 255.
- `createsound` and `createsoundobject` index the table with no range check. They refuse a buffer with `loaded == 0`.
- `sounds_reload_changed` tracks at most 128 sounds. The base tracks 25.

## Textures (`cl_data_texture[4096]`)

- `assign_texture_ids` gives the numbers 0 to 847 (`count` is 848): materials, frame textures, human looks, paint, cash, street, panels, map, logo, landscape, desert, newspaper.
- Fixed numbers outside the list: the menu texture 990 (`menu/draw.c`), the fonts 1000 to 1003 (`setup/main.c`, `image/fonts.c`), the mouse 1008, the font cursor 1010, the server icon 4095 (`menu/overrosa_join.c`).
- `main` makes OpenGL names only for 0 to 2047 (`NUM_GL_TEXTURES`). A texture at 2048 or above uses the name 0. The icon at 4095 does this today.
- `reloadopengl` (`render/gl_reload.c`) uploads again only 0 to 1023.
- Other users by number: the `TextureList` fields, `material[]` through the material and window lists, and the building editor (`inner_slots`, a number from a building file, editor only).
- **Free range: 1024 to 2047 (1024 numbers).** It has OpenGL names and no fixed user. The reload of OpenGL must cover it (empty entries have width 0 and are skipped, so the base does not change).
- `textures_reload_changed` tracks at most 512 textures. `loadtexturesetalpha` does not track.

## Human looks (`cl_data_texture_human[512]`)

- One record for each human (`NUM_HUMANS` 512). It holds the team and the four look values of the last picture that `generatehumantexture` made for that human. The texture of human `i` is `human_textures[i]`.
- **No free entry.** Each record belongs to a human slot of the game, not to a look.
- So S1 has no separate table for looks. A new look is a picture of the texture registry (128 by 128, the layout of `generatehumantexture`). A call that puts a look on a human needs a later slice.

## Models (`cl_data_model[1024]`)

- `assign_model_ids` gives 0 to 484 (`count` is 485): vehicles, items, wheels, 256 humans, bullets, city objects, head parts, sprites, rotor.
- `loadmodelcsm` accepts 0 to 1023.
- **Free range: 485 to 1023 (539 numbers).**
- How the draw code picks a model: `frame_list.c` adds an entry for each thing it draws, with the number from `ModelList` (`vehicle[type]`, `item[type]`, `human[i]`, `head`, and so on). No code draws a number that is not in the list. A new model number is drawn only when a later slice adds a call for it.
- The model slots (`model_slots.c`) are 12 item rows. They map `model/<name>.csm` to `item[...]`.

## File names of the base

A mod file with one of these names replaces a slot. Every other name in the folder is new.

- `sound/`: the 25 names of `load_sounds` (two are not in the game data: `submachinegun01`, `tiresqueal`).
- `texture/`: `font01`, `dotmatrixfont`, `times`, `mouse01`, `desert01`, `twitter01`, `mic`, the 7 `cash_*` pictures, the 7 `gen_*` slots of `textures.c`. No screen draws `twitter01` now: the GitHub button took its place in the main menu. The name stays reserved.
- `model/`: the 12 rows of `model_slots.c`.

## Item types (`sr_data_itemtype`)

- The original game holds 64 records of 0x198 bytes in `SrPacketWorkspace`. There the kick list (`kickedip`, up to 41368 words) overlaps the object packet (from word 2064) and the item types (from offset 0xee60). More than 2064 kicked addresses meet the object packet, and more than 15256 meet the item table. The verification builds keep this layout.
- The native client and the native server (`SR_OVERROSA_TABLES`) hold `CONTENT_ITEM_TYPES` records (`src/common/content_limits.h`) in their own array, and the server holds its kick list in its own array. So no table overlaps another.
- Each record holds `fits_in[N]`, one int for each type, so the table costs (0x98 + 4 N) N bytes: 0.3 MB for 256, 1.1 MB for 512, 4.3 MB for 1024, 67 MB for 4096, on the client and on the server.
- Users: `src/game` through `sr_itemtypes`, `net/commands.c`, the client menus, the HUD, the render and the item models, and the smoke capture.

### Where the item number travels

| Place | Field | Limit |
| --- | --- | --- |
| Event 5 (`createevent_updateitem`, `event_item`) | bits 11 to 19 of a field of 20 bits | 512 types. The base client masks it to 6 bits (64). The native client reads 9 bits and checks the table. |
| Shop rows (`write_shop`, `read_shop`, menu 10) | 8 bits for each row | 256 types for a shop. |
| Event 0 (a bullet) | bullet type, 4 bits | 16 bullet types (the base has 4). |
| Object packet, inventory, voice | the item number (10 or 16 bits), not the type | No type limit. |
| Accounts on the disk (`account_db.c`) | no item | No limit. The world is not saved. |

The vanilla packets carry 256 types in a shop and 512 in event 5, and the base client masks the type of event 5 to 6 bits. Between two peers of protocol version 2 (`protocol.md`, "Versions") both fields are 16 bits wide, so the table can hold up to 65536 types. A vanilla packet never changes. A narrow peer gets a type above the base types as type 0.

## What could break when a new number appears

1. A number from the network that is not checked. The S2 reader must check the range and the `loaded` flag before `createsound`, because `createsound` does not.
2. The event of a vanilla server with a number from 47 to 255 now plays a mod sound. Today it plays nothing. This is cosmetic, and a vanilla server sends only base numbers.
3. A free texture above 1023 loses its pixels on the GPU after `reloadopengl`, unless the reload covers the range.
4. The reload tables (128 sounds, 512 textures) are too small for the free ranges.
5. The client and the server must agree on which names are new. The list of base names must be shared code, not a scan of the disk (two base sounds are missing from the disk).
6. Two mods with the same new file name: the asset layer gives the later mod for the path. A registry entry must load the file of its own mod.
7. The number must not depend on the choice of the player on the consent screen, or a refused optional mod shifts the numbers of the next mods.
