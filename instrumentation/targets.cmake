# Verification targets. CMakeLists.txt includes this file when SV_BUILD_INSTRUMENTATION is ON.
# Paths are relative to the root folder of the repository.

add_library(sv_wsock32 SHARED
    instrumentation/hook/proxy.c
    instrumentation/hook/netguard.c
    instrumentation/hook/hook.c
    instrumentation/hook/console.c
    instrumentation/hook/hooks_024d.c
    instrumentation/hook/verify.c
    instrumentation/hook/record.c instrumentation/hook/force.c
    instrumentation/hook/capture.c
    instrumentation/hook/imports.c
    instrumentation/hook/hooks_lifted.c
    instrumentation/hook/hooks_record.c
    instrumentation/hook/record_imports.c
    instrumentation/runtime/profile.c
    src/lifted/lifted_024d.c
    src/platform/x87_math.c
    instrumentation/hook/wsock32.def
    src/server/accounts.c
    src/server/events.c
    src/server/players.c
    src/server/main_loop.c
    ${SV_REWRITTEN_SOURCES}
)
set_target_properties(sv_wsock32 PROPERTIES OUTPUT_NAME wsock32)
target_include_directories(sv_wsock32 PRIVATE src/include src/lifted instrumentation/hook instrumentation/runtime ${SV_REWRITTEN_INCLUDES})
# Lifted Ghidra code: x87 math like the original (/arch:IA32), no warnings (decompiler style).
set_source_files_properties(src/lifted/lifted_024d.c PROPERTIES COMPILE_OPTIONS "/arch:IA32;/W0;/WX-;/we4013")
set_source_files_properties(instrumentation/hook/hooks_lifted.c instrumentation/hook/hooks_record.c src/lifted/lifted_table.c PROPERTIES COMPILE_OPTIONS "/W0;/WX-")
target_compile_options(sv_wsock32 PRIVATE /W4 /WX /utf-8)
target_compile_definitions(sv_wsock32 PRIVATE _CRT_SECURE_NO_WARNINGS SR_TEST_MEMORY)
# Static CRT: the DLL does not depend on a redistributable.
set_property(TARGET sv_wsock32 PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Map file (build/hook/wsock32.map): turns a crash offset "WSOCK32.dll+0x..." into a function name.
target_link_options(sv_wsock32 PRIVATE /MAP)

# Proxy wsock32.dll for subrosa.exe (client). Its own output folder: the file name is the same.
add_library(cl_wsock32 SHARED instrumentation/client/cl_proxy.c instrumentation/client/wsock32.def)
set_target_properties(cl_wsock32 PROPERTIES OUTPUT_NAME wsock32
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/client ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/client
    PDB_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/client)
target_include_directories(cl_wsock32 PRIVATE instrumentation/hook)
target_compile_options(cl_wsock32 PRIVATE /W4 /WX /utf-8)
target_compile_definitions(cl_wsock32 PRIVATE _CRT_SECURE_NO_WARNINGS)
# The call counter needs the table of instrumentation/client/gen_count_table.py.
if(EXISTS ${CMAKE_SOURCE_DIR}/build/lift/client_win/cl_count_table.c)
    target_sources(cl_wsock32 PRIVATE instrumentation/client/cl_count.c build/lift/client_win/cl_count_table.c
        instrumentation/hook/hook.c)
    target_include_directories(cl_wsock32 PRIVATE src/include instrumentation/runtime)
    target_compile_definitions(cl_wsock32 PRIVATE CL_COUNT SR_TEST_MEMORY)
    set_source_files_properties(build/lift/client_win/cl_count_table.c PROPERTIES COMPILE_OPTIONS "/W0;/WX-")
endif()
# Clean files of the server that the client uses in place of lifted C (analysis/client_win/adopted.txt).
# The storage adapter of the client puts each sr_data_<name> at its address in the client image.
set(CL_ADOPTED_OBJECTS)
add_library(client_adopted OBJECT ${CL_ADOPTED} instrumentation/client/runtime/storage_unplaced.c instrumentation/client/runtime/server_stubs.c instrumentation/client/runtime/cl_fn.c)
target_include_directories(client_adopted PRIVATE instrumentation/client/runtime src/include src/lifted src/platform src/client ${SV_REWRITTEN_INCLUDES})
target_compile_options(client_adopted PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(client_adopted PRIVATE _CRT_SECURE_NO_WARNINGS SR_TEST_MEMORY SR_CLIENT_IMAGE)
set_property(SOURCE src/net/server.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_adopted>:addvoice=server_voice_slot>")
set_property(SOURCE src/game/game_setup.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_adopted>:setupgame=server_setupgame>")
set_property(SOURCE src/game/options.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_adopted>:loadsaveoptions=server_loadsaveoptions>")
set_property(TARGET client_adopted PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CL_ADOPTED_OBJECTS $<TARGET_OBJECTS:client_adopted>)
# Lifted client code with the hook tables of the lifter, the verifier and the recorder. The hook
# tables are generated under build/ by instrumentation/client/pipeline.sh and are not in the
# repository, so a fresh checkout skips the client targets.
if(EXISTS ${CMAKE_SOURCE_DIR}/src/lifted/client/lifted_client.c
   AND EXISTS ${CMAKE_SOURCE_DIR}/build/lift/client_win/hooks_lifted.c
   AND EXISTS ${CMAKE_SOURCE_DIR}/build/lift/client_win/hooks_record.c)
    target_sources(cl_wsock32 PRIVATE instrumentation/client/cl_hooks.c
        src/lifted/client/lifted_client.c build/lift/client_win/hooks_lifted.c build/lift/client_win/hooks_record.c
        instrumentation/hook/verify.c instrumentation/hook/record.c instrumentation/hook/force.c instrumentation/hook/record_imports.c
        instrumentation/hook/imports.c instrumentation/runtime/profile.c src/platform/x87_math_client.c ${CL_ADOPTED_OBJECTS})
    target_include_directories(cl_wsock32 PRIVATE src/lifted src/platform)
    target_compile_definitions(cl_wsock32 PRIVATE CL_HOOKS)
    # The clean code calls the system libraries by name: the thunks send each call to the import of the
    # target (build/lift/client_win/system_thunks.c, made by instrumentation/client/gen_system_thunks.py).
    target_sources(cl_wsock32 PRIVATE build/lift/client_win/system_thunks.c)
    target_link_libraries(cl_wsock32 PRIVATE ws2_32)
    set_source_files_properties(build/lift/client_win/system_thunks.c PROPERTIES COMPILE_OPTIONS "/W0;/WX-")
    set_source_files_properties(src/lifted/client/lifted_client.c PROPERTIES COMPILE_OPTIONS "/arch:IA32;/W0;/WX-;/we4013")
    set_source_files_properties(build/lift/client_win/hooks_lifted.c build/lift/client_win/hooks_record.c PROPERTIES COMPILE_OPTIONS "/W0;/WX-")

    # Offline harness for the client: the same program as the server harness, with the client sources.
    add_executable(harness_client instrumentation/tests/harness.c instrumentation/client/check_image_io.c instrumentation/hook/verify.c instrumentation/hook/hook.c
        instrumentation/hook/record.c instrumentation/hook/force.c instrumentation/hook/imports.c instrumentation/hook/console.c instrumentation/tests/harness_ui.c
        instrumentation/platform/plat_test.c src/lifted/client/lifted_client.c src/lifted/client/lifted_table.c
        src/platform/x87_math_client.c ${CL_ADOPTED_OBJECTS})
    target_include_directories(harness_client PRIVATE src/include src/lifted src/platform src/client instrumentation/platform
        instrumentation/hook instrumentation/runtime build/lift/client_win)
    target_compile_options(harness_client PRIVATE /W4 /WX /utf-8)
    target_compile_definitions(harness_client PRIVATE _CRT_SECURE_NO_WARNINGS SV_MAX_PAGES=114688 SR_TEST_MEMORY SR_CLIENT_IMAGE CL_HARNESS SV_FULL_EVERY_DEFAULT=1)
    target_link_options(harness_client PRIVATE /LARGEADDRESSAWARE /MAP /BASE:0x50000000 /DYNAMICBASE:NO /FIXED:NO)
    target_sources(harness_client PRIVATE build/lift/client_win/system_thunks.c)
    target_link_libraries(harness_client PRIVATE ws2_32)
    set_property(TARGET harness_client PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set_source_files_properties(src/lifted/client/lifted_client.c PROPERTIES COMPILE_OPTIONS "/arch:IA32;/W0;/WX-;/we4013")
    set_source_files_properties(src/lifted/client/lifted_table.c PROPERTIES COMPILE_OPTIONS "/W0;/WX-")

    # Standalone client, level 1: lifted C in its own image region (Phase 7.5). The image tables come
    # from instrumentation/lift/gen_image.py --client.
    if(EXISTS ${CMAKE_SOURCE_DIR}/build/client_image/image_client.c)
        add_library(client_lifted OBJECT EXCLUDE_FROM_ALL src/lifted/client/lifted_client.c)
        target_include_directories(client_lifted PRIVATE src/include src/lifted src/platform build/lift/client_win)
        target_compile_options(client_lifted PRIVATE /arch:IA32 /W0 /utf-8)
        target_compile_definitions(client_lifted PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE)
        set_property(TARGET client_lifted PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        add_executable(subvulpes-client EXCLUDE_FROM_ALL src/standalone/client_main.c src/platform/client_crt.c
            src/standalone/client_smoke.c instrumentation/client/gl_trace.c
            build/client_image/image_client.c build/client_image/client_gl.c
            build/client_image/client_gl_glee.c third_party/glee/GLee.c
            $<TARGET_OBJECTS:client_lifted> src/lifted/client/lifted_table.c src/platform/x87_math_client.c ${CL_ADOPTED_OBJECTS})
        target_include_directories(subvulpes-client PRIVATE src/include src/lifted src/standalone src/platform src/client third_party/glee)
        set_source_files_properties(third_party/glee/GLee.c PROPERTIES COMPILE_OPTIONS "/W0")
        target_link_libraries(subvulpes-client PRIVATE opengl32)
        target_compile_options(subvulpes-client PRIVATE /W4 /utf-8)
        target_compile_definitions(subvulpes-client PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE)
        target_link_options(subvulpes-client PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG)
        set_target_properties(subvulpes-client PROPERTIES OUTPUT_NAME opensubrosa_client)
        set_property(TARGET subvulpes-client PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        set_source_files_properties(src/lifted/client/lifted_table.c PROPERTIES COMPILE_OPTIONS "/W0")
        set_source_files_properties(build/client_image/image_client.c build/client_image/client_gl.c PROPERTIES COMPILE_OPTIONS "/W0")
    endif()
endif()
set_property(TARGET cl_wsock32 PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_options(cl_wsock32 PRIVATE /MAP)

add_executable(check_types instrumentation/tests/check_types.c)
target_include_directories(check_types PRIVATE src/include)
target_compile_options(check_types PRIVATE /W4 /WX /utf-8)

add_executable(test_verify instrumentation/tests/test_verify.c instrumentation/hook/verify.c instrumentation/hook/hook.c instrumentation/hook/console.c instrumentation/hook/record.c instrumentation/hook/force.c)
target_include_directories(test_verify PRIVATE src/include instrumentation/hook instrumentation/runtime)
target_compile_options(test_verify PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_verify PRIVATE _CRT_SECURE_NO_WARNINGS SR_TEST_MEMORY)

# Test of the code that checks what a server sends: SHA-256 and the reader of an offer. It needs no
# game file and no window.
add_executable(test_offer instrumentation/tests/test_offer.c src/common/sha256.c src/common/name_rules.c
    src/common/asset_slots.c src/common/offer.c src/common/json_read.c)
target_include_directories(test_offer PRIVATE src/common)
target_compile_options(test_offer PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_offer PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the core of the asset layer on a fake disk. It needs no game file and no window.
add_executable(test_assets instrumentation/tests/test_assets.c src/common/asset_core.c src/common/asset_registry.c src/common/asset_slots.c
    src/common/name_rules.c ${MOD_MANIFEST_SOURCES})
target_include_directories(test_assets PRIVATE src/common)
target_compile_options(test_assets PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_assets PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the registries of new assets: the numbers from the order of the offer. It needs no game file and no window.
add_executable(test_registry instrumentation/tests/test_registry.c src/common/asset_registry.c src/common/name_rules.c)
target_include_directories(test_registry PRIVATE src/common)
target_compile_options(test_registry PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_registry PRIVATE _CRT_SECURE_NO_WARNINGS)

# The reader of the item records (slice S3).
add_executable(test_item_records instrumentation/tests/test_item_records.c ${MOD_RECORD_SOURCES}
    src/common/asset_registry.c src/common/name_rules.c)
target_include_directories(test_item_records PRIVATE src/common)
target_compile_options(test_item_records PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_item_records PRIVATE _CRT_SECURE_NO_WARNINGS)

# The table of the keys of a mod: the units, the limits and the names (docs/mod-keys.md).
add_executable(test_mod_keys instrumentation/tests/test_mod_keys.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_mod_keys PRIVATE src/common)
target_compile_options(test_mod_keys PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_mod_keys PRIVATE _CRT_SECURE_NO_WARNINGS)
add_executable(test_mod_resolve instrumentation/tests/test_mod_resolve.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_mod_resolve PRIVATE src/common)
target_compile_options(test_mod_resolve PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_mod_resolve PRIVATE _CRT_SECURE_NO_WARNINGS)

# The page of the keys of a mod (docs/mod-keys-built.md), from the table of the readers.
add_executable(overrosa_keys src/tools/overrosa_keys.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(overrosa_keys PRIVATE src/common)
target_compile_options(overrosa_keys PRIVATE /W4 /WX /utf-8)
target_compile_definitions(overrosa_keys PRIVATE _CRT_SECURE_NO_WARNINGS)

# The records file that every client gets, and its reader (slice S14).
add_executable(test_mod_build instrumentation/tests/test_mod_build.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_mod_build PRIVATE src/common)
target_compile_options(test_mod_build PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_mod_build PRIVATE _CRT_SECURE_NO_WARNINGS)

# The files of content/, the vehicle records and the vehicle catalog (slice S4).
add_executable(test_content instrumentation/tests/test_content.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_content PRIVATE src/common)
target_compile_options(test_content PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_content PRIVATE _CRT_SECURE_NO_WARNINGS)

# The effect records and the effect catalog (slice S6b).
add_executable(test_effects instrumentation/tests/test_effects.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_effects PRIVATE src/common)
target_compile_options(test_effects PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_effects PRIVATE _CRT_SECURE_NO_WARNINGS)

# The sound records, and the rules that say which sound plays.
add_executable(test_sounds instrumentation/tests/test_sounds.c src/client/audio/sound_mods.c src/client/audio/sound_loops.c
    src/client/setup/location_places.c
    ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_sounds PRIVATE src/include src/platform src/client src/client/native ${SV_REWRITTEN_INCLUDES})
target_compile_options(test_sounds PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_compile_definitions(test_sounds PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_OVERROSA_TABLES)

# The decoder of the OGG files, with a real file.
add_executable(test_ogg instrumentation/tests/test_ogg.c ${OGG_DECODE_SOURCES} ${VORBIS_SOURCES} src/common/media_check.c)
target_include_directories(test_ogg PRIVATE src/common src/client)
target_compile_options(test_ogg PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_compile_definitions(test_ogg PRIVATE _CRT_SECURE_NO_WARNINGS)

# The movement of the parts of the effects.
add_executable(test_effect_parts instrumentation/tests/test_effect_parts.c src/client/render/effect_parts.c src/client/render/camera_shake.c src/common/vectors.c
    src/platform/x87_math.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_effect_parts PRIVATE src/include src/platform src/client src/client/native ${SV_REWRITTEN_INCLUDES})
target_compile_options(test_effect_parts PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_compile_definitions(test_effect_parts PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OS_DIRECT SR_OVERROSA_TABLES)

# The body records and the body catalog (slice S5d).
add_executable(test_body instrumentation/tests/test_body.c ${MOD_RECORD_SOURCES} src/common/name_rules.c)
target_include_directories(test_body PRIVATE src/common)
target_compile_options(test_body PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_body PRIVATE _CRT_SECURE_NO_WARNINGS)

# The catalog of the new item types (slice S3).
add_executable(test_item_catalog instrumentation/tests/test_item_catalog.c ${MOD_RECORD_SOURCES}
    src/common/name_rules.c)
target_include_directories(test_item_catalog PRIVATE src/common)
target_compile_options(test_item_catalog PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_item_catalog PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the host catalog and the offer writer on a fake disk. The offers go through the reader of
# the client. It needs no game file and no window.
add_executable(test_host instrumentation/tests/test_host.c src/common/utf8.c src/host/host_catalog.c src/host/host_offer.c src/host/host_bodies.c src/host/host_refs.c src/host/host_records.c
    src/common/offer.c src/common/json_read.c src/common/sha256.c src/common/asset_slots.c src/common/name_rules.c
    ${MOD_MANIFEST_SOURCES} src/common/media_check.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c)
target_include_directories(test_host PRIVATE src/common src/host)
target_compile_options(test_host PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_host PRIVATE _CRT_SECURE_NO_WARNINGS)

# The reader of the chunks of a map file or a model (slice S5b).
add_executable(test_chunk_file instrumentation/tests/test_chunk_file.c src/common/chunk_file.c)
target_include_directories(test_chunk_file PRIVATE src/common)
target_compile_options(test_chunk_file PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_chunk_file PRIVATE _CRT_SECURE_NO_WARNINGS)

# The chunks of a building file of version 11 and the building check (slice S5b).
add_executable(test_building_chunks instrumentation/tests/test_building_chunks.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c
    src/common/map_check.c)
target_include_directories(test_building_chunks PRIVATE src/common)
target_compile_options(test_building_chunks PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_building_chunks PRIVATE _CRT_SECURE_NO_WARNINGS)

# The chunks of a city file of version 7 and the city check (slice S5b, step 2).
add_executable(test_city_chunks instrumentation/tests/test_city_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/building_chunks.c
    src/common/chunk_file.c src/common/map_check.c)
target_include_directories(test_city_chunks PRIVATE src/common)
target_compile_options(test_city_chunks PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_city_chunks PRIVATE _CRT_SECURE_NO_WARNINGS)

# The chunks of a block file of version 3 and the block check (slice S5b, step 3).
add_executable(test_block_chunks instrumentation/tests/test_block_chunks.c src/common/block_chunks.c src/common/city_chunks.c
    src/common/building_chunks.c src/common/chunk_file.c src/common/map_check.c)
target_include_directories(test_block_chunks PRIVATE src/common)
target_compile_options(test_block_chunks PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_block_chunks PRIVATE _CRT_SECURE_NO_WARNINGS)

# The grid that finds the triangle across each edge, against the loops of the game that it replaces.
add_executable(test_tri_adjacency instrumentation/tests/test_tri_adjacency.c src/common/tri_adjacency.c)
target_include_directories(test_tri_adjacency PRIVATE src/common)
target_compile_options(test_tri_adjacency PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_tri_adjacency PRIVATE _CRT_SECURE_NO_WARNINGS)

# The type numbers of the records of the mods for a server that does not use the game code (slices S3 to S5).
add_executable(test_host_content instrumentation/tests/test_host_content.c src/host/host_content.c src/host/host_records.c src/host/host_catalog.c
    ${MOD_RECORD_SOURCES} src/common/media_check.c src/common/dds_decode.c src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c
    src/common/block_chunks.c src/common/chunk_file.c src/common/utf8.c src/common/offer.c src/common/json_read.c src/common/sha256.c
    src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES})
target_include_directories(test_host_content PRIVATE src/common src/host)
target_compile_options(test_host_content PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_host_content PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the host module: the ring and the answer, the policy, the HTTP calls and the reader of the
# offer request, on a fake disk. It needs no game file, no socket and no window.
add_executable(test_host_proto instrumentation/tests/test_host_proto.c src/host/host.c src/host/host_head.c src/host/host_request.c
    src/host/host_catalog.c src/host/host_offer.c src/host/host_bodies.c src/host/host_refs.c src/host/host_records.c src/common/wire.c src/common/utf8.c src/common/offer.c src/common/json_read.c
    src/common/sha256.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES} src/common/media_check.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c)
target_include_directories(test_host_proto PRIVATE src/common src/host)
target_compile_options(test_host_proto PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_host_proto PRIVATE _CRT_SECURE_NO_WARNINGS)

# The host service (it serves a folder of mods over real sockets) and its test client. The script
# instrumentation/tests/test_host_service.ps1 runs them against each other on the loopback address.
add_executable(overrosa_host src/host/host_service.c src/host/host_net.c src/host/host.c src/host/host_head.c src/host/host_request.c
    src/host/host_catalog.c src/host/host_offer.c src/host/host_bodies.c src/host/host_refs.c src/host/host_records.c src/common/wire.c src/common/utf8.c src/common/offer.c src/common/json_read.c
    src/common/sha256.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES} src/common/media_check.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c)
target_include_directories(overrosa_host PRIVATE src/common src/host)
target_compile_options(overrosa_host PRIVATE /W4 /WX /utf-8)
target_compile_definitions(overrosa_host PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(overrosa_host PRIVATE ws2_32 bcrypt)

# Test of the shared rules for models, sounds and pictures, and of the deep scan of the host catalog.
add_executable(test_media_check instrumentation/tests/test_media_check.c src/common/media_check.c src/common/dds_decode.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c src/common/utf8.c src/host/host_catalog.c src/host/host_records.c
    src/common/offer.c src/common/json_read.c src/common/sha256.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES})
target_include_directories(test_media_check PRIVATE src/common src/host)
target_compile_options(test_media_check PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_media_check PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the pose rule of a skinned model (src/common/skin_pose.c) against the numbers of tools/skin_retarget.py.
# The spring bones (slice S5c).
add_executable(test_skin_spring instrumentation/tests/test_skin_spring.c src/common/skin_spring.c src/common/skin_clip.c src/common/skin_pose.c src/common/media_check.c src/common/dds_decode.c)
target_include_directories(test_skin_spring PRIVATE src/common)
target_compile_options(test_skin_spring PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_skin_spring PRIVATE _CRT_SECURE_NO_WARNINGS)

# The clip sampler (slice S5c).
add_executable(test_skin_clip instrumentation/tests/test_skin_clip.c src/common/skin_clip.c src/common/skin_spring.c src/common/skin_pose.c src/common/media_check.c src/common/dds_decode.c)
target_include_directories(test_skin_clip PRIVATE src/common)
target_compile_options(test_skin_clip PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_skin_clip PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(test_skin_pose instrumentation/tests/test_skin_pose.c src/common/skin_pose.c src/common/media_check.c src/common/dds_decode.c)
target_include_directories(test_skin_pose PRIVATE src/common instrumentation/tests)
target_compile_options(test_skin_pose PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_skin_pose PRIVATE _CRT_SECURE_NO_WARNINGS)

# The script machine of the mods (slice S8). The test holds src/script/script_vm.c, so it can count the blocks of memory.
add_executable(test_script_vm instrumentation/tests/test_script_vm.c $<TARGET_OBJECTS:script_lua>)
target_include_directories(test_script_vm PRIVATE src/script third_party/lua/src)
target_compile_options(test_script_vm PRIVATE /arch:IA32 /W4 /WX /utf-8)
target_compile_definitions(test_script_vm PRIVATE _CRT_SECURE_NO_WARNINGS)
set_property(TARGET test_script_vm PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_property(SOURCE instrumentation/tests/test_script_vm.c APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/src/script/script_vm.c")

# Golden bytes of the OverRosa packets: a change of a byte is a decision (docs/api-snapshot.txt, docs/changes-for-hosts.md).
add_executable(test_planets instrumentation/tests/test_planets.c src/client/render/planets.c src/client/render/star_table.c)
target_include_directories(test_planets PRIVATE src/client)
target_compile_options(test_planets PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_planets PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(test_wire_golden instrumentation/tests/test_wire_golden.c src/common/wire.c src/common/utf8.c)
target_include_directories(test_wire_golden PRIVATE src/common instrumentation/tests)
target_compile_options(test_wire_golden PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_wire_golden PRIVATE _CRT_SECURE_NO_WARNINGS)

# The pack tool: checks a folder of mods with the rules of the client before a server offers it (docs/pack.md).
add_executable(overrosa_pack src/tools/overrosa_pack.c src/host/host_net.c src/host/host.c src/host/host_head.c src/host/host_request.c
    src/host/host_catalog.c src/host/host_offer.c src/host/host_bodies.c src/host/host_refs.c src/host/host_records.c src/common/wire.c src/common/utf8.c src/common/offer.c src/common/json_read.c
    src/common/sha256.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES} src/common/media_check.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c)
target_include_directories(overrosa_pack PRIVATE src/common src/host)
target_compile_options(overrosa_pack PRIVATE /W4 /WX /utf-8)
target_compile_definitions(overrosa_pack PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(overrosa_pack PRIVATE ws2_32 bcrypt)

# The map tool: lists the places of a map that a mod can name (docs/pack.md).
add_executable(overrosa_map src/tools/overrosa_map.c src/common/map_read.c src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c
    src/common/block_chunks.c src/common/chunk_file.c src/common/name_rules.c)
target_include_directories(overrosa_map PRIVATE src/common)
target_compile_options(overrosa_map PRIVATE /W4 /WX /utf-8)
target_compile_definitions(overrosa_map PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(host_probe instrumentation/tests/host_probe.c src/client/overrosa/fetch.c src/client/overrosa/fetch_winsock.c
    src/common/wire.c src/common/utf8.c src/common/offer.c
    src/common/json_read.c src/common/sha256.c src/common/asset_slots.c src/common/name_rules.c)
target_include_directories(host_probe PRIVATE src/common src/client/overrosa)
target_compile_options(host_probe PRIVATE /W4 /WX /utf-8)
target_compile_definitions(host_probe PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(host_probe PRIVATE ws2_32)

# Test of the HTTP client of the game against fake servers (slow, too big, bad hash, closed in the
# middle). It needs no socket, no game file and no window.
add_executable(test_fetch instrumentation/tests/test_fetch.c src/client/overrosa/fetch.c src/common/sha256.c)
target_include_directories(test_fetch PRIVATE src/common)
target_compile_options(test_fetch PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_fetch PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the download from external HTTPS addresses against a fake web (redirects, trusted hosts, bad hash), and a
# probe that does the same with WinHTTP against a real web server (run by hand).
add_executable(test_url_fetch instrumentation/tests/test_url_fetch.c src/client/overrosa/url_fetch.c src/common/sha256.c)
target_include_directories(test_url_fetch PRIVATE src/common src/client/overrosa)
target_compile_options(test_url_fetch PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_url_fetch PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(url_probe instrumentation/tests/url_probe.c src/client/overrosa/url_fetch.c src/client/overrosa/url_winhttp.c src/client/overrosa/fetch.c src/common/sha256.c)
target_include_directories(url_probe PRIVATE src/common src/client/overrosa)
target_compile_options(url_probe PRIVATE /W4 /WX /utf-8)
target_compile_definitions(url_probe PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(url_probe PRIVATE winhttp ws2_32)

# Test of the cache of the offered files and of the step from an offer to the session layer, on a fake
# disk and on the real disk (in a folder of its own). It needs no game file and no window.
add_executable(test_cache instrumentation/tests/test_cache.c src/client/overrosa/asset_cache.c src/client/overrosa/cache_disk.c
    src/client/overrosa/offer_memory.c src/client/overrosa/mod_manager.c src/client/overrosa/url_fetch.c
    src/client/overrosa/session_files.c src/common/asset_core.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c
    ${MOD_MANIFEST_SOURCES} src/common/sha256.c)
target_include_directories(test_cache PRIVATE src/common src/client/overrosa)
target_compile_options(test_cache PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_cache PRIVATE _CRT_SECURE_NO_WARNINGS)

# Test of the join flow of the client on a fake server and a fake disk, and the same flow against a real host
# over the loopback address (join_probe, run by test_host_service.ps1).
add_executable(test_join_flow instrumentation/tests/test_join_flow.c src/client/overrosa/join_flow.c src/client/overrosa/join_task.c src/client/overrosa/fetch.c src/client/overrosa/url_fetch.c
    src/common/wire.c src/common/utf8.c src/common/offer.c src/common/json_read.c src/client/overrosa/asset_cache.c src/client/overrosa/session_files.c
    src/common/asset_core.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES}
    src/common/sha256.c src/host/host_request.c)
target_include_directories(test_join_flow PRIVATE src/common src/host)
target_compile_options(test_join_flow PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_join_flow PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(join_probe instrumentation/tests/join_probe.c src/client/overrosa/join_flow.c src/client/overrosa/fetch.c src/client/overrosa/url_fetch.c
    src/client/overrosa/fetch_winsock.c src/client/overrosa/cache_disk.c src/common/wire.c src/common/utf8.c src/common/offer.c src/common/json_read.c
    src/client/overrosa/asset_cache.c src/client/overrosa/session_files.c src/common/asset_core.c src/common/asset_registry.c src/common/asset_slots.c
    src/common/name_rules.c ${MOD_MANIFEST_SOURCES} src/common/sha256.c)
target_include_directories(join_probe PRIVATE src/common src/client/overrosa)
target_compile_options(join_probe PRIVATE /W4 /WX /utf-8)
target_compile_definitions(join_probe PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(join_probe PRIVATE ws2_32)

# Test of the scenario forcer on a fake game image.
add_executable(test_force instrumentation/tests/test_force.c instrumentation/hook/force.c)
target_include_directories(test_force PRIVATE src/include instrumentation/hook)
target_compile_options(test_force PRIVATE /W4 /WX /utf-8)
target_compile_definitions(test_force PRIVATE _CRT_SECURE_NO_WARNINGS)

# Offline differential test: loads the 024d as a library, fills .data from a snapshot and
# compares each lifted function with the original on recorded calls (instrumentation/tests/harness.c).
add_executable(harness instrumentation/tests/harness.c instrumentation/hook/verify.c instrumentation/hook/hook.c instrumentation/hook/console.c instrumentation/hook/record.c instrumentation/hook/force.c instrumentation/hook/imports.c
    instrumentation/tests/harness_ui.c instrumentation/platform/plat_test.c src/server/accounts.c src/server/events.c src/server/players.c src/lifted/lifted_024d.c src/lifted/lifted_table.c src/platform/x87_math.c ${SV_REWRITTEN_SOURCES})
target_include_directories(harness PRIVATE src/include src/lifted src/platform instrumentation/platform instrumentation/hook instrumentation/runtime ${SV_REWRITTEN_INCLUDES})
target_compile_options(harness PRIVATE /W4 /WX /utf-8)
target_compile_definitions(harness PRIVATE _CRT_SECURE_NO_WARNINGS SV_MAX_PAGES=49152 SR_TEST_MEMORY)
target_link_options(harness PRIVATE /LARGEADDRESSAWARE /MAP)
set_property(TARGET harness PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# The harness stays out of the way of the 024d test copy (0x20000000..0x45f3b000, tools/re/fixed_base.py).
target_link_options(harness PRIVATE /BASE:0x50000000 /DYNAMICBASE:NO /FIXED:NO)

# Phase 5.2: the CRT of the game (MSVCR100.dll) against the new CRT (ucrtbase.dll).
add_executable(crt_diff instrumentation/tests/crt_diff.c)
target_compile_options(crt_diff PRIVATE /W4 /utf-8)
target_compile_definitions(crt_diff PRIVATE _CRT_SECURE_NO_WARNINGS)

# Input checks of the proxy (instrumentation/hook/netguard.c): packets made by tools/net/srpacket.py.
add_executable(test_netguard instrumentation/tests/test_netguard.c instrumentation/hook/netguard.c)
target_include_directories(test_netguard PRIVATE instrumentation/hook)
target_compile_options(test_netguard PRIVATE /W4 /WX /utf-8)

# The recording object library instruments game C without changing the normal target.
add_library(game_record OBJECT src/lifted/lifted_024d.c ${SV_REWRITTEN_SOURCES})
target_include_directories(game_record PRIVATE src/include src/lifted src/platform instrumentation/runtime ${SV_REWRITTEN_INCLUDES})
target_compile_options(game_record PRIVATE /Gh /W4 /WX /utf-8)
target_compile_definitions(game_record PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_TEST_MEMORY)
set_property(TARGET game_record PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_executable(subvulpes-server-record src/standalone/main.c instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c instrumentation/standalone/fn_table.c
    $<TARGET_OBJECTS:game_record> src/lifted/lifted_table.c src/platform/x87_math.c
    src/server/accounts.c src/server/events.c src/server/players.c src/server/main_loop.c
    src/platform/plat_imports.c instrumentation/standalone/record_shim.c instrumentation/hook/record.c instrumentation/hook/force.c instrumentation/hook/record_imports.c)
target_include_directories(subvulpes-server-record PRIVATE src/include src/lifted src/standalone src/platform instrumentation/standalone instrumentation/hook instrumentation/runtime ${SV_REWRITTEN_INCLUDES})
target_compile_options(subvulpes-server-record PRIVATE /W4 /WX /utf-8)
target_compile_definitions(subvulpes-server-record PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_RECORD SR_TEST_MEMORY)
target_link_options(subvulpes-server-record PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG /INCREMENTAL:NO)
set_target_properties(subvulpes-server-record PROPERTIES OUTPUT_NAME opensubrosa_server_record)
set_property(TARGET subvulpes-server-record PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Identical deterministic cases run with owned storage and the recording memory adapter.
foreach(mode native image)
    add_executable(test_storage_${mode} instrumentation/tests/test_storage.c
        instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
        src/platform/x87_math.c src/platform/plat_imports.c
        src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES})
    target_include_directories(test_storage_${mode} PRIVATE src/include src/standalone src/platform
        instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
    target_compile_definitions(test_storage_${mode} PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE)
    target_compile_options(test_storage_${mode} PRIVATE /W4 /WX /utf-8 /arch:IA32)
    target_link_options(test_storage_${mode} PRIVATE /LARGEADDRESSAWARE)
    set_property(TARGET test_storage_${mode} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endforeach()
target_sources(test_storage_native PRIVATE ${SV_STORAGE_SOURCES})

# The table of humans of the native build (SR_OVERROSA_TABLES): its limit, its end and a freed place.
add_executable(test_humans instrumentation/tests/test_humans.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_humans PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
# The state packet of the server and the reader of the client at the top of the wide tables.
add_executable(test_entity_wire instrumentation/tests/test_entity_wire.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_entity_wire PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_entity_wire PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_entity_wire PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_entity_wire PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_entity_wire PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The item types of the mods in the game table (slice S3), with real files.
add_executable(test_item_mods instrumentation/tests/test_item_mods.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_item_mods PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_item_mods PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_item_mods PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_item_mods PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_item_mods PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The guns of the game shoot as before, and the rules of a gun of a mod (gun_rules.h).
add_executable(test_gun_rules instrumentation/tests/test_gun_rules.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_gun_rules PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_gun_rules PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_gun_rules PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_gun_rules PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_gun_rules PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The mounts and the pieces of the items.
add_executable(test_item_mounts instrumentation/tests/test_item_mounts.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_item_mounts PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_item_mounts PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_item_mounts PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_item_mounts PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_item_mounts PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The containers of the items.
add_executable(test_item_containers instrumentation/tests/test_item_containers.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_item_containers PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_item_containers PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_item_containers PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_item_containers PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_item_containers PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The phone, the key and the money of the items.
add_executable(test_item_parts instrumentation/tests/test_item_parts.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_item_parts PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_item_parts PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_item_parts PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_item_parts PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_item_parts PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The props of the mods: crates, static things and doors.
add_executable(test_prop_mods instrumentation/tests/test_prop_mods.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_prop_mods PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_prop_mods PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_prop_mods PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_prop_mods PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_prop_mods PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The actions of the mods (actions.h).
add_executable(test_actions instrumentation/tests/test_actions.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_actions PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_actions PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_actions PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_actions PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_actions PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The shops of the mods (shops.h).
add_executable(test_shops instrumentation/tests/test_shops.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_shops PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_shops PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_shops PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_shops PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_shops PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The locations, the spawn points and the placements (map_places.h).
add_executable(test_map_places instrumentation/tests/test_map_places.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_map_places PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_map_places PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_map_places PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_map_places PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_map_places PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(test_vehicle_mods instrumentation/tests/test_vehicle_mods.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_vehicle_mods PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_vehicle_mods PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_vehicle_mods PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_vehicle_mods PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_vehicle_mods PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Each key of a mod changes something in the game (mod_keys.h).
add_executable(test_key_use instrumentation/tests/test_key_use.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(test_key_use PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(test_key_use PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_key_use PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_key_use PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_key_use PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The drop test of the pack tool: builds each vehicle of the mods of a folder with the physics of the game and drops it (docs/pack.md).
add_executable(overrosa_drop src/tools/overrosa_drop.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(overrosa_drop PRIVATE src/include src/standalone src/platform
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(overrosa_drop PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(overrosa_drop PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(overrosa_drop PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET overrosa_drop PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The cost of the wide tables of items and objects: prints numbers, not in CI.
add_executable(bench_entities instrumentation/tests/bench_entities.c
    instrumentation/standalone/memory.c instrumentation/standalone/image_024d.c
    src/platform/x87_math.c src/platform/plat_imports.c
    src/server/accounts.c src/server/events.c src/server/players.c ${SV_REWRITTEN_SOURCES} ${SV_STORAGE_SOURCES})
target_include_directories(bench_entities PRIVATE src/include src/standalone src/platform src/net
    instrumentation/runtime instrumentation/standalone ${SV_REWRITTEN_INCLUDES})
target_compile_definitions(bench_entities PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(bench_entities PRIVATE /W4 /utf-8 /arch:IA32)
target_link_options(bench_entities PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET bench_entities PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_definitions(test_humans PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OVERROSA_TABLES)
target_compile_options(test_humans PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_link_options(test_humans PRIVATE /LARGEADDRESSAWARE)
set_property(TARGET test_humans PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_definitions(test_storage_image PRIVATE SR_TEST_MEMORY)
