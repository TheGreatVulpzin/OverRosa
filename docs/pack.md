# The pack tool

`overrosa_pack.exe` checks a folder of mods before a server offers it. Run it after you add or change a mod. It finds a bad file when you are at the desk, not when a player joins.

```
overrosa_pack <folder with the mod folders> [--files]
```

The folder is the one that holds the mod folders (on a game server: `overrosa/mods`). `--files` also lists each file with its size and its SHA-256.

## What it checks

1. **The scan of the host.** It runs the same scan that the game server runs, with the full check of each file on. It reports each mod that is ready, and each mod that the host leaves out (`skipped: ...`): a manifest that is wrong (`mod.ini` needs `id`, `name`, `version` and `format=2`), a file above a limit, a file that does not match its slot, a `scripts` folder, and so on (`host.md`).
2. **Each file by itself.** The host leaves a whole mod out when one file is bad, and it stops at the first one. The tool also checks every file of every mod on its own, so one run lists all bad files (`invalid file: <path>: <reason>`). A file of records is different: only the bad section is left out, and each one has its own `skipped:` line.
3. **The changes of the patches.** Each key that a patch of a mod changed has a line `changed: ...`.

Both use the rules of the client (`src/common/media_check.c`). The client calls the same code when it loads a file, so a file that passes here is a file that the client takes.

| Type | What the rules check |
| --- | --- |
| Model (`.csm`) | Version 1: the counts (1 to 8192 vertices and 1 to 8192 triangles), the size of the file against the counts, finite numbers, each triangle index below the vertex count. Version 2: each chunk inside the file, no chunk twice, a `VERT` and a `TRIS` chunk, the size of every chunk, finite numbers, the indices, the shading numbers, a file of at most 1 MB. |
| Sound (`.wav`) | `RIFF` and `WAVE`, a `fmt ` chunk with integer samples (PCM), a `data` chunk inside the file, mono or stereo, 8 or 16 bit, 4000 to 96000 Hz, at least one sample, at most one hour and 16 MB. |
| Sound (`.ogg`) | Vorbis, one stream from the first byte to the last, whole pages in their order, places that only go up, mono or stereo, 4000 to 96000 Hz, at most one hour and 16 MB. The tool does not decode the samples. The decoder of the client does, with its own limit of memory. |
| Picture (`.png`) | The signature, a header first, a good checksum on every chunk, a size from 1 to 4096 on each side, 8 bit samples with a color type that the client reads (0, 2, 3, 4, 6), no unknown critical chunk, a palette for an indexed picture, picture data, the end chunk last with nothing after it. The tool does not decode the pixels. The decoder of the client does, with its own limits. |
| Compressed picture (`.dds`) | The signature `DDS `, the header of 124 bytes, the format `DXT1` or `DXT5` (no extra header, no cube map, no volume), sides that are powers of two from 1 to 4096, 1 to 13 levels that fit the sides, and exactly the bytes of the blocks of all the levels after the header: nothing is missing and nothing is left. `tools/dds_encode.py` writes such files. |
| City (`.sbc`) | Version 6 or 1006 (version 1006 adds the chunks `RECS`, `ROLE` and `META`), up to 1024 intersections, 512 streets and 1024 buildings, the exact size of the file, each street between two intersections of the list, names with an end, each building turned 0 to 3 times. |
| Building (`.sbb`) | Version 6 to 10 or 1010 (version 1010 adds the chunks `RECS`, `ROLE`, `ANCH` and `META`, and only a client of API 2 reads it), a size up to 63 in each axis, up to 256 material names and 256 block names, every cell inside the file, and each block word of a cell a block of the list of the file. |
| Records (`content/<file>.ini`) | A file of at most 256 KB with sections `[<name>]`. Each section needs `type=item`, `bullet`, `vehicle`, `body` or `effect`. Each type takes its own keys, once each, and keeps every number inside its limit (the tables of `src/common/*_records.c` and `src/common/mod_parts.c`). A value can have a unit: `10s`, `350ms`, `400m/s`, `30cm`, `9g`. A bad section refuses the file, and the tool says which line. A mod with such a file is a world mod and needs `required=true`. |
| Block (`.sbl`) | Version 1, 2 or 1002 (version 1002 adds the chunks `RECS`, `MESH` and `META`), a size from 1 to 16 cells, up to 1024 surfaces and 1024 boxes, degrees, steps and texture slots in range, finite numbers. |

The rules for the map files are in `src/common/map_check.c`. They are as strict as the readers of the game, or stricter (a building must hold every cell that its size says). The 30 blocks, the 29 buildings and the city of the game pass them.

## New files

A file in a slot folder with a name that the base game does not use is a new file: `sound/<name>.wav` or `.ogg`, `texture/<name>.png` and `model/<name>.csm`. The tool checks it with the same rules as a file that replaces a slot. The client gives it a number of a registry (`modular.md`, S1), and a server names it by the key `<mod id>:<name>`. A name has the rules of a mod id and no space. A file with the name of a base slot replaces that slot and gets no number.

## The messages

Every message about a mod has one form: the mod, the file and the line, the section, the key, the problem, and one hint at the end. A part that does not apply is not there.

```
skipped: demo.guns: content/demo_guns.ini:12: [nail_gun] ammo: invalid value "2000", expected a whole number from 0 to 1000
skipped: demo.guns: content/demo_guns.ini:31: [toy_shot] unknown key "sound_volum", did you mean "sound_volume"?
```

- `expected ...` comes with a wrong value. It says what the key takes.
- `did you mean "..."?` comes with a wrong name, only when a name is near. The tool never changes the file.

`src/common/mod_message.c` makes these texts, and the server prints the same ones.

## The warnings

A line `warning:` names a sound, a texture, a model, an effect, a bullet or an item that a record uses and that does not exist. The mod is ready, and the game shows its own look in that place. The line has the mod, the section and the key. A line `warning:` also tells a section that the readers refuse.

```
warning: demo.guns: [toy_gun] load_effect: effect "toy_reloa" not found, did you mean "toy_reload"?
warning: demo.guns: [toy_shot] sound: sound "bang" not found, expected sound/bang.wav or .ogg
```

A mod with `unsafe_limits=true` gets a warning for each value past its limit. The tool takes such a mod. A server takes it only with `allow_unsafe_limits=true` in `overrosa/host.ini`.

```
warning: demo.joke: content/joke.ini:8: [cannon] gun.recoil: "5000" for demo.joke:cannon exceeds the limit (a number from 0 to 1000)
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

The source folder holds a `mod.ini` and the files in the folders of the slots (`texture`, `sound`, `model`, `content`, `data/city.sbc`, `data/building`, `data/block`). The tool writes `<mods folder>/<id>`:

- A `.glb` or `.obj` model becomes a `.csm` file (`model-convert.md`). Its options are the options of the converter, and they apply to every model of the source.
- `CREDITS.txt`, `LICENSE.txt`, `README.md`, `icon.png` and `preview.png` at the top of the mod are copied for the people who read the folder. They are not in `files.txt`, and no client gets them.
- Every other file of a slot is copied as it is. A file that names no slot is skipped, and the tool says so.
- `files.txt` lists the SHA-256, the size and the path of each file.
- A mod folder that exists is not replaced unless you give `--force`, and a folder with no `mod.ini` is never removed.

The exit code is the one of `overrosa_pack`. `tools/test_pack_mod.py` has the checks.

## A library

A library is a mod with `library=true` in its `mod.ini`. It has parts for other mods, and it is a normal mod in all other ways: records, models, sounds, a version, a hash for each file. Any author can make one.

- It loads when a mod that is there names it in `requires` or `optional`, before that mod. A library can need another library.
- When no mod needs it, it stays out. The server does not offer it, and there is no message. The Mod Manager does not list it.
- It counts as one of the 16 mods of a server or of a player when it is in use.
- `overrosa_pack` checks a library also when no mod needs it.

`overrosa.lib` is the library of OverRosa ([README](../library/overrosa.lib/README.md)). The packages of the server, of the client and of the SDK have it. When your mod needs it and the mods folder does not have it, `pack_mod.py` builds it there.

## What it does not do yet

- `overrosa_pack` itself does not convert models: `tools/pack_mod.py` does it before the check.
- It does not pack a `.svmod`. That comes with the Workshop of SubVulpes.
- It does not unpack an archive. The folder must be a plain folder.

## The names of a map

A shop, a location, a spawn point or a placement names a building of the map. `overrosa_map.exe` lists these names, and it needs no game that runs:

```
overrosa_map <game folder> [<mod folder>]
```

`<game folder>` is the folder that holds `data/city.sbc`. Add `<mod folder>` for a mod with a map of its own: its files win. The list has one row for each building:

```
overrosa:hospital0@196,168              hospital          834, 744      0  100 x 144 m,  5 floors  .area1
```

1. The name for the key `location`. The part after `@` can stay out when the building stands once on the map, or when you want each one of them.
2. What the game uses the building for. This word is a name too: `overrosa:hospital`.
3. The middle, as `x, z` in meters. The key `position` has the same form.
4. The heading, the size with this heading, and the floors. A turn of 90 changes the width and the depth.
5. The label, the areas and the points of the building, when it has them. Write them after the name of the building: `overrosa:hospital0.area1`.

The spawn points of the map file come after the buildings. The exit code is 0, or 1 when a file of the map is bad or missing, or 2 for a wrong call.

## The drop test

The pack tool reads the numbers and the indexes of a vehicle, not its physics. A body with too few bonds can fold or give a number that is not finite. `overrosa_drop.exe` builds each vehicle of the mods with the physics of the game and finds that before a server offers the mod:

```
overrosa_drop [folder]
```

The folder holds `overrosa/mods/<id>/` (the layout of a game folder). The default is the current folder. The tool moves each frame point of a vehicle a little from its place, drops the body for 120 ticks, and then checks that every particle is finite, that the body fell, and that the distances between the frame points are back near their rest values (at most 10 percent off). A body that is made from a base of the game may change as much as that base does, plus 10 percent: the cabin of the base truck is soft. A record that the reader refuses is also listed. The exit code is 0 when every vehicle is stable, 1 when a vehicle fails or a record is refused, and 2 when the folder has no vehicle.

The tool does not drive the vehicle or hit a wall. A body that passes can still be hard to drive, so test it in the game.
