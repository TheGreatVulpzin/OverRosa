cmake_minimum_required(VERSION 3.20)
project(OverRosa C)

# Hook DLL for subrosadedicated024d.exe (Windows x86, MSVC).
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The server and verification tools need MSVC x86 (32-bit). Use tools/build_server.bat or tools/build_hook.bat.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The version text that the game shows (src/include/sr_version.h): the release tag of the workflow
# (environment OPENSUBROSA_VERSION), else the output of git describe, else "dev".
if(NOT "$ENV{OPENSUBROSA_VERSION}" STREQUAL "")
    set(SR_VERSION "$ENV{OPENSUBROSA_VERSION}")
else()
    execute_process(COMMAND git describe --tags --always --dirty WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE SR_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT SR_VERSION)
        set(SR_VERSION "dev")
    endif()
endif()
add_compile_definitions(SR_VERSION_TEXT="${SR_VERSION}")
option(SV_BUILD_INSTRUMENTATION "Build differential verification and recording tools" ON)

# The normal server and verification targets share the game C sources.
# Verification targets select their memory adapter through a target definition.
file(GLOB SV_CLEAN_SOURCES CONFIGURE_DEPENDS src/common/*.c src/net/*.c src/game/*.c)
# The operating system calls of the clean code. The normal server (SR_OS_DIRECT) calls the system
# directly. The verification targets go through the imports of the game.
list(APPEND SV_CLEAN_SOURCES src/platform/os_calls.c)
set(SV_GAME_SOURCES)
foreach(f ai_car)
    list(APPEND SV_GAME_SOURCES ${CMAKE_SOURCE_DIR}/src/game/${f}.c)
endforeach()
list(REMOVE_ITEM SV_CLEAN_SOURCES ${SV_GAME_SOURCES})
set(SV_REWRITTEN_SOURCES ${SV_CLEAN_SOURCES} ${SV_GAME_SOURCES})
set(SV_REWRITTEN_INCLUDES src/common src/net src/game)

# Storage ownership changes must rebuild every consumer.
set(SV_STORAGE_HEADERS)
foreach(header sr_types.h sr_runtime.h sr_storage.h sr_storage_types.h sr_limits.h)
    list(APPEND SV_STORAGE_HEADERS "${CMAKE_SOURCE_DIR}/src/include/${header}")
endforeach()
file(GLOB SV_STORAGE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/server/data/*.c)
set_property(SOURCE ${SV_REWRITTEN_SOURCES} src/server/accounts.c src/server/events.c
    src/server/players.c src/server/main_loop.c ${SV_STORAGE_SOURCES}
    src/standalone/main.c src/platform/x87_math.c APPEND PROPERTY OBJECT_DEPENDS "${SV_STORAGE_HEADERS}")

set_source_files_properties(${SV_GAME_SOURCES} PROPERTIES COMPILE_OPTIONS "/arch:IA32;/W0;/WX-;/we4013;/Z7")
set_source_files_properties(${SV_CLEAN_SOURCES} PROPERTIES COMPILE_OPTIONS "/arch:IA32;/Z7")

# The clean code of the client and the files that only the client has.
# src/client holds the clean code that only the client has, in one folder for each system (image, render, input, menus).
file(GLOB_RECURSE CL_CLIENT_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/client/*.c)
# libogg and libvorbis (third_party/vorbis/README.md), for the music of the mods. Only the decoder of the client sees their headers.
file(GLOB VORBIS_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/third_party/vorbis/ogg/*.c ${CMAKE_SOURCE_DIR}/third_party/vorbis/vorbis/*.c)
set(OGG_DECODE_SOURCES ${CMAKE_SOURCE_DIR}/src/client/audio/ogg_decode.c ${CMAKE_SOURCE_DIR}/src/client/audio/ogg_memory.c)
set_source_files_properties(${VORBIS_SOURCES} PROPERTIES COMPILE_OPTIONS "/W0")
set_source_files_properties(${VORBIS_SOURCES} ${OGG_DECODE_SOURCES} PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/third_party/vorbis/include)
set(CL_ADOPTED ${SV_REWRITTEN_SOURCES} ${CL_CLIENT_SOURCES} ${VORBIS_SOURCES})

# Import libraries of the DLL files that the game ships (SDL2, OpenAL, Speex). The names of the
# functions are in third_party/syslibs/*.def. The build makes each import library from its list,
# so no DLL file is needed to link.
set(CL_SYSLIB_DIR ${CMAKE_BINARY_DIR}/syslibs)
file(MAKE_DIRECTORY ${CL_SYSLIB_DIR})
set(CL_SYSLIBS)
foreach(syslib SDL2 OpenAL32 libspeex libspeexdsp)
    execute_process(COMMAND ${CMAKE_AR} /nologo /machine:x86 /def:${CMAKE_SOURCE_DIR}/third_party/syslibs/${syslib}.def
        /out:${CL_SYSLIB_DIR}/${syslib}.lib RESULT_VARIABLE syslib_result OUTPUT_QUIET ERROR_QUIET)
    if(NOT syslib_result EQUAL 0)
        message(FATAL_ERROR "Cannot make the import library ${syslib}.lib")
    endif()
    list(APPEND CL_SYSLIBS ${CL_SYSLIB_DIR}/${syslib}.lib)
endforeach()

# The native client: the same sources, one real C object for each datum (src/client/data),
# no image of subrosa.exe and no file of instrumentation/.
add_library(client_native OBJECT EXCLUDE_FROM_ALL ${CL_ADOPTED})
target_include_directories(client_native PRIVATE src/include src/platform src/client src/client/native third_party/glee ${SV_REWRITTEN_INCLUDES})
target_compile_options(client_native PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(client_native PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_OVERROSA_TABLES)
set_property(SOURCE src/net/server.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native>:addvoice=server_voice_slot>")
set_property(SOURCE src/game/game_setup.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native>:setupgame=server_setupgame>")
set_property(SOURCE src/game/options.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native>:loadsaveoptions=server_loadsaveoptions>")
set_property(TARGET client_native PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The native client executable: it holds no image of subrosa.exe and no file of instrumentation/.
add_executable(subvulpes-client-native EXCLUDE_FROM_ALL src/standalone/client_native_main.c
    src/platform/x87_math_client.c third_party/glee/GLee.c $<TARGET_OBJECTS:client_native>)
target_include_directories(subvulpes-client-native PRIVATE src/include src/platform src/client src/client/native third_party/glee)
target_compile_options(subvulpes-client-native PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(subvulpes-client-native PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_OVERROSA_TABLES SR_GUI_SUBSYSTEM)
set_source_files_properties(third_party/glee/GLee.c PROPERTIES COMPILE_OPTIONS "/W0")
target_link_libraries(subvulpes-client-native PRIVATE opengl32 user32 gdi32 ws2_32 iphlpapi shell32 winhttp ${CL_SYSLIBS})
# The game for a player has no console window. The debug and smoke executables keep theirs: a developer reads their output.
target_link_options(subvulpes-client-native PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
set_target_properties(subvulpes-client-native PROPERTIES OUTPUT_NAME overrosa_client_native)
set_property(TARGET subvulpes-client-native PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The same executable with the automatic input and frame checks of the smoke test.
add_executable(subvulpes-client-native-smoke EXCLUDE_FROM_ALL src/standalone/client_native_main.c
    src/platform/x87_math_client.c src/standalone/client_smoke.c src/standalone/client_smoke_net.c third_party/glee/GLee.c $<TARGET_OBJECTS:client_native>)
target_include_directories(subvulpes-client-native-smoke PRIVATE src/include src/platform src/client src/client/native src/standalone third_party/glee src/common)
target_compile_options(subvulpes-client-native-smoke PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(subvulpes-client-native-smoke PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_SMOKE SR_OVERROSA_TABLES)
target_link_libraries(subvulpes-client-native-smoke PRIVATE opengl32 user32 gdi32 ws2_32 iphlpapi shell32 winhttp ${CL_SYSLIBS})
target_link_options(subvulpes-client-native-smoke PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG)
set_target_properties(subvulpes-client-native-smoke PROPERTIES OUTPUT_NAME overrosa_client_native_smoke)
set_property(TARGET subvulpes-client-native-smoke PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The debug executable: the editors and the model viewer are on, and it cannot join a server.
# The normal executable has no debug switch.
add_executable(subvulpes-client-native-debug EXCLUDE_FROM_ALL src/standalone/client_native_main.c
    src/platform/x87_math_client.c third_party/glee/GLee.c $<TARGET_OBJECTS:client_native>)
target_include_directories(subvulpes-client-native-debug PRIVATE src/include src/platform src/client src/client/native third_party/glee)
target_compile_options(subvulpes-client-native-debug PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(subvulpes-client-native-debug PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_DEBUG_BUILD SR_OVERROSA_TABLES)
target_link_libraries(subvulpes-client-native-debug PRIVATE opengl32 user32 gdi32 ws2_32 iphlpapi shell32 winhttp ${CL_SYSLIBS})
target_link_options(subvulpes-client-native-debug PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG)
set_target_properties(subvulpes-client-native-debug PROPERTIES OUTPUT_NAME overrosa_client_debug)
set_property(TARGET subvulpes-client-native-debug PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The packet reader that the client really runs, with the packets of the server code: the test holds the whole client. The
# DLL files of the game load at their first call, and the test never calls them, so it runs with no game file. The second
# program is the same with AddressSanitizer.
foreach(variant "" "_asan")
    if(variant STREQUAL "")
        set(reader_objects client_native)
        set(reader_runtime "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        set(reader_place)
    else()
        set(reader_objects client_native_asan)
        # Some installs of the build tools have the sanitizer only for the runtime in a DLL file.
        set(reader_runtime "MultiThreadedDLL")
        # The tables of the client take 860 MB. At a low address they cover the memory that the sanitizer needs.
        set(reader_place /BASE:0x80000000 /DYNAMICBASE:NO)
        add_library(client_native_asan OBJECT EXCLUDE_FROM_ALL ${CL_ADOPTED})
        target_include_directories(client_native_asan PRIVATE $<TARGET_PROPERTY:client_native,INCLUDE_DIRECTORIES>)
        target_compile_options(client_native_asan PRIVATE $<TARGET_PROPERTY:client_native,COMPILE_OPTIONS> /fsanitize=address)
        target_compile_definitions(client_native_asan PRIVATE $<TARGET_PROPERTY:client_native,COMPILE_DEFINITIONS>)
        foreach(renamed "src/net/server.c;addvoice=server_voice_slot" "src/game/game_setup.c;setupgame=server_setupgame"
                "src/game/options.c;loadsaveoptions=server_loadsaveoptions")
            list(GET renamed 0 renamed_file)
            list(GET renamed 1 renamed_function)
            set_property(SOURCE ${renamed_file} APPEND PROPERTY COMPILE_DEFINITIONS
                "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native_asan>:${renamed_function}>")
        endforeach()
        set_property(TARGET client_native_asan PROPERTY MSVC_RUNTIME_LIBRARY ${reader_runtime})
    endif()
    add_executable(test_client_reader${variant} EXCLUDE_FROM_ALL instrumentation/tests/test_client_reader.c
        src/platform/x87_math_client.c third_party/glee/GLee.c $<TARGET_OBJECTS:${reader_objects}>)
    target_include_directories(test_client_reader${variant} PRIVATE src/include src/platform src/client src/client/native
        third_party/glee ${SV_REWRITTEN_INCLUDES})
    target_compile_options(test_client_reader${variant} PRIVATE /arch:IA32 /W3 /utf-8 $<$<STREQUAL:${variant},_asan>:/fsanitize=address>)
    target_compile_definitions(test_client_reader${variant} PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_OVERROSA_TABLES)
    target_link_libraries(test_client_reader${variant} PRIVATE opengl32 user32 gdi32 ws2_32 iphlpapi shell32 winhttp delayimp ${CL_SYSLIBS})
    target_link_options(test_client_reader${variant} PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG
        /DELAYLOAD:SDL2.dll /DELAYLOAD:OpenAL32.dll /DELAYLOAD:libspeex.dll /DELAYLOAD:libspeexdsp.dll
        ${reader_place})
    set_property(TARGET test_client_reader${variant} PROPERTY MSVC_RUNTIME_LIBRARY ${reader_runtime})
endforeach()

# The native client with a guard after each datum (SR_STORAGE_GUARDS). A write past the end of a datum
# prints its name and where the main thread is. The smoke variant drives the same scenarios.
# The guard data comes from build/guards. Make it first with: python -I instrumentation/client/gen_guards.py
# (tools/native_test.sh --guard does it).
set(CL_GUARD_DIR ${CMAKE_SOURCE_DIR}/build/guards)
if(EXISTS ${CL_GUARD_DIR}/guard_data.c)
set(CL_GUARD_SOURCES ${CL_ADOPTED})
list(FILTER CL_GUARD_SOURCES EXCLUDE REGEX "/src/client/data/")
list(APPEND CL_GUARD_SOURCES ${CMAKE_SOURCE_DIR}/src/client/data/unplaced.c ${CL_GUARD_DIR}/guard_data.c)
add_library(client_native_guard OBJECT EXCLUDE_FROM_ALL ${CL_GUARD_SOURCES})
target_include_directories(client_native_guard PRIVATE src/include src/platform src/client src/client/native third_party/glee ${CL_GUARD_DIR} ${SV_REWRITTEN_INCLUDES})
target_compile_options(client_native_guard PRIVATE /arch:IA32 /W3 /utf-8)
target_compile_definitions(client_native_guard PRIVATE _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_STORAGE_GUARDS SR_OVERROSA_TABLES)
set_property(SOURCE src/net/server.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native_guard>:addvoice=server_voice_slot>")
set_property(SOURCE src/game/game_setup.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native_guard>:setupgame=server_setupgame>")
set_property(SOURCE src/game/options.c APPEND PROPERTY COMPILE_DEFINITIONS
    "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,client_native_guard>:loadsaveoptions=server_loadsaveoptions>")
set_property(TARGET client_native_guard PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
foreach(variant "" "-smoke")
    set(sources src/standalone/client_native_main.c
        src/platform/x87_math_client.c third_party/glee/GLee.c $<TARGET_OBJECTS:client_native_guard>)
    set(definitions _CRT_SECURE_NO_WARNINGS SR_CLIENT_NATIVE SR_STORAGE_GUARDS SR_OVERROSA_TABLES)
    if(variant STREQUAL "-smoke")
        list(APPEND sources src/standalone/client_smoke.c src/standalone/client_smoke_net.c)
        list(APPEND definitions SR_SMOKE)
    endif()
    set(target subvulpes-client-native-guard${variant})
    add_executable(${target} EXCLUDE_FROM_ALL ${sources})
    target_include_directories(${target} PRIVATE src/include src/platform src/client src/client/native src/standalone third_party/glee ${CL_GUARD_DIR})
    target_compile_options(${target} PRIVATE /arch:IA32 /W3 /utf-8)
    target_compile_definitions(${target} PRIVATE ${definitions})
    target_link_libraries(${target} PRIVATE opengl32 user32 gdi32 ws2_32 iphlpapi shell32 winhttp ${CL_SYSLIBS})
    target_link_options(${target} PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME overrosa_client_native_guard${variant})
    set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endforeach()
endif()
set_source_files_properties(third_party/glee/GLee.c PROPERTIES COMPILE_OPTIONS "/W0")

# Lua 5.5 with the changes of OverRosa (third_party/lua/README.md), for the scripts of the mods (src/script).
file(GLOB SCRIPT_LUA_SOURCES CONFIGURE_DEPENDS third_party/lua/src/*.c)
add_library(script_lua OBJECT EXCLUDE_FROM_ALL ${SCRIPT_LUA_SOURCES})
target_compile_options(script_lua PRIVATE /arch:IA32 /W3 /WX /utf-8)
target_compile_definitions(script_lua PRIVATE _CRT_SECURE_NO_WARNINGS)
set_property(TARGET script_lua PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The readers of mod.ini, and of the records of the mods (mod_keys.h). Each program that reads a mod takes one of these lists.
set(MOD_MANIFEST_SOURCES src/common/mod_manifest.c src/common/mod_keys.c src/common/mod_names.c src/common/mod_message.c src/common/name_rules.c)
set(MOD_RECORD_SOURCES src/common/mod_keys.c src/common/mod_names.c src/common/mod_message.c src/common/mod_lines.c src/common/mod_records.c src/common/mod_parts.c src/common/mod_mounts.c src/common/mod_containers.c src/common/mod_condition.c
    src/common/mod_package.c src/common/mod_options.c src/common/mod_resolve.c src/common/mod_build.c src/common/game_records.c
    src/common/mod_types.c src/common/entity_look.c src/common/mod_states.c src/common/item_records.c src/common/bullet_records.c src/common/vehicle_records.c src/common/prop_records.c src/common/status_records.c src/common/shop_records.c src/common/team_records.c src/common/mission_records.c src/common/map_place.c src/common/map_records.c
    src/common/body_records.c src/common/effect_records.c src/common/sound_records.c src/common/ui_records.c src/common/combat_records.c src/common/sky_records.c src/common/key_codes.c src/common/input_records.c src/common/mod_inputs.c src/common/action_records.c src/common/item_catalog.c src/common/bullet_catalog.c src/common/vehicle_catalog.c src/common/prop_catalog.c src/common/status_catalog.c src/common/shop_catalog.c
    src/common/body_catalog.c src/common/effect_catalog.c src/common/sound_catalog.c)

# The normal executable has its own storage and no verification sources or include paths.
# The host module of OverRosa is part of it: it answers the rings and serves the mods (docs/server-host.md).
set(SV_HOST_SOURCES src/server/overrosa_server.c src/host/host_net.c src/host/host.c src/host/host_head.c
    src/host/host_request.c src/host/host_catalog.c src/host/host_offer.c src/host/host_bodies.c src/host/host_refs.c src/host/host_records.c src/common/wire.c src/common/utf8.c src/common/offer.c
    src/common/json_read.c src/common/sha256.c src/common/asset_registry.c src/common/asset_slots.c src/common/name_rules.c ${MOD_MANIFEST_SOURCES}
    src/common/media_check.c ${MOD_RECORD_SOURCES} src/common/map_check.c src/common/building_chunks.c src/common/city_chunks.c src/common/block_chunks.c src/common/chunk_file.c)
add_executable(subvulpes-server src/standalone/main.c ${SV_STORAGE_SOURCES} src/platform/x87_math.c ${SV_REWRITTEN_SOURCES}
    src/server/accounts.c src/server/events.c src/server/players.c src/server/main_loop.c ${SV_HOST_SOURCES})
target_include_directories(subvulpes-server PRIVATE src/include src/standalone src/platform src/host src/common src/server ${SV_REWRITTEN_INCLUDES})
target_compile_options(subvulpes-server PRIVATE /W4 /WX /utf-8 /arch:IA32)
target_compile_definitions(subvulpes-server PRIVATE _CRT_SECURE_NO_WARNINGS SR_STANDALONE SR_OS_DIRECT SR_OVERROSA_HOST SR_OVERROSA_TABLES)
target_link_libraries(subvulpes-server PRIVATE ws2_32 bcrypt)
target_link_options(subvulpes-server PRIVATE /LARGEADDRESSAWARE /MAP /DEBUG)
set_target_properties(subvulpes-server PROPERTIES OUTPUT_NAME opensubrosa_server)
set_property(TARGET subvulpes-server PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The verification tools (image of the original, harness, recorder, hook libraries).
# They are outside the normal build: no target above depends on them.
if(SV_BUILD_INSTRUMENTATION)
    include(instrumentation/targets.cmake)
endif()
