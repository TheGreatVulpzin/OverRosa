# Spring lab

The spring lab is a desktop tool. It helps you tune the hair, the tail and the cloth of an avatar, and the skin weights of its mesh. It runs the same spring bone code as the game, so what you see here is what the game does.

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

- Windows, Python 3 with `numpy`, `Pillow` and `tkinter`.
- The Visual Studio Build Tools, only to build the library one time.
- A converted model folder. It holds `model/NAME_n.csm` files. Optional: `data/texture/NAME_n.png` for the textured view, and `joint_names.txt` for joint names.

## Quick start

1. Build the library one time. Run `tools/spring_lab/build.cmd`. It writes `work/spring_lab/spring_sim.dll`.
2. Make the joint names. Run this command. It reads the node names of the VRM file.

```powershell
python -I tools/spring_lab/make_names.py work/avatar/DS.vrm work/avatar/fit24 --file work/avatar/ds_springs.ini
```

3. Open the tool.

```powershell
python -P tools/spring_lab/lab.py work/avatar/fit24
```

4. Choose the motion `run forward` and set the speed to 10 or more. Look at the bar at the bottom. The words `deepest hit: none` mean that no chain goes inside a collider.

To make one picture without a window, add `--shot out.png`. You can also add `--motion`, `--time`, `--speed`, `--az`, `--el`, `--chain` and `--draw`.

## The window

### The picture

- Gray points or triangles are parts of the body. Colored parts are on a chain. Gray hair is on no chain, so it moves with the head and looks stiff.
- Blue spheres are colliders. Green spheres are the colliders that the selected chain hits. The yellow sphere is the selected collider.
- White lines are the chains. A red line is a segment inside a collider that its chain hits.
- A yellow ring marks the selected joint.
- The camera follows the body.

### The mouse (tool `orbit`)

| Action | Result |
|---|---|
| Drag with the left button | Turn the camera |
| Drag with the right button | Move the picture |
| Mouse wheel | Zoom |

### The bottom bar

| Control | What it does |
|---|---|
| motion | Choose the motion of the body |
| speed | Set the speed of the body, from 1 to 14 |
| Pause, Step, Restart | Control the simulation. Step moves one frame |
| draw | `points`, `solid` or `textured` |
| floor | Keep the chains above the floor |
| face -z | Turn the front of the body to the other side |
| bones | Show the skeleton |
| side, front, back, top | Set the camera |
| orbit, select, pick joint, move collider | Choose what the left mouse button does |
| Save | Write the changes to the model files |

The text on the right of the bar shows the time and the deepest hit of each chain.

### The motions

`stand`, `run forward`, `run and stop`, `run and turn`, `run backward`, `strafe`, `jump`, `run in a circle`. The body moves in the space of the model, and the legs swing, so the chains see the same kind of motion as in the game.

## The tabs

### Chains

A chain is a line of joints. The first joint is the pivot. The body moves the pivot. The next joints hang from it and swing.

1. Click a chain in the list.
2. Change the sliders. The result shows at once.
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

1. Click a collider in the list.
2. Change the joint, the offset (x, y, z) and the radius.
3. Click `Apply`.

You can also use the tool `move collider` and drag the sphere in the picture. The offset is in the rest pose of the joint. A model has at most 32 colliders. When you delete a collider, the masks of the chains shift to match.

### Weights

The weights say how much each joint moves each vertex. Use this tab when a lock of hair is bound to the wrong joint.

1. Choose the tool `select`. Drag a box in the picture. The tool selects all vertices in the box, front and back.
2. Choose a joint in the field `joint`. You can also use the tool `pick joint` and click a joint.
3. Set `amount`. A value of 1 gives all the weight to the joint.
4. Click `Give the amount to the joint`.
5. Click `Undo` to go back.

`show weight of joint` colors the picture by the weight of the joint. Blue is zero. Red is full.

A vertex keeps its four strongest joints. The weights are scaled to sum to one when you save.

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

Click `Save`.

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
- `lab.py` draws the picture and measures the hits. `lab_ui.py` is the window.
- A chain is a Verlet chain. Each joint keeps its speed (drag), goes back to its rest place (stiffness) and goes down (gravity). The distance to the joint before it stays the same. The segment between two joints is a capsule for the collision.

## Industry background

The settings follow the tools that artists already know.

- VRM spring bones (stiffness, drag, gravity, colliders): https://github.com/vrm-c/vrm-specification/tree/master/specification/VRMC_springBone-1.0
- UniVRM spring bone editor: https://vrm.dev/en/univrm/springbone/univrm_springbone/
- VRChat PhysBones, with the limit type Angle that `max angle` copies: https://creators.vrchat.com/avatars/avatar-dynamics/physbones
- Blender weight paint, the model for the weight heat map: https://docs.blender.org/manual/en/latest/sculpt_paint/weight_paint/index.html

The plan and the study of prior art are in section S5c of `docs/modular.md`.

## Known limits

- The pictures are flat shaded. There is no real light.
- The weight tool selects by a box, with no brush.
- You cannot add joints or bones. Use the source model for that.
- There is no hinge or polar limit. Each chain has one cone.
- The motions are canned. The tool does not play the clips of the game.

## Tests

- `python -P tools/test_spring_lab.py` tests the file round trip, the shift of the masks, the refusal of a bad file, the angle limit and a run of the real step.
- `build/hook/test_skin_spring.exe` tests the spring step in C.

## Change log

- 2026-12-19: first version. Chains, colliders, weights, joint names, three draw modes, collider drag, the angle limit `max angle` (chunk `SPLM`).
