# Demo Actions

Items that do something when a player uses them. The mod has no script. An action (`type=action`) says what happens, and an item or a bullet starts it.

## The items

| Item | What it does |
| --- | --- |
| Med Kit | Hold still for two seconds and get 40 health. It has three uses, and it stays in the inventory when it is empty |
| Medical Supplies | Fills the med kit in the other hand. It serves one time |
| Blast Pistol | Its bullets explode where they hit |
| Grenade | The use key throws it. It explodes on the first thing that it touches |

## Try it

1. Build the mod:

   ```
   python -I tools/pack_mod.py examples/demo-actions <game folder>/overrosa/mods
   ```

2. Write `demo.actions` in `overrosa/mods/active.txt`.
3. Buy the items in a gun store.

## The keys

| Key | What it does here |
| --- | --- |
| `use_action=start_heal` | The use key starts this action |
| `ammo=3`, `consume=true` | The item has three uses, and the action takes one |
| `keep_when_empty=true` | The item stays with no use left |
| `action=wait`, `time`, `progress_text` | A wait with a bar on the screen |
| `cancel_events=hurt, move, unequip` | What stops the wait. The use is not lost |
| `next`, `fail_action` | The action that runs after this one, and the one that runs when it fails |
| `condition=health<100` | The action fails when this is not true |
| `hit_action=blast` | In a bullet: the action of a hit |
| `effect`, `message` | What the players see and hear, and the text for the target |

The server runs the actions. A client only shows the effects, the texts and the bar.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
