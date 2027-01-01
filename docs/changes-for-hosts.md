# Changes for the hosts

This file is for the people who take the host module of OverRosa into a server (SubVulpes, or another server). For each version of the API it says what was added, what is deprecated and what the server must do. Read it before you update the pin.

## Rules

- **Add, do not change.** A new name, a new struct member at the end and a new enum value at the end are additions. `tools/api_snapshot.py` lists them and lets them pass.
- **A break needs three things.** A removed or changed name fails the check of `docs/api-snapshot.txt`. To accept a break, change the API version (`WIRE_API` in `wire.h` for the protocol), write the change here, and run `python -I tools/api_snapshot.py --update --allow-break`.
- **A packet never changes its bytes by chance.** `test_wire_golden` holds the exact bytes of every OverRosa packet. A byte that changes follows the same rule as a break.
- **A deprecated name stays for at least one version** after it is marked here.
- **The packets of a vanilla client never change.** The unit tests, `tools/ring_ignore_test.py` and the smoke scenario `rejoinvanilla` guard this.

## Where the pieces come from

- The host module and the shared rules: copy them with the update script of the server (SubVulpes: `tools/overrosa/update.ps1`). The list of files is the include closure of the host.
- The changes that OverRosa made to the game server files: `python -I tools/export_base_patches.py <folder> --check` writes them as patches (`docs/svs-followups.md`, section 0).

## Changes

### The sky of a mod (2027-01-01)

- New record type: `type=sky` (`mod_type_sky`, `SkyRecord` in `sky_records.h`). A client gets it. With more than one record the last one wins.
- A host that gives the value of the condition `night` takes the height of the sun from `sky_sun_up`, not from the hour alone. With no record the result is the same as before. The game server does it in `src/game/sky_mods.c`: `sky_reload()` with the other records, and `sky_height()`.

### The condition night, and the delay of a light (2027-01-01)

- New value `CONDITION_NIGHT` with the word `night`, and the function `condition_is_night`. A host that gives the values of the conditions needs a case for it. It is true when the sun is less than 10 degrees over the horizon.
- New member `LightRecord.delay`. Only a client uses it.

### Records in the map files, and lights of a map (2026-12-31)

- A break: the map files with chunks have new versions. The city is 1006 (it was 7), the building is 1010 (it was 11) and the block is 1002 (it was 3). The numbers 7 and 11 are formats of newer versions of Sub Rosa.
- A break: the chunks `PLCE` and `SPWN` of the city are gone, with `CityPlace`, `CitySpawn` and the functions `city_chunks_spawn*`. The new chunk `RECS` has a text with the records of the mods, in all three kinds of files (`chunk_records`, `map_file_records`).
- A break: `CONTENT_MAP_TRAILER_BYTES` (512 KB) takes the place of `CONTENT_BLOCK_TRAILER_BYTES` and `CONTENT_CITY_TRAILER_BYTES`. `CONTENT_CITY_PLACES` and `CONTENT_CITY_SPAWNS` are gone.
- New type `type=light` (`mod_type_light`, `LightRecord` in `map_records.h`). Only a client uses it.
- The host reads the text of each map file at the scan (`HostMod.maps`) and resolves it with the files of the mods. `ModSource` has `text` and `length` for a source with no file on the disk. A host that fills `ModSource` by hand sets them to zero.
- A mod whose map file has records needs API 4.
- The game server copies `src/game/map_blocks.c`. `map_places_warn` has a new argument, the value of the key. `map_places_of_city` is gone.
- The host needs `map_check.c`, `map_place.c` and the chunk readers in its build, as before.

### The keys of the mods (2026-12-31)

- New type `type=input` (`input_records.c`, `key_codes.c`, two new files that the host needs) and the new kind of name `MOD_TARGET_INPUT`.
- No new packet. A key comes in the queue of the player actions of the game, as a menu action with the menu number `MENU_INPUT` (250) and the value of `INPUT_VALUE` (`src/game/input_mods.h`).
- A game server copies `src/game/input_mods.c`, calls `input_mods_event` in `logic_playeractions`, `input_mods_tick` after the actions in `itemlogic`, and `input_mods_reload` after `actions_reload`.
- `{input.<name>}` in a text of a record gets the id of its mod at the load, and the client puts the key there.
- A plugin does not get an event for a key yet. Such an event is a choice of the server project.

### States, lights and parts of a thing (2026-12-31)

- New packet 0x7A, `WIRE_TYPE_ENTITY_STATE`, with `wire_entity_state_write` and `wire_entity_state_read`. It is a state, so the ack and the second send work as for the others. The host call is `host_set_entity_state` with `HostEntityState`.
- New keys in items, vehicles and props: `state.<name>`, `light.<name>.*` and `part.<name>.*` (`mod_states.c`, a new file that the host needs). `loop.<state>` takes an effect too, and `type=effect` has `stop_effect`, `rate_by_<input>`, `size_by_<input>` and `alpha_by_<input>`.
- `action=set_state` with `state` and `value`. The condition `state.<name>` works in all conditions of a thing.
- The game server keeps the states in `src/game/entity_states.c`: call `entity_states_reload()` before `actions_reload()`, and `entity_states_tick()` in each tick. `ActionOutput` has the new member `entity_state`, which sends the packet.
- `host_scan` warns about a state with no `state.<name>`, and about a light with more than 3 flashes in a second (`LIGHT_FLASHES_SAFE`).

### Fights, and music that follows the game (2026-12-31)

- New record type: `type=combat` (`combat_records.c`), with `sources`, `range`, `duration` and `threshold`. `ModType.last_wins` gives a warning when two mods have such a record. A client gets it.
- New values of a condition: `combat`, `spectator`, `round_time` and `hour`. They come before `CONDITION_STATUS`, so its number is another one. No packet has this number.
- The game server counts the fights in `src/game/combat.c`: `combat_hurt()` after a wound from a player, `combat_shot()` for each shot, `combat_tick()` in each tick, and `combat_reload()` with the other records.
- `type=mission` has `loop.active`, a list of sounds. A client gets this key. `EntityState` has `ENTITY_ACTIVE` at its end.
- Only a client uses the other new keys: `sync`, `bpm`, `bar_beats`, `transition` and `outro` in `type=sound`, and `round_start_effect` and `round_end_effect` in `type=ui`.
- No packet is new, and no packet changes.

### Music (2026-12-31)

- A sound of a mod can be an OGG file (Vorbis). The catalog has the new kind `HOST_KIND_OGG`, and a client that takes it says `"sound": ["wav", "ogg"]` in its request. A client that does not say it gets no OGG file.
- A WAV file can be stereo. All sounds have one limit: one hour and 16 MB (`MEDIA_SOUND_MAX_SECONDS`, `MEDIA_SOUND_MAX_FILE`). `media_check_sound` checks both kinds. The names `MEDIA_WAV_*` are gone.
- The registry finds a sound with the ending `.wav` or `.ogg`. Two files with one name are one entry, as with a PNG and a DDS file.
- `type=sound` has the key `shuffle`, and `type=ui` has `loop.main_menu`, `loop.lobby`, `loop.round` and `loop.round_end`. Only a client uses them. A server needs no change for them.

### The sounds that go on (2026-12-30)

- Items, vehicles, props, statuses and locations take `loop.<state>`, a list of sounds. Only a client plays them. The keys of a sound are new too: `fade_in`, `fade_out`, `interval`, and the inputs `rpm`, `speed` and `slip`.
- A client now gets a location with a sound, not only one with a building. `ModType.client_key` holds more than one word, and a word with a dot at its end is a family of keys. The keys `size` and `radius` of a location go to the client.
- A vehicle has the events `engine_start` and `engine_stop`, with `_effect` and `_action`. The set of the events of a type is now 64 bits wide (`EntityEvents`). A server that calls `actions_tick` needs no change.
- The lock of an item container goes to the clients in bit 1 of `Item.phone_line`, in the item update that the game already sends. No packet changes. A server that keeps its own items must set the bit and send the update when the lock changes (`item_containers.c`).

### The wave has the speed of sound (2026-12-30)

- `wave_speed` of `action=blast` is now 343 m/s with no key, so each blast takes some ticks. Before, it was everywhere at once. `wave_speed=0` gives the old way. A server that calls `actions_tick` needs no change.
- `type=effect` has the new key `shake_wave_speed`. Only a client reads it.
- The condition `height` is 0 for a place inside a hill (`height_over_level` in `collide.h`). Before, it was the most.

### Sounds, the menus, and true and false (2026-12-30)

- **Every key that was `yes` or `no` is now `true` or `false`**: in `mod.ini`, in the records, in the options of a mod and in `host.ini` (`allow_unsafe_limits=true`). The old words are an error that names the new ones. A server must change its files and its own tools at the same time as the update. `container.nesting` has the words `all`, `empty` and `none`.
- The new types `type=sound` (`sound_records.c`, `sound_catalog.c`) and `type=ui` (`ui_records.c`) are in the records file. Only a client uses them. `mod_inputs.c` reads `<key>_by_<input>`.
- `EffectCatalog` has the sounds too, in `sounds`. `effect_catalog_resolve` finds an effect or a sound, so `host_effect` plays a sound by its name. Its number in packet 0x53 starts at `SOUND_WIRE_MODS` (0x8000). The bytes of the packet do not change.
- `sub_effects` and `random_effects` take up to 16 names.
- `overrosa.lib` has sounds for its explosions, about 4 MB, and the file `CREDITS.txt`. Keep that file with the library: the licenses ask for it.

### The types of explosions, and the keys of a blast (2026-12-30)

- `action=blast` and `action=damage` have the new keys `push.vehicle` and `ragdoll_time`. `action=blast` also has `push_up.vehicle`, `falloff` and `wave_speed`. A blast needs one of `damage`, `push`, `push_up` and `ragdoll_time`.
- With no `ragdoll_time` nothing changes in the simulation of a person. A person with it is limp for that time and stays alive: `human_is_limp` in `humans.h` takes the place of the tests of `health < 1` in the code of the body. No packet changes, because the server already sends the bones.
- A blast with `wave_speed` runs for some ticks. A server that calls `actions_tick` needs no change.
- `shading` of an effect has the new value `flat`. `overrosa.lib` has a second version of each explosion with the end `_lq`, in `content/lq.ini` and `texture/`.
- `action=blast` has the new key `glass_range`, and a blast can have this key alone. The new file `src/game/blast_glass.c` breaks the glass, at most 8 panes a tick, with the usual events of the game, so a client with no OverRosa sees it too. An effect has the new keys `shake_duration` and `shake_frequency`, and `shake` goes to 4.
- A condition has the new value `height`: the distance from self to the ground, up to 1024 m.
- `type=effect` has the new keys `time_scale`, `condition` and `vortex`. Only a client reads them.
- A chain of `destroy_action` goes on after an `action=wait`, at the last place of the thing. Before, the wait ended with the thing.
- The limits are higher: `radius` goes to 1000 m, `light_range` and `shake_range` go to 4096 m, and `size`, `shape_size` and `attach_point` of an effect go to 1024 m.
- `overrosa.lib` has the version 1.1.0, with 13 types of explosions, some of them in more sizes, and a blast for each one.

### The library of OverRosa (2026-12-30)

- `mod.ini` has the new key `library=true`. Such a mod loads only when another mod names it in `requires` or `optional`. `mod_package_order` leaves it out with no message when no mod needs it, so it is not in the catalog and not in the offer. `ModPackage`, `ModManifest` and `HostChoices` have new fields for it.
- The first library is `overrosa.lib` (the folder `library/overrosa.lib`). It has the low poly explosion and its shapes. The packages of the server, of the client and of the SDK have it. A server must have the folder in its mods folder, or a mod with `requires=overrosa.lib 1.0` stays out.
- The effects `overrosa:explosion` and `overrosa:explosion_*` and the models `overrosa:ball`, `overrosa:ring`, `overrosa:splat` and `overrosa:streaks` are gone. They were in no release. Write `overrosa.lib:explosion`, `overrosa.lib:ball` and so on. The game has only the effects of the original game, and `EFFECT_GAME_COUNT` and `BASE_RECORDS_FIRST` are gone.
- `model` of `type=effect` takes a list of 1 to 8 names (`EFFECT_MODEL_MAX`). Each part takes one of them by chance. The new kind of key is `MOD_KEY_FILES`, and `EffectRecord.model` is a list that `mod_list_next` reads.

### The light and the shadow of an effect, and the lift of a blast (2026-12-30)

- `type=effect` has the new keys `light`, `light_color`, `light_range` and `cast_shadow`. An effect with `light` alone is good. Only a client reads them.
- `action=blast` has the new key `push_up`: a speed straight up. `push_up` alone is enough for a blast.
- A blast gives each part of a body and each corner of a vehicle or a prop a speed of its own, so the thing turns. A vehicle gets the cube root of its share of the mass, and not the share itself, so a blast moves a car more than before. `push` of `action=damage` did not change.

### The second version of the effects (2026-12-29)

- `type=effect` has new keys (`docs/mod-keys-built.md`). `end_size`, `fade` and `sound_pitch_spread` are gone: `size`, `alpha` and `sound_pitch` take a range or a list over the life.
- `mod_keys.h` has new kinds of values: `MOD_KEY_RANGE`, `MOD_KEY_CURVE`, `MOD_KEY_COLOR` and `MOD_KEY_COLORS`. A color takes `#RRGGBB` in every type.
- `EffectRecord` has other fields. A server only reads the names in it.

### The missions (2026-12-29)

- A new record type: `type=mission` (`mission_records.c`), with the names of the four missions of the game in `MOD_TARGET_MISSION`. The numbers of the missions of the mods start at 4.
- `src/game/mission_mods.c` runs the missions. `item_mods_reload` reads them, and `mission_mods_tick` (in `item_mods_tick`) runs them. `mission_mods_start`, `mission_mods_end` and `mission_mods_add` are the calls for a script.
- A new state packet `0x79` (`WireMission` in `wire.h`) tells a client about a mission of its player. A server sends it with the new call `host_set_mission`, from `ActionOutput.mission`. The call returns 0 when the packet did not go out, and the next look tries again.
- `ActionOutput` has the new field `mission` between `team` and `has_records`. Look at each table of a server that has no field names.
- `condition_find_names` gives the kind of the value to its callback, because a condition can name a status or a mission. `actions_condition_name` finds both.
- An objective in the packet has the flag `WIRE_OBJECTIVE_HIDDEN`. `mission_mods_show_objective` shows one, as the action `show_objective`.
- With no mission of a mod the game draws and runs its missions as before, with the same random numbers. Small changes in `missions.c`, `scenario.c`, `economy.c`, `logic.c` and `logic_sim.c` call the new code.

### The teams (2026-12-29)

- A new record type: `type=team` (`team_records.c`), with the names of the five companies in `MOD_TARGET_TEAM`. The numbers of the teams of the mods start at 8.
- With `SR_OVERROSA_TABLES` the game code keeps the records and the stocks of the teams in `teams.c`, not in the game block and the market block. `sr_game.team0_members` and `sr_market.stocks` are not the place any more. Use `TEAM_FIELD(field, team)` and `TEAM_STOCK(team)` of `logic.h`.
- A server calls `teams_reload` after `map_places_reload`. A loop over the teams goes to `team_end()` and asks `team_in_play`.
- `record_table.c` (`src/game`) reads a table of records for the game. `map_places.c` had this code before.
- `building_buildteamfloorplan` builds the base of a team apart from the kind of the building. `building_buildfloorplan` does the same as before.
- A new state packet `0x78` (`WireTeam` in `wire.h`) tells a client the middle of a base with no building and the price of a new share. A server sends it with the new call `host_set_team`, from `ActionOutput.team` (`actions.h`). The call returns 0 when the packet did not go out, and `teams_tick` tries again.
- `ActionOutput` has the new field `team` between `shop` and `has_records`. Look at each table of a server that has no field names.
- `teams_tick` (in `item_mods_tick`) sends the packets, and `team_tell_visitor` and `team_manager_text` show the texts of a team.
- Event 7 has 20 bits for the player and the team between two OverRosa peers. The number of the wide format is now 0xE2 (`content_limits.h`). A peer of the original game gets the bytes of before: `packevent` changes the team of a mod to 7 and leaves out the door event of such a team.

### The buildings of a map and one key `if` (2026-12-29)

- `type=zone` is now `type=location`, before any server had it. `ZoneRecord` is `LocationRecord`, `MOD_TARGET_ZONE` is `MOD_TARGET_LOCATION`, `zones.c` is `locations.c` and `zones_*` is `locations_*`.
- A location has the key `building` (`map_records.h`). A client gets such a location with its place and its building, because it builds the same map. `MOD_TARGET_BUILDING` has the names of the building files of the game.
- The game code of a server needs `map_buildings.c` (`src/game`). `level.c` takes its list of buildings from it, and `building_roles_set` has the role as a parameter of its own.
- `building_file_team`, `building_file_kind` and `building_kind_word` (`building_chunks.h`) say what the game does with a building file. `level.c` had these names before.
- The key `if` replaces `if_mod`, `if_not_mod` and `if_option` (`mod_resolve.c`): `if=option.sell, !mod.demo.guns`.
- `map_read.c` reads the map files for a tool, and `overrosa_map` lists the names of a map. A server does not need them.

### The zones, the spawn points and the placements (2026-12-28)

- Three new record types: `type=zone`, `type=spawn_point` and `type=placement`. New files in `src/common`: `map_place.c` and `map_records.c`, each with its header. `mod_types.c`, `shop_records.c` and `action_records.c` need them. A host with the old files refuses a mod with such a record.
- A client gets none of these records (`ModType.server_only`, `mod_keys.h`), so there is no new packet and a vanilla client can play.
- `ShopPlace` and `shop_place_next` are now `MapPlaceName` and `map_place_next` (`map_place.h`), because more than a shop has a place. This is a break of `shop_records.h`, which no server had yet.
- `MOD_TARGET_ZONE` and `MOD_TARGET_SPAWN_POINT` (`mod_names.h`), `ACTION_TELEPORT` (`action_records.h`), and `delivery_spawn` in `Shop` (`shop_catalog.h`).
- The game code of a server needs `map_places.c`, `zones.c`, `spawn_points.c` and `placements.c` (`src/game`). `shop_places.c` is gone.
- The order of the reload is: the items, the vehicles, the effects, `map_places_reload()`, `actions_reload()`, `shops_reload()`, `zones_reload()`, `placements_reload()`.
- `level.c` tells each building to `map_places_add`, with its areas and the word of its kind, and calls `map_places_level_changed()` at the end. `resetgame` calls `placements_start()`. `itemlogic` calls `zones_tick()` and `placements_tick()` after `actions_tick()`. `createhuman` calls `zones_human_created()`. The start of the world mode asks `spawn_start()` first.
- An object of the city file (`PLCE`) can now be a thing of the game. Before, a key with no mod id was skipped.

### The shops (2026-12-28)

- A new record type: `type=shop`. New files in `src/common`: `shop_records.c` and `shop_catalog.c`, each with its header. `mod_types.c`, `host_refs.c` and `host_content.c` need them. A host with the old files refuses a mod with a shop.
- A client now gets `price` and `shop` of an item, a vehicle and a prop, and the `title` and the `price` of an action with a title. The menu of a shop reads them.
- A new state packet: 0x77 (`WireShop`, `docs/protocol.md`). `host_set_shop` with `HostShop` (`host.h`) makes it for one player and one part of 16 rows. It has only the rows that differ from the records. The packet uses the budget of the scene packets.
- `host_content_shop` and `host_content_shop_count` (`host_content.h`) give the number of a shop. The numbers start at 1.
- The game code of a server needs `shops.c` (`src/game`), and `map_places.c` of the next part. `logic.c` calls `shops_player()` before the menus of the game, and `shops_action()` for a press with the menu 13. `logic_sim.c` calls `shops_reset_purchases()`. A server calls `shops_tick()` after `statuses_tick()`.
- `ActionOutput` (`actions.h`) has two new functions before `warning`: `shop` sends the packet, and `has_records` says if a player has a client with OverRosa. A player with no such client keeps the menus of the game.
- `actions_run` starts an action for a player with no event, and `actions_pay` changes the money.
- A thing of `action=spawn` had a mirrored rotation, so it stood upside down. This is correct now.

### The statuses of a player (2026-12-27)

- A new record type: `type=status`. New files in `src/common`: `status_records.c` and `status_catalog.c`, each with its header. `mod_types.c` and `host_content.c` need them, and `mod_resolve.c` and `host_refs.c` need `mod_condition.c`. A host with the old files refuses a mod with a status.
- A new state packet: 0x75 (`WireStatus`, `docs/protocol.md`). `host_set_status` with `HostStatus` (`host.h`) makes it for the player that has the status. A status number of 0 takes the slot away. A player has 256 slots, and the time is in seconds, up to 365 days. The packet uses the budget of the scene packets.
- The host keeps up to 512 states for each client (`CONTENT_STATES_PER_CLIENT`), so 256 statuses leave room for the other states.
- A table of records can grow (`ModTable.grows`, `mod_records.h`). The statuses use it, so their catalog needs `status_catalog_free`.
- A time takes the unit `d` (a day).
- `host_content_status` and `host_content_status_count` (`host_content.h`) give the number of a status. The numbers start at 1.
- `MOD_TARGET_STATUS` (`mod_names.h`), and the events `start`, `tick` and `end` at the end of `EntityEvent`. The 32 bits of the events are now full.
- `ConditionGet` (`mod_condition.h`) has a new parameter `number`: the status of `status.<name>`. `condition_find_names` finds the numbers after the read of the records.
- `StatusRecord` has `keep_on_round_end` and `keep_on_disconnect`. The game server does the work in `statuses_tick()`: it reads the round number and the account of each player, so it needs no new call.
- `ActionOutput` (`actions.h`) has two new functions: `status`, and `warning` for a text on the console. A game server calls `statuses_tick()` after `actions_tick()`, and `statuses_human_created()` for each new human. These base files call `statuses.h`: `humans.c`, `human_body.c`, `bullet_sim.c` and `item_logic.c`.

### Props, doors and chests (2026-12-27)

- A new record type: `type=prop`, with the part `door.`. New files in `src/common`: `prop_records.c` and `prop_catalog.c`, each with its header. `mod_types.c` and `host_content.c` need them. A host with the old files refuses a mod with a prop.
- `host_content_prop` and `host_content_prop_count` (`host_content.h`) give the object type of a prop. The numbers start at `CONTENT_PROP_TYPES_BASE` (192), after the 64 vehicles.
- `MOD_TARGET_PROP` and `mod_target_kind` (`mod_names.h`). A name of an entity (`key.unlocks`, `entity` of an action) can be an item, a vehicle or a prop.
- `LOOK_EVENTS_MAX` is 32, with the new events `damage` and `destroy`. They come before `hit` in `EntityEvent`.
- The item type 255 (`CONTENT_ITEM_TYPE_STORAGE`) is the hidden item of a chest. `CONTENT_NEW_ITEM_TYPES` is 228. A server that lists or removes items must leave this type alone.
- A game server calls `props_tick()` after `bondsimulation2()` in each tick. These base files call `props.h`: `main_loop.c`, `objects.c`, `object_create.c`, `humans.c`, `human_items.c`, `bullet_sim.c`, `game_setup.c`, `economy.c` and `logic.c`.
- For a prop the server writes two bits in `Object.rpm_net`: 1 is open and 2 is locked. No packet changes.
- `CONTENT_MODEL_TABLE` is larger, because the models of the props come after the models of the vehicles.

What the server must do: take the new files, add them to the build, and call `props_tick`. Look for each place that uses `CONTENT_NEW_ITEM_TYPES` or that goes through the objects as vehicles.

### A mod can go past the limits of play (2026-12-26)

- **New field `HostConfig.allow_unsafe_limits`** (0 or 1). A mod with `unsafe_limits=true` in its `mod.ini` loads only when the field is 1. With 0 the mod stays out, with an issue. `src/server/overrosa_server.c` reads the key `allow_unsafe_limits` of `host.ini`.
- `ModPackage.unsafe_limits` has the choice of the mod. The records file has the line `unsafe_limits=true` in each record that such a mod writes, changes or gives to a child. The client reads it, so both sides open the same limits.
- `HostChoices.allow_unsafe_limits`, the flag `MOD_KEY_PLAY`, `mod_key_open`, `ModTable.unsafe_at` and the field `unsafe` of the entries of the item and bullet catalogs are new.
- The catalog has a warning for each value past its limit.
- The limits of `gun.recoil`, `gun.recoil_up`, `gun.recoil_side`, and of `push` and `mass` of a bullet are higher. The game cuts the speed that a hit or a shot gives, so a large number is safe. A game server needs `gun_rules.c`, `item_logic.c`, `bullet_sim.c`, `item_mods.c` and `actions.c` for the cut.

What the server must do: take the new files. Give the owner a setting for `allow_unsafe_limits`, with the default `false`. A tool that checks the keys of `mod.ini` must know `unsafe_limits`.

### The phone, the key and the money (2026-12-27)

- New keys: `phone.number`, `key.unlocks`, `money.value` and `money.max_stack_size`, and the events `ring` and `dial`. No packet and no function of the host changes.
- `ItemRecord` is larger. `ModKey.words` of a key of the kind `MOD_KEY_NAMES` has the words that are no name of a thing (`mod_key_is_word`). A tool that writes the list of the keys must show them.
- A game server that simulates the items needs the new files `src/game/item_parts.c` and `item_parts.h`, and the changes in `actions.c`, `human_arms.c`, `human_items.c`, `item_logic.c`, `item_mods.c`, `items.c`, `logic.c`, `logic_sim.c`, `vehicle_mods.c` and `server.c`.
- A plugin that looks for a phone, a key or money must call `item_is_phone`, `item_key_owns` and `item_is_money`, and not compare the type of the item with 23, 24 or 16. The bills of the game (type 16) are not in `item_is_money`.
- `Item.phone_id` has the number of a phone of a mod, and `Item.ammo` has the pieces of a stack of money.

### The containers (2026-12-27)

- New keys: the ten keys `container.<key>`, `slot_size`, the events `store`, `retrieve`, `open`, `close` and `locked`, the condition values `empty`, `full` and `mass`, and `action=open` and `action=lock` with `value=`. No packet and no function of the host changes.
- `ItemRecord` is larger. New file in `src/common`: `mod_containers.c`. `item_records.c` needs it.
- `EntityLook` has room for 28 events in place of 20.
- A game server that simulates the items needs the new file `src/game/item_containers.c`, and the changes in `actions.c`, `human_items.c`, `item_logic.c`, `item_mods.c`, `item_mounts.c`, `items.c`, `logic.c`, `player.c` and `server.c`. A server with the old files offers the mod, and nothing goes into a container.
- A stored item has `parent_item` and 8 in `parent_slot`, but it is not in `Item.children`. That table has only the magazine and the pieces. A plugin reads the contents with `item_contents_last` and `item_contents_before`, and it moves a thing with `item_store` and `item_retrieve`.
- The 8 high bits of an item in `Player.hud_inventory` have the used slots of a container, or 255 for a locked one. A peer of the original game gets 0 there.
- The item action of a player (kind 2) on a container has the number of the stored item that the player selected. The server checks it in `human_take_stored`.
- The second bit of `Item.phone_line` is the open lid of a container. A plugin that writes `phone_line` of a container changes it.

### The mounts and the attachments (2026-12-26)

- New keys: `mount.<name>.accepts`, `.item`, `.locked`, `.rotation` and `.title`, `fits_mount`, the families `attachment.gun.<key>`, `attachment.point.<name>` and `attachment.<event>_effect`, `gun.zoom`, `gun.zoom_spread_scale`, `gun.zoom_overlay` and `gun.view_recoil`, and `action=attach` and `action=detach` with `mount=`. No packet and no function of the host changes.
- The line of a record can now end the name of a key with an operator: `attachment.gun.recoil*=0.5`.
- `ItemRecord` is larger. The mounts moved from `EntityLook` to `ItemRecord.mounts`. New file in `src/common`: `mod_mounts.c`. `item_records.c` needs it.
- `item_mods_magazine` is gone. `item_mount_place` puts an item on its mount.
- A game server that simulates the items needs the new files `src/game/item_mounts.c` and `src/game/attachments.c`, and the changes in `actions.c`, `gun_rules.c`, `human_items.c`, `item_logic.c`, `item_mods.c`, `item_physics.c`, `items.c`, `logic_sim.c`, `player.c` and `player_ai.c`. A plugin that reads `children[0]` as the magazine of a gun must call `item_magazine`: a gun can hold a sight and no magazine. A server with the old files offers the mod, and nothing goes on a mount but the magazine.

### The actions of the mods, and the effect packet by name (2026-12-26)

- **`HostEffect` is new.** `effect` is a name (`demo.guns:nail_shot`, or `overrosa:smoke`) in place of `kind`. `entity` and `index` tie the effect to a human, an item or an object. `count`, `scale`, `dir` and `texture` may stay 0. Change each call: `kind = WIRE_EFFECT_SMOKE` is now `effect = "overrosa:smoke"`. `WireEffectKind` is gone.
- The packet 0x53 has a new form (`docs/protocol.md`). `host_show_effect` gives 0 for a name that the records do not have.
- **`HostWidget` has two new fields at the end**, `bar_moves` and `bar_end`: a bar that moves in its time. A host that leaves them 0 sees no change. The last slot is now low in the middle of the screen.
- New record type `type=action`, and the key families `<event>_action` and `<event>_effect` for items and bullets. The actions never go to a client. New files: `src/common/action_records.c`, `src/common/mod_condition.c`, `src/game/actions.c`, each with its header, and `src/game/action_show.h`.
- A game server that runs the actions calls `actions_reload` after the other `*_mods_reload` functions, and gives three functions with `actions_set_output`: an effect, a text and a bar. `src/server/overrosa_server.c` shows how. It also needs the calls in `items.c`, `item_logic.c`, `item_physics.c`, `human_items.c`, `bullets.c`, `bullet_sim.c`, `object_create.c` and `logic.c`. A server with the old files offers the mod, and its actions do nothing.

### The rules of the guns and the bullets (2026-12-26)

- New keys of `gun.` and of `type=bullet`, and the family `mount.<name>`. The lists `mod_part_gun` and the rows of `bullet_records.c` have them. `ItemRecord` and `BulletRecord` are larger. No packet and no function of the host changes.
- `point.magazine` is now `mount.magazine`. `gun.spread` is now a part of the way of the bullet and not a speed: divide the old value by the speed of the bullet in meters for each tick.
- `overrosa:fire_rifle`, `overrosa:fire_smg` and `overrosa:fire_magnum` are new names of effects.
- `gun.show_ammo`, `gun.loaded_text` and `gun.empty_text` set what the display shows for a gun. No packet changes. With `gun.show_ammo=true` the high 8 bits of an item in `Player.hud_inventory` are the rounds plus one, and only a wide peer gets them: see `write_hud_inventory` in `src/net/server.c`. Any other peer gets the value of the game.
- A game server that simulates the shots needs `src/game/gun_rules.c` and the changes in `item_logic.c`, `human_items.c`, `items.c`, `bullets.c`, `bullet_sim.c`, `item_mods.c`, `player.c`, `player_ai.c` and `src/net/server.c`. A server with the old files offers the mod, and each gun shoots as a gun with none of the new keys.

### One records file for all the mods (2026-12-25)

- The files `content/*.ini` of the mods stay on the server. The host makes one text with the records of all the mods, each with its number, and the offer names it in the new member `records` (`sha256` and `size`). `modular.md` (S14) has the form and the reasons. `ASSET_API` is 4, and a mod with records needs a client of API 4.
- New files: `src/common/mod_build.c` and `.h`, `src/host/host_records.c` and `.h`. Removed: `src/host/host_sources.c` and `.h`.
- `HostCatalog` has `records` (a `ModBuild` with the text of the server and the text of the clients) and `records_sha256`. `HostMod` has `sources`, the files of `content/`, and they are not in `files` any more. A mod that has only records has no file.
- `host_content_build(catalog)`, `host_refs_check(catalog)` and `host_bodies_build(bodies, catalog, fs)` read the text of the catalog, so they lost the arguments for the disk. `host_content_issues` is gone: the issues of the catalog tell each bad section.
- A bad section of a file of records is left out alone, with an issue. Before, the host left out the whole mod when the check was deep. When a type has more records than its limit, only the last ones are left out.
- `mod_records_check`, `mod_records_shared`, `mod_records_sections`, `mod_table_load`, `host_read_for_client` and `host_content_reason` are gone. `mod_table_read` reads a records file, and every `*_catalog_build` takes the text. An entry of a catalog can be empty (`mod[0] == 0`), so a loop must skip it.
- The records of a mod with a space in its id are left out with an issue. The files of the mod still work. A second mod with the same id (no case) is left out too.
- `HOST_KIND_INI` and `HOST_FEATURE_BODY` are gone. The API of the client says that it reads records. The value of `HOST_KIND_DDS` changed.

What the server must do: take the new files, remove `host_sources`, and use the new calls. A server that gave a mod to the clients with only `item_catalog_build` must now read `catalog.records->server`. The game packets did not change.

### The owner sets the options of the mods (2026-12-26)

- New fields `HostConfig.mod_options` and `HostConfig.mod_option_count`: a list of `ModOptionValue` (the id of the mod, the name of the option, the value as text). `host_scan` checks each value against `mod.ini`. A wrong value is a warning of the catalog, and the option keeps its default. The list can go after `host_scan` or `host_create`.
- `HostMod.options` and `HostMod.option_count` have the options of each mod for a panel: `title`, `description`, `kind`, `min`, `max`, `choices`, `player`, `default_value` and `value`.
- New files `mod_options.c` and `mod_options.h` in `src/common`. `mod_options_read` reads the file `overrosa/mod_options.ini`. A server with its own store does not need the file.
- `host_catalog_scan_deep` takes a `HostChoices` (the overrides and the values) in place of two arguments. `host_scan` hides this change.
- A new value changes the records, so `host_catalog_world_hash` changes when a client can see it. Keep the old mods and ask for a restart, as for a change of the map.

What the server must do: take the new files. To show the options, read `HostMod.options`, keep the choice of the owner in the store of the plugin settings, and give the list at each scan. `kind` maps to the types of a setting: bool is flag, int is int, number is float, text is text and choice is choice. A bool has the value `true` or `false`, and a flag has `1` or `0`.

### The things of the game can change (2026-12-25)

- A mod can have a patch for an item, a bullet or a vehicle of the game (`patch=overrosa:ak47`), and a record can start from one (`parent=overrosa:ak47`). The records file then has a section `[overrosa:ak47]` with the number of the game (0 for the AK-47).
- New file in `src/common`: `game_records.c` and `game_records.h`. The catalogs have more places: the things of the game come after the ones of the mods (`mod_type_number`, `mod_type_place`). `count` still counts only the places of the mods. `item_catalog_entry(catalog, number)` and the same call for a bullet and a vehicle give the record of a type number, or NULL.
- `item_catalog_find` and `vehicle_catalog_find` take the id `overrosa`, so `host_content_item(content, "overrosa:ak47")` returns 0.
- New key `gun.recoil`. The model of an item can be a model of the game (`model=overrosa:ak47`).

What the server must do: take the new files. A server with its own game code must also put the records of the numbers below `CONTENT_ITEM_TYPES_BASE`, `CONTENT_BULLET_TYPES_BASE` and `CONTENT_GAME_VEHICLES` in its tables, keep the old values, and look at `shop` for the rows of its stores. `item_mods.c`, `vehicle_mods.c` and `economy.c` show how. Without this, the clients show a value that the server does not use.

### The needs, the order and the options of a mod (2026-12-25)

- `host_scan` reads `requires`, `optional`, `after` and `conflicts` of `mod.ini`. A mod whose need is missing or too old is left out with an issue. The mods of the catalog, and so of the offer, come in the order of their needs. The numbers of the records follow this order, so the game server must read the mods in the order of the catalog (`HostCatalog.records` has them in this order).
- The rules of an id, of a version and of `requires=base.pack 1.2.0` are the ones of `plugin.ini`. `min_api` in `mod.ini` gives no message.
- `mod.ini` can have 64 KB (`MOD_INI_MAX_BYTES`), as in the tools of SubVulpes. The limit was 4 KB in the host and 2 KB in the client.
- New files in `src/common`, each a `.c` and a `.h` file: `mod_lines` (the reader of lines, from `mod_records.c`), `mod_package` (`mod.ini`) and `mod_resolve` (`parent`, `patch`, `tag`, conditions and options).
- A name of a model, a texture or a sound in a record can be a file of another mod: `<mod id>:<name>`. The model of a `type=body` cannot. The fields in the records are longer (`MOD_REF_SIZE`), and `MOD_LINE_MAX` is 1023.
- No function of the host and no packet changed.

What the server must do: take the new files and add them to the build.

What the tools of the Workshop must change when they take this version. The mods of today pass with no change:

- `build_mod.ps1` refuses a key that is there twice in the file. Two sections `[option.a]` and `[option.b]` both have `title`, so the check must be for each section.
- `build_mod.ps1` needs `min_api`, which `mod.ini` does not have since format 2. Its list of slots has no `content/*.ini` and no `.dds`.
- The launcher reads `required=1`, and a mod has `required=true`. Its reader of keys must stop at the first section, or the `description` of an option becomes the one of the mod.
- `conflicts` and the options are refused for a mod today. A plugin setting and an option of a mod have the same types and limits, so one page can show both.
- A bundle keeps its form: a folder `plugin/` and a folder `mod/`, each with its own manifest. A plugin names a thing of its mod as `<mod id>:<name>`.

### The keys of a mod, and format 2 of `mod.ini` (2026-12-24)

- One table holds the keys of each type, and one reader reads every record. The names of the keys are new (`mod-keys.md`, section 10), with no old form. The things of the game have the prefix `overrosa:`, and a vehicle starts from its `parent`. No mod can have the id `overrosa`. A bullet is its own section (`type=bullet`), and a gun names it with `gun.bullet`. A value can have a unit.
- New files in `src/common`, each a `.c` and a `.h` file: `mod_names`, `mod_keys`, `mod_records`, `mod_parts`, `bullet_records` and `bullet_catalog`. `mod_types.c` is new too, with no header of its own. Removed: `content_file.c` and `content_file.h`.
- `ItemSource` and `ItemReadFn` are now `ModSource` and `ModReadFn` (`mod_records.h`). `host_sources(catalog, root, &sources)` replaces `host_sources_add`, and the caller frees the list.
- The checks of a file of records are `mod_records_check`, and the text that a client gets comes from `mod_records_shared`. They replace `content_check` and the functions of `item_records.c`. `mod_records_shared` cuts out the keys of the server (`price`, `shop`, `traffic`) and the sections that the server refuses.
- `mod.ini` needs `format=2` (`MOD_FORMAT`), and `required` is `true` or `false`. `min_api` is gone: `ModManifest` has `format` in its place, and `mod_manifest_problem` gives the text of a wrong value. The host finds the API that a mod needs from its files, and `HostMod.min_api` still holds it.
- The folder `items/` is gone. A record is in a file of `content/`, and every section needs `type=item`, `bullet`, `vehicle`, `body` or `effect`.
- In the offer request, the member `"items"` of `"kinds"` is now `"content"`. `ASSET_API` is 3, and a mod with a file of records needs a client of API 3.
- `shop` is a list of labels: `overrosa:guns`, `overrosa:cars`, `overrosa:clothes` or a label of a building of a map. `building_shop_label` gives these labels. `traffic` is a weight from 0 to 100.
- `host_refs_check` also writes the sections that a reader refuses into the warnings, for every type. It also names a bullet or an item that does not exist.
- `content_limits.h` has `CONTENT_BULLET_TYPES_BASE` and `CONTENT_NEW_BULLET_TYPES`. `CONTENT_SHOP_LABEL_SIZE` is gone, because `shop` is a list now.

What the server must do: take the new files, remove `content_file.c` and `content_file.h` from the build, and add the new files. Change the mods of the server to format 2. No packet changed.

### Documents of a mod, and fixes in the game files (2026-12-24)

- `CREDITS.txt`, `LICENSE.txt`, `README.md`, `icon.png` and `preview.png` at the top of a mod give no issue. The host does not offer them to a client.
- The fixes in the files of the game server are in the base patches (`tools/export_base_patches.py`): a purchase that makes no item or no car costs nothing, a team mission after slot 7 is not sent (the event has 3 bits for the slot), the loops over the objects read the whole table, an item of a mod stays with its player between two rounds, and a car of a mod with fewer than 4 wheels drives its last wheels.

What the server must do: take the files. No call and no packet changed.

### Named groups of parts, and the default body (2026-12-22)

These change a packet, a chunk and a call that no release has, so `WIRE_API` stays 3.

- `HostAppearance` has the member `variants`, a text as `"clothes=jacket hair=short"`. The members `has_parts`, `parts`, `show` and `hide` are gone, and so are the items `parts_show` and `parts_hide` of the packet and `wire_appearance_shown`. A name that the body does not have gives a length of 0.
- New calls: `host_check_variants` gives the reason of a refusal, and `host_bodies` gives the catalog of the bodies with their groups, for a menu.
- The body `WIRE_APPEARANCE_BODY_GAME` (255) gives a human the model of the game.
- The body record has the keys `default` and `group.<name>`. The key `unworn` is gone. A body is worn by every human only with `default=true`. Before, the first body was.
- `CONTENT_SKIN_PARTS` is 32 and was 8. A human shows at most 20000 vertices, and all the parts have at most 60000. The scan of the host adds an issue for a body over the limits or with a group of missing parts.
- The chunk `HIDE` has a list of masks. A file with the chunk of before is refused: run `tools/skin_hide.py` again.
- `body_catalog_first` and `body_mods_default_parts` are gone. Use `body_catalog_find` with the number 0, `body_catalog_default` and `body_record_default_parts`.

What the server must do: copy the new files `src/host/host_bodies.c`, `host_bodies.h`, `host_sources.c` and `host_sources.h`, and build them with `src/common/body_catalog.c` and `body_records.c`. Set `variants` in place of the masks. Add `default=true` to the body that every human must wear.

### The limits of the map chunks (2026-12-22)

- The limits have names in `content_limits.h` (`CONTENT_CITY_*`, `CONTENT_BLOCK_*`, `CONTENT_MAP_*`). A city holds up to 1024 roles, objects and spawn points (before: 256), and its chunks up to 512 KB. The chunks of a block hold up to 64 KB.
- `chunk_record` in `chunk_file.h` reads one record of a list and skips the bytes of a later version.

What the server must do: take the files. A map over the old limits needs this version on both sides.

### The features of a client, and the pictures of a body (2026-12-22)

- The offer request has the list `features`. `HostRequest.features` and `HostFile.needs` hold the bits `HOST_FEATURE_*`. A client with no list gets no mod that has a model with bones or a body record.
- `model/<name>.png` is a slot. Before, a server left the pictures of a body out of the offer, so a body from a server had no picture and the client drew the base model.
- The body record has the key `scale` (0.5 to 2, a look only).
- `CONTENT_SKIN_SETS` (8) is the number of sets of pictures of a body, and `WIRE_APPEARANCE_SKINS` is the same number.

What the server must do: take the files of `src/host` and `src/common`. No call changes.

### The token, the point of the game and UTF-8 texts (2026-12-22)

These change packets of `WIRE_API` 3. No release has version 3, so the number stays.

- Each game packet of the host has the item `token`, and the host takes an ack only with it. A client that talks a version below 3 gets no game packet, because it reads no item.
- The texts of the widget, the marker, the tag and the text message are the item `text`, UTF-8. The limits are in bytes: 95, 31, 63 and 191. They were 47, 15, 31 and 95 ASCII characters in a fixed field. `utf8.h` has the rule, and `host_text_ok` uses it too.
- The tag show is a state and has the type 0x74. It was the event 0x56.
- New call: `host_set_game_point(host, round, event)`. The client uses the point to know which entity an appearance or a tag is for, when an index was used again.
- `wire_stamp` takes a `WireStamp` (sequence, token, point), and finds the core from the type.

What the server must do: copy `src/common/utf8.c` and `src/common/utf8.h` with the host, and build them. Call `host_set_game_point` with `sr_game.round_number` and `sr_numofevents` before the calls that make packets, at least one time for each tick. Send the texts as UTF-8. Do not change the bytes that a host call gives.

### The wide state and voice packets have a format number (2026-12-22)

No name of the host API changes, and the packets of a vanilla client do not change. The wide format of version 2 changes, and no release has it:

- The packets 5 (state) and 8 (voice) of the game have the byte `CONTENT_WIRE_WIDE_FORMAT` after the type byte, only for a wide peer. The client drops a wide packet without it.
- The item of a voice slot has 12 bits for a wide peer (`wire_voice_item_bits` in `src/net/packet.h`). It had 10.
- The letters of a message (event 2) and of the name of a player (event 7) have 8 bits for a wide peer. They had 7, so a letter with an accent became another letter. A vanilla client gets the letter without its accent, with 7 bits (`wire_letter` and `wire_letter_bits`). A name and a chat text in the server are in Windows-1252, so a plugin that needs UTF-8 must convert them.
- `Connection.wide` holds the width of a peer. The server sets it at the join, and does not ask `host_peer_api` for each packet.

What the server must do: take `src/net/server.c`, `src/net/netpack.c`, `src/net/packet.c`, `src/net/packet.h` and `Connection` of `src/include/sr_types.h` together. A server with the old wide format and a new client do not work together: the client gets no state and leaves after 20 seconds.

### A skeleton may have 256 joints (2026-12-20)

`MEDIA_SKIN_MAX_JOINTS` in `src/common/media_check.h` is 256 and was 128. No packet and no file layout changes: the joint number of a vertex was already one byte. A host that copies `media_check.c` and the skin files takes the new limit with them. A file with 129 to 256 joints is refused by an old copy.

### API 3: the item list (2026-12-19)

Breaks, accepted before version 1.0 (`WIRE_API` is now 3):

- Every OverRosa packet is a fixed core and then zero or more items: an id (1 byte), a length (1 byte) and the value. A reader accepts a packet longer than its core. An id from 1 to 127 is optional and a reader skips an id that it does not know. An id from 128 up is critical and a reader refuses the packet. The ids 112 to 127 are grease. The common ids are `WIRE_ITEM_SEQUENCE` (16), `WIRE_ITEM_TOKEN` (17) and `WIRE_ITEM_FEATURES` (18). The largest packet is `WIRE_PACKET_MAX` (512), and `WIRE_GAME_PACKET_MAX` is the same number, so a buffer for a game packet must be 512 bytes.
- `WireRing` and `WireAnswer`: the field `api` is now `wire_api` (the other number named `api` is the version of the offer). The field `features` is new. `wire_ring_write` and `wire_answer_write` take a room and return the length.
- The appearance packet (now 0x71) has a new layout (10 bytes of core, the items `parts` and `scale`). It was never released, so no server sends the old one.
- The type numbers have ranges by role (see "The type ranges" in `docs/protocol.md`): control 0x40 to 0x4F, events 0x50 to 0x6F, states 0x70 to 0xEF. All the scene packets got new numbers (the sounds are 0x50 and 0x51, the widget 0x52, the effect 0x53, the camera 0x54, the text 0x55, the tag show 0x56, the look 0x70, the appearance 0x71, the tint 0x72, the sky 0x73, the marker 0x74, the tag 0x75). They were never released. New names: `WIRE_TYPE_STATE_ACK`, `WIRE_TYPE_IS_EVENT`, `WIRE_TYPE_IS_STATE`, `WIRE_TYPE_IS_SCENE` and the range limits. `WIRE_TYPE_SCENE_LAST` is gone.
- The budget of the game packets is a token bucket (`src/common/budget.h`). The scene packets have a rate of 60 a second and a burst of 256 (`WIRE_SCENE_BURST`), and the host keeps up to 512 states for each client (`CONTENT_STATES_PER_CLIENT`). A server that sends the states of a client that joined can send up to 256 at once. The host refuses a packet only when the bucket is empty.
- Packets merged (2026-12-19, before 1.0): `host_play_sound` writes one packet 0x50, and the place is the optional item `place` (the type 0x51 is free). The look is part of the appearance: `host_set_look` and `HostLook` are gone, and `HostAppearance` has the keys `model` and `texture` (items 5 and 6). The sky and the tint are one state, the world (0x71): `host_set_tint` and `host_set_sky` are gone, and `host_set_world` with `HostWorld` sets one part (fog, ambient, hour or tint) and takes it away with `clear`. A time of 0 keeps a part until the server changes it. The type numbers of the states are now appearance 0x70, world 0x71, marker 0x72 and tag 0x73. The new names: `WIRE_TYPE_SOUND`, `WIRE_SOUND_SIZE`, `WIRE_SOUND_ITEM_PLACE`, `WIRE_TYPE_WORLD`, `WireWorld`, `wire_world_write`, `wire_world_read`, and the items `WIRE_APPEARANCE_ITEM_MODEL` and `WIRE_APPEARANCE_ITEM_TEXTURE`.
- The ack of a state: the type 0x42, `WIRE_FEATURE_STATE_ACK` (2), `wire_state_ack_write`, `wire_state_ack_read`, `wire_state_info`, `WireStateKey`, `WireStateAck`, `WireStateAcks`, and the host call `host_poll_states`. A server that uses the host calls `host_poll_states(host, now_ms, &to, out)` often (every tick is fine) until it returns 0, and sends each packet to the address in `to`. The OSR server module does this in its packet filter (`resend_states`). A host that never calls it still works: the states are sent one time, as before. The packets of the look, the appearance, the tint, the sky, the marker and the tag grow by 4 bytes (the item `sequence`) for a client that set the feature.
- New names: `wire_core_size`, `wire_items_read`, `wire_packet_items`, `wire_item_find`, `wire_item_add`, `wire_stamp`, `WireItems`, `host_set_appearance`, `HostAppearance`, `host_peer_features`, `WIRE_FEATURE_APPEARANCE`.

What the server must do: copy the files, call `host_set_appearance` only for a client with `WIRE_FEATURE_APPEARANCE` (the host checks it), and size every packet buffer with `WIRE_GAME_PACKET_MAX`. The golden bytes of the ring and the answer changed because the version byte is 3.

### Since the pin 39bc56e (2026-12-14, pin 71ee703)

Additions to the host module:

- New files in the include closure of the host: `content_limits.h`, `chunk_file`, `block_chunks`, `building_chunks`, `city_chunks`, `content_file`, `item_records` and `vehicle_records`. The update script must copy them (SubVulpes did this in `8cbf6b3`).
- The kinds that a client lists in its request now include `dds` (compressed pictures, DXT1 or DXT5). A mod that holds a `.dds` file is left out for a client that did not list the kind, or refused when the mod is required (`HOST_KIND_DDS`).
- New media rules in `media_check` (`media_check_dds`): sides that are powers of two, 1 to 13 levels, exact file size.
- S5c, models with a skeleton and a skin: `media_check` reads the chunks SKEL, SKIN and CLIP of a model (version 2) and refuses a model with a wrong count, a joint out of order, a weight that does not sum to 255 or a place farther than `MEDIA_SKIN_MAX_COORD`. New file in the include closure: `skin_pose` (the client only; a server does not need it). New names in `content_limits.h`: `CONTENT_SKIN_PARTS`, `CONTENT_SKIN_HUMANS`, `CONTENT_MODEL_SKIN_FIRST`, `CONTENT_TEXTURE_SKIN_FIRST`, `CONTENT_MODEL_TABLE_SKIN`, `CONTENT_TEXTURE_TABLE_SKIN`. The model chunk HIDE (one byte for each triangle, the number of the cloth that covers it, up to `MEDIA_HIDE_MAX_COVER`) is checked by `media_check` and shows in `CsmView` as `hide`, `hide_size` and `have_hide`; a reader that does not know the chunk skips it. No name changed.
- The presentation packets of S2b (effects, looks, camera, tint, sky, markers, tags and text) and the registry of the host for items and vehicles (S3, S4, S5).

What the server must do: copy the new files, build with `SR_OVERROSA_TABLES` if it takes the wide tables, and keep the plugin API as it is. A change in the limits reaches the plugin API only by a person.

## S5d: the body record (type=body)

- New section type `body` in `content/<file>.ini` (`CONTENT_TYPE_BODY` in `content_file.h`). Reader: `src/common/body_records.c` and `body_catalog.c` (they need `item_catalog.h` and `content_file.c`). A host that checks `content/` files must add these two files to its build, the same as `vehicle_records.c`. `content_check` now refuses a wrong body record.
- Keys: `model` (the name of the body files, required), `hit_mode` (`base` default, `model`, `manual`), `hit0` to `hit14` (0.05 to 0.75, only with `manual`), `default`, `group.<name>`, `first_person`, `hands`, `shoulder`, `skinning`, `scale`. The hit rule of the whole server comes from the body with `default=true`. A server without the record is not touched.
- New model chunk `HITS` (15 floats, 0.05 to 0.75): `media_check_csm` checks it, `CsmView` has `hits` and `have_hits`, and `media_csm_hits` reads the radii for a server that uses `hit_mode=model`. A reader that does not know the chunk skips it.
- Base file `src/game/collide.c` (a file of the game server): the hit radii of the 15 bones are a table now, with `human_hit_radii_reset`, `human_hit_radius_set` and `human_hit_radius` in `collide.h`. With no record the radii are the ones of the base game. A server applies a record with `body_mods_reload(1)` (`src/game/body_mods.c`). The patch for SubVulpes comes from `tools/export_base_patches.py` (the group `simulation`), and `tools/svs_handoff.py` makes it and checks it.
- `tools/pack_mod.py` accepts the folders `items/` and `content/` (it left them out before).

## The seed of the random numbers

- `src/include/sr_os.h` has two new functions: `os_seed()` and `os_seed_set(int forced, unsigned seed)`. `os_seed()` gives the value that the game uses to seed its random numbers: the forced value, or the variable `SR_SEED`, or the time of the system as before. The code is in `src/platform/os_seed.inc`, which `src/platform/os_calls.c` includes at its end.
- Every place that seeded the random numbers with the time now calls `os_seed()` (`game_setup.c`, `options.c` of the game and of the client, `front.c`, `main_loop.c` of the server). With no variable and no forced value the numbers are the same as before. No packet changes.
- A host that takes these base files needs the new `os_seed.inc`. The use: a smoke run or a replay system that needs the same random numbers in every run.

## S5c: size limit and dual quaternion skinning

- `media_check_csm` refuses a skinned model (a model with a SKEL chunk) that is longer than `MEDIA_SKIN_MAX_EXTENT` (8 units) along one axis. A human of the game is about 1.8 high. A host that checks model files gets the rule with the new `media_check.c`.
- `skin_apply_dual` in `skin_pose.c`: dual quaternion skinning (Kavan 2007). The client uses it with `skinning=dual` in `model/<name>.ini` or in the body record. The default is the linear blend. No change of a file or of a packet.
- The body record has a new key `skinning` (`linear` or `dual`).

## S5c: clips on props

- New file pair `src/common/skin_clip.c` and `skin_clip.h`: the sampler of the CLIP chunk (`skin_skeleton_build`, `skin_clip_find`, `skin_clip_length`, `skin_clip_pose`). It reads a model that `media_check_csm` checked. It takes no memory. A host does not need it (a server never draws).
- A model with a clip named `idle` moves in the client. No change of a file format or of a packet.
- New chunk `SPRG` (spring bones) in `media_check.c`, and `src/common/skin_spring.c`. The client runs it. A host needs only the check, which `media_check_csm` does. An older reader skips the chunk.
- New optional chunk `SPLM` (2026-12-19): one angle in degrees for each chain of SPRG (0 for the default of 70, else 5 to 120), the largest turn of the chain from its rest shape. `media_check_csm` checks it (it needs SPRG and the same chain count). An older reader skips it, and the wire protocol does not change. `tools/skin_spring.py` removes an old SPLM when it writes new chains.
- SPRG holds up to 64 chains and up to 32 colliders (spheres fixed to joints). Each chain has a mask of the colliders that it hits. `tools/skin_spring.py` writes it, from VRM data or from a small text file. The client limits the turn of a segment to 70 degrees from rest. This is in the client only, so the chunk keeps its layout.

## S6b: effects, events and points

- A new record type: `type=effect` in a file of `content/`. New files in `src/common`: `effect_records.c`, `effect_catalog.c` and `entity_look.c`, each with its header. `content_file.c` needs `effect_records.c`, and `item_records.c` needs `entity_look.c`.
- An item record takes two families of keys in place of single keys: `on_<event>=<effect>` and `point.<name>=x, y, z`. These keys are gone: `muzzle`, `grip`, `sound_fire`. Use `point.muzzle`, `point.grip` and `on_fire`. `ItemRecord` has the field `look` (`EntityLook`) in place of the old fields.
- A host does not play an effect. It checks the records and offers the file. No packet changes: the client finds the effect from the events that the server sends today.
- A game server that simulates the items must put a magazine at `mount.magazine` of its gun (before 2026-12-26 the key was `point.magazine`): see `item_follow` in `src/game/item_physics.c` and `item_mount_place`.
- **Warnings.** `HostCatalog` has a new list: `warning_count` and `warnings`. `host_scan` fills it with each name in a record that leads to nothing (a sound, a texture, a model or an effect), through the new file `src/host/host_refs.c`. Nothing is left out because of a warning. A server prints the list in its log after the list `issues`. The new file also needs `item_catalog.c` and `vehicle_catalog.c`.
- **New texts of the issues.** Every issue and warning about a mod has one form, and `src/common/mod_message.c` (new) makes it: `<mod>: <file>:<line>: [<section>] <key>: <problem>`, with only the parts that apply. A wrong value ends with `expected ...`. A wrong name ends with `did you mean "..."?` when a name is near. Print the text as it is. A host that searches for a part of an old text must change that search. `HOST_ISSUE_SIZE` is larger. `host_content_reason` (`host_catalog.h`) is `host_content_problem` with the line and the section of a bad record. `entity_look_read` writes its text to a buffer.
- A host with the old files does not know the type and the keys and refuses them, so it needs the new files before it offers such a mod.
