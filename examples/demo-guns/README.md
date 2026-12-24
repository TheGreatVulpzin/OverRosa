# Demo guns

An example mod for OverRosa with two guns: a nail gun and a toy blaster. Each gun has its own model, picture, bullet, magazine and sounds. Copy this folder to start a mod of your own.

## The files

| File | What it is |
| --- | --- |
| `mod.ini` | The id, the name and the version of the mod. `required=1`: a mod with items changes the game, so each player needs it. |
| `items/demo_guns.ini` | The data of the two guns and the two magazines. |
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
| `grip` | The place of the hand on the gun, from its center: right, up, back. |
| `muzzle` | The place of the muzzle flash. |
| `fits_in` | The gun that a magazine goes in. |
| `mount` | The place of the magazine in its gun, in meters from the center of the gun: right, up, back. With no key it is `0, -0.0625, 0`. |
| `flash` | The muzzle flash: `none`, or the name of a picture of the mod on a black background. With no key the gun has the flash of the game. |
| `sound_fire`, `sound_reload` | Names of files in `sound/`, with no `.wav`. |
| `price`, `shop` | The price, and `shop=1` to sell the item in the gun stores. Only the server reads them. |

## The space of a model

- x is right, y is up, and the barrel points to -z. One unit is one meter.
- A model of a magazine has its center in its middle, so a hand holds it well. The key `mount` puts it in the gun. `make_files.py` prints the numbers of `mount`.
