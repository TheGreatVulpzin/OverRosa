# OverRosa API v1 (draft)

Status: draft. The format can change until milestone M0 ends. SubVulpes agrees on the mod parts before they freeze.

The handshake is one UDP packet pair on the game port. The offer and the downloads are HTTP/1.1 over TCP, on the port that the handshake answer names (the game port by default). The HTTP service answers only the paths below. Every other path gets 404.

## Handshake (UDP)

The client sends the announcement from the same socket that it uses for the join. The packet starts with the magic `7DFP` of the game, then a type byte. The planned types are 0x40 (announcement) and 0x41 (answer). M0 checks that the original server ignores them and that no other tool uses them.

| Announcement field (0x40) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The highest API version the client knows. |
| `client` | 3 bytes | The client version (major, minor, patch). |
| `flags` | 1 byte | Bit 0: the client can load maps. |
| `nonce` | 4 bytes | A random number that the answer repeats. |
| padding | to 64 bytes | The announcement is longer than the answer, so a faked sender address cannot use the server to hit a third host. |

| Answer field (0x41) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The version that the server uses: the same or lower. |
| `nonce` | 4 bytes | The nonce of the announcement. |
| `session` | 8 bytes | A random token for the HTTP calls. |
| `http_port` | 2 bytes | The TCP port of the HTTP service. |

Rules:

- The client sends the announcement up to 5 times, 150 ms apart, until the answer comes. After the last try with no answer, the client treats the server as a vanilla server and joins it as usual. These are start values.
- A vanilla server ignores the packet, so this adds no change and no risk for it.
- The server keeps the address, the port, the session token and the time of each announcement. A join from an address and port with no announcement is a client without OverRosa (see the plan, "Clients without OverRosa").
- The server limits the announcements for each address (for example 10 each second). It drops the rest.
- An announcement with the wrong size or an unknown `api` gets no answer.

## POST /overrosa/v1/offer

The client sends this after the handshake, with the header `X-OverRosa-Session`. The client says what it can accept. The body is JSON, at most 16 KB. The answer is the offer.

```json
{
  "api": 1,
  "client": "overrosa 0.1.0",
  "limits": {
    "file": 16777216,
    "mod": 67108864,
    "total": 268435456,
    "texture_pixels": 4096,
    "sound_seconds": 30
  },
  "kinds": {
    "texture": ["png"],
    "sound": ["wav"],
    "model": ["csm"],
    "map": ["sbc", "sbb", "sbl"]
  },
  "maps": true
}
```

Rules:

- `api` is the highest version the client knows. The server answers with the same version or a lower one.
- `limits` are the limits the client accepts after it applies its own and the user's settings. The server never offers more.
- `kinds` lists the formats the client can load for each kind. A kind that is missing is a kind the client cannot load.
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
        { "path": "weapon/ak47.csm", "sha256": "<hex>", "size": 40213 }
      ]
    },
    {
      "id": "example.small-city",
      "name": "Small City",
      "version": "0.3.0",
      "required": true,
      "sim": true,
      "files": [
        { "path": "city.sbc", "sha256": "<hex>", "size": 4096 }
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

- `plugins` is optional and is information only. The client shows it on the consent screen and never downloads or runs anything from it. The server chooses what to list. The client shows at most 32 entries and cuts each text.
- The order of `mods` is the order of the layers. When two mods have the same `path`, the later one wins and the client warns the player.
- `required` means the client must have the mod to join. A map mod is always `required`.
- `sim` means the mod changes the simulation (a map, or a model with collision). The server loads the same files.
- `path` is the path of the base file that the file replaces. It must be in the slot table of the client, or follow the map name rules. The client refuses a mod with another path (see "Paths").
- `size` is the size of the file in bytes. The client checks it before and after the download.
- The client refuses a mod that has a file above its limits. If the mod is `required`, the client does not join.
- Text fields are UTF-8. The client shows `name` cut to 64 characters and `reason` cut to 128.
- The server must not send a file above the limits of the offer request.
- The downloads use the `http_port` of the handshake answer.

## GET /overrosa/v1/asset/<sha256>

The answer is the file bytes with `Content-Type: application/octet-stream` and a `Content-Length`. The client sends the `session` token in the header `X-OverRosa-Session`. The client reads at most `size` bytes and checks the SHA-256. A mismatch drops the file. The same file in two mods is downloaded once.

## Paths

A path is relative. The client refuses the whole mod when a path:

- has `..`, a drive letter, a leading slash or a backslash,
- is a link or has a reserved Windows name (`con`, `nul`, `aux` and the like),
- is not in the slot table and is not a map file name.

A map file name has only letters, digits and underscores (at most 63 characters). The `.sbc` file lists the buildings by name. Each `.sbb` lists the blocks by name. The client checks that every named file is in a mod or in the base game.

## File types

The client checks the type of each file by its content, not by its name: a PNG signature for a texture, a RIFF header for a sound, `CSMo` for a model, and the map headers. It refuses executables, libraries, archives and every other type. The parsers also check every count against their buffers (see "Safety" in the plan).

## Limits

| Limit | Default |
| --- | --- |
| One file | 16 MB |
| One mod | 64 MB |
| All mods of one server | 256 MB |
| Texture size | 4096 by 4096 pixels |
| Sound length | 30 seconds |
| Time for the offer | 5 seconds |
| Time for a whole download | 120 seconds |

The client uses the lower value of its own limit and the limit that the user set in `config.txt`. These are start values. M0 and M6 measure them with real assets.

## Versions

A change that old clients cannot read raises `api`. A new field that old clients can skip stays in version 1.
