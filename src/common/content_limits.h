/* The limits of the content of OverRosa: table sizes, registry ranges and budgets. One file, so the
 * owner can change a limit in one line (docs/modular.md, rule 10). The host, the pack tool, the client,
 * the server and the benchmark tool read these names. The name is not limits.h, because that name
 * would hide the standard header <limits.h> in a folder of the include path.
 *
 * The capacities of the original game stay in src/include/sr_limits.h. The tools of the reverse
 * engineering check that file against the original image, so it never changes. */
#ifndef CONTENT_LIMITS_H
#define CONTENT_LIMITS_H

/* Item types. The native client and the native server hold this many item types. Each type
 * holds one fits_in entry for each type, so the table grows with the square of this number
 * (docs/modular-audit.md, "Where the item number travels"). */
#define CONTENT_ITEM_TYPES 1024
/* The base game sets up the item types below this number. */
#define CONTENT_ITEM_TYPES_BASE 27
/* The shop rows and the HUD hold an item type in 8 bits, so the new item types of the records (S3) end at 256. */
#define CONTENT_ITEM_TYPES_WIRE 256
/* The last number is no type of a mod: the hidden item that holds what is in a chest (item_containers.h). */
#define CONTENT_ITEM_TYPE_STORAGE (CONTENT_ITEM_TYPES_WIRE - 1)
#define CONTENT_NEW_ITEM_TYPES (CONTENT_ITEM_TYPE_STORAGE - CONTENT_ITEM_TYPES_BASE)

/* The bullet types. The base game has the numbers below CONTENT_BULLET_TYPES_BASE, and the bullets of the mods follow. */
#define CONTENT_BULLET_TYPES_BASE 4
#define CONTENT_NEW_BULLET_TYPES 252

/* The number of the wide format of the state and voice packets of the game: one byte after the type byte, only between two
 * peers of the wide protocol. A change of a width of the wide format changes this number. The value is far from 0 and 1, so a
 * packet of the original game does not look like one. */
#define CONTENT_WIRE_WIDE_FORMAT 0xe2

/* The widths of the item type in the packets. The narrow widths are the ones of the original game: a vanilla
 * client and a vanilla server use only these. The wide width is for two OverRosa peers that agree on the protocol
 * version WIRE_API_WIDE_ITEMS (docs/protocol.md). A table above the wide width needs a wider field. */
#define CONTENT_WIRE_SHOP_TYPE_BITS 8  /* the rows of a shop (type 5 packet, menu 10) */
#define CONTENT_WIRE_ITEM_TYPE_BITS 9  /* event 5: bits 11 to 19 of the item key */
#define CONTENT_WIRE_ID_BITS 8         /* the human and the item of a voice slot */
#define CONTENT_WIRE_WIDE_ID_BITS 10   /* the human of a voice slot, between two wide peers (the item has the width of an index) */
#define CONTENT_WIRE_WIDE_TYPE_BITS 16 /* the item type in a shop row and in event 5, between two wide peers */
/* Event 7: the player (8), the two flags, then the team + 1. The narrow field has room for the teams of the original game only. */
#define CONTENT_WIRE_PLAYER_BITS 16
#define CONTENT_WIRE_WIDE_PLAYER_BITS 20

/* The offer and the session. The offer is the text that the host sends to a client (docs/protocol.md). A file that
 * the host or the client finds over a limit is left out or refused. A limit that a hostile server could use to make the
 * client allocate is checked before the allocation. */
#define CONTENT_OFFER_MAX_BYTES (16 * 1024 * 1024) /* the text of the offer */
#define CONTENT_RECORDS_MAX_BYTES (4 * 1024 * 1024) /* the file with the records of all the mods (mod_records.h) */
#define CONTENT_MAX_MODS 16                        /* mods in one offer and in one session (at most 32: a choice is 32 bits) */
#define CONTENT_MOD_FILES 65536                    /* files in one mod */
#define CONTENT_SESSION_FILES 65536                /* files in one mod of a session */
#define CONTENT_FOLDER_ENTRIES 65536                /* entries in one folder of a mod (the host lists it in memory) */
#define CONTENT_FILE_BYTES (16u * 1024u * 1024u)   /* one file */
#define CONTENT_MOD_BYTES (256u * 1024u * 1024u)   /* the files of one mod */
#define CONTENT_TOTAL_BYTES (1024ull * 1024ull * 1024ull) /* the files of one offer */
/* The choice of mods is one bit for each mod in 32 bits (offer_memory.c). */
typedef char content_max_mods_check[CONTENT_MAX_MODS >= 1 && CONTENT_MAX_MODS <= 32 ? 1 : -1];

/* The download. A client asks for many small files in one request (POST /overrosa/v1/assets, docs/protocol.md): a batch holds
 * at most this many files and bytes, and a client downloads with this many connections at the same time. The text of the
 * request holds 65 bytes for each file, so the count must fit in the request limit of the host (16 KB). */
#define CONTENT_BATCH_FILES 240
#define CONTENT_BATCH_BYTES (8 * 1024 * 1024)
#define CONTENT_DOWNLOAD_THREADS 6
/* A file up to this size goes in a batch. A bigger file has its own request, so a thread can show its progress. */
#define CONTENT_BATCH_SMALL_BYTES (256 * 1024)
typedef char content_batch_files_check[CONTENT_BATCH_FILES * 65 <= 16 * 1024 ? 1 : -1];

/* The client draws the shadows of the buildings as volumes. A scene with very many buildings needs more vertices than the
 * original list of 262144 held, and the extra vertices went over the variables that follow the list (a crash in the
 * draw of the selected item). When the list is full, the frame drops the rest of the shadow faces. */
#define CONTENT_SHADOW_VERTICES 1048576

/* The windows of the vehicles that one frame draws. A vehicle has up to 64 windows, so the list can be full: the frame
 * draws no more windows then. */
#define CONTENT_WINDOW_QUADS 16384

/* The registries of S1: the free ranges of the tables of the game (docs/modular-audit.md). */
#define CONTENT_REGISTRY_MAX 16384
#define CONTENT_SOUND_FIRST 47
#define CONTENT_SOUND_TABLE 8192
#define CONTENT_TEXTURE_FIRST 1024
#define CONTENT_TEXTURE_REGISTRY_END 16384
#define CONTENT_MODEL_FIRST 485
#define CONTENT_MODEL_REGISTRY_END 8192

/* Items and objects (vehicles). The original game holds 1024 of each. The native build holds CONTENT_ITEMS and
 * CONTENT_OBJECTS. The index of an item or an object is a 10 bit field in the packets, and 12 bits between two wide
 * peers. The value with all bits set means "none" there, so the last usable index is 4094. A server uses an index
 * of CONTENT_ITEMS_BASE or CONTENT_OBJECTS_BASE or more only when every connected peer talks the wide protocol
 * (WIRE_API_WIDE_ITEMS): the original client holds 1024 of each (docs/world-limits.md). */
#define CONTENT_ITEMS 4095
#define CONTENT_ITEMS_BASE 1024
#define CONTENT_OBJECTS 2048
#define CONTENT_OBJECTS_BASE 1024
#define CONTENT_WIRE_INDEX_BITS 10      /* an item or an object in the packets of the original game */
#define CONTENT_WIRE_WIDE_INDEX_BITS 12 /* the same fields, between two wide peers */
#define CONTENT_WIRE_VEHICLE_BITS 8     /* the vehicle of a human in the packets of the original game (not 10 like an index) */

/* Object types. The original game holds 128 and defines 14. A record is 0x828c bytes, so the table of the native build
 * costs about 17 MB for 512 types. The type of a new object has 8 bits in event 3, and CONTENT_WIRE_WIDE_INDEX_BITS between
 * two wide peers. A peer of the original game gets a type of CONTENT_OBJECT_TYPES_BASE or more as type 0. */
#define CONTENT_OBJECT_TYPES 512
#define CONTENT_OBJECT_TYPES_BASE 128
/* The types of the vehicles of the mods are CONTENT_OBJECT_TYPES_BASE plus the place in the catalog. The types of the props come after them. */

/* Humans. The original game holds 512 humans, draws 256 and sends 128 (docs/world-limits.md). The native build holds
 * CONTENT_HUMANS. A human index is a 10 bit field in the packets and the value 1023 means "none" there, so the last
 * usable index is 1022. A server uses an index of CONTENT_HUMANS_BASE or more only when every connected peer talks
 * the wide protocol (WIRE_API_WIDE_ITEMS): the original client holds CONTENT_HUMANS_BASE humans. */
#define CONTENT_HUMANS 1023
#define CONTENT_HUMANS_BASE 512
/* The original game draws the first CONTENT_HUMAN_MODELS_BASE humans (one model each) and has a texture for the first
 * CONTENT_HUMAN_TEXTURES_BASE. A human above them gets a slot of the table above the registries. */
#define CONTENT_HUMAN_MODELS_BASE 256
#define CONTENT_HUMAN_TEXTURES_BASE 512
#define CONTENT_HUMAN_MODELS_EXTRA (CONTENT_HUMANS - CONTENT_HUMAN_MODELS_BASE)
#define CONTENT_HUMAN_TEXTURES_EXTRA (CONTENT_HUMANS - CONTENT_HUMAN_TEXTURES_BASE)
/* The tables hold the registry range and then the slots of the extra humans. */
/* The models of the vehicle types that the mods add. Each type makes its mesh from its particles, so the models are not in the
 * registry: they have the last slots of the table. */
#define CONTENT_NEW_VEHICLE_TYPES 64
#define CONTENT_NEW_PROP_TYPES 128
#define CONTENT_PROP_TYPES_BASE (CONTENT_OBJECT_TYPES_BASE + CONTENT_NEW_VEHICLE_TYPES)
#define CONTENT_GAME_VEHICLES 11 /* the vehicles of the game that a patch can change: the object types 0 to 10 */
#define CONTENT_MODEL_VEHICLE_FIRST (CONTENT_MODEL_REGISTRY_END + CONTENT_HUMAN_MODELS_EXTRA)
#define CONTENT_MODEL_PROP_FIRST (CONTENT_MODEL_VEHICLE_FIRST + CONTENT_NEW_VEHICLE_TYPES)
/* The skinned body of the humans (S5c). A body has up to CONTENT_SKIN_PARTS parts, each with a model and a texture. Each of the first
 * CONTENT_SKIN_HUMANS humans has its own copy of the models, because the vertices of a human differ from frame to frame. The slots follow the
 * models of the vehicle types. The textures are shared and follow the textures of the extra humans. */
#define CONTENT_SKIN_PARTS 32
/* The groups of parts of a body, and the variants of a group (body_records.h). Each variant is one part or more, so the parts are the real limit. */
#define CONTENT_BODY_GROUPS 16
#define CONTENT_BODY_VARIANTS 16
#define CONTENT_SKIN_HUMANS 16
/* The bodies of one kind that a client loads (the same as BODY_PER_KIND), and the sets of pictures of one body: set 0 is the set of the model.
 * There is a texture for each body, part and set. */
#define CONTENT_SKIN_BODIES 8
#define CONTENT_SKIN_SETS 8
#define CONTENT_MODEL_TABLE (CONTENT_MODEL_PROP_FIRST + CONTENT_NEW_PROP_TYPES)
#define CONTENT_MODEL_SKIN_FIRST CONTENT_MODEL_TABLE
/* A second set of models for each human, after the first sets: the whole body that casts the shadow while the visible body has holes
 * (the head in first person, or the skin under cloth). See skin_body.c. */
#define CONTENT_MODEL_TABLE_SKIN (CONTENT_MODEL_SKIN_FIRST + CONTENT_SKIN_PARTS * (2 * CONTENT_SKIN_HUMANS))
#define CONTENT_TEXTURE_END (CONTENT_TEXTURE_REGISTRY_END + CONTENT_HUMAN_TEXTURES_EXTRA)
#define CONTENT_MODEL_HUMAN_FIRST CONTENT_MODEL_REGISTRY_END
#define CONTENT_TEXTURE_HUMAN_FIRST CONTENT_TEXTURE_REGISTRY_END
#define CONTENT_TEXTURE_SKIN_FIRST CONTENT_TEXTURE_END
#define CONTENT_TEXTURE_TABLE_SKIN (CONTENT_TEXTURE_SKIN_FIRST + CONTENT_SKIN_BODIES * CONTENT_SKIN_PARTS * CONTENT_SKIN_SETS)

/* The chunks after the body of a map file (block_chunks.h, building_chunks.h, city_chunks.h). A city can give a role to each building that it can
 * hold. The bytes hold the full lists with their longest names, and leave room for the chunks of a later version. */
#define CONTENT_CITY_BUILDINGS 1024
#define CONTENT_CITY_ROLES CONTENT_CITY_BUILDINGS
#define CONTENT_CITY_PLACES 1024
#define CONTENT_CITY_SPAWNS 1024
#define CONTENT_CITY_TRAILER_BYTES (512 * 1024)
#define CONTENT_BLOCK_PARTS 64
#define CONTENT_BLOCK_TRAILER_BYTES (64 * 1024)
#define CONTENT_MAP_ANCHORS 64
#define CONTENT_MAP_META 32

/* Models: the arrays of the model in work hold this many vertices and triangles. setupmodel keeps the render vertices of a model
 * above 8192 triangles in an array of its own. */
#define CONTENT_MODEL_MAX_VERTS 8192
#define CONTENT_MODEL_MAX_TRIS 8192

/* The game packets of S2: the budget of one client in one window. */
#define CONTENT_BUDGET_MS 1000
#define CONTENT_SOUNDS_PER_SECOND 20
#define CONTENT_WIDGETS_PER_SECOND 8
/* Slice S2b: effects have the budget of sounds. The other scene packets (look, camera, tint, sky, marker) share one budget. */
#define CONTENT_EFFECTS_PER_SECOND 20
#define CONTENT_SCENE_PER_SECOND 60
/* Each budget is a token bucket: the rate is the average, the burst is what a server can send at once. A client that joins gets all its states
 * in a burst, so the scene packets have a burst of 256. The rate is one packet for each frame at 60 frames a second (owner, 2026-12-19: raise the
 * limits, so a game can change many things). A client holds this many states that the host sends again until the ack. */
#define CONTENT_SCENE_BURST 256
#define CONTENT_STATES_PER_CLIENT 512
/* Tags have a budget of their own (a server can label many entities), and so do the text messages. */
#define CONTENT_TAGS_PER_SECOND 240
#define CONTENT_TEXT_PER_SECOND 20

#endif
