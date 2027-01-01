# Demo Sky

The sky of a real day at a real place: the desert of Nevada on 4 July 1985.

## Try it

1. Build this mod with `tools/pack_mod.py` (`docs/pack.md`).
2. Copy the result to `overrosa/mods/demo.sky` of a server or of the client.
3. Write `demo.sky` in `overrosa/mods/active.txt`.
4. Start the World mode and wait for the evening. The sun goes down after 19:00, not at 18:00.

## The keys

| Key | What it does here |
| --- | --- |
| `date=1985-07-04` | The way of the sun in July, and the moon and the planets of that day. `today` is the day of the computer |
| `latitude=37`, `longitude=-116` | Nevada. The north star is 37 degrees over the horizon |
| `night_brightness=2` | The night has two times its usual light |
| `light_pollution=auto` | The lamps of the map hide stars. `0` shows all the stars over any city |

More keys: `moon_phase`, `moon_brightness`, `star_brightness` and `north_offset`. `docs/mod-keys.md` has all of them (`type=sky`).

## Other nights

A full moon each night:

```ini
[full_moon]
type=sky
moon_phase=0.5
```

A winter in the north, with short days and a low sun:

```ini
[cold_city]
type=sky
date=1985-12-21
latitude=60
```

A black night, where only the lamps give light:

```ini
[black_night]
type=sky
night_brightness=0
moon_brightness=0
star_brightness=0
```
