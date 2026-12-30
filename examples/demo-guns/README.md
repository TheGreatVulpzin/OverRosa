# Demo guns

An example mod for OverRosa with two guns: a nail gun and a toy blaster. Each gun has its own model, picture, bullet, magazine and sounds. Copy this folder to start a mod of your own.

## The files

| File | What it is |
| --- | --- |
| `mod.ini` | The id, the name and the version of the mod. `format=2` is the format of the files. `required=true`: a mod with items changes the game, so each player needs it. |
| `content/demo_guns.ini` | The guns, the bullets, the magazines and the effects. The key `type` says what a section is. |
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
| `gun.bullet` | The bullet of the gun. This key makes the item a gun. |
| `gun.bullet_speed` | The speed of the bullet: `96m/s`. |
| `gun.fire_delay` | The time between two shots. `18` is 18 ticks, and `300ms` is the same time. 60 ticks are one second. |
| `gun.spread` | How far a shot can go from the line. `0.05` is 5 cm after one meter. |
| `hold_type` | `rifle` for two hands or `pistol` for one hand. |
| `mass`, `drag`, `caliber`, `length` | In a section with `type=bullet`: the bullet. Give all four. |
| `fits_in` | The guns that a magazine goes in. |
| `price`, `shop` | The price, and the shops that sell the item. `shop=overrosa:guns` is each gun store. Only the server reads them. |

## The three parts: point, event and effect

A gun does not know about flashes or casings. It has places, and it says which effect plays when something happens. An effect is a section of its own, and any gun can use it.

```
[nail_gun]
type=item
point.muzzle=0, 0.06, -0.145
fire_effect=nail_shot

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
| `point.muzzle` | The middle of the hole of the barrel. The effect of `fire_effect` starts here. |
| `mount.magazine` | The center of the magazine in the gun. With no such mount it is `0, -0.0625, 0`. |
| `point.eject` | The place where `overrosa:casing` flies out. |

**Events.** `<event>_effect=<effect>`. The game plays these events of a gun: `fire`, `load`, `unload`, `hit_wall`, `hit_body` and `hit_metal`.

- With no line, the gun has the look and the sound of the game.
- `none` shows nothing.
- A line replaces all that the game does for the event. So a `fire_effect` with only a sound has no flash and no casing.

**Effects.** One effect can do more than one of these:

| Keys | What it does |
| --- | --- |
| `sound`, `sound_volume`, `sound_pitch` | Plays a file of `sound/`. A range such as `sound_pitch=0.95..1.05` gives each shot another pitch. |
| `texture`, `size`, `color`, `alpha`, `glow`, `follow` | With no `model`: a flat picture that looks at the camera. With `glow=true` (the default) black shows nothing. A list such as `size=0.1 > 0.5` changes the value over the life. |
| `model`, `texture`, `land_effect` | A piece that flies, bounces and stays on the ground. `land_effect` names the effect of the hit on the ground, so a casing has its own sound. |
| `count`, `velocity`, `spread`, `gravity`, `lifetime`, `attach_point`, `end_effect` | For pictures and pieces: how many, their speed, their life, the point where they start, and the effect that comes at the end. |
| `sub_effects` | Other effects that start at the same time: `sub_effects=smoke, overrosa:casing`. |

A speed takes a unit, such as `1.8m/s` or `6km/h`. A speed with no unit is in meters a tick. A time takes a unit, such as `2s` or `350ms`. A time with no unit is in ticks.

**Effects of the game.** The prefix `overrosa:` names an effect of the original game: `overrosa:flash`, `overrosa:casing`, `overrosa:shot_rifle`, `overrosa:shot_smg`, `overrosa:shot_magnum`, `overrosa:magazine`, `overrosa:casing_land`, `overrosa:hit_wall`, `overrosa:hit_body` and `overrosa:hit_metal`. Three more play all of a shot (the flash, the casing and the sound): `overrosa:fire_rifle`, `overrosa:fire_smg` and `overrosa:fire_magnum`. A gun with its own casing of pink plastic:

```
[pink_shot]
type=effect
sound=pop
sub_effects=overrosa:flash, pink_casing

[pink_casing]
type=effect
model=pink_casing
texture=pink
attach_point=eject
velocity=1.8m/s, 1.8m/s, 0
spread=0.6m/s
land_effect=pink_tick
```

An effect of another mod has the id of that mod as its prefix. An effect never changes the game: it has no damage and no push.

## The space of a model

- x is right, y is up, and the barrel points to -z. One unit is one meter.
- A model of a magazine has its center in its middle, so a hand holds it well. The key `mount.magazine` of the gun puts it in the gun. `make_files.py` prints those numbers.
