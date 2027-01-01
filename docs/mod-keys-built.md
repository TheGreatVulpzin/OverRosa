# The keys that this build reads

`overrosa_keys` makes this page from the table of the readers. Do not edit it by hand. [mod-keys.md](mod-keys.md) has the keys that are planned too.

A key with the side "server" does not go to a client. A key with no standard value is empty or 0 when a section does not have it. A mod with `unsafe_limits=true` can go past a limit with the mark "open".

## type=item

An item: a gun, a magazine or a thing for the hands.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that a player sees. With no key it is the name of the section |
| `mass` | a mass from 0.001kg to 1000kg (open) | needed | both | The weight |
| `size` | three numbers x, y, z from 0.001m to 32m | needed | both | Width, height, length |
| `model` | a file name with no space, folder or extension or overrosa:name |  | both | The model. A model of the game also brings its picture |
| `texture` | a file name with no space, folder or extension |  | both | The picture of the model |
| `hold_type` | rifle or pistol | rifle | both | How the hands hold a gun: two hands or one hand |
| `ammo` | a whole number from 0 to 1000 |  | both | The rounds of a magazine, the rounds in a new gun with gun.ammo_source=internal, or the uses of the thing |
| `keep_when_empty` | true or false | false | server | An item with no use left stays, and an action with consume=true fails. With false the item goes away |
| `fits_in` | 1 to 16 item names with commas between them, or none |  | both | The items that this item goes into |
| `fits_mount` | the name of a mount | magazine | both | The mount that it goes on, on each item of fits_in |
| `slot_size` | a whole number from 1 to 64 | 1 | server | How many slots of a container it takes |
| `gun.bullet` | bullet name, mod:name, overrosa:name or none |  | both | The bullet. This key makes the item a gun |
| `gun.bullet_speed` | a speed from 0m/s to 6000m/s (open) |  | both | The speed of the bullet |
| `gun.bullet_origin` | center or muzzle | center | both | Where the bullet starts. A bullet from the muzzle can start behind a thin wall |
| `gun.fire_mode` | auto, semi or burst | auto | both | One press fires until the release, one shot, or one burst |
| `gun.fire_delay` | a time from 0s to 10s |  | both | The time between two shots, or between two bursts |
| `gun.trigger_delay` | a time from 17ms to 10s | 2 | both | The time from the press of the trigger to the shot |
| `gun.burst_count` | a whole number from 1 to 16 | 3 | both | The shots of a burst |
| `gun.burst_delay` | a time from 17ms to 10s | 4 | both | The time between two shots of a burst |
| `gun.pellets` | a whole number from 1 to 16 | 1 | both | The bullets of one shot. They use one round |
| `gun.spread` | a number from 0 to 1 (open) |  | both | How far a shot can go from the line: 0.05 is 5 cm after one meter |
| `gun.spread_growth` | a number from 0 to 1 (open) |  | both | What each shot adds to the spread |
| `gun.spread_max` | a number from 0 to 1 (open) | 1 | both | The largest spread |
| `gun.spread_recovery` | a number from 0 to 1 | 0.1 | both | How much of the added spread goes away in one second |
| `gun.moving_spread_scale` | a number from 0 to 10 (open) | 1 | both | The spread of a player that walks or runs. 1 is no change |
| `gun.recoil` | a number from 0 to 1000 (open) | 1 | both | The push on the gun. 1 is normal |
| `gun.recoil_up` | a number from 0 to 1000 (open) |  | both | How much the push turns the muzzle up |
| `gun.recoil_side` | a number from 0 to 1000 (open) |  | both | How much the push turns the muzzle to a random side |
| `gun.ammo_source` | magazine, internal or none | magazine | both | Where the rounds are: in a magazine, or in the gun. With none the gun never ends |
| `gun.capacity` | a whole number from 1 to 1000 | 1 | both | The rounds that an internal gun holds |
| `gun.ammo_item` | item name, mod:name, overrosa:name or none |  | both | The item that fills an internal gun |
| `gun.reload_time` | a time from 0s to 20s |  | both | The time of one load. The gun does not fire in it |
| `gun.reload_count` | a whole number from 0 to 1000 |  | both | The rounds of one load of an internal gun. It loads again until it is full. 0 fills the gun in one load |
| `gun.reload_cancel` | fire |  | both | What stops the load of an internal gun |
| `gun.show_ammo` | true or false | false | both | The display shows the number of rounds in the gun, in place of the two texts |
| `gun.loaded_text` | 1 to 23 printable ASCII characters, or none |  | both | The text under the name of a gun with rounds. With no key it is +magazine, or +ammo for an internal gun |
| `gun.empty_text` | 1 to 23 printable ASCII characters, or none |  | both | The text under the name of an empty gun. With no key it is +empty magazine, or +empty ammo for an internal gun |
| `gun.view_recoil` | an angle from 0deg to 10deg (open) |  | both | How many degrees one shot turns the view of the player up, and up to half of it to a random side |
| `gun.zoom` | a number from 1 to 16 | 2 | both | The zoom while the player aims. The guns of the game have 2 |
| `gun.zoom_spread_scale` | a number from 0 to 1 | 1 | both | The spread while the player aims. 1 is no change |
| `gun.zoom_overlay` | a file name with no space, folder or extension |  | both | The picture over the screen while the player aims. It is a square in the middle, the rest is black, and the gun does not show |
| `<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that starts when the event happens |
| `point.<name>` | three numbers x, y, z from -32m to 32m |  | both | A place on the thing, from its center: right, up, back |
| `<event>_action` | action name, mod:name or none |  | server | The action that runs when the event happens |
| `loop.<state>` | an effect or sound name or a file name with no space, folder or extension or overrosa:name, or 2 to 8 of them with commas between them, or none |  | both | The sounds and the effects that go on while the thing is in the state. They all play together. An effect goes on by its rate |
| `state.<name>` | off or on |  | both | Makes a state of the mod, and says if a new thing has it. action=set_state changes it |
| `light.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the light is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `light.<name>.condition` | a condition such as state.siren or !state.open |  | both | The light is on only when this is true. With no key it is always on |
| `light.<name>.color` | a color such as #FF8000 or 1, 0.5, 0 | 1, 1, 1 | both | The color |
| `light.<name>.range` | a length from 0.1m to 4096m | 10m | both | Where the light ends |
| `light.<name>.brightness` | a number from 0 to 4 | 1 | both | How strong it is. 1 makes a white wall next to it two times as bright in full day |
| `light.<name>.cone_angle` | an angle from 1deg to 179deg |  | both | The width of the beam from side to side. With no key the light goes to all sides |
| `light.<name>.direction` | three numbers x, y, z from -1 to 1 | 0, 0, -1 | both | Where the beam points: right, up, back. With no key it is the front |
| `light.<name>.pattern` | 1 to 32 numbers from 0 to 1 with commas between them, such as 1, 0 |  | both | How the light blinks: a part of the brightness for each step, and then it starts again |
| `light.<name>.pattern_step` | a time from 17ms to 60s | 500ms | both | The time of one step of the pattern |
| `light.<name>.flare_size` | a length from 0m to 64m |  | both | The size of the glow of the lamp itself, so a player sees a siren by day. With no key there is no glow |
| `part.<name>.model` | a file name with no space, folder or extension |  | both | The model |
| `part.<name>.texture` | a file name with no space, folder or extension |  | both | The picture of the model. With no key it is the one of the thing |
| `part.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the part is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `part.<name>.condition` | a condition such as state.siren or !state.open |  | both | The part shows only when this is true. With no key it always shows |
| `part.<name>.rotation` | three numbers x, y, z from -360deg to 360deg |  | both | How the part turns, in degrees around the right, up and back axes, in this order |
| `part.<name>.spin` | a number from -100 to 100 |  | both | How many times it turns in a second. A number below 0 turns the other way |
| `part.<name>.spin_axis` | three numbers x, y, z from -1 to 1 | 0, 1, 0 | both | The line that it spins on, before the rotation: right, up, back |
| `mount.<name>.accepts` | 1 to 64 item names with commas between them, or none |  | both | The items that fit here. An item with fits_in fits too |
| `mount.<name>.item` | item name, mod:name, overrosa:name or none |  | both | The item that a new thing has here. It always fits |
| `mount.<name>.locked` | true or false |  | both | With true the item cannot come off |
| `mount.<name>.rotation` | three numbers x, y, z from -360deg to 360deg |  | both | How the item turns, in degrees around the right, up and back axes, in this order |
| `mount.<name>.title` | 1 to 31 printable ASCII characters |  | both | The name of the place that a player reads |
| `mount.<name>` | three numbers x, y, z from -32m to 32m |  | both | A place that holds one item, from the center: right, up, back. The magazine of a gun goes on mount.magazine |
| `attachment.gun.<key>` | a value of the key of the gun |  | both | Changes a key of the gun that has this item on a mount, with =, *=, += or -= |
| `attachment.point.<name>` | three numbers x, y, z from -32m to 32m |  | both | Moves a point of the gun by this much: right, up, back |
| `attachment.<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect of an event of the gun, in place of its own one |
| `container.slots` | a whole number from 1 to 64 |  | both | How many items it holds. This key makes the item a container |
| `container.accepts` | 1 to 64 item names with commas between them, or none |  | server | The items that go in. With no key each item does. An item with fits_in goes in too |
| `container.rejects` | 1 to 64 item names with commas between them, or none |  | server | The items that do not go in. It wins over container.accepts and fits_in |
| `container.condition` | a condition such as other.empty or other.mass&lt;2kg |  | server | An item goes in only when this is true. self is the container, and other is the item |
| `container.max_mass` | a mass from 0.001kg to 100000kg |  | server | The most weight of all the items in it together |
| `container.max_item_length` | a length from 0.001m to 32m |  | server | The longest item that goes in: the largest of the three numbers of its size |
| `container.nesting` | all, empty or none | all | server | If this container goes into another one: always, only with nothing in it, or never |
| `container.requires_open` | true or false | false | both | The use key opens and closes it, and items go in and out only while it is open |
| `container.open_model` | a file name with no space, folder or extension or overrosa:name |  | both | The model of the open container |
| `container.locked` | true or false | false | server | It starts locked: nothing goes in or out, and it does not open. action=lock changes it |
| `phone.number` | a whole number from 0 to 9999 | 0 | both | The number that calls it: 1000 to 9999. 0 gives each phone a number of its own. This key makes the item a phone |
| `key.unlocks` | 1 to 16 entity names or owned with commas between them, or none |  | both | The vehicles, the doors and the containers that it opens. owned is the one vehicle that the key came with |
| `money.value` | a whole number from 0 to 1000000 |  | both | What one piece is worth at the bank. This key makes the item money |
| `money.max_stack_size` | a whole number from 1 to 255 | 1 | both | How many pieces one item can hold |
| `price` | a whole number from 0 to 1000000 |  | both | The price in each shop |
| `shop` | 1 to 4 shop names with commas between them, or none |  | both | The shops that sell it |

## type=vehicle

A car, a trailer or a thing that the physics moves.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `parent` | overrosa:town, overrosa:town2, overrosa:metro, overrosa:limo, overrosa:turbo, overrosa:turbo_s, overrosa:beamer, overrosa:van, overrosa:minivan, overrosa:truck, overrosa:trailer or overrosa:custom | needed | both | The vehicle that it starts from |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that a player sees. With no key it is the name of the section |
| `mass` | a mass from 1kg to 20000kg (open) |  | both | The weight |
| `scale` | three numbers x, y, z from 0.5 to 2 | 1, 1, 1 | both | Changes the size of the parent: width, height, length |
| `size` | three numbers x, y, z from 0.25m to 16m |  | both | The size in place of the scale |
| `cabin` | a whole number from 1 to 5 |  | both | The shape of the cabin of a car |
| `body` | a whole number from 1 to 4 |  | both | The shape of the body of a car |
| `model` | a file name with no space, folder or extension |  | both | The model |
| `texture` | a file name with no space, folder or extension |  | both | The picture of the model |
| `axle_front` | a number from 0 to 1 |  | both | The place of the front axle on the body |
| `axle_rear` | a number from 0 to 1 |  | both | The place of the rear axle on the body |
| `axle_width` | a length from 0.5m to 4m |  | both | overrosa:custom: the width between the wheels |
| `wheelbase` | a length from 1m to 16m |  | both | overrosa:custom: the length between the axles |
| `frame` | a whole number from 4 to 64 |  | both | overrosa:custom: how many of the first particles are the frame |
| `state` | 0 or 1 |  | both | overrosa:custom: 1 is a car, 0 is a thing that the physics moves |
| `p<n>` | x, y, z from -16 to 16 and a mass from 0.1 to 1000 |  | both | overrosa:custom: a particle |
| `b<n>` | two particle numbers |  | both | overrosa:custom: a bond |
| `f<n>` | 4 particle numbers, armor from 0.1 to 64, window 0 or 1 |  | both | overrosa:custom: a face with 4 corners |
| `t<n>` | 3 particle numbers, armor from 0.1 to 64, window 0 or 1 |  | both | overrosa:custom: a face with 3 corners |
| `w<n>` | 2 particle numbers, place 0 to 1, radius 0.2 to 1, mass 4 to 200, ride -1 to 1 |  | both | overrosa:custom: a wheel |
| `s<n>` | three numbers x, y, z from -16 to 16 |  | both | overrosa:custom: a seat |
| `traffic` | a whole number from 0 to 100 |  | server | How often the traffic uses it, next to the other vehicles of the mods. 0 is never |
| `drive.power` | a number from 0.1 to 4 (open) |  | both | The engine. 1 is the engine of a normal car |
| `wheel.model` | a file name with no space, folder or extension |  | both | The model of each wheel. It keeps the size of its file |
| `wheel.texture` | a file name with no space, folder or extension |  | both | The picture of each wheel |
| `wheel.mass` | a mass from 4kg to 200kg |  | both | The weight of one wheel |
| `wheel.radius` | a length from 0.2m to 1m |  | both | The size of a wheel |
| `wheel.ride_height` | a length from -1m to 1m |  | both | How high the body is |
| `price` | a whole number from 0 to 1000000 |  | both | The price in each shop |
| `shop` | 1 to 4 shop names with commas between them, or none |  | both | The shops that sell it |
| `<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that starts when the event happens |
| `point.<name>` | three numbers x, y, z from -32m to 32m |  | both | A place on the thing, from its center: right, up, back |
| `<event>_action` | action name, mod:name or none |  | server | The action that runs when the event happens |
| `loop.<state>` | an effect or sound name or a file name with no space, folder or extension or overrosa:name, or 2 to 8 of them with commas between them, or none |  | both | The sounds and the effects that go on while the thing is in the state. They all play together. An effect goes on by its rate |
| `state.<name>` | off or on |  | both | Makes a state of the mod, and says if a new thing has it. action=set_state changes it |
| `light.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the light is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `light.<name>.condition` | a condition such as state.siren or !state.open |  | both | The light is on only when this is true. With no key it is always on |
| `light.<name>.color` | a color such as #FF8000 or 1, 0.5, 0 | 1, 1, 1 | both | The color |
| `light.<name>.range` | a length from 0.1m to 4096m | 10m | both | Where the light ends |
| `light.<name>.brightness` | a number from 0 to 4 | 1 | both | How strong it is. 1 makes a white wall next to it two times as bright in full day |
| `light.<name>.cone_angle` | an angle from 1deg to 179deg |  | both | The width of the beam from side to side. With no key the light goes to all sides |
| `light.<name>.direction` | three numbers x, y, z from -1 to 1 | 0, 0, -1 | both | Where the beam points: right, up, back. With no key it is the front |
| `light.<name>.pattern` | 1 to 32 numbers from 0 to 1 with commas between them, such as 1, 0 |  | both | How the light blinks: a part of the brightness for each step, and then it starts again |
| `light.<name>.pattern_step` | a time from 17ms to 60s | 500ms | both | The time of one step of the pattern |
| `light.<name>.flare_size` | a length from 0m to 64m |  | both | The size of the glow of the lamp itself, so a player sees a siren by day. With no key there is no glow |
| `part.<name>.model` | a file name with no space, folder or extension |  | both | The model |
| `part.<name>.texture` | a file name with no space, folder or extension |  | both | The picture of the model. With no key it is the one of the thing |
| `part.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the part is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `part.<name>.condition` | a condition such as state.siren or !state.open |  | both | The part shows only when this is true. With no key it always shows |
| `part.<name>.rotation` | three numbers x, y, z from -360deg to 360deg |  | both | How the part turns, in degrees around the right, up and back axes, in this order |
| `part.<name>.spin` | a number from -100 to 100 |  | both | How many times it turns in a second. A number below 0 turns the other way |
| `part.<name>.spin_axis` | three numbers x, y, z from -1 to 1 | 0, 1, 0 | both | The line that it spins on, before the rotation: right, up, back |

## type=prop

A thing of the world that is no vehicle and no item: a crate, a door or a chest.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that a player sees. With no key it is the name of the section |
| `mass` | a mass from 0.1kg to 20000kg (open) |  | both | The weight. Only a static prop can have no key |
| `size` | three numbers x, y, z from 0.1m to 32m | needed | both | The box that is its body: width, height, length |
| `model` | a file name with no space, folder or extension |  | both | The model. With no key the players see the box |
| `texture` | a file name with no space, folder or extension |  | both | The picture of the model |
| `static` | true or false | false | both | It never moves |
| `health` | a whole number from 1 to 1000000 |  | server | The damage that it takes before it breaks. With no key it does not break |
| `lifetime` | a time from 17ms to 1d |  | both | The time after which it goes away. With no key it stays |
| `prompt` | 1 to 63 printable ASCII characters |  | both | The text that a player sees near it. {use_key} is the use key of the player |
| `open_prompt` | 1 to 63 printable ASCII characters |  | both | The text while a door or a container is closed. With no key it is prompt |
| `close_prompt` | 1 to 63 printable ASCII characters |  | both | The text while a door or a container is open. With no key it is prompt |
| `locked_prompt` | 1 to 63 printable ASCII characters | Locked | both | The text while a door or a container is locked |
| `use_distance` | a length from 0.1m to 16m (open) | 2m | both | How near a player that looks at it must be to use it |
| `door.hinge` | three numbers x, y, z from -16m to 16m |  | both | The place of the hinge, from the center: right, up, back. This key makes the prop a door |
| `door.hinge_axis` | three numbers x, y, z from -1 to 1 | 0, 1, 0 | server | The line that the door turns on: right, up, back. 1, 0, 0 is a hatch |
| `door.max_angle` | an angle from 1deg to 180deg | 90 | server | How many degrees it opens |
| `door.direction` | both, front or back | both | server | The side that it opens to. With both it opens away from the player. The front of a hatch is up |
| `door.speed` | a number from 1 to 720 (open) | 180 | server | How many degrees it turns in a second |
| `door.spring` | a number from 0 to 10 (open) |  | server | The force that closes a door that a player pushed. With 0 it stays where it is |
| `door.close_delay` | a time from 17ms to 3600s |  | server | The time after which an open door closes by itself. With no key it stays open |
| `door.locked` | true or false | false | server | It starts locked. A key with key.unlocks or action=lock changes it |
| `<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that starts when the event happens |
| `point.<name>` | three numbers x, y, z from -32m to 32m |  | both | A place on the thing, from its center: right, up, back |
| `<event>_action` | action name, mod:name or none |  | server | The action that runs when the event happens |
| `loop.<state>` | an effect or sound name or a file name with no space, folder or extension or overrosa:name, or 2 to 8 of them with commas between them, or none |  | both | The sounds and the effects that go on while the thing is in the state. They all play together. An effect goes on by its rate |
| `state.<name>` | off or on |  | both | Makes a state of the mod, and says if a new thing has it. action=set_state changes it |
| `light.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the light is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `light.<name>.condition` | a condition such as state.siren or !state.open |  | both | The light is on only when this is true. With no key it is always on |
| `light.<name>.color` | a color such as #FF8000 or 1, 0.5, 0 | 1, 1, 1 | both | The color |
| `light.<name>.range` | a length from 0.1m to 4096m | 10m | both | Where the light ends |
| `light.<name>.brightness` | a number from 0 to 4 | 1 | both | How strong it is. 1 makes a white wall next to it two times as bright in full day |
| `light.<name>.cone_angle` | an angle from 1deg to 179deg |  | both | The width of the beam from side to side. With no key the light goes to all sides |
| `light.<name>.direction` | three numbers x, y, z from -1 to 1 | 0, 0, -1 | both | Where the beam points: right, up, back. With no key it is the front |
| `light.<name>.pattern` | 1 to 32 numbers from 0 to 1 with commas between them, such as 1, 0 |  | both | How the light blinks: a part of the brightness for each step, and then it starts again |
| `light.<name>.pattern_step` | a time from 17ms to 60s | 500ms | both | The time of one step of the pattern |
| `light.<name>.flare_size` | a length from 0m to 64m |  | both | The size of the glow of the lamp itself, so a player sees a siren by day. With no key there is no glow |
| `part.<name>.model` | a file name with no space, folder or extension |  | both | The model |
| `part.<name>.texture` | a file name with no space, folder or extension |  | both | The picture of the model. With no key it is the one of the thing |
| `part.<name>.attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where the part is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center |
| `part.<name>.condition` | a condition such as state.siren or !state.open |  | both | The part shows only when this is true. With no key it always shows |
| `part.<name>.rotation` | three numbers x, y, z from -360deg to 360deg |  | both | How the part turns, in degrees around the right, up and back axes, in this order |
| `part.<name>.spin` | a number from -100 to 100 |  | both | How many times it turns in a second. A number below 0 turns the other way |
| `part.<name>.spin_axis` | three numbers x, y, z from -1 to 1 | 0, 1, 0 | both | The line that it spins on, before the rotation: right, up, back |
| `container.slots` | a whole number from 1 to 64 |  | both | How many items it holds. This key makes the item a container |
| `container.accepts` | 1 to 64 item names with commas between them, or none |  | server | The items that go in. With no key each item does. An item with fits_in goes in too |
| `container.rejects` | 1 to 64 item names with commas between them, or none |  | server | The items that do not go in. It wins over container.accepts and fits_in |
| `container.condition` | a condition such as other.empty or other.mass&lt;2kg |  | server | An item goes in only when this is true. self is the container, and other is the item |
| `container.max_mass` | a mass from 0.001kg to 100000kg |  | server | The most weight of all the items in it together |
| `container.max_item_length` | a length from 0.001m to 32m |  | server | The longest item that goes in: the largest of the three numbers of its size |
| `container.nesting` | all, empty or none | all | server | If this container goes into another one: always, only with nothing in it, or never |
| `container.requires_open` | true or false | false | both | The use key opens and closes it, and items go in and out only while it is open |
| `container.open_model` | a file name with no space, folder or extension or overrosa:name |  | both | The model of the open container |
| `container.locked` | true or false | false | server | It starts locked: nothing goes in or out, and it does not open. action=lock changes it |
| `price` | a whole number from 0 to 1000000 |  | both | The price in each shop |
| `shop` | 1 to 4 shop names with commas between them, or none |  | both | The shops that sell it |

## type=body

A skinned body that the server can give to a human.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `model` | a file name with no space, folder or extension | needed | both | The name of the body files: model/&lt;name>_0.csm and the next parts |
| `applies_to` | human, item or prop | human | both | What the body is for |
| `default` | true or false |  | both | Each human that gets no other body has this one |
| `group.<name>` | variants as name:part+part or none |  | both | A group of parts with its variants |
| `hit_mode` | base, model or manual | base | both | Where the hit spheres come from |
| `hit<n>` | a length from 0.05m to 0.75m |  | both | The hit radius of the bone n, for hit_mode=manual |
| `first_person` | one or more of full, arms, legs, torso, head or none |  | both | What the player sees of the own body |
| `hands` | follow, fit or none |  | both | How the hands go to an item |
| `shoulder` | a number from 0 to 1 |  | both | The part of the turn of the arm that the shoulder follows |
| `scale` | a number from 0.5 to 2 |  | both | The size on the screen, from the floor up. The hit spheres and the physics stay |
| `skinning` | linear or dual | linear | both | How the skin bends. With dual a twist keeps the volume, and the cost is a little higher |

## type=bullet

A bullet that a gun can name.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `mass` | a mass from 0.0005kg to 100000kg (open) | needed | both | The weight. With the speed it gives the damage |
| `drag` | a number from 0 to 0.1 | needed | both | How the air slows it |
| `caliber` | a length from 0.001m to 0.05m | needed | both | The width |
| `length` | a length from 0.005m to 0.2m | needed | both | The length |
| `damage_scale` | a number from 0 to 100 (open) | 1 | both | The damage. 1 is the damage of the game |
| `damage_scale.head` | a number from 0 to 100 (open) | 1 | both | The damage to a head, on top of damage_scale. The game already does more there |
| `damage_scale.torso` | a number from 0 to 100 (open) | 1 | both | The damage to a torso |
| `damage_scale.arm` | a number from 0 to 100 (open) | 1 | both | The damage to an arm |
| `damage_scale.leg` | a number from 0 to 100 (open) | 1 | both | The damage to a leg |
| `damage_scale.vehicle` | a number from 0 to 100 (open) | 1 | both | The damage to a vehicle |
| `stun` | a number from 0 to 100 (open) | 3 | both | How long the target loses its balance: ticks for each point of damage. The Magnum has 6 |
| `bleed_chance` | a number from 0 to 1 |  | both | The chance that the target bleeds. With no key a harder hit bleeds more often |
| `push` | a number from 0 to 1000 (open) | 1 | both | The push on the target. 1 is normal |
| `gravity` | a number from -2 to 4 (open) | 1 | both | How the bullet falls. 1 is the gravity of the game |
| `lifetime` | a time from 100ms to 30s | 10s | both | The end of the flight |
| `<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that starts when the event happens |
| `point.<name>` | three numbers x, y, z from -32m to 32m |  | both | A place on the thing, from its center: right, up, back |
| `<event>_action` | action name, mod:name or none |  | server | The action that runs when the event happens |

## type=effect

A thing that shows, sounds or flies.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `sound` | a sound name or a file name with no space, folder or extension |  | both | What the player hears: a sound or a file |
| `sound_volume` | a number from 0 to 4, or low..high | 1 | both | The volume |
| `sound_pitch` | a number from 0.25 to 4, or low..high | 1 | both | The pitch. A range such as 0.9..1.1 keeps a sound that comes often from being boring |
| `texture` | a file name with no space, folder or extension |  | both | A flat picture, or the paint of the model |
| `model` | a file name with no space, folder or extension or overrosa:name, or 2 to 8 of them with commas between them |  | both | A piece that flies and stays on the ground. With more than one model each piece takes one of them by chance |
| `delay` | a time from 0s to 3600s, or low..high |  | both | The time before the start |
| `count` | a whole number from 0 to 64 | 1 | both | How many start at the same time. With rate and no count it is 0 |
| `rate` | a number from 0.01 to 1000 |  | both | How many start in each second |
| `duration` | a time from 17ms to 3600s |  | both | How long the rate runs. With no key it is one second. In loop.&lt;state> it runs until the state ends |
| `lifetime` | a time from 17ms to 3600s, or low..high |  | both | How long each picture or piece stays. With no key a picture has 4 ticks, and a piece or a mark on a surface stays until the game needs its place |
| `scale` | a number from 0.01 to 100 | 1 | both | The size of the whole effect, with its sub_effects |
| `time_scale` | a number from 0.01 to 100 | 1 | both | How fast the whole effect runs, with its sub_effects: 0.5 is slow motion, and 2 is two times as fast. A large explosion looks right when it is slow |
| `condition` | a condition such as height&lt;3m |  | both | The effect plays only when this is true. height is how far its place is over the ground, and the scale of the effect counts |
| `attach_point` | the name of a point, or three lengths: right, up, back |  | both | Where it starts: a point of the thing, or a place in its axes |
| `shape` | point, box, sphere or disc | point | both | The form that the parts start in |
| `shape_size` | a length from 0m to 1024m, or three of them: width, height, length |  | both | The width, the height and the length of the shape |
| `follow` | true or false |  | both | It moves with the thing. With no key a picture does and a piece does not |
| `velocity` | three numbers x, y, z from -240m/s to 240m/s |  | both | The speed at the start: right, up, back |
| `speed` | a speed from -240m/s to 240m/s, or low..high |  | both | The speed away from the middle of the shape. Below 0 it goes to the middle |
| `spread` | a speed from 0m/s to 240m/s |  | both | A random speed in every direction |
| `gravity` | a number from -8 to 8 |  | both | 1 is the gravity of the game. A picture has 0 with no key, and a piece has 1. Below 0 it goes up |
| `drag` | a number from 0 to 1 |  | both | The part of the speed that the air takes in each second. A piece has 0.14 with no key |
| `turbulence` | a speed from 0m/s to 240m/s |  | both | How fast moving air pushes it around |
| `vortex` | a speed from -240m/s to 240m/s |  | both | The parts roll around a ring in the shape, as in the cap of a mushroom cloud: up in the middle, out, and down on the outside. Below 0 it rolls the other way |
| `angle` | an angle from -360deg to 360deg, or low..high |  | both | How it is turned at the start |
| `spin` | a number from -60 to 60, or low..high |  | both | The turns in each second. With no key a piece turns like a casing |
| `collision` | none, expire, bounce or stick |  | both | What it does when it hits the world. With no key a picture goes through (none) and a piece has bounce |
| `bounce` | a number from 0 to 1 | 0.375 | both | The part of the speed that comes back from a surface |
| `friction` | a number from 0 to 1 | 0.7 | both | How a surface slows it |
| `size` | a length from 0m to 1024m, low..high, or 2 to 8 of them with > between them | 0.25 | both | The largest side. With no key a piece has the size of its model |
| `color` | a color such as #FF8000 or 1, 0.5, 0, or 2 to 8 of them with > between them | 1, 1, 1 | both | The color over the life |
| `alpha` | a number from 0 to 1, low..high, or 2 to 8 of them with > between them | 1 | both | 0 shows nothing, and 1 hides what is behind. 1 > 0 goes away slowly |
| `glow` | true or false |  | both | Its light adds to the scene. Black then shows nothing. With no key a picture has it and a piece does not |
| `facing` | camera, velocity, surface or up |  | both | The direction that it looks in: at the camera, along its way, flat on the nearest surface, or up. With no key a picture looks at the camera |
| `stretch` | a number from 0 to 10 |  | both | Makes it longer with its speed: the seconds of its way that it covers |
| `frames` | two whole numbers from 1 to 64: columns, rows |  | both | The texture holds more than one picture, and they show one after the other |
| `frame_rate` | a number from 0.1 to 60 |  | both | The frames in each second. With no key all of them show in one life |
| `frame_blend` | true or false | false | both | A frame goes over into the next one |
| `shading` | none, smooth, cartoon or flat |  | both | The light of the world on it: none, smooth, a few steps (cartoon), or one light for the whole picture (flat). With no key a picture has none and a piece has smooth |
| `outline` | a length from 0m to 4m |  | both | The width of a line around it |
| `outline_color` | a color such as #FF8000 or 1, 0.5, 0 | 0, 0, 0 | both | The color of the line |
| `soft_edge` | a length from 0m to 16m |  | both | How far from a wall it starts to go away, so the wall does not cut it |
| `cast_shadow` | true or false | false | both | It has a shadow in the sun. A picture has the shadow of a ball |
| `light` | a number from 0 to 4, low..high, or 2 to 8 of them with > between them |  | both | How much light it gives to the ground, the walls and the things around. The light goes through walls. An effect with this key alone is a light that nobody sees |
| `light_color` | a color such as #FF8000 or 1, 0.5, 0, or 2 to 8 of them with > between them | 1, 1, 1 | both | The color of the light over the life |
| `light_range` | a length from 0.1m to 4096m | 8 | both | How far away the light ends |
| `shake` | a number from 0 to 4 |  | both | How much the camera shakes near it. 1 is strong, and above 1 is too much on purpose |
| `shake_range` | a length from 0.1m to 4096m | 32 | both | How far away the camera still shakes |
| `shake_duration` | a time from 17ms to 3600s | 0.5s | both | How long the camera shakes. The shake gets weaker until the end |
| `shake_frequency` | a number from 0.1 to 60 | 20 | both | How many times in a second the camera changes its direction. A low number is slow and heavy, and a high number is hard and fast |
| `shake_wave_speed` | a speed from 0m/s to 10000m/s | 343m/s | both | How fast the shake goes out, so a far camera shakes later. The usual speed is the one of sound. With 0 every camera shakes at once |
| `sub_effects` | 1 to 16 effect or sound names with commas between them, or none |  | both | More effects that start with it |
| `random_effects` | 1 to 16 effect or sound names with commas between them, each with a weight such as name*3 or with no weight, or none |  | both | One of these effects starts with it, by chance |
| `trail_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that each picture or piece leaves on its way. The rate of that effect says how often, and it is 20 with no key |
| `land_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect of a hit on the world |
| `end_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect at the end of the life |
| `stop_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | In loop.&lt;state>: the effect at the end of the state |
| `rate_by_<input>` | 1 to 8 pairs input:result, such as 0m:1, 150m:0 |  | both | A factor for the rate for each value of the input, such as more smoke from a fast engine |
| `size_by_<input>` | 1 to 8 pairs input:result, such as 0m:1, 150m:0 |  | both | A factor for the size of a new picture or piece for each value of the input |
| `alpha_by_<input>` | 1 to 8 pairs input:result, such as 0m:1, 150m:0 |  | both | A factor for the alpha of a new picture or piece for each value of the input |

## type=action

Something that happens in the game.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The text of its button in a shop |
| `action` | heal, damage, blast, give, take, money, spawn, remove, launch, wait, message, refill, attach, detach, open, lock, add_status, remove_status, teleport, start_mission, complete_mission, fail_mission, cancel_mission, complete_objective, add_mission_progress, show_objective or set_state | needed | server | What it does |
| `target` | user, self, other, aim, owner, owned, nearby, team or all |  | server | Who or what it changes. With no key it is the usual one of the action |
| `condition` | a condition such as bleeding or target.health&lt;50 |  | server | The action fails when this is not true |
| `price` | a whole number from 0 to 1000000 |  | both | The money that it takes from the user |
| `consume` | true or false | false | server | It takes one use of the item |
| `cooldown` | a time from 0s to 3600s |  | server | The time before the same user can run it again |
| `chance` | a number from 0 to 1 | 1 | server | The chance that it works |
| `repeat_count` | a whole number from 1 to 1000 | 1 | server | How many times it runs |
| `repeat_delay` | a time from 17ms to 60s | 1s | server | The time between two runs |
| `effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear when it works |
| `message` | 1 to 127 printable ASCII characters |  | server | A text on the screen of the target when it works |
| `next` | action name, mod:name, overrosa:name or none |  | server | The action that runs after it, when it works |
| `fail_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when it fails |
| `fail_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear when it fails |
| `range` | a length from 0m to 100m (open) | 3m | server | How far target=aim reaches |
| `radius` | a length from 0.5m to 1000m (open) | 5m | server | How far target=nearby and a blast reach |
| `amount` | a whole number from -1000000 to 1000000 |  | server | Health, money, uses or progress. A refill with no key fills the item, and a progress with no key is 1 |
| `stop_bleeding` | true or false | false | server | A heal also ends the bleeding |
| `revive` | true or false | false | server | A heal also works on a player with no health left |
| `damage` | a whole number from 0 to 10000 (open) |  | server | Points of health. In a blast it is the damage in the center |
| `damage.head` | a whole number from 0 to 10000 (open) |  | server | The damage for a hit on the head, in place of damage |
| `damage.torso` | a whole number from 0 to 10000 (open) |  | server | The damage for a hit on the torso |
| `damage.arm` | a whole number from 0 to 10000 (open) |  | server | The damage for a hit on an arm |
| `damage.leg` | a whole number from 0 to 10000 (open) |  | server | The damage for a hit on a leg |
| `damage.vehicle` | a whole number from 0 to 10000 (open) |  | server | The damage to a vehicle |
| `bleed_chance` | a number from 0 to 1 |  | server | The chance that the target bleeds |
| `stun` | a number from 0 to 100 (open) |  | server | How long the target loses its balance: ticks for each point of damage |
| `push` | a speed from 0m/s to 100m/s (open) |  | server | The speed that a person gets, away from the place. A heavier thing gets less |
| `push_up` | a speed from 0m/s to 100m/s (open) |  | server | More speed straight up, so a blast throws things in the air |
| `push.vehicle` | a speed from 0m/s to 100m/s (open) |  | server | The speed that a vehicle gets, in place of push. Its mass does not count |
| `push_up.vehicle` | a speed from 0m/s to 100m/s (open) |  | server | The speed straight up that a vehicle gets, in place of push_up. Its mass does not count |
| `ragdoll_time` | a time from 0s to 60s |  | server | How long the body of a person is limp, also with no damage. In a blast it is the time in the center |
| `falloff` | a number from 0 to 16 | 1 | server | How the force of a blast ends with the distance: 0 is full up to the radius, 1 is a straight line, 2 falls faster near the center |
| `wave_speed` | a speed from 0m/s to 10000m/s | 343m/s | server | How fast a blast goes out, so it comes later to a thing far away. The usual speed is the one of sound. With 0 it is everywhere at once |
| `glass_range` | a length from 0m to 4096m |  | server | How far away a blast breaks the windows of buildings and vehicles. With no key it is the radius, and 0 breaks none. Behind a wall it is half |
| `entity` | entity name, mod:name, overrosa:name or none |  | server | The item, the vehicle or the prop that it makes, gives, takes or removes |
| `count` | a whole number from 1 to 100 | 1 | server | How many |
| `speed` | a speed from 0m/s to 1000m/s (open) |  | server | The speed of a thing that it launches |
| `spread` | a number from 0 to 1 |  | server | How far the direction can change |
| `mount` | the name of a mount, such as sight |  | server | The mount of the item that takes the piece or gives it back |
| `value` | on, off or toggle | on | server | Opens or locks the door or the container or starts the state (on), closes, unlocks or ends it (off), or changes it (toggle) |
| `state` | the name of a state of a mod, such as siren |  | server | The state of the target that it changes (state.&lt;name>) |
| `status` | status name, mod:name or none |  | server | The status that it gives to a player or takes away |
| `duration` | a time from 17ms to 365d |  | server | How long the status stays, in place of the duration of the status |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where the thing appears, in place of the target. It takes the next free place |
| `destination` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where the player goes. It takes the next free place |
| `mission` | 1 to 32 mission names with commas between them, or none |  | server | The mission that it starts or changes. With more than one, such as #tag, a start takes one by weight |
| `objective` | the name of an objective, such as fuel |  | server | The objective of the mission. With no key it is the first one |
| `time` | a time from 17ms to 3600s |  | server | How long a wait takes |
| `progress_text` | 1 to 47 printable ASCII characters |  | server | The user sees a bar with this text while the wait runs |
| `end_condition` | a condition such as on_foot or self.ammo>0 |  | server | The wait also ends when this is true |
| `cancel_events` | one or more of use, use_release, use2, use2_release, fire, load, unload, pickup, drop, equip, unequip, land, attach, detach, store, retrieve, open, close, locked, ring, dial, damage, destroy, engine_start, engine_stop, hurt, move or death |  | server | What stops the wait: something that happens to the user or to the item. Then next does not run |
| `cancel_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when the wait stops |
| `cancel_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear when the wait stops |

## type=status

Something that a player has for a time: a poison, a burn or a boost.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that the player sees. With no key it is the name of the section |
| `icon` | a file name with no space, folder or extension |  | both | The picture that the player sees |
| `duration` | a time from 17ms to 365d |  | server | How long it stays. With no key it stays until something takes it away |
| `stacking` | refresh, extend or ignore | refresh | server | What a second dose does: the longer time counts (refresh), the times add up (extend), or nothing (ignore) |
| `max_duration` | a time from 17ms to 365d |  | server | The longest time that stacking=extend can reach |
| `tick_delay` | a time from 17ms to 3600s | 1s | server | The time between two ticks: tick_action and tick_effect |
| `walk_scale` | a number from 0 to 10 (open) | 1 | server | The speed on foot. 1 is normal |
| `run_scale` | a number from 0 to 10 (open) | 1 | server | The speed of a run. With no key it is walk_scale |
| `jump_scale` | a number from 0 to 10 (open) | 1 | server | The speed of a jump. 1 is normal, and 0 is no jump |
| `damage_scale` | a number from 0 to 10 (open) | 1 | server | The damage that the player receives. 1 is normal, and 0 is none |
| `damage_scale.head` | a number from 0 to 10 (open) |  | server | The damage of a hit on the head, in place of damage_scale |
| `damage_scale.torso` | a number from 0 to 10 (open) |  | server | The damage of a hit on the torso |
| `damage_scale.arm` | a number from 0 to 10 (open) |  | server | The damage of a hit on an arm |
| `damage_scale.leg` | a number from 0 to 10 (open) |  | server | The damage of a hit on a leg |
| `screen_color` | a color with its alpha such as #FF800080 or 1, 0.5, 0, 0.5 |  | both | A color over the screen of the player: red, green, blue, alpha |
| `keep_on_death` | true or false | false | server | The player keeps it after a death |
| `keep_on_round_end` | true or false | false | server | The player keeps it in the next round |
| `keep_on_disconnect` | true or false | false | server | A player that leaves and comes back with no body keeps it |
| `<event>_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The effect that starts when the event happens |
| `<event>_action` | action name, mod:name or none |  | server | The action that runs when the event happens |
| `loop.<state>` | a sound name or a file name with no space, folder or extension, or 2 to 8 of them with commas between them, or none |  | both | The sounds that go on while the thing is in the state. They play together, each with its own volume and pitch |

## type=shop

A shop at a place of the map.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that the player sees. With no key it is the name of the section |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter | needed | server | Where the shop is: buildings by their file or their label, named points of a building, locations, and props |
| `buy_list` | 1 to 256 product names with commas between them, or none |  | both | What a player can buy |
| `tab.<name>` | 1 to 256 product names with commas between them, or none |  | both | What a player can buy in a tab of the shop |
| `sell_list` | 1 to 256 item names with commas between them, or none |  | both | The items that a player can sell to the shop |
| `price.<name>` | a whole number from 0 to 1000000 |  | both | The price of a thing in this shop |
| `sell_price.<name>` | a whole number from 0 to 1000000 |  | both | The money that a player gets for a thing. With no key it is half of the price |
| `stock.<name>` | a whole number from 1 to 9999 |  | both | How many the shop has until the next restock |
| `price_scale` | a number from 0 to 100 | 1 | both | All the prices of the shop. 1 is normal |
| `restock_time` | a time from 17ms to 1d |  | server | The time from the first sale until the stock is full again. With no key a new round fills it |
| `buy_limit` | a whole number from 1 to 100 |  | server | How many things one player can buy here. With no key it is the limit of the game |
| `buy_limit_time` | a time from 17ms to 1d |  | server | The time after which the buy_limit starts again. With no key it starts again when the game resets the purchases |
| `open_hours` | two different hours from 0 to 24, such as 8..18 |  | server | The hours of the day when the shop is open |
| `condition` | a condition such as on_foot or money>=100 |  | server | The player can use the shop only when this is true |
| `delivery_spawn` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where a vehicle or a prop of the shop appears. It takes the next free place. With no key it comes in front of the player |
| `buy_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs after a purchase |
| `buy_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear after a purchase |
| `sell_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs after a player sold something |
| `sell_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear after a player sold something |

## type=location

A place of the map: its rules, and the building that stands there.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | both | A place that the map or a mod already has: a building, a point or an area of it, a location, a spawn point or a prop |
| `position` | x, z on the ground, or x, y, z |  | both | The place in the world. With a location it starts at the middle of its floor, and it turns with the building |
| `heading` | an angle from -360deg to 360deg |  | both | The direction. 0 looks to the smaller z, and 90 to the larger x |
| `size` | three numbers x, y, z from 0m to 8192m |  | both | The box: width, height, depth. The place is the middle of its floor, and a height of 0 has no limit |
| `radius` | a length from 0.5m to 4096m |  | both | A round location with no limit of height, in place of size |
| `building` | a file name with no space, folder or extension or overrosa:name, or none |  | both | The building that stands here from the next round on. With position it is a new one. With only location it takes the place of the building there, and none takes that one away |
| `triggered_by` | human, driver, vehicle, item or all | human | server | What starts the events of the location |
| `condition` | a condition such as on_foot or money>=100 |  | server | The location counts only for a player with this true |
| `status` | status name, mod:name or none |  | server | The status that a player has inside. A status with a duration runs out after the player leaves, and any other one ends at once |
| `allow_weapons` | true or false | true | server | With false, a player inside cannot fire a gun |
| `enter_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when something comes in |
| `leave_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when something goes out |
| `enter_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear when something comes in |
| `leave_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players see and hear when something goes out |
| `loop.<state>` | an effect or sound name or a file name with no space, folder or extension or overrosa:name, or 2 to 8 of them with commas between them, or none |  | both | The sounds and the effects that go on while the thing is in the state. They all play together. An effect goes on by its rate |

## type=spawn_point

A place where players and things appear.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | A place that the map or a mod already has: a building, a point or an area of it, a location, a spawn point or a prop |
| `position` | x, z on the ground, or x, y, z |  | server | The place in the world. With a location it starts at the middle of its floor, and it turns with the building |
| `heading` | an angle from -360deg to 360deg |  | server | The direction. 0 looks to the smaller z, and 90 to the larger x |
| `radius` | a length from 0m to 64m |  | server | Any free place in this circle |
| `weight` | a whole number from 1 to 1000 | 1 | server | How often the game takes it, next to the other ones |
| `player_start` | true or false | false | server | A new player of the world mode can start here |

## type=placement

A thing that stands on the map.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | A place that the map or a mod already has: a building, a point or an area of it, a location, a spawn point or a prop |
| `position` | x, z on the ground, or x, y, z |  | server | The place in the world. With a location it starts at the middle of its floor, and it turns with the building |
| `heading` | an angle from -360deg to 360deg |  | server | The direction. 0 looks to the smaller z, and 90 to the larger x |
| `entity` | entity name, mod:name, overrosa:name or none | needed | server | The item, the vehicle or the prop that stands here |
| `color` | black, red, blue, gray, white or gold | black | server | The paint of a vehicle |
| `locked` | true or false | false | server | The door, the chest or the container starts locked |
| `respawn_time` | a time from 17ms to 1d |  | server | How long after the thing is gone a new one comes. With no key it comes back with a new round |
| `max_count` | a whole number from 1 to 100 | 1 | server | How many of the things from this place can be in the world. Above 1 a new one also comes when a player took the last one away |

## type=light

A light on the map with no thing.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | both | A place that the map or a mod already has: a building, a point or an area of it, a location, a spawn point or a prop |
| `position` | x, z on the ground, or x, y, z |  | both | The place in the world. With a location it starts at the middle of its floor, and it turns with the building |
| `heading` | an angle from -360deg to 360deg |  | both | The direction. 0 looks to the smaller z, and 90 to the larger x |
| `color` | a color such as #FF8000 or 1, 0.5, 0 | 1, 1, 1 | both | The color |
| `range` | a length from 0.1m to 4096m | 10m | both | Where the light ends |
| `brightness` | a number from 0 to 4 | 1 | both | How strong it is. 1 makes a white wall next to it two times as bright in full day |
| `cone_angle` | an angle from 1deg to 179deg |  | both | The width of the beam from side to side. With no key the light goes to all sides |
| `direction` | three numbers x, y, z from -1 to 1 | 0, 0, -1 | both | Where the beam points: right, up, back. With no key it is the front |
| `pattern` | 1 to 32 numbers from 0 to 1 with commas between them, such as 1, 0 |  | both | How the light blinks: a part of the brightness for each step, and then it starts again |
| `pattern_step` | a time from 17ms to 60s | 500ms | both | The time of one step of the pattern |
| `flare_size` | a length from 0m to 64m |  | both | The size of the glow of the lamp itself, so a player sees a siren by day. With no key there is no glow |
| `condition` | a condition such as night or hour>=18 |  | both | The light is on only when this is true. With no key it is always on |
| `inside_only` | true or false | false | both | With true, the light does not go out of the building, the area, the block or the size of its location |
| `delay` | a time from 0s to 3600s, or low..high |  | both | The time before the light goes on or off after its condition changes. With low..high, each copy of the light has its own time |

## type=team

A company, or another team that a player can join.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that the players see. With no key it is the name of the section |
| `short_title` | 1 to 31 printable ASCII characters |  | both | The name in the list of the phone numbers. With no key it is title |
| `icon` | a file name with no space, folder or extension |  | both | The picture in the circle of the base on the map |
| `color` | a color such as #FF8000 or 1, 0.5, 0 | 1, 1, 1 | both | The color of the team |
| `base` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter | needed | both | The base: a building or a location. With none the team has no base, and nobody can join it |
| `join_location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where a player with no team joins. With no key it is the room area1 of the base, or the whole base |
| `vehicle_spawn` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where the vehicles of the team appear. With no key they are the places of a base of the game |
| `player_spawn` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | server | Where the players of the team start a round. With no key it is the room where they join |
| `phone_number` | a whole number from 1000 to 9998 |  | both | The number of the first phone of the team. The second one has the next number. With no key the game gives a free number |
| `shares` | true or false | true | both | The team is a company with shares. With false it has only its account |
| `join_rule` | manager, open or closed | manager | server | Who can join at the place: the first player and then only with the manager there (manager), each player (open), or nobody (closed) |
| `max_players` | a whole number from 1 to 256 |  | server | How many players the team takes. With no key there is no limit |
| `manager_message` | 1 to 63 printable ASCII characters, or none | {player} is now manager of {team} | server | All the players read it when the team gets a manager. A message can have {team}, {player}, {players} and {max_players} |
| `join_message` | 1 to 63 printable ASCII characters, or none | You are now a member of {team} | server | A player reads it after the join of a team with a manager |
| `closed_message` | 1 to 63 printable ASCII characters, or none | {team} closed | server | A player with no team reads it at the place of a team with join_rule=closed |
| `full_message` | 1 to 63 printable ASCII characters, or none | {team} full: {players}/{max_players} | server | A player with no team reads it at the place of a team with max_players players |
| `manager_away_message` | 1 to 63 printable ASCII characters, or none |  | server | A player with no team reads it at the place while the manager is not there. With no key nothing shows |

## type=mission

Something that teams, a player or all the players do for a reward.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that the players read. With no key it is Acquisition (deliver) or Transaction (trade) |
| `objective` | none, deliver, trade or enter | none | both | What the game does by itself: bring an item to a place (deliver), get an item from another team (trade), be in a place (enter) |
| `scope` | team, player or server | team | both | Who has the mission: teams, one player, or all the players of the server |
| `description` | 1 to 255 printable ASCII characters |  | both | What the mission says. It can have {item}, {vehicle}, {location}, {destination}, {team}, {partner}, {reward}, {money}, {progress} and {goal}. A mission with a list of objectives can have no description |
| `goal` | a whole number from 1 to 1000000 |  | both | How many: items to deliver, players in the place, or the progress that actions add. With no key it is 1 |
| `complete_condition` | a condition such as on_foot or money>=100 |  | both | The objective is complete when this is true for one player of the mission |
| `items` | 1 to 32 item names with commas between them, or none |  | both | The items that the mission can take. It takes one by chance for each item that it needs |
| `location` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | both | Where the item appears, or the place to enter. With more places the mission takes one by chance |
| `destination` | places such as overrosa:bar1@169,82, restaurant or restaurant.counter |  | both | Where the item goes. With no key it is the bank of the own base |
| `vehicle` | vehicle name, mod:name, overrosa:name or none |  | both | The item is in this vehicle, and it drives around the city |
| `guard_count` | a whole number from 0 to 16, or two of them such as 2..5 |  | server | How many guards with guns are at the place |
| `teams` | 1 to 32 team names with commas between them, or none |  | server | The teams that can get the mission. With no key they are the teams with shares |
| `min_teams` | a whole number from 1 to 64 |  | server | The mission needs this many teams with players |
| `max_teams` | a whole number from 1 to 64 |  | server | The mission takes at most this many teams. With no key there is no limit |
| `reward` | a whole number from 0 to 1000000, or two of them such as 1000..4000 |  | server | The money for the players that complete it. 1000..4000 is a number by chance |
| `reward_split` | each, split or carrier | each | server | Each player gets all of the reward (each), a part of it (split), or only the player that completes the mission gets it (carrier) |
| `share_price_change` | a number from -1 to 1 |  | both | The change of the price of a share of the team that completes it: 0.05 is 5 percent. With no key it follows the reward |
| `rival_share_price_change` | a number from -1 to 1 |  | both | The change for the other teams of the mission. With no key a trade takes the half of share_price_change |
| `weight` | a whole number from 0 to 1000 |  | server | How often the game chooses it. With 0 only an action starts it. The limo of the game has 50, and the building 30 |
| `time_limit` | a time from 17ms to 1d |  | server | The mission fails after this time |
| `condition` | a condition such as on_foot or money>=100 |  | server | The mission can start only when this is true for a player of the team, or for the player |
| `fail_condition` | a condition such as on_foot or money>=100 |  | server | The mission fails when this is true for one player of the mission |
| `repeat` | a whole number from 1 to 1000 |  | server | How many times a team or a player can have it in a round. With no key there is no limit |
| `cooldown` | a time from 17ms to 1d |  | server | The time after its end before the same team or player can have it again |
| `start_message` | 1 to 63 printable ASCII characters |  | server | The players of the mission read it at the start |
| `complete_message` | 1 to 63 printable ASCII characters |  | server | The players that completed the mission read it |
| `fail_message` | 1 to 63 printable ASCII characters |  | server | The players read it when the mission fails, and when another team completed it |
| `start_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when the mission starts |
| `start_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players of the mission see and hear when the mission starts |
| `complete_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when the mission is complete |
| `complete_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players of the mission see and hear when the mission is complete |
| `fail_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when the mission fails |
| `fail_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players of the mission see and hear when the mission fails |
| `cancel_action` | action name, mod:name, overrosa:name or none |  | server | The action that runs when an action cancels the mission |
| `cancel_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | What the players of the mission see and hear when an action cancels the mission |
| `role.<name>.team_count` | a whole number from 1 to 64 |  | both | How many teams have this role. With no key it is 1, and the last role takes the teams that are left |
| `role.<name>.description` | 1 to 255 printable ASCII characters |  | both | The description for a team with this role |
| `role.<name>.reward` | a whole number from 0 to 1000000, or two of them such as 1000..4000 |  | both | The reward for a team with this role, in place of reward |
| `role.<name>.money` | a whole number from 0 to 1000000 |  | both | The money that the account of the team gets for the mission. The team gives back what it does not spend |
| `role.<name>.has_item` | true or false | false | both | The item of a trade starts in the base of this team. When more roles have one, each of them wants the item of the next one |
| `objective.<name>.description` | 1 to 127 printable ASCII characters |  | both | The row of the objective in the list of the mission. An objective with no description does not show there |
| `objective.<name>.goal` | a whole number from 1 to 1000000 |  | both | The progress that completes the objective. The action add_mission_progress adds to it |
| `objective.<name>.condition` | a condition such as on_foot or money>=100 |  | both | The objective is complete when this is true for one player of the mission |
| `objective.<name>.optional` | true or false | false | both | The mission can complete with no such objective |
| `objective.<name>.requires` | names of objectives of the same mission |  | both | The objective does not show or count until these ones are complete |
| `objective.<name>.hidden` | true or false | false | both | The objective does not show until it is complete, or until the action show_objective. It counts before that |
| `objective.<name>.hidden_text` | 1 to 127 printable ASCII characters |  | both | The row of the objective while it does not show, such as ???. With no key there is no row |
| `loop.<state>` | a sound name or a file name with no space, folder or extension, or 2 to 8 of them with commas between them, or none |  | both | The sounds that go on while the thing is in the state. They play together, each with its own volume and pitch |

## type=sound

How a file sounds: how loud, how far and how often.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `file` | a file name with no space, folder or extension, or 2 to 16 of them with commas between them | needed | both | The WAV or OGG file, mono or stereo. With more than one, shuffle says which one plays next |
| `shuffle` | true or false | true | both | With more than one file: true takes one by chance, and never the same one two times in a row. false plays them in their order |
| `volume` | a number from 0 to 4 | 1 | both | How loud it is. 1 is the file as it is, and above 1 is louder |
| `pitch` | a number from 0.25 to 4, or low..high | 1 | both | How high it sounds. A range such as 0.9..1.1 keeps a sound that comes often from being boring |
| `min_distance` | a length from 0.01m to 1024m | 10m | both | Up to here it has its full volume, and then it fades |
| `max_distance` | a length from 0.1m to 8192m | 512m | both | From here on nobody hears it. With volume_by_distance and no key it is the last distance there |
| `max_instances` | a whole number from 1 to 32 | 8 | both | How many of it play at one time. The quietest one stops for a louder one |
| `priority` | low, normal or high | normal | both | Which sound stays when too many play |
| `category` | world, ambient, ui, music or voice | world | both | The kind of the sound, for the volume in the options of the player |
| `positional` | true or false | true | both | With false it has no place and no distance, as a sound of a menu |
| `speed_of_sound` | a speed from 0m/s to 10000m/s | 0 | both | With 343m/s a far player hears it later. With 0 everyone hears it at once |
| `condition` | a condition such as health&lt;20 or in_vehicle |  | both | The sound plays only when this is true for the player who hears it |
| `volume_by_<input>` | 1 to 8 pairs input:result, such as 0m:1, 150m:0 |  | both | The volume for each value of the input, on top of volume. volume_by_distance takes the place of min_distance |
| `pitch_by_<input>` | 1 to 8 pairs input:result, such as 0m:1, 150m:0 |  | both | The pitch for each value of the input, on top of pitch |
| `fade_in` | a time from 0s to 60s | 0 | both | In loop.&lt;state>: how long it takes to its full volume when the state starts |
| `fade_out` | a time from 0s to 60s | 0 | both | In loop.&lt;state>: how long it takes to silence when the state ends |
| `interval` | a time from 0s to 3600s, or low..high | 0 | both | In loop.&lt;state>: the pause between two plays, such as 10s..30s. With 0 the file goes on with no pause |
| `sync` | true or false | false | both | With true all the players hear the same file, and in loop.&lt;state> they hear the same moment of it. A player who joins later hears it from there |
| `bpm` | a number from 20 to 999 |  | both | The beats of the music in one minute. The first beat is at the start of the file. transition=beat and transition=bar need it |
| `bar_beats` | a whole number from 1 to 64 | 4 | both | How many beats a bar has |
| `transition` | now, beat, bar or end | now | both | When this music makes place for the next one: at once (now), at its next beat, at its next bar, or at the end of its file (end) |
| `outro` | a sound name or a file name with no space, folder or extension |  | both | A sound or a file that plays one time when this one ends, because its state or its condition ends. The next music waits for its end. A plain file takes bpm, bar_beats and transition from here |

## type=ui

The sounds of the menus of the game, and the music of the menus and of the round. Only the sound of an effect plays here.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `click_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The player presses a button of a menu |
| `hover_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | The mouse goes over a button of a menu |
| `open_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | A menu opens in the game, such as a shop or the menu of a base |
| `close_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | That menu closes |
| `page_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | A list shows another page |
| `message_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | A new line shows in the chat |
| `round_start_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | A round starts. Its sound takes the place of the music for its time |
| `round_end_effect` | effect or sound name, mod:name, overrosa:name or none |  | both | A round ends, such as with a short tune. Its sound takes the place of the music for its time, and loop.lobby waits for its end |
| `loop.<state>` | a sound name or a file name with no space, folder or extension, or 2 to 8 of them with commas between them, or none |  | both | The sounds that go on while the thing is in the state. They play together, each with its own volume and pitch |

## type=combat

When a player is in a fight, for the condition combat. The last record of all the mods wins.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `sources` | a list of bullet, blast, melee, near_shot or near_death |  | both | What starts a fight or keeps it going. bullet, blast and melee are wounds from another player, for both of them. near_shot is a shot of another player, and near_death a player that another one kills. With no key all of them count |
| `range` | a length from 0.1m to 1024m | 30m | both | How far away near_shot and near_death still count. A nearer one counts more |
| `duration` | a time from 17ms to 600s | 8s | both | How long the fight goes on after the last thing that counts |
| `threshold` | a number from 0 to 100 | 10 | both | The number that starts a fight. One near shot adds less than 10, and a wound adds 10 or more |

## type=input

A key of the mod. The player can change it in Keybindings.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `title` | 1 to 31 printable ASCII characters |  | both | The name that the player sees in Keybindings. With no key it is the name of the section |
| `key` | a key such as H, Page Up or Mouse 4 |  | both | The key at the start. The player can change it. With no key the player chooses one |
| `condition` | a condition such as driver or on_foot |  | server | When the key works |
| `press_action` | action name, mod:name, overrosa:name or none |  | server | The action when the key goes down. Self is the vehicle of the player, or the item in the hand on foot |
| `release_action` | action name, mod:name, overrosa:name or none |  | server | The action when the key goes up. Self is the one of the press |
| `press_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | The effect when the key goes down |
| `release_effect` | effect or sound name, mod:name, overrosa:name or none |  | server | The effect when the key goes up |

## type=sky

The sky of the map: its date, its place on the Earth and the light of its nights. The last record of all the mods wins.

| Key | Value | Standard | Side | What it does |
| --- | --- | --- | --- | --- |
| `night_brightness` | a number from 0 to 10 | 1 | both | The natural light of a night with no moon. 0 is black, and 1 is the night of the game |
| `moon_brightness` | a number from 0 to 10 | 1 | both | The light that the moon gives to the world |
| `star_brightness` | a number from 0 to 10 | 1 | both | The light of the stars, the planets and the Milky Way. 0 is a sky with no stars |
| `light_pollution` | a number from 0 to 1, or auto | auto | both | How much of the night sky the light of the cities hides. 0 shows all the stars, and 1 only the strongest ones. auto takes the lamps of the map |
| `moon_phase` | a number from 0 to 1, or auto | auto | both | 0 is the new moon, 0.25 the first quarter, 0.5 the full moon and 0.75 the last quarter. auto takes the real moon of the date |
| `date` | a date such as 1985-07-04, or today | today | both | The day that the sky shows: the way of the sun, the moon, the planets and the stars of the season |
| `latitude` | an angle from -90deg to 90deg | 0 | both | How far north of the equator the map is. South is below 0. It changes the way of the sun, the length of the day and the stars |
| `longitude` | an angle from -180deg to 180deg | 0 | both | How far east of Greenwich the map is. West is below 0. It moves the noon of the date by some hours, so it changes the moon a little |
| `north_offset` | an angle from 0deg to 360deg | 0 | both | Turns the whole sky to the right, so the sun comes up at another side of the map |

## The names of the game

- model: `overrosa:casing`, `overrosa:debris`, `overrosa:ak47`, `overrosa:ak47_magazine`, `overrosa:m16`, `overrosa:m16_magazine`, `overrosa:magnum`, `overrosa:45_bullets`, `overrosa:mp5`, `overrosa:mp5_magazine`, `overrosa:uzi`, `overrosa:uzi_magazine`, `overrosa:9mm`, `overrosa:9mm_magazine`, `overrosa:bandage`, `overrosa:briefcase`, `overrosa:open_briefcase`, `overrosa:cash`, `overrosa:cash_2`, `overrosa:black_disk`, `overrosa:green_disk`, `overrosa:blue_disk`, `overrosa:white_disk`, `overrosa:gold_disk`, `overrosa:red_disk`, `overrosa:cell_phone`, `overrosa:key`, `overrosa:door`, `overrosa:newspaper`
- building: `overrosa:aapartment1`, `overrosa:aoffice1`, `overrosa:apartment1`, `overrosa:bank1`, `overrosa:bar1`, `overrosa:base1`, `overrosa:base2`, `overrosa:base3`, `overrosa:base4`, `overrosa:base5`, `overrosa:conveniencestore1`, `overrosa:dealership1`, `overrosa:dealership2`, `overrosa:factory`, `overrosa:gunshop`, `overrosa:hospital0`, `overrosa:office1`, `overrosa:office2`, `overrosa:parkinggarage`, `overrosa:parkinggarage2`, `overrosa:skyscraper1`, `overrosa:skyscraper2`, `overrosa:skyscrapera1`
- item: `overrosa:ak47`, `overrosa:ak47_magazine`, `overrosa:m16`, `overrosa:m16_magazine`, `overrosa:magnum`, `overrosa:45_bullets`, `overrosa:mp5`, `overrosa:mp5_magazine`, `overrosa:uzi`, `overrosa:uzi_magazine`, `overrosa:9mm`, `overrosa:9mm_magazine`, `overrosa:bandage`, `overrosa:briefcase`, `overrosa:open_briefcase`, `overrosa:cash`, `overrosa:cash_2`, `overrosa:black_disk`, `overrosa:green_disk`, `overrosa:blue_disk`, `overrosa:white_disk`, `overrosa:gold_disk`, `overrosa:red_disk`, `overrosa:cell_phone`, `overrosa:key`, `overrosa:door`, `overrosa:newspaper`
- bullet: `overrosa:ak47_bullet`, `overrosa:m16_bullet`, `overrosa:9mm_bullet`, `overrosa:magnum_bullet`
- vehicle: `overrosa:town`, `overrosa:town2`, `overrosa:metro`, `overrosa:limo`, `overrosa:turbo`, `overrosa:turbo_s`, `overrosa:beamer`, `overrosa:van`, `overrosa:minivan`, `overrosa:truck`, `overrosa:trailer`, `overrosa:custom`
- effect: `overrosa:flash`, `overrosa:casing`, `overrosa:shot_rifle`, `overrosa:shot_smg`, `overrosa:shot_magnum`, `overrosa:magazine`, `overrosa:casing_land`, `overrosa:hit_wall`, `overrosa:hit_body`, `overrosa:hit_metal`, `overrosa:fire_rifle`, `overrosa:fire_smg`, `overrosa:fire_magnum`, `overrosa:smoke`, `overrosa:sparks`, `overrosa:blood`, `overrosa:dust`
- shop: `overrosa:guns`, `overrosa:cars`, `overrosa:clothes`
- location: `overrosa:guns`, `overrosa:cars`, `overrosa:clothes`, `overrosa:bank`, `overrosa:hospital`, `overrosa:office`, `overrosa:bar`
- spawn_point: `overrosa:world_start`
- team: `overrosa:goldmen`, `overrosa:monsota`, `overrosa:oxs`, `overrosa:nexaco`, `overrosa:pentacom`
- mission: `overrosa:acquisition`, `overrosa:limo_acquisition`, `overrosa:transaction`, `overrosa:three_way_deal`
