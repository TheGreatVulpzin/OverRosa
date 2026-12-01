# OverRosa API v1 (draft)

Status: draft. The format can change until milestone M0 ends.

The API is HTTP/1.1 over TCP. The port is the game port of the server. The server answers only the paths below. Every other path gets 404.

## Probe

The client opens a TCP connection to the game port. Three cases:

| Result | Meaning |
| --- | --- |
| Connection refused | A vanilla server. The client plays without OverRosa. |
| No answer for 2 seconds | The same as refused. |
| Connected | The client sends `POST /overrosa/v1/hello`. |

## POST /overrosa/v1/hello

The client says what it can accept. The body is JSON, at most 16 KB.

```json
{
  "api": 1,
  "client": "overrosa 0.1.0",
  "limits": {
    "file": 33554432,
    "pack": 134217728,
    "entries": 512,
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

The answer to the hello is a JSON object, at most 256 KB.

```json
{
  "api": 1,
  "status": "ok",
  "pack": "<sha256 of the entries, hex>",
  "name": "Short text for the consent screen",
  "session": "<random token, hex>",
  "entries": [
    { "slot": "texture/desert01.png", "sha256": "<hex>", "size": 123456, "required": false, "sim": false },
    { "slot": "map/city.sbc", "sha256": "<hex>", "size": 4096, "required": true, "sim": true }
  ]
}
```

`status` has three values:

| Status | Meaning |
| --- | --- |
| `ok` | The offer is in `entries`. |
| `incompatible` | The server needs something the client cannot do. The field `reason` has a short text. The client shows it and does not join. |
| `none` | The server has no pack for this client. The client plays with the default files. |

Rules:

- `pack` is the SHA-256 of the entries in the order of the list. The client uses it to know that a pack did not change.
- `slot` must be one name of the slot table of the client (or a map file name that follows the map name rules). The client ignores an entry with another name.
- `size` is the size of the file in bytes. The client checks it before and after the download.
- `required` means the client must have the file to join. If the client cannot load a required entry, it does not join.
- `sim` means the file changes the simulation (a map file or a model with collision). The server loads the same file.
- The client drops an entry above its own limits. If the entry is required, the client does not join.
- Text fields are UTF-8. The client shows `name` cut to 64 characters and `reason` cut to 128.
- The server must not send an entry above the limits of the hello.

## GET /overrosa/v1/asset/<sha256>

The answer is the file bytes with `Content-Type: application/octet-stream` and a `Content-Length`. The client sends the `session` token in the header `X-OverRosa-Session`. The client reads at most `size` bytes of the entry and checks the SHA-256. A mismatch drops the file.

## Slots

The slot table lives in the client (`src/client/overrosa/slots.c`, planned). A slot has a kind (`texture`, `sound`, `model`, `map`), the name of the default file and a limit. The table comes from the names in `src/client/setup/client_setup.c` and from the map file rules. A host gets the table from the docs of the release.

Map names: a map file name has only letters, digits and underscores (at most 63 characters). The `.sbc` file lists the buildings by name. Each `.sbb` lists the blocks by name. The client checks that every named file is in the pack.

## Limits

| Limit | Default |
| --- | --- |
| One file | 32 MB |
| One pack | 128 MB |
| Entries | 512 |
| Texture size | 4096 by 4096 pixels |
| Sound length | 30 seconds |
| Time for the offer | 5 seconds |
| Time for a whole download | 120 seconds |

The client uses the lower value of its own limit and the limit that the user set in `config.txt`.

## Versions

A change that old clients cannot read raises `api`. A new field that old clients can skip stays in version 1.
