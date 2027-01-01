# The keys of a mod

Status: the keys for `docs/mod-design.md` (2026-12-24). The owner accepted the names, so these are the names. The code reads a part of these keys today. [mod-keys-built.md](mod-keys-built.md) has the keys that this build reads, with their limits. The table in C is `src/common/mod_keys.h` with the rows of `src/common/*_records.c` and `src/common/mod_parts.c`.

How to read a table:

- `0..1` in the column Value is the limit of a number. The limits are first values, and a measurement can change them. `unsafe_limits=true` takes some of them away (section 1).
- "name" is a record of the mod, of another mod (`<mod id>:<name>`) or of the game (`overrosa:<name>`).
- "list" is more than one value with commas.
- A key with no default says so with **needed**.

## 1. `mod.ini`

| Key | Value | Meaning |
| --- | --- | --- |
| `id` | text, **needed** | The name of the mod for the program. It never changes. `overrosa` is reserved for the game. A mod with records has no space in its id |
| `name` | text, **needed** | The name that a player sees |
| `version` | `1.0.0`, **needed** | The version of the mod |
| `format` | `2`, **needed** | The version of the format of the files. A mod with no `format` does not load |
| `required` | true, false | `true`: a player needs this mod to join |
| `description`, `author`, `license`, `homepage` | text | For the page of the mod |
| `tags` | list | Words for a search |
| `requires` | list, `demo.guns 1.2, demo.lib` | Mods that must be there, with the lowest version of each. They load first. At most 8, the form of SubVulpes |
| `optional` | list, `demo.medkit 1.0` | Mods that load first when they are there |
| `conflicts` | list of mod ids | Mods that cannot run together with this one. The later mod stays out |
| `after` | list of mod ids | The order only |
| `capabilities` | list | What the scripts of the mod may use |
| `script_api` | `1` | The version of the script API |
| `library` | true, false | `true`: the mod only helps other mods. It loads when another mod names it in `requires` or `optional`. The player does not see it in the Mod Manager. The default is `false` |
| `unsafe_limits` | true, false | `true`: the mod can go past the limits of play. The default is `false` |

`unsafe_limits=true` is for a mod that wants a result that the game cannot promise, such as a joke gun that throws its owner out of the city.

- It opens the limits of recoil, push, mass, damage, spread, speed, engine power and the range of an action. `docs/mod-keys-built.md` marks these keys with "open".
- It also raises the cut of the final speed. A value can be large in both cases, and the game cuts what the thing gets:

  | What gets the speed | `false` | `true` |
  | --- | --- | --- |
  | A body, from the push of an action | 100 m/s | 600000 m/s |
  | A part of a body or a gun, from a bullet or a shot | 300 m/s | 600000 m/s |
  | A corner of a vehicle, from a bullet | 300 m/s | 6000 m/s |
  | The turn of a gun, from a shot | 100 radians for each tick | 1000 radians for each tick |

  Above 6000 m/s the simulation of a vehicle breaks, so this limit always stays.
- It does not open a count, a size of a text or a file, or a limit of an effect. A number that is not finite is always an error.
- The owner of a server must agree with `allow_unsafe_limits=true` in `overrosa/host.ini`. If not, the mod does not load. A local game needs only the key of the mod.
- The log has a warning for each value past its limit.

The options of the mod are also in `mod.ini`. Each one is a section `[option.<name>]`. A mod has at most 32 options, and `mod.ini` has at most 64 KB.

| Key | Value | Meaning |
| --- | --- | --- |
| `title`, `description` | text | What the owner or the player reads |
| `kind` | int, number, bool, text, choice, **needed** | The kind of value |
| `default` | a value, **needed** | The value at the start |
| `min`, `max` | number | The limits |
| `choices` | list | The values of `kind=choice` |
| `side` | server, player | Who sets it. An option of a player never changes the game |

The owner of a server sets the values in `overrosa/mod_options.ini`: a section `[<mod id>]`, and `<option>=<value>` on each line. A record uses an option with `$`: `price=$rifle_price`.

## 2. Keys of every record

| Key | Value | Meaning |
| --- | --- | --- |
| `type` | a type of this file, **needed** | What the section is |
| `title` | text, 31 letters | The name that a player sees |
| `description` | text, 256 letters | A longer text for a shop or a menu |
| `icon` | name of a texture | The picture in a shop, a menu or the HUD |
| `parent` | name | Copies a record of the same type, but not its `title`, `price`, `shop` and `template` |
| `template` | true, false | A template for other records. It is not a thing of the game |
| `tags` | list | The groups of the thing |
| `if` | condition | The section counts only when this is true: `option.in_shop`, `!option.in_shop`, `option.price>=700`, `mod.demo.guns`, `!mod.my.map`. The server decides it once, when it loads the mods |
| `x.<name>` | text | A value for the scripts of the mod. The engine only carries it |

`<event>_effect` and `<event>_action` work on each thing that has events. Section 5 has the events.

## 3. Types

### `type=patch`

A patch takes each key of the thing that it changes, with `=`, `*=`, `+=` and `-=`.

| Key | Value | Meaning |
| --- | --- | --- |
| `patch` | name, `#tag`, **needed** | The thing, or the group, that changes |
| `remove` | true, false | Takes the thing away. A thing of the game stays. Use `shop=none` for it |
| `if_missing` | error, skip | What to do when the thing does not exist. The default is `error` |

### `type=tag`

| Key | Value | Meaning |
| --- | --- | --- |
| `members` | list of names, **needed** | The things that go in the group |

### `type=alias`

| Key | Value | Meaning |
| --- | --- | --- |
| `replaced_by` | name, **needed** | The new name of the thing |

### `type=item`

| Key | Value | Meaning |
| --- | --- | --- |
| `mass` | kg, 0.001..1000, **needed** | The weight |
| `size` | 3 numbers, m, **needed** | Width, height, length |
| `model`, `texture` | name | The look |
| `hold_type` | rifle, pistol | How the hands hold it. Later: carry, case, phone, or an animation |
| `pocket` | gun, small, none | The pocket that takes it |
| `ammo` | 0..1000 | The rounds of a magazine, the rounds in a new gun of `gun.ammo_source=internal`, or the uses of the thing |
| `keep_when_empty` | true, false | The item stays with no use left. The default is no |
| `fits_in` | list of names or tags | The guns that take this magazine or attachment |
| `fits_mount` | name of a mount | The mount that it goes on. The default is `magazine` |
| `slot_size` | 1..64 | How many slots of a container it takes. The default is 1 |
| `price` | 0..1000000 | The price in each shop. A shop can have its own |
| `shop` | list of shops, none | The shops that sell it: `overrosa:guns`, `toy_store` |
| `health` | 1..1000000 | The damage that it takes before `destroy`. With no value nothing breaks it |
| `bounce`, `friction` | 0..2 | How it moves on the ground |
| `gravity` | -2..4 | 1 is the gravity of the game |
| `lifetime` | time | How long it stays on the ground. 0 is always |
| `max_per_owner`, `max_in_world` | 0..1000 | 0 is no limit. The oldest one goes away |
| `keep_on_round_end` | true, false | The item stays with the player after the round |
| `prompt` | text | The line that a player sees near the item or with it in the hands |
| `crosshair` | name of a texture, none | The mark on the screen |
| `camera` | name | The camera while the player holds it |

### `type=vehicle`

| Key | Value | Meaning |
| --- | --- | --- |
| `parent` | name, `overrosa:custom`, **needed** | The vehicle that it starts from |
| `mass` | kg, 1..20000 | The weight |
| `scale`, `size` | 3 numbers | Changes the size of a base body |
| `model`, `texture` | name | The look |
| `cabin`, `body` | number | The shape of the base game |
| `color.<name>` | color | A color that a buyer can select |
| `price`, `shop` | as an item | The sale |
| `traffic` | 0..100 | How often the traffic uses it. 0 is never |
| `health` | 1..1000000 | The damage before `destroy` |
| `impact_damage_scale` | 0..10 | How much a crash hurts it |
| `max_per_owner`, `max_in_world` | 0..1000 | As in an item |
| `keep_on_round_end` | true, false | The vehicle stays with the owner after the round |
| `camera` | name | The camera of the driver |
| `axle_front`, `axle_rear`, `axle_width`, `wheelbase` | m | The places of the wheels |
| `p<n>`, `b<n>`, `f<n>`, `t<n>`, `w<n>`, `s<n>`, `frame`, `state` | numbers | The shape of a custom body |

### `type=prop`

A thing of the world that is no vehicle and no item: a crate, a table, a door, a chest or a sign. Its body is a box. A body with its own points stays with `type=vehicle` and `parent=overrosa:custom`.

| Key | Value | Meaning |
| --- | --- | --- |
| `title` | text | The name that a player sees |
| `mass` | kg, 0.1..20000, **needed** without `static=true` | The weight |
| `size` | 3 numbers, 0.1..32 m, **needed** | The box: width, height, length |
| `model`, `texture`, `material` | name | The look, and the material for sounds and grip. Without a model the players see the box |
| `static` | true, false | It never moves |
| `health` | 1..1000000 | The damage before `destroy`. Without the key it does not break. A shot takes as much as from a vehicle: about 3 points for the M-16 |
| `prompt` | text | The line that a player sees near it. `{use_key}` becomes the use key of the player |
| `open_prompt`, `close_prompt` | text | The line of a door or a container that is closed (`open_prompt`) or open (`close_prompt`). The default is `prompt`, or else a line of the game such as `Press {use_key} to open door` |
| `locked_prompt` | text | The line of a locked door or container. The default is `Locked` |
| `use_distance` | 0.1..16 m | How near a player that looks at it must be. The default is 2 m |
| `price`, `shop` | as an item | The sale. A prop is in the car market of its label |
| `lifetime`, `max_per_owner`, `max_in_world` | as an item | The limits |
| `bounce`, `friction`, `gravity` | as an item | The physics |
| `keep_on_round_end` | true, false | The prop stays after the round |

### `type=body`

| Key | Value | Meaning |
| --- | --- | --- |
| `model` | name, **needed** | The model |
| `texture` | name | The picture |
| `applies_to` | human, item, prop | What the body is for |
| `group.<name>` | list | A group of parts with its variants |
| `default` | true, false | Each human that gets no other body has this one |
| `first_person` | list of parts | What the player sees of the own body |
| `hands` | follow, fit, none | How the hands go to an item |
| `hit_mode` | base, model, manual | Where the hit spheres come from |
| `hit<n>` | 0.05..0.75 m | The radius of the hit sphere of the bone `<n>`, for `hit_mode=manual` |
| `skinning` | linear, dual | How the skin bends |
| `shoulder` | 0..1 | The part of the turn of the arm that the shoulder follows |
| `scale` | 0.25..4 | The size |
| `health` | 1..1000 | The health at the start |
| `walk_scale`, `run_scale`, `jump_scale` | 0.25..3 | 1 is a human of the game |
| `damage_scale`, `damage_scale.<part>` | 0..100 | How much damage it takes. The parts are `head`, `torso`, `arm`, `leg` |
| `price`, `shop` | as an item | The sale of a look |

### `type=bullet`

| Key | Value | Meaning |
| --- | --- | --- |
| `mass` | kg, 0.0005..100000 | With the speed it gives the damage |
| `drag` | 0..0.1 | How the air slows it |
| `caliber`, `length` | m | The size |
| `damage_scale`, `damage_scale.<part>` | 0..100 | 1 is the damage of the game. The parts are `head`, `torso`, `arm`, `leg`, `vehicle` |
| `stun` | 0..100 | How long the target loses its balance: ticks for each point of damage. The default is 3, and the Magnum has 6 |
| `bleed_chance` | 0..1 | The chance that the target bleeds. With no value a harder hit bleeds more often |
| `push` | 0..1000 | The push on the target. 1 is normal. One hit gives the part at most 300 m/s |
| `penetration` | m, 0..1 | How deep it goes in a wall of a normal material |
| `ricochet_chance` | 0..1 | The chance that it jumps off a wall |
| `gravity` | -2..4 | 1 is the gravity of the game |
| `lifetime` | time, 0.1s..30s | The end of the flight |
| `model`, `texture` | name | A bullet that a player can see |
| `trail_effect` | effect | A loop that follows the bullet |

### `type=joint`

| Key | Value | Meaning |
| --- | --- | --- |
| `kind` | rope, hinge, weld, **needed** | How the two things hold together |
| `length` | m, 0..32 | The length of a rope |
| `stiffness`, `damping` | 0..0.25 | How hard the joint is |
| `break_force` | newtons, 0 is never | The force that breaks it |
| `min_angle`, `max_angle` | degrees | The limits of a hinge |
| `model`, `texture` | name | The look of a rope |

### `type=status`

A change of a player for some time: a poison, a burn, an adrenaline or a slower walk. An action gives it (`action=add_status`) and takes it away (`action=remove_status`).

| Key | Value | Meaning |
| --- | --- | --- |
| `title` | text | The name that the player sees |
| `icon` | texture | The picture that the player sees at the bottom left, above the health. Without the key it is a square with the first letter of the title |
| `duration` | time, up to `365d` | How long it stays. Without the key it stays until something takes it away |
| `stacking` | refresh, extend, ignore | What a second dose does. `refresh`: the longer time counts (the default). `extend`: the times add up. `ignore`: nothing |
| `max_duration` | time, up to `365d` | The longest time that `extend` can reach |
| `walk_scale`, `run_scale` | 0..10 | The speed on foot and of a run. Without `run_scale` it is `walk_scale` |
| `jump_scale` | 0..10 | The speed of a jump. 0 is no jump |
| `damage_scale`, `damage_scale.<part>` | 0..10 | The damage that the player receives. A part is `head`, `torso`, `arm` or `leg`, and its key counts in place of `damage_scale`. It does not change the bleeding |
| `tick_delay` | time | The time between two events `tick`. The default is 1 s |
| `screen_color` | 4 numbers, 0..1 | A color over the screen: red, green, blue, alpha |
| `keep_on_death` | true, false | The player keeps it after a death |
| `keep_on_round_end` | true, false | The player keeps it in the next round. The time stops until the player has a new body |
| `keep_on_disconnect` | true, false | A player that leaves and comes back with no body keeps it. The time stops while the player has no body |

A player has up to 256 statuses. With 256, the next one does not start, and the console of the server says it. The scales of all of them multiply, up to 10. All the mods together have up to 8192 records with `type=status`.

### `type=action`

Section 5 of `docs/mod-design.md` has the rules. These keys work with each action.

| Key | Value | Meaning |
| --- | --- | --- |
| `action` | see the next table, **needed** | What it does |
| `title` | text | The name of the action in a shop. An action with no title cannot be in a shop |
| `target` | user, self, other, aim, owner, owned, nearby, team, all | Who or what it changes |
| `condition` | condition | The action fails when this is not true |
| `price` | 0..1000000 | The money that it takes |
| `consume` | true, false | It takes one use of the item. With no use left the item goes away |
| `cooldown` | time | The time before the same user can run it again |
| `chance` | 0..1 | The chance that the action happens. The default is 1 |
| `repeat_count` | 1..1000 | How many times the action runs. The default is 1 |
| `repeat_delay` | time, 1 tick..60s | The time between two runs. The default is 1 s |
| `effect` | effect | What the player sees and hears when it works |
| `message` | text | A text on the screen of the target when it works, low in the middle |
| `next` | action | The action that runs after this one |
| `fail_action`, `fail_effect` | action, effect | What happens when it fails |
| `range` | m, 0..100 | How far `aim`, `melee` and `attach` reach |
| `radius` | m, 0.5..100 | How far `nearby` and `blast` reach |
| `field` | text, number, choice, toggle | In a menu, the row asks for a value |
| `field_min`, `field_max` | number | The limits of the value, or of its letters |
| `field_choices` | list | The values of `field=choice` |

| `action=` | Its keys | What it does |
| --- | --- | --- |
| `heal` | `amount`, `stop_bleeding`, `revive` | Gives health |
| `damage` | `damage`, `damage.<part>`, `bleed_chance`, `stun`, `push` | Hurts the target |
| `blast` | `radius`, `damage`, `push`, `stun` | Hurts and pushes each thing in the radius that has `health` |
| `melee` | `damage`, `damage.<part>`, `bleed_chance`, `stun`, `push`, `range`, `angle`, `delay` | A hit with the hand. `delay` is the time from the start to the hit |
| `throw` | `speed`, `spin` | Throws self |
| `launch` | `entity`, `speed`, `spread`, `count` | Makes a thing and sends it away |
| `refill` | `amount` | Gives uses back to an item, up to its `ammo`. With no `target` it is self |
| `give`, `take` | `entity`, `count` | Puts an item in the hands or takes it away |
| `money` | `amount` | Gives money. A number below 0 takes it |
| `open` | `value` | Opens or closes a door or a container |
| `lock` | `value` | Locks or unlocks it |
| `spawn` | `entity`, `count`, `location`, `seat`, `team` | Makes a thing in the world |
| `remove` | `entity` | Takes a thing out of the world. It does not start `destroy` |
| `wait` | `time`, `progress_text`, `end_condition`, `cancel_events`, `cancel_action`, `cancel_effect` | Waits before `next` |
| `menu` | `menu` | Opens a menu |
| `teleport` | `destination` | Moves a player on foot. It fails when no place is free |
| `message` | none | Shows only the `message` |
| `freeze` | `time` | The target cannot move |
| `add_status` | `status`, `duration` | Gives a status to a player. `duration` counts in place of the time of the status |
| `remove_status` | `status` | Takes a status away from a player. It fails when the player does not have it |
| `attach` | `mount`, `entity` | Puts self on a mount of the target. With `entity` it is a new item. For a player it is the thing in the hands |
| `attach` | `joint` | With no `mount`, fixes self to the thing that it hit. Not built |
| `detach` | `mount` | Gives an attachment back: to an empty hand, or to the ground. With no `target` it is a mount of self |
| `trigger` | `entity`, `event` | Starts an event of other things |
| `set_state` | `state`, `value` | Turns a state of the mod on or off. `value` is `on`, `off` or `toggle` |
| `set_value` | `value.<name>` | Changes a value of the mod |
| `event` | `event` | Calls the server script |

| Key | Value | Meaning |
| --- | --- | --- |
| `amount` | number | Health, money or uses |
| `stop_bleeding`, `revive` | true, false | More that a heal does |
| `damage`, `damage.<part>` | 0..10000 | Points of health |
| `bleed_chance` | 0..1 | The chance that the target bleeds |
| `stun` | 0..100 | As in a bullet |
| `push` | m/s, 0..100 | The speed that the target gets |
| `push_up` | m/s, 0..100 | More speed straight up, for a blast |
| `push.vehicle`, `push_up.vehicle` | m/s, 0..100 | The same for a vehicle, in place of `push` and `push_up`. The mass of the vehicle does not count |
| `ragdoll_time` | time, up to 1 minute | How long the body of a person is limp, also with no damage |
| `falloff` | 0..16 | How the force of a blast ends with the distance: 0 is full up to the radius, 1 is a straight line, 2 falls faster near the center |
| `wave_speed` | m/s, 0 or 1..10000, 343 | How fast a blast goes out. The usual speed is the one of sound. With 0 it is everywhere at once |
| `glass_range` | m, 0..4096 | How far away a blast breaks the windows of buildings and vehicles. With no key it is the `radius`, and 0 breaks none. Behind a wall it is half |
| `angle` | degrees, 0..360 | The width of a hit |
| `delay` | time | The time before the hit |
| `speed` | m/s, 0..1000 | The speed of a thing that leaves the hand |
| `spin` | turns each second, 0..20 | How it turns in the air |
| `spread` | 0..1 | How far the direction can change |
| `entity` | name | The thing that it makes, gives, takes or triggers |
| `count` | 1..100 | How many |
| `location` | list of places | Where the thing appears. It takes a free place of the list |
| `destination` | list of places | Where a teleport ends. It takes a free place of the list |
| `seat` | name of a seat | The user sits here after the spawn |
| `team` | name | The team of the new thing |
| `time` | time | How long |
| `status` | name | The status that it gives or takes away |
| `duration` | time | How long the status stays |
| `progress_text` | text | The user sees a bar with this text while the wait runs |
| `end_condition` | condition | Ends the wait |
| `cancel_events` | list of events | Stops the wait. `next` does not run |
| `cancel_action`, `cancel_effect` | action, effect | What happens when the wait stops |
| `menu` | name | The menu |
| `joint` | name | How it holds. The default is a weld |
| `mount` | name of a mount | The place of the attachment |
| `event` | name | The event to start |
| `state` | name | The state to change |
| `value` | on, off, toggle | The new state |
| `value.<name>` | value | The value to change, with `=`, `+=`, `-=` and `*=` |

### `type=value`

| Key | Value | Meaning |
| --- | --- | --- |
| `kind` | int, number, bool, text, **needed** | The kind of value |
| `default` | a value | The value at the start |
| `min`, `max` | number | The limits |
| `scope` | player, team, mode, server | Who has a value of its own |
| `visible_to` | none, player, team, all | The clients that get it. The default is `none` |
| `save` | none, round, account, server | How long it stays |

### `type=effect`

| Key | Value | Meaning |
| --- | --- | --- |
| `condition` | condition | The effect plays only when this is true: `material=metal`, `first_person` |
| `delay` | time or range, up to 1h | The time before the start |
| `attach_point` | name of a point, or 3 numbers | Where it starts |
| `follow` | true, false | It moves with the thing |
| `scale` | 0.01..100 | The size of the whole effect, with its `sub_effects` |
| `time_scale` | 0.01..100 | How fast the whole effect runs, with its `sub_effects`: 0.5 is slow motion, 2 is two times as fast |
| `condition` | condition | The effect plays only when this is true. It has one value: `height`, the distance to the ground, such as `height<3m` |
| `sound` | name of a sound record or of a file | What the player hears |
| `sound_volume` | 0..4 or range | The volume |
| `sound_pitch` | 0.25..4 or range | The pitch. `0.9..1.1` gives each sound another pitch |
| `texture` | name | A flat picture, or the paint of the model |
| `model` | list | A piece that flies and stays on the ground. With 2 to 8 names each piece takes one of them by chance |
| `count` | 0..64 | How many start at the same time |
| `rate` | 0.01..1000 | How many start in each second |
| `duration` | time, up to 1h | How long `rate` runs. With no key it is one second. In `loop.<state>` the state says how long |
| `lifetime` | time or range, up to 1h | How long each part stays |
| `size` | m, 0..1024, over the life | The largest side: `0 > 2m..3m > 0` |
| `color` | color, over the life | `#FFF6D0 > #FF7A1E > #3C3430`, or `1, 0.5, 0` |
| `alpha` | 0..1, over the life | 0 shows nothing. `1 > 0` goes away slowly |
| `glow` | true, false | It gives light to the picture. Black then shows nothing |
| `shading` | none, smooth, cartoon, flat | The light of the world on it. `cartoon` has a few steps. `flat` gives a whole picture one light, by its side of the cloud |
| `outline`, `outline_color` | m, color | A line around it |
| `soft_edge` | m, 0..16 | How far from a wall it starts to go away |
| `facing` | camera, velocity, surface, up | The direction of the part. `surface` lies flat on the ground or on a wall |
| `stretch` | seconds, 0..10 | Makes it longer with its speed |
| `frames`, `frame_rate`, `frame_blend` | columns, rows, 0.1..60, true, false | A texture with more than one picture |
| `shape` | point, box, sphere, disc | Where the parts start. `line` and `beam` come later |
| `shape_size` | m, one or 3 lengths | The size of the shape |
| `velocity` | 3 speeds | The speed at the start |
| `speed` | speed or range | The speed away from the middle of the shape |
| `spread` | speed | A random part of the speed |
| `gravity` | -8..8 | The pull to the ground |
| `drag` | 0..1 | The part of the speed that the air takes in each second |
| `turbulence` | speed | How fast moving air pushes it around |
| `vortex` | speed | The parts roll around a ring in the shape, as in the cap of a mushroom cloud |
| `spin` | turns each second, or range | How it turns |
| `angle` | degrees or range | The turn at the start |
| `collision` | none, expire, bounce, stick | What happens at a wall |
| `bounce`, `friction` | 0..1 | The physics of a part that bounces |
| `light` | 0..4, range or curve | The light that it gives to the ground, the walls and the things around |
| `light_color`, `light_range` | colors, m | The color and the range of the light |
| `cast_shadow` | true, false | A part has a shadow in the sun |
| `shake`, `shake_range` | 0..4, m | The camera shakes near it. 1 is strong, and above 1 is too much on purpose |
| `shake_duration` | time, 0.5 s | How long the camera shakes. The shake gets weaker until the end |
| `shake_frequency` | 0.1..60, 20 | How many times in a second the camera changes its direction. A low number is slow and heavy |
| `shake_wave_speed` | m/s, 343 | How fast the shake goes out, so a far camera shakes later. With 0 every camera shakes at once |
| `priority` | 0..3 | What goes first when there are too many |
| `sub_effects` | list of effects | More effects that start with it |
| `random_effects` | list, `a*3, b` | One of these plays. The number is the weight |
| `trail_effect` | effect | What each part leaves on its way |
| `end_effect` | effect | Starts at the end of the life |
| `land_effect` | effect | Starts when a part hits the world |
| `stop_effect` | effect | For an effect in `loop.<state>`: it starts when the state ends |
| `rate_by_<input>`, `size_by_<input>`, `alpha_by_<input>` | pairs `input:result` | The key follows an input: `size_by_speed=0m/s:1, 20m/s:3`. The result multiplies the key |

A range is `low..high`, and each part gets a value between the two. A value over the life is a list of 1 to 8 values with `>` between them.
A mark that stays (a decal) is `facing=surface` with a long `lifetime`.

The inputs of `condition` and of `<key>_by_<input>` in an effect are `material`, `speed`, `rpm`, `slip`, `health`, `ammo`, `distance`, `first_person`, `inside` and `power`.

### `type=sound`

A sound goes where an effect goes: in `<event>_effect`, in `sub_effects`, in `effect` of an action. The key `sound` of an effect takes a sound or a file.

| Key | Value | Meaning |
| --- | --- | --- |
| `file` | list, up to 16, **needed** | The WAV or OGG files, mono or stereo. One of these plays. A name has no `.wav` and no `.ogg` |
| `shuffle` | true, false | `true` takes a file by chance, and never the same one two times in a row. `false` plays them in their order. The default is `true` |
| `volume` | 0..4 | 1 is the file as it is. Above 1 is louder |
| `pitch` | 0.25..4, `0.95..1.05` | The pitch, also a random one |
| `min_distance` | up to 1024 m | Up to here it has its full volume. The default is 10 m |
| `max_distance` | up to 8192 m | From here on nobody hears it. The default is 512 m |
| `volume_by_distance` | `0m:1, 150m:0` | The volume at each distance, in place of `min_distance`. The last distance is then the `max_distance` |
| `pitch_by_distance` | `0m:1, 500m:0.7` | The same for the pitch |
| `max_instances` | 1..32 | How many copies play at the same time. A louder copy takes the place of the quietest one. The default is 8 |
| `priority` | low, normal, high | Which sound stays when there are too many |
| `category` | world, ambient, ui, music, voice | The kind. `music` follows the slider `Music Volume`, and the other ones follow `Sound Volume` |
| `positional` | true, false | `false` plays it in the head of the player, with no direction and no distance |
| `speed_of_sound` | 0 or `343m/s` | A far player hears it later. The default is 0: at once |
| `condition` | condition | Only when it is true for the player who hears it: `health<20`, `in_vehicle`, `combat`, `!spectator`, `round_time<1min`, `hour>=17` |
| `fade_in`, `fade_out` | time, up to 1min | For a sound of `loop.`: how long it takes to its full volume, and to silence. The default is 0: at once |
| `interval` | time, `10s..30s`, up to 1h | For a sound of `loop.`: the pause between two plays. With 0 the file goes on with no pause |
| `sync` | true, false | All the players hear the same file. In `loop.` they also hear the same moment of it, so one who joins later hears the song where it is. The difference between two players is small, but it is not zero |
| `bpm` | 20..999 | For a music: its beats in one minute. The first beat is at the start of the file |
| `bar_beats` | 1..64 | For a music: how many beats a bar has. The default is 4 |
| `transition` | now, beat, bar, end | For a music: when it makes place for the next one. At once, at its next beat, at its next bar, or at the end of its file. `beat` and `bar` need `bpm`. The default is `now` |
| `outro` | name | For a music: a sound or a file that plays one time when this one ends. The next music waits for its end, or for the start of its `fade_out` |

`<key>_by_<input>` is a list of pairs `input:result`, from the lowest input to the highest, at most 8. Between two pairs the value goes in a straight line. Before the first one and after the last one it stays. The inputs are `distance`, `rpm` (the engine of a vehicle, 0 to 8191), `speed` (of the thing, or of the player for a status and for `loop.inside`) and `slip` (the tires of a vehicle, 0 to 1). Only a sound or an effect of `loop.` follows the last three. More than one input counts at the same time: the results are multiplied. The effects have the same form: `rate_by_`, `size_by_` and `alpha_by_`.

### `type=ui`

The sounds of the menus of the game. The game has none of its own. Each key takes an effect or a sound, and only the sound of the effect plays. When more than one mod has a key, the last one wins.

| Key | When it plays |
| --- | --- |
| `click_effect` | The player presses a button |
| `hover_effect` | The mouse goes over a button |
| `open_effect`, `close_effect` | A menu opens or closes in the game |
| `page_effect` | A list shows another page |
| `message_effect` | A new line shows in the chat |
| `round_start_effect`, `round_end_effect` | A round starts or ends. The sound takes the place of the music for its time |
| `loop.main_menu` | The main menu is open. Only a mod of the player can play here |
| `loop.lobby` | The wait before a round |
| `loop.round` | The round. In the World mode it plays all the time |
| `loop.round_end` | The screen at the end of a round |

The sound of a round can be one of more files. With `sync=true` all the players hear the same one. The game does not say who won, so the sound is the same for all.

The four keys with `loop.` take sounds or files, as the other `loop.` keys do. A plain file is music here.

**Music.** Only one key plays music in the head of the player at a time. The one with the highest `priority` plays. When two have the same one, a status wins over a mission, a mission over a location, a small location over a large one, and a location over `type=ui`. The other music fades out with its `fade_out`, goes on in silence, and comes back at the right place. A radio at a place is not part of this rule.

An OGG file can say which part repeats, with the tags `LOOPSTART` and `LOOPEND` or `LOOPLENGTH`, in samples. So a song can have a start that plays one time. A long song needs an OGG file: 16 MB are about 17 minutes, and a stereo WAV of this size has 95 seconds.

```ini
[jazz]
type=sound
file=song1, song2, song3
category=music
positional=false
interval=30s..2min
fade_in=2s
fade_out=2s

[menus]
type=ui
loop.lobby=jazz
```

**Music that follows the game.** The sounds of one `loop.` key are the layers of one song. They keep the same place in their files, also the silent ones. A `condition` says which layer plays, and `transition` says when it stops. The next one waits for that moment.

`outro` plays when the state or the `condition` of its music ends. It does not play when another music with a higher priority comes. When its music comes back, it takes the place of the outro at the next beat or bar. An outro with no `bpm` and no `transition` takes them from the music that it ends. An outro can be a sound with more than one file. With a `fade_out` its last part and the start of the next music play together: `fade_out=1s` starts the next music 1 second before the end of the file.

```ini
[calm]
type=sound
file=song_calm
category=music
positional=false
condition=!combat
bpm=140
transition=beat

[fight]
type=sound
file=song_fight
category=music
positional=false
condition=combat
bpm=140
transition=bar
outro=song_riff

[music]
type=ui
loop.round=calm, fight
round_end_effect=end_tune
```

### `type=combat`

When a player is in a fight, for the condition `combat`. With no record the values are the defaults, and `combat` works. A record is for all the mods of the server. When more than one mod has a record, the last one wins as a whole, and the log has a warning with the two mods. So a mod that only wants music in a hard fight writes `condition=combat>=60` in its sound, and no record.

| Key | Value | Meaning |
| --- | --- | --- |
| `sources` | list: bullet, blast, melee, near_shot, near_death | What counts. The first three are wounds from another player, and they count for both players. `near_shot` is a shot of another player, and `near_death` a player that another one kills. The default is all of them |
| `range` | up to 1024 m | How far away `near_shot` and `near_death` count. A nearer one counts more. The default is 30 m |
| `duration` | time, up to 10min | How long the fight goes on after the last thing that counts. The default is 8 s |
| `threshold` | 0..100 | The number that starts a fight. The default is 10: one near shot starts nothing, some near shots do, and each wound does. 0 starts it with anything that counts |

The number goes from 0 to 100. A wound adds its damage, and at least 10. A near shot adds up to 10, and a near death up to 40. Then the number falls to 0 in the time of `duration`, and the fight ends there. Before the fight starts, `combat` is 0. The shots of a player of the same team count too. A fall, a crash, a bleeding and a wound by the own hand add nothing.

The server counts for shops, missions and actions. Each game counts for its own sounds, from what it sees. The two numbers can differ a little. In an explosion the game of a player does not know who made it, so the own explosion counts there.

### `type=material`

| Key | Value | Meaning |
| --- | --- | --- |
| `texture` | name | The picture |
| `class` | stone, dirt, sand, wood, metal, glass, cloth, flesh, plastic, water | The group for sounds and effects |
| `uv_scale` | 0.01..16 | The size of the picture |
| `scroll` | 2 numbers | How the picture moves |
| `transparency` | solid, cutout, glass | How light goes through |
| `shine`, `glow` | 0..1 | The light on it, and the light of its own |
| `friction` | 0..4 | For bodies and items |
| `tire_grip` | 0..4 | For wheels |
| `bounce` | 0..2 | How things jump off it |
| `penetration_scale` | 0..100 | How hard it is for a bullet. 1 is normal |
| `health` | 1..1000000 | The damage before it breaks |

### `type=fluid`

| Key | Value | Meaning |
| --- | --- | --- |
| `density` | 0..20 | 1 is water |
| `drag` | 0..1 | How it slows a thing |
| `color` | color with alpha | The look |
| `damage` | 0..1000 | The points of health that it takes in each second |
| `flow` | 3 numbers | Later: a current |
| `wave_height` | m | Later: waves |

### `type=sky`

Built on 2027-01-01 (names approved by the owner), with `examples/sky`. The server has one sky: with more than one record the last one wins.

| Key | Value | Default | Meaning |
| --- | --- | --- | --- |
| `night_brightness` | 0..10 | 1 | The natural light of a night with no moon. 0 is black |
| `moon_brightness` | 0..10 | 1 | The light that the moon gives to the world |
| `star_brightness` | 0..10 | 1 | The light of the stars, the planets and the Milky Way. 0 is a sky with no stars |
| `light_pollution` | 0..1, auto | auto | How much of the night sky the light of the cities hides. 0 is the desert, 0.5 a small town and 1 a large city. `auto` takes the lamps of the map |
| `moon_phase` | 0..1, auto | auto | 0 is the new moon and 0.5 the full moon. `auto` takes the real moon of the date |
| `date` | `1985-07-04`, today | today | The day that the sky shows. From 1800 to 2050 |
| `latitude` | -90..90 deg | 0 | How far north of the equator the map is. South is below 0 |
| `longitude` | -180..180 deg | 0 | How far east of Greenwich the map is. West is below 0. It changes the moon a little |
| `north_offset` | 0..360 deg | 0 | Turns the whole sky, so the sun comes up at another side of the map |

With no `date`, `latitude` or `longitude` the sun goes the way of the game: straight over the map, from 6:00 to 18:00. With one of them the sun goes its real way. Then the day is longer or shorter, and the condition `night` follows the sun. So the lamps of the map go on at another hour too.

Noon is always at 12:00. Near a pole the sun can stay up for the whole day, or stay down.

These wait, and their names are not final:

| Key | Value | Meaning |
| --- | --- | --- |
| `texture` | name | The stars or the clouds |
| `sun_color`, `ambient_color` | color | The light |
| `fog_color` | color | The color of the fog |
| `fog_start`, `fog_end` | m, 0..16384 | Where the fog starts and where nothing shows |
| `saturation` | 0..2 | 1 is normal |

### `type=weather`

| Key | Value | Meaning |
| --- | --- | --- |
| `sky` | name | The sky of this weather |
| `fall_effect` | effect | The rain or the snow |
| `ground_effect` | effect | What shows on the ground |
| `sound` | name | The sound of the weather |
| `friction_scale` | 0..4 | The change of the grip |

### `type=animation`

| Key | Value | Meaning |
| --- | --- | --- |
| `model` | name, **needed** | The file with the clip |
| `clip` | name, **needed** | The clip in the file |
| `applies_to` | human, item, prop, vehicle | What moves |
| `mask` | full, arms, torso, head, legs | The part of the human that moves |
| `loop` | true, false | It starts again at the end |
| `speed_scale` | 0.1..4 | 1 is the speed of the file |
| `blend_in`, `blend_out` | time, up to 1s | The change from and to the other pose |
| `mark.<name>.effect`, `mark.<name>.action` | effect, action | What happens at a mark of the clip |

### `type=crossing`

| Key | Value | Meaning |
| --- | --- | --- |
| `cell` | x, z, **needed** | The place on the grid |
| `height` | m, only 0 today | The height above the ground |
| `relative_to` | ground, map | Where the height starts |
| `traffic_lights` | true, false | Lights or no lights |
| `green_time`, `yellow_time`, `offset_time` | time | The cycle of the lights |

### `type=street`

| Key | Value | Meaning |
| --- | --- | --- |
| `from_crossing`, `to_crossing` | name, **needed** | The two ends |
| `lanes` | 2 numbers, 0..16 | Lanes in each direction |
| `max_speed` | km/h, 5..200 | The speed of the traffic |
| `material`, `line_material` | name | The road and its lines |
| `traffic` | 0..100 | How often the traffic uses it |

### `type=tiles`

| Key | Value | Meaning |
| --- | --- | --- |
| `cell`, `cells` | x, z, and width, depth, **needed** | The place and the size |
| `kind` | none, sidewalk, slab, block, fence | The piece |
| `turn` | 0..3 | Quarter turns |
| `material` | name | The look |

### The place of a thing

A location, a spawn point, a placement and a light have these keys. One of `location` and `position` is needed.

| Key | Value | Meaning |
| --- | --- | --- |
| `location` | list of places | A place that the map or a mod already has. The list is below this table |
| `position` | x, z or x, y, z in m | Two numbers are a place on the ground. Three numbers have the height of the floor in the middle. With `location` they start at the middle of its floor and turn with the building |
| `heading` | degrees, -360..360 | The direction. 0 looks to the smaller z, and 90 to the larger x |

A place in `location`, in `destination` and in `delivery_spawn` has one of these forms:

| Form | The place |
| --- | --- |
| `overrosa:bar1` | Each building with this file |
| `overrosa:bar1@169,82` | The building with this file at x, z of the map file |
| `restaurant` | Each building with this label |
| `restaurant.counter` | A named point of a building |
| `restaurant.area1` | One of the 16 areas of a building file, 1 to 16 |
| `plaza`, `my_mod:plaza` | A location, a spawn point or a prop of a mod |
| `overrosa:bar` | A location of the game: `guns`, `cars`, `clothes`, `bank`, `hospital`, `office` or `bar` |
| `overrosa:world_start` | The start of the world mode |
| `building/bar1`, `block/lamp` | Each building or each block with this file, and nothing else with this name. A map with none is no error |

A name with no mod id is a record of the own mod first, and then a name of the map. A location of the game leads to the buildings of this kind on any map, so use it when the mod must work on more than one map.

### `type=placement`

A thing that stands on the map. A new round puts one at each place of the location.

| Key | Value | Meaning |
| --- | --- | --- |
| `entity` | item, vehicle or prop, **needed** | The thing that stands here. An npc is not built |
| `location`, `position`, `heading` | a place | Where |
| `color` | black, red, blue, gray, white, gold | The paint of a vehicle |
| `locked` | true, false | The door, the chest or the container starts locked. A vehicle has no lock |
| `respawn_time` | time | How long after the thing is gone a new one comes. With no key it comes back with a new round |
| `max_count` | 1..100 | How many things from one place can be in the world. The default is 1. Above 1 a new one also comes when a player took the last one away |

### `type=light`

A light on the map with no thing. A light that moves with an item, a vehicle or a prop is `light.<name>.` in that record.

| Key | Value | Meaning |
| --- | --- | --- |
| `location`, `position`, `heading` | a place | Where. A light has a height, so give three numbers |
| `color`, `range`, `brightness`, `cone_angle`, `direction`, `pattern`, `pattern_step`, `flare_size` | as in `light.<name>.` | The light |
| `condition` | condition | The light is on when it is true. Only the values of the game work here: `night`, `hour` and `round_time` |
| `delay` | time, or low..high | The time before the light goes on or off after its condition changes. With `0s..20s` each lamp has its own time, so the lamps of a street do not go on all at once. A player who comes in later finds them on |
| `inside_only` | true, false | With true, the light does not go out of the building, the area, the block or the size of its location |

Put a lamp on each street and in each room: a map can have 65536 lights, and all the mods together 32768 records with `type=light`. One picture shows up to 4096 of them. A street lamp is about `range=30m`, `brightness=2` at a height of 7 to 8 m, with a lamp each 30 m on both sides of the street. A room is about `range=12m`, `brightness=1.7`, and a white room needs about 1. `examples/town` is a whole map with lamps. The glow of a far lamp (`flare_size`) stays a small point, so a city shows its lamps from far away. Use `inside_only=true` in a building: then the lamp costs almost nothing while nobody sees its room. Such a lamp shows up to about 190 m away, as far as the game draws the rooms.

### Records in a map file

A city file (`.sbc`), a building file (`.sbb`) and a block file (`.sbl`) can hold the text of a `.ini` file of a mod, with the same sections and the same keys. `tools/map_records.py` puts the text in a file and takes it out.

```ini
; in data/building/bar1.sbb
[lamp]
type=light
position=-8, 3, 0
color=#FFC070
inside_only=true
```

- A section in a building file or a block file stands in that building or block, so each copy on the map has the light. The place starts at the middle of its floor and turns with it. A section with its own `location` stands there.
- The full name has the name of the file: this lamp is `my_mod:bar1.lamp`. In the same file, `lamp` is enough. A condition needs the full name.
- The sections of a city file have no such name before them.
- When two mods have the same file, the file of the last mod counts, and its records too.
- The options (`$price`), `if`, `type=patch` and `parent` work as in a `.ini` file.
- A new map sets its start with a patch of `overrosa:world_start`.

So there are three ways for the same thing, and one thing does not need the other:

1. A mod puts its things on the map that is there.
2. A map has all its things in its own files, with no such mod.
3. A mod gives an option for its own places (`if=option.place`), the owner turns it off, and the map names the things of the mod (`entity=my_mod:lamp`) at its own places.

### `type=spawn_point`

| Key | Value | Meaning |
| --- | --- | --- |
| `location`, `position`, `heading` | a place | Where |
| `radius` | m, 0..64 | Any free place in the circle |
| `weight` | 1..1000 | How often the game takes it, next to the other ones |
| `player_start` | true, false | A new player of the world mode can start here |
| `team` | name | Not built. The team that uses it |

### `type=location`

A place of the map with a name. It gives rules to the place, and it can put a building there. With only `location` it has the shape of that place, and with `building` it has the shape of the new building.

| Key | Value | Meaning |
| --- | --- | --- |
| `location`, `position`, `heading` | a place | Where. The place is the middle of the ground side |
| `size` | 3 numbers, m | Width, height, depth. A height of 0 has no limit |
| `radius` | m, 0.5..4096 | A round location with no limit of height, in place of `size` |
| `building` | file of `data/building`, or none | The building that stands here. `corner_shop` is a file of the same mod, and `overrosa:office1` is one of the game. The table below has the three cases |
| `triggered_by` | human, driver, vehicle, item, all | What starts its events. The default is `human`. `all` has the props too |
| `condition` | condition | The location counts only for a player with this true |
| `status` | name of a status | A player inside has it. A status with a `duration` runs out after the player leaves, and any other one ends at once |
| `allow_weapons` | true, false | `false`: a player inside cannot fire a gun |
| `enter_action`, `leave_action` | action | What runs when something comes in or goes out |
| `enter_effect`, `leave_effect` | effect | What the players see and hear then |
| `fluid` | name | Not built. The location is full of this fluid |
| `sky`, `weather` | name | Not built. The look inside |
| `marker` | true, false | Not built. A mark on the ground |
| `marker_color`, `marker_condition` | color, condition | Not built. The color, and who sees it |

| Keys | What happens to the map |
| --- | --- |
| `position=724, 366` and `building=corner_shop` | A new building, with its middle at this place |
| `location=overrosa:office1@173,100` and `building=corner_shop` | The new building takes the place of the old one, with the same middle and the same direction |
| `location=overrosa:factory` and `building=none` | The building goes away, and its place is empty |

- The map changes when a round starts. The server and each client with OverRosa build the same map. Another client cannot join a server with such a mod.
- A building stands on cells of 4 m, so the position goes to the nearest cell. `heading` is a multiple of 90.
- With `building`, a name in `location` leads to a building of the map file only: a file, a label, a kind such as `guns`, or a location of the game. A client does not have the other names.
- A new building does not enter on a street, on another building, on the canal or out of the map. The console says what is in the way.
- The names of the old building still work, so a shop of another mod stays in the new one. The new one also does the job of the old one (a base, a gun store), unless its file has a role of its own.
- The base of a team can change, and it cannot go away. A second `base1` is only a building.
- When two mods change one building, the later mod wins, and the console names both.
- A mod can offer the change as an option with `if=option.<name>`. This is a recommendation and not a rule.

### `type=traffic`

| Key | Value | Meaning |
| --- | --- | --- |
| `count` | 0..128 | The number of cars |
| `max_speed`, `chase_speed` | km/h | The speed of a normal and of an angry driver |
| `weight.<vehicle>` | 0..1000 | How often this vehicle comes |

### `type=track`

| Key | Value | Meaning |
| --- | --- | --- |
| `points` | list of points, **needed** | The rails |
| `closed` | true, false | The end goes to the start |
| `stop.<name>` | number of a point | A station |
| `stop_time` | time | How long a train waits |
| `vehicle` | name | The train |
| `count` | 1..8 | The number of trains |

### `type=terrain`

This type has no keys yet. Section 8 of the design has the plan.

### `type=shop`

| Key | Value | Meaning |
| --- | --- | --- |
| `title` | text | The name that the player sees. With no key it is the name of the record |
| `location` | list of places, **needed** | Where the shop is: `overrosa:bar1@169,82`, `restaurant`, `restaurant.counter`, `my_mod:plaza`. An npc is not built |
| `buy_list` | list of things, actions and tags | What a player can buy. With tabs it is one more tab with the title `Buy` |
| `tab.<name>` | list, as `buy_list` | The rows of a tab |
| `sell_list` | list of items and tags | What a player can sell to the shop |
| `price.<name>` | 0..1000000 | The price in this shop |
| `price_scale` | 0..100 | All prices of the shop, but not a price of `price.<name>` |
| `sell_price.<name>` | 0..1000000 | . With no key it is half of the price |
| `stock.<name>` | 1..9999 | How many until the next restock |
| `restock_time` | time | When the stock is full again |
| `buy_limit`, `buy_limit_time` | 1..100, time | How much one player can buy in that time |
| `open_hours` | `8..18` | When it is open, in the world mode |
| `condition` | condition | Who can use the shop |
| `buy_action`, `sell_action` | action | What runs after a purchase and after a sale |
| `buy_effect`, `sell_effect` | effect | The look and the sound of them |
| `delivery_spawn` | list of places | Where a vehicle or a prop of the shop appears. With no free place the player pays nothing. With no key it comes in front of the player |
| `teams` | list of teams | Not built. Who can buy |

### `type=rules`

A record that a mode names in `rules=` counts only in that mode. Any other record always counts. The file `overrosa/rules.ini` of the owner of the server wins over each mod.

| Key | Value | Meaning |
| --- | --- | --- |
| `round_time`, `wait_time`, `ready_time`, `end_time` | time | The parts of a round |
| `purchase_interval`, `market_interval`, `mission_interval` | time, 0 is never | How often the game runs them |
| `day_start`, `day_end` | hour, 0..24 | The day of the game |
| `day_speed` | 0..100 | 1 is the speed of the game |
| `start_money` | 0..2147483647 | The money of a new account |
| `death_tax`, `death_share_tax`, `share_fee`, `team_kill_tax` | 0..1 | What the game takes |
| `death_tax_free` | money | The money that is safe |
| `max_purchases`, `max_vehicles` | 0..1000 | The limits of one player |
| `share_price` | 10..499 | The price at the start |
| `respawn` | true, false | A dead player comes back |
| `respawn_time`, `corpse_time`, `item_lifetime` | time | How long the game waits |
| `spawn_protection` | time | No damage after a spawn |
| `death_drop` | none, first, all | The items that a dead player loses |
| `health` | 1..1000 | The health at the start |
| `heal_rate` | health each second | A slow heal of all players |
| `bleed_scale` | 0..10 | 1 is the game |
| `damage_scale`, `damage_scale.<part>` | 0..100 | The damage of all weapons |
| `team_damage_scale` | 0..100 | The damage to the own team |
| `fall_damage_scale`, `vehicle_damage_scale` | 0..100 | The damage of a fall, and of a hit by a car |
| `walk_scale`, `run_scale`, `jump_scale` | 0.25..3 | The movement |
| `gravity` | 0..4 | 1 is the game |
| `whisper_range`, `chat_range`, `yell_range`, `voice_range` | m, 1..1024 | How far a player hears a text or a voice |
| `name_range` | m, 0 is never | How far a player sees a name |
| `spectate` | none, team, all | Who a dead player can watch |
| `player_list`, `map` | true, false | The screens that a player can open |
| `cameras` | list | The cameras that a player can select |

### `type=mode`

A mode has no user, so its actions name a `target`. `win_condition` and `lose_condition` count only after each team had one living player.

| Key | Value | Meaning |
| --- | --- | --- |
| `teams` | list of teams | Who plays |
| `rules` | name | The rules of this mode |
| `native.<name>` | true, false | Runs a part of the base game: `traffic`, `missions`, `economy`, `police`, `phones` |
| `score.<event>` | number | The points for `kill`, `death`, `team_kill` or `win` |
| `win_condition`, `lose_condition` | condition | The end of the mode, for the first team of `teams` |
| `time_limit` | time | The longest time |
| `end_time` | time | How long the result shows |
| `max_players` | 1..255 | The limit of players |
| `next` | name of a mode | The mode that comes after |
| `next_map` | name of a map | The map that comes after |

### `type=team`

The keys `title`, `color`, `base`, `join_location`, `vehicle_spawn`, `player_spawn`, `phone_number`, `shares`, `join_rule`, `max_players`, `short_title`, `icon` and the texts (`manager_message`, `join_message`, `closed_message`, `full_message`, `manager_away_message`) are built ([mod-keys-built.md](mod-keys-built.md)). These wait:

| Key | Value | Meaning |
| --- | --- | --- |
| `loadout` | name | The gear at the start |
| `bots_only` | true, false | No player can join |

### `type=mission`

All the keys are built ([mod-keys-built.md](mod-keys-built.md)), except `guards`. This key waits for `type=npc` and says who protects the place.

- `objective` says what the game does by itself. A mission with no such key has its own objectives (`objective.<name>.`), and the actions `complete_objective` and `add_mission_progress` or a condition complete them. So a mission can be about anything.
- Each objective with a description is a row of the list of the mission. The author decides: a mission can have a description, a list, or the two.
- `objective.<name>.requires` names objectives that come first. The objective does not show or count before they are complete, so new rows appear during the mission.
- `objective.<name>.hidden=true` hides an objective that counts. It shows when it is complete, or when `action=show_objective` runs.
- `objective.<name>.hidden_text` is the row while the objective does not show, such as `???`. With no such key there is no row, so the player does not know about it.
- The events are `start`, `complete`, `fail` and `cancel`. A `complete_action` with `action=start_mission` makes a chain.
- `mission=#tag` in `start_mission` is a pool: it takes one mission of the tag by `weight`.
- The missions of the game are `overrosa:acquisition`, `overrosa:limo_acquisition`, `overrosa:transaction` and `overrosa:three_way_deal`. A patch with only `weight` keeps the code of the game. A patch with another key runs the mission from its record.

### `type=loadout`

| Key | Value | Meaning |
| --- | --- | --- |
| `items` | list, `overrosa:9mm_magazine*2` | The items. The number is how many |
| `vehicles` | list | The vehicles of a team |
| `money` | 0..1000000 | The money at the start |
| `body` | name | The look |

### `type=npc`

| Key | Value | Meaning |
| --- | --- | --- |
| `body` | name | The look and the hit boxes |
| `body.<group>` | name of a variant | The clothes and the parts of the body |
| `health` | 1..1000000 | The health at the start |
| `invulnerable` | true, false | Nothing hurts it |
| `team` | name | The team |
| `loadout` | name, none | The gear |
| `behavior` | stay, follow, chase, guard, patrol, none | What it does with no script |
| `follow_distance` | m | How near `follow` goes |
| `patrol` | list of spawn points or locations | The way of `patrol` |
| `mood` | calm, afraid, hostile | How it answers to an enemy |
| `sight_range` | m, 0..512 | How far it sees |
| `accuracy` | 0..1 | How well it shoots |
| `dialog.<line>` | text | What it says: `greet`, `refuse`, `hurt`, `bye` |
| `vehicle` | name | The vehicle that it drives |
| `price`, `max_per_owner`, `max_in_world` | as an item | The sale and the limits |
| `keep_on_round_end` | true, false | The npc stays with its owner after the round |

### `type=menu`

| Key | Value | Meaning |
| --- | --- | --- |
| `text` | text, 256 letters | The text above the rows |
| `anchor` | left, center, right | The side of the screen |
| `columns` | 1..4 | The columns of rows |
| `row.<name>` | action or menu | A row. The title comes from the action or the menu |
| `rows` | players, team, vehicles | One row for each player, or each thing of the player |

`select_action` runs for a row of `rows`, and the player or the thing of that row is `other`. A row of an action whose `condition` is false does not show. A row with a price above the money of the player is gray.

### `type=hud`

| Key | Value | Meaning |
| --- | --- | --- |
| `kind` | text, bar, picture, ring, compass, crosshair, map, box, **needed** | What it draws |
| `text` | text with `{...}` | The text of `kind=text` |
| `source`, `max` | a name of section 7, number | What a bar or a ring shows, and its full value |
| `texture`, `font` | name | The look |
| `anchor` | `top_left` to `bottom_right`, `center` | The place on the screen |
| `offset` | 2 numbers, pixels | How far from the anchor |
| `size` | 2 numbers, pixels | The size |
| `color`, `opacity` | color, 0..1 | The look |
| `condition` | condition | When it shows |
| `hide` | list | The parts of the base HUD that go away |

### `type=page`

| Key | Value | Meaning |
| --- | --- | --- |
| `show_on` | screen, world, or a prop, **needed** | Where it shows |
| `key` | key | Opens it while the player holds the key |
| `text`, `texture` | text, name | What it shows |
| `rows` | players, teams | One line for each one |
| `column.<name>` | a name of section 7 | A column of the table |
| `sort` | a name of section 7, `-` before it for high first | The order of the lines |
| `position`, `location`, `heading` | as a placement | The place in the world |
| `size` | 2 numbers, m | The size in the world |
| `condition` | condition | When it shows |

### `type=input`

Built on 2026-12-31 (names approved by the owner), with `examples/lights`.

| Key | Value | Meaning |
| --- | --- | --- |
| `title` | text | The name that the player sees. The default is the name of the section |
| `key` | key | The key at the start, such as `H`, `Page Up` or `Mouse 4`. With no `key` the player chooses one |
| `condition` | condition | When the key works. The server reads it |
| `press_action`, `release_action` | action | What happens when the key goes down and when it goes up |
| `press_effect`, `release_effect` | effect | The effect of each one |

- `self` is the vehicle of the user. On foot it is the item in the hand, and with an empty hand it is the user. The release acts on the same `self` as the press, also when the player got out of the vehicle.
- A press that the condition stops has no release. A player that leaves the server releases the keys.
- The names of the keys are the ones of a US keyboard. A key is a place on the keyboard, and the menu shows the letter of the layout of the player. Escape and F1 to F12 have a fixed use.
- `{input.siren}` in a text shows the key that the player has now. `{input.demo.lights:siren}` names an input of another mod. It works in the texts of a prop, in `message` and in `progress_text`.
- The tab `Mods` of `Keybindings` in the options has one group for each mod. It shows only the keys of the active mods. A key that two actions use is red.
- The choices of the player are in `overrosa/keybindings.ini`, by mod and input. So one mod has the same key on each server.
- The server gets the number of the input, never the key.

### `type=camera`

| Key | Value | Meaning |
| --- | --- | --- |
| `kind` | first, third, fixed, **needed** | Where it is |
| `distance` | m, 0..32 | How far behind |
| `height`, `side_offset` | m, -8..8 | How far up and to the side |
| `lag` | time, up to 1s | How slowly it follows |
| `fov_scale` | 0.5..1.5 | The field of view |
| `collision` | true, false | It does not go through a wall |
| `position`, `heading`, `pitch` | as a placement, degrees | The place of `kind=fixed` |

### `type=channel`

| Key | Value | Meaning |
| --- | --- | --- |
| `audience` | near, team, dead, all, script, **needed** | Who hears it |
| `range` | m, 0 is no limit | How far |
| `color` | color | The color of the text |
| `prefix` | text | The start of each line |
| `voice` | name | How a voice sounds |
| `key` | key | Opens the channel |

### `type=voice`

| Key | Value | Meaning |
| --- | --- | --- |
| `filter` | none, radio, phone, muffled, echo | The sound of the voice |
| `volume` | 0..4 | The volume |
| `min_distance`, `max_distance` | m | Where it fades and where it ends |

### `type=font`

| Key | Value | Meaning |
| --- | --- | --- |
| `texture` | name, **needed** | The picture with the letters |
| `height` | pixels | The height of a line |
| `first_letter` | number | The first letter of the picture |
| `widths` | list | The width of each letter |

## 4. Parts

A part is a group of keys with one prefix. The line "On" says which types take it.

### `gun.`

On: item.

| Key | Value | Meaning |
| --- | --- | --- |
| `gun.bullet` | name, **needed** | The bullet |
| `gun.bullet_speed` | m/s, 0..6000 | The speed of the bullet |
| `gun.bullet_origin` | muzzle, center | Where the bullet starts. The default is `center`, as in the game: a bullet from the muzzle can start behind a thin wall |
| `gun.fire_mode` | auto, semi, burst | What one press does. Later: a list, and the player selects one |
| `gun.fire_delay` | time, 0..10s | The time between two shots, or between two bursts |
| `gun.trigger_delay` | time, 1 tick..10s | The time from the press of the trigger to the shot. The Magnum has 100 ms |
| `gun.burst_count`, `gun.burst_delay` | 1..16, time | The shots of a burst |
| `gun.pellets` | 1..16 | The bullets of one shot. They use one round |
| `gun.spread` | 0..1 | How far a shot can go from the line, as a part of its way: `0.05` is 5 cm after one meter. It does not change with the speed of the bullet |
| `gun.spread_growth`, `gun.spread_max`, `gun.spread_recovery` | 0..1 | What each shot adds, the limit, and how much goes away in one second |
| `gun.moving_spread_scale` | 0..10 | The spread of a player that moves |
| `gun.recoil` | 0..1000 | The push on the gun. 1 is normal, and 100 throws the player over. One shot gives the gun at most 300 m/s |
| `gun.recoil_up`, `gun.recoil_side` | 0..1000 | How much the push turns the muzzle up, and to a random side |
| `gun.view_recoil` | 0..10 | How many degrees the view of the shooter goes up with each shot, and up to half of that to one side. The default is 0 |
| `gun.ammo_source` | magazine, internal, none | Where the rounds are. `none` never ends. |
| `gun.capacity` | 1..1000 | The rounds of `internal` |
| `gun.ammo_item` | name | The item that fills `internal` |
| `gun.reload_time` | time, 0..20s | The time of one load. The gun does not fire in it |
| `gun.reload_count` | 0..1000 | The rounds of one load of `internal`. It loads again until the gun is full. 0 fills the gun in one load |
| `gun.reload_cancel` | list of events | What stops the load. Built: `fire` |
| `gun.show_ammo` | true, false | The display shows the number of rounds in the gun, up to 254. The default is `false`, as in the game: a player sees only if the gun is empty |
| `gun.loaded_text`, `gun.empty_text` | text, 1..23 letters, none | The text under the name of the gun with `gun.show_ammo=false`. The defaults are `+magazine` and `+empty magazine`, or `+ammo` and `+empty ammo` with `internal`. `none` shows no text |
| `gun.zoom` | 1..16 | How many times larger the player sees while it aims. The default is 2, as in the game |
| `gun.zoom_spread_scale` | 0..1 | The spread is multiplied by this while the player aims. The default is 1 |
| `gun.zoom_overlay` | name of a texture | The picture over the screen while the player aims. It is a square with black at its sides, and the player does not see the gun |

### `mount.`

On: item, vehicle, prop.

| Key | Value | Meaning |
| --- | --- | --- |
| `mount.<name>` | 3 numbers, m | A place for one magazine or attachment. The game uses `mount.magazine`. An item has up to 8 with that one |
| `mount.<name>.rotation` | 3 numbers, degrees | How the attachment turns around the right, up and back axes, in this order |
| `mount.<name>.accepts` | list of names or tags | What fits |
| `mount.<name>.item` | name | The item that a new thing has here. It always fits |
| `mount.<name>.locked` | true, false | The item cannot come off. The default is no |
| `mount.<name>.title` | text | The name of the place for a player. No screen shows it now |

### `attachment.`

On: item.

| Key | Value | Meaning |
| --- | --- | --- |
| `attachment.gun.<key>` | as `gun.<key>` | Changes the gun that has this attachment, with `=`, `*=`, `+=` or `-=`. Up to 16. Not `ammo_source`, `ammo_item`, `show_ammo`, `loaded_text` and `empty_text` |
| `attachment.<event>_effect` | effect | The effect of an event of the gun. Not for a hit |
| `attachment.point.<name>` | 3 numbers, m | Moves a point of the gun by this much |

### `container.`

On: item, vehicle, prop.

| Key | Value | Meaning |
| --- | --- | --- |
| `container.slots` | 1..64 | How many items it holds. This key makes the thing a container |
| `container.accepts` | list of names or tags | What goes in. With no value each item does. An item with `fits_in` goes in too |
| `container.rejects` | list of names or tags | What does not go in. It wins over `accepts` and `fits_in` |
| `container.condition` | condition | An item goes in only when this is true: `other.empty`. `self` is the container, and `other` is the item |
| `container.max_mass` | kg | The most weight of all the items in it together |
| `container.max_item_length` | m | The longest item that goes in: the largest number of its `size` |
| `container.nesting` | all, empty, none | If this container goes into another one: always, only with nothing in it, or never. The default is all |
| `container.requires_open` | true, false | The use key opens and closes it, and items go in and out only while it is open |
| `container.open_model` | name | The model of the open container |
| `container.locked` | true, false | It starts locked: nothing goes in or out, and it does not open |

### `phone.`

On: item, prop, vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `phone.number` | 0, 1000..9999, **needed** | The number that calls it. 0 gives each phone a number of its own |

### `key.`

On: item.

| Key | Value | Meaning |
| --- | --- | --- |
| `key.unlocks` | list of names or tags, owned | The doors, vehicles and containers. `owned` is the one vehicle that the key came with |

### `money.`

On: item.

| Key | Value | Meaning |
| --- | --- | --- |
| `money.value` | 0..1000000, **needed** | What one piece is worth at the bank |
| `money.max_stack_size` | 1..255 | How many pieces one item can hold. The default is 1 |

### `door.`

On: prop. The key `door.hinge` makes the prop a door. A door of a vehicle comes later, with a prop on a mount of the vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `door.hinge` | 3 numbers, m, **needed** | The place of the hinge, from the center of the prop |
| `door.hinge_axis` | 3 numbers | The direction of the hinge. The default is up. `1, 0, 0` is a hatch |
| `door.max_angle` | degrees, 1..180 | How far it opens. The default is 90 |
| `door.direction` | both, front, back | The side that it opens to. `both` opens away from the player. The front of a hatch is up |
| `door.speed` | 1..720 | Degrees in a second. The default is 180 |
| `door.spring` | 0..10 | The force that closes it after a push. With 0 it stays where it is |
| `door.close_delay` | time | An open door closes by itself after it |
| `door.locked` | true, false | It starts locked. A key with `key.unlocks` or `action=lock` opens the lock |

### `seat.`

On: vehicle, prop.

| Key | Value | Meaning |
| --- | --- | --- |
| `seat.<name>.role` | driver, passenger, gunner, **needed** | What the human does |
| `seat.<name>.pos` | 3 numbers, m | The place. With no value it is the seat of the base with the same number |
| `seat.<name>.pose` | sit, stand, lie, or an animation | How the human looks |
| `seat.<name>.locked` | true, false | The human cannot leave from inside |
| `seat.<name>.exit` | 3 numbers, m | Where the human stands after it |

The order of the seats in the file is their number. The first one is seat 0.

### `drive.`

On: vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `drive.kind` | car, helicopter, boat, plane, none | How it moves |
| `drive.wheels` | front, rear, all | The wheels that pull |
| `drive.power` | 0.1..4 | 1 is the engine of the base |
| `drive.torque` | list, `3000:1.0` | The force at each engine speed |
| `drive.gears`, `drive.reverse_gear` | list, number | The gears |
| `drive.idle_rpm`, `drive.max_rpm`, `drive.shift_up_rpm`, `drive.shift_down_rpm` | 0..8191 | The engine speed |
| `drive.brake_scale`, `drive.handbrake_scale` | 0..10 | 1 is the base |
| `drive.steer_angle`, `drive.steer_speed` | degrees, degrees each second | How it steers |
| `drive.max_speed` | km/h | The limit |
| `drive.air_drag`, `drive.downforce` | 0..10 | The air |

### `wheel.`

On: vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `wheel.model`, `wheel.texture` | name | The look. The model keeps the size of its file, and the wheel of the game takes the size of `wheel.radius` |
| `wheel.mass` | kg, 4..200 | The weight |
| `wheel.radius` | m, 0.2..1 | The size |
| `wheel.ride_height` | m, -1..1 | How high the body is |
| `wheel.grip` | 0..4 | 1 is the base |
| `wheel.spring`, `wheel.damper` | 0..0.5 | How soft it is |
| `wheel.health` | 0..1000 | The damage before the tire breaks |

### `rotor.`

On: vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `rotor.pos` | 3 numbers, m | The place |
| `rotor.model`, `rotor.texture` | name | The look |
| `rotor.max_rpm` | 0..2000 | How fast it turns |
| `rotor.lift_scale` | 0..10 | 1 is the helicopter of the game |
| `rotor.damage` | 0..10000 | The points of health that it takes from a human |

### `fuel.`

On: vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `fuel.capacity` | liters, 1..1000 | The size of the tank |
| `fuel.consumption` | liters each minute | At full power |

### `tow.`

On: vehicle.

| Key | Value | Meaning |
| --- | --- | --- |
| `tow.accepts` | list of names or tags | What it can pull |
| `tow.joint` | name | How it holds |

### `light.`

On: item, vehicle, prop.

| Key | Value | Meaning |
| --- | --- | --- |
| `light.<name>.attach_point` | name of a point, or 3 numbers | The place |
| `light.<name>.color` | color | The color |
| `light.<name>.range` | m, up to 4096 | How far it goes |
| `light.<name>.brightness` | 0..4 | How strong it is |
| `light.<name>.cone_angle` | degrees, 1..179 | The whole width of a beam. With no value it goes to all sides |
| `light.<name>.direction` | 3 numbers | Where the beam points. With no value it is the front |
| `light.<name>.condition` | condition | When it is on. With no value it is always on |
| `light.<name>.pattern` | up to 32 numbers, 0..1 | The brightness of each step. `1, 0` blinks |
| `light.<name>.pattern_step` | time | The time of one step |
| `light.<name>.flare_size` | m, 0..64 | The glow of the lamp itself, to see it by day |

One picture shows up to 4096 lights, together with the ones of the effects and of the map. The strong and near ones win. A light goes through a wall. The lights of an attachment follow its gun. `overrosa_pack` gives a warning for more than 3 flashes in a second.

### `loop.`

On: item, vehicle, prop, status, location. Later also body and fluid.

| Key | Value | Meaning |
| --- | --- | --- |
| `loop.<state>` | up to 8 sounds, files or effects, or `none` | They go on together while the thing is in the state. A status, a mission and `type=ui` take only sounds |

| State | On | When |
| --- | --- | --- |
| `always` | all | The thing exists. For a status, only the player who has it hears it. For a location, it comes from the middle of the place |
| `held` | item | It is in a hand |
| `open`, `locked` | item, prop | The door, the chest or the container is open or locked |
| `engine` | vehicle | The engine is on. It takes the place of the engine sound of the game, and `none` is silence |
| `skid` | vehicle | The tires slide. It takes the place of the tire sound of the game |
| `occupied` | vehicle | It has a driver |
| `brake` | vehicle | The driver brakes |
| `broken` | vehicle | It has no health left |
| `<name>` | item, vehicle, prop | The state `state.<name>` of the mod is on |
| `inside` | location | Only a player inside hears it, with no direction |
| `active` | mission | The player has the mission now. Only this player hears it, with no direction |
| `main_menu`, `lobby`, `round`, `round_end` | ui | What the game itself is doing (`type=ui`) |

An effect with a `rate` runs until the state ends. An effect with no `rate` plays one time at the start of the state.

The vehicle also has the events `engine_start` and `engine_stop`, with `_effect` and `_action`.

### `part.`

On: item, vehicle, prop, body, npc.

| Key | Value | Meaning |
| --- | --- | --- |
| `part.<name>.model`, `part.<name>.texture` | name | The look |
| `part.<name>.attach_point` | name of a point or a bone, or 3 numbers | The place |
| `part.<name>.condition` | condition | When it shows |
| `part.<name>.rotation` | 3 numbers in degrees | How it stands: around right, up and back |
| `part.<name>.spin` | turns each second | A part that turns |
| `part.<name>.spin_axis` | 3 numbers | The line that it turns around. With no value it is up |

### `clip.`

On: item, vehicle, prop, body, npc.

| Key | Value | Meaning |
| --- | --- | --- |
| `clip.<state>` | animation | Plays for a state or an event: `idle`, `use`, `use2`, `fire`, `load`, `open` |

### `point.`

On: item, vehicle, prop, body, bullet, building.

| Key | Value | Meaning |
| --- | --- | --- |
| `point.<name>` | 3 numbers, m | A named place. The game uses `grip`, `left_grip`, `muzzle` and `eject` |

### `name_tag.`

On: vehicle, prop, npc.

| Key | Value | Meaning |
| --- | --- | --- |
| `name_tag.text` | text with `{...}` | The text above the thing |
| `name_tag.range` | m, 0..100 | How far it shows |
| `name_tag.color` | color | The color |

### `script.`

On: item, vehicle, prop, npc, location.

| Key | Value | Meaning |
| --- | --- | --- |
| `script.<name>` | text | A behavior of a script library, with its values |

## 5. Events

Each event gives two keys: `<event>_effect` and `<event>_action`.

| Type | Events |
| --- | --- |
| `item` | `use`, `use_release`, `use2`, `use2_release`, `fire`, `dry_fire`, `load`, `unload`, `pickup`, `drop`, `equip`, `unequip`, `land`, `hit`, `hit_wall`, `hit_body`, `hit_metal`, `hit_vehicle`, `attach`, `detach`, `store`, `retrieve`, `open`, `close`, `locked`, `ring`, `dial`, `destroy` |
| `vehicle` | `use`, `enter`, `exit`, `engine_start`, `engine_stop`, `gear`, `horn`, `crash`, `glass`, `tire`, `open`, `close`, `locked`, `damage`, `destroy` |
| `prop` | `use`, `open`, `close`, `locked`, `store`, `retrieve`, `damage`, `destroy`, `enter`, `exit`, `crash` |
| `body` | `spawn`, `attack`, `move`, `step`, `jump`, `land`, `hurt`, `heal`, `death` |
| `npc` | `use`, `spawn`, `attack`, `move`, `step`, `jump`, `land`, `hurt`, `heal`, `death` |
| `bullet` | `hit`, `hit_wall`, `hit_body`, `hit_metal`, `hit_vehicle`, `expire` |
| `status` | `start`, `tick`, `end` |
| `location` | `enter`, `leave` |
| `fluid` | `enter`, `leave` |
| `shop` | `enter`, `leave`, `open`, `select`, `buy`, `refuse`, `close` |
| `menu` | `open`, `select`, `close` |
| `input` | `press`, `release` |
| `mode` | `start`, `win`, `lose`, `end` |
| `mission` | `start`, `complete`, `fail`, `cancel` |
| `material` | `step`, `hit`, `skid`, `break` |

`use` is the fire button (left-click), and `use2` is the key that loads a magazine (R). The game plays the events `fire`, `dry_fire`, `load` and `unload` of a gun. The other events of a gun are the ones of an item.

## 6. States

A state is on or off. The engine writes the first ones, and an action writes the ones of the mod.

`state.<name>=on` or `off` in an item, a vehicle or a prop makes a state of the mod and says how a new thing starts. A thing has up to 32 of them. A gun gives its states to the pieces on it that have a state with the same name.

Built: `engine`, `skid`, `occupied`, `brake`, `broken`, `open`, `locked` and `held`. The others of this table are a plan.

| Thing | States of the engine |
| --- | --- |
| Vehicle | `engine`, `horn`, `brake`, `reverse`, `skid`, `burning`, `locked`, `occupied` |
| Door, container | `open`, `locked`, `moving` |
| Item | `held`, `aiming`, `reloading`, `ringing` |
| Body, npc | `alive`, `moving`, `bleeding`, `on_foot`, `in_vehicle` |

## 7. Names that a condition and a text can read

A condition writes the name alone (`value.wave>=3`). A text writes it with brackets (`Wave {value.wave}`).

| Name | Value |
| --- | --- |
| `state.<name>` | on or off, of self: a state of section 6, or a state of the mod |
| `value.<name>` | A value of the mod |
| `option.<name>` | An option of the mod |
| `on_foot`, `in_vehicle`, `driver`, `bleeding`, `dead`, `full_health` | on or off, of the user |
| `holding`, `vehicle`, `seat`, `location`, `team`, `tag` | A name, of the user: `holding=knife`, `location=house_area` |
| `status.<name>` | on or off, of the user: the status is there. `status.<mod>:<name>` is a status of another mod |
| `mission.<name>.active`, `mission.<name>.complete` | on or off, of the user: the player has the mission now, or the player or the team completed it in this round |
| `health`, `money`, `ammo`, `speed` | A number, of the user |
| `self.empty`, `self.full`, `self.mass` | Of an item. Empty is no round, no magazine and nothing in it. The mass counts all that it holds |
| `target.<name>`, `self.<name>`, `other.<name>` | The same names, of another thing: `target.tag=dog`, `self.speed>=6m/s` |
| `player.name`, `player.kills`, `player.deaths`, `player.score`, `player.ping` | For a line of a table |
| `entity.name`, `entity.owner` | For a name tag |
| `team.<name>.alive`, `team.<name>.players`, `team.<name>.score` | A number of a team |
| `mode.time_left`, `mode.phase` | The mode that runs |
| `combat` | A number from 0 to 100, of the user: how much the player is in a fight (`type=combat`). `combat` alone is on during the fight, and `combat>=60` is a hard fight |
| `spectator` | on or off, of the user: the player has no living body. The other names are then the ones of the player that the camera follows, but only in a sound |
| `round_time` | A time: what is left of the round, `round_time<1min`. It is false outside of a round |
| `hour` | A number: the clock of the World mode, `hour>=17`. A day goes from 8 to 18. It is false in another mode |
| `night` | on or off: the sun is less than 10 degrees over the horizon. In the World mode this is from 17:20 to 6:40. In the other modes it is always day, but a server can give a client another hour, and the lights and the sounds follow the sun that the player sees |
| `server.players` | The server |

- A text can give a form: `{value.race_time:time}` shows `1:23.4`, and `{value.fare:money}` shows `$1,200`.
- In a text, a `$` with no name after it is only a sign.
- The keys `location`, `destination`, `price` and `amount` of an action can read a value: `destination={value.last_gate}`. The server checks the result as it checks a value of the file.
- A name that reads another player gives nothing when the own human cannot know it (section 10 of the design).

## 8. Files of a mod

| Path | What it is |
| --- | --- |
| `mod.ini` | Section 1 |
| `content/<file>.ini` | The records. One file can have all types |
| `model/<name>.csm`, `texture/<name>.png`, `texture/<name>.dds`, `sound/<name>.wav`, `sound/<name>.ogg` | The assets. A key names them with no folder and no ending |
| `data/building/<name>.sbb`, `data/block/<name>.sbl`, `data/city.sbc` | The map |
| `text/<language>.ini` | The texts of a language |
| `scripts/server/`, `scripts/client/`, `scripts/shared/` | The scripts |
| `CREDITS.txt`, `LICENSE.txt`, `README.md`, `icon.png`, `preview.png` | For people |

## 9. The shops of the game

| Name | The shops |
| --- | --- |
| `overrosa:guns` | Each gun store |
| `overrosa:cars` | Each car dealer |
| `overrosa:clothes` | Each clothes shop |

`shop=overrosa:guns` sells a thing in each of them. A patch with `patch=overrosa:gunshop@147,261` changes only one.

## 10. The old names

No reader takes the old names. A mod of format 1 needs these changes.

| Type | Format 1 | Format 2 |
| --- | --- | --- |
| each | `on_<event>` | `<event>_effect` |
| each | `1`, `0` | `true`, `false` |
| `mod.ini` | `min_api` | goes away |
| `item` | `gun` | goes away: `gun.bullet` makes a gun |
| `item` | `one_handed` | `hold_type` |
| `item` | `fire_delay` | `gun.fire_delay` |
| `item` | `bullet_speed` | `gun.bullet_speed` |
| `item` | `bullet_type` | `gun.bullet` |
| `item` | `spread` | `gun.spread` |
| `item` | `bullet_mass`, `bullet_drag`, `bullet_caliber`, `bullet_length` | `mass`, `drag`, `caliber`, `length` of a `type=bullet` |
| `item` | `client_param` | goes away: it does nothing |
| `item`, `vehicle` | `shop=1` | `shop=overrosa:guns`, `shop=overrosa:cars` |
| `vehicle` | `power` | `drive.power` |
| `vehicle` | `wheel_mass`, `wheel_radius`, `wheel_model`, `wheel_texture` | `wheel.mass`, `wheel.radius`, `wheel.model`, `wheel.texture` |
| `vehicle` | `wheel_ride` | `wheel.ride_height` |
| `vehicle` | `traffic=true` | `traffic=1` |
| `body` | `for` | `applies_to` |
| `effect` | `volume`, `pitch`, `pitch_spread` | `sound_volume`, `sound_pitch` with a range |
| `effect` | `end_size`, `fade` | `size` and `alpha` with `>` |
| `effect` | `life` | `lifetime` |
| `effect` | `at` | `attach_point` |
| `effect` | `with` | `sub_effects` |
| `effect` | `on_land`, `on_end` | `land_effect`, `end_effect` |
