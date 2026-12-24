# Demo guns

An example mod for OverRosa with two guns: a nail gun and a toy blaster. Each gun has its own model, picture, bullet, magazine and sounds. Copy this folder to start a mod of your own.

## The files

| File | What it is |
| --- | --- |
| `mod.ini` | The id, the name and the version of the mod. `required=1`: a mod with items changes the game, so each player needs it. |
| `content/demo_guns.ini` | The guns, the magazines and the effects. The key `type` says what a section is. |
| `model/*.obj` | The models. The pack tool turns them into `.csm` files. |
| `texture/*.png` | One picture for each gun. Its magazine uses the same picture. `nail_flash.png` is the muzzle flash of the nail gun. |
| `sound/*.wav` | The shot and the reload of each gun: mono, 16 bit. |
| `source/`, `make_files.py` | The original model of the nail gun, and the script that makes the models and the pictures. The game does not need them. |
| `CREDITS.txt` | The authors and the licenses. |

## Build it and use it

1. Build the mod:

   ```
   python -I tools/pack_mod.py examples/demo-guns <game folder>/overrosa/mods
   ```

2. Start a game server that has the mod in `overrosa/mods`.
3. Join the server and accept the mod.
4. Go to a gun store. The four new items are at the end of the list.

## The keys to change first

| Key | What it does |
| --- | --- |
| `fire_delay` | Ticks between two shots. 60 ticks are one second. |
| `bullet_speed` | Units a tick. 1.6 is 96 meters a second. |
| `bullet_mass`, `bullet_drag`, `bullet_caliber`, `bullet_length` | The bullet of the gun. Give all four or none. |
| `fits_in` | The gun that a magazine goes in. |
| `price`, `shop` | The price, and `shop=1` to sell the item in the gun stores. Only the server reads them. |

## The three parts: point, event and effect

A gun does not know about flashes or casings. It has places, and it says which effect plays when something happens. An effect is a section of its own, and any gun can use it.

```
[nail_gun]
type=item
point.muzzle=0, 0.06, -0.145
on_fire=nail_shot

[nail_shot]
type=effect
sound=nail_gun
texture=nail_flash
size=0.23
```

**Points.** `point.<name>=right, up, back`, in meters from the center. You can use any name. The game uses these:

| Point | What it is |
| --- | --- |
| `point.grip` | The place of the hand. |
| `point.muzzle` | The middle of the hole of the barrel. The effect of `on_fire` starts here. |
| `point.magazine` | The center of the magazine in the gun. With no such point it is `0, -0.0625, 0`. |
| `point.eject` | The place where `base:casing` flies out. |

**Events.** `on_<event>=<effect>`. The game plays these for a gun: `on_fire`, `on_load`, `on_unload`, `on_hit_wall`, `on_hit_body` and `on_hit_metal`.

- With no line, the gun has the look and the sound of the game.
- `none` shows nothing.
- A line replaces all that the game does for the event. So an `on_fire` with only a sound has no flash and no casing.

**Effects.** One effect can do more than one of these:

| Keys | What it does |
| --- | --- |
| `sound`, `volume`, `pitch`, `pitch_spread` | Plays a file of `sound/`. `pitch_spread` adds a random part, so two shots do not sound the same. |
| `texture`, `size`, `end_size`, `color`, `fade`, `glow`, `follow` | With no `model`: a flat picture that looks at the camera. With `glow=1` (the default) black shows nothing. |
| `model`, `texture`, `on_land` | A piece that flies, bounces and stays on the ground. `on_land` names the effect of the hit on the ground, so a casing has its own sound. |
| `count`, `velocity`, `spread`, `gravity`, `life`, `at`, `on_end` | For pictures and pieces: how many, their speed in meters a tick, their life in ticks, the point where they start, and the effect that comes at the end. |
| `with` | Other effects that start at the same time: `with=smoke, base:casing`. |

**Effects of the game.** The prefix `base:` names an effect of the original game: `base:flash`, `base:casing`, `base:shot_rifle`, `base:shot_smg`, `base:shot_magnum`, `base:magazine`, `base:casing_land`, `base:hit_wall`, `base:hit_body` and `base:hit_metal`. A gun with its own casing of pink plastic:

```
[pink_shot]
type=effect
sound=pop
with=base:flash, pink_casing

[pink_casing]
type=effect
model=pink_casing
texture=pink
at=eject
velocity=0.03, 0.03, 0
spread=0.01
on_land=pink_tick
```

An effect of another mod has the id of that mod as its prefix. An effect never changes the game: it has no damage and no push.

## The space of a model

- x is right, y is up, and the barrel points to -z. One unit is one meter.
- A model of a magazine has its center in its middle, so a hand holds it well. The point `point.magazine` of the gun puts it in the gun. `make_files.py` prints those numbers.
