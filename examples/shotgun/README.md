# Demo Shotgun

A shotgun made only of keys. The mod has no model, no picture and no sound: `parent=overrosa:m16` gives the look, and `fire_effect=overrosa:fire_magnum` gives the flash, the casing and the sound.

## Try it

1. Copy the folder to `overrosa/mods/demo.shotgun` of a server or of the client.
2. Write `demo.shotgun` in `overrosa/mods/active.txt`.
3. Buy the shotgun and the shells in the gun store.
4. Hold the gun in the right hand and the shells in the left hand. Press the key that loads a magazine one time.

The gun loads one shell each half second until it is full. A shot stops the load. The display shows `+shells` or `+empty shells` under the name of the gun (`gun.loaded_text` and `gun.empty_text`). `gun.show_ammo=true` shows the number of rounds. The number at the left hand is the shells that are left.

## The keys

| Key | What it does here |
| --- | --- |
| `gun.fire_mode=semi` | One press gives one shot. `auto` fires until the release, and `burst` fires `gun.burst_count` shots. |
| `gun.pellets=8` | One shot has 8 bullets and uses one round. |
| `gun.spread=0.05` | A bullet can be 5 cm from the line after one meter, and 50 cm after 10 meters. |
| `gun.ammo_source=internal` | The rounds are in the gun. There is no magazine. |
| `gun.capacity`, `gun.ammo_item` | How many rounds the gun holds, and the item that fills it. |
| `gun.reload_time`, `gun.reload_count` | The time of one load, and its rounds. |
| `gun.recoil`, `gun.recoil_up` | The push on the gun, and how much it turns the muzzle up. |
| `damage_scale.head`, `stun`, `push` | What a hit of this bullet does. |

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
