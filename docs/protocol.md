# OverRosa API v1 (draft)

Status: draft, checked against the base client in M0 (2026-12-01, see `m0-facts.md`). The packet facts below are tested or read in the code. The format can still change until SubVulpes agrees on the mod parts and the owner answers the open questions of `m0-facts.md` (section 8). Then it freezes as version 1.

The handshake is one UDP packet pair on the game port: the server sends a ring and the client sends an answer. The offer and the downloads are HTTP/1.1 over TCP, on the port that the ring names (the game port by default). The HTTP service answers only the paths below. Every other path gets 404.

## Handshake (UDP)

The server rings after it gets a join from an address and port that it does not know. It holds the new game packet until the decision is made. Each packet starts with the magic `7DFP` of the game, then a type byte. The types are 0x40 (ring) and 0x41 (answer). The types in use by the game are 0, 1, 2, 4, 5, 6, 7 and 8, and the master server uses 0x20 and 0x21, so 0x40 and 0x41 are free. Tested: the original dedicated server (024d) and the OpenSubRosa server ignore both types and keep answering queries (`tools/ring_ignore_test.py`). Tested: the native OpenSubRosa client joined, played and left a real server through a proxy that sent a ring and many packets of both types (`tools/ring_inject_proxy.py`, smoke scenario `rejoin`). Read in the code: it ignores both types on the connect screen, in the game and in the server list. Not run: the original `subrosa.exe`.

| Ring field (0x40) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The highest version of the game protocol that the server knows (see "Versions"). |
| `flags` | 1 byte | Bit 0: the server has mods for clients. |
| `number` | 4 bytes | A random number that the answer repeats. |
| `session` | 8 bytes | A random token for the answer and for the HTTP calls. |
| `http_port` | 2 bytes | The TCP port of the HTTP service. |

The ring has 21 bytes (4 magic, 1 type, 16 fields). The join packet that causes it has 46 bytes (4 magic, 1 type, 1 version, 32 name, 8 account id). The rule is that the ring is never longer than the join that caused it, so a faked sender address cannot use the server to hit a third host with a bigger packet. A later version of the ring may grow up to 46 bytes.

The client repeats the join every 100 ms, with no limit on the tries, until a type 6 arrives or the player cancels, and it ignores every other type. So a server that holds the type 6 keeps the player on the "Connecting..." screen, and the player can still cancel.

| Answer field (0x41) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The version that the client uses: the same or lower than the ring. |
| `client` | 3 bytes | The client version (major, minor, patch). |
| `flags` | 1 byte | Bit 0: the client can load maps. Bit 1: the client reads the game packets (below). |
| `number` | 4 bytes | The number of the ring. |
| `session` | 8 bytes | The token of the ring. |

Rules:

- The server sends the ring again for each repeat of the join, up to 5 times. After the last ring with no valid answer, the server treats the connection as a vanilla client. These are start values.
- The server accepts an answer only when its `number` and `session` match a ring that it sent to the same address and port.
- A vanilla client ignores the ring, and a vanilla server never sends one. A client that gets a type 6 with no ring before it knows that the server has no OverRosa.
- The hold must happen before the game server creates the player and the connection (it does that on the join). The host module runs the ring in the code that calls the game, not in the game.
- The token and the number come from the secure random source of the operating system, never from the game random function.
- The server keeps the waiting connections in a separate table with a limit. It limits the entries for each IP address and each network block. When the table is full, it drops the oldest entry of the block with the most entries.
- The server sends at most 5 rings to one address and port, and keeps at most 16 waiting peers for one IP address. A peer above that gets no ring (and its join stays held).
- An answer with the wrong size or an unknown `api` gets no reaction.
- A client with `overrosa=0` in its settings ignores the ring.

## Game packets (UDP, slice S2)

A server can ask a client to play a sound of a mod or to show a widget. The packets go from the server to the client on the game port. Each one starts with the magic `7DFP` and a type byte, and has a fixed core and then an item list (see "The item list"). The fields are little endian, and a float is IEEE 754 single precision.

| Type | Size | Fields after the type |
| --- | --- | --- |
| 0x50 sound | 15 bytes + items | `sound` (2), `gain` (4), `pitch` (4). Item `place` (id 1, 12 bytes: `x`, `y`, `z`, 4 each): the sound plays at that place. With no item, the sound plays at the listener. The type 0x51 is free. |
| 0x52 widget | 11 bytes + items | `kind` (1), `slot` (1), `tenths` (2), `value` (2). Item `text`, at most 95 bytes. Item `end` (id 1, 2 bytes), only for a bar |

Rules:

- `sound` is a number of the sound registry: 47 to 255. The client plays it only when the number holds a sound of a mod now.
- The place is finite and inside 100000 on each axis. `gain` is 0 to 1. `pitch` is above 0 and up to 2.
- `kind` is 0 (clear), 1 (message), 2 (bar) or 3 (icon). `slot` is 0 to 3: a new widget replaces the widget of its slot. `tenths` is the time on the screen, 1 to 600 (0 for a clear). A bar has a `value` of 0 to 1000. With the item `end` (0 to 1000) the bar moves from `value` to `end` in its time, so one packet shows a whole wait. The last slot is low in the middle of the screen, and the action of a mod uses it for its wait. An icon has a `value` of the texture registry (1024 to 2047), and the client shows it only when the number holds a picture of a mod now. A clear has no value and no text.
- Each packet has the item `token` (see "The token of the session"). The client ignores a packet with no token or with a wrong one.
- A text is the item `text` (see "The texts"). A packet with no text has no item.
- Each class of game packets has a token bucket (`src/common/budget.h`): it fills at the rate below and holds up to the burst, so a server can send a burst and the average stays at the rate. The host and the client use the same code. The scene packets (appearance, camera, world, marker) have a rate of 60 a second and a burst of 256 (`WIRE_SCENE_BURST`), so a client that joins can get all its states at once. The other classes have a burst equal to their rate. A client gets at most 20 sounds and 8 widgets in one second (start values, `WIRE_SOUNDS_PER_SECOND` and `WIRE_WIDGETS_PER_SECOND`). The host makes no packet above this budget, and the client ignores a packet above it.
- A packet that is shorter than its core, or with a field outside the rules, gets no reaction. The client acts only on a packet from the address and port of its server, while a session of mods is active. The widgets go when the session ends.
- The numbers come from the registries (`modular.md`, S1): the new files of the mods of the offer, in the order of the offer, and in the order of their names inside a mod. The host and the client count the same way, so a key `<mod id>:<name>` gives the same number on both sides.
- The host sends these packets only to a client that set bit 1 of the answer flags, so a vanilla client never gets one. The game code of a client never sees them. Tested: the original dedicated server (024d) and the OpenSubRosa server ignore all three types and keep answering queries (`tools/ring_ignore_test.py`).

## Scene packets (UDP, slice S2b)

Thirteen more game packets. They follow the rules of the S2 packets: the host sends them only to a client that set bit 1 of the answer flags, the client acts only on a packet from its server while a session of mods is active, each packet has a fixed core and then an item list (see "The item list"), and the fields are little endian. A client gets at most 20 effects (`WIRE_EFFECTS_PER_SECOND`) and 60 scene packets (`WIRE_SCENE_PER_SECOND`, shared by appearance, camera, world, marker, status, shop and team, with a burst of 256 after a quiet time), 240 tag packets (`WIRE_TAGS_PER_SECOND`, tag and tag show) and 20 text packets (`WIRE_TEXTS_PER_SECOND`) in one second. The packets only change what the client draws. The collision, the physics, the damage and the money never read them. A field that a kind does not use is 0, and a packet that breaks this rule gets no reaction.

| Type | Size | Fields after the type |
| --- | --- | --- |
| 0x53 effect | 22 bytes core | `effect` (2), `entity` (1), `index` (2), `place` (3 floats). Items: `direction` (id 1, 3 floats), `count` (id 2, 1 byte), `scale` (id 3, 1 float), `texture` (id 4, 2 bytes) |
| 0x54 camera | 39 bytes | `kind` (1), `strength` (4), `tenths` (2), `color` (3), `pos` (3 floats), `target` (3 floats) |
| 0x71 world | 8 bytes core | `part` (1), `tenths` (2). Item `value` (id 1): fog 5 bytes (`distance` 2, `color` 3), ambient 3 bytes (`color`), hour 2 bytes (hundredths of an hour), tint 4 bytes (`rgba`). No item takes the part away |
| 0x72 marker | 24 bytes + items | `kind` (1), `slot` (1), `tenths` (2), `place` (3 floats), `color` (3). Item `text`, at most 31 bytes |
| 0x73 tag | 38 bytes + items | `kind` (1), `slot` (2), `index` (2), `tenths` (2), `place` (3 floats), `color` (3), `style` (6), `near`, `far`, `cone`, `fade`, `hidden` (1 each). Item `text`, at most 63 bytes |
| 0x55 text | 17 bytes + items | `kind` (1), `tenths` (2), `color` (3), `style` (6). Item `text`, at most 191 bytes |
| 0x74 tag show | 10 bytes | `first` (2), `count` (2), `hidden` (1) |
| 0x75 status | 12 bytes | `slot` (1), `status` (2), `seconds` (4) |
| 0x77 shop | 8 bytes core | `shop` (2), `part` (1). Item `rows` (id 1): 8 bytes for each row, `place` (1), `flags` (1), `stock` (2), `price` (4) |
| 0x78 team | 8 bytes core | `team` (2), `part` (1). Item `base` (id 1): 2 floats, x and z. Item `price` (id 2): 4 bytes |
| 0x79 mission | 8 bytes core | `slot` (1, below 64), `mission` (2, the number of the record, 0xFFFF takes the mission away). Item `details` (id 1): `role` (1, the place of the role in the record + 1, or 0), `flags` (1: 1 has an end, 2 has a partner, 4 has an item, 8 the item is in a building), `partner` (2), `item` (2), `reward` (4), `money` (4), `end` (4, what the clock on the screen shows at the end: minutes in the world mode, seconds in a round). Item `objectives` (id 2), for each objective: `flags` (1: 1 complete, 2 hidden), `progress` (4, 0 for a hidden one), `goal` (4). The text (id 20) is the name of the place, item 3 is the name of the destination, and item 4 is a text in place of the description |
| 0x7A entity state | 8 bytes core | `entity` (1, as in 0x70: an item or an object), `index` (2), `own` (4, one bit for each state of the mod, in the order of its record), `game` (1: 1 the driver brakes, 2 no health left). A thing with the values of its record sends no packet. A new thing at the same index starts with the values of its record |
| 0x70 appearance | 10 bytes core | `entity` (1), `index` (2), `body` (1), `skin` (1). Items: `parts` (id 1, 4 bytes), `scale` (id 2, 1 byte), `model` (id 5, 2 bytes), `texture` (id 6, 2 bytes) |

- **Effect.** It plays one effect of the records. `effect` is below 256 for an effect of the game, in the order of the list in `mod_names.c`, from 256 on for an effect of a mod, and from 0x8000 on for a sound of a mod (`type=sound`), with its number in the records file. `entity` is 0 for a place, 1 for a human, 2 for an item or 3 for an object, and `index` is its number (0 with no entity). The effect moves with the entity when its record says so. `place` is always there, so the effect also shows when the client does not have the entity. The items are optional, and an item with a value of 0 is not valid. Each part of `direction` is from -1 to 1. `count` is 1 to 32 and `scale` is 0.1 to 10. With no item the values of the effect count. `texture` is a number of the texture registry. It changes the picture of the particles of the game (smoke, sparks, blood, dust): each particle is then a flat picture that turns to the camera. The client keeps up to 128 such particles and uses the number only while the file is loaded. An effect number that the client does not know plays nothing.
- **Status.** It shows one status of the own player: a poison, a burn or a boost. `slot` is 0 to 255. `status` is the number of a `type=status` in the records file, from 1. A status of 0 takes the slot away, and then `seconds` is 0. `seconds` is the time that is left, up to 365 days, and 0 is a status with no end. A time that differs less than one second from the one that the client shows does not change it. At the end of the time the client shows 0 seconds, until a packet takes the slot away. The client draws the picture, the title, the time and the screen color of the record. It changes no speed and no health: the server does that. A number that the client does not know shows nothing.
- **Shop.** What differs now from a `type=shop` in the records file. The client has the tabs, the rows and the prices from that file, so the packet has only the changes. `shop` is the number of the shop, from 1. `part` is 0 to 255 and has 16 rows, so a shop has at most 4096 rows. `place` is the row in the part, 0 to 15, and the places go up. `flags` is a mix of 1 (the player cannot use the row now), 2 (the row does not show) and 4 (the player is at the limit). `stock` is what is left, and 65535 is a row with no stock. `price` is 0 or more. No item means that all rows of the part are as in the file. The part is the key of the state, so the client keeps the changes of one shop. A press on a row is a normal player action of the game, with the shop and the row in its value (`SHOP_ACTION`, `shops.h`), and the server checks all of it again.
- **Team.** What the client cannot find in its files about a team. `team` is the number of the team, below 256. `part` is 0 (the base) or 1 (the price of a share), and it is a part of the key of the state. The item `base` is the middle of a base with no building, for the circle on the map. The item `price` is the price of a share of a team of a mod, 0 or more. The five companies of the game do not need it, because the state packet has their prices. A packet has only the item of its part. No item takes the value away.
- **Camera.** `kind` is 0 (clear), 1 (shake), 2 (fade) or 3 (hold). `tenths` is 1 to 600. A shake and a fade have a `strength` above 0 and up to 1, and a fade has a `color`. A hold has `pos` and `target` inside 100000, looks from `pos` at `target`, and has a strength of 0. The player ends a hold with the menu key (Escape). The client changes the camera for the draw only and puts it back after each frame.
- **World.** One part of the world that the server sets for a client. `part` is 1 (fog), 2 (ambient light), 3 (hour) or 4 (tint). The part is the key of the state, so each part has its own time and its own resend. `tenths` is 1 to 36000, or 0 for a part that stays until the server changes it or takes it away. A packet with no `value` item takes the part away (`tenths` is then 0). Fog: the distance is 16 to 4000 and the client uses it as the far plane. Ambient: the color of the ambient light. Hour: 0 to 2399 hundredths of an hour, and the client moves the sun for the draw. The sun comes up at 6 and goes down at 18, and the client shows the night between the two. Tint: a color over the screen, and the alpha is 1 to 200 so the player always sees through it.
- **Marker.** `kind` is 0 (clear), 1 (a mark over a place) or 2 (an arrow on the screen that points to the place). `slot` is 0 to 7. The text can be left out. `tenths` is 1 to 36000.
- **Style.** A tag and a text message have the same style, six bytes: `font` (0 the large font of the game, 1 the small font), `size` (4 to 64 sixteenths of the normal size, 16 is normal), `flags` (2 bytes), `alpha` (1 to 255) and `box_alpha`. The flags are 1 shadow, 2 outline, 4 box (a dark box behind the text, and then `box_alpha` is 1 to 255, else it is 0), 8 blink, 16 bob (the text moves up and down), 32 pulse (the size changes a little) and bits 6 and 7 for the place on the screen of a text message: 0 left, 1 center, 2 right. A tag has no screen place, so its bits 6 and 7 are 0. Any other bit makes the packet bad.
- **Tag.** A line of text in the world, drawn like the name tags of the game. `kind` is 0 (clear), 1 (human), 2 (item), 3 (object) or 4 (place). `slot` is 0 to 4095, so a server can label every entity of the tables. For a human, an item or an object, `index` is its number in the game (below 4096) and `place` is 0: the tag follows the entity and goes away when the entity is gone. For a place, `index` is 0. The text has 1 byte or more. `tenths` is 1 to 36000. The client shows and hides a tag by itself, with no packet: `far` (in units of 2, 0 is 48 units) hides it when the camera is farther, `near` (in units) hides it when the camera is closer (it must be below the far distance), `cone` (degrees up to 180, 0 is none) shows it only when the camera looks within that angle of it, and `fade` (up to 50 tenths) fades it in and out. A tag also fades in the last 4 units before the far distance. `hidden` 1 keeps the tag in its slot with no draw.
- **Tag show.** Sets `hidden` (0 or 1) of the tags of `count` slots from `first`, with no new text. The range must end at or below slot 4096. It is a state, so a lost one comes again. The later sequence wins for each slot: a tag show that comes late changes no slot that has a newer one, and a tag that is older than the show takes the value of the show.
- **Text.** A message on the screen. `kind` is 0 (clear: it takes every text message away), 1 (title: a big line in the middle), 2 (subtitle: under the title), 3 (action bar: near the bottom), 4 (toast: a note at the top, up to 4, a new one pushes out the oldest) or 5 (feed: a list on the side, up to 8). `tenths` is 1 to 600. The text has 1 byte or more. The client fades a message in and out, and fits a long line to the screen.
- **Appearance.** Which body of the body catalog an entity wears (slice S5d). `entity` is 1 (human), 2 (item) or 3 (object). `index` is below 4096. `body` is 0 (the default body of the kind: the record with `default=true`, or the model of the game when there is none), 1 to 8 (the number of a body record of that kind, from 1, in the records file (`modular.md`, S14)) or 255 (the model of the game, with skin 0, no `parts` and no `scale`). `skin` is 0 to 7, a set of materials of the body. The item `parts` is a mask of the parts that show, one bit for each of the 32 parts. With no item, each group of the record has its default variant. A bit for a part that the model does not have is ignored, and a part in no group has its bit set. The host makes the mask from the names of the variants, and the client knows only the mask. The client never sends this packet or asks for one. The item `scale` is 32 to 128 (value / 64). With no item, the scale of the record holds. A later item, such as the color, is skipped by a reader that does not know it. The items `model` (a number of the model registry, not for a human) and `texture` (a number of the texture registry) replace the base model and the base picture of the entity, and the client uses a number only while its file is loaded. Body 0, skin 0 and no item take the appearance away. The scale is for the look only and never changes a hit shape. A body or a kind that the client cannot draw gives no reaction. The client keeps up to 64 appearances and 64 pairs of model and texture. The client draws the entity 1 (human) now: it uses `body`, `parts`, `skin` and `scale`, and it draws no body for an item or an object yet.
- Tested: `test_host_proto` (the writers, the readers, the host calls and the budgets), the fuzz target `wire` (`tools/overfuzz.ps1`, every reader of a scene packet), `tools/ring_ignore_test.py` (a server without OverRosa ignores the types) and the smoke scenario `modregistry` (the server sends all of them as a welcome with `welcome_scene=1`).

## POST /overrosa/v1/offer

The client sends this after the answer, with the header `X-OverRosa-Session`. The client says what it can accept. The body is JSON, at most 16 KB. The answer is the offer.

```json
{
  "api": 4,
  "client": "overrosa 0.1.0",
  "limits": {
    "file": 16777216,
    "mod": 67108864,
    "total": 268435456,
    "texture_pixels": 4096,
    "sound_seconds": 3600
  },
  "kinds": {
    "texture": ["png", "dds"],
    "sound": ["wav", "ogg"],
    "model": ["csm"],
    "map": ["sbc", "sbb", "sbl"]
  },
  "features": ["skin", "clip", "spring"],
  "maps": true
}
```

Rules:

- `api` is the highest version the client knows. The server answers with the same version or a lower one.
- `limits` are the limits the client accepts after it applies its own and the user's settings. The server never offers more.
- `kinds` lists the formats the client can load for each kind. The format `dds` (compressed pictures, DXT1 or DXT5) is new: an older client does not list it, and a server leaves out, or refuses for a required mod, a mod that holds such a file. A kind that is missing is a kind the client cannot load. The records are not a kind: a client of API 4 reads them.
- `features` lists what the client reads inside the files, as `extensionsUsed` and `extensionsRequired` do in [glTF](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#specifying-extensions). `skin` is a model with bones, `clip` its clips, and `spring` its spring bones. A model with bones needs `skin`: a server leaves out, or refuses for a required mod, a mod that needs a feature that is not in the list. A clip and the springs are only a detail of the look, so no file needs them. The host skips a name that it does not know. A list has at most 32 names of at most 31 characters.
- `maps` is true when the client can load a map.

## The offer

The answer to the offer request is a JSON object, at most 256 KB.

```json
{
  "api": 1,
  "status": "ok",
  "plugins": [
    { "id": "sv.bans", "name": "Bans", "version": "0.1.0", "capabilities": ["read", "write", "storage"] }
  ],
  "mods": [
    {
      "id": "example.sharp-ak",
      "name": "Sharp AK",
      "version": "1.0.0",
      "required": false,
      "sim": false,
      "files": [
        { "path": "model/item_ak47.csm", "sha256": "<hex>", "size": 40213,
          "urls": ["https://github.com/example/mods/releases/download/v1/ak47.csm"] }
      ]
    },
    {
      "id": "example.small-city",
      "name": "Small City",
      "version": "0.3.0",
      "required": true,
      "sim": true,
      "files": [
        { "path": "data/city.sbc", "sha256": "<hex>", "size": 4096 }
      ]
    }
  ]
}
```

`status` has three values:

| Status | Meaning |
| --- | --- |
| `ok` | The offer is in `mods`. |
| `incompatible` | The server needs something the client cannot do. The field `reason` has a short text. The client shows it and does not join. |
| `none` | The server has no mod for this client. The client plays with the default files. |

Rules:

- `urls` is optional. It is a list of at most 4 HTTPS addresses, each at most 512 characters. The client tries them in order, only for a host of GitHub, and uses the HTTP service of the server as the last choice. The host program of the reference gives only GitHub addresses: it leaves out the others (with a line in its log). The hash decides: a file that does not match the hash is dropped, whatever its source. A server that has no `urls` for a file serves it itself.
- `motd` is optional: a text of at most 256 characters for the consent screen. `icon` is optional: an object with `sha256` and `size` (no path) for a PNG of at most 256 KB and 256 by 256 pixels. The client gets it like a file, from `GET /overrosa/v1/asset/<sha256>`. A client that does not know these fields skips them (`consent-screen.md`). The reader of the offer will check them in M5.
- `records` is there when a mod of the server has records: an object with `sha256` and `size` (no path), at most 4 MB. It is one text file with the records of all the mods, each with its number, and without the keys of the server (`modular.md`, S14). The client gets it like a file, from `GET /overrosa/v1/asset/<sha256>`, and never in a batch. An offer with this member has `api` 4 and at least one mod. The files `content/<file>.ini` of a mod are not in its `files`, so a mod can have an empty list.
- `details` is optional: an array of at most 8 objects, each with `name` (1 to 24 bytes) and `value` (at most 48 bytes), plain UTF-8. `players` is optional: an array of at most 32 strings (1 to 32 bytes). Both are information for the info tab of the consent screen. A longer text, a bad UTF-8 text or a duplicate key makes the offer invalid. The host leaves out the entries that the client would refuse.
- `plugins` is optional and is information only. The client shows it on the consent screen and never downloads or runs anything from it. The server chooses what to list. The client shows at most 32 entries and cuts each text.
- The order of `mods` is the order of the layers. When two mods have the same `path`, the later one wins and the client warns the player.
- `required` means the client must have the mod to join. A mod with a world file (a map or a file of records) is always `required`.
- `sim` means the mod changes the simulation (a map, a file of records, or a model with collision). The server loads the same files.
- `path` is the path of the base file that the file replaces. It must be in the slot table of the client, or follow the map name rules. The client refuses a mod with another path (see "Paths").
- `size` is the size of the file in bytes. The client checks it before and after the download.
- The client refuses a mod that has a file above its limits. If the mod is `required`, the client does not join.
- Text fields are UTF-8. The client shows `name` cut to 64 characters and `reason` cut to 128.
- The server must not send a file above the limits of the offer request.
- The downloads from the server use the `http_port` of the ring. The downloads from `urls` use the address that the file names.

## Downloads from `urls`

- HTTPS only. A plain `http` address, an IP address as host, `localhost`, a name of the local machine (one label, `.local`, `.internal`, `.lan`, `.localhost`), a port and an address with a user name or a fragment are refused. The client does not check where a trusted name resolves: the short list of GitHub hosts is the protection.
- The host name must be one of `github.com`, `raw.githubusercontent.com`, `release-assets.githubusercontent.com` and `objects.githubusercontent.com`. The player cannot add a host, and no question about websites exists (version 0.2 removed it). A release asset of GitHub answers 302 from `github.com` to a signed address on `release-assets.githubusercontent.com` (checked on 2026-12-01). The signed address expires, so the client asks the first address again after a 403 or 404 on the second hop.
- A redirect location may be longer than an address of the offer (a signed address of GitHub has about 1000 characters). The client reads an address of up to 2048 characters, and the offer keeps its limit of 512.
- The client follows redirects itself, at most 3 hops, and each hop must pass the same rules. A redirect to another host that is not trusted, or to `http`, ends the download. On Windows the client sets WinHTTP to not redirect by itself (`WINHTTP_OPTION_DISABLE_FEATURE`, `WINHTTP_DISABLE_REDIRECTS`) and reads the `Location` header. This was tested with the WinHTTP COM object.
- The client never sends the session token, the name or the account of the player to an external address. It sends no cookie.
- The client reads at most `size + 1` bytes and stops on a time limit for the whole download and a limit for the time without data.

## GET /overrosa/v1/asset/<sha256>

The answer is the file bytes with `Content-Type: application/octet-stream` and a `Content-Length`. The client sends the `session` token in the header `X-OverRosa-Session`. The client reads at most `size` bytes and checks the SHA-256. A mismatch drops the file. The same file in two mods is downloaded once.

## POST /overrosa/v1/assets

Many small files in one request. The body is a list of hashes, one on each line, with no line break at the end (at most `CONTENT_BATCH_FILES`, 240). The headers are the same as for one file. The answer is `application/octet-stream`: for each hash, in the order of the request, 4 bytes (little endian) with the size of the file, then the bytes. The body is at most `CONTENT_BATCH_BYTES` (8 MB). The host answers 404 when one hash is not a file that the offer gave to this session, 400 for a bad list, and 413 for a batch that is too big. The host reads and hashes each file again, and a file that changed makes the whole request 404. The client checks every size against the offer and every hash when it stores the file (`cache_store`). A host that has no such call answers 404 and the client asks for the files one by one, so a new client works with an older host.

## Connections

The host keeps a connection open when the client does not send `Connection: close` and the answer is 200 (`Connection: keep-alive` in the answer). One connection serves up to `KEEPALIVE_REQUESTS` (1000) requests and waits `KEEPALIVE_IDLE_MS` (5 seconds) for the next one. An error answer ends the connection. The client keeps one connection for each download thread, and opens a new one when the host closed the old one. The client downloads with `CONTENT_DOWNLOAD_THREADS` (6) threads at the same time, each with its own jobs: one big file, one file with addresses, or a batch of small files (at most `CONTENT_BATCH_SMALL_BYTES`, 256 KB each). The limit of 16 connections for each address stays.

## Paths

A path is relative. The client refuses the whole mod when a path:

- has `..`, a drive letter, a leading slash or a backslash,
- is a link or has a reserved Windows name (`con`, `nul`, `aux` and the like),
- is not in the slot table and is not a map file name,
- is under `shader/`, or has a name that ends in a dot or a space, or has a `:` (a stream name on NTFS).

The slot table is in `m0-facts.md` (section 3). A shader is never a slot.

A map file name has only letters, digits and underscores (at most 63 characters). The base client accepts more (it refuses only `/`, `\`, `..` and a length of 64), so the whitelist is a change in the shared code. The `.sbc` file lists the buildings by name. Each `.sbb` lists the blocks by name. The client checks that every named file is in a mod or in the base game.

## File types

The client checks the type of each file by its content, not by its name: a PNG signature for a texture, a RIFF header for a sound, `CSMo` for a model, and the map headers. It refuses executables, libraries, archives and every other type. The image loader of the base also accepts JPEG, BMP, PSD, HDR and TGA, so for a file from a mod the client calls the PNG reader only, after the signature check. The parsers also check every count against their buffers (see "Safety" in the plan and `security.md`).

Model files: the format `CSMo` version 1 holds positions, normals, tangents, triangles, triangle normals and neighbors. It has no texture coordinates. Version 2 is a file of chunks (`VERT`, `TRIS`, `TEXC`, `SHAD`, `NORM`; unknown chunks are skipped) and is built in the client (`m0-facts.md`, section 4). The client computes what is missing (the normals of the triangles, the neighbors and the render vertices). The reader for version 1 stays for old files. The pack tool will convert glTF or GLB to version 2.

## The code of the handshake and of the host

`src/common/wire.c` writes and reads the ring and the answer (21 and 22 bytes, little endian), and the game packets of slice S2. The same code serves the client and the host. `instrumentation/tests/fuzz_wire.c` fuzzes the readers of the game packets (`tools/overfuzz.ps1 -Target wire`). `src/host/host_request.c` reads the offer request of the client. `src/host/host.c` holds the table of peers, the policy and the HTTP calls (`docs/host.md`). `instrumentation/tests/test_host_proto.c` tests the handshake with wrong numbers, wrong sizes and a table that is full, the four decisions of the policy, a client that is too small and a required mod that the client cannot load.

## The code that reads the offer

`src/common/offer.c` reads the offer (`offer_parse`) with the limits above, and `src/common/sha256.c` makes the hashes. The reader needs no game file. `instrumentation/tests/test_offer.c` tests both, with the SHA-256 test vectors, about 80 good and bad offers and a run of 60000 changed offers. The reader refuses the whole offer for: a text above `CONTENT_OFFER_MAX_BYTES` (16 MB), JSON with a mistake, a nesting deeper than 8 levels, a missing or repeated field, an `api` above what the client knows, a `status` that does not fit the mods (`ok` needs a mod, the others need none, `incompatible` needs a `reason`), more than `CONTENT_MAX_MODS` mods or `CONTENT_MOD_FILES` files in a mod, a file or a mod or the whole offer above its limit, a path that names no slot, a hash that is not 64 lower case hex digits, an address that breaks the rules of "Downloads from `urls`", the same path or the same mod `id` twice, and a world file (`data/city.sbc`, a building or a block) in a mod that is not both `required` and `sim`.

## Limits

| Limit | Default |
| --- | --- |
| One file | 16 MB |
| One mod | 256 MB |
| All mods of one server | 1 GB |
| Texture size | 4096 by 4096 pixels |
| Sound length | 60 seconds |
| Time for the offer | 5 seconds |
| Time for a whole download | 120 seconds |

The client uses the lower value of its own limit and the limit that the user set in `config.txt`. These are start values. M0 and M6 measure them with real assets.

## Versions

A change that old clients cannot read raises `api`. A new field that old clients can skip stays in version 1.

Two numbers carry a similar name: `api` in the offer and `wire_api` in the ring and the answer. The `api` of the HTTP offer is the API that the files of its mods need: 1, 2 for a map file with chunks, or 4 for a mod with records (`host.md`). The `api` of the ring and of the answer is the version of the game protocol (`WIRE_API`, now 3, field `wire_api`). A peer talks the lower of the two versions: the client puts it in the answer, and the host keeps it for the address (`host_peer_api`). It is 0 for a vanilla client, for a client that is held or refused, and before the answer.

| Version | What changes |
| --- | --- |
| 1 | The first version. |
| 2 | A state packet (type 5) and a voice packet (type 8) have one more byte after the type byte: the number of the wide format (see below). The item type is 16 bits wide (`CONTENT_WIRE_WIDE_TYPE_BITS`) in two fields of the state packet: the rows of a shop and event 5 (the item key: 11 bits of index and flag, then the type). The server scores and sends every human of its table (up to 1023) to such a peer. A peer of version 1 gets the first 128 humans, as the original game does. |

The server uses a human index of 512 or more (`SR_HUMAN_NARROW`) only while every connected peer is of version 2, and it ignores the join of any other peer until those humans are gone. The index has 10 bits in the packets and the value 1023 means "none", so the last index is 1022. The fields have the same width in both versions.

In version 2 the index of an item or of an object has 12 bits (`CONTENT_WIRE_WIDE_INDEX_BITS`) and not 10. The value with all bits set means "none". The fields are: the item of event 0 (shot), the source of event 2 (message), the object of events 3 and 4, the key and the parent item of event 5, the item of event 6, the type of a new object in event 3 (8 bits in version 1), the `vehicle_id` of a human (it had 8 bits in version 1), the objects and the items of the state packet, and the item of a voice slot (8 bits in version 1). The human of a voice slot has 10 bits, as a human has 10. In event 5 the item key becomes 12 bits of index, the active flag, then the type. The server scores every object of its table (up to 2047) for such a peer, and sends the items that fit in a budget of 1200 bytes, at most 80 (255 for a peer of version 1). It uses an item or an object index of 1024 or more (`SR_ITEM_NARROW`, `SR_OBJECT_NARROW`) only while every connected peer is of version 2, and it ignores the join of any other peer until those items and objects are gone.

*The letters of a name and of a message.* A text of the game has the letters of its fonts: Windows-1252, one byte for each letter. The original game sends the text of event 2 (a message) and of event 7 (the name of a player) with 7 bits for each letter, so "João" would arrive as "Joco". Between two peers of version 2 these letters have 8 bits (`wire_letter_bits`). Another peer gets the same packet as before, with the letter without its accent: "Joao" (`wire_letter` in `src/net/packet.c`). The client sends the name of the join (32 bytes) and a chat text with 8 bits in both versions. When the server is not of version 2, the client sends them without the accents, because that server cannot give them to the other players.

*The team of a player.* Event 7 has the team, two flags and the number of the player in one field. Between two peers of version 2 the field has 20 bits (`CONTENT_WIRE_WIDE_PLAYER_BITS`), so the team can be any of the 256. The original field has 16 bits. A peer of the original game has no teams of a mod, so it gets such a player with team 7 (no team), and it gets an empty event in place of the door event of such a team.

The number of the wide format (`CONTENT_WIRE_WIDE_FORMAT`, 0xE2) is the byte after the type byte of the packets 5 and 8, only between two peers of version 2 or more. The client checks it before it changes any value, and drops the packet when the number is another one. A change of a width of the wide format changes this number. The original packets do not have the byte.

The server asks the host for the version of a peer when the peer joins, and keeps the answer in the connection (`Connection.wide`). A new join from the same address asks again. The width of a connection does not change while the peer plays, also when the host forgets the peer.

The client reads the packets 5, 6 and 8 only when they come from the address of the server.

A peer of version 1 and a vanilla peer get the original fields: 8 bits in a shop row and 9 bits in event 5. A type above the base types (27) goes to such a peer as type 0, until the stand-in of S7 replaces it. The server writes each state packet with the version of its peer. The client reads the packets of the game with the version that the join flow agreed on, from the game reply on. Both sides decide from the same two numbers, the version of the host and the version of the client, so they cannot disagree after the answer. A later change of the game packets raises `WIRE_API` and names its version in this table.

The readers are made to grow:

- The offer reader skips a key that it does not know, in the offer, in a mod and in a file.
- The ring and the answer have a flags byte. A reader keeps the bits that it does not know and ignores them.
- The client reads a ring that is longer than 21 bytes (a later `api`) and skips the extra bytes. The ring is still never longer than the join. The answer has at least 22 bytes and may carry items.
- A call that is not in version 1 gets 404, so a later version can add one (for example the list of the mods that the player accepted).
- A new kind of content (a weapon, an entity) needs a new kind of slot. That is a change of `api`, not of the format of the offer.

## The type ranges

The type byte (after the prefix `7DFP`) has ranges by role. A new packet takes the next free number of its range. A reader decides the class of a packet from the first byte.

| Range | Role |
| --- | --- |
| 0x00 to 0x3F | The packets of the original game (the join is 2). OverRosa never uses them. |
| 0x40 to 0x4F | Control: the ring (0x40), the answer (0x41) and the ack of a state (0x42). |
| 0x50 to 0x6F | Events: they happen once, and a lost one is not made up. Sound (0x50), widget (0x52), effect (0x53), camera (0x54), text (0x55). |
| 0x70 to 0xEF | States: they stay until they change. The host sends one again until the client confirms it. Appearance (0x70), world (0x71), marker (0x72), tag (0x73), tag show (0x74), status (0x75), shop (0x77), team (0x78), mission (0x79), entity state (0x7A). |
| 0xF0 to 0xFF | Reserved for a change of the whole format. |

## The ack of a state (0x42)

A state packet (appearance, world, marker, tag, tag show) stays until it changes, so a lost packet must not stay lost. A client that sets bit 1 of the features (`WIRE_FEATURE_STATE_ACK`, value 2) in its answer confirms each state that it applied. The host then keeps the last packet of each key for that client and sends it again until it gets the confirmation.

- **The key** of a state is its type, an entity and an index. Two packets with the same key replace each other. Appearance: the entity and the index of the packet. Tag: entity 0 and the slot. Marker: entity 0 and the slot. World: entity 0 and the part. Tag show: entity 0 and the first slot, but two tag shows never replace each other, because they can be for other slots.
- **The sequence.** The host adds the item `sequence` (id 16, 2 bytes) to each state packet. It is a counter for each client, from 1, and it never is 0.
- **The ack** is a packet of the client to the server. The core is the header (5 bytes). The item `acks` (id 1) holds 1 to 42 entries of 6 bytes: `type` (1), `entity` (1), `index` (2), `sequence` (2). The `type` must be in the state range. The host drops the state of the same key and the same sequence. An ack of an older sequence changes nothing. The ack has the item `token`, and the host ignores one without the right token.
- **The order.** The client applies a state only when its sequence is newer than the last one of the same key. An older state changes nothing. The same state again changes nothing, so its time does not start again, and the client confirms it again.
- **The client** sends one ack at the end of each frame for all the states that it applied in that frame. A state that it could not apply (the budget of the second, a file that is not loaded) gets no ack, so the host sends it again.
- **The host** sends a state again after 250 ms, then after 500 ms, 1 s and every 2 s. It stops when the ack comes, when a new state has the same key, when the time of the state is over (a part of the world, a marker or a tag with `tenths`), when the client leaves, and after 60 s. It keeps at most 256 states for one client (`CONTENT_STATES_PER_CLIENT`). A client that did not set the feature gets each packet one time, with no `sequence`.
- **The call** `host_poll_states` gives the next packet that is due again and the address of its client. The server calls it often and sends what it gets.

## The token of the session

A person who does not see the packets of a server can still send packets with the address of that server. So each game packet and each ack has the item `token` (id 17): the last 4 bytes of the `session` of the ring. The client and the host drop a packet with no token or with a wrong one. This stops a blind sender. It does not stop a person who reads the packets on the way, as the game packets have no encryption.

## The point of the game

A state of a human, an item or an object names an index, and the game uses an index again for a new entity. A packet can also come before the event that makes its entity, or after the event that removes it. The item `point` (id 19, 4 bytes) solves both: `round` (2, the low 16 bits of the number of the round) and `event` (2, the number of the next event of the round when the host made the packet).

- The number of an event is the same on the server and on the client, and the events that make and remove an entity arrive in order. So the client knows which entity had the index at the point.
- The client reads no event of the point yet: the state waits and nothing is drawn.
- An event after the point removed or made the entity of the index: the state is for the entity before, so the client drops it.
- The host adds the point to an appearance, and to a tag of a human, an item or an object. The server gives it with `host_set_game_point`. With no point, the client drops the state of an entity when it sees the entity go.

## The texts

The item `text` (id 20) has 1 byte or more of UTF-8 with no end mark. The text is well formed and has no control character: not U+0000 to U+001F, not U+007F to U+009F, and none of the marks that start a line or turn the direction of the text (U+2028 to U+202E, U+2066 to U+2069). A limit counts bytes, and a letter with an accent takes two. A text that breaks a rule makes the packet bad.

The fonts of the game have the letters of Windows-1252, so the client draws the accents of the languages of the west of Europe and of the Americas. The client adds one sign to a free place of the fonts: `∞`. For another letter the client draws the letter without its accent, or `?` when there is none (`src/client/render/font_letters.c`). A later client with more letters needs no new packet.

## The item list

Every OverRosa packet is a fixed core, then zero or more items (`WIRE_API` 3, `docs/review-2026-12-19.md`). An item is an id (1 byte), a length (1 byte) and the value. The rules:

- A reader accepts a packet longer than its core. The largest packet is 512 bytes (`WIRE_PACKET_MAX`).
- An id from 1 to 127 is optional. A reader that does not know it skips it. An id from 128 to 255 is critical. A reader that does not know it refuses the whole packet.
- The ids 112 to 127 are grease. A writer may send one now and then, so every reader stays tested against an unknown item.
- The id 0 is never used. An id comes at most once in a packet. A known id with a wrong length makes the packet bad. An item that runs past the end makes the packet bad.
- The ids 1 to 15 belong to the packet type. The ids from 16 up mean the same in all packets: `sequence` (16, u16), `token` (17, 4 bytes), `features` (18, u32, in the ring and the answer), `point` (19, 4 bytes) and `text` (20, 1 byte or more).
- A known field of the core stays canonical: an unused field is 0, so two writers make the same bytes.

The features: bit 0 (`WIRE_FEATURE_APPEARANCE`) says that the client reads the packet 0x70. The host sends 0x70 only to a client that named it.
