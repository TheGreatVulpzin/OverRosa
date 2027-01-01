# Demo Teams

Two new teams for the World mode and a new name for a company. The mod has two pictures. `python -P make_files.py` makes them again.

## Try it

1. Copy the folder to `overrosa/mods/demo.teams` of a server or of the client.
2. Write `demo.teams` in `overrosa/mods/active.txt`.
3. Start a World and walk ahead to the taxi stand. You join Yellow Cabs.

## The keys

| Key | What it does here |
| --- | --- |
| `title`, `color` | The name and the color that the players see. The color is red, green and blue, from 0 to 1. |
| `short_title` | The name in the phone list. |
| `icon` | The picture in the circle of the base on the map. The file is in `texture`. |
| `base=station` | The base is a location. This one puts a new building on the map. |
| `base=taxi_stand` | A location with no building works too. |
| `join_rule` | `open` takes everybody. With `manager` the first player joins, and then the manager must be there. `closed` takes nobody. |
| `shares=false` | The team has an account and no shares. |
| `phone_number=1912` | The first phone of the team. The second one is 1913. |
| `vehicle_spawn=taxi_lane` | The vehicles of the team appear at this spawn point. |
| `max_players=8` | The team is full with eight players. A visitor then reads `Yellow Cabs full: 8/8`. |
| `join_message` | The text for a new member. `{team}` and `{player}` are marks for the names. `none` shows no text. |
| `patch=overrosa:oxs` | A company of the game is a team too, so a patch changes it. |

A server has room for 256 teams. The Round mode plays with the first three companies only.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
