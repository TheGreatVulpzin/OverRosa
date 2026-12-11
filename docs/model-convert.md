# The model converter

`tools/model_convert.py` makes a model file of the client (`CSMo` version 2, see `m0-facts.md`, section 4) from a `.glb` or an `.obj` file. The host runs it when it builds a pack. The client never reads glTF or OBJ.

```
python -I tools/model_convert.py <in.glb|in.obj> <out.csm> [--scale S] [--map x,y,z] [--flip-v] [--smooth]
python -I tools/model_convert.py --check <file.csm>
```

## What it writes

The output has three chunks: `VERT` (the places), `TRIS` (the triangles) and `TEXC` (the texture corners of each triangle). With `--smooth` it adds `SHAD` (all triangles smooth), and the client makes the vertex normals. Without it all triangles are flat. The client computes the normals, the neighbors and the render vertices itself.

The tool reads its own output again with the rules of the client before it writes the file. A file that the client would refuse is never written.

## What it reads

| Input | Read | Not read |
| --- | --- | --- |
| `.obj` | `v`, `vt`, `f` (also negative indices, and faces with more than 3 corners, which become triangle fans) | Normals, groups, materials, lines, points |
| `.glb` (glTF 2.0, one buffer inside the file) | The meshes that the nodes name (all meshes when there is no node). `POSITION`, `TEXCOORD_0` (floats) and the indices (8, 16 or 32 bit) | Materials, textures, skins, animations, cameras |

## What it refuses

- More than 8192 vertices or 8192 triangles, an output above 1 MB, an input above 16 MB.
- A number that is not finite, or too large for a 32 bit float.
- In a GLB: an extension that the file requires, a buffer in another file or in a data address, sparse or normalized accessors, a triangle mode other than a list, an accessor or an index outside its data, and any JSON field of a wrong type.
- A node that moves, turns or scales its mesh. Apply the transform in the modeling tool before the export.

A refusal prints one line and the tool exits with code 1. It writes no file.

## The options

- `--scale S` multiplies each position by `S`.
- `--map x,z,-y` sets the axes of the output. Each term is an axis, with an optional minus. The default is `x,y,z`. A map that mirrors the model (for example `x,y,-z` or `x,z,y`) reverses the winding of each triangle, so the faces keep their front side. A map that only turns the model (for example `x,z,-y`) keeps the winding.
- `--flip-v` uses `1 - v` for the texture coordinates.

The axes and the direction of `v` that the game expects are not checked in the game yet. Check them with the model viewer of the debug executable and a test texture, then fix the defaults here.

## Tests

`tools/test_model_convert.py` has 33 tests: the OBJ and GLB cases, the refusals, every cut and every changed byte of a GLB, and JSON fields of a wrong type. One test holds the exact bytes of the output for a square. The same bytes are in the `badfiles` scenario of the client (`src/standalone/client_smoke_files.inc`), where the real reader loads them.
