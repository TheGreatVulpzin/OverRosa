# The complete mod design

Status: accepted by the owner on 2026-12-24 with the decisions of section 13. Step 1 of section 11 is built. The rest is not built, except where the text says so.

`docs/mod-keys.md` has the full list of the keys, the events and the states. The files of `docs/mod-drafts` are 15 mods on paper that use them.

The goal: a modder can reach every part of the game, and the format has a place for each later wish. The design comes from an audit of the whole code and of the server API of SubVulpes, and from a test with 113 mod ideas (section 12).

## 1. The model

A mod has three layers. Each wish goes to the first layer that can say it.

| Layer | Where | What it is for |
| --- | --- | --- |
| Data | `content/<file>.ini` | Things, looks, sounds, places, rules, screens. No code |
| Server script | `scripts/server/` | Decisions, game modes, storage. The server is the authority |
| Client script | `scripts/client/`, `scripts/shared/` | What must answer in the same frame, or on the screen of one player |

Four ideas make the data general:

1. **A thing is made of parts.** A key with a prefix turns a part on: `gun.`, `phone.`, `door.`, `light.`. The code asks "has this thing the part", never "is this type number 23". So an item, a vehicle and a prop can all have a light or a container.
2. **Every thing has the same events.** `<event>_effect` names an effect (what the player sees and hears). `<event>_action` names an action (what happens in the game).
3. **A name works everywhere.** `<name>`, `<mod id>:<name>`, `overrosa:<name>`, and `#<tag>` for a group.
4. **A change is a record too.** `type=patch` changes a thing of the base game, of the map or of another mod. No mod carries a copy of an original file.

```ini
[c4]
type=item
title=C4
mass=1
size=0.1, 0.05, 0.15
model=c4
use_effect=beep
use_action=arm_c4

[arm_c4]
type=action
action=wait
time=10s
next=c4_blast

[c4_blast]
type=action
action=blast
radius=8
damage=120
push=0.5
effect=big_explosion

[cheaper_ak]
type=patch
patch=overrosa:ak47
price*=0.5
```

## 2. The grammar of the ini

The format stays an ini with flat keys. Nested data is not needed for any type in section 4. A thing that needs depth becomes more than one record.

| Addition | Form | Meaning |
| --- | --- | --- |
| Part | `gun.fire_delay=6` | A group of keys. At most two dots. The dots of a mod id before `:` do not count, and the files of `text/` have their own rule |
| Named entry | `price.rifle=500` | A patch can reach one entry. Numbered lists stay only for the shape of a custom body |
| Operator | `tags+=rifle`, `tags-=pistol`, `price*=0.5` | Add, take away, multiply |
| Empty value | `fire_effect=none` | No effect, no shop, no list. A key that is not there has the default |
| Option | `price=$rifle_price`, `damage*=$scale` | The value of an option of the mod. It works in each key that takes one value |
| Unit | `10s`, `350ms`, `30min`, `1h`, `3d`, `400m/s`, `90km/h`, `1.5m`, `90deg`, `3kg` | A number with no unit is in the unit of the engine (ticks, units for each tick), as today |
| Random | `0.9..1.1` | In effects and sounds, and in a few keys that say so (the reward of a mission) |
| On or off | `true`, `false` | One form for all types |

Rules that hold for every type:

- `parent=<name>` copies a record of the same type. `template=true` makes a template that is not a thing. At most 4 levels.
- A copy does not take `title`, `price`, `shop` and `template` from its parent.
- An item, a bullet and a vehicle of the game are records too, with all their values. A record can start from one (`parent=overrosa:ak47`), and a patch can change one (`patch=overrosa:ak47`). A copy takes the values and the look. It does not take what the code of the game ties to the type, such as the healing of the bandage or the call of the phone. Steps 3 to 5 make these things parts.
- A thing of the game cannot go away. `shop=none` takes it out of the shops.
- `tags=` puts a record in groups. `fits_in=#overrosa:rifle` accepts each gun with that tag, also a gun of a later mod.
- A name with no prefix is a thing of the same mod. A thing of the game always has `overrosa:`, and a thing of another mod always has the id of that mod. So a new name in the game never changes an old mod.
- A list with commas keeps its order, and so do the entries of a menu or a shop.
- A patch can change a thing of its own mod. So a row that needs another mod is a patch with `if=mod.<id>`.
- `if=` turns a section on or off: `if=option.in_shop`, `if=mod.demo.guns`. A `!` in front turns it around, so two sections with `if=option.big` and `if=!option.big` are an "if" and an "else". A map is a mod too, so `if=!mod.my.map` keeps a section away from that map. `if` counts once, when the server loads the mods, and `condition` counts during the game.
- A key that starts with `x.` belongs to the scripts of the mod. The engine only carries it.
- Two mods can change different keys of one thing. The final number is the last `=`, then all `*=`, then all `+=` and `-=`. Two `=` on one key are a conflict: the later mod wins, and the log names both mods.
- A child takes the values of its parent with the patches of the parent. A patch of a tag that holds both counts one time.
- A name in a value is a thing of the mod that wrote the value, also when a record of another mod takes it.
- `fits_in=none` and `texture=none` take away the value of the parent.
- A patch of a tag cannot change the tags.
- An unknown key, event, point or name always gives a message, with a hint when a near name exists.

### Conditions

One form serves `condition=`, `win_condition=`, `lose_condition=`, `end_condition=` and `if=`.

| Form | Meaning |
| --- | --- |
| `siren` | The state or the value is on, or is not 0 |
| `!full_health` | Not |
| `value.wave>=3` | A number: `=`, `!=`, `<`, `<=`, `>`, `>=` |
| `target.tag=dog` | A name |
| `driver\|partner` | One of them |
| `on_foot, !hurt` | All of them |

The number can be an option: `value.lap>$laps`. `docs/mod-keys.md` (section 7) has the names that a condition and a text can read. There are no brackets and no arithmetic. A rule that needs more goes to a script.

### The name of a key

The names must be the words that a modder knows from other games (owner, 2026-12-24).

- A key is a noun that says what the value is. A short word such as `do`, `who`, `with`, `in`, `for` or `to` is not a key.
- One word has one meaning in all types, and one meaning has one word.
- `type=` says what the section is about, so a key does not repeat it. In `type=sound` the key is `max_distance`, not `sound_max_distance`.
- A section can hold a second subject. Its keys then get a prefix: `sound_volume` in an effect, `light.red.range` in a vehicle. The keys of the main subject have no prefix: `size` in an effect.
- When a word alone does not say its use, the word changes: `attach_point=muzzle`, not `point=muzzle`.
- The word comes from other games and engines first. Cataclysm DDA has `use_action`, and Godot has `lifetime`.

| Key | Meaning |
| --- | --- |
| `action` | What an action does |
| `target` | Who or what the action changes |
| `condition` | What must be true. `end_condition`, `win_condition` and `lose_condition` use the same form |
| `<event>_effect`, `<event>_action` | What the player sees and hears, and what happens |
| `patch` | The thing that a patch changes |
| `entity` | The thing that a spawn or a place makes |
| `location`, `destination` | The place of a thing, and the place where a teleport ends |
| `point.<name>` | Makes a named point on a thing: `point.muzzle=0, 0.04, -0.52` |
| `attach_point` | The named point, or the place, where an effect, a light or a part goes |
| `sound_volume`, `sound_pitch` | The sound of an effect |
| `position` | A place. Two numbers are on the ground, and three numbers have a height |
| `heading` | The direction that a thing faces |
| `triggered_by` | Who starts the events of a location |
| `show_on` | Where a page shows: the screen, the world or a prop |
| `sub_effects` | More effects that start with this effect |
| `lifetime` | How long a bullet or a part of an effect stays |
| `min_distance`, `max_distance` | Where a sound starts to fade, and where it ends |
| `max_instances` | How many copies of a sound play at the same time |

The code reads these names for the parts that are built. [mod-keys-built.md](mod-keys-built.md) is the list, and the code makes it.

## 3. `mod.ini`

New keys: `format`, `description`, `author`, `license`, `homepage`, `tags`, `requires`, `optional`, `conflicts`, `after`, `capabilities`, `script_api`, `library`, `unsafe_limits`. The names and limits are the ones of SubVulpes where it has them.

- `requires` gives the load order and the minimum version. `after` gives the order only. The form is the one of `plugin.ini` in SubVulpes: `requires=demo.guns 1.2, demo.lib`.
- The rules of an id, of a version and of the comparison of two versions are the ones of SubVulpes. An id or a version that the Workshop refuses gives a warning.
- An option has the types and the limits of a setting of a SubVulpes plugin (`bool` is `flag`, `number` is `float`), so the panel of a server can show both in one list.
- The host never writes to the folder of a mod. It works out the records in memory, because a mod, a plugin and a bundle of the Workshop have a hash for each file.
- `library=true` is for a mod that only helps other mods. It loads when another mod needs it (`docs/pack.md`, A library).
- `unsafe_limits=true` takes the limits of play away, for a joke mod. The owner of the server must agree with `allow_unsafe_limits=true`. `docs/mod-keys.md` (section 1) has the rules.
- `min_api` goes away. The host finds the needs of a mod from the keys that it uses.
- `format=2` is the format of this design. A mod with no `format` is of version 1, the format of today.
- The owner of a server sets the values in `overrosa/mod_options.ini`, outside the folder of the mod: a section `[<mod id>]` with one `<option>=<value>` on each line. A server with its own store gives the same list in `HostConfig.mod_options`. A wrong value is a warning, and the option keeps its default. A new value counts from the next start of the server.
- `[option.<name>]` declares an option: `title`, `kind`, `default`, `min`, `max`, `choices`, `side`. The owner of the server sets an option with `side=server`. The player sets one with `side=player`, and it never changes the simulation.
- `CREDITS.txt`, `LICENSE.txt`, `README.md`, `icon.png` and `preview.png` are allowed files of a mod.
- `text/<language>.ini` holds the texts, for example `item.nail_gun.title=Pistola de Pregos`. The fallback is `pt-BR`, then `pt`, then the text in the record.

## 4. The record types

"Vanilla" says if a mod with only this type can keep a client of the original game. Today each file of `content/` refuses that client. In this design the types and keys in use decide.

### The structure

| Type | What it does | Vanilla |
| --- | --- | --- |
| `patch` | Changes or removes a thing of the base, of the map or of another mod | By the keys |
| `tag` | Adds things of others to a group | Yes |
| `alias` | Gives an old name to a renamed thing | Yes |

### Things

| Type | State | New in this design |
| --- | --- | --- |
| `item` | Built | The parts of section 5, `hold_type`, `pocket`, `keep_on_round_end`, `icon`, more than one attachment |
| `vehicle` | Built | Gears, torque, steering, brakes, grip, springs, health, seats with roles, `drive.kind=helicopter`, colors, `camera` |
| `prop` | Built, with the parts `door.` and `container.` | The other parts, a material, the physics keys, `keep_on_round_end` |
| `body` | Built | Speed, jump, health and damage of each body part, looks for sale |
| `bullet` | Copied in each gun today | Damage by body part, stun, bleeding, penetration, ricochet, gravity, `lifetime`, model, trail. A rocket or a nail is a slow bullet with a model |
| `joint` | New | A rope, a hinge or a weld between two points. It serves a tow truck and a grapple |

### What happens

| Type | State | Contents |
| --- | --- | --- |
| `action` | New | `action=` heal, damage, blast, melee, throw, launch, give, take, money, open, lock, spawn, remove, wait, menu, teleport, message, freeze, attach, detach, trigger, set_state, set_value, event. Section 5 has the rules. Also `cooldown`, `title`, `price`, `consume`, `target`, `condition`, `next`, `effect` |
| `value` | New | A number, a text or true/false that the mod keeps: a fare, a wave, a score |

`action=event` gives the action to a server script. So the data has a way out for each case that it cannot say.

### Look and sound

| Type | State | New in this design |
| --- | --- | --- |
| `effect` | Built, with ranges, values over the life, shapes, frames, collision, trails, `shading`, `outline`, `soft_edge` and `random_effects` | Light, `loop`, `stop_effect`, `condition`, `map.<key>` |
| `sound` | New | More than one file, `min_distance`, `max_distance`, `max_instances`, category (world, voice, music, ui), long sounds |
| `material` | New | Class (metal, wood, glass and others), friction, scale, penetration, transparency, `step_effect`, `hit_effect`, `skid_effect` |
| `fluid` | New | Water, oil or lava: density, drag, color, damage, sounds. See section 9 |
| `sky` | Built: the date, the place on the Earth, the moon and the light of the night. Not the fog and the colors | The same |
| `weather` | New | Rain or snow, the change of friction |
| `animation` | New | A clip or a pose on a human, an item or a prop, with a mask and marks |

### The map

A record of a mod and a record in the file of a map, a building or a block have the same keys (S5b of `modular.md`). The record names a thing of the map by its file and place, for example `overrosa:gunshop@147,261`. These names do not repeat in the base map (39 buildings, 54 crossings, 84 streets).

| Type | Contents | Vanilla |
| --- | --- | --- |
| `street`, `crossing`, `tiles` | Roads, lights and the ground pieces | No |
| `placement` | Built, but not the npc. A parked car, a prop, an item, an npc (`entity=`) | By the object |
| `light` | Built. A light with no thing | No |
| `spawn_point` | Built, but not the team. A named place for a player, a team, a vehicle, an item or a script | Yes |
| `location` | Built, but not the `fluid`. A place with a name. Its rules: a status, no weapons, `enter_effect`, `enter_action`, `leave_effect`, `leave_action`. Its building: a new one, another one in the same place, or none | Yes, but not with a building |
| `traffic` | The number of cars and the weight of each type | Yes |
| `track` | The rails and the stops | No |
| `terrain` | Reserved for hills, see section 8 | No |

### Rules and people

| Type | Contents | Vanilla |
| --- | --- | --- |
| `shop` | Section 6 | Yes, with base things |
| `rules` | Times, taxes, limits, respawn, damage scales, gravity, ranges of chat and voice | By the key |
| `mode` | A game mode: teams, score, `win_condition`, `lose_condition`, next map, which native parts run | Yes |
| `team` | Name, color, logo, base, phone, start gear | In part |
| `mission` | Objectives, reward, chance, text, guards | In part |
| `loadout` | A list of gear for a spawn, a team or a bot | Yes |
| `npc` | Body, gear, health, sight, accuracy, mood, `dialog`, team, `behavior` (stay, follow, chase, guard, patrol) | Yes, with base looks |

### The screen

A vanilla client ignores these types.

| Type | Contents |
| --- | --- |
| `menu` | Title, rows, prices, fields, pages. The answer is an action or a request to a script |
| `hud` | Text, bar, picture, ring, compass, crosshair, map. `hide=` takes a part of the base HUD away |
| `page` | Pictures and tables: a scoreboard, a newspaper, a sign in the world |
| `input` | Built. A new key in the tab Mods of Keybindings. Keys: `title`, `key`, `condition`, `press_action`, `release_action`, `press_effect`, `release_effect`. The server gets the press with no script |
| `camera` | First person, third person, fixed, zoom |
| `channel`, `voice` | Who hears a text or a voice, colors, filters (radio, phone) |
| `font` | Letters of a mod |

## 5. The parts and the events

| Part | For | Replaces the fixed type of today |
| --- | --- | --- |
| `gun.` | Fire modes, burst, pellets, spread, recoil, reload time, zoom, bullet, a magazine inside the gun | AK-47 to Magnum |
| `mount.<name>.` | A place that accepts a magazine, a sight or a silencer (`mount.sight.accepts`) | The magazine rule |
| `attachment.` | What an attachment changes on its gun: `attachment.gun.zoom=8`, `attachment.fire_effect=quiet_shot` | Nothing, new |
| `container.` | Slots, what it accepts, the lock | Briefcase |
| `phone.` | Number | Phone |
| `key.` | What it unlocks | Key |
| `money.` | Value and stack | Cash |
| `door.` | Hinge, angle, direction, speed, spring, lock | Nothing. The item Door stays as it is |
| `seat.<name>.` | Place, role, pose | Seat 0 is the driver |
| `drive.`, `wheel.`, `rotor.`, `fuel.`, `tow.` | The engine and what it moves | Tests of the vehicle type |
| `light.<name>.` | `attach_point`, color, range, when it is on | Nothing, new |
| `loop.<state>=` | The sounds (later also effects) that go on while a state is true: engine, siren, fire | The engine sound by type |
| `part.<name>.` | A model on a point or a bone: a hat, a scope, a rotor | Nothing, new |
| `clip.<state>=` | An animation for a state | The one clip `idle` |
| `point.<name>=` | A named place | Built for items |
| `script.<name>=` | A behavior of a script library, with its values | Nothing, new |

The base types get the same parts from their C tables. So the base game and a mod use one path in the code.

The events are one list for each kind of thing, in one table. `docs/mod-keys.md` (section 5) has it.

`hit` serves each hit that has no more exact event on the thing. With `hit` and `hit_wall`, a wall runs only `hit_wall`. A vehicle is `hit_vehicle` in all its pieces, also the glass and the tires.

### Who an action changes

Each action knows three things: the **user** (who caused it), **self** (the thing that has the event) and **other** (what it hit). The user of a bullet is the shooter, the user of a shop is the buyer, and the user of a zone is who entered.

| `target=` | Meaning |
| --- | --- |
| `user`, `self`, `other` | As above |
| `aim` | What the user looks at, up to `range` |
| `owner` | The owner of self |
| `owned` | Each thing that the user owns. `entity=c4` keeps only one type |
| `nearby` | All in `radius` |
| `team`, `all` | The team of the user, or everybody |

For a key of `type=input`, self is the vehicle of the user, or the item in the hands on foot. A mode has no user, so its actions name a target.

With no `target`, the action changes the obvious one: `heal`, `give`, `money`, `menu`, `message` and `freeze` take the user, `remove`, `open`, `lock` and `set_state` take self, and `damage` and `attach` take other. `condition=` can test the target.

A thing gets an owner when a player buys it, throws it or spawns it. `max_per_owner=4` keeps at most 4 in the world, and the oldest one goes away.

### An action works or fails

- An action that changes nothing fails: a heal of a human with full health, a spawn with no free place, a script that returns `false`.
- The price, the `consume` and the `cooldown` count only when the action works. This is true in a shop, in a menu, for a key and for an item.
- `effect` and `message` show only when the action works. `message` is a text on the screen of the target.
- `remove` is silent: it does not start `destroy`. A blast damages each thing that has `health`, so one charge can set off the next one.
- `next` runs only when the action works. `fail_action` and `fail_effect` run when it fails.

### An action that waits

```ini
[use_medkit]
type=action
action=wait
time=4s
cancel_events=hurt, move, unequip
cancel_effect=medkit_stop
next=heal_me
```

- `cancel_events` stops the wait, and `next` does not run.
- `end_condition=<condition>` waits for a condition in place of a time. With both, the first one ends the wait.
- In a wait, `target` has no use. The action in `next` finds its own target when the wait ends.
- The wait belongs to self. A grenade keeps its fuse when it flies, falls or goes to a pocket. The wait ends with the thing. The one exception is `destroy_action`: its wait goes on at the last place of the thing, so a second blast can come later.
- One thing runs the same wait only one time. A second press does not start a second fuse.
- A looped `effect` of a wait ends with the wait.

### An item with no use left

`ammo=3` gives an item three uses, and `consume=true` of an action takes one. With no use left the item goes away, as the bandage of the game. `keep_when_empty=true` keeps it: it stays in the inventory with a red 0, and an action with `consume` fails. `action=refill` gives uses back, for example from a station or from another item.

### A status: a change of a player for some time

```ini
[poison]
type=status
title=Poisoned
icon=poison
duration=20s
walk_scale=0.7
tick_delay=2s
tick_action=poison_damage

[bite]
type=action
action=add_status
status=poison
target=other

[cure]
type=action
action=remove_status
status=poison
```

- The player sees a row of pictures at the bottom left, above the health. The status that ends first is at the front, and it blinks in the last 5 seconds. The row has up to 8 pictures and then the number of the others, such as `+5`. The key `J` opens a list with the names and the times (`45s`, `5m 20s`, `2h 10m`, `3d 4h`). A page has 64 statuses. With more, `Page Up` and `Page Down` turn the page.
- A status with no `duration` shows `∞` in place of the time, and it stays until an action takes it away.
- A status has no key for damage. The events `start`, `tick` and `end` run an action. In that action the user, `self` and `other` are the player that has the status. So `action=damage` with no `target` hurts that player.
- `end_action` runs each time that the status goes away: the time is over, an action took it away, or the player died. A new round, or a body that goes away, takes a status with no event.
- `stacking` says what a second dose does. `duration` in `action=add_status` counts in place of the time of the status, so one status has a weak and a strong dose.
- `condition=!status.poison` asks for a status. So an immunity is a status with no effect, and a condition in the action that gives the poison.
- Two statuses multiply their scales. A burn with `walk_scale=0.5` and a poison with `walk_scale=0.5` give a quarter of the speed.
- `keep_on_death=true` keeps the status for the next body of the player, and its time goes on.
- `keep_on_round_end=true` takes the status to the next round. The time stops until the player has a new body.
- A player that leaves the game leaves the body in the world, with its statuses, for one minute. A player that comes back in that time has the same body, so every status is still there. `keep_on_disconnect=true` is for a player that comes back when the body is gone. The status then waits for the account, and its time stops.
- Each key is for one cause. A status that must stay when a player leaves, and the round ends in that time, needs `keep_on_disconnect` and `keep_on_round_end`. A body that dies while its player is away needs `keep_on_death` too. A restart of the server ends every status.
- A status is for a player. A burning car or a wet item is a state, not a status. The strength of a status and a change of the aim can come later.

### The states of a thing

A state is a name that is on or off: `engine`, `open`, `locked`, `brake`, or one of the mod, such as `siren`. One action writes it, and the sounds, the effects, the lights and the parts read it. Built on 2026-12-31 (`mod_states.c`, `entity_states.c`, `thing_looks.c`), with the example `examples/lights`.

```ini
[police_car]
type=vehicle
parent=overrosa:beamer
state.siren=off
loop.siren=siren_sound
light.red.condition=state.siren

[siren_key]
type=input
title=Toggle Siren
key=H
condition=driver
press_action=switch_siren

[switch_siren]
type=action
action=set_state
state=siren
value=toggle
```

`value=` is `on`, `off` or `toggle`. The server keeps the states and sends them, so all players see the same siren.

### The values of a mod

```ini
[fare]
type=value
kind=number
scope=player
default=0
visible_to=player
save=none
```

| Key | Values |
| --- | --- |
| `scope` | `player`, `team`, `mode` or `server`: who has a value of its own |
| `visible_to` | `none`, `player`, `team` or `all`: which clients get it |
| `save` | `none`, `round`, `account` or `server`: how long it stays |

- An action changes it: `action=set_value` with `value.fare=0` or `value.fare+=5`.
- The keys `location`, `destination`, `price` and `amount` of an action can read one: `destination={value.last_gate}`. The server checks it.
- A condition reads `value.fare`. A text of a HUD, a menu or a page reads `{value.fare}`, and also `{option.<name>}` and `{player.name}`.
- For the scripts it is `mod.state.<name>` (`modular.md`, section 8, point 4). So the data and the scripts share one store and one packet.

### Containers

- `container.slots=6` makes a bag of an item. The load key puts the item of the other hand in it. The screen lists what is in the open container of the right hand: the mouse wheel selects an item, and the load key takes it to the empty left hand. With the key for the other hand, the load key takes the last item out. The text under the name shows the used slots (`+3/6`) or `+locked`.
- The common rules have a key of their own: `accepts`, `rejects`, `max_mass` and `max_item_length`. `container.condition` does each other case: `container.condition=other.empty` takes only empty magazines, and `other.mass<2kg, user.on_foot` has two rules.
- A container can hold a container. At most four sit one in the other, and none goes into itself. `container.nesting=empty` lets a bag go into another bag only when it is empty.
- `container.requires_open=true` gives it a lid: the use key opens and closes it, and `container.open_model` is its look. `container.locked=true` starts it locked, and `action=lock` with `value=toggle` changes that. A lock closes the lid.
- `action=lock` and `action=open` with `target=user` change the container in the hands of the player. So an item with `use_action` can open a container with no key, such as a lock pick.
- The event `locked` starts when a player tries to open a locked container, or to put an item in it: `locked_effect` is the sound of the handle.
- The events `store` and `retrieve` belong to the container and to the item. When the container goes away, its items fall to the ground.
- The briefcase of the game keeps its own rules.

### Phones, keys and money

- `phone.number=4821` makes a phone of an item. With 0 each phone gets a number of its own, and the player reads it on the screen while the phone is idle. A phone of a mod and a phone of the game call each other. The numbers with four equal digits belong to the teams, so no phone gets one of them by itself. The event `ring` starts for each ring of a phone that someone calls, and `dial` for each digit. `ring_effect` takes the place of the ring of the game, and `dial_effect` the place of the sound of the digits.
- `key.unlocks=safe, #garage` makes a key. The key names what it opens, so a mod can make a key for the safe of another mod. Hold the container in one hand and use the key in the other hand. A player that drives with the key can start each vehicle of the list. The word `owned` is the one vehicle that the key came with, and the key of the game has only this word.
- `money.value=50` makes money of an item, and `money.max_stack_size=20` lets one item hold 20 pieces. The load key gives one piece of the right hand to the left hand. With the key for the other hand, it gives all the pieces of the left hand to the right hand. The bank takes the whole stack.
- The bills of the game keep their own rules, because one item holds bills of more than one value. A patch cannot give them `money.value`.

### Guns, magazines and attachments

- A thing fits when one of the two sides says so: `fits_in` on the magazine, or `accepts` on the mount. So a later mod can add a magazine to an old gun with no patch. `fits_mount=sight` names the mount, and with no value it is the magazine.
- A gun can hold its own ammo: `gun.ammo_source=internal`, `gun.capacity=6`, `gun.ammo_item=shells`. `gun.reload_count=1` loads one at a time, and `gun.reload_cancel=fire` lets a shot stop the load.
- `gun.spread` is a part of the way of the bullet, so two bullets with other speeds have the same cone. The game itself adds a random speed, and its six guns have the values that give the same result.
- One item goes on one mount, and an item has up to 8 mounts with the magazine. The load key puts the item of the other hand on the first free mount that takes it. With an empty hand it takes the magazine first, and then the attachment that went on last. `mount.<name>.locked=true` stops that.
- An attachment has no attachments of its own now. The keys do not change when it gets them.
- `gun.bullet_speed` changes the speed of the bullet for this gun only. `gun.zoom_overlay` is the picture over the screen while the player aims.
- The `attachment.` part changes the gun and not the scope. A `gun.` key on a scope makes the scope a gun. For all the attachments of one gun, `=` counts first, then `*=`, `+=` and `-=`. So the order in which a player puts them on changes nothing.
- `action=detach` with `mount=sight` gives the attachment back to the player.
- `action=attach` with `mount=sight` puts self on that mount of the thing in the hands. With no `mount` (not built) it fixes self to the thing that it hit, with a `joint`. So C4 stays on a car that moves.
- `action=trigger` with `event=<name>` starts an event of other things. A detonator is `target=owned`, `entity=c4`, `event=destroy`.

## 6. A new shop

This is the shop that the owner asked for. It needs no map file.

```ini
[toy_store]
type=shop
title=Toy Store
location=overrosa:bar1@169,82, toy_shop.counter
buy_list=toy_blaster, toy_darts
sell_list=toy_blaster
price.toy_blaster=60
sell_price.toy_blaster=20
stock.toy_blaster=5
restock_time=1h
buy_effect=cash_sound
```

- The place after `@` can stay out when the building stands once in the city, as `overrosa:hospital0` does.
- The names are the view of the player: `buy_list` is what the player buys, and `sell_list` is what the player sells to the shop (owner, 2026-12-28). `sell_price.<name>` is what the player gets. With no key it is half of the price.
- `location` is a list, so one shop stands in many places, on the map of the game and on a new map. Each entry is one of these: a building by its file and place (`overrosa:bar1@169,82`, `my_map:mall@10,20`), the label of a building (`restaurant`: each building with this label, on any map), a named point in a building (`restaurant.counter`), a prop, a zone, a spawn point or an `npc` (not built). So a vending machine and a street seller are shops too. When two places meet, the prop wins, then the point, then the smaller ground. The console says it when another shop hides a shop at the same place. Two shops with their own `open_hours` or `condition` can share a place. A player is at a prop within its `use_distance`, and at a point within 2 meters. A shop with no place on the map does not open, and the console says it.
- `condition` says who can use the shop, as in an action. `open_hours` counts only in the world mode, because the other modes have no hour. A shop that is closed or not allowed shows no menu.
- `buy_list` takes items, vehicles, props, npcs, looks, actions and tags. A vehicle or a prop appears in front of the buyer, and with no room the buyer pays nothing. `delivery_spawn` names the spawn point where it appears. An npc and a look are not built. `shop=<name>` in an item stays as the short form. `shop=overrosa:guns` is each gun store of the game.
- The shop of a mod lives in a table of its own. The list of buildings of the city does not change, so the numbers of the missions and the plugins stay.
- The rows and the tabs go in pages of 10. The limit of 16 rows goes away, and the keys 1 to 0 are the only buy keys.
- A player can sell only an item that the player carries, and not a container with things in it. The sale of a vehicle or a prop is not built.
- `stock.<name>` is for the whole shop, and `buy_limit` is for one player in one shop. With no `buy_limit` a player has the limits of the game: 10 items and 3 vehicles in a round.
- `buy_effect` is the look of a purchase, and `buy_action` runs an action after it. `sell_effect` and `sell_action` do the same for a sale.
- A shop of a mod in a building of a game shop takes its place, for a client with OverRosa. A vanilla client keeps the menu of the game there. It plays on the server and does not see a new shop. A shop with an item of a mod needs an OverRosa client, as today.

### Tabs and buttons that do something (owner, 2026-12-24)

```ini
[clinic]
type=shop
title=Clinic
location=overrosa:hospital0
tab.items=overrosa:bandage
tab.services=heal_me, call_taxi

[heal_me]
type=action
title=Heal
price=200
action=heal
amount=100

[call_taxi]
type=action
title=Call a Taxi
price=50
action=event
event=taxi_called
```

- `tab.<name>` holds rows in place of `buy_list`. The shop opens with a list of its tabs, as the menu of a base does, and a tab has the keys 1 to 0 for its rows. A shop with only one tab, or with `buy_list`, opens at its rows.
- The title of a tab is its name with capital letters: `tab.first_aid` is `First Aid`. The texts of the mod can change it later (step 8).
- Not built: a patch adds a tab to a shop of the base game: `patch=overrosa:gunshop@147,261` and `tab.toys=...`. So the things of a mod do not mix with the rows of the game.
- A row is a thing or an **action**. An action in a shop needs `title`, and `price` can be 0. `action=heal` and the others need no script. `action=event` (not built) calls the server script of the mod with the player, the shop and the row.
- The server decides. The client sends the number of the button only. The server checks that the player is in the shop, that the row exists and that the money is enough. It takes the money only when the action works (section 5).
- A vanilla client gets the plain list of the base things of a base shop, at most 16. It sees no tab and no action.

Built on 2026-12-28 (`shop_records.c`, `shop_catalog.c`, `map_places.c`, `shops.c`), with the example `examples/shops`. The research and the choices are in `modular.md` (S14). A shop of the game with more than 10 rows keeps its second column.

## 7. From the files to the game

Before this design both sides read the same files and counted the records. One record that an old client dropped moved the number of each later record. Points 1 to 4 are built (`mod_resolve.c` and `mod_build.c`), and `modular.md` (S14) has the form of the file:

1. The host reads all mods, sorts them, and applies options, conditions, patches and `parent=`.
2. It checks each value again after the patches.
3. It gives each record its number.
4. It sends one file, `records.ini`, with the flat records, the numbers and the shared keys only. A client that does not know a key keeps the number.
5. It writes a report: which mod changed which key, and each conflict. `overrosa_pack` prints it (`changed: ...`).

One table in C describes each key: type, unit, limits, default, side, field of the game, first version and a line of text. The reader, `overrosa_pack`, the docs, a later editor and the names of both script APIs use this table. A new key is one row.

Three tests in the CI keep the design complete:

1. Each field of a game record has a key, or a written reason in a list.
2. Each key changes something in the game record. A key that does nothing fails.
3. The number of tests of a fixed type in the code (`type == ITEM_PHONE`) can only go down.

### New packets

All of them are OverRosa packets. The vanilla packets do not change. Each layout goes to the owner before it is built.

| Packet | Use |
| --- | --- |
| Play | One effect or sound at a place or on a thing, with a seed |
| Loop state | A sound or an effect that runs until the server stops it |
| Part state | Lights, horn, doors, animations and parts of a thing |
| Thing state | Color, visibility, scale and glow of one entity |
| World state | Sky, weather, hour, rules that the client needs |
| Mission (built, 0x79) | A mission of the player: the place, the reward, the time and the progress of each objective |
| Team (built, 0x78) | The middle of a base with no building and the price of a new share |
| Shop rows (built, 0x77) | The rows of a shop that differ from the records file: the stock, the price and the limit of the player |
| Script state, event, request | The packets of section 8 of `modular.md`. Menus and `input` use them too |
| Block edit | A change of a block, for building and for broken walls |

## 8. Hills, ramps and heights (later)

The owner wants a map with hills, ramps and buildings at different heights. The format is ready for it from the first day:

- A position with two numbers is on the ground (`position=x, z`), and with `location` it is on the floor of that place. So a thing of today stands on a hill later. Three numbers are an exact height.
- The records in a map file have the same keys, so the rule is the same there.
- A building and a crossing have a height above the ground. The engine accepts only 0 until the work is done, and it says so. It never ignores the value.
- Scripts ask `map.ground(x, z)`. No script writes 24.

The code has a street ramp that never runs (`src/game/city.c`). The main limit is the pool of 8192 map sectors, because the flat ground alone takes 3968.

## 9. New parts of the engine, for example water

A mod cannot bring C code. So a thing that the physics does not know, such as water, needs one piece of work in the engine. After that, each mod can use it with data. The rule for such a piece:

1. The engine gets the general mechanism in C, not one special case. For water it is a fluid with a density, not "the lake".
2. A record type gives the numbers. A part or a location puts it in the world.
3. The things that exist react with their own events: `enter_action`, `enter_effect`.
4. The server decides. The client draws it, and later predicts it.
5. The scripts can read it and change it.

```ini
[water]
type=fluid
density=1
drag=0.05
color=0.1, 0.3, 0.4, 0.6
enter_effect=splash
loop.inside=underwater

[lake]
type=location
fluid=water
position=720, 1040
size=80, 6, 60

[lava]
type=fluid
parent=water
density=3
damage=20
color=1, 0.3, 0, 1
```

What the code gives today:

- The search found no water, swimming or lift in the code of the game.
- The gravity acts on each particle of a vehicle or a prop (`src/game/particles.c`) and on each bone of a human (`src/game/humans.c`). The lift of a fluid can act on the same points. So a light prop floats, a car sinks, and a boat is a vehicle whose shape floats.
- The landscape is a height map with lower ground. So a valley of section 8 can hold a lake.

The work, in order: the lift and the drag for props and vehicles, then items and bullets, then the human (swim, air, drown), then the surface, the color under water and the sounds, then `drive.kind=boat`. A flat surface comes first. Waves, a river with a current and a flood that rises are keys for later (`wave`, `flow`, and a height that a script moves).

A client of the original game does not see the water, so a mod with a fluid needs the OverRosa client.

The same rule serves a wing (`drive.kind=plane`), fire that spreads, wind, ladders and a wall that breaks.

## 10. The scripts

The language, the sandbox and the process of its own stay as in section 8 of `modular.md`. What changes:

**The server (`sv`).** The API of SubVulpes stays the base, with its names. These parts are missing there:

| New part | What it gives |
| --- | --- |
| Types by name | Create, sell, price and tune a thing of a mod: `"demo:rifle"` |
| `sv.scene` | The HUD, texts, markers, tags, looks, sounds, effects, camera and sky. The host has most of these calls today, and no script reaches them |
| Decisions | Before a spawn, a pickup, a purchase, a vehicle entry and a team change |
| `sv.damage`, `sv.shoot`, `sv.blast` | With the attacker. The damage event gets the bone and the weapon |
| `sv.map` | Locations, spawns, points, `ground` |
| `sv.mode` | Score, teams, winner, next round. The native round can stop |
| `sv.menu` | Opens a `menu`, gets the answer |
| `entity.data` | Free data that ends with the entity |

**The client (`cl`).** 13 of 17 things that a server cannot do well alone are records in this design (`hud`, `menu`, `input`, `camera`, `loop.` and others). A script is needed for a screen that changes in each frame, the preview of a thing before it is placed, new movement with no delay, and smooth things that a script moves.

| Module | What it does | Capability |
| --- | --- | --- |
| `mod` | State, events, timers, records, services between mods, `mod.simulate` | none, and `simulation` for `mod.simulate` |
| `cl.read` | The world that this client knows, with the names of `sv.read` | none |
| `cl.draw`, `cl.draw3d`, `cl.hud`, `cl.map` | The screen, lines in the world, marks | `hud` |
| `cl.sound`, `cl.effect` | Play, change, stop | `sound`, none |
| `cl.input`, `cl.menu` | Declared keys, windows of the mod | `input`, `menu` |
| `cl.camera`, `cl.screen` | View, zoom, shake, tint | `camera` |
| `cl.prop`, `cl.look` | Models that only this player sees, the look of a thing | `visuals` |
| `cl.storage` | A very small store on the PC of the player | `storage` |
| `cl.send`, `cl.text`, `cl.option` | Request, language, options | none |

Rules for the safety of the player:

- **No wallhack from the API.** Each client gets the money, the pockets, the missions and the place of every player. `cl.read` hides what the own human cannot know.
- **No write of the aim or the buttons, no raw keyboard, no text of the chat, no file, no address.** These calls do not exist.
- **A mod can take the whole screen** (owner, 2026-12-24). It can hide or replace each part of the base HUD, also the health and the crosshair, and make the game look like another game. It names the parts in `hide=`.
- **Three things stay outside a mod:** Escape with the pause menu, the button to leave the server, and the consent screen. So a player can always leave. A menu, a camera or a lock of a mod ends with Escape, and the mod waits 2 seconds before it can open again.
- **The small store (`cl.storage`) is very limited** (owner, 2026-12-24). It has 16 names and 4 KB for one mod on one server. Only that mod on that server reads it, so two servers cannot compare what they know of a player. It holds numbers and short texts, never a file. The page Mods shows it and deletes it. A server may use it to know a player again.
- **A window of a mod shows the name of the mod.** A password field does not exist.
- **Two machines for each mod.** The ticks of the client run on a thread beside the draw, and one Lua machine belongs to one thread. `mod.simulate` gets its own machine.

**Tools for the author:** a definition file for the Lua language server, reload on save on a local server, a table with the cost of each mod, and `--check` in the pack tool.

## 11. Order of the work

| Step | Work | Size |
| --- | --- | --- |
| 0 | The bugs of section 14 | S to M |
| 1 (built) | The table of keys, one reader, the three tests, `overrosa:<name>` for all base things, the final names of the keys | L |
| 2 (built) | `requires`, `patch`, `tag`, `parent=`, the options, the file with the flat records and their numbers, and the items, the bullets and the vehicles of the game as a parent and as the target of a patch. The owner of a server sets the options in `overrosa/mod_options.ini` | L |
| 3 (parts 1 to 3 built) | Five parts. 1 (built 2026-12-26): `gun.` and `bullet`, with no test of a fixed gun in the simulation. 2 (built 2026-12-26): `action` and `<event>_action`, with heal, damage, blast, give, take, money, spawn, remove, launch, wait, message and refill. The other actions come with the part that they need. 3 (built 2026-12-26): `mount.` and `attachment.`, the zoom of a sight, `view_recoil`, attach and detach. 4: the phone, the key, the money, the briefcase and the door as parts. 5: `prop` | L |
| 4 (built) | The map patch. 1 (built 2026-12-28): `shop`. 2 (built 2026-12-28): `location` (first with the name `zone`), `spawn_point` and `placement`. 3 (built 2026-12-29): the key `building` of a location, one key `if` for the conditions of a section, and `overrosa_map`, the tool that lists the names of a map | M |
| 4b (built) | `team` (built 2026-12-29) and `mission` (built 2026-12-29). The five companies and the missions of the game become records, and a mod adds, changes or removes one. A team names its own places: the base, the room where a player joins, the parking and the start. So a new company needs no fixed name in the code. New companies need a change of the OverRosa packets and of the menus, because the original game knows only five | L |
| 5 (parts 1 to 3 built) | 1: `effect` in full. 2: `sound`, `loop.`, the music and the fights. 3 (built 2026-12-31): `state.`, `light.`, `part.`, effects in `loop.` and the packet of the states. Then `input`, the keys of a mod, moved here from step 8 (built 2026-12-31). 4: `material` | L |
| 5b | A small client script part: the events, a text on the screen and a sound. It tests the API early (owner, 2026-12-27). It is the first part of step 4 of section 8 in `modular.md` | M |
| 6 | SubVulpes takes the host and gets types by name, `sv.scene`, decisions, damage and `sv.map`. The work is in its own session | L |
| 7 | `mode`, `loadout`, `npc`, `animation`, `rules`, `traffic`, `sky`, `weather` | L |
| 8 | `hud`, `menu`, `camera`, `page`, and the languages | L |
| 9 | The rest of the client scripts (steps 4 to 7 of section 8 in `modular.md`), with the HUD and the menus of step 8 | L |
| 10 | New parts of the engine, one slice each: water and boats, hills, planes, tracks, walls that break, a change of the map in a session | L |

Step 1 comes first because each later type is then a set of rows in the table. The names of the keys change in step 1, while the only mod is the example. `docs/mod-keys.md` (section 10) has the old and the new names.

## 12. The test with 113 ideas

The list is in the notes of the audit (`work/research/mod_coverage`, not in the repository), with the missing pieces of each idea. An idea counts when each piece that it needs has a place in this design. This is a test on paper: no idea was built.

| Works after | Ideas | Total | Examples |
| --- | --- | --- | --- |
| Today | 10 | 10 | admin commands, a new sound for a base gun, a quiz in the chat |
| Step 5 | 1 | 11 | gun attachments |
| Step 6 | 41 | 52 | a shotgun, C4, a rocket launcher, clothes for one player, name tags, music |
| Step 7 | 21 | 73 | zombies, team deathmatch, a race, knives, emotes, a jetpack |
| Step 9 | 22 | 95 | a shop for any goods, jobs, a phone with apps, a minimap, crafting |
| Step 10 | 5 | 100 | a siren with lights, a tuning shop, a tow truck, fuel |

A step before 9 often gives a smaller version of a later idea, because many screens are records of step 8.

The other 13 ideas:

- **A place in the format, and new code of the engine (10).** A motorbike, a boat, a plane, a new train line, hills, building with blocks, broken walls, an elevator, a bot that finds its way in a building, and an animal with its own body. The names are reserved. Each one is a slice of its own.
- **Outside a mod (1).** A report to a web page. Only a plugin that the owner of the server installs may use the network.
- **Out on purpose (1).** A photo from the client. It can show private things.
- **No place yet (1).** The replay of a round.

## 13. Decisions of the owner (2026-12-24)

| # | Decision |
| --- | --- |
| 1 | `<event>_effect` is the look and `<event>_action` is what happens. One event can have both, and the client never decides a rule |
| 2 | The names of the keys change now (`fire_delay` to `gun.fire_delay`), with no old form. The only mod is the example |
| 3 | `requires` is one line with commas, as in SubVulpes |
| 4 | SubVulpes reads the names and limits from the same table. Its functions stay manual |
| 5 | Hills are a smooth height map. Buildings stay on cells |
| 6 | A script can keep a small store on the PC of the player, only with hard limits (section 10) |
| 7 | A mod can have full control of the screen when that is its intention (section 10) |
| 8 | A client script sees of other players only what the own human can see or hear. The server can open more |
| 9 | The keys use the words of other games: `action` and `target`, not `do` and `who` (section 2) |

## 14. Bugs that the audit found

"Checked" means that a second reading of the code confirmed the cause. "Fixed" means that the branch `audit-fixes` has the change (2026-12-24). The notes have about 60 more small points.

| # | Bug | State |
| --- | --- | --- |
| 1 | **Security.** A server sends a car type of 16 bits. The client reads outside its table of 512 types and copies the text into 64 bytes (`src/client/menu/player.c`, `car_name`) | Fixed |
| 2 | **Security.** The partner and the site of a mission, the building of a shop and the color of a car come from the server, and the client used them as an index with no check. The team of a mission is safe: the table has 32 places | Fixed |
| 3 | In a long shop, Enter, Escape, Backspace, Tab and Space buy the rows 11 to 15. The Done button leaves the screen with 16 rows | Fixed, with a test |
| 4 | A mod with a new block or material refuses each client that did not have it at the start (`src/client/setup/world_reload.c`) | Checked |
| 5 | A mod gun with the catalog number 12 or more has the wrong bullet on a client: the event has 4 bits | Fixed |
| 6 | `shop=<label>` drops the item in a local game (`src/common/item_records.c`) | Fixed. A local game also dropped the shop and the price of every local mod |
| 7 | The client does not count `conveniencestore1` as a shop, so the clothes shop is empty | Fixed, not seen in the game |
| 8 | One record that a client drops moves the numbers of the later records | Fixed. Each record has its number in the file (section 7) |
| 9 | A custom body with fewer than 8 points pushes a particle of another body when it dies. A custom car with fewer than 4 wheels can give a wrong number | Fixed. The last wheels of the car drive |
| 10 | An item of a mod is lost between two rounds | Fixed |
| 11 | Ammo above 255 shows a wrong number | The HUD shows at most 255, the limit of its packet |
| 12 | `CREDITS.txt` in a mod makes `overrosa_pack` report an error | Fixed |
| 13 | Bullet holes and casings fill their pool in a long round, and new effects stop | Fixed. An old mark gives its place |
| 14 | `point.muzzle` moves the flash and not the bullet. `client_param` does nothing | Checked for the bullet |
| 15 | The table of humans, objects and spectators is larger than some loops and packets (512, 1024, 255) | Fixed for the loops. The vanilla packets keep their limits |

## 15. Where the ideas come from

The notes of the audit have a link for each claim, and what went wrong in each game.

| Idea | Source |
| --- | --- |
| Things made of parts | [Minecraft Bedrock](https://learn.microsoft.com/en-us/minecraft/creator/documents/customcomponents) |
| A patch names the fields that it changes | [Cataclysm DDA](https://github.com/CleverRaven/Cataclysm-DDA/blob/master/doc/JSON/JSON_INHERITANCE.md), and the conflicts of [Bethesda records](https://tes5edit.github.io/docs/5-conflict-detection-and-resolution.html) |
| Tags that add up | [Minecraft tags](https://minecraft.wiki/w/Tag_(Java_Edition)), [Luanti groups](https://github.com/luanti-org/luanti/blob/master/doc/lua_api.md) |
| Dependencies give the order | [Factorio](https://lua-api.factorio.com/latest/auxiliary/data-lifecycle.html) |
| Options that make their own screen | [Content Patcher](https://github.com/Pathoschild/StardewMods/blob/develop/ContentPatcher/docs/author-guide/config.md) |
| One table that makes the docs and the tools | [Factorio JSON docs](https://lua-api.factorio.com/latest/auxiliary/json-docs-prototype.html) |
| Changes on top of a map | [Stripper:Source](https://www.bailopan.net/stripper/) |
| Effects with emitters, events and ranges | [Bedrock particles](https://learn.microsoft.com/en-us/minecraft/creator/reference/content/particlesreference/particlecomponentlist?view=minecraft-bedrock-stable), [Godot](https://docs.godotengine.org/en/stable/classes/class_particleprocessmaterial.html) |
| Height from the ground | [Minecraft structures](https://learn.microsoft.com/en-us/minecraft/creator/reference/content/worldgenreference/examples/jigsawjigsawstructures) |

Where OverRosa differs: most of these use nested data (JSON, XML). OverRosa keeps flat keys, because a message can name one line and the reader of a file that nobody trusts stays small.

## 16. What this design does not know yet

- The limits of the new keys are first values. A measurement decides them.
- The formats of menus, shops and rules have no study of other games yet. Each step makes that study before its layout.
- The cost of lights, of real fog and of many particles is not measured.
- The cars of the bots on a slope are not tested.
