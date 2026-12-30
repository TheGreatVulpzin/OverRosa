# OverRosa Library

This mod has parts that other mods use. It comes with the server, the client and the SDK of OverRosa. It does nothing alone: it loads only when another mod needs it.

## Use it in your mod

1. Write the need in your `mod.ini`:

   ```
   requires=overrosa.lib 1.0
   ```

2. Write a name of the library where your mod has a name:

   ```
   [blast]
   type=action
   action=blast
   radius=9m
   damage=150
   push=13m/s
   push_up=9m/s
   effect=overrosa.lib:explosion
   ```

`tools/pack_mod.py` puts the library in your mods folder when it is not there.

To change a part, take it as a parent in your mod:

```
[big_explosion]
type=effect
parent=overrosa.lib:explosion
scale=2
```

## What it has

The effect `explosion` starts all its layers. Each layer is an effect too, so a mod can use one of them alone.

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

| Model | Shape |
| --- | --- |
| `ball` | A round shape with 20 faces |
| `chunk`, `chunk_2`, `chunk_3` | Uneven pieces for fire |
| `puff`, `puff_2`, `puff_3` | Uneven round shapes for smoke |
| `spike` | A thin point, long on the axis z |
| `slab` | A flat piece for dust |
| `ring` | A flat ring |
| `splat`, `streaks` | Flat shapes for a mark on the ground |

The explosion has no sound yet.

## Rules for a change

- Only a part that more than one mod uses goes in.
- A name that was in a release never goes away, and it keeps its meaning.
- The library uses only keys that every mod has.
- A new part needs a new `version` in `mod.ini`, so a mod can ask for it: `requires=overrosa.lib 1.1`.

`make_files.py` makes the models from numbers.
