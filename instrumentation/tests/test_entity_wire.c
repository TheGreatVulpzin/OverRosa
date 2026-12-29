/* The state packet of the server and the reader of the client, with items, objects and a vehicle of a human at the top of the
 * wide tables. The writer and the reader both come from the native build, so a field of one width on one side and another
 * width on the other side shows here as a wrong value. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "humans.h"
#include "items.h"
#include "objects.h"
#include "player.h"
#include "sr_os.h"
#include "../../src/net/packet.h"
#include "../../src/net/server.h"
#include "../../src/net/events.h"
#include "team_records.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static int near_value(float a, float b)
{
    return fabsf(a - b) < 0.25f;
}

static void identity(vec3 rot[3])
{
    memset(rot, 0, 3 * sizeof(vec3));
    rot[0].x = 1.0f;
    rot[1].y = 1.0f;
    rot[2].z = 1.0f;
}

static void clear_world(void)
{
    int i;

    memset(sr_items, 0, sizeof(Item) * SR_ITEM_CAPACITY);
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        sr_objects[i].active = 0;
    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        sr_humans[i].active = 0;
}

/* Hand the bytes that the writer made to the reader. */
static void deliver(void)
{
    BsdSocket *bs = &sr_bsdsocket;
    int size = bs->send_size + (bs->send_bit > 0 ? 1 : 0);

    memcpy(bs->recv_buf, bs->send_buf, (size_t)size);
    bs->recv_size = size;
    bs->recv_pos = 0;
    bs->recv_bit = 0;
}

static void start_packet(void)
{
    sr_bsdsocket.send_size = 0;
    sr_bsdsocket.send_bit = 0;
}

/* One entity of each kind at the given indexes. The human sits in the object. */
static void place(int item, int object, int human, float x)
{
    vec3 rot[3];
    int b;

    identity(rot);
    sr_items[item].active = 1;
    sr_items[item].type = 0;
    sr_items[item].parent_human = -1;
    sr_items[item].parent_item = -1;
    sr_items[item].pos.x = x;
    sr_items[item].pos.y = 10.0f;
    sr_items[item].pos.z = 20.0f;
    memcpy(sr_items[item].rot, rot, sizeof rot);
    sr_objects[object].active = 1;
    sr_objects[object].state = 0;
    sr_objects[object].pos.x = x + 1.0f;
    sr_objects[object].pos.y = 10.0f;
    sr_objects[object].pos.z = 21.0f;
    memcpy(sr_objects[object].rot, rot, sizeof rot);
    sr_humans[human].active = 1;
    sr_humans[human].vehicle_id = object;
    sr_humans[human].vehicle_seat = 1;
    sr_humans[human].health = 90;
    sr_humans[human].pos.x = x;
    sr_humans[human].pos.y = 10.0f;
    sr_humans[human].pos.z = 20.0f;
    for (b = 0; b < 15; b++) {
        sr_humans[human].bones[b].pos = sr_humans[human].pos;
        memcpy(sr_humans[human].bones[b].rot, rot, sizeof rot);
    }
}

/* Write the state, read it back and compare. Returns 1 when the entities came back. */
static int round_trip(const char *name, int wide, int item, int object, int human)
{
    Connection *c = &sr_connections[0];
    int seq, found = 0;
    float x = 100.0f;

    sr_wide_items = wide;
    for (seq = 0; seq < 32 && !found; seq++) {
        clear_world();
        place(item, object, human, x);
        memset(c, 0, sizeof *c);
        c->player_id = -1;
        c->camera_pos.x = x;
        c->camera_pos.y = 10.0f;
        c->camera_pos.z = 20.0f;
        c->event_ack = (int)sr_numofevents;
        c->sequence = (uint32_t)seq;
        start_packet();
        packobjectpacket(0, -1);
        deliver();
        sr_items[item].pos.x = 0.0f;
        sr_objects[object].pos.x = 0.0f;
        sr_humans[human].vehicle_id = -1;
        unpackobjectpacket();
        found = near_value(sr_items[item].pos.x, x);
    }
    check(name, found);
    {
        char label[96];

        snprintf(label, sizeof label, "%s: the object", name);
        check(label, near_value(sr_objects[object].pos.x, x + 1.0f));
        snprintf(label, sizeof label, "%s: the vehicle of the human", name);
        check(label, sr_humans[human].vehicle_id == object);
    }
    return found;
}

/* A packet with an index that the table does not hold must stop the reader and change nothing. */
static void hostile(const char *name, int wide, uint32_t item_id, uint32_t bits)
{
    uint32_t zero = 0, one = 1, id = item_id;
    uint32_t junk = 0xffffffffu;
    int i;

    clear_world();
    sr_wide_items = wide;
    start_packet();
    pbitwrite(&zero, 8);   /* no humans */
    pbitwrite(&zero, 8);   /* no objects */
    pbitwrite(&one, 8);    /* one item */
    pbitwrite(&id, bits);
    for (i = 0; i < 20; i++)
        pbitwrite(&junk, 32);
    deliver();
    unpackobjectpacket();
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active || sr_items[i].pos.x != 0.0f) {
            check(name, 0);
            return;
        }
    check(name, 1);
}

/* More items near the camera than a packet holds: no packet passes the limit and every item goes out in a few packets. */
static void many_items(void)
{
    Connection *c = &sr_connections[0];
    static unsigned char seen[SR_ITEM_CAPACITY];
    const int count = 600;
    int i, seq, biggest = 0, covered = 0;

    clear_world();
    memset(seen, 0, sizeof seen);
    for (i = 0; i < count; i++) {
        sr_items[i * 5].active = 1;
        sr_items[i * 5].parent_human = -1;
        sr_items[i * 5].parent_item = -1;
        sr_items[i * 5].pos.x = 100.0f + (float)(i % 20) * 0.5f;
        sr_items[i * 5].pos.y = 10.0f;
        sr_items[i * 5].pos.z = 20.0f + (float)(i / 20) * 0.5f;
        identity(sr_items[i * 5].rot);
    }
    sr_wide_items = 1;
    for (seq = 0; seq < 400; seq++) {
        memset(c, 0, sizeof *c);
        c->player_id = -1;
        c->camera_pos.x = 100.0f;
        c->camera_pos.y = 10.0f;
        c->camera_pos.z = 20.0f;
        c->event_ack = (int)sr_numofevents;
        c->sequence = (uint32_t)seq;
        start_packet();
        packobjectpacket(0, -1);
        if (sr_objectpacket.num_items > biggest)
            biggest = sr_objectpacket.num_items;
        for (i = 0; i < sr_objectpacket.num_items; i++)
            seen[sr_objectpacket.items[i]] = 1;
    }
    for (i = 0; i < count; i++)
        covered += seen[i * 5];
    check("many items: a packet holds at most 80 items", biggest <= 80);
    check("many items: a packet is not empty", biggest > 0);
    check("many items: every item goes out", covered == count);
}

/* A parked object that competes with moving objects at the same distance. The original peer gets it as often as the others.
 * A wide peer gets it less often, because its score grows 1 packet in 32, so the moving objects use the places. */
static void parked_object(void)
{
    Connection *c = &sr_connections[0];
    int wide, seq, i, sent[2] = {0, 0};

    for (wide = 0; wide < 2; wide++) {
        clear_world();
        memset(c, 0, sizeof *c);
        c->player_id = -1;
        c->camera_pos.x = 100.0f;
        c->camera_pos.y = 10.0f;
        c->camera_pos.z = 20.0f;
        for (i = 0; i < 31; i++) {
            Object *ob = &sr_objects[i];

            ob->active = 1;
            ob->state = 0;
            ob->driver = -1;
            ob->pos.x = 130.0f;
            ob->pos.y = 10.0f;
            ob->pos.z = 20.0f;
            ob->vel.x = i == 0 ? 0.0f : 0.5f;
            ob->vel.y = 0.0f;
            ob->vel.z = 0.0f;
            identity(ob->rot);
        }
        sr_wide_items = wide;
        for (seq = 0; seq < 96; seq++) {
            int k;

            c->event_ack = (int)sr_numofevents;
            start_packet();
            packobjectpacket(0, -1);
            for (k = 0; k < sr_objectpacket.num_objects; k++)
                if (sr_objectpacket.objects[k].id == 0)
                    sent[wide]++;
        }
    }
    check("parked object: an original peer gets it like the others", sent[0] > 30);
    check("parked object: a wide peer gets it less often", sent[1] >= 1 && sent[1] < sent[0]);
}

/* Event 7 with a team of a mod: a wide peer reads the number, and a peer of the original game reads a player with no team. */
static void player_event(void)
{
    static const int teams[4] = {-1, 4, 62, TEAM_NUMBERS - 1};
    int i, wide;

    sr_players[5].active = 1;
    sr_players[5].human_id = -1;
    for (wide = 0; wide < 2; wide++)
        for (i = 0; i < 4; i++) {
            const int number = (int)sr_numofevents, expected = !wide && teams[i] > TEAM_NONE ? TEAM_NONE : teams[i];
            const Event *back = &sr_events[number];
            char name[64];

            sr_players[5].team = teams[i];
            createevent_updateplayer(5);
            sr_wide_items = wide;
            start_packet();
            packevent(number, 0);
            deliver();
            memset(&sr_events[number], 0, sizeof(Event));
            unpackevent(number);
            snprintf(name, sizeof name, "the team %d of a player, wide %d", teams[i], wide);
            check(name, back->type == 7 && (back->param & 0xff) == 5 && ((back->param >> 9) & 1) == 1 && (back->param >> 10) - 1 == expected && back->attach_type == -1);
        }
    /* The original client has no doors of such a team. */
    sr_events[0].type = 10;
    sr_events[0].tick = sr_game_ticks;
    sr_events[0].param = 200;
    sr_events[0].attach_type = 1;
    for (wide = 0; wide < 2; wide++) {
        uint32_t type = 0;

        sr_wide_items = wide;
        start_packet();
        packevent(0, 0);
        deliver();
        pbitread(&type, 6);
        check(wide ? "a wide peer gets the door" : "an original peer gets no door", (type == 10) == wide);
    }
}

int main(void)
{
    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    sr_numofconnections = 1;

    /* The vehicle of a human has 8 bits in the original game, not the 10 of an index (docs/protocol.md). A peer of the original
     * game would lose the sync on the first packet with a human otherwise. */
    sr_wide_items = 0;
    check("vehicle of a human: 8 bits for the original game", wire_vehicle_bits() == 8);
    sr_wide_items = 1;
    check("vehicle of a human: 12 bits between two peers of version 2", wire_vehicle_bits() == 12);
    sr_wide_items = 0;
    round_trip("original peer, low indexes", 0, 500, 100, 60);
    round_trip("wide peer, low indexes", 1, 500, 700, 300);
    round_trip("wide peer, high item", 1, SR_ITEM_CAPACITY - 1, 700, 300);
    round_trip("wide peer, high object and vehicle", 1, 500, SR_OBJECT_CAPACITY - 1, 300);
    round_trip("wide peer, high human", 1, 500, 700, SR_HUMAN_CAPACITY - 1);
    round_trip("wide peer, every index high", 1, SR_ITEM_CAPACITY - 1, SR_OBJECT_CAPACITY - 1, SR_HUMAN_CAPACITY - 1);

    many_items();
    parked_object();
    player_event();
    hostile("wide reader stops at an item over the table", 1, (1u << 12) - 1, 12);

    if (failures == 0)
        puts("entity wire tests passed");
    return failures == 0 ? 0 : 1;
}
