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
- `--map x,z,-y` sets the axes of the output. Each term is an axis, with an optional minus. The default is `x,y,z`. A map that mirrors the model (for example `x,y,-z` or `x,z,y`) reverses the winding of each triangle, so the faces keep their front side. A map that only turns the model (for example `x,z,-y`) keeps the winding. After the map, the tool writes the second and the third corner of each triangle in the other order (with their texture corners), because the game draws the front of a triangle that way. Checked in the game with a cube of six colors: without this the player sees the inside of the model.
- `--flip-v` uses `1 - v` for the texture coordinates.

The axes and the direction of `v` that the game expects are not checked in the game yet (the order of the corners is, see above). Check them with the model viewer of the debug executable and a test texture, then fix the defaults here.

## Tests

`tools/test_model_convert.py` has 33 tests: the OBJ and GLB cases, the refusals, every cut and every changed byte of a GLB, and JSON fields of a wrong type. One test holds the exact bytes of the output for a square. The same bytes are in the `badfiles` scenario of the client (`src/standalone/client_smoke_files.inc`), where the real reader loads them.

## Models with many materials: `model_split.py`

`tools/model_split.py` turns a rigged `.glb` or `.vrm` model (a character, for example) into the parts of a mod. It needs `mesh_simplify.py` and `model_convert.py` in the same folder. All three are in the SDK.

```
python -I tools/model_split.py <in.glb|in.vrm> <out folder> [--prefix NAME] [--tris N] [--budget MATERIAL=N] [--scale S] [--map x,y,z] [--no-flip-v] [--max-texture N] [--texture-mb MB] [--face-boost F] [--jobs N]
```

- One part for each material: `model/<prefix>_<n>.csm` and `data/texture/<prefix>_<n>.png`. With `--body` the picture is `model/<prefix>_<n>.png` instead, which is where the client looks for the body of a human (S5d): the game takes every picture of `data/texture` as a material of the world. A block part names one model and one material slot, so each part gets its own picture.
- The nodes and the skins are applied at the rest pose. The skeleton and the animations are not kept.
- The model fits into a cube of side 1, unless `--scale` is given.
- `mesh_simplify.py` reduces the triangles by edge collapse with the quadric error metric. The outline of the mesh stays closed, a seam of the texture is not crossed until no other collapse is left, and a collapse that turns a triangle over is refused. The budget `--tris` (30000 by default) is shared by the materials in proportion to the square root of their triangles. `--budget MATERIAL=N` sets one material by number or name.
- The texture `v` is flipped (glTF counts from the top). `--no-flip-v` keeps it.
- A picture that is not a power of two is resized to the nearest power of two. The client does not load other sizes.
- The corners of each triangle are written in the opposite order to glTF, because the game draws the front of a triangle that way. Without this the face of a character is culled and the inside of the head shows. `--keep-winding` turns it off. `model_convert.py` does the same.
- Each file holds at most 8192 vertices and 8192 triangles.

The reduction also stops when a material has lost more than 1 percent of its surface area, even if the triangle target is not reached. This keeps a thin sheet (hair) from getting holes. The result can have more triangles than `--tris`.

A face has thin layers (lashes, mouth, eyelids) that the reduction destroys when the budget is low. Give the head material a high budget, for example `--budget 2=8192`, and take the triangles from the body and the clothes.
The tool does this by itself for a material with `face`, `head`, `eye`, `mouth`, `brow`, `lash`, `teeth` or a matching Chinese or Japanese character in its name: the weight of its share is 3 times larger (`--face-boost`, 1 turns it off). `--budget` still sets a number by hand. The materials build in separate processes (`--jobs`, one for each processor by default), so the time is the time of the largest material. The tool reads and resizes the PNG pictures with the Python standard library only, and this is the slow part: about 25 seconds for a picture of 2048 by 2048 (the filter of PNG that predicts each byte from its neighbors). A picture that is already a power of two within the limits goes through with its own bytes and costs nothing. The model of the example (144 thousand triangles, six pictures of 2048) takes about 3 minutes.

**Choosing the parts.** A tool with a screen can drive `model_split.py` with three options.

- `--list` prints the materials as JSON and stops (no output folder is needed). Each entry has `part`, `material`, `name`, `triangles`, `face` (true when the name looks like a face) and `picture` (the sides, or null).
- `--skip MATERIAL` leaves out the part of a material (a number or a name, and the option can repeat). The fit into the cube uses all the materials, so the parts that stay keep their place and their file names (`<prefix>_<part>`), and the part of a skipped material is simply missing.
- `--settings FILE` reads the choices from a JSON file with the keys `prefix`, `tris`, `budget` (an object, material name to triangles), `skip` (a list), `scale`, `map`, `texture_mb`, `face_boost`, `max_texture` and `dds`. The file is checked as data: a size limit, only these keys, and a check of each type. An option of the command line wins over the same key in the file.

A screen reads `--list`, lets the person pick the parts and the budgets, writes the settings file and runs the tool again.

**Compressed pictures: `--dds`.** With numpy, `--dds` writes each picture as `data/texture/<prefix>_<n>.dds` in place of a PNG (`tools/dds_encode.py`). The file is DXT1 with a chain of levels down to 1 by 1. The client keeps the blocks as they are and the video card decodes them, so a picture of 2048 by 2048 takes 2.7 MB in place of 16 MB (a quarter with DXT5, an eighth with DXT1, and the chain adds a third). The avatar of the example went from about 96 MB of pictures to 13.7 MB, with all six pictures at 2048. The sides must be powers of two (the fit step makes them so). The encoder fits two end points along the main axis of the colors of each block and refines them once; it gave 40 dB against the PNG on the example. A game material has no alpha (the client sets it to 0 for a PNG), so DXT1 is used. A PNG and a DDS of the same name in one mod give one entry, and the DDS wins. A client that does not list `dds` in its request (an older one) gets a mod that has such a file left out, or refused when the mod is required.

The client rules for the file are in `src/common/media_check.c` (`media_check_dds`), the same code that the host and the pack tool run. A file with a header flag, a format, a side or a number of levels that the rules do not list is refused, and so is a file with a byte too few or too many. The file starts with the top row, as every DDS file does, and the texture memory of the game starts with the bottom row, so the client turns each level once when it loads it (`dds_flip_level`). When the video card has no S3TC, the client decodes the first level into plain points (`dds_decode_level`).

The pictures of all the parts together stay within `--texture-mb` (32 by default) as RGBA. While they take more, the largest one loses half of each side. Six pictures of 2048 by 2048 take 96 MB in the video memory, and with this limit they take about 32 MB.

The tool is slow for large models (about 85 seconds for 144000 triangles). It runs when a pack is built, not in the game.

Tests: `tools/test_mesh_simplify.py` and `tools/test_model_split.py`.

## What a model costs in a building

A block part goes into the mesh of its sector interior, when the sector is built (once, when the player comes near). Measured in the native client with the `blockparts` scenario (`SR_SMOKE_PARTS`), on one machine:

| Model | Triangles in the interior mesh | Build of the mesh |
| --- | --- | --- |
| The small test model | 1274 | 3.4 ms |
| A character of 6 parts (DS.vrm, 26000 triangles asked) | 32486 | 72 ms |

For the character: the neighbors of the triangles take 55 ms, the store of the mesh 13 ms and the first step 3 ms. The neighbors are the part that grows most. Before `tri_adjacency_find` (a grid of corners) it was a loop over all pairs of triangles, about 9 seconds for 22000 triangles.

The mesh of one sector interior holds at most 65536 vertices, quads and triangles in the native client. A block that does not fit is left out.

The `BENCH interior_*_ms` lines of the `blockparts` scenario print the timers of the game. The timers of the native client count the ticks of `QueryPerformanceCounter`. Before, they counted processor cycles and showed about 300 times too much.

## A model with a skeleton, a skin and clips (S5c)

`tools/skin_convert.py` reads a rigged `.glb` or `.vrm` and writes a model file with the chunks `SKEL`, `SKIN` and `CLIP`. The layouts are in `src/common/media_check.h`. The client never reads glTF or VRM.

```
python -I tools/skin_convert.py avatar.vrm avatar.csm --scale 1 --map x,y,z [--bones bones.ini] [--no-bones] [--skin N] [--clip-fps N]
```

- The mesh stands at the rest pose of the nodes, as in the modeling tool. Use `tools/model_split.py` first when the model has more than 8192 vertices or triangles. The converter refuses it and does not reduce it.
- A joint that maps to a bone of the human keeps the number of that bone (0 to 14). The names of the VRM humanoid are used when the file has them. Without them the usual names of Mixamo, Rigify and Unity are used. A file `--bones` has lines `<name of the joint>=<bone>` and wins over both. The bones are `hips`, `chest`, `head`, and `upper_arm_a`, `lower_arm_a`, `hand_a`, `upper_leg_a`, `lower_leg_a`, `foot_a` with the same names for side `b`. Side `a` is the side with the smaller x after `--map`. `none` frees a joint.
- `--no-bones` makes all joints free. Use it for a prop or an item.
- A skeleton has at most 256 joints (it was 128 before 2026-12-20). Joints with a bone stay, then the joints with the most weight. The weight of a joint that goes passes to its nearest ancestor that stays. A vertex keeps its 4 largest weights, and the 8 bit weights sum to 255.
- Each animation of the file becomes a clip (16 at most, 60 seconds at most). The clip keeps rotation and position of each joint that moves. A track holds 256 keys at most. For a longer animation use `--clip-fps` to sample it. The name of a clip is the name of the animation in lower case with `_` for other characters.
- A joint with a scale that is not the same on three axes, a shear or a negative scale is refused.
- `--split` writes a folder, as `tools/model_split.py` does: one part for each material with its picture, the triangles reduced to `--tris` in all. All parts have the same `SKEL` and `CLIP` chunks and each has its own `SKIN` chunk. The reduction removes a vertex and keeps the others where they are, so a vertex that stays keeps its own weights.
- `tools/skin_report.py` shows the bones and the weights before and after, and the error of two poses in percent of the size of the model: the pose of the game (only the joints with a bone move) and a pose where every joint turns. With `--image-folder` it writes front views with the error of each vertex in color.

- `tools/skin_verify.py` reads the files of a `--split` folder back, as a client would, and checks the skeleton (parents, rest pose against the model, each bone once, sides, chains, the head above the hips) and a pose: the file and the glTF model must put every vertex at the same place. With `--image-folder` it draws the skeleton over the model at rest and in the pose, front and side. Run it with the same `--map` and `--bones` as the conversion.
- `tools/skin_fit.py` fits a skinned model file to the human of the game, for a model that is made for the human body (not a prop). It scales the model so that its legs have the length of the legs of the game, and puts the hips at the origin. `--check` shows how far the rest pose of the model is from the rest pose of the game and how big the offset of each bone is. Without more options the file keeps the rest pose that its author made. The client turns each bone by a fixed offset that it works out from the skeleton (`tools/skin_retarget.py` is the reference of this rule), so the clips of the model stay true. `--bake-pose` moves the model to the rest pose of the game (the arms down) with the weights of the skin, and writes that pose as the rest pose. Use it when the model is only for this body, or for a tool that does not apply the offsets. A model with clips cannot be baked. `--repair-arms [RADIUS]` moves weight to the arm joints for the cloth of the torso that is near an arm (the sleeve and the shoulder), so that it follows the arm when the arm goes up. The hair and the head are not changed. `tools/skin_draw.py` draws a model in a pose to check the result (`--pose aim --near 3 0.45` for a close view of the shoulder). `tools/skin_shrink.py --body BODY.csm --cloth OTHER.csm ... --out DIR` pulls the skin vertices that have cloth over them a little inward (3 cm by default). Without it, the skin of an arm can show through a sleeve when the arm goes up, because the skin and the cloth follow slightly different weights. Run it after `skin_fit.py`. `tools/skin_spring.py in.vrm FOLDER [--file springs.ini]` adds spring bones (the chunk SPRG) to converted parts, from the VRM data. The file is the tuning of one model (`[rule WORD]` with the keys `stiffness`, `drag`, `gravity` and `colliders`, `[chain]`, `[collider]` sections). The scenario `tools/smoke/springs.txt` turns the player to show the swing.

`tools/make_clip_prop.py OUT.csm` writes a small test model with a clip named `idle` (a bar that turns). Copy it over `model/item_ak47.csm` of a test folder and run `tools/smoke/clipprop.txt` to see the client move it.

`tools/skin_hits.py --parts ds_0.csm ds_1.csm --out DIR` writes the chunk `HITS` (15 radii, one for each bone of the game) into a copy of the first part. A bone gets the sphere that holds 90 percent of the vertices that it moves most, within 0.05 to 0.75. A server that sets `hit_mode=model` in its `type=body` record uses these radii. A bone that no vertex follows keeps the radius of the game, and the tool says so. Run it after `skin_fit.py`.

`tools/skin_hide.py` (same arguments, the cloth files must be named `name_N.csm`) goes further: it writes the chunk `HIDE` into a copy of the body file: for each triangle, the parts that cover it. Give all the cloths at once, also two that are never worn together. The client does not draw the triangle while one of these parts shows, and the shadow still comes from the whole body. Nothing is deleted, so when another variant of the group shows (`group.clothes=dress:3,jacket:4+6` in the body record) the right part of the body shows again. For the test avatar it marks 1772 of the 4662 triangles of the body part.
- The rule is tested by `tools/test_skin_retarget.py`: the table of the game in the tool is the table of `src/game/human_body.c`, at rest the limbs of the model follow the directions of the game, a turn of a bone turns its limb as it turns the limb of the game, and a baked model gives the same pose as the rule. `tools/skin_verify.py` runs the same check on the real files.

A measure of `DS.vrm` (183 joints, 94585 vertices, 6 materials, 30000 triangles asked): the skeleton keeps 128 joints, 15 with a bone of the game. The cut moves 3.2% of the weight on average. The error is at most 0.024% of the size of the model in the pose of the game, and 2.8% at the 99th percentile when every joint turns. The cut joints are hair, tail and toes. They follow their parent until clips or spring bones move them. The skeleton, the 15 bones, the sides and a test pose pass `skin_verify` (the file and the model agree to 3e-8 of the size of the model), and `overrosa_pack` accepts the 6 parts.
