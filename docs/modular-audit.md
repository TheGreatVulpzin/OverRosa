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
- `texture/`: `font01`, `dotmatrixfont`, `times`, `mouse01`, `desert01`, `twitter01`, `mic`, the 7 `cash_*` pictures, the 7 `gen_*` slots of `textures.c`.
- `model/`: the 12 rows of `model_slots.c`.

## Item types (`sr_data_itemtype`, 64 records of 0x198 bytes)

- The server keeps the table in `SrPacketWorkspace` (`sr_storage_types.h`, macro in `sr_storage.h`). A union puts the kick list (`kickedip`, up to `SR_MAX_KICKEDIP` = 41368 words) over the object packet (from word 2064) and the item types (from offset 0xee60). Static asserts fix the offsets and the size (0x28664).
- The kick list can grow over the item types: `commands.c` stops only at 41368 entries. More than 15256 kicked addresses write into the item table of the server. This is in the layout of the original game. A move of the table removes it.
- The client has its own `ItemType sr_data_itemtype[64]` (`client/data/game.c`) and its own kick list of 1024.
- Each record holds `fits_in[64]`, one int for each type. 256 types change the record size and the static assert of `sr_types.h`.
- Users: `src/game` through `sr_itemtypes` (`item_types.c`, `items.c`, `item_logic.c`, `item_physics.c`, `human_arms.c`, `human_items.c`, `logic.c`, `player.c`, `player_ai.c`, `collide.c`, `economy.c`), `net/commands.c`, the client (`menu/player.c`, `render/display.c`, `render/hud.c`, `render/help.c`, `render/effects.c`, `render/frame.c`, `textures/item_models.c`) and the smoke capture (a check `type < 64`).
- The wire: `item_key` has a type of 9 bits, the inventory and the shop list 8 bits. 256 types fit. `NUM_ITEM_TYPES` (27) counts the base types.

## What could break when a new number appears

1. A number from the network that is not checked. The S2 reader must check the range and the `loaded` flag before `createsound`, because `createsound` does not.
2. The event of a vanilla server with a number from 47 to 255 now plays a mod sound. Today it plays nothing. This is cosmetic, and a vanilla server sends only base numbers.
3. A free texture above 1023 loses its pixels on the GPU after `reloadopengl`, unless the reload covers the range.
4. The reload tables (128 sounds, 512 textures) are too small for the free ranges.
5. The client and the server must agree on which names are new. The list of base names must be shared code, not a scan of the disk (two base sounds are missing from the disk).
6. Two mods with the same new file name: the asset layer gives the later mod for the path. A registry entry must load the file of its own mod.
7. The number must not depend on the choice of the player on the consent screen, or a refused optional mod shifts the numbers of the next mods.
