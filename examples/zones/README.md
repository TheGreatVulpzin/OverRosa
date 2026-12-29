# Demo Zones

A market on the street with its own rules, a shop with a parking place, a car that comes back, and a bar with no guns. The mod adds nothing to the map file. It has no model, so it needs no build.

## Try it

1. Copy the folder to `overrosa/mods/demo.zones` of a server or of the client.
2. Write `demo.zones` in `overrosa/mods/active.txt`.
3. Start the Demo and walk ahead on the street. A text says that you are in the market.
4. Fire a gun in the market and outside of it.
5. Open the menu of the shop (`Tab`) and buy a Town Car. It appears at the parking place.

## The keys

| Key | What it does here |
| --- | --- |
| `position=640, 1068` | Two numbers are x and z on the ground. With three numbers the one in the middle is the height of the floor. |
| `size=14, 0, 16` | The box of the zone: width, height, depth. A height of 0 has no limit. Use `radius` for a round zone. |
| `allow_weapons=no` | Nobody fires a gun in the zone. |
| `status=safe` | A player has this status while the player is inside. |
| `enter_action`, `leave_action` | An action for a player that comes in or goes out. |
| `location=$shop_place` | The place of the shop is an option of the mod. |
| `delivery_spawn=parking` | A vehicle or a prop of the shop appears at this spawn point. |
| `respawn_time=1min`, `max_count=3` | A new car comes one minute after somebody took the last one, up to three cars. |
| `location=overrosa:conveniencestore1` | One bandage in each convenience store of the map. |
| `patch=overrosa:bar` | The bar is a zone of the game, so a patch changes its rules. |
| `action=teleport`, `destination` | The ticket takes the player to a bar. |

## Let the owner choose the place

A server can have another map, or two mods that want the same building. So this mod has an option for the place of its shop (`mod.ini`). The owner writes this in `overrosa/mod_options.ini`:

```ini
[demo.zones]
shop_place=overrosa:conveniencestore1
```

This is only a recommendation. A mod with a fixed place is fine too.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
