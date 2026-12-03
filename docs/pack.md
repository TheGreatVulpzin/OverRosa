# The pack tool

`overrosa_pack.exe` checks a folder of mods before a server offers it. Run it after you add or change a mod. It finds a bad file when you are at the desk, not when a player joins.

```
overrosa_pack <folder with the mod folders> [--files]
```

The folder is the one that holds the mod folders (on a game server: `overrosa/mods`). `--files` also lists each file with its size and its SHA-256.

## What it checks

1. **The scan of the host.** It runs the same scan that the game server runs, with the full check of each file on. It reports each mod that is ready, and each mod that the host leaves out (`left out: ...`): a manifest that is wrong, a file above a limit, a file that does not match its slot, a `scripts` folder, and so on (`host.md`).
2. **Each file by itself.** The host leaves a whole mod out when one file is bad, and it stops at the first one. The tool also checks every file of every mod on its own, so one run lists all bad files (`bad file: <path>: <reason>`).

Both use the rules of the client (`src/common/media_check.c`). The client calls the same code when it loads a file, so a file that passes here is a file that the client takes.

| Type | What the rules check |
| --- | --- |
| Model (`.csm`) | Version 1: the counts (1 to 8192 vertices and triangles), the size of the file against the counts, finite numbers, each triangle index below the vertex count. Version 2: each chunk inside the file, no chunk twice, a `VERT` and a `TRIS` chunk, the size of every chunk, finite numbers, the indices, the shading numbers, a file of at most 1 MB. |
| Sound (`.wav`) | `RIFF` and `WAVE`, a `fmt ` chunk with integer samples (PCM), a `data` chunk inside the file, mono, 8 or 16 bit, 4000 to 96000 Hz, at least one sample, at most 30 seconds. |
| Picture (`.png`) | The signature, a header first, a good checksum on every chunk, a size from 1 to 4096 on each side, 8 bit samples with a color type that the client reads (0, 2, 3, 4, 6), no unknown critical chunk, a palette for an indexed picture, picture data, the end chunk last with nothing after it. The tool does not decode the pixels. The decoder of the client does, with its own limits. |
| Map files (`.sbc`, `.sbb`, `.sbl`) | Only the check of the slot (the file is not empty). The readers of these files need the game itself, so the tool cannot run them. The server refuses a bad map file when it loads it. |

## The exit code

| Code | Meaning |
| --- | --- |
| 0 | Every mod is ready and no file is bad. |
| 1 | The scan left something out, or a file is bad. |
| 2 | A wrong call, or no mod in the folder. |

## What it does not do yet

- It does not convert glTF, GLB or OBJ models to `.csm`. `tools/model_convert.py` does that by hand (`model-convert.md`).
- It does not write `files.txt` and it does not pack a `.svmod`.
- It does not unpack an archive. The folder must be a plain folder.
