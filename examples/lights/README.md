# Demo Lights

Things that change with a state: a patrol car with a siren, a flashlight, a lamp that breaks and a campfire.

## Try it

1. Build this mod and `library/overrosa.lib` with `tools/pack_mod.py` (`docs/pack.md`).
2. Copy the results to `overrosa/mods/demo.lights` and `overrosa/mods/overrosa.lib` of a server or of the client.
3. Write `demo.lights` in `overrosa/mods/active.txt`.
4. Buy a Patrol Car in the car shop and drive it. H turns the siren on and off, and G flashes the high beams. Press the brake to see the brake light.
5. Buy a Flashlight in the gun shop. The use key turns it on and off. It also goes on an M-16.

The lamp and the campfire have no shop. A placement (`type=placement`) puts one on the map.

## A state

```ini
[patrol]
type=vehicle
state.siren=off
engine_stop_action=siren_off
loop.siren=siren
light.red.condition=state.siren

[siren_off]
type=action
action=set_state
state=siren
value=off
```

`state.siren=off` makes the state and says how it starts. The action changes it, and all players see the change. Each light, part and sound reads it.

The game has states too: `state.engine`, `state.occupied`, `state.brake` and `state.broken` for a vehicle, `state.held` for an item, and `state.open` and `state.locked`.

## A key of the player

```ini
[siren_key]
type=input
title=Toggle Siren
key=H
condition=driver
press_action=siren_toggle
```

The key works only for the driver. The player can change it in Options, `Keybindings`, the tab `Mods`. A key that the player holds has a `press_action` and a `release_action`, as in `[high_beams_key]`.

A text can show the key that the player has now: `message=Press {input.siren_key} for the siren`.

## The keys of the records

| Key | What it does here |
| --- | --- |
| `part.bar.model=light_bar` | A second model on the car. |
| `part.beacon.condition=state.siren`, `part.beacon.spin=2` | The beacon shows only with the siren, and turns two times in a second. |
| `light.red.pattern=1, 0, 0, 0`, `light.red.pattern_step=150ms` | The light is on for one step of four. |
| `light.red.flare_size=1.2m` | The glow of the lamp itself. A player sees it by day too. |
| `light.beam.cone_angle=40` | The flashlight has a beam. With no key a light goes to all sides. |
| `loop.siren=siren` | The sound goes on while the state is on. |
| `loop.broken=engine_smoke`, `loop.always=fire` | An effect goes on in the same way. |
| `rate_by_speed=0m/s:1, 20m/s:3` | A car that moves makes more smoke. |

Eight lights shine on the world in one picture. The strong and near ones win. A light goes through a wall.

More than three flashes in a second can start a seizure. `overrosa_pack` gives a warning for such a pattern.

The siren comes from Freesound. `CREDITS.txt` has the author and the license. The models are placeholders that `make_files.py` draws.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
