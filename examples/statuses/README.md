# Demo Statuses

Four statuses (a poison, an adrenaline, a tired player and a mark) and the syringes that give them. `make_files.py` makes the models and the pictures.

## Try it

1. Build the mod with `tools/pack_mod.py` (`docs/pack.md`), because the models are `.obj` files.
2. Copy the result to `overrosa/mods/demo.statuses` of a server or of the client.
3. Write `demo.statuses` in `overrosa/mods/active.txt`.
4. Buy a syringe in the gun store and use it.
5. Look at the bottom left of the screen. The picture of the status is there.
6. Press `J` to see the names and the times.

The Poison Syringe works on the player that you look at. The key that loads a magazine uses it on yourself. The Antidote takes the poison and the mark away.

## The keys

| Key | What it does here |
| --- | --- |
| `duration=20s` | The poison stays for 20 seconds. The mark has no such key, so only the antidote takes it away. |
| `stacking=extend`, `max_duration=1min` | A second dose of the poison adds 20 seconds, up to one minute. |
| `walk_scale=0.7` | A poisoned player walks and runs slower. |
| `run_scale=1.5`, `jump_scale=1.4` | The adrenaline makes a run faster and a jump higher. |
| `damage_scale=0.8` | A player with adrenaline receives less damage. |
| `damage_scale.head=2` | A hit on the head of a marked player does twice the damage. |
| `tick_delay=2s`, `tick_action=poison_damage` | The poison takes 2 health each two seconds. |
| `end_action=get_tired` | The end of the adrenaline makes the player tired. |
| `screen_color=0.2, 0.6, 0.1, 0.12` | A weak green over the screen: red, green, blue, alpha. |
| `keep_on_death=true` | The mark stays after a death. |
| `action=add_status`, `status=poison` | The syringe gives the status. |
| `duration=7s` in an action | This time counts, and not the time of the status. |
| `action=remove_status` | The antidote takes a status away. |
| `condition=!status.tired` | The action works only for a player that is not tired. |

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
