# OverRosa API v1 (draft)

Status: draft. The format can change until milestone M0 ends. SubVulpes agrees on the mod parts before they freeze.

The handshake is one UDP packet pair on the game port: the server sends a ring and the client sends an answer. The offer and the downloads are HTTP/1.1 over TCP, on the port that the ring names (the game port by default). The HTTP service answers only the paths below. Every other path gets 404.

## Handshake (UDP)

The server rings after it gets a join from an address and port that it does not know. It holds the new game packet until the decision is made. Each packet starts with the magic `7DFP` of the game, then a type byte. The planned types are 0x40 (ring) and 0x41 (answer). M0 checks that the original client ignores the ring, that the original server ignores the answer, and that no other tool uses these types.

| Ring field (0x40) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The highest API version the server knows. |
| `flags` | 1 byte | Bit 0: the server has mods for clients. |
| `number` | 4 bytes | A random number that the answer repeats. |
| `session` | 8 bytes | A random token for the answer and for the HTTP calls. |
| `http_port` | 2 bytes | The TCP port of the HTTP service. |

The ring is not longer than the join packet that caused it, so a faked sender address cannot use the server to hit a third host. M0 measures the join packet and fixes the size.

| Answer field (0x41) | Size | Meaning |
| --- | --- | --- |
| `api` | 1 byte | The version that the client uses: the same or lower than the ring. |
| `client` | 3 bytes | The client version (major, minor, patch). |
| `flags` | 1 byte | Bit 0: the client can load maps. |
| `number` | 4 bytes | The number of the ring. |
| `session` | 8 bytes | The token of the ring. |

Rules:

- The server sends the ring again for each repeat of the join, up to 5 times. After the last ring with no valid answer, the server treats the connection as a vanilla client. These are start values.
- The server accepts an answer only when its `number` and `session` match a ring that it sent to the same address and port.
- A vanilla client ignores the ring, and a vanilla server never sends one.
- The server keeps the waiting connections in a separate table with a limit. It drops the oldest entries when the table is full.
- The server limits the rings for each address (for example 10 each second). It sends no ring above the limit.
- An answer with the wrong size or an unknown `api` gets no reaction.
- A client with `overrosa=0` in its settings ignores the ring.

## POST /overrosa/v1/offer

The client sends this after the answer, with the header `X-OverRosa-Session`. The client says what it can accept. The body is JSON, at most 16 KB. The answer is the offer.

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
        { "path": "weapon/ak47.csm", "sha256": "<hex>", "size": 40213,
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

- `urls` is optional. It is a list of at most 4 HTTPS addresses, each at most 512 characters. The client tries them in order, only for a domain that is in its trusted list, and uses the HTTP service of the server as the last choice. The hash decides: a file that does not match the hash is dropped, whatever its source. A server that has no `urls` for a file serves it itself.
- `plugins` is optional and is information only. The client shows it on the consent screen and never downloads or runs anything from it. The server chooses what to list. The client shows at most 32 entries and cuts each text.
- The order of `mods` is the order of the layers. When two mods have the same `path`, the later one wins and the client warns the player.
- `required` means the client must have the mod to join. A map mod is always `required`.
- `sim` means the mod changes the simulation (a map, or a model with collision). The server loads the same files.
- `path` is the path of the base file that the file replaces. It must be in the slot table of the client, or follow the map name rules. The client refuses a mod with another path (see "Paths").
- `size` is the size of the file in bytes. The client checks it before and after the download.
- The client refuses a mod that has a file above its limits. If the mod is `required`, the client does not join.
- Text fields are UTF-8. The client shows `name` cut to 64 characters and `reason` cut to 128.
- The server must not send a file above the limits of the offer request.
- The downloads from the server use the `http_port` of the ring. The downloads from `urls` use the address that the file names.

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
