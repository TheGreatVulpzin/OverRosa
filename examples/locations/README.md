# Demo Locations

A market on the street with its own rules, a shop with a parking place, a car that comes back, a bar with no guns, and a new building. The mod changes nothing in the map file. It has no model, so it needs no build.

## Try it

1. Copy the folder to `overrosa/mods/demo.locations` of a server or of the client.
2. Write `demo.locations` in `overrosa/mods/active.txt`.
3. Start the Demo and walk ahead on the street. A text says that you are in the market.
4. Fire a gun in the market and outside of it.
5. Open the menu of the shop (`Tab`) and buy a Town Car. It appears at the parking place.

## The keys

| Key | What it does here |
| --- | --- |
| `position=640, 1068` | Two numbers are x and z on the ground. With three numbers the one in the middle is the height of the floor. |
| `size=14, 0, 16` | The box of the location: width, height, depth. A height of 0 has no limit. Use `radius` for a round location. |
| `allow_weapons=false` | Nobody fires a gun in the location. |
| `status=safe` | A player has this status while the player is inside. |
| `enter_action`, `leave_action` | An action for a player that comes in or goes out. |
| `location=$shop_place` | The place of the shop is an option of the mod. |
| `delivery_spawn=parking` | A vehicle or a prop of the shop appears at this spawn point. |
| `respawn_time=1min`, `max_count=3` | A new car comes one minute after somebody took the last one, up to three cars. |
| `location=overrosa:conveniencestore1` | One bandage in each convenience store of the map. |
| `patch=overrosa:bar` | The bar is a location of the game, so a patch changes its rules. |
| `action=teleport`, `destination` | The ticket takes the player to a bar. |

## Let the owner choose the place

A server can have another map, or two mods that want the same building. So this mod has an option for the place of its shop (`mod.ini`). The owner writes this in `overrosa/mod_options.ini`:

```ini
[demo.locations]
shop_place=overrosa:conveniencestore1
```

This is only a recommendation. A mod with a fixed place is fine too.

## Change the buildings

`content/buildings.ini` has the three cases:

| Keys | What it does here |
| --- | --- |
| `position=556, 1088`, `heading=90`, `building=overrosa:apartment1` | A new building, with its middle at this place. It is 96 x 48 m, and with no turn it stands on a street and does not enter. |
| `location=overrosa:office2@164,260`, `building=overrosa:skyscraper1` | A tall building takes the place of an office. |
| `location=overrosa:bar1@152,282`, `building=none` | The bar goes away. |

The last two change what the map has, so they wait for an option of the owner:

```ini
[demo.locations]
replace_buildings=true
```

Your own building is a file in `data/building` of the mod. Write its name with no `overrosa:`. The map changes when a round starts.

Run `overrosa_map <game folder>` for the names of the buildings. Add the folder of a map mod after it for a map of its own.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
