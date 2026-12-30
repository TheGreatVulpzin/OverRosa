# Demo Explosions

Two explosions in two styles. The game has its own explosion, `overrosa:explosion`, with the low poly look of Sub Rosa. This mod shows that a mod can choose another look. The mod has no script.

| Effect | Style |
| --- | --- |
| `demo.explosions:cartoon` | A star, round clouds with a dark line and three steps of light |
| `demo.explosions:realistic` | Pictures with many frames, soft edges, smoke with the light of the world, sparks with a tail |

## Use one in your mod

An effect is a name. Put it where your mod has an effect:

```
[blast]
type=action
action=blast
radius=7m
damage=90
effect=overrosa:explosion
```

To change the explosion of the game, take it as a parent. This one is two times as large:

```
[big_explosion]
type=effect
parent=overrosa:explosion
scale=2
```

## How an explosion is made

An explosion is a list of layers. `sub_effects` starts them, and `delay` lets them start a few ticks apart.

| Layer | Keys |
| --- | --- |
| Flash | One large part with a life of 4 or 5 ticks |
| Ring | `model=overrosa:ring`, `facing=up`, a `size` that grows and an `alpha` that goes to 0 |
| Fire | `shape=sphere`, `speed` away from the middle, a high `drag`, and a `color` from white over orange to dark |
| Smoke | A later `delay`, a `velocity` that goes up, `turbulence`, and a `size` that ends at 0 |
| Pieces | A `model` with `gravity`. It bounces on the ground |
| Mark | `facing=surface` and a long `lifetime` |

## The style

| Style | Keys |
| --- | --- |
| Low poly | `model=overrosa:ball`, `shading=none` for fire, `shading=smooth` for smoke |
| Cartoon | `shading=cartoon`, `outline`, `outline_color`, a `size` that grows fast and ends at 0 |
| Realistic | `texture` with `frames`, `frame_blend=yes`, `soft_edge`, `glow=no`, `shading=smooth` for smoke |

## The forms of a value

- `lifetime=0.5s..1.4s` is a range. Each part gets a value between the two.
- `size=0.4m > 2m > 0` changes over the life of a part. It can have up to 8 values.
- `size=0 > 1m..2m > 0` uses both.
- `color=#FFF6D0 > #FF7A1E` has two colors over the life.

## Try it

1. Build the mod:

   ```
   python -I tools/pack_mod.py examples/explosions <game folder>/overrosa/mods --smooth
   ```

   `--smooth` gives the round model a round light.

2. Write `demo.explosions` in `overrosa/mods/active.txt`.
3. Use the effects in a mod of your own, or run the scene `tools/smoke/explosions.txt`.

`make_files.py` makes the pictures and the round model from numbers. All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
