# Demo Town

A small town with its own streets, buildings and blocks. It takes the place of the city of the game, and it has lamps in the streets and in the rooms.

`make_town.py` writes the map. It uses no file of the game. The buildings name textures of the game, and each player has those. The dark metal of the lamp posts is a picture of this mod.

## Try it

1. Run `python -I examples/town/make_town.py`. It writes the map in `examples/town/data`.
2. Build the mod with `tools/pack_mod.py` (`docs/pack.md`).
3. Copy the result to `overrosa/mods/demo.town` of a server or of the client.
4. Write `demo.town` in `overrosa/mods/active.txt`.
5. Start the game and look at the town in the evening. The lamps go on at dusk, one after the other, and off in the morning.

## What is in it

| File | What it shows |
| --- | --- |
| `block/town_lamp_square.sbl` | The street lamp of the town, in the style of the traffic lights of the game: a model with its light in the same file. Each copy on the map has the light |
| `block/town_lamp.sbl` | A second street lamp, with a curved arm. The town does not use it |
| `block/town_canopy.sbl` | The roof of a gas station with two lights under it |
| `block/town_roofsign.sbl` | A sign with a red light |
| `block/town_stairs.sbl`, `town_bench.sbl`, `town_tank.sbl` | Blocks with no light |
| `building/town_store.sbb` | A shop. Its role makes it a gun store of the game |
| `building/town_flats.sbb`, `town_office.sbb`, `town_warehouse.sbb` | Buildings with rooms, stairs and a lamp in each room |
| `building/town_post_square.sbb`, `town_post.sbb`, `town_gas.sbb`, `town_seat.sbb` | Buildings with one block, which put that block on the map |
| `texture/town_metal.png` | A new material: a building names the picture of the mod like a texture of the game |
| `city.sbc` | The streets, the sidewalks, the places of the buildings, and a new start for the world mode |

## The light of the lamp

The text stands inside `town_lamp_square.sbl`. The place is from the middle of the block.

```ini
[bulb]
type=light
position=0, 7.1, -4
condition=night
delay=0s..20s
color=#FFB74C
range=30m
brightness=2
flare_size=1.8m
```

`condition=night` makes the lamp dark by day. `delay=0s..20s` gives each lamp its own time.

`python -I tools/map_records.py examples/town/data/block/town_lamp_square.sbl` shows the text of a file. The keys are in `docs/mod-keys.md` (Records in a map file).
