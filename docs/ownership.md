# The owner of each shared file

Made by `tools/svs_manifest.py`. Do not edit by hand. A shared file changes only in the project of its owner (`docs/modular.md`, S11).

| Files | Owner | Who takes them | How |
| --- | --- | --- | --- |
| The game and its packets: all the files that OpenSubRosa24 has | OSR | OR | `git merge upstream/main` |
| The files of the game server that OR changed (list 1) | OSR, and OR for its blocks | SVS | the patches of `tools/export_base_patches.py` |
| The host module (list 2, `docs/svs-manifest.txt`) | OR | SVS | the update script of SVS |
| The script machine (`src/script`, `third_party/lua`, `test_script_vm.c`) | OR | SVS, with step 3 of S8 | the update script of SVS |
| The client of OverRosa (`src/client/overrosa`) and the tools | OR | nobody | |
| The plugin API and `files.c` of the server | SVS | nobody | |

## List 1: the files of the game server that OR changed

- protocol: `src/net`
- simulation: `src/game`
- tables: `src/include`, `src/server/data`

## List 2: the host module

- `src/common/action_records.c`
- `src/common/action_records.h`
- `src/common/asset_core.c`
- `src/common/asset_core.h`
- `src/common/asset_registry.c`
- `src/common/asset_registry.h`
- `src/common/asset_slots.c`
- `src/common/asset_slots.h`
- `src/common/block_chunks.c`
- `src/common/block_chunks.h`
- `src/common/body_catalog.c`
- `src/common/body_catalog.h`
- `src/common/body_records.c`
- `src/common/body_records.h`
- `src/common/budget.h`
- `src/common/building_chunks.c`
- `src/common/building_chunks.h`
- `src/common/bullet_catalog.c`
- `src/common/bullet_catalog.h`
- `src/common/bullet_records.c`
- `src/common/bullet_records.h`
- `src/common/chunk_file.c`
- `src/common/chunk_file.h`
- `src/common/city_chunks.c`
- `src/common/city_chunks.h`
- `src/common/combat_records.c`
- `src/common/combat_records.h`
- `src/common/content_limits.h`
- `src/common/dds_decode.c`
- `src/common/dds_decode.h`
- `src/common/effect_catalog.c`
- `src/common/effect_catalog.h`
- `src/common/effect_records.c`
- `src/common/effect_records.h`
- `src/common/entity_look.c`
- `src/common/entity_look.h`
- `src/common/files.h`
- `src/common/game_records.c`
- `src/common/game_records.h`
- `src/common/input_records.c`
- `src/common/input_records.h`
- `src/common/item_catalog.c`
- `src/common/item_catalog.h`
- `src/common/item_records.c`
- `src/common/item_records.h`
- `src/common/json_read.c`
- `src/common/json_read.h`
- `src/common/key_codes.c`
- `src/common/key_codes.h`
- `src/common/map_check.c`
- `src/common/map_check.h`
- `src/common/map_place.c`
- `src/common/map_place.h`
- `src/common/map_records.c`
- `src/common/map_records.h`
- `src/common/media_check.c`
- `src/common/media_check.h`
- `src/common/mission_records.c`
- `src/common/mission_records.h`
- `src/common/mod_build.c`
- `src/common/mod_build.h`
- `src/common/mod_condition.c`
- `src/common/mod_condition.h`
- `src/common/mod_containers.c`
- `src/common/mod_containers.h`
- `src/common/mod_inputs.c`
- `src/common/mod_inputs.h`
- `src/common/mod_keys.c`
- `src/common/mod_keys.h`
- `src/common/mod_lines.c`
- `src/common/mod_lines.h`
- `src/common/mod_manifest.c`
- `src/common/mod_manifest.h`
- `src/common/mod_message.c`
- `src/common/mod_message.h`
- `src/common/mod_mounts.c`
- `src/common/mod_mounts.h`
- `src/common/mod_names.c`
- `src/common/mod_names.h`
- `src/common/mod_options.c`
- `src/common/mod_options.h`
- `src/common/mod_package.c`
- `src/common/mod_package.h`
- `src/common/mod_parts.c`
- `src/common/mod_parts.h`
- `src/common/mod_records.c`
- `src/common/mod_records.h`
- `src/common/mod_resolve.c`
- `src/common/mod_resolve.h`
- `src/common/mod_states.c`
- `src/common/mod_states.h`
- `src/common/mod_types.c`
- `src/common/name_rules.c`
- `src/common/offer.c`
- `src/common/offer.h`
- `src/common/prop_catalog.c`
- `src/common/prop_catalog.h`
- `src/common/prop_records.c`
- `src/common/prop_records.h`
- `src/common/sha256.c`
- `src/common/sha256.h`
- `src/common/shop_catalog.c`
- `src/common/shop_catalog.h`
- `src/common/shop_records.c`
- `src/common/shop_records.h`
- `src/common/sky_records.c`
- `src/common/sky_records.h`
- `src/common/sound_catalog.c`
- `src/common/sound_catalog.h`
- `src/common/sound_records.c`
- `src/common/sound_records.h`
- `src/common/status_catalog.c`
- `src/common/status_catalog.h`
- `src/common/status_records.c`
- `src/common/status_records.h`
- `src/common/team_records.c`
- `src/common/team_records.h`
- `src/common/ui_records.c`
- `src/common/ui_records.h`
- `src/common/utf8.c`
- `src/common/utf8.h`
- `src/common/vehicle_catalog.c`
- `src/common/vehicle_catalog.h`
- `src/common/vehicle_records.c`
- `src/common/vehicle_records.h`
- `src/common/wire.c`
- `src/common/wire.h`
- `src/host/host.c`
- `src/host/host.h`
- `src/host/host_bodies.c`
- `src/host/host_bodies.h`
- `src/host/host_catalog.c`
- `src/host/host_catalog.h`
- `src/host/host_content.c`
- `src/host/host_content.h`
- `src/host/host_head.c`
- `src/host/host_head.h`
- `src/host/host_net.c`
- `src/host/host_net.h`
- `src/host/host_offer.c`
- `src/host/host_offer.h`
- `src/host/host_records.c`
- `src/host/host_records.h`
- `src/host/host_refs.c`
- `src/host/host_refs.h`
- `src/host/host_request.c`
- `src/host/host_request.h`

## The conformance kit

Test programs that need only list 2. A server builds them with its own copy and runs them after each update. Programs: `test_host_proto`, `test_wire_golden`, `test_media_check`. Files:

- `instrumentation/tests/fake_host_fs.h`
- `instrumentation/tests/test_host_proto.c`
- `instrumentation/tests/test_media_check.c`
- `instrumentation/tests/test_wire_golden.c`
- `instrumentation/tests/wire_golden.inc`
