# Demo Containers

A bag, a pouch for magazines, a pouch for empty magazines, and a safe with a key. `make_files.py` makes the models and the picture. `CREDITS.txt` names the authors of the sounds.

## Try it

1. Copy the folder to `overrosa/mods/demo.containers` of a server or of the client. Build it first with `tools/pack_mod.py` (`docs/pack.md`), because the models are `.obj` files.
2. Write `demo.containers` in `overrosa/mods/active.txt`.
3. Buy a Duffel Bag in the gun store.
4. Hold the bag in the right hand and another item in the left hand. Press the key that loads a magazine.
5. Turn the mouse wheel to select an item, and press the key that loads a magazine. The item goes to the empty left hand.
6. Hold the key for the other hand and press the same key. The last item comes out.

The text under the name shows the used slots, such as `+3/6`. A locked container shows `+locked`. F1 shows the keys.

The safe starts locked. Hold it in one hand and the Safe Key in the other hand, and use the key. Then use the safe to open it.

## The keys

| Key | What it does here |
| --- | --- |
| `container.slots=6` | The bag holds six items. |
| `container.max_mass=12kg` | All the items in it together have at most this weight. |
| `container.max_item_length=0.9` | The largest number in the `size` of an item. |
| `container.rejects=overrosa:door` | This item never goes in. |
| `container.nesting=empty` | The bag goes into another container only with nothing in it. |
| `container.accepts=#magazines` | Only the items with this tag go in. |
| `container.condition=other.empty` | Only an item with no rounds goes in. |
| `container.requires_open=true` | The use key opens and closes the safe. |
| `container.open_model=safe_open` | The look of the open safe. |
| `container.locked=true` | The safe starts locked. |
| `locked_effect=safe_rattle` | The sound when a player tries the locked safe. |
| `key.unlocks=safe` | The key locks the safe or unlocks it. |

The magazines of the game have no tags. Five patches in `content/containers.ini` give each one the tag `magazines`. Another mod can add the tag to its own magazine with `tags=magazines`.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
