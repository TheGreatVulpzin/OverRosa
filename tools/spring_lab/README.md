# Rosa Avatar Lab

Rosa Avatar Lab is a desktop tool. It helps you tune the hair, the tail and the cloth of an avatar, and the skin weights of its mesh. It runs the same spring bone code as the game, so what you see here is what the game does.

Keep this file current. When you change the tool, change this file in the same commit.

## What you can do

- Watch an avatar run, turn, jump and stop, with the spring bones on.
- See the colliders (spheres) and the chains (lines) over the model.
- See a red mark when a part of a chain goes inside a collider that it should hit.
- Change the numbers of each chain and see the result at once.
- Change the colliders: the joint, the place and the size.
- Change the skin weights of the vertices.
- Save the result into the model files. The game checker must accept each file first.

## What you need

- Windows, Python 3 with `numpy`, `Pillow`, `tkinter`, `moderngl` and `glfw`. Install them with `pip install --user moderngl glfw`. The window needs OpenGL 3.3.
- The Visual Studio Build Tools, only to build the library one time.
- A converted model folder. It holds `model/NAME_n.csm` files. Optional: `data/texture/NAME_n.png` for the textured view, and `joint_names.txt` for joint names.

## Quick start

1. Build the library one time. Run `tools/spring_lab/build.cmd`. It writes `work/spring_lab/spring_sim.dll`.
2. Make the joint names. Run this command. It reads the node names of the VRM file.

```powershell
python -I tools/spring_lab/make_names.py work/avatar/DS.vrm work/avatar/fit24 --file work/avatar/ds_springs.ini
```

3. Open the tool. Build `RosaAvatarLab.exe` one time with `tools/spring_lab/build_lab.cmd`. Then double click `work/spring_lab/RosaAvatarLab.exe`. It asks for a model folder. You can also drop a folder on it. Keep `RosaAvatarLab.exe` inside the OverRosa folder: it finds `tools/spring_lab/lab.py` above its own folder. Do not commit it. It is only a launcher. The command line does the same:

```powershell
python -P tools/spring_lab/lab.py work/avatar/fit24
```

4. Choose the motion `run forward` and set the speed to 10 or more. Look at the bar at the bottom. The words `deepest hit: none` mean that no chain goes inside a collider.

To make one picture without a window, add `--shot out.png`. You can also add `--motion`, `--time`, `--speed`, `--az`, `--el`, `--chain` and `--draw`.

## The window

One window. The picture is in the middle, the tabs are on the right, the tools and the views are on top, and the playback is at the bottom. The picture grows when you make the window larger. The layout follows the 3D tools that artists know (a tool bar, a viewport, a properties panel, a timeline).

Add `--separate` to open two windows in two processes (the picture and the controls). Use it if the control window ever makes the picture stutter. The one window is the default because the picture is drawn by the GPU and costs very little.

### The picture

- Gray points or triangles are parts of the body. Colored parts are on a chain. Gray hair is on no chain, so it moves with the head and looks stiff.
- Colliders are real spheres: a shaded, see-through ball with three rings, so you see their size and place in 3D. Blue ones are normal. Green spheres are the colliders that the selected chain hits. The yellow sphere is the selected collider.
- White lines are the chains. A red line is a segment inside a collider that its chain hits.
- A yellow ring marks the selected joint.
- The camera follows the body.

### The mouse (tool Orbit)

| Action | Result |
|---|---|
| Drag with the left button | Turn the camera |
| Drag with the right button | Move the picture |
| Mouse wheel | Zoom |

### The top bar

| Control | What it does |
|---|---|
| Orbit, Select, Pick joint, Move collider | Choose what the left mouse button does |
| Side, Front, Back, Top | Set the camera |
| points, solid, textured | Draw mode |
| Undo, Redo | Go back and forward in the history |
| Open... | Open another model |
| Save | Write the changes to the model files |

### The bottom bar

| Control | What it does |
|---|---|
| Pause or Play | Stop or start the simulation |
| Position | The time in the animation. Drag it to go to a time. The springs keep state, so the tool runs the animation again from the start up to that time. This takes about one second for each 2 to 3 seconds of animation, and the window stays alive meanwhile |
| Step | Move one frame |
| Restart | Start the motion again |
| Motion | Choose the motion of the body |
| Body speed | Set the speed of the body, from 1 to 14 |
| Time scale | The speed of the simulation, from 0.05x to 1.5x. The buttons 1x, 0.5x, 0.25x and 0.1x set it fast |
| Freeze body | Stop the pose of the body where it is now. The clock and the springs keep running, so you see the chains swing or settle on a body that does not move. Turn it off to move again. Restart starts the pose again from time 0 |
| Floor | Keep the chains above the floor |
| Face -z | Turn the front of the body to the other side |

The line at the very bottom shows the time and the deepest hit of each chain.

### Colors

The window is dark. The title bar is dark too on Windows 10 and 11.

### Keys

They do nothing while you type in a text field.

| Key | Action |
|---|---|
| Space | Pause or play |
| R | Restart |
| F | Freeze or free the body |
| . | Step one frame |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+S, Ctrl+O | Save, open another model |
| [ and ] | Slower and faster simulation |
| 1, 2, 3, 4 | Side, front, back, top |
| O, S, J, M | Tool: orbit, select, pick joint, move collider |

### Slow motion

The control `Time scale` in the bottom bar sets the speed of the simulation, from 0.05x to 1.5x. The buttons 1x, 0.5x, 0.25x and 0.1x set it fast. The keys `[` and `]` go down and up one step. The step of the physics stays the same at each speed, so the result is the same as at full speed, only slower. The picture blends the last two states, so slow motion stays smooth. Use it to look at a hit, or at the swing of a lock of hair.

`Body speed` is another control. It sets how fast the body runs.

### The motions

`stand`, `run forward`, `run and stop`, `run and turn`, `run backward`, `strafe`, `jump`, `run in a circle`, `sway side to side` and `sway and turn`. The body moves in the space of the model. The legs swing, and the arms hang down at the sides and swing against the legs (the model rests in a T pose, so the tool turns the upper arms down). The chains see the same kind of motion as in the game.

## Open a model

Start the tool with no folder, or click Open in the top bar. The start window asks for a model folder.

- The window shows only the list of recent models (the last 8). Double click one, or select it and click Open.
- Browse... opens a folder dialog for a model that is not in the list. Choose the folder that holds a folder named `model`. The `.csm` files are inside `model`. Example: `work/avatar/fit24`.
- The tool also accepts the folder `model` itself, and a folder that holds one model.
- When the choice is wrong, the window says why and stays open. It never closes by itself.
- The list is in `work/spring_lab/recent_models.txt`.
- Open starts a new window for the other model and closes this one. Edits that you did not save are lost, and the tool asks first.

## The tabs

### Chains

A chain is a line of joints. The first joint is the pivot. The body moves the pivot. The next joints hang from it and swing.

1. Click a chain in the list. Ctrl+click adds a chain, Shift+click selects a range. `Select all` selects every chain. `Select same group` selects the chains that start at the same pivot (the strands of one lock of hair).
2. Change the sliders. The result shows at once. With many chains selected, a slider changes only its own value in all of them. The other values of each chain stay as they are. `Joints` is for one chain only.
3. Select the colliders that the chain must hit in the list below the sliders.

| Value | Range | Effect |
|---|---|---|
| stiffness | 0 to 4 | The force that pulls the chain back to its rest shape. A high value makes it stiff |
| drag | 0 to 1 | The damping. A high value makes the chain stop sooner |
| gravity | 0 to 20 | The pull down, in units per second squared |
| max angle | 0 to 120 | The largest turn of each segment from its rest direction, in degrees. 0 means the default of 70 |
| joints | list | The joint numbers, pivot first. Example: `40,52,74` |

Buttons:

- `Apply joints` sets the joint list that you typed.
- `All` and `None` select all colliders or none.
- `New chain` makes a chain from the selected joint and its first children.
- `Delete` removes the chain.
- `Copy to rest of group` gives the values of this chain to all chains that have the same pivot.

Rules of the format:

- A chain has 2 to 16 joints. A model has at most 64 chains.
- A joint that moves is in one chain only. It is never the pivot of a chain.
- Each joint is a child of the joint before it.

### Colliders

A collider is a sphere that follows a joint. Chains cannot go inside it.

1. Click a collider in the list. Ctrl+click and Shift+click select many.
2. Drag a value to change it. Press on the number and move the mouse left or right (as in CorelDRAW or Blender). Hold Shift for fine steps. Hold Ctrl for coarse steps. The mouse wheel also works. A double click opens a text box: type a number and press Enter.
3. The result shows at once. There is no Apply button.

With one collider the value is exact. With many colliders selected, every one gets the same change. So a drag of the radius makes all of them larger by the same amount, and a drag of an offset moves them together. A joint is set to the same joint for all.

You can also use the tool Move collider and drag the sphere in the picture. The offset is in the rest pose of the joint. A model has at most 32 colliders. When you delete a collider, the masks of the chains shift to match.

### Weights

The weights say how much each joint moves each vertex. Use this tab when a lock of hair is bound to the wrong joint.

1. Choose the tool Select vertices. Drag a box in the picture. The tool selects all vertices in the box, front and back.
2. Choose a joint in the field `joint`. You can also use the tool Pick joint and click a joint.
3. Set `amount`. A value of 1 gives all the weight to the joint.
4. Click `Give the amount to the joint`.
5. Click `Undo` to go back.

`show weight of joint` colors the picture by the weight of the joint. Blue is zero. Red is full.

A vertex keeps its four strongest joints. The weights are scaled to sum to one when you save.

### View

Each part of the picture has a switch and an opacity from 0 to 100.

- Model, Colliders, Chains and Skeleton bones.
- Selected joint ring.
- Show only the selected chain: the other chains go away.
- Show only the colliders of the selected chain.
- Colliders show through the model (x-ray). It is on at the start. Turn it off to hide a sphere that is behind the body, as a real solid would be.
- Reset these settings.

The opacity of the model uses a transparency that does not depend on the draw order (weighted blended transparency), so the picture stays clean at any opacity and you can see a collider inside the body. All the sliders of the tool look the same: the name on the left, the slider, the value on the right.

### History

Every edit of the chains, the colliders and the weights adds a state to the list. An edit that you repeat in one second (a slider drag) is one entry.

- Click an entry to go to that state. Undo and Redo move one entry (Ctrl+Z, Ctrl+Y). A new edit after an undo drops the states ahead.
- A star marks the state that you saved.
- The history lives while the window is open.

Backups are the safety net for longer times. The tool writes a backup every 3 minutes when something changed, and on each Save. A backup is a folder with the same layout as a model, in `work/spring_lab/backups/MODEL_NAME/DATE_TIME/`. The tool keeps the newest 20. Back up now makes one at once. Restore selected goes back to a backup. The restore is an edit, so you can undo it. You can also open a backup folder as a model.

### Joints

A tree of all joints with their names. Click a joint to select it.

## Fix a problem

| Problem | What to do |
|---|---|
| Hair looks stiff | Check the color first. If the hair is gray, it is on no chain: add a chain. If it is colored, lower `stiffness` (0.2 to 0.5) and raise `gravity` (3 to 6) |
| Hair is too soft | Raise `stiffness` (1.0 to 1.5) and `drag` (0.25 to 0.4). Lower `gravity` (0.5 to 1.5) |
| Hair or tail goes through the body | Select more colliders for the chain. For a tail, select the colliders of the legs and the skirt. If it still goes through, make the sphere larger or move it |
| Hair goes far back when the body runs | Lower `max angle` of the chain (25 to 45). Raise `stiffness` and `drag` a little |
| Hair does not follow the shape of the model | Fix the weights in the tab Weights |
| A part has no spring | The part needs joints. If the model has joints there, add a chain. If not, add bones in the source model and convert it again |

### Add more springed parts

1. Open the tab Joints. Find joints for hair or cloth that are in no chain.
2. Open the tab Chains. Type the joints in the field `joints`, pivot first. The pivot is a joint that the body moves, such as `Head`. Example: `40,52,74`.
3. Click `Apply joints`.
4. Set the numbers and select the colliders.

Use the pivot that the other chains of that part use. Look at an existing chain for an example.

## Save

Click Save.

- The tool writes the chains, the colliders and the weights to every part file.
- The game checker examines each file before the tool writes anything. If one file fails, the tool writes nothing and shows the reason.
- The first save makes a copy `NAME_n.csm.bak` of each part.
- The tool does not change the textures, the mesh or the skeleton.

To use the model in the game, copy the folder as you copied it before.

## Notes about the model files

- The model is split into parts. Each part has its own vertices, triangles and weights. All parts hold the same skeleton and the same chains.
- The chunk `SPRG` holds the chains and the colliders. The chunk `SPLM` holds the `max angle` of each chain. The tool writes `SPLM` only when a chain has a value other than 0.
- A server that does not know `SPLM` skips it. The layouts are in `src/common/media_check.h`.
- If you run `tools/skin_spring.py` again, it makes new chains and removes the old `SPLM`. Set the angles again in the lab.

## How it works

- `spring_sim.c` wraps `src/common/skin_spring.c` in a library. The tool calls it with Python `ctypes`. There is no second copy of the physics.
- `lab_sim.py` makes the pose of the body for each frame and calls the step 60 times each second.
- `lab_model.py` reads and writes the part files.
- `lab.py` holds the lab logic (simulation, hits, weights) and draws the pictures of `--shot` on the CPU.
- `lab_view.py` is the picture window (process 1). It owns the simulation and the camera. The GPU does the skinning: the vertex shader blends the four joint matrices of each vertex, as the game does.
- `lab_ui.py` is the control window (process 2). It sends each edit to the picture window as a message. The messages are listed at the top of `lab_view.py`.
- A chain is a Verlet chain. Each joint keeps its speed (drag), goes back to its rest place (stiffness) and goes down (gravity). The distance to the joint before it stays the same. The segment between two joints is a capsule for the collision.

## Speed

Numbers for the model `fit24`: 17132 vertices, 34144 triangles, 128 joints, 31 chains, 32 colliders. Time of one frame on the PC of the owner, with the PC busy.

| Part | Python picture (first version) | Faster Python picture | OpenGL picture |
|---|---|---|---|
| Step and hit check | 150 to 490 ms | 5 to 15 ms | 5 to 10 ms |
| Picture, mode `points` | 1000 ms | 60 to 90 ms | about 5 ms |
| Picture, mode `solid` | 2700 ms | 380 to 470 ms | about 5 ms |
| Picture, mode `textured` | 3000 ms | 380 to 480 ms | about 5 ms |
| Whole frame | 1500 to 3500 ms | 70 to 500 ms | 13 to 15 ms (the screen sets the limit at 60 frames a second) |

Rules that keep it fast:

- Skinning and triangles stay on the GPU. Do not skin on the CPU for the picture.
- The check of the hits is one numpy pass over all segments and colliders (`segment_depths`). Do not write a Python loop over the segments.
- The picture reads the depths that the step computed.
- Colors go to the GPU only when the selection or the weights change.
- The control window does no drawing. It only reads messages every 30 ms.
- The CPU path (`--shot`) stays for pictures without a window. It uses the core of PIL for the triangles and falls back to the public call if a test at start fails.

## Industry background

The settings follow the tools that artists already know.

- VRM spring bones (stiffness, drag, gravity, colliders): https://github.com/vrm-c/vrm-specification/tree/master/specification/VRMC_springBone-1.0
- UniVRM spring bone editor: https://vrm.dev/en/univrm/springbone/univrm_springbone/
- VRChat PhysBones, with the limit type Angle that `max angle` copies: https://creators.vrchat.com/avatars/avatar-dynamics/physbones
- Blender weight paint, the model for the weight heat map: https://docs.blender.org/manual/en/latest/sculpt_paint/weight_paint/index.html

The plan and the study of prior art are in section S5c of `docs/modular.md`.

## Known limits

- The picture window needs OpenGL 3.3. If it does not open, update the graphics driver.
- The textured mode ignores the alpha of the texture.
- The pictures are flat shaded. There is no real light.
- The weight tool selects by a box, with no brush.
- You cannot add joints or bones. Use the source model for that.
- There is no hinge or polar limit. Each chain has one cone.
- The motions are canned. The tool does not play the clips of the game.

## Tests

- `python -P tools/test_spring_lab.py` tests the file round trip, the shift of the masks, the refusal of a bad file, the angle limit, a run of the real step and the check of the hits.
- `build/hook/test_skin_spring.exe` tests the spring step in C.

## Change log

- 2026-12-19: first version. Chains, colliders, weights, joint names, three draw modes, collider drag, the angle limit `max angle` (chunk `SPLM`).
- 2026-12-19: OpenGL picture window (moderngl and glfw) in its own process, with the control window in another process. GPU skinning. About 13 ms for a whole frame instead of seconds.
- 2026-12-19: faster. The check of the hits is one numpy pass, the picture reuses it, the triangles draw through the core of PIL, and the skinning blends the matrices first. The files and the physics do not change.
- 2026-12-19: one window by default (`--separate` keeps two). New layout: tool bar on top, picture in the middle, tabs on the right, playback at the bottom, keys for the common actions.
- 2026-12-19: renamed RosaModelLab (RML) with a launcher `RML.exe`. Dark window. The `Time` control for slow motion, with blended pictures. The motions `sway side to side` and `sway and turn`: the body rocks on its place and the camera follows the hips, so it looks like a camera that rocks around a still body.
- 2026-12-21: renamed Rosa Avatar Lab, with the launcher `RosaAvatarLab.exe`. It comes before the avatar and model tool of OverRosa.
- 2026-12-19: the arms hang down. Start window with a folder check, recent models and Open. View tab (visibility and opacity). History tab with undo, redo, jump, and backups every 3 minutes with restore. Texts reviewed.
- 2026-12-19: the opacity of the model is order independent (no torn faces). The bars are shorter and fit a 1366 pixel screen. All sliders look the same. New `Position` slider to go to a time of the animation. `Time` is now `Time scale`.
- 2026-12-19: `Freeze body` (key F) stops the pose of the body while the time and the springs go on.
- 2026-12-19: select many chains and many colliders. Drag fields for the collider values (`lab_scrub.py`). The colliders change at once, with no Apply button.
- 2026-12-19: the colliders are 3D spheres (shaded ball and rings) with an x-ray switch in the View tab.
- 2026-12-20: the camera works with every tool: turn it with the middle button or with Alt and the left button, and pan with the right button. The picture stresses only what the open tab is about: yellow marks and dimmed chains show only in their own tab (or with their own tool).
- 2026-12-20: three ways to select vertices, and a gizmo for colliders.
  - Brush (key B): a ball (see-through, orange) that sits on the surface under the pointer. A stroke selects the vertices inside the ball, in 3D, so it follows the surface and does not reach through the model. The radius is in centimeters (Weights tab, or Ctrl and the wheel). Shift adds to the selection. Ctrl takes from it.
  - Piece (key L): click a lock of hair, a sleeve or any part that is one piece of mesh, and it takes all of it. The buttons Piece, Grow, Shrink, Invert and All in the Weights tab work on the selection. The box tool (S) also takes Shift and Ctrl.
  - Brush and Piece take only the vertices in front of the surface. Turn this off in the Weights tab to take the back too.
  - Tool Move collider: the selected collider has three arrows (red x, green y, blue z of the world) and a yellow dot on its edge. Drag an arrow to move the collider along that axis. Drag the dot to change the radius. Drag the sphere itself to move it in the plane of the picture.
- 2026-12-20: the brush is a 3D ball on the surface, not a circle on the screen.
- 2026-12-20: show only a part of the model, and add or remove a joint.
  - Weights tab, row Show: `Hide selected` (key H) hides the selected vertices. `Only selected` (key I) hides all the others. `Show all` brings everything back. A hidden vertex is not drawn, and the tools do not pick it. A triangle is hidden when one of its vertices is hidden.
  - View tab, Slice: choose an axis (left-right, up-down, front-back, or camera depth) and two limits in centimeters from the middle of the body. Only the model between the limits is drawn. Camera depth cuts from the front of the picture, so you see inside.
  - View tab, Parts: one check box for each file of the model.
  - Joints tab, `Add child joint...`: a new joint at the end of the list, a child of the selected joint, at a place that you give (centimeters from the parent). It has no weight. Give it weight in the Weights tab. `Remove joint...`: merges the selected joint into its parent. Its vertices, children and colliders go to the parent. A joint of a chain, a joint with a bone of the game, a joint with a rest rotation and a model with animation clips are refused. The game allows 256 joints. A model that has all 256 needs a free place first: remove a joint that does nothing.
  - Both buttons write the model files at once, with the edits that you did not save. A backup is written first (History tab). The model opens again after the change.
- 2026-12-20: a model that faces -z (the toes are at smaller z than the feet, as in a VRM that the converter did not turn) is turned half a circle in every motion, so it walks toward its front and the hair trails behind it. Before, such a model walked backward and its hair streamed to its front. The check `Face -z` still turns the whole motion.
- 2026-12-20: `Complete chains (tips and forks)` in the Chains tab, and `python -P tools/spring_lab/complete_chains.py FOLDER`. A joint that hangs under a chain and is in no chain goes into a chain. A joint at the tip extends the chain. A joint at a fork gets a chain of its own: the game refuses a chain whose first joint moves in another chain, so the fork is linked to the first joint of the chain above (it stays where it is at rest) and takes the numbers of that chain. It writes the files at once, like the joint buttons.
- 2026-12-20: Weights tab, `Make the selection swing (new joints and chain)`. For a lock of hair, a ribbon or a fin that has no joint of its own (the model holds it 100 percent to the head), select its vertices (the tool Piece is the fast way) and click. For each piece of the selection the tool makes 2 to 6 joints along its long axis, spreads the weights of its vertices over them (the end near the head keeps the old joint), and adds a chain that hangs from the joint that held the piece. The chain takes the median numbers of the other chains, and the colliders of the chains of that joint. Tune it in the Chains tab. It writes the files at once, like the joint buttons. A piece needs 6 vertices and 3 cm of length.
