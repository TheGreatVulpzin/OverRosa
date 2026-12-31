/* The ring and the answer of the handshake, and the game packets of slice S2. */
#include "wire.h"

#include <string.h>

#include "asset_registry.h"
#include "utf8.h"

/* The bits of the exponent of a float. All bits set means infinity or not a number. */
#define FLOAT_EXPONENT_BITS 0x7f800000u

static const uint8_t magic[4] = {'7', 'D', 'F', 'P'};

static int packet_is(const uint8_t *packet, size_t length, uint8_t type, size_t size);
static void put_header(uint8_t *out, uint8_t type);

static void put32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint32_t get32(const uint8_t *in)
{
    return (uint32_t)in[0] | (uint32_t)in[1] << 8 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 24;
}

static void put16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static uint16_t get16(const uint8_t *in)
{
    return (uint16_t)(in[0] | in[1] << 8);
}

int wire_type(const uint8_t *packet, size_t length)
{
    if (length < 5 || memcmp(packet, magic, sizeof magic) != 0)
        return -1;
    return packet[4];
}

/* ---- the item list ---- */

size_t wire_core_size(int type)
{
    switch (type) {
    case WIRE_TYPE_RING: return WIRE_RING_SIZE;
    case WIRE_TYPE_ANSWER: return WIRE_ANSWER_SIZE;
    case WIRE_TYPE_SOUND: return WIRE_SOUND_SIZE;
    case WIRE_TYPE_WIDGET: return WIRE_WIDGET_SIZE;
    case WIRE_TYPE_EFFECT: return WIRE_EFFECT_SIZE;
    case WIRE_TYPE_CAMERA: return WIRE_CAMERA_SIZE;
    case WIRE_TYPE_WORLD: return WIRE_WORLD_SIZE;
    case WIRE_TYPE_MARKER: return WIRE_MARKER_SIZE;
    case WIRE_TYPE_TAG: return WIRE_TAG_SIZE;
    case WIRE_TYPE_STATUS: return WIRE_STATUS_SIZE;
    case WIRE_TYPE_SHOP: return WIRE_SHOP_SIZE;
    case WIRE_TYPE_TEAM: return WIRE_TEAM_SIZE;
    case WIRE_TYPE_MISSION: return WIRE_MISSION_SIZE;
    case WIRE_TYPE_ENTITY_STATE: return WIRE_ENTITY_STATE_SIZE;
    case WIRE_TYPE_TEXT: return WIRE_TEXT_SIZE;
    case WIRE_TYPE_TAG_SHOW: return WIRE_TAG_SHOW_SIZE;
    case WIRE_TYPE_APPEARANCE: return WIRE_APPEARANCE_SIZE;
    case WIRE_TYPE_STATE_ACK: return WIRE_STATE_ACK_SIZE;
    default: return 0;
    }
}

int wire_items_read(const uint8_t *packet, size_t length, size_t core, WireItems *items)
{
    uint8_t seen[32];
    size_t at = core;
    WireItems found;

    memset(seen, 0, sizeof seen);
    memset(&found, 0, sizeof found);
    if (length < core || length > WIRE_PACKET_MAX)
        return 0;
    found.list = packet + core;
    found.size = length - core;
    while (at < length) {
        uint8_t id, size;
        const uint8_t *value;

        if (length - at < 2)
            return 0;
        id = packet[at];
        size = packet[at + 1];
        value = packet + at + 2;
        if (id == 0 || size > length - at - 2 || (seen[id >> 3] & (1u << (id & 7))) != 0)
            return 0;
        seen[id >> 3] |= (uint8_t)(1u << (id & 7));
        /* A critical id that this reader does not know: the packet means something that the reader cannot do. */
        if (id >= WIRE_ITEM_CRITICAL_FIRST)
            return 0;
        if (id == WIRE_ITEM_SEQUENCE) {
            if (size != 2)
                return 0;
            found.has_sequence = 1;
            found.sequence = get16(value);
        } else if (id == WIRE_ITEM_TOKEN) {
            if (size != WIRE_TOKEN_SIZE)
                return 0;
            found.has_token = 1;
            memcpy(found.token, value, WIRE_TOKEN_SIZE);
        } else if (id == WIRE_ITEM_POINT) {
            if (size != 4)
                return 0;
            found.has_point = 1;
            found.point.round = get16(value);
            found.point.event = get16(value + 2);
        } else if ((id == WIRE_ITEM_FEATURES && size != 4) || (id == WIRE_ITEM_TEXT && size == 0)) {
            return 0;
        }
        at += 2 + (size_t)size;
    }
    if (items != NULL)
        *items = found;
    return 1;
}

int wire_packet_items(const uint8_t *packet, size_t length, WireItems *items)
{
    size_t core = wire_core_size(wire_type(packet, length));

    if (items != NULL)
        memset(items, 0, sizeof *items);
    return core != 0 && wire_items_read(packet, length, core, items);
}

const uint8_t *wire_item_find(const WireItems *items, uint8_t id, size_t *size)
{
    size_t at = 0;

    while (at + 2 <= items->size) {
        size_t value_size = items->list[at + 1];

        if (items->list[at] == id) {
            if (size != NULL)
                *size = value_size;
            return items->list + at + 2;
        }
        at += 2 + value_size;
    }
    return NULL;
}

size_t wire_item_add(uint8_t *packet, size_t room, size_t length, size_t core, uint8_t id, const void *value, size_t size)
{
    WireItems items;

    if (id == 0 || size > 255 || length < core || length + 2 + size > room || length + 2 + size > WIRE_PACKET_MAX)
        return 0;
    items.list = packet + core;
    items.size = length - core;
    if (wire_item_find(&items, id, NULL) != NULL)
        return 0;
    packet[length] = id;
    packet[length + 1] = (uint8_t)size;
    if (size > 0)
        memcpy(packet + length + 2, value, size);
    return length + 2 + size;
}

size_t wire_stamp(uint8_t *packet, size_t room, size_t length, const WireStamp *stamp)
{
    const size_t core = wire_core_size(wire_type(packet, length));
    uint8_t value[4];

    if (core == 0)
        return 0;
    if (stamp->sequence != 0) {
        put16(value, stamp->sequence);
        length = wire_item_add(packet, room, length, core, WIRE_ITEM_SEQUENCE, value, 2);
    }
    if (length != 0 && stamp->token != NULL)
        length = wire_item_add(packet, room, length, core, WIRE_ITEM_TOKEN, stamp->token, WIRE_TOKEN_SIZE);
    if (length != 0 && stamp->point != NULL) {
        put16(value, stamp->point->round);
        put16(value + 2, stamp->point->event);
        length = wire_item_add(packet, room, length, core, WIRE_ITEM_POINT, value, 4);
    }
    return length;
}

const uint8_t *wire_session_token(const uint8_t session[WIRE_SESSION_SIZE])
{
    return session + WIRE_SESSION_SIZE - WIRE_TOKEN_SIZE;
}

/* ---- the ack of a state ---- */

size_t wire_state_ack_write(uint8_t *out, size_t room, const WireStateAcks *acks)
{
    uint8_t list[WIRE_STATE_ACK_MAX * WIRE_STATE_ACK_ENTRY_SIZE];
    int i;

    if (room < WIRE_STATE_ACK_SIZE || acks->count < 1 || acks->count > WIRE_STATE_ACK_MAX)
        return 0;
    for (i = 0; i < acks->count; i++) {
        uint8_t *at = list + (size_t)i * WIRE_STATE_ACK_ENTRY_SIZE;

        if (!WIRE_TYPE_IS_STATE(acks->entry[i].key.type))
            return 0;
        at[0] = acks->entry[i].key.type;
        at[1] = acks->entry[i].key.entity;
        put16(at + 2, acks->entry[i].key.index);
        put16(at + 4, acks->entry[i].sequence);
    }
    put_header(out, WIRE_TYPE_STATE_ACK);
    return wire_item_add(out, room, WIRE_STATE_ACK_SIZE, WIRE_STATE_ACK_SIZE, WIRE_STATE_ACK_ITEM_ACKS, list,
                         (size_t)acks->count * WIRE_STATE_ACK_ENTRY_SIZE);
}

int wire_state_ack_read(const uint8_t *packet, size_t length, WireStateAcks *acks)
{
    WireItems items;
    const uint8_t *value;
    size_t size, i;
    WireStateAcks read;

    memset(acks, 0, sizeof *acks);
    if (!packet_is(packet, length, WIRE_TYPE_STATE_ACK, WIRE_STATE_ACK_SIZE) ||
        !wire_items_read(packet, length, WIRE_STATE_ACK_SIZE, &items))
        return 0;
    value = wire_item_find(&items, WIRE_STATE_ACK_ITEM_ACKS, &size);
    if (value == NULL || size == 0 || size % WIRE_STATE_ACK_ENTRY_SIZE != 0)
        return 0;
    memset(&read, 0, sizeof read);
    read.count = (int)(size / WIRE_STATE_ACK_ENTRY_SIZE);
    for (i = 0; i < (size_t)read.count; i++) {
        const uint8_t *at = value + i * WIRE_STATE_ACK_ENTRY_SIZE;

        if (!WIRE_TYPE_IS_STATE(at[0]))
            return 0;
        read.entry[i].key.type = at[0];
        read.entry[i].key.entity = at[1];
        read.entry[i].key.index = get16(at + 2);
        read.entry[i].sequence = get16(at + 4);
    }
    *acks = read;
    return 1;
}

int wire_state_info(const uint8_t *packet, size_t length, WireStateKey *key, unsigned *tenths)
{
    int type = length >= 5 ? packet[4] : -1;
    size_t core = type >= 0 ? wire_core_size(type) : 0;

    if (core == 0 || length < core || !WIRE_TYPE_IS_STATE(type))
        return 0;
    memset(key, 0, sizeof *key);
    key->type = (uint8_t)type;
    *tenths = 0;
    switch (type) {
    case WIRE_TYPE_APPEARANCE:
        key->entity = packet[5];
        key->index = get16(packet + 6);
        return 1;
    case WIRE_TYPE_WORLD:
        key->index = packet[5];
        *tenths = get16(packet + 6);
        return 1;
    case WIRE_TYPE_MARKER:
        key->index = packet[6];
        *tenths = get16(packet + 7);
        return 1;
    case WIRE_TYPE_TAG:
        key->index = get16(packet + 6);
        *tenths = get16(packet + 10);
        return 1;
    case WIRE_TYPE_STATUS: {
        const uint32_t seconds = get32(packet + 8);

        key->index = packet[5];
        *tenths = (seconds < WIRE_STATUS_SECONDS_MAX ? seconds : WIRE_STATUS_SECONDS_MAX) * 10u;
        return 1;
    }
    case WIRE_TYPE_SHOP:
        /* The part alone: the changes of another shop take the place of the old ones. */
        key->index = packet[7];
        return 1;
    case WIRE_TYPE_TEAM:
        key->entity = packet[7];
        key->index = get16(packet + 5);
        return 1;
    case WIRE_TYPE_ENTITY_STATE:
        key->entity = packet[5];
        key->index = get16(packet + 6);
        return 1;
    case WIRE_TYPE_MISSION:
        key->index = packet[5];
        return 1;
    case WIRE_TYPE_TAG_SHOW:
        key->index = get16(packet + 5);
        return 1;
    default:
        return 0;
    }
}

/* ---- the ring and the answer ---- */

/* Read the item "features" of a ring or an answer. */
static uint32_t features_of(const WireItems *items)
{
    size_t size = 0;
    const uint8_t *value = wire_item_find(items, WIRE_ITEM_FEATURES, &size);

    return value != NULL && size == 4 ? get32(value) : 0;
}

/* Add the item "features" when the value is not 0. */
static size_t add_features(uint8_t *out, size_t room, size_t core, uint32_t features)
{
    uint8_t bytes[4];

    if (features == 0)
        return core;
    put32(bytes, features);
    return wire_item_add(out, room, core, core, WIRE_ITEM_FEATURES, bytes, 4);
}

size_t wire_ring_write(uint8_t *out, size_t room, const WireRing *ring)
{
    if (room < WIRE_RING_SIZE)
        return 0;
    memcpy(out, magic, sizeof magic);
    out[4] = WIRE_TYPE_RING;
    out[5] = ring->wire_api;
    out[6] = ring->flags;
    put32(out + 7, ring->number);
    memcpy(out + 11, ring->session, WIRE_SESSION_SIZE);
    out[19] = (uint8_t)ring->http_port;
    out[20] = (uint8_t)(ring->http_port >> 8);
    return add_features(out, room, WIRE_RING_SIZE, ring->features);
}

int wire_ring_read(const uint8_t *packet, size_t length, WireRing *ring)
{
    WireItems items;

    /* A ring of a later version can be longer: the reader takes the core and the items that it knows, and skips the rest. */
    if (length < WIRE_RING_SIZE || wire_type(packet, length) != WIRE_TYPE_RING || packet[5] < 1 ||
        !wire_items_read(packet, length, WIRE_RING_SIZE, &items))
        return 0;
    ring->wire_api = packet[5];
    ring->flags = packet[6];
    ring->number = get32(packet + 7);
    memcpy(ring->session, packet + 11, WIRE_SESSION_SIZE);
    ring->http_port = (uint16_t)(packet[19] | packet[20] << 8);
    ring->features = features_of(&items);
    return 1;
}

size_t wire_answer_write(uint8_t *out, size_t room, const WireAnswer *answer)
{
    if (room < WIRE_ANSWER_SIZE)
        return 0;
    memcpy(out, magic, sizeof magic);
    out[4] = WIRE_TYPE_ANSWER;
    out[5] = answer->wire_api;
    memcpy(out + 6, answer->client, 3);
    out[9] = answer->flags;
    put32(out + 10, answer->number);
    memcpy(out + 14, answer->session, WIRE_SESSION_SIZE);
    return add_features(out, room, WIRE_ANSWER_SIZE, answer->features);
}

int wire_answer_read(const uint8_t *packet, size_t length, WireAnswer *answer)
{
    WireItems items;

    if (length < WIRE_ANSWER_SIZE || wire_type(packet, length) != WIRE_TYPE_ANSWER || packet[5] < 1 ||
        !wire_items_read(packet, length, WIRE_ANSWER_SIZE, &items))
        return 0;
    answer->wire_api = packet[5];
    memcpy(answer->client, packet + 6, 3);
    answer->flags = packet[9];
    answer->number = get32(packet + 10);
    memcpy(answer->session, packet + 14, WIRE_SESSION_SIZE);
    answer->features = features_of(&items);
    return 1;
}

/* ---- the game packets of slice S2 ---- */

/* The floats go as the bits of IEEE 754 single precision, little endian. */
static void put_float(uint8_t *out, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, sizeof bits);
    put32(out, bits);
}

/* Read a float. Return 0 for infinity or not a number, so no later compare sees such a value. */
static int get_float(const uint8_t *in, float *value)
{
    uint32_t bits = get32(in);

    if ((bits & FLOAT_EXPONENT_BITS) == FLOAT_EXPONENT_BITS)
        return 0;
    memcpy(value, &bits, sizeof bits);
    return 1;
}

static int sound_ok(const WireSound *sound)
{
    int i;

    if (sound->sound < ASSET_SOUND_FIRST || sound->sound >= ASSET_SOUND_TABLE || sound->at_place > 1)
        return 0;
    if (!(sound->gain >= 0.0f && sound->gain <= WIRE_GAIN_MAX) || !(sound->pitch > 0.0f && sound->pitch <= WIRE_PITCH_MAX))
        return 0;
    for (i = 0; i < 3; i++) {
        if (!(sound->place[i] >= -WIRE_PLACE_MAX && sound->place[i] <= WIRE_PLACE_MAX))
            return 0;
        /* A sound at the listener has no place, so two writes of the same sound give the same bytes. */
        if (!sound->at_place && sound->place[i] != 0.0f)
            return 0;
    }
    return 1;
}

size_t wire_sound_write(uint8_t *out, size_t room, const WireSound *sound)
{
    size_t length = WIRE_SOUND_SIZE;
    int i;

    if (room < WIRE_SOUND_SIZE || !sound_ok(sound))
        return 0;
    put_header(out, WIRE_TYPE_SOUND);
    put16(out + 5, sound->sound);
    put_float(out + 7, sound->gain);
    put_float(out + 11, sound->pitch);
    if (sound->at_place) {
        uint8_t place[12];

        for (i = 0; i < 3; i++)
            put_float(place + i * 4, sound->place[i]);
        length = wire_item_add(out, room, length, WIRE_SOUND_SIZE, WIRE_SOUND_ITEM_PLACE, place, sizeof place);
    }
    return length;
}

int wire_sound_read(const uint8_t *packet, size_t length, WireSound *sound)
{
    WireItems items;
    WireSound read;
    const uint8_t *value;
    size_t size;
    int i;

    memset(sound, 0, sizeof *sound);
    if (!packet_is(packet, length, WIRE_TYPE_SOUND, WIRE_SOUND_SIZE) || !wire_items_read(packet, length, WIRE_SOUND_SIZE, &items))
        return 0;
    /* The struct is cleared first, so its padding bytes are 0 and two reads of one packet compare equal. */
    memset(&read, 0, sizeof read);
    read.sound = get16(packet + 5);
    if (!get_float(packet + 7, &read.gain) || !get_float(packet + 11, &read.pitch))
        return 0;
    value = wire_item_find(&items, WIRE_SOUND_ITEM_PLACE, &size);
    if (value != NULL) {
        if (size != 12)
            return 0;
        read.at_place = 1;
        for (i = 0; i < 3; i++)
            if (!get_float(value + i * 4, &read.place[i]))
                return 0;
    }
    if (!sound_ok(&read))
        return 0;
    *sound = read;
    return 1;
}

/* The text of a struct has an end mark inside its "size" bytes, and it follows the rule of utf8.h. */
static int text_ok(const char *text, size_t size)
{
    const char *end = memchr(text, 0, size);

    return end != NULL && utf8_text_ok(text, (size_t)(end - text));
}

/* Add the item text. An empty text has no item. */
static size_t add_text(uint8_t *out, size_t room, size_t core, const char *text)
{
    const size_t length = strlen(text);

    return length == 0 ? core : wire_item_add(out, room, core, core, WIRE_ITEM_TEXT, text, length);
}

/* Read the item text into a struct that is filled with zeros. Return 0 when the text does not fit. The caller checks the letters. */
static int get_text(const uint8_t *packet, size_t length, size_t core, char *text, size_t size)
{
    WireItems items;
    const uint8_t *value;
    size_t count;

    if (!wire_items_read(packet, length, core, &items))
        return 0;
    value = wire_item_find(&items, WIRE_ITEM_TEXT, &count);
    if (value == NULL)
        return 1;
    if (count >= size || memchr(value, 0, count) != NULL)
        return 0;
    memcpy(text, value, count);
    return 1;
}

static int widget_ok(const WireWidget *widget)
{
    if (widget->kind >= WIRE_WIDGET_KIND_COUNT || widget->slot >= WIRE_WIDGET_SLOTS || !text_ok(widget->text, sizeof widget->text))
        return 0;
    if (widget->moves ? widget->kind != WIRE_WIDGET_BAR || widget->end > WIRE_WIDGET_BAR_MAX : widget->end != 0)
        return 0;
    if (widget->kind == WIRE_WIDGET_CLEAR)
        return widget->tenths == 0 && widget->value == 0 && widget->text[0] == 0;
    if (widget->tenths < 1 || widget->tenths > WIRE_WIDGET_TENTHS_MAX)
        return 0;
    if (widget->kind == WIRE_WIDGET_MESSAGE)
        return widget->value == 0;
    if (widget->kind == WIRE_WIDGET_BAR)
        return widget->value <= WIRE_WIDGET_BAR_MAX;
    return widget->value >= ASSET_TEXTURE_FIRST && widget->value < ASSET_TEXTURE_END;
}

size_t wire_widget_write(uint8_t *out, size_t room, const WireWidget *widget)
{
    size_t length;
    uint8_t end[2];

    if (room < WIRE_WIDGET_SIZE || !widget_ok(widget))
        return 0;
    memcpy(out, magic, sizeof magic);
    out[4] = WIRE_TYPE_WIDGET;
    out[5] = widget->kind;
    out[6] = widget->slot;
    put16(out + 7, widget->tenths);
    put16(out + 9, widget->value);
    length = add_text(out, room, WIRE_WIDGET_SIZE, widget->text);
    if (length == 0 || !widget->moves)
        return length;
    put16(end, widget->end);
    return wire_item_add(out, room, length, WIRE_WIDGET_SIZE, WIRE_WIDGET_ITEM_END, end, sizeof end);
}

int wire_widget_read(const uint8_t *packet, size_t length, WireWidget *widget)
{
    WireItems items;
    WireWidget read;
    const uint8_t *end;
    size_t size;

    memset(widget, 0, sizeof *widget);
    if (!packet_is(packet, length, WIRE_TYPE_WIDGET, WIRE_WIDGET_SIZE) || !wire_items_read(packet, length, WIRE_WIDGET_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.kind = packet[5];
    read.slot = packet[6];
    read.tenths = get16(packet + 7);
    read.value = get16(packet + 9);
    end = wire_item_find(&items, WIRE_WIDGET_ITEM_END, &size);
    if (end != NULL) {
        if (size != 2)
            return 0;
        read.moves = 1;
        read.end = get16(end);
    }
    if (!get_text(packet, length, WIRE_WIDGET_SIZE, read.text, sizeof read.text) || !widget_ok(&read))
        return 0;
    *widget = read;
    return 1;
}

/* ---- the scene packets of slice S2b ---- */

/* Read "count" floats. Return 0 when one is infinity or not a number. */
static int get_floats(const uint8_t *in, float *out, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (!get_float(in + 4 * i, &out[i]))
            return 0;
    return 1;
}

static void put_floats(uint8_t *out, const float *in, int count)
{
    int i;

    for (i = 0; i < count; i++)
        put_float(out + 4 * i, in[i]);
}

/* Every part is from -limit to limit. The test is written so that a not a number fails it. */
static int floats_within(const float *values, int count, float limit)
{
    int i;

    for (i = 0; i < count; i++)
        if (!(values[i] >= -limit && values[i] <= limit))
            return 0;
    return 1;
}

static int floats_zero(const float *values, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (values[i] != 0.0f)
            return 0;
    return 1;
}

static int bytes_zero(const uint8_t *values, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (values[i] != 0)
            return 0;
    return 1;
}

static void put_header(uint8_t *out, uint8_t type)
{
    memcpy(out, magic, sizeof magic);
    out[4] = type;
}

/* Say if the packet has the type, a core of "size" bytes and a good item list after it. */
static int packet_is(const uint8_t *packet, size_t length, uint8_t type, size_t size)
{
    return length >= size && wire_type(packet, length) == type && wire_items_read(packet, length, size, NULL);
}

/* effect: effect (2), entity (1), index (2), place (12), and the items */

static int effect_ok(const WireEffect *effect)
{
    const int entity_ok = effect->entity == 0 ? effect->index == 0 : effect->entity < WIRE_LOOK_ENTITY_COUNT && effect->index < WIRE_LOOK_INDEX_MAX;

    return entity_ok && effect->count <= WIRE_EFFECT_COUNT_MAX &&
           (effect->texture == 0 || (effect->texture >= ASSET_TEXTURE_FIRST && effect->texture < ASSET_TEXTURE_END)) &&
           (effect->scale == 0.0f || (effect->scale >= WIRE_EFFECT_SCALE_MIN && effect->scale <= WIRE_EFFECT_SCALE_MAX)) &&
           floats_within(effect->place, 3, WIRE_PLACE_MAX) && floats_within(effect->dir, 3, 1.0f);
}

size_t wire_effect_write(uint8_t *out, size_t room, const WireEffect *effect)
{
    size_t length = WIRE_EFFECT_SIZE;
    uint8_t value[12];

    if (room < WIRE_EFFECT_SIZE || !effect_ok(effect))
        return 0;
    put_header(out, WIRE_TYPE_EFFECT);
    put16(out + 5, effect->effect);
    out[7] = effect->entity;
    put16(out + 8, effect->index);
    put_floats(out + 10, effect->place, 3);
    if (!floats_zero(effect->dir, 3)) {
        put_floats(value, effect->dir, 3);
        length = wire_item_add(out, room, length, WIRE_EFFECT_SIZE, WIRE_EFFECT_ITEM_DIRECTION, value, 12);
    }
    if (length != 0 && effect->count != 0)
        length = wire_item_add(out, room, length, WIRE_EFFECT_SIZE, WIRE_EFFECT_ITEM_COUNT, &effect->count, 1);
    if (length != 0 && effect->scale != 0.0f) {
        put_float(value, effect->scale);
        length = wire_item_add(out, room, length, WIRE_EFFECT_SIZE, WIRE_EFFECT_ITEM_SCALE, value, 4);
    }
    if (length != 0 && effect->texture != 0) {
        put16(value, effect->texture);
        length = wire_item_add(out, room, length, WIRE_EFFECT_SIZE, WIRE_EFFECT_ITEM_TEXTURE, value, 2);
    }
    return length;
}

/* An item of an effect. A value of 0 is no item, so an item with 0 makes the packet bad. */
static int effect_items(const WireItems *items, WireEffect *effect)
{
    const uint8_t *value;
    size_t size;

    value = wire_item_find(items, WIRE_EFFECT_ITEM_DIRECTION, &size);
    if (value != NULL && (size != 12 || !get_floats(value, effect->dir, 3) || floats_zero(effect->dir, 3)))
        return 0;
    value = wire_item_find(items, WIRE_EFFECT_ITEM_COUNT, &size);
    if (value != NULL && (size != 1 || (effect->count = value[0]) == 0))
        return 0;
    value = wire_item_find(items, WIRE_EFFECT_ITEM_SCALE, &size);
    if (value != NULL && (size != 4 || !get_float(value, &effect->scale) || effect->scale == 0.0f))
        return 0;
    value = wire_item_find(items, WIRE_EFFECT_ITEM_TEXTURE, &size);
    return value == NULL || (size == 2 && (effect->texture = get16(value)) != 0);
}

int wire_effect_read(const uint8_t *packet, size_t length, WireEffect *effect)
{
    WireItems items;
    WireEffect read;

    memset(effect, 0, sizeof *effect);
    if (!packet_is(packet, length, WIRE_TYPE_EFFECT, WIRE_EFFECT_SIZE) || !wire_items_read(packet, length, WIRE_EFFECT_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.effect = get16(packet + 5);
    read.entity = packet[7];
    read.index = get16(packet + 8);
    if (!get_floats(packet + 10, read.place, 3) || !effect_items(&items, &read) || !effect_ok(&read))
        return 0;
    *effect = read;
    return 1;
}

/* camera: kind (1), strength (4), tenths (2), color (3), pos (12), target (12) */

static int camera_ok(const WireCamera *camera)
{
    int has_color = camera->kind == WIRE_CAMERA_FADE;
    int has_pos = camera->kind == WIRE_CAMERA_HOLD;

    if (camera->kind >= WIRE_CAMERA_KIND_COUNT)
        return 0;
    if (camera->kind == WIRE_CAMERA_CLEAR)
        return camera->strength == 0.0f && camera->tenths == 0 && bytes_zero(camera->color, 3) &&
               floats_zero(camera->pos, 3) && floats_zero(camera->target, 3);
    if (camera->tenths < 1 || camera->tenths > WIRE_CAMERA_TENTHS_MAX)
        return 0;
    /* A field that the kind does not use stays 0, so two writers give the same bytes for the same effect. */
    if ((!has_color && !bytes_zero(camera->color, 3)) ||
        (!has_pos && (!floats_zero(camera->pos, 3) || !floats_zero(camera->target, 3))))
        return 0;
    if (has_pos)
        return camera->strength == 0.0f && floats_within(camera->pos, 3, WIRE_PLACE_MAX) &&
               floats_within(camera->target, 3, WIRE_PLACE_MAX);
    return camera->strength > 0.0f && camera->strength <= 1.0f;
}

size_t wire_camera_write(uint8_t *out, size_t room, const WireCamera *camera)
{
    if (room < WIRE_CAMERA_SIZE || !camera_ok(camera))
        return 0;
    put_header(out, WIRE_TYPE_CAMERA);
    out[5] = camera->kind;
    put_float(out + 6, camera->strength);
    put16(out + 10, camera->tenths);
    memcpy(out + 12, camera->color, 3);
    put_floats(out + 15, camera->pos, 3);
    put_floats(out + 27, camera->target, 3);
    return WIRE_CAMERA_SIZE;
}

int wire_camera_read(const uint8_t *packet, size_t length, WireCamera *camera)
{
    WireCamera read;

    memset(camera, 0, sizeof *camera);
    if (!packet_is(packet, length, WIRE_TYPE_CAMERA, WIRE_CAMERA_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.kind = packet[5];
    read.tenths = get16(packet + 10);
    memcpy(read.color, packet + 12, 3);
    if (!get_float(packet + 6, &read.strength) || !get_floats(packet + 15, read.pos, 3) ||
        !get_floats(packet + 27, read.target, 3) || !camera_ok(&read))
        return 0;
    *camera = read;
    return 1;
}

/* world: part (1), tenths (2). Item: value (id 1), by part. */

static size_t world_value_size(int part)
{
    switch (part) {
    case WIRE_WORLD_FOG: return 5;
    case WIRE_WORLD_AMBIENT: return 3;
    case WIRE_WORLD_HOUR: return 2;
    case WIRE_WORLD_TINT: return 4;
    default: return 0;
    }
}

static int world_ok(const WireWorld *w)
{
    if (w->part < WIRE_WORLD_FOG || w->part >= WIRE_WORLD_PART_COUNT || w->has_value > 1)
        return 0;
    if (!w->has_value)
        return w->tenths == 0 && w->number == 0 && bytes_zero(w->color, 4);
    if (w->tenths > WIRE_SCENE_TENTHS_MAX)
        return 0;
    switch (w->part) {
    case WIRE_WORLD_FOG:
        return w->number >= (unsigned)WIRE_FOG_MIN && w->number <= (unsigned)WIRE_FOG_MAX && w->color[3] == 0;
    case WIRE_WORLD_AMBIENT:
        return w->number == 0 && w->color[3] == 0;
    case WIRE_WORLD_HOUR:
        return w->number < (unsigned)(WIRE_HOURS_PER_DAY * 100.0f) && bytes_zero(w->color, 4);
    default:
        return w->number == 0 && w->color[3] >= 1 && w->color[3] <= WIRE_TINT_ALPHA_MAX;
    }
}

size_t wire_world_write(uint8_t *out, size_t room, const WireWorld *w)
{
    uint8_t value[5];
    size_t size;

    if (room < WIRE_WORLD_SIZE || !world_ok(w))
        return 0;
    put_header(out, WIRE_TYPE_WORLD);
    out[5] = w->part;
    put16(out + 6, w->tenths);
    if (!w->has_value)
        return WIRE_WORLD_SIZE;
    size = world_value_size(w->part);
    if (w->part == WIRE_WORLD_FOG) {
        put16(value, w->number);
        memcpy(value + 2, w->color, 3);
    } else if (w->part == WIRE_WORLD_HOUR) {
        put16(value, w->number);
    } else {
        memcpy(value, w->color, size);
    }
    return wire_item_add(out, room, WIRE_WORLD_SIZE, WIRE_WORLD_SIZE, WIRE_WORLD_ITEM_VALUE, value, size);
}

int wire_world_read(const uint8_t *packet, size_t length, WireWorld *world)
{
    WireWorld read;
    WireItems items;
    const uint8_t *value;
    size_t size;

    memset(world, 0, sizeof *world);
    if (!packet_is(packet, length, WIRE_TYPE_WORLD, WIRE_WORLD_SIZE) || !wire_items_read(packet, length, WIRE_WORLD_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.part = packet[5];
    read.tenths = get16(packet + 6);
    value = wire_item_find(&items, WIRE_WORLD_ITEM_VALUE, &size);
    if (value != NULL) {
        if (size != world_value_size(read.part))
            return 0;
        read.has_value = 1;
        if (read.part == WIRE_WORLD_FOG) {
            read.number = get16(value);
            memcpy(read.color, value + 2, 3);
        } else if (read.part == WIRE_WORLD_HOUR) {
            read.number = get16(value);
        } else {
            memcpy(read.color, value, size);
        }
    }
    if (!world_ok(&read))
        return 0;
    *world = read;
    return 1;
}

/* marker: kind (1), slot (1), tenths (2), place (12), color (3) */

static int marker_ok(const WireMarker *marker)
{
    if (marker->kind >= WIRE_MARKER_KIND_COUNT || marker->slot >= WIRE_MARKER_SLOTS ||
        !text_ok(marker->text, WIRE_MARKER_TEXT_SIZE))
        return 0;
    if (marker->kind == WIRE_MARKER_CLEAR)
        return marker->tenths == 0 && floats_zero(marker->place, 3) && bytes_zero(marker->color, 3) &&
               marker->text[0] == 0;
    return marker->tenths >= 1 && marker->tenths <= WIRE_SCENE_TENTHS_MAX && floats_within(marker->place, 3, WIRE_PLACE_MAX);
}

size_t wire_marker_write(uint8_t *out, size_t room, const WireMarker *marker)
{
    if (room < WIRE_MARKER_SIZE || !marker_ok(marker))
        return 0;
    put_header(out, WIRE_TYPE_MARKER);
    out[5] = marker->kind;
    out[6] = marker->slot;
    put16(out + 7, marker->tenths);
    put_floats(out + 9, marker->place, 3);
    memcpy(out + 21, marker->color, 3);
    return add_text(out, room, WIRE_MARKER_SIZE, marker->text);
}

int wire_marker_read(const uint8_t *packet, size_t length, WireMarker *marker)
{
    WireMarker read;

    memset(marker, 0, sizeof *marker);
    if (!packet_is(packet, length, WIRE_TYPE_MARKER, WIRE_MARKER_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.kind = packet[5];
    read.slot = packet[6];
    read.tenths = get16(packet + 7);
    memcpy(read.color, packet + 21, 3);
    if (!get_floats(packet + 9, read.place, 3) || !get_text(packet, length, WIRE_MARKER_SIZE, read.text, sizeof read.text) || !marker_ok(&read))
        return 0;
    *marker = read;
    return 1;
}

/* shop: shop (2), part (1). The item has the rows: place (1), flags (1), stock (2), price (4) */

static int shop_ok(const WireShop *shop)
{
    int i;

    if (shop->shop == 0 || shop->count < 0 || shop->count > WIRE_SHOP_PART_ROWS)
        return 0;
    for (i = 0; i < shop->count; i++) {
        const WireShopRow *row = &shop->rows[i];

        if (row->place >= WIRE_SHOP_PART_ROWS || (row->flags & ~WIRE_SHOP_FLAGS) != 0 || row->price < 0 || (i > 0 && row->place <= shop->rows[i - 1].place))
            return 0;
    }
    return 1;
}

size_t wire_shop_write(uint8_t *out, size_t room, const WireShop *shop)
{
    uint8_t rows[WIRE_SHOP_PART_ROWS * WIRE_SHOP_ROW_SIZE];
    int i;

    if (room < WIRE_SHOP_SIZE || !shop_ok(shop))
        return 0;
    put_header(out, WIRE_TYPE_SHOP);
    put16(out + 5, shop->shop);
    out[7] = shop->part;
    if (shop->count == 0)
        return WIRE_SHOP_SIZE;
    for (i = 0; i < shop->count; i++) {
        uint8_t *at = rows + (size_t)i * WIRE_SHOP_ROW_SIZE;

        at[0] = shop->rows[i].place;
        at[1] = shop->rows[i].flags;
        put16(at + 2, shop->rows[i].stock);
        put32(at + 4, (uint32_t)shop->rows[i].price);
    }
    return wire_item_add(out, room, WIRE_SHOP_SIZE, WIRE_SHOP_SIZE, WIRE_SHOP_ITEM_ROWS, rows, (size_t)shop->count * WIRE_SHOP_ROW_SIZE);
}

int wire_shop_read(const uint8_t *packet, size_t length, WireShop *shop)
{
    WireItems items;
    WireShop read;
    const uint8_t *rows;
    size_t size = 0;
    int i;

    memset(shop, 0, sizeof *shop);
    if (!packet_is(packet, length, WIRE_TYPE_SHOP, WIRE_SHOP_SIZE) || !wire_items_read(packet, length, WIRE_SHOP_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.shop = get16(packet + 5);
    read.part = packet[7];
    rows = wire_item_find(&items, WIRE_SHOP_ITEM_ROWS, &size);
    if (rows != NULL) {
        if (size == 0 || size % WIRE_SHOP_ROW_SIZE != 0 || size > sizeof read.rows / sizeof read.rows[0] * WIRE_SHOP_ROW_SIZE)
            return 0;
        read.count = (int)(size / WIRE_SHOP_ROW_SIZE);
    }
    for (i = 0; i < read.count; i++) {
        const uint8_t *at = rows + (size_t)i * WIRE_SHOP_ROW_SIZE;

        read.rows[i].place = at[0];
        read.rows[i].flags = at[1];
        read.rows[i].stock = get16(at + 2);
        read.rows[i].price = (int32_t)get32(at + 4);
    }
    if (!shop_ok(&read))
        return 0;
    *shop = read;
    return 1;
}

/* team: team (2), part (1). One item has the value of the part */

static int team_ok(const WireTeam *team)
{
    static const float none[2] = {0.0f, 0.0f};
    int i;

    if (team->team >= WIRE_TEAMS || team->part >= WIRE_TEAM_PARTS || (team->has_value != 0 && team->has_value != 1))
        return 0;
    for (i = 0; i < 2; i++)
        if (!(team->base[i] >= -WIRE_PLACE_MAX && team->base[i] <= WIRE_PLACE_MAX))
            return 0;
    if ((!team->has_value || team->part != WIRE_TEAM_BASE) && memcmp(team->base, none, sizeof none) != 0)
        return 0;
    return team->has_value && team->part == WIRE_TEAM_PRICE ? team->price >= 0 : team->price == 0;
}

size_t wire_team_write(uint8_t *out, size_t room, const WireTeam *team)
{
    uint8_t value[8];

    if (room < WIRE_TEAM_SIZE || !team_ok(team))
        return 0;
    put_header(out, WIRE_TYPE_TEAM);
    put16(out + 5, team->team);
    out[7] = team->part;
    if (!team->has_value)
        return WIRE_TEAM_SIZE;
    if (team->part == WIRE_TEAM_BASE) {
        put_floats(value, team->base, 2);
        return wire_item_add(out, room, WIRE_TEAM_SIZE, WIRE_TEAM_SIZE, WIRE_TEAM_ITEM_BASE, value, 8);
    }
    put32(value, (uint32_t)team->price);
    return wire_item_add(out, room, WIRE_TEAM_SIZE, WIRE_TEAM_SIZE, WIRE_TEAM_ITEM_PRICE, value, 4);
}

int wire_team_read(const uint8_t *packet, size_t length, WireTeam *team)
{
    WireItems items;
    WireTeam read;
    const uint8_t *base, *price;
    size_t base_size = 0, price_size = 0;

    memset(team, 0, sizeof *team);
    if (!packet_is(packet, length, WIRE_TYPE_TEAM, WIRE_TEAM_SIZE) || !wire_items_read(packet, length, WIRE_TEAM_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.team = get16(packet + 5);
    read.part = packet[7];
    base = wire_item_find(&items, WIRE_TEAM_ITEM_BASE, &base_size);
    price = wire_item_find(&items, WIRE_TEAM_ITEM_PRICE, &price_size);
    if ((base != NULL && (read.part != WIRE_TEAM_BASE || base_size != 8 || !get_floats(base, read.base, 2))) ||
        (price != NULL && (read.part != WIRE_TEAM_PRICE || price_size != 4)))
        return 0;
    if (price != NULL)
        read.price = (int32_t)get32(price);
    read.has_value = base != NULL || price != NULL;
    if (!team_ok(&read))
        return 0;
    *team = read;
    return 1;
}

/* entity state: entity (1), index (2), own states (4), states of the game (1) */

static int entity_state_ok(const WireEntityState *state)
{
    return (state->entity == WIRE_LOOK_ITEM || state->entity == WIRE_LOOK_OBJECT) && state->index < WIRE_LOOK_INDEX_MAX &&
           (state->game & ~WIRE_ENTITY_STATE_FLAGS) == 0;
}

size_t wire_entity_state_write(uint8_t *out, size_t room, const WireEntityState *state)
{
    if (room < WIRE_ENTITY_STATE_SIZE || !entity_state_ok(state))
        return 0;
    put_header(out, WIRE_TYPE_ENTITY_STATE);
    out[5] = state->entity;
    put16(out + 6, state->index);
    put32(out + 8, state->own);
    out[12] = state->game;
    return WIRE_ENTITY_STATE_SIZE;
}

int wire_entity_state_read(const uint8_t *packet, size_t length, WireEntityState *state)
{
    WireEntityState read;

    memset(state, 0, sizeof *state);
    if (!packet_is(packet, length, WIRE_TYPE_ENTITY_STATE, WIRE_ENTITY_STATE_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.entity = packet[5];
    read.index = get16(packet + 6);
    read.own = get32(packet + 8);
    read.game = packet[12];
    if (!entity_state_ok(&read))
        return 0;
    *state = read;
    return 1;
}

/* mission: slot (1), mission (2). The items have the rest */

static int mission_ok(const WireMission *m)
{
    static const WireMission empty = {0};
    int i;

    if (m->slot >= WIRE_MISSION_SLOTS)
        return 0;
    if (m->mission == WIRE_NO_MISSION) {
        WireMission rest = *m;

        rest.slot = 0;
        rest.mission = 0;
        return memcmp(&rest, &empty, sizeof rest) == 0;
    }
    if ((m->flags & ~WIRE_MISSION_FLAGS) != 0 || m->objective_count < 0 || m->objective_count > WIRE_MISSION_OBJECTIVES ||
        ((m->flags & WIRE_MISSION_HAS_END) == 0 && m->end != 0) || ((m->flags & WIRE_MISSION_HAS_PARTNER) == 0 && m->partner != 0) ||
        ((m->flags & WIRE_MISSION_HAS_ITEM) == 0 && m->item != 0) || m->reward > INT32_MAX || m->money > INT32_MAX || m->end > INT32_MAX)
        return 0;
    for (i = 0; i < m->objective_count; i++)
        if ((m->objectives[i].flags & ~WIRE_OBJECTIVE_FLAGS) != 0 || m->objectives[i].goal < 1 || m->objectives[i].goal > INT32_MAX ||
            m->objectives[i].progress > m->objectives[i].goal)
            return 0;
    return 1;
}

/* Add a text as an item. An empty text adds nothing. */
static size_t add_mission_text(uint8_t *out, size_t room, size_t length, uint8_t id, const char *text, size_t size)
{
    const size_t n = strnlen(text, size);

    if (length == 0 || n == 0)
        return length;
    return n < size ? wire_item_add(out, room, length, WIRE_MISSION_SIZE, id, text, n) : 0;
}

static int get_mission_text(const WireItems *items, uint8_t id, char *text, size_t size)
{
    size_t n = 0;
    const uint8_t *value = wire_item_find(items, id, &n);

    if (value == NULL)
        return 1;
    if (n == 0 || n >= size || memchr(value, 0, n) != NULL)
        return 0;
    memcpy(text, value, n);
    return 1;
}

size_t wire_mission_write(uint8_t *out, size_t room, const WireMission *m)
{
    uint8_t value[WIRE_MISSION_OBJECTIVES * WIRE_MISSION_OBJECTIVE_SIZE];
    size_t length = WIRE_MISSION_SIZE;
    int i;

    if (room < WIRE_MISSION_SIZE || !mission_ok(m))
        return 0;
    put_header(out, WIRE_TYPE_MISSION);
    out[5] = m->slot;
    put16(out + 6, m->mission);
    if (m->mission == WIRE_NO_MISSION)
        return length;
    value[0] = m->role;
    value[1] = m->flags;
    put16(value + 2, m->partner);
    put16(value + 4, m->item);
    put32(value + 6, m->reward);
    put32(value + 10, m->money);
    put32(value + 14, m->end);
    length = wire_item_add(out, room, length, WIRE_MISSION_SIZE, WIRE_MISSION_ITEM_DETAILS, value, WIRE_MISSION_DETAILS_SIZE);
    for (i = 0; i < m->objective_count; i++) {
        uint8_t *at = value + i * WIRE_MISSION_OBJECTIVE_SIZE;

        at[0] = m->objectives[i].flags;
        put32(at + 1, m->objectives[i].progress);
        put32(at + 5, m->objectives[i].goal);
    }
    if (length != 0 && m->objective_count > 0)
        length = wire_item_add(out, room, length, WIRE_MISSION_SIZE, WIRE_MISSION_ITEM_OBJECTIVES, value, (size_t)m->objective_count * WIRE_MISSION_OBJECTIVE_SIZE);
    length = add_mission_text(out, room, length, WIRE_ITEM_TEXT, m->location, sizeof m->location);
    length = add_mission_text(out, room, length, WIRE_MISSION_ITEM_DESTINATION, m->destination, sizeof m->destination);
    return add_mission_text(out, room, length, WIRE_MISSION_ITEM_DESCRIPTION, m->description, sizeof m->description);
}

int wire_mission_read(const uint8_t *packet, size_t length, WireMission *mission)
{
    WireItems items;
    WireMission read;
    const uint8_t *details, *objectives;
    size_t details_size = 0, size = 0;
    int i;

    memset(mission, 0, sizeof *mission);
    if (!packet_is(packet, length, WIRE_TYPE_MISSION, WIRE_MISSION_SIZE) || !wire_items_read(packet, length, WIRE_MISSION_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.slot = packet[5];
    read.mission = get16(packet + 6);
    details = wire_item_find(&items, WIRE_MISSION_ITEM_DETAILS, &details_size);
    objectives = wire_item_find(&items, WIRE_MISSION_ITEM_OBJECTIVES, &size);
    if ((details == NULL) != (read.mission == WIRE_NO_MISSION) || (details != NULL && details_size != WIRE_MISSION_DETAILS_SIZE) ||
        (objectives != NULL && (size == 0 || size % WIRE_MISSION_OBJECTIVE_SIZE != 0 || size > sizeof read.objectives / sizeof read.objectives[0] * WIRE_MISSION_OBJECTIVE_SIZE)))
        return 0;
    if (details != NULL) {
        read.role = details[0];
        read.flags = details[1];
        read.partner = get16(details + 2);
        read.item = get16(details + 4);
        read.reward = get32(details + 6);
        read.money = get32(details + 10);
        read.end = get32(details + 14);
    }
    read.objective_count = (int)(size / WIRE_MISSION_OBJECTIVE_SIZE);
    for (i = 0; i < read.objective_count; i++) {
        const uint8_t *at = objectives + i * WIRE_MISSION_OBJECTIVE_SIZE;

        read.objectives[i].flags = at[0];
        read.objectives[i].progress = get32(at + 1);
        read.objectives[i].goal = get32(at + 5);
    }
    if (!get_mission_text(&items, WIRE_ITEM_TEXT, read.location, sizeof read.location) ||
        !get_mission_text(&items, WIRE_MISSION_ITEM_DESTINATION, read.destination, sizeof read.destination) ||
        !get_mission_text(&items, WIRE_MISSION_ITEM_DESCRIPTION, read.description, sizeof read.description) || !mission_ok(&read))
        return 0;
    *mission = read;
    return 1;
}

/* status: slot (1), status (2), seconds (4) */

static int status_ok(const WireStatus *status)
{
    return status->seconds <= WIRE_STATUS_SECONDS_MAX && (status->status != 0 || status->seconds == 0);
}

size_t wire_status_write(uint8_t *out, size_t room, const WireStatus *status)
{
    if (room < WIRE_STATUS_SIZE || !status_ok(status))
        return 0;
    put_header(out, WIRE_TYPE_STATUS);
    out[5] = status->slot;
    put16(out + 6, status->status);
    put32(out + 8, status->seconds);
    return WIRE_STATUS_SIZE;
}

int wire_status_read(const uint8_t *packet, size_t length, WireStatus *status)
{
    WireStatus read;

    memset(status, 0, sizeof *status);
    if (!packet_is(packet, length, WIRE_TYPE_STATUS, WIRE_STATUS_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.slot = packet[5];
    read.status = get16(packet + 6);
    read.seconds = get32(packet + 8);
    if (!status_ok(&read))
        return 0;
    *status = read;
    return 1;
}

/* style: font (1), size (1), flags (2), alpha (1), box_alpha (1) */
#define WIRE_STYLE_BYTES 6

static int style_ok(const WireStyle *style)
{
    int has_box = (style->flags & WIRE_STYLE_BOX) != 0;
    int align = (style->flags >> WIRE_STYLE_ALIGN_SHIFT) & 3;

    return style->font < WIRE_STYLE_FONTS && style->size >= WIRE_STYLE_SIZE_MIN && style->size <= WIRE_STYLE_SIZE_MAX &&
           (style->flags & ~WIRE_STYLE_ALL) == 0 && align < 3 && style->alpha >= 1 &&
           (has_box ? style->box_alpha >= 1 : style->box_alpha == 0);
}

static void put_style(uint8_t *out, const WireStyle *style)
{
    out[0] = style->font;
    out[1] = style->size;
    put16(out + 2, style->flags);
    out[4] = style->alpha;
    out[5] = style->box_alpha;
}

static void get_style(const uint8_t *in, WireStyle *style)
{
    style->font = in[0];
    style->size = in[1];
    style->flags = get16(in + 2);
    style->alpha = in[4];
    style->box_alpha = in[5];
}

/* tag: kind (1), slot (2), index (2), tenths (2), place (12), color (3), style (6), near, far, cone, fade, hidden (5) */

static int tag_ok(const WireTag *tag)
{
    int by_entity = tag->kind >= WIRE_TAG_HUMAN && tag->kind <= WIRE_TAG_OBJECT;

    if (tag->kind >= WIRE_TAG_KIND_COUNT || tag->slot >= WIRE_TAG_SLOTS || !text_ok(tag->text, WIRE_TAG_TEXT_SIZE))
        return 0;
    if (tag->kind == WIRE_TAG_CLEAR) {
        WireStyle none;

        memset(&none, 0, sizeof none);
        return tag->index == 0 && tag->tenths == 0 && floats_zero(tag->place, 3) && bytes_zero(tag->color, 3) &&
               memcmp(&tag->style, &none, sizeof none) == 0 && tag->near_units == 0 && tag->far_units == 0 &&
               tag->cone == 0 && tag->fade == 0 && tag->hidden == 0 && tag->text[0] == 0;
    }
    if (tag->tenths < 1 || tag->tenths > WIRE_SCENE_TENTHS_MAX || tag->text[0] == 0 || !style_ok(&tag->style) ||
        tag->cone > WIRE_TAG_CONE_MAX || tag->fade > WIRE_TAG_FADE_MAX || tag->hidden > 1)
        return 0;
    /* A tag has no screen place, so no align bits. The distance range must have room. */
    if ((tag->style.flags >> WIRE_STYLE_ALIGN_SHIFT) != 0 ||
        (tag->far_units != 0 && (unsigned)tag->near_units >= (unsigned)tag->far_units * 2u))
        return 0;
    /* An entity tag has no place, and a place tag has no entity. */
    if (by_entity)
        return tag->index < WIRE_LOOK_INDEX_MAX && floats_zero(tag->place, 3);
    return tag->index == 0 && floats_within(tag->place, 3, WIRE_PLACE_MAX);
}

size_t wire_tag_write(uint8_t *out, size_t room, const WireTag *tag)
{
    if (room < WIRE_TAG_SIZE || !tag_ok(tag))
        return 0;
    put_header(out, WIRE_TYPE_TAG);
    out[5] = tag->kind;
    put16(out + 6, tag->slot);
    put16(out + 8, tag->index);
    put16(out + 10, tag->tenths);
    put_floats(out + 12, tag->place, 3);
    memcpy(out + 24, tag->color, 3);
    put_style(out + 27, &tag->style);
    out[33] = tag->near_units;
    out[34] = tag->far_units;
    out[35] = tag->cone;
    out[36] = tag->fade;
    out[37] = tag->hidden;
    return add_text(out, room, WIRE_TAG_SIZE, tag->text);
}

int wire_tag_read(const uint8_t *packet, size_t length, WireTag *tag)
{
    WireTag read;

    memset(tag, 0, sizeof *tag);
    if (!packet_is(packet, length, WIRE_TYPE_TAG, WIRE_TAG_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.kind = packet[5];
    read.slot = get16(packet + 6);
    read.index = get16(packet + 8);
    read.tenths = get16(packet + 10);
    memcpy(read.color, packet + 24, 3);
    get_style(packet + 27, &read.style);
    read.near_units = packet[33];
    read.far_units = packet[34];
    read.cone = packet[35];
    read.fade = packet[36];
    read.hidden = packet[37];
    if (!get_floats(packet + 12, read.place, 3) || !get_text(packet, length, WIRE_TAG_SIZE, read.text, sizeof read.text) || !tag_ok(&read))
        return 0;
    *tag = read;
    return 1;
}

/* tag show: first (2), count (2), hidden (1) */

static int tag_show_ok(const WireTagShow *show)
{
    return show->count >= 1 && show->count <= WIRE_TAG_SLOTS && show->first < WIRE_TAG_SLOTS &&
           (unsigned)show->first + show->count <= WIRE_TAG_SLOTS && show->hidden <= 1;
}

size_t wire_tag_show_write(uint8_t *out, size_t room, const WireTagShow *show)
{
    if (room < WIRE_TAG_SHOW_SIZE || !tag_show_ok(show))
        return 0;
    put_header(out, WIRE_TYPE_TAG_SHOW);
    put16(out + 5, show->first);
    put16(out + 7, show->count);
    out[9] = show->hidden;
    return WIRE_TAG_SHOW_SIZE;
}

int wire_tag_show_read(const uint8_t *packet, size_t length, WireTagShow *show)
{
    WireTagShow read;

    memset(show, 0, sizeof *show);
    if (!packet_is(packet, length, WIRE_TYPE_TAG_SHOW, WIRE_TAG_SHOW_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.first = get16(packet + 5);
    read.count = get16(packet + 7);
    read.hidden = packet[9];
    if (!tag_show_ok(&read))
        return 0;
    *show = read;
    return 1;
}

/* appearance core: entity (1), index (2), body (1), skin (1). Items: parts (id 1, u32), scale (id 2, u8). */

static int appearance_ok(const WireAppearance *a)
{
    return a->entity >= WIRE_LOOK_HUMAN && a->entity < WIRE_LOOK_ENTITY_COUNT && a->index < WIRE_LOOK_INDEX_MAX &&
           (a->body <= WIRE_APPEARANCE_BODIES || (a->body == WIRE_APPEARANCE_BODY_GAME && a->skin == 0 && !a->has_parts && a->scale == 0)) &&
           a->skin < WIRE_APPEARANCE_SKINS && a->has_parts <= 1 &&
           (a->has_parts || a->parts == 0) &&
           (a->scale == 0 || (a->scale >= WIRE_APPEARANCE_SCALE_MIN && a->scale <= WIRE_APPEARANCE_SCALE_MAX)) &&
           (a->model == 0 || (a->model >= ASSET_MODEL_FIRST && a->model < ASSET_MODEL_TABLE)) &&
           (a->texture == 0 || (a->texture >= ASSET_TEXTURE_FIRST && a->texture < ASSET_TEXTURE_END)) &&
           /* The model of a human is built from its skeleton, so a human gets a texture only. */
           !(a->entity == WIRE_LOOK_HUMAN && a->model != 0);
}

size_t wire_appearance_write(uint8_t *out, size_t room, const WireAppearance *a)
{
    size_t length = WIRE_APPEARANCE_SIZE;

    if (room < WIRE_APPEARANCE_SIZE || !appearance_ok(a))
        return 0;
    put_header(out, WIRE_TYPE_APPEARANCE);
    out[5] = a->entity;
    put16(out + 6, a->index);
    out[8] = a->body;
    out[9] = a->skin;
    if (a->has_parts) {
        uint8_t mask[4];

        put32(mask, a->parts);
        length = wire_item_add(out, room, length, WIRE_APPEARANCE_SIZE, WIRE_APPEARANCE_ITEM_PARTS, mask, 4);
    }
    if (length != 0 && a->scale != 0)
        length = wire_item_add(out, room, length, WIRE_APPEARANCE_SIZE, WIRE_APPEARANCE_ITEM_SCALE, &a->scale, 1);
    if (length != 0 && a->model != 0) {
        uint8_t number[2];

        put16(number, a->model);
        length = wire_item_add(out, room, length, WIRE_APPEARANCE_SIZE, WIRE_APPEARANCE_ITEM_MODEL, number, 2);
    }
    if (length != 0 && a->texture != 0) {
        uint8_t number[2];

        put16(number, a->texture);
        length = wire_item_add(out, room, length, WIRE_APPEARANCE_SIZE, WIRE_APPEARANCE_ITEM_TEXTURE, number, 2);
    }
    return length;
}

int wire_appearance_read(const uint8_t *packet, size_t length, WireAppearance *appearance)
{
    WireAppearance read;
    WireItems items;
    const uint8_t *value;
    size_t size;

    memset(appearance, 0, sizeof *appearance);
    if (!packet_is(packet, length, WIRE_TYPE_APPEARANCE, WIRE_APPEARANCE_SIZE) ||
        !wire_items_read(packet, length, WIRE_APPEARANCE_SIZE, &items))
        return 0;
    memset(&read, 0, sizeof read);
    read.entity = packet[5];
    read.index = get16(packet + 6);
    read.body = packet[8];
    read.skin = packet[9];
    value = wire_item_find(&items, WIRE_APPEARANCE_ITEM_PARTS, &size);
    if (value != NULL) {
        if (size != 4)
            return 0;
        read.has_parts = 1;
        read.parts = get32(value);
    }
    value = wire_item_find(&items, WIRE_APPEARANCE_ITEM_SCALE, &size);
    if (value != NULL) {
        if (size != 1)
            return 0;
        read.scale = value[0];
        /* An item that says "no scale" is not canonical: the writer leaves the item out. */
        if (read.scale == 0)
            return 0;
    }
    value = wire_item_find(&items, WIRE_APPEARANCE_ITEM_MODEL, &size);
    if (value != NULL) {
        if (size != 2)
            return 0;
        read.model = get16(value);
        if (read.model == 0)
            return 0;
    }
    value = wire_item_find(&items, WIRE_APPEARANCE_ITEM_TEXTURE, &size);
    if (value != NULL) {
        if (size != 2)
            return 0;
        read.texture = get16(value);
        if (read.texture == 0)
            return 0;
    }
    if (!appearance_ok(&read))
        return 0;
    *appearance = read;
    return 1;
}

/* text: kind (1), tenths (2), color (3), style (6) */

static int text_message_ok(const WireText *message)
{
    WireStyle none;

    if (message->kind >= WIRE_TEXT_KIND_COUNT || !text_ok(message->text, WIRE_TEXT_TEXT_SIZE))
        return 0;
    if (message->kind == WIRE_TEXT_CLEAR) {
        memset(&none, 0, sizeof none);
        return message->tenths == 0 && bytes_zero(message->color, 3) && memcmp(&message->style, &none, sizeof none) == 0 &&
               message->text[0] == 0;
    }
    return message->tenths >= 1 && message->tenths <= WIRE_TEXT_TENTHS_MAX && message->text[0] != 0 &&
           style_ok(&message->style);
}

size_t wire_text_write(uint8_t *out, size_t room, const WireText *message)
{
    if (room < WIRE_TEXT_SIZE || !text_message_ok(message))
        return 0;
    put_header(out, WIRE_TYPE_TEXT);
    out[5] = message->kind;
    put16(out + 6, message->tenths);
    memcpy(out + 8, message->color, 3);
    put_style(out + 11, &message->style);
    return add_text(out, room, WIRE_TEXT_SIZE, message->text);
}

int wire_text_read(const uint8_t *packet, size_t length, WireText *message)
{
    WireText read;

    memset(message, 0, sizeof *message);
    if (!packet_is(packet, length, WIRE_TYPE_TEXT, WIRE_TEXT_SIZE))
        return 0;
    memset(&read, 0, sizeof read);
    read.kind = packet[5];
    read.tenths = get16(packet + 6);
    memcpy(read.color, packet + 8, 3);
    get_style(packet + 11, &read.style);
    if (!get_text(packet, length, WIRE_TEXT_SIZE, read.text, sizeof read.text) || !text_message_ok(&read))
        return 0;
    *message = read;
    return 1;
}
