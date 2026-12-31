# OverRosa Library

This mod has parts that other mods use. It comes with the server, the client and the SDK of OverRosa. It does nothing alone: it loads only when another mod needs it.

## Use it in your mod

1. Write the need in your `mod.ini`:

   ```
   requires=overrosa.lib 1.1
   ```

2. Write a name of the library where your mod has a name:

   ```
   [barrel]
   type=prop
   destroy_action=overrosa.lib:fuel_blast
   ```

`tools/pack_mod.py` puts the library in your mods folder when it is not there.

To change a part, take it as a parent in your mod. Write only the keys that are different:

```
[my_blast]
type=action
parent=overrosa.lib:fuel_blast
effect=my_explosion
damage=0
push *= 2
ragdoll_time=4s

[my_explosion]
type=effect
parent=overrosa.lib:fuel_explosion
scale=2
time_scale=0.7
```

An explosion in the air needs nothing more. The layers of the ground stay away when the place is more than 3 m up. A bullet with `lifetime=1.5s` and `expire_action=overrosa.lib:charge_blast` explodes in the air.

## The types of explosions

Each type has a blast (`type=action`, the force and the look) and an effect (`type=effect`, only the look).

| Blast | Effect | What it looks like | Sizes |
| --- | --- | --- | --- |
| `explosion_blast` | `explosion` | The usual explosion of a game | |
| `gunpowder_blast` | `gunpowder_explosion` | A short flash, and much pale smoke that stays low | `tiny_`, `small_`, `large_` |
| `fuel_blast` | `fuel_explosion` | A slow ball of orange fire that rises and rolls, black smoke, flames on the ground | `small_`, `large_` |
| `gas_blast` | `gas_explosion` | Fast and bright, with almost no smoke | `small_`, `large_` |
| `charge_blast` | `charge_explosion` | One bright moment, gray dust in jets, and many pieces | `small_`, `large_` |
| `pressure_blast` | `pressure_explosion` | White steam and metal, with no fire | `small_`, `large_` |
| `electric_blast` | `electric_explosion` | Blue light that shakes, sparks and thin smoke | `small_` |
| `dust_blast` | `dust_explosion` | A small burst, and then the cloud of dust burns in waves | `large_` |
| `buried_blast` | `buried_explosion` | The earth goes up as a cone and falls down | `small_`, `large_` |
| `fire_blast` | `fire_burst` | No force, and flames that stay on the ground | |
| `flash_blast` | `flash_burst` | Only strong light and a little smoke | |
| `massive_blast` | `massive_explosion` | 10 000 tons of TNT: a ring of dust, a white cloud, and a dark mushroom | |
| `nuclear_blast` | `nuclear_explosion` | A white ball that rises, rolls and gets cold from the top, with a stem of dust. It is 1000 m high | `tiny_` (40 m), `small_` (400 m), `large_` (2400 m), `airburst_` (1000 m) |
| `underwater_blast` | `underwater_explosion` | A dome of water, a white cloud, a column that falls, and a ring of mist | |

A size goes in front of the name: `small_charge_blast` is a hand grenade, and `large_fuel_blast` is a tank truck.

The end `_lq` (low quality) gives the same explosion with flat squares in place of models: `fuel_blast_lq`, `large_fuel_explosion_lq`. All the blasts and effects of the table have one, with the same force, colors and times.

The nuclear sizes have shapes of their own, as in the films of real tests:

- `nuclear_explosion` and `tiny_nuclear_explosion` burst near the ground. The stem is thick.
- `small_nuclear_explosion` bursts low in the air. It has a neck with a skirt of fire under the cap.
- `airburst_nuclear_explosion` bursts high in the air. The stem starts late, alone on the ground, and then reaches the cap.
- `large_nuclear_explosion` has rings of white cloud around the stem.

A mod can mix the layers in `sub_effects`. For example, `nuclear_neck` gives any of them the skirt.

- A blast also breaks windows, at about two times its `radius`. To change it, write `glass_range` in your mod. `glass_range=0` breaks none.
- Each explosion shakes the view in its own way. To change it, write `shake`, `shake_duration` and `shake_frequency`.
- The blast and the shake go out at the speed of sound, 343 m in a second. To change it, write `wave_speed` in the blast and `shake_wave_speed` in the effect. With 0 they are everywhere at once.
- The flames of `fuel_explosion` and `fire_burst` are only the look. They do not hurt after the first moment.
- The underwater one is for the surface of water. The game has no water yet.

## The layers and the models

An effect starts all its layers. Each layer is an effect too, so a mod can use one of them alone. These are the layers of `explosion`. The other types are in `content/types.ini` and `content/giants.ini`.

| Effect | What it is |
| --- | --- |
| `explosion` | The whole explosion, with a shake of the view |
| `explosion_flash`, `explosion_spikes` | The first moment |
| `explosion_light` | The light on the things around |
| `explosion_fire`, `explosion_burst` | The fire. The second burst is on one side |
| `explosion_jets`, `explosion_trail` | Hot pieces that fly in an arc, and the smoke behind them |
| `explosion_smoke`, `explosion_column` | The cloud, and the smoke that comes out of the ground |
| `explosion_dust`, `explosion_debris` | Dust along the ground, and pieces that fly |
| `explosion_mark`, `explosion_streaks`, `explosion_scorch` | The burn mark |

A layer with a model also has a version with the end `_lq`, such as `explosion_smoke_lq`. Do not change `content/lq.ini` by hand: `make_lq.py` writes it.

| Picture | What it is |
| --- | --- |
| `square` | A white square |
| `square_disc`, `square_stain` | A round shape and a stain with steps at the edge |
| `square_bolt` | A flash of electricity with steps |

| Model | Shape |
| --- | --- |
| `ball` | A round shape with 20 faces |
| `chunk`, `chunk_2`, `chunk_3` | Uneven pieces for fire |
| `puff`, `puff_2`, `puff_3` | Uneven round shapes for smoke |
| `spike` | A thin point, long on the axis z |
| `bolt`, `bolt_2` | A flash of electricity, long on the axis z |
| `sphere`, `oval` | A round shape with 320 faces, for a ball of light. The `oval` is less high |
| `shard` | A thin piece of metal or glass |
| `slab` | A flat piece for dust |
| `ring` | A flat ring |
| `splat`, `streaks` | Flat shapes for a mark on the ground |

## The sounds

Each explosion has a sharp sound for a player near it and a deep one for a player far away. A far player hears them later, as in the world: the sound goes 343 m in a second. `CREDITS.txt` says who made the files.

| Name | Where it plays |
| --- | --- |
| `explosion_sound` | The usual explosions. The near one takes one of 4 files by chance, and the far one takes one of 2 |
| `small_explosion_sound` | The sizes `tiny_` and `small_`, `electric_explosion` and `flash_burst` |
| `large_explosion_sound` | The size `large_` and `underwater_explosion` |
| `nuclear_sound`, `tiny_nuclear_sound` | The nuclear explosions and `massive_explosion` |

Each of these is an effect with two sounds, such as `explosion_near_sound` and `explosion_far_sound`. To give an explosion another sound, change its list:

```
[my_explosion]
type=effect
parent=overrosa.lib:fuel_explosion
sub_effects-=overrosa.lib:explosion_sound
sub_effects+=my_sound
```

## Rules for a change

- Only a part that more than one mod uses goes in.
- A name that was in a release never goes away, and it keeps its meaning.
- The library uses only keys that every mod has.
- A new part needs a new `version` in `mod.ini`, so a mod can ask for it: `requires=overrosa.lib 1.2`.

`make_files.py` makes the models from numbers. `make_lq.py` makes `content/lq.ini` and the pictures. Run it after a change of a layer or a blast.
