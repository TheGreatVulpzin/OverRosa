# The pack tool

`overrosa_pack.exe` checks a folder of mods before a server offers it. Run it after you add or change a mod. It finds a bad file when you are at the desk, not when a player joins.

```
overrosa_pack <folder with the mod folders> [--files]
```

The folder is the one that holds the mod folders (on a game server: `overrosa/mods`). `--files` also lists each file with its size and its SHA-256.

## What it checks

1. **The scan of the host.** It runs the same scan that the game server runs, with the full check of each file on. It reports each mod that is ready, and each mod that the host leaves out (`skipped: ...`): a manifest that is wrong, a file above a limit, a file that does not match its slot, a `scripts` folder, and so on (`host.md`).
2. **Each file by itself.** The host leaves a whole mod out when one file is bad, and it stops at the first one. The tool also checks every file of every mod on its own, so one run lists all bad files (`invalid file: <path>: <reason>`).

Both use the rules of the client (`src/common/media_check.c`). The client calls the same code when it loads a file, so a file that passes here is a file that the client takes.

| Type | What the rules check |
| --- | --- |
| Model (`.csm`) | Version 1: the counts (1 to 8192 vertices and 1 to 8192 triangles), the size of the file against the counts, finite numbers, each triangle index below the vertex count. Version 2: each chunk inside the file, no chunk twice, a `VERT` and a `TRIS` chunk, the size of every chunk, finite numbers, the indices, the shading numbers, a file of at most 1 MB. |
| Sound (`.wav`) | `RIFF` and `WAVE`, a `fmt ` chunk with integer samples (PCM), a `data` chunk inside the file, mono, 8 or 16 bit, 4000 to 96000 Hz, at least one sample, at most 30 seconds. |
| Picture (`.png`) | The signature, a header first, a good checksum on every chunk, a size from 1 to 4096 on each side, 8 bit samples with a color type that the client reads (0, 2, 3, 4, 6), no unknown critical chunk, a palette for an indexed picture, picture data, the end chunk last with nothing after it. The tool does not decode the pixels. The decoder of the client does, with its own limits. |
| Compressed picture (`.dds`) | The signature `DDS `, the header of 124 bytes, the format `DXT1` or `DXT5` (no extra header, no cube map, no volume), sides that are powers of two from 1 to 4096, 1 to 13 levels that fit the sides, and exactly the bytes of the blocks of all the levels after the header: nothing is missing and nothing is left. `tools/dds_encode.py` writes such files. |
| City (`.sbc`) | Version 6, up to 1024 intersections, 512 streets and 1024 buildings, the exact size of the file, each street between two intersections of the list, names with an end, each building turned 0 to 3 times. |
| Building (`.sbb`) | Version 6 to 11 (version 11 adds the chunks `ROLE`, `ANCH` and `META`, and the mod must say `min_api=2`), a size up to 63 in each axis, up to 256 material names and 256 block names, every cell inside the file, and each block word of a cell a block of the list of the file. |
| Files of `content/<file>.ini` | Sections of more than one type. Each section has `type=item` (the rules of the next row) or `type=vehicle` (`base=` of the 7 base cars, `van`, `minivan` or `truck`, and `title`, `mass`, `power`, `scale` or `size`, `wheel_mass`, `wheel_radius`, `cabin`, `body`, `model`, `texture`, `wheel_model`, `wheel_texture`, `price`, `shop`, `traffic`, `axle_front`, `axle_rear`, `wheel_ride`, and for `base=custom` the keys `p<n>`, `b<n>`, `f<n>`, `t<n>`, `w<n>`, `s<n>`, `frame`, `state`, `axle_width`, `wheelbase`; `src/common/vehicle_records.c`), `type=body` (`src/common/body_records.c`) or `type=effect` (`src/common/effect_records.c`, and the keys are in `examples/demo-guns/README.md`). A section with no type or with a type that is not known refuses the file, and the tool says which line. A mod with such a file is a world mod and needs `required=1`. |
| Item records (`items/<file>.ini`) | A file of at most 256 KB, with 1 to 1024 sections `[<name>]`. Each section needs `mass` and `size`, takes only the known keys once each, up to 16 events (`on_<event>=<effect>`) and 16 points (`point.<name>=x, y, z`), and keeps every number inside its limit (`src/common/item_records.c`). A bad section refuses the file, and the tool says which line. A mod with such a file is a world mod and needs `required=1`. |
| Block (`.sbl`) | Version 1 or 2, a size from 1 to 16 cells, up to 1024 surfaces and 1024 boxes, degrees, steps and texture slots in range, finite numbers. |

The rules for the map files are in `src/common/map_check.c`. They are as strict as the readers of the game, or stricter (a building must hold every cell that its size says). The 30 blocks, the 29 buildings and the city of the game pass them.

## New files

A file in a slot folder with a name that the base game does not use is a new file: `sound/<name>.wav`, `texture/<name>.png` and `model/<name>.csm`. The tool checks it with the same rules as a file that replaces a slot. The client gives it a number of a registry (`modular.md`, S1), and a server names it by the key `<mod id>:<name>`. A name has the rules of a mod id and no space. A file with the name of a base slot replaces that slot and gets no number.

## The messages

Every message about a mod has one form: the mod, the file and the line, the section, the key, the problem, and one hint at the end. A part that does not apply is not there.

```
skipped: demo.guns: content/demo_guns.ini:12: [nail_gun] ammo: invalid value "2000", expected a whole number from 0 to 1000
skipped: demo.guns: content/demo_guns.ini:31: [toy_shot] unknown key "volum", did you mean "volume"?
```

- `expected ...` comes with a wrong value. It says what the key takes.
- `did you mean "..."?` comes with a wrong name, only when a name is near. The tool never changes the file.

`src/common/mod_message.c` makes these texts, and the server prints the same ones.

## The warnings

A line `warning:` names a sound, a texture, a model or an effect that a record uses and that does not exist. The mod is ready, and the game shows its own look in that place. The line has the mod, the section and the key.

```
warning: demo.guns: [toy_gun] on_load: effect "toy_reloa" not found, did you mean "toy_reload"?
warning: demo.guns: [toy_shot] sound: sound "bang" not found, expected sound/bang.wav
```

An effect of another mod (`<mod id>:<name>`) also gives a warning when that mod is not in the same folder.

## The exit code

| Code | Meaning |
| --- | --- |
| 0 | Every mod is ready and no file is bad. There can be warnings. |
| 1 | The scan skipped something, or a file is invalid. |
| 2 | A wrong call, or no mod in the folder. |

## Build a mod from a source folder

`tools/pack_mod.py` builds the folder of a mod and then runs `overrosa_pack` on it:

```
python -I tools/pack_mod.py <source folder> <mods folder> [--scale S] [--map x,y,z] [--flip-v] [--smooth] [--force]
```

The source folder holds a `mod.ini` and the files in the folders of the slots (`texture`, `sound`, `model`, `items`, `content`, `data/city.sbc`, `data/building`, `data/block`). The tool writes `<mods folder>/<id>`:

- A `.glb` or `.obj` model becomes a `.csm` file (`model-convert.md`). Its options are the options of the converter, and they apply to every model of the source.
- `CREDITS.txt`, `LICENSE.txt`, `README.md`, `icon.png` and `preview.png` at the top of the mod are copied for the people who read the folder. They are not in `files.txt`, and no client gets them.
- Every other file of a slot is copied as it is. A file that names no slot is skipped, and the tool says so.
- `files.txt` lists the SHA-256, the size and the path of each file.
- A mod folder that exists is not replaced unless you give `--force`, and a folder with no `mod.ini` is never removed.

The exit code is the one of `overrosa_pack`. `tools/test_pack_mod.py` has 15 checks.

## What it does not do yet

- `overrosa_pack` itself does not convert models: `tools/pack_mod.py` does it before the check.
- It does not pack a `.svmod`. That comes with the Workshop of SubVulpes.
- It does not unpack an archive. The folder must be a plain folder.

## The drop test

The pack tool reads the numbers and the indexes of a vehicle, not its physics. A body with too few bonds can fold or give a number that is not finite. `overrosa_drop.exe` builds each vehicle of the mods with the physics of the game and finds that before a server offers the mod:

```
overrosa_drop [folder]
```

The folder holds `overrosa/mods/<id>/` (the layout of a game folder). The default is the current folder. The tool moves each frame point of a vehicle a little from its place, drops the body for 120 ticks, and then checks that every particle is finite, that the body fell, and that the distances between the frame points are back near their rest values (at most 10 percent off). A body that is made from a base of the game may change as much as that base does, plus 10 percent: the cabin of the base truck is soft. A record that the reader refuses is also listed. The exit code is 0 when every vehicle is stable, 1 when a vehicle fails or a record is refused, and 2 when the folder has no vehicle.

The tool does not drive the vehicle or hit a wall. A body that passes can still be hard to drive, so test it in the game.
