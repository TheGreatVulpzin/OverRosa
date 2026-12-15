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

### Since the pin 39bc56e (2026-12-14, pin 71ee703)

Additions to the host module:

- New files in the include closure of the host: `content_limits.h`, `chunk_file`, `block_chunks`, `building_chunks`, `city_chunks`, `content_file`, `item_records` and `vehicle_records`. The update script must copy them (SubVulpes did this in `8cbf6b3`).
- The kinds that a client lists in its request now include `dds` (compressed pictures, DXT1 or DXT5). A mod that holds a `.dds` file is left out for a client that did not list the kind, or refused when the mod is required (`HOST_KIND_DDS`).
- New media rules in `media_check` (`media_check_dds`): sides that are powers of two, 1 to 13 levels, exact file size.
- S5c, models with a skeleton and a skin: `media_check` reads the chunks SKEL, SKIN and CLIP of a model (version 2) and refuses a model with a wrong count, a joint out of order, a weight that does not sum to 255 or a place farther than `MEDIA_SKIN_MAX_COORD`. New file in the include closure: `skin_pose` (the client only; a server does not need it). New names in `content_limits.h`: `CONTENT_SKIN_PARTS`, `CONTENT_SKIN_HUMANS`, `CONTENT_MODEL_SKIN_FIRST`, `CONTENT_TEXTURE_SKIN_FIRST`, `CONTENT_MODEL_TABLE_SKIN`, `CONTENT_TEXTURE_TABLE_SKIN`. The model chunk HIDE (one byte for each triangle, the number of the cloth that covers it, up to `MEDIA_HIDE_MAX_COVER`) is checked by `media_check` and shows in `CsmView` as `hide`, `hide_size` and `have_hide`; a reader that does not know the chunk skips it. No name changed.
- The presentation packets of S2b (effects, looks, camera, tint, sky, markers, tags and text) and the registry of the host for items and vehicles (S3, S4, S5).

What the server must do: copy the new files, build with `SR_OVERROSA_TABLES` if it takes the wide tables, and keep the plugin API as it is. A change in the limits reaches the plugin API only by a person.
