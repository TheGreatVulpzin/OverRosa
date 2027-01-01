# Demo Props

Three doors, a hatch, a crate that breaks, a chest and a sign. `make_files.py` makes the models and the picture. `CREDITS.txt` names the authors of the sounds.

## Try it

1. Build the mod with `tools/pack_mod.py` (`docs/pack.md`), because the models are `.obj` files.
2. Copy the result to `overrosa/mods/demo.props` of a server or of the client.
3. Write `demo.props` in `overrosa/mods/active.txt`.
4. Buy a Door Kit in the gun store and use it. The door stands in front of you.
5. Look at the door and press the use key.

A map can place the other props by their names, such as `demo.props:chest`, with a section `type=placement` (`docs/mod-keys.md`, "Records in a map file"). An action can make them too (`action=spawn`).

The vault door and the chest start locked. Hold the Vault Key, look at the door and use the key. Then press the use key.

At an open chest, the key that loads a magazine puts the item of your hand in. With an empty hand it takes the selected item out. The mouse wheel selects.

## The keys

| Key | What it does here |
| --- | --- |
| `static=true` | The sign never moves. |
| `health=12` | The crate breaks after this damage. A shot of the M-16 takes about 3 points of a prop. |
| `destroy_action=drop_bandage` | A bandage falls out of the broken crate. |
| `door.hinge=-0.5, 0, 0` | The door turns on its left edge. This key makes a prop a door. |
| `door.hinge_axis=1, 0, 0` | The hinge of the hatch lies flat, so the hatch opens up. |
| `door.direction=front` | The vault door opens to its front only. The other doors open away from the player. |
| `door.spring=2` | The shop door closes after a push. |
| `door.close_delay=5s` | The shop door closes by itself. |
| `door.locked=true` | The vault door starts locked. |
| `container.slots=12` | The chest holds twelve items. |
| `prompt=Read the sign` | The text that a player sees near the sign. |
| `open_prompt`, `close_prompt`, `locked_prompt` | The vault door has its own text for each state. `{use_key}` is the use key of the player. |
| `use_action=read_sign` | What the use key does. |
| `key.unlocks=vault_door, chest` | The key locks these props or unlocks them. |

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
