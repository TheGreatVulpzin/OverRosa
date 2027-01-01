/* The UDP packets of OverRosa: the ring (server to client) and the answer (client to server) of the
 * handshake, and the game packets of slice S2 (server to client): a sound at a place, a sound to the
 * player and a screen widget. The host and the client use the same code. See docs/protocol.md. The
 * fields are little endian. The code reads only from a buffer with a known length. */
#ifndef SR_WIRE_H
#define SR_WIRE_H

#include <stddef.h>
#include <stdint.h>

#include "content_limits.h"

/* The type byte after the prefix. The numbers have ranges by role, with room to grow:
 *   0x00 to 0x3F  the packets of the original game (the join is 2)
 *   0x40 to 0x4F  control: the handshake and the ack of a state
 *   0x50 to 0x6F  events: they happen once, and a lost one is not made up (sounds, widgets, effects, camera, text)
 *   0x70 to 0xEF  states: they stay until they change, so the host sends them again until the client confirms them
 *   0xF0 to 0xFF  reserved for a change of the whole format
 * A new packet takes the next free number of its range. */
#define WIRE_TYPE_JOIN 2
#define WIRE_TYPE_RING 0x40
#define WIRE_TYPE_ANSWER 0x41
#define WIRE_TYPE_STATE_ACK 0x42
#define WIRE_TYPE_EVENT_FIRST 0x50
#define WIRE_TYPE_EVENT_LAST 0x6f
#define WIRE_TYPE_STATE_FIRST 0x70
#define WIRE_TYPE_STATE_LAST 0xef
#define WIRE_TYPE_IS_EVENT(type) ((type) >= WIRE_TYPE_EVENT_FIRST && (type) <= WIRE_TYPE_EVENT_LAST)
#define WIRE_TYPE_IS_STATE(type) ((type) >= WIRE_TYPE_STATE_FIRST && (type) <= WIRE_TYPE_STATE_LAST)
/* A packet that only a server sends to a client: an event or a state. */
#define WIRE_TYPE_IS_SCENE(type) (WIRE_TYPE_IS_EVENT(type) || WIRE_TYPE_IS_STATE(type))
#define WIRE_RING_SIZE 21
#define WIRE_ANSWER_SIZE 22
#define WIRE_JOIN_SIZE 46
/* The version of the protocol. A peer talks the lower of its own version and the version of the other peer.
 * Version 1: the first one. Version 2: the state and voice packets of the game have wide fields (content_limits.h) and the
 * number of their format (CONTENT_WIRE_WIDE_FORMAT). */
#define WIRE_API 3
#define WIRE_API_WIDE_ITEMS 2
/* Version 3: every packet may carry an item list after its core, and the answer may carry the item "features". */
#define WIRE_API_ITEM_LIST 3
#define WIRE_SESSION_SIZE 8

/* Ring flags and answer flags. */
#define WIRE_RING_HAS_MODS 1
#define WIRE_ANSWER_CAN_LOAD_MAPS 1
/* The client reads the game packets of slice S2. The host sends them only to such a client. */
#define WIRE_ANSWER_GAME_PACKETS 2

/* The game packets of slice S2. Each one has an exact size. */
/* One sound packet. The optional item WIRE_SOUND_ITEM_PLACE puts the sound in the world. 0x51 stays free. */
#define WIRE_TYPE_SOUND 0x50
#define WIRE_TYPE_WIDGET 0x52
#define WIRE_SOUND_SIZE 15
#define WIRE_SOUND_ITEM_PLACE 1 /* 3 floats: x, y, z */
#define WIRE_WIDGET_SIZE 11
#define WIRE_WIDGET_ITEM_END 1 /* u16: the value that a bar reaches at the end of its time. No item: the bar stands still */
/* The scene packets of slice S2b. */
#define WIRE_TYPE_EFFECT 0x53
#define WIRE_TYPE_CAMERA 0x54
#define WIRE_TYPE_TEXT 0x55
/* The states. */
#define WIRE_TYPE_APPEARANCE 0x70
#define WIRE_TYPE_WORLD 0x71
#define WIRE_TYPE_MARKER 0x72
#define WIRE_TYPE_TAG 0x73
#define WIRE_TYPE_TAG_SHOW 0x74
#define WIRE_TYPE_STATUS 0x75
/* 0x76 is for the state of a script. */
#define WIRE_TYPE_SHOP 0x77
#define WIRE_TYPE_TEAM 0x78
#define WIRE_TYPE_MISSION 0x79
#define WIRE_TYPE_ENTITY_STATE 0x7A
#define WIRE_EFFECT_SIZE 22
#define WIRE_EFFECT_ITEM_DIRECTION 1 /* 3 floats */
#define WIRE_EFFECT_ITEM_COUNT 2     /* 1 byte: how many particles, pictures or pieces */
#define WIRE_EFFECT_ITEM_SCALE 3     /* 1 float */
#define WIRE_EFFECT_ITEM_TEXTURE 4   /* u16: a number of the texture registry */
#define WIRE_CAMERA_SIZE 39
#define WIRE_WORLD_SIZE 8
#define WIRE_WORLD_ITEM_VALUE 1
#define WIRE_MARKER_SIZE 24
#define WIRE_TAG_SIZE 38
#define WIRE_TEXT_SIZE 17
#define WIRE_TAG_SHOW_SIZE 10
#define WIRE_STATUS_SIZE 12
#define WIRE_SHOP_SIZE 8
#define WIRE_SHOP_ITEM_ROWS 1 /* WIRE_SHOP_ROW_SIZE bytes for each row */
#define WIRE_SHOP_ROW_SIZE 8
#define WIRE_TEAM_SIZE 8
#define WIRE_TEAM_ITEM_BASE 1  /* 2 floats: x, z */
#define WIRE_TEAM_ITEM_PRICE 2 /* u32 */
#define WIRE_ENTITY_STATE_SIZE 13
#define WIRE_MISSION_SIZE 8
#define WIRE_MISSION_ITEM_DETAILS 1     /* WIRE_MISSION_DETAILS_SIZE bytes: role, flags, partner, item, reward, money, end */
#define WIRE_MISSION_ITEM_OBJECTIVES 2  /* WIRE_MISSION_OBJECTIVE_SIZE bytes for each objective: flags, progress, goal */
#define WIRE_MISSION_ITEM_DESTINATION 3 /* a text */
#define WIRE_MISSION_ITEM_DESCRIPTION 4 /* a text of a script, in place of the description in the records */
#define WIRE_MISSION_DETAILS_SIZE 18
#define WIRE_MISSION_OBJECTIVE_SIZE 9
/* The core of 0x70 (appearance): the header, the entity, the index, the body and the skin. The parts and the scale are items. */
#define WIRE_APPEARANCE_SIZE 10
/* The largest OverRosa packet. A packet is its core and then its items, so a later version adds fields with no new size rule. */
#define WIRE_PACKET_MAX 512
#define WIRE_GAME_PACKET_MAX WIRE_PACKET_MAX

/* The item list. After the fixed core, a packet may carry items: an id (1 byte), a length (1 byte) and the value. An id from 1 to 127
 * is optional: a reader that does not know it skips it. An id from 128 to 255 is critical: a reader that does not know it refuses the
 * whole packet. The ids 112 to 127 are reserved as grease: a writer may send one now and then, so every reader is tested against an
 * unknown item. The id 0 is never used. Each id comes at most once in a packet. A known id with a wrong length makes the packet bad.
 * The ids 1 to 15 belong to the type of the packet. The ids from 16 up mean the same in every packet. */
#define WIRE_ITEM_SEQUENCE 16 /* u16: the number of this state of the entity, for the ack of a state packet */
#define WIRE_ITEM_TOKEN 17 /* 4 bytes: the token of the session, so a packet from outside the session is refused */
#define WIRE_ITEM_FEATURES 18 /* u32: the features of a peer (ring and answer) */
#define WIRE_ITEM_POINT 19 /* 4 bytes: the point of the game when the packet was made (WireGamePoint) */
#define WIRE_ITEM_TEXT 20 /* 1 byte or more of UTF-8 with no end mark: the text of a widget, a marker, a tag or a message. No item: no text */
#define WIRE_ITEM_GREASE_FIRST 112
#define WIRE_ITEM_GREASE_LAST 127
#define WIRE_ITEM_CRITICAL_FIRST 128
#define WIRE_TOKEN_SIZE 4
/* The features of a peer. */
#define WIRE_FEATURE_APPEARANCE 1 /* the client reads the appearance packet 0x70 */
#define WIRE_FEATURE_STATE_ACK 2 /* the client sends the ack of a state (0x42), and the host sends the state packets again until it comes */
/* The limits of the fields. A value outside them makes the whole packet bad. */
#define WIRE_PLACE_MAX 100000.0f
#define WIRE_GAIN_MAX 1.0f
#define WIRE_PITCH_MAX 2.0f
#define WIRE_WIDGET_SLOTS 4
#define WIRE_WIDGET_TENTHS_MAX 600
#define WIRE_WIDGET_BAR_MAX 1000
/* The size of the texts in a struct, with the end mark, in bytes. A text is UTF-8 (utf8.h), so a letter with an accent takes two bytes. The packet
 * has the text in the item WIRE_ITEM_TEXT, with no end mark. */
#define WIRE_WIDGET_TEXT_SIZE 96
/* The budget of one client in one second. The host makes no packet above it, and the client ignores a packet above
 * it, so a server cannot flood the sound sources or the screen. These are start values. */
#define WIRE_BUDGET_MS ((unsigned)CONTENT_BUDGET_MS)
#define WIRE_SOUNDS_PER_SECOND CONTENT_SOUNDS_PER_SECOND
#define WIRE_WIDGETS_PER_SECOND CONTENT_WIDGETS_PER_SECOND
#define WIRE_EFFECTS_PER_SECOND CONTENT_EFFECTS_PER_SECOND
#define WIRE_TAGS_PER_SECOND CONTENT_TAGS_PER_SECOND
#define WIRE_TEXTS_PER_SECOND CONTENT_TEXT_PER_SECOND
#define WIRE_SCENE_PER_SECOND CONTENT_SCENE_PER_SECOND
#define WIRE_SCENE_BURST CONTENT_SCENE_BURST

/* The limits of the scene packets. */
#define WIRE_EFFECT_COUNT_MAX 32
#define WIRE_EFFECT_SCALE_MIN 0.1f
#define WIRE_EFFECT_SCALE_MAX 10.0f
#define WIRE_LOOK_INDEX_MAX 4096
/* The limits of an appearance (S5d): the bodies of the catalog of one kind (from 1), the sets of materials of a body (from 0), the bits of the
 * mask of the parts, and the scale in 1/64 (0 keeps the scale of the record, else 32 to 128 means 0.5 to 2). */
#define WIRE_APPEARANCE_BODIES CONTENT_SKIN_BODIES
#define WIRE_APPEARANCE_BODY_GAME 255
#define WIRE_APPEARANCE_SKINS CONTENT_SKIN_SETS
#define WIRE_APPEARANCE_SCALE_MIN 32
#define WIRE_APPEARANCE_SCALE_MAX 128
#define WIRE_CAMERA_TENTHS_MAX 600
/* A part of the world and a marker stay up to one hour (a part of the world: 0 means until a clear or a new one). */
#define WIRE_SCENE_TENTHS_MAX 36000
#define WIRE_TINT_ALPHA_MAX 200
#define WIRE_FOG_MIN 16.0f
#define WIRE_FOG_MAX 4000.0f
#define WIRE_HOURS_PER_DAY 24.0f
#define WIRE_MARKER_SLOTS 8
#define WIRE_MARKER_TEXT_SIZE 32
/* The statuses that one player has at the same time. */
#define WIRE_STATUS_SLOTS 256
#define WIRE_STATUS_SECONDS_MAX 31536000u /* 365 days */
/* The rows of a shop go out in parts of a fixed range. */
#define WIRE_SHOP_PART_ROWS 16
#define WIRE_SHOP_PARTS 256
#define WIRE_SHOP_NO_STOCK 0xffff
/* The numbers of the teams (team_records.h). */
#define WIRE_TEAMS 256
/* A tag slot for each entity of the tables (WIRE_LOOK_INDEX_MAX), so a server can label every human, item and object. */
#define WIRE_TAG_SLOTS 4096
#define WIRE_TAG_TEXT_SIZE 64
#define WIRE_TEXT_TEXT_SIZE 192
#define WIRE_TEXT_TENTHS_MAX 600
/* The style of a text. The size is a number of sixteenths of the normal size: 16 is the normal size. */
#define WIRE_STYLE_SIZE_MIN 4
#define WIRE_STYLE_SIZE_MAX 64
#define WIRE_STYLE_FONTS 2
#define WIRE_TAG_FAR_DEFAULT 48.0f
#define WIRE_TAG_FADE_MAX 50
#define WIRE_TAG_CONE_MAX 180

typedef struct WireRing {
    uint8_t wire_api;
    uint8_t flags;
    uint32_t number;
    uint8_t session[WIRE_SESSION_SIZE];
    uint16_t http_port;
    /* The item "features". It is 0 when the packet has none. */
    uint32_t features;
} WireRing;

typedef struct WireAnswer {
    uint8_t wire_api;
    uint8_t client[3];
    uint8_t flags;
    uint32_t number;
    uint8_t session[WIRE_SESSION_SIZE];
    /* The item "features". It is 0 when the packet has none. */
    uint32_t features;
} WireAnswer;

/* A sound of the sound registry. "at_place" 1: the sound plays at "place" in the world (the item WIRE_SOUND_ITEM_PLACE).
 * "at_place" 0: the sound plays at the listener, the item is absent, and "place" is 0. */
typedef struct WireSound {
    uint16_t sound;
    uint8_t at_place;
    float place[3];
    float gain;
    float pitch;
} WireSound;

typedef enum WireWidgetKind {
    /* Remove the widget of the slot. The value, the time and the text are 0. */
    WIRE_WIDGET_CLEAR,
    /* A line of text. */
    WIRE_WIDGET_MESSAGE,
    /* A bar: the value is from 0 to WIRE_WIDGET_BAR_MAX, the text is its label. */
    WIRE_WIDGET_BAR,
    /* A picture: the value is a number of the texture registry, the text is its label. */
    WIRE_WIDGET_ICON,
    WIRE_WIDGET_KIND_COUNT
} WireWidgetKind;

/* A widget in one of WIRE_WIDGET_SLOTS slots. It stays for "tenths" tenths of a second (1 up to
 * WIRE_WIDGET_TENTHS_MAX), or until another widget takes its slot. */
typedef struct WireWidget {
    uint8_t kind;
    uint8_t slot;
    uint16_t tenths;
    uint16_t value;
    uint8_t moves; /* 1: a bar goes from "value" to "end" in its time (the item WIRE_WIDGET_ITEM_END) */
    uint16_t end;
    char text[WIRE_WIDGET_TEXT_SIZE];
} WireWidget;

/* An effect of the records that both sides have. "effect" is a number of effect_catalog_to_wire: an effect of the game, or one of a mod. With
 * "entity" (a WireLookEntity) the effect belongs to a human, an item or an object, and it moves with it when its record says so. Entity 0 and
 * index 0 are a place alone. "place" is always there, so the effect shows also when the client does not have the entity.
 * The rest is optional. "dir" has each part from -1 to 1, and all 0 is no direction. "count" 0 and "scale" 0 keep the values of the effect. "texture"
 * changes the picture of the particles of the game (smoke, sparks, blood, dust), and 0 keeps it. */
typedef struct WireEffect {
    uint16_t effect;
    uint8_t entity;
    uint16_t index;
    float place[3];
    float dir[3];
    uint8_t count;
    float scale;
    uint16_t texture;
} WireEffect;

typedef enum WireLookEntity {
    WIRE_LOOK_HUMAN = 1,
    WIRE_LOOK_ITEM,
    WIRE_LOOK_OBJECT,
    WIRE_LOOK_ENTITY_COUNT
} WireLookEntity;

typedef enum WireCameraKind {
    /* Take every camera effect away. */
    WIRE_CAMERA_CLEAR,
    /* Shake: "strength" is from 0 (excluded) to 1. */
    WIRE_CAMERA_SHAKE,
    /* A fade of the screen to "color": "strength" is the most alpha, from 0 (excluded) to 1. */
    WIRE_CAMERA_FADE,
    /* Look from "pos" at "target" until the time is over or the player presses the menu key. */
    WIRE_CAMERA_HOLD,
    WIRE_CAMERA_KIND_COUNT
} WireCameraKind;

typedef struct WireCamera {
    uint8_t kind;
    float strength;
    uint16_t tenths;
    uint8_t color[3];
    float pos[3];
    float target[3];
} WireCamera;

/* One part of the world that a server sets for a client. The key of the state is the part, so each part has its own time and its own
 * resend. A packet with no value takes the part away. "tenths" is how long the part stays, in tenths of a second, up to WIRE_SCENE_TENTHS_MAX.
 * 0 means until the server changes or takes it away.
 *   FOG:     "number" is the distance (WIRE_FOG_MIN to WIRE_FOG_MAX), "color" the color. The value is 5 bytes.
 *   AMBIENT: "color" (3 bytes) is the color of the ambient light. The value is 3 bytes.
 *   HOUR:    "number" is the hour of the day in hundredths, from 0 to 2399. The value is 2 bytes.
 *   TINT:    "color" is a color over the screen. The alpha is from 1 to WIRE_TINT_ALPHA_MAX, so the player always sees through it. The value is 4 bytes. */
typedef enum WireWorldPart {
    WIRE_WORLD_FOG = 1,
    WIRE_WORLD_AMBIENT,
    WIRE_WORLD_HOUR,
    WIRE_WORLD_TINT,
    WIRE_WORLD_PART_COUNT
} WireWorldPart;

typedef struct WireWorld {
    uint8_t part;
    uint8_t has_value; /* 0: the packet takes the part away, and every other field is 0 */
    uint16_t tenths;
    uint16_t number;
    uint8_t color[4];
} WireWorld;

typedef enum WireMarkerKind {
    WIRE_MARKER_CLEAR,
    /* A mark over a place of the world. */
    WIRE_MARKER_PLACE,
    /* An arrow on the screen that points to a place. */
    WIRE_MARKER_ARROW,
    WIRE_MARKER_KIND_COUNT
} WireMarkerKind;

typedef struct WireMarker {
    uint8_t kind;
    uint8_t slot;
    uint16_t tenths;
    float place[3];
    uint8_t color[3];
    char text[WIRE_MARKER_TEXT_SIZE];
} WireMarker;

/* A status of the player that gets the packet (type=status). "status" is the number of the record in the records file, and 0 takes the slot away.
 * "seconds" is the time that is left, and 0 means no end. The client reads the title, the icon and the color in the record. */
typedef struct WireStatus {
    uint8_t slot; /* below WIRE_STATUS_SLOTS */
    uint16_t status;
    uint32_t seconds;
} WireStatus;

/* What differs now from the record of a shop (type=shop), for the player that gets the packet. The rows are the ones of the shop catalog
 * (shop_catalog.h). The part 0 has the rows 0 to 15, the part 1 the rows 16 to 31. A row that is not in the list of its part has the values of the
 * record, so a part with no row takes the changes away. The client keeps one shop for each part. */
typedef enum WireShopFlag {
    WIRE_SHOP_BLOCKED = 1,      /* the player sees the row and cannot use it */
    WIRE_SHOP_HIDDEN = 2,
    WIRE_SHOP_LIMIT = 4,        /* the player bought as much as the shop lets one player buy */
    WIRE_SHOP_FLAGS = 7
} WireShopFlag;

typedef struct WireShopRow {
    uint8_t place; /* in the part, below WIRE_SHOP_PART_ROWS */
    uint8_t flags; /* a mix of WireShopFlag */
    uint16_t stock; /* what is left, or WIRE_SHOP_NO_STOCK for a thing that never runs out */
    int32_t price;  /* not negative */
} WireShopRow;

typedef struct WireShop {
    uint16_t shop; /* the number of the record in the records file, from 1 */
    uint8_t part;  /* below WIRE_SHOP_PARTS */
    int count;
    WireShopRow rows[WIRE_SHOP_PART_ROWS]; /* each place at most once, in order */
} WireShop;

/* What a client cannot read in the records or on the map about a team (type=team): the middle of a base that is no building, for the map of the
 * screen, and the price of a share of a team that the original packets do not have. A part with no value takes the old one away. */
typedef enum WireTeamPart { WIRE_TEAM_BASE, WIRE_TEAM_PRICE, WIRE_TEAM_PARTS } WireTeamPart;

typedef struct WireTeam {
    uint16_t team; /* below WIRE_TEAMS */
    uint8_t part;  /* WireTeamPart */
    int has_value;
    float base[2]; /* x and z, for WIRE_TEAM_BASE */
    int32_t price; /* not negative, for WIRE_TEAM_PRICE */
} WireTeam;

/* The states of an item or an object that a client cannot see: the own states of a mod (state.<name>), and the brake and the health of a vehicle. A thing
 * with no packet has the values of its record. */
typedef enum WireEntityStateFlag { WIRE_ENTITY_STATE_BRAKE = 1, WIRE_ENTITY_STATE_BROKEN = 2, WIRE_ENTITY_STATE_FLAGS = 3 } WireEntityStateFlag;

typedef struct WireEntityState {
    uint8_t entity; /* WIRE_LOOK_ITEM or WIRE_LOOK_OBJECT */
    uint16_t index; /* below WIRE_LOOK_INDEX_MAX */
    uint32_t own;   /* one bit for each own state in the order of the record */
    uint8_t game;   /* a mix of WireEntityStateFlag */
} WireEntityState;

/* A mission that the player has (type=mission). The client has the texts and the names of the objectives in the records, and this is what only the
 * server knows. The text item is the name of the place. A slot with WIRE_NO_MISSION is empty. */
#define WIRE_MISSION_SLOTS 64
#define WIRE_MISSION_OBJECTIVES 9
#define WIRE_MISSION_PLACE_SIZE 64
#define WIRE_MISSION_TEXT_SIZE 160
#define WIRE_NO_MISSION 0xffff
typedef enum WireMissionFlag {
    WIRE_MISSION_HAS_END = 1,
    WIRE_MISSION_HAS_PARTNER = 2,
    WIRE_MISSION_HAS_ITEM = 4,
    WIRE_MISSION_IN_BUILDING = 8
} WireMissionFlag;
#define WIRE_MISSION_FLAGS 15
#define WIRE_OBJECTIVE_COMPLETE 1
#define WIRE_OBJECTIVE_HIDDEN 2 /* the list does not show it, and "progress" is 0 */
#define WIRE_OBJECTIVE_FLAGS 3

typedef struct WireMissionObjective {
    uint8_t flags; /* WIRE_OBJECTIVE_COMPLETE, WIRE_OBJECTIVE_HIDDEN */
    uint32_t progress, goal;
} WireMissionObjective;

typedef struct WireMission {
    uint8_t slot;
    uint16_t mission; /* the number of the record, or WIRE_NO_MISSION with no other field */
    uint8_t role;     /* 1 + the place of the role in the record, or 0 */
    uint8_t flags;
    uint16_t partner; /* a team, with WIRE_MISSION_HAS_PARTNER */
    uint16_t item;    /* an item type, with WIRE_MISSION_HAS_ITEM */
    uint32_t reward, money;
    uint32_t end;     /* what the clock on the screen shows at the end: minutes in the world mode, and seconds in a round */
    int objective_count;
    WireMissionObjective objectives[WIRE_MISSION_OBJECTIVES]; /* in the order of the record */
    char location[WIRE_MISSION_PLACE_SIZE], destination[WIRE_MISSION_PLACE_SIZE], description[WIRE_MISSION_TEXT_SIZE];
} WireMission;

/* How a text is drawn. The same style is in a tag and in a text message. A field that a flag does not use is 0. */
typedef enum WireStyleFlag {
    WIRE_STYLE_SHADOW = 1,
    WIRE_STYLE_OUTLINE = 2,
    /* A dark box behind the text, with "box_alpha". */
    WIRE_STYLE_BOX = 4,
    /* The text goes on and off twice in a second. */
    WIRE_STYLE_BLINK = 8,
    /* The text moves up and down a little. */
    WIRE_STYLE_BOB = 16,
    /* The text grows and shrinks a little. */
    WIRE_STYLE_PULSE = 32,
    /* The place of a text on the screen (bits 6 and 7): 0 left, 1 center, 2 right. A tag ignores it. */
    WIRE_STYLE_ALIGN_SHIFT = 6,
    WIRE_STYLE_ALL = 63 | (3 << WIRE_STYLE_ALIGN_SHIFT)
} WireStyleFlag;

typedef struct WireStyle {
    uint8_t font; /* 0 the large font of the game, 1 the small font */
    uint8_t size; /* WIRE_STYLE_SIZE_MIN up to WIRE_STYLE_SIZE_MAX, 16 is normal */
    uint16_t flags; /* WireStyleFlag */
    uint8_t alpha; /* 1 up to 255 */
    uint8_t box_alpha; /* 1 up to 255 with WIRE_STYLE_BOX, else 0 */
} WireStyle;

typedef enum WireTagKind {
    WIRE_TAG_CLEAR,
    /* A text over the head of a human, over an item or over an object, by its number in the game. */
    WIRE_TAG_HUMAN,
    WIRE_TAG_ITEM,
    WIRE_TAG_OBJECT,
    /* A text at a place of the world. */
    WIRE_TAG_PLACE,
    WIRE_TAG_KIND_COUNT
} WireTagKind;

/* A line of text that the client draws in the world, next to the name tags of the game. An entity tag follows the
 * entity and goes away when the entity is gone. "index" is the entity number (0 for a place). The client shows and hides
 * a tag by the rules, with no packet: "near" (units, 0 for none) hides it when the camera is closer, "far" (units divided
 * by 2, 0 for WIRE_TAG_FAR_DEFAULT) hides it when the camera is farther, "cone" (degrees, 0 for none) shows it only when
 * the camera looks within that angle of it, and "fade" (tenths of a second) fades it in and out. "hidden" 1 keeps the tag
 * in its slot with no draw (see WireTagShow). */
typedef struct WireTag {
    uint8_t kind;
    uint16_t slot;
    uint16_t index;
    uint16_t tenths;
    float place[3];
    uint8_t color[3];
    WireStyle style;
    uint8_t near_units;
    uint8_t far_units;
    uint8_t cone;
    uint8_t fade;
    uint8_t hidden;
    char text[WIRE_TAG_TEXT_SIZE];
} WireTag;

/* The appearance of an entity (slice S5d): which body of the catalog of its kind it wears, with which set of materials, which parts are shown and at
 * which scale. "entity" has the numbers of WireLookEntity. A body of 0 is the default body of the kind. A packet with body 0, skin 0 and no
 * item takes the appearance away. The core is the entity, the index, the body and the skin. The items: "parts" (id 1, a u32 mask of the parts; no
 * item means the default of the record of the body) and "scale" (id 2, one byte, 1/64 of the normal size; no item means the scale of the record).
 * A body of WIRE_APPEARANCE_BODY_GAME gives the entity the model of the game back, also when the server has a default body. It has no parts, skin or
 * scale. The server alone chooses: the client sends no appearance and asks for none. The host turns the names of the variants into the mask. */
#define WIRE_APPEARANCE_ITEM_PARTS 1
#define WIRE_APPEARANCE_ITEM_SCALE 2
#define WIRE_APPEARANCE_ITEM_MODEL 5   /* u16: a number of the model registry. No item keeps the base model. Not for a human */
#define WIRE_APPEARANCE_ITEM_TEXTURE 6 /* u16: a number of the texture registry. No item keeps the base picture */
typedef struct WireAppearance {
    uint8_t entity;
    uint16_t index;
    uint8_t body;
    uint8_t skin;
    uint8_t has_parts;
    uint32_t parts;
    uint8_t scale; /* 0 means no item */
    uint16_t model; /* 0 means no item */
    uint16_t texture; /* 0 means no item */
} WireAppearance;

/* Hide or show "count" tags that start at the slot "first", with no new text. A slot with no tag is skipped. */
typedef struct WireTagShow {
    uint16_t first;
    uint16_t count;
    uint8_t hidden;
} WireTagShow;

typedef enum WireTextKind {
    /* Take every text message away. */
    WIRE_TEXT_CLEAR,
    /* A big line in the middle of the screen. */
    WIRE_TEXT_TITLE,
    /* A line under the title. */
    WIRE_TEXT_SUBTITLE,
    /* A line near the bottom of the screen. */
    WIRE_TEXT_ACTIONBAR,
    /* A short note at the top that stays for its time. Up to 4 are on the screen: a new one pushes the oldest out. */
    WIRE_TEXT_TOAST,
    /* A line of a list on the side of the screen. Up to 8 are on the screen. */
    WIRE_TEXT_FEED,
    WIRE_TEXT_KIND_COUNT
} WireTextKind;

typedef struct WireText {
    uint8_t kind;
    uint16_t tenths;
    uint8_t color[3];
    WireStyle style;
    char text[WIRE_TEXT_TEXT_SIZE];
} WireText;

/* Say if a packet starts with the magic of the game and has a type byte. Return the type, or -1. */
int wire_type(const uint8_t *packet, size_t length);

/* Write a ring. It has the item "features" when features is not 0. Return the length, or 0 when the room is too small. */
size_t wire_ring_write(uint8_t *out, size_t room, const WireRing *ring);

/* Read a ring. Return 1 only for a packet of at least WIRE_RING_SIZE bytes with the right type, a wire_api from 1 up and a good
 * item list after the core. */
int wire_ring_read(const uint8_t *packet, size_t length, WireRing *ring);

size_t wire_answer_write(uint8_t *out, size_t room, const WireAnswer *answer);

/* The same for an answer: at least WIRE_ANSWER_SIZE bytes, the right type, a wire_api from 1 up and a good item list. */
int wire_answer_read(const uint8_t *packet, size_t length, WireAnswer *answer);

/* The point of the game when a packet was made: the low 16 bits of the round, and the number of the next event of the round. The number of an
 * event is the same on the server and on the client, and the events that make and remove the entities arrive in order. So the client can tell
 * which entity a packet means when its index was used again: the packet is for the entity that lived at this point. It is the serial number of a
 * handle in other engines, with no new number for each entity. */
typedef struct WireGamePoint {
    uint16_t round;
    uint16_t event;
} WireGamePoint;

/* The items of a packet. "list" and "size" show the bytes after the core. The common items are read into the fields. */
typedef struct WireItems {
    const uint8_t *list;
    size_t size;
    uint8_t has_sequence;
    uint16_t sequence;
    uint8_t has_token;
    uint8_t token[WIRE_TOKEN_SIZE];
    uint8_t has_point;
    WireGamePoint point;
} WireItems;

/* Say how many bytes the core of a packet type has (the sound packets: by type). Return 0 for a type that has no core here. */
size_t wire_core_size(int type);

/* Check the item list that follows the first "core" bytes of a packet. Return 1 for a good list: every item inside the packet,
 * no id 0, no id twice, no unknown critical id, and the common items with their right length. Fill "items" when it is not NULL. */
int wire_items_read(const uint8_t *packet, size_t length, size_t core, WireItems *items);

/* The same for a packet of a known type: the core size comes from wire_core_size. Return 0 for a bad packet. */
int wire_packet_items(const uint8_t *packet, size_t length, WireItems *items);

/* Find an item. Return its value and size, or NULL when the packet has none. */
const uint8_t *wire_item_find(const WireItems *items, uint8_t id, size_t *size);

/* Add an item after the bytes of "length". Return the new length, or 0 when the item does not fit in "room" or in WIRE_PACKET_MAX,
 * when the id is 0, when the id is already there, or when the value is longer than 255 bytes. */
size_t wire_item_add(uint8_t *packet, size_t room, size_t length, size_t core, uint8_t id, const void *value, size_t size);

/* The items that the sender adds to a packet that is written. A sequence of 0, no token and no point add nothing. */
typedef struct WireStamp {
    uint16_t sequence;
    const uint8_t *token;
    const WireGamePoint *point;
} WireStamp;

/* Add the items of the stamp to a packet of a known type. Return the new length, or 0. */
size_t wire_stamp(uint8_t *packet, size_t room, size_t length, const WireStamp *stamp);

/* The token of a session: its last WIRE_TOKEN_SIZE bytes. Both sides have the session from the ring, and a sender that does not see the packets
 * of the ring does not. Every game packet and every ack of a state has it. */
const uint8_t *wire_session_token(const uint8_t session[WIRE_SESSION_SIZE]);

/* The ack of a state (client to server, type WIRE_TYPE_STATE_ACK). A state packet (a type of the state range) has a key: its type, an entity
 * and an index. Two packets with the same key replace each other. An appearance uses the entity and the index of the packet. A tag, a marker
 * and a status use the slot as the index, and a part of the world uses its number, with entity 0. A tag show uses its first slot, but two of
 * them never replace each other, because they can be for other slots: the later sequence wins for each slot. The host puts the item
 * "sequence" in every state packet, a number for each client. The client says, for each state that it applied, the key and that number. The
 * core of the ack is the header only. The entries are in the item "acks" (id 1), 6 bytes each: type (1), entity (1), index (2), sequence (2). */
#define WIRE_STATE_ACK_SIZE 5
#define WIRE_STATE_ACK_ITEM_ACKS 1
#define WIRE_STATE_ACK_ENTRY_SIZE 6
#define WIRE_STATE_ACK_MAX 42
typedef struct WireStateKey {
    uint8_t type;
    uint8_t entity;
    uint16_t index;
} WireStateKey;
typedef struct WireStateAck {
    WireStateKey key;
    uint16_t sequence;
} WireStateAck;
typedef struct WireStateAcks {
    int count;
    WireStateAck entry[WIRE_STATE_ACK_MAX];
} WireStateAcks;
size_t wire_state_ack_write(uint8_t *out, size_t room, const WireStateAcks *acks);
int wire_state_ack_read(const uint8_t *packet, size_t length, WireStateAcks *acks);

/* The key of a state packet and the time that it stays (0: until it changes). Return 0 when the packet is not a state packet of a known type. */
int wire_state_info(const uint8_t *packet, size_t length, WireStateKey *key, unsigned *tenths);

/* Write a sound packet. Return its length, or 0 when the room is too small or a field breaks the rules of
 * wire_sound_read. */
size_t wire_sound_write(uint8_t *out, size_t room, const WireSound *sound);

/* Read a sound packet: type WIRE_TYPE_SOUND, a core of WIRE_SOUND_SIZE bytes, and the optional item place. The sound is in the free range of the sound table, the
 * place is finite and inside WIRE_PLACE_MAX, the gain is from 0 to WIRE_GAIN_MAX and the pitch is above 0 and
 * up to WIRE_PITCH_MAX. Return 1 for a good packet. A bad packet leaves "sound" filled with zeros. */
int wire_sound_read(const uint8_t *packet, size_t length, WireSound *sound);

/* Write a widget packet. Return its length, or 0 when the room is too small or a field breaks the rules
 * of wire_widget_read. */
size_t wire_widget_write(uint8_t *out, size_t room, const WireWidget *widget);

/* Read a widget packet: type WIRE_TYPE_WIDGET, a core of WIRE_WIDGET_SIZE bytes, a known kind, a slot below
 * WIRE_WIDGET_SLOTS and the optional item text. Only a bar has the item WIRE_WIDGET_ITEM_END. A clear has no value, no time and no text. Any
 * other kind has a time from 1 up to WIRE_WIDGET_TENTHS_MAX. A bar has a value up to WIRE_WIDGET_BAR_MAX, and an
 * icon a number of the texture registry. Return 1 for a good packet. A bad packet leaves "widget" filled with
 * zeros. */
int wire_widget_read(const uint8_t *packet, size_t length, WireWidget *widget);

/* The scene packets of slice S2b. Each writer returns the length of the packet, or 0 when the room is too small or a
 * field breaks the rules of its reader. Each reader needs the core and the type, finite floats inside the limits,
 * and zero in each field that the kind does not use. Return 1 for a good packet. A bad packet leaves the struct
 * filled with zeros. */
size_t wire_effect_write(uint8_t *out, size_t room, const WireEffect *effect);
int wire_effect_read(const uint8_t *packet, size_t length, WireEffect *effect);
size_t wire_camera_write(uint8_t *out, size_t room, const WireCamera *camera);
int wire_camera_read(const uint8_t *packet, size_t length, WireCamera *camera);
size_t wire_world_write(uint8_t *out, size_t room, const WireWorld *world);
int wire_world_read(const uint8_t *packet, size_t length, WireWorld *world);
size_t wire_marker_write(uint8_t *out, size_t room, const WireMarker *marker);
int wire_marker_read(const uint8_t *packet, size_t length, WireMarker *marker);
size_t wire_status_write(uint8_t *out, size_t room, const WireStatus *status);
int wire_status_read(const uint8_t *packet, size_t length, WireStatus *status);
size_t wire_shop_write(uint8_t *out, size_t room, const WireShop *shop);
int wire_shop_read(const uint8_t *packet, size_t length, WireShop *shop);
size_t wire_team_write(uint8_t *out, size_t room, const WireTeam *team);
int wire_team_read(const uint8_t *packet, size_t length, WireTeam *team);
size_t wire_entity_state_write(uint8_t *out, size_t room, const WireEntityState *state);
int wire_entity_state_read(const uint8_t *packet, size_t length, WireEntityState *state);
size_t wire_mission_write(uint8_t *out, size_t room, const WireMission *mission);
int wire_mission_read(const uint8_t *packet, size_t length, WireMission *mission);
size_t wire_tag_write(uint8_t *out, size_t room, const WireTag *tag);
int wire_tag_read(const uint8_t *packet, size_t length, WireTag *tag);
size_t wire_text_write(uint8_t *out, size_t room, const WireText *text);
int wire_text_read(const uint8_t *packet, size_t length, WireText *text);
size_t wire_tag_show_write(uint8_t *out, size_t room, const WireTagShow *show);
int wire_tag_show_read(const uint8_t *packet, size_t length, WireTagShow *show);
size_t wire_appearance_write(uint8_t *out, size_t room, const WireAppearance *appearance);
int wire_appearance_read(const uint8_t *packet, size_t length, WireAppearance *appearance);

#endif /* SR_WIRE_H */
