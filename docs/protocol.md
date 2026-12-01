# OverRosa API v1 (draft)

Status: draft. The format can change until milestone M0 ends.

The API is HTTP/1.1 over TCP. The port is the game port of the server. The server answers only the paths below. Every other path gets 404.

## Discovery

The client opens a TCP connection to the game port. Three cases:

| Result | Meaning |
| --- | --- |
| Connection refused | A vanilla server. The client plays without OverRosa. |
| No answer for 2 seconds | The same as refused. |
| Connected | The client sends `GET /overrosa/v1/manifest`. |

## GET /overrosa/v1/manifest

The answer is a JSON object with `Content-Type: application/json`. The body is at most 256 KB.

```json
{
  "api": 1,
  "pack": "<sha256 of the entries, hex>",
  "name": "Short text for the consent screen",
  "entries": [
    { "slot": "texture/desert01.png", "sha256": "<hex>", "size": 123456 }
  ]
}
```

Rules:

- `api` must be 1. The client ignores a pack with another value.
- `pack` is the SHA-256 of the entries in the order of the list. The client uses it to know that a pack did not change.
- `slot` must be one name of the slot table of the client. The client ignores an entry with another name.
- `size` is the size of the file in bytes. The client checks it before and after the download.
- The client ignores an entry above its limits. It does not fail the pack for it.
- Text fields are UTF-8 and the client shows `name` cut to 64 characters.

## GET /overrosa/v1/asset/<sha256>

The answer is the file bytes with `Content-Type: application/octet-stream` and a `Content-Length`. The client reads at most `size` bytes of the entry. The client checks the SHA-256 of the file. A mismatch drops the file.

## Slots

The slot table lives in the client (`src/client/overrosa/slots.c`, planned). A slot has a kind (`texture`, `sound`, `model`), the name of the default file and a limit. The table comes from the names in `src/client/setup/client_setup.c`. A host gets the table from the docs of the release.

## Limits

| Limit | Default |
| --- | --- |
| One file | 32 MB |
| One pack | 128 MB |
| Entries | 512 |
| Texture size | 4096 by 4096 pixels |
| Sound length | 30 seconds |
| Time for the manifest | 5 seconds |
| Time for a whole download | 120 seconds |

The client uses the lower value of its own limit and the limit that the user set in `config.txt`.

## Versions

A change that old clients cannot read raises `api`. A new field that old clients can skip stays in version 1.
