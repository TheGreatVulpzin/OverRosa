# Demo Explosions

Two explosions in two styles. The library of OverRosa has a third one, `overrosa.lib:explosion`, with the low poly look of Sub Rosa ([README of the library](../../library/overrosa.lib/README.md)). This mod shows that a mod can choose another look. The mod has no script.

| Effect | Style |
| --- | --- |
| `demo.explosions:cartoon` | A star, round clouds with a dark line and three steps of light |
| `demo.explosions:realistic` | Pictures with many frames, soft edges, smoke with the light of the world and of the fire, sparks with a tail |

The mod has three barrels too: `barrel`, `cartoon_barrel` and `realistic_barrel`. Shoot one, and it explodes. It throws people, cars and items in the air.

`content/types.ini` has a barrel for each type of explosion of the library, such as `fuel_barrel` and `nuclear_barrel`, and some in other sizes. `slow_barrel` shows how a mod changes a type: slow motion, no damage, and a body that is limp for five seconds.

## Use one in your mod

An effect is a name. Write `requires=overrosa.lib 1.1` in your `mod.ini`, and put the name where your mod has an effect:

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

An effect is only look and sound. The action `blast` hurts and pushes. `push` goes away from the place, and `push_up` goes straight up.

To change the explosion of the library, take it as a parent. This one is two times as large:

```
[big_explosion]
type=effect
parent=overrosa.lib:explosion
scale=2
```

## How an explosion is made

An explosion is a list of layers. `sub_effects` starts them, and `delay` lets them start a few ticks apart.

| Layer | Keys |
| --- | --- |
| Flash | One large part with a life of 4 or 5 ticks |
| Light | `light`, `light_color`, `light_range`. It has no picture. Put it in the middle of the fire, and let it end with the fire |
| Ring | `model=overrosa.lib:ring`, `facing=up`, a `size` that grows and an `alpha` that goes to 0 |
| Fire | `shape=sphere`, `speed` away from the middle, a high `drag`, and a `color` from white over orange to dark. Two or three bursts, one after the other and not at the same place, look better than one |
| Jets | A few parts with `gravity` and a `trail_effect`. They break the round outline |
| Smoke | A later `delay`, a `velocity` that goes up, a `size` that grows and stops, and an `alpha` that ends at 0. Give all balls the same `lifetime`, and the cloud goes away as one mass. `cast_shadow=true` puts it in the scene |
| Dust | `shape=disc` and a high `speed`, so it runs along the ground |
| Pieces | A `model` with `gravity`. It bounces on the ground |
| Mushroom | `shape=sphere`, `velocity` up, and `vortex`. The parts roll around a ring, as the cap of a mushroom cloud. `speed` lets the ring grow |
| Mark | `facing=surface` and a long `lifetime`. A light large stain, streaks, and a small dark stain in the middle |

## In the air and on the ground

Give each layer of the ground `condition=height<3m`. Then the same effect is right in the air too. The height counts in the size of the effect: with `scale=2` the layer shows up to 6 m.

`time_scale` changes the speed of the whole effect. A large explosion looks heavy when it is slow: with `scale=4` a `time_scale` of 0.5 is good.

## The style

| Style | Keys |
| --- | --- |
| Low poly | `model` with two or three uneven shapes, `shading=cartoon` for fire, `shading=smooth` for smoke. One round shape for all parts looks like a copy |
| Cartoon | `shading=cartoon`, `outline`, `outline_color`, a `size` that grows fast |
| Realistic | `texture` with `frames`, `frame_blend=true`, `soft_edge`, `glow=false`, `shading=smooth` for smoke |

## The forms of a value

- `lifetime=0.5s..1.4s` is a range. Each part gets a value between the two.
- `size=0.4m > 2m > 0` changes over the life of a part. It can have up to 8 values, and the time between two values is always the same. A fire has most of its size after one quarter of its growth: `0.4m > 2m > 2.3m > 2.4m`.
- `size=0 > 1m..2m > 0` uses both.
- `color=#FFF6D0 > #FF7A1E` has two colors over the life.

## Try it

1. Build the mod:

   ```
   python -I tools/pack_mod.py examples/explosions <game folder>/overrosa/mods --smooth
   ```

   `--smooth` gives the round model a round light. The tool puts `overrosa.lib` in the folder too, because this mod needs it.

2. Write `demo.explosions` in `overrosa/mods/active.txt`. The library loads by itself.
3. Use the effects in a mod of your own, or run the scene `tools/smoke/explosions.txt`.

`make_files.py` makes the pictures and the round model from numbers. All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
