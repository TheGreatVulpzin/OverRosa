/* The screens of the OverRosa join. See overrosa_join.h and docs/consent-screen.md. */
#include "menu/overrosa_join.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_core.h"
#include "client.h"
#include "menu/items.h"
#include "overrosa/asset_cache.h"
#include "overrosa/cache_disk.h"
#include "overrosa/fetch_winsock.h"
#include "overrosa/offer_memory.h"
#include "packet.h"
#include "render/draw2d.h"
#include "render/text.h"
#include "setup/asset_reload.h"
#include "setup/world_reload.h"
#include "sr_runtime.h"
#include "sr_version.h"
#include "system_libs.h"
#include "textures/loaders.h"
#include "wire.h"

#define KEY_ESCAPE 0x29
#define OPTION_KEY 1
#define OPTION_TOGGLE 10
#define OPTION_DISABLED 20

int cl_overrosa_enabled = 1;

enum {
    /* The texture of the image of the server: the last slot of the table. */
    ICON_TEXTURE = 4095,
    ICON_SIZE = 128,
    GL_CLAMP_TO_EDGE_VALUE = 0x812f,
    GL_LINEAR_VALUE = 0x2601,
    NO_BITMAP_VALUE = -1
};

/* The numbers of the items, in the order that overrosa_join_items makes them. Item 0 is empty: the
 * connect loop ends when item 0 is pressed, and these screens end it by themselves. */
enum { ITEM_CANCEL = 1, ITEM_JOIN = 2, ITEM_NO_OPTIONAL = 3, ITEM_REMEMBER = 4, ITEM_SCROLL_UP = 5, ITEM_SCROLL_DOWN = 6, ITEM_FIRST_ROW = 7 };

/* ---- helpers ---- */

void overrosa_size_text(uint64_t bytes, char *out, size_t size)
{
    if (bytes < 1024)
        snprintf(out, size, "%u B", (unsigned)bytes);
    else if (bytes < 1024 * 1024)
        snprintf(out, size, "%u KB", (unsigned)((bytes + 1023) / 1024));
    else
        snprintf(out, size, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
}

/* Text from a server goes to the screen only as plain printable characters. */
void overrosa_safe_text(const char *in, char *out, size_t size)
{
    size_t used = 0;

    if (size == 0)
        return;
    for (; *in != 0 && used + 1 < size; in++) {
        unsigned char c = (unsigned char)*in;

        out[used++] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
    out[used] = 0;
}

/* Cut a text into lines of at most "width" characters, at spaces when it can. Return the number of lines. */
int overrosa_wrap(const char *text, int width, char lines[][96], int max_lines)
{
    int count = 0;
    size_t length = strlen(text), at = 0;

    if (width < 8 || width > 90)
        width = 56;
    while (at < length && count < max_lines) {
        size_t take = length - at, back;

        while (at < length && text[at] == ' ')
            at++;
        take = length - at;
        if (take == 0)
            break;
        if (take > (size_t)width) {
            take = (size_t)width;
            for (back = take; back > 0 && text[at + back] != ' '; back--)
                ;
            if (back > 0)
                take = back;
        }
        memcpy(lines[count], text + at, take);
        lines[count][take] = 0;
        count++;
        at += take;
    }
    return count;
}

static void write_text(const char *text, float x, float y, float size, unsigned flags, float shade)
{
    drawtext("/s", x, y, size, flags, shade, shade, shade, 1.0f, text);
}

/* ---- the connection to the server ---- */

static void send_to_server(void *context, const void *data, size_t length)
{
    (void)context;
    /* The game adds its own 4 bytes of identity to each packet. The wire code made them too. */
    resetsendpacket();
    cs_pwrite((const uint8_t *)data + 4, 1, (int)length - 4);
    sendpacket(sr_data_server.address, (uint16_t)sr_data_server.port);
}

static void nap(void *context, unsigned ms)
{
    (void)context;
    SDL_Delay(ms);
}

static int from_server(const BsdSocket *bs)
{
    uint32_t ip = ((uint32_t)bs->addr[4] << 24) | ((uint32_t)bs->addr[5] << 16) | ((uint32_t)bs->addr[6] << 8) | bs->addr[7];
    unsigned port = ((unsigned)bs->addr[2] << 8) | bs->addr[3];

    return ip == (uint32_t)sr_data_server.address && port == (unsigned)(uint16_t)sr_data_server.port;
}

void overrosa_join_begin(OverRosaJoin *j)
{
    static char client_name[33];
    JoinHooks hooks;
    char host[32];
    uint32_t ip = (uint32_t)sr_data_server.address;
    int i;

    memset(j, 0, sizeof *j);
    snprintf(host, sizeof host, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    snprintf(client_name, sizeof client_name, "overrosa %s", SR_VERSION_TEXT);
    memset(&hooks, 0, sizeof hooks);
    hooks.send_udp = send_to_server;
    hooks.sleep_ms = nap;
    hooks.fetch_io = fetch_winsock_io();
    hooks.client_name = client_name;
    hooks.client_version[1] = 1;
    hooks.can_load_maps = 1;
    hooks.limits = offer_default_limits();
    cache_init(cache_disk_fs(), ASSET_CACHE_ROOT, CACHE_DEFAULT_LIMIT);
    offer_memory_init(cache_disk_fs(), OFFER_MEMORY_PATH);
    j->started = hooks.fetch_io != NULL && join_flow_start(&j->flow, &hooks, host, cl_overrosa_enabled != 0);
    snprintf(j->server_name, sizeof j->server_name, "%s", host);
    for (i = 0; i < cl_data_join_server_count; i++)
        if (cl_data_join_servers[i].address == sr_data_server.address && cl_data_join_servers[i].port == sr_data_server.port &&
            cl_data_join_servers[i].name[0] != 0) {
            char name[33];

            memcpy(name, cl_data_join_servers[i].name, 32);
            name[32] = 0;
            overrosa_safe_text(name, j->server_name, sizeof j->server_name);
            break;
        }
}

/* Load the files of the game again after the session layer changed. */
static void reload_files(void)
{
    asset_reload_changed();
    world_reload_changed();
}

void overrosa_join_end(OverRosaJoin *j)
{
    int had_session;

    if (!j->started)
        return;
    if (join_task_running(j->task))
        join_task_cancel(j->task);
    join_task_free(j->task);
    j->task = NULL;
    had_session = j->session_started || asset_core_session_active();
    join_flow_end(&j->flow);
    if (had_session)
        reload_files();
    j->started = 0;
    j->session_started = 0;
}

int overrosa_join_packet(OverRosaJoin *j)
{
    BsdSocket *bs = &sr_bsdsocket;
    int type;

    if (!j->started)
        return 0;
    type = wire_type(bs->recv_buf, (size_t)bs->recv_size);
    if (type != WIRE_TYPE_RING && type != WIRE_TYPE_ANSWER)
        return 0;
    /* While the thread runs, it owns the flow. A ring that comes now is used up and ignored. */
    if (join_task_running(j->task))
        return 1;
    return join_flow_packet(&j->flow, from_server(bs), bs->recv_buf, (size_t)bs->recv_size);
}

void overrosa_join_game_reply(OverRosaJoin *j)
{
    if (j->started && !join_task_running(j->task))
        join_flow_game_reply(&j->flow);
}

int overrosa_join_owns_screen(const OverRosaJoin *j)
{
    return j->started && j->phase != OR_PHASE_IDLE && j->phase != OR_PHASE_DONE;
}

int overrosa_join_allows_join(const OverRosaJoin *j)
{
    if (!j->started)
        return 1;
    if (overrosa_join_owns_screen(j) || join_task_running(j->task))
        return 0;
    return join_flow_join_allowed(&j->flow);
}

/* ---- the image of the server ---- */

static int png_ok(const unsigned char *data, size_t size)
{
    static const unsigned char signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    unsigned width, height;

    if (size < 33 || memcmp(data, signature, 8) != 0 || memcmp(data + 12, "IHDR", 4) != 0)
        return 0;
    width = ((unsigned)data[16] << 24) | ((unsigned)data[17] << 16) | ((unsigned)data[18] << 8) | data[19];
    height = ((unsigned)data[20] << 24) | ((unsigned)data[21] << 16) | ((unsigned)data[22] << 8) | data[23];
    return width >= 1 && width <= 256 && height >= 1 && height <= 256;
}

static void load_icon(OverRosaJoin *j)
{
    char path[300];
    unsigned char *data;
    size_t size = 0;

    j->icon_loaded = 0;
    if (!join_flow_icon_path(&j->flow, path, sizeof path))
        return;
    data = cache_disk_fs()->read(NULL, path, OFFER_ICON_MAX, &size);
    if (data == NULL)
        return;
    /* The file came from a server: only a small PNG goes to the image loader. */
    if (png_ok(data, size) &&
        loadtexture2(ICON_TEXTURE, path, 0, GL_CLAMP_TO_EDGE_VALUE, GL_CLAMP_TO_EDGE_VALUE, GL_LINEAR_VALUE, GL_LINEAR_VALUE))
        j->icon_loaded = 1;
    free(data);
}

/* ---- the phases ---- */

/* Start a task. An old task that has ended is freed first. */
static int start_task(OverRosaJoin *j, JoinTaskKind kind, const SessionChoice *choice)
{
    join_task_free(j->task);
    j->task = join_task_start(&j->flow, kind, choice);
    return j->task != NULL;
}

static void start_download(OverRosaJoin *j)
{
    j->canceled_by_player = 0;
    if (start_task(j, JOIN_TASK_DOWNLOAD, &j->choice)) {
        j->phase = OR_PHASE_DOWNLOAD;
    } else {
        join_flow_abort(&j->flow, "The game could not start the download.");
        j->phase = OR_PHASE_FAILED;
    }
}

static void begin_consent(OverRosaJoin *j)
{
    SessionChoice remembered;
    int m;

    offer_memory_key(&j->flow.offer, j->offer_key);
    if (offer_memory_find(&j->flow.offer, j->offer_key, &remembered)) {
        /* The player accepted this exact offer before. */
        j->choice = remembered;
        start_download(j);
        return;
    }
    for (m = 0; m < 8; m++)
        j->take[m] = m < j->flow.offer.mod_count;
    j->remember = 0;
    load_icon(j);
    j->phase = OR_PHASE_CONSENT;
}

/* The player canceled: join with the default files when no mod is required, else leave. */
static void cancel_rule(OverRosaJoin *j)
{
    if (join_flow_continue_without_files(&j->flow))
        j->phase = OR_PHASE_DONE;
    else
        j->leave = 1;
}

static void finish_download(OverRosaJoin *j)
{
    join_task_wait(j->task);
    if (j->flow.files_ready) {
        if (join_flow_activate(&j->flow) == JOIN_READY) {
            j->session_started = 1;
            reload_files();
            if (world_reload_changed() < 0) {
                /* The lists of blocks or materials of the server do not fit the ones that this client made. */
                join_flow_abort(&j->flow, "The map of this server does not fit this client.");
                j->session_started = 0;
                reload_files();
                j->phase = OR_PHASE_FAILED;
                return;
            }
            if (j->remember)
                offer_memory_store(j->offer_key, &j->choice, j->flow.offer.mod_count);
            j->phase = OR_PHASE_DONE;
            return;
        }
        j->phase = OR_PHASE_DL_FAILED;
        return;
    }
    if (j->canceled_by_player)
        cancel_rule(j);
    else
        j->phase = OR_PHASE_DL_FAILED;
}

static int pressed(int item)
{
    return item < cl_data_menu_item_count && cl_data_menu_items[item].pressed != 0;
}

int overrosa_join_update(OverRosaJoin *j)
{
    if (!j->started)
        return 0;
    if (join_task_running(j->task))
        join_task_pump(j->task);
    switch (j->phase) {
    case OR_PHASE_IDLE:
        if (j->flow.state == JOIN_ANSWERED && !join_task_running(j->task)) {
            if (start_task(j, JOIN_TASK_OFFER, NULL))
                j->phase = OR_PHASE_OFFER;
            else
                join_flow_abort(&j->flow, "The game could not start the request.");
        }
        break;
    case OR_PHASE_OFFER:
        if (join_task_running(j->task)) {
            if (pressed(ITEM_CANCEL)) {
                join_task_cancel(j->task);
                join_task_wait(j->task);
                j->leave = 1;
            }
            break;
        }
        join_task_wait(j->task);
        if (j->flow.state == JOIN_CONSENT)
            begin_consent(j);
        else if (j->flow.state == JOIN_INCOMPATIBLE)
            j->phase = OR_PHASE_INCOMPATIBLE;
        else if (j->flow.state == JOIN_FAILED)
            j->phase = OR_PHASE_FAILED;
        else
            j->phase = OR_PHASE_DONE; /* JOIN_NONE: the server has nothing for this client */
        break;
    case OR_PHASE_CONSENT:
        if (pressed(ITEM_SCROLL_UP) && j->scroll > 0)
            j->scroll--;
        if (pressed(ITEM_SCROLL_DOWN) && j->scroll < j->flow.offer.mod_count - 6)
            j->scroll++;
        if (pressed(ITEM_CANCEL)) {
            j->leave = 1;
        } else if (pressed(ITEM_JOIN) || pressed(ITEM_NO_OPTIONAL)) {
            int m, only_required = pressed(ITEM_NO_OPTIONAL);

            memset(&j->choice, 0, sizeof j->choice);
            for (m = 0; m < j->flow.offer.mod_count; m++)
                j->choice.take[m] = j->flow.offer.mods[m].required || (!only_required && j->take[m]);
            start_download(j);
        }
        break;
    case OR_PHASE_DOWNLOAD:
        if (join_task_running(j->task)) {
            if (pressed(ITEM_CANCEL)) {
                j->canceled_by_player = 1;
                join_task_cancel(j->task);
            }
            break;
        }
        finish_download(j);
        break;
    case OR_PHASE_DL_FAILED:
        if (pressed(ITEM_CANCEL))
            cancel_rule(j);
        else if (pressed(ITEM_JOIN))
            start_download(j);
        break;
    case OR_PHASE_INCOMPATIBLE:
    case OR_PHASE_FAILED:
        if (pressed(ITEM_CANCEL))
            j->leave = 1;
        break;
    case OR_PHASE_DONE:
        break;
    }
    return j->leave;
}

/* ---- the layout (a screen of 1024 by 640) ---- */

/* Every panel has the same margins: from the column 24 to the column 1000. */
enum {
    MARGIN_LEFT = 24, MARGIN_RIGHT = 1000, FULL_WIDTH = MARGIN_RIGHT - MARGIN_LEFT,
    TABLE_X = MARGIN_LEFT, TABLE_Y = 202, TABLE_WIDTH = 632, TABLE_ROWS = 6, ROW_HEIGHT = 28, TABLE_HEAD = 28,
    SIDE_X = 672, SIDE_WIDTH = MARGIN_RIGHT - 672,
    COLUMN_TOGGLE = 32, COLUMN_NAME = 72, COLUMN_VERSION = 400, COLUMN_SIZE_RIGHT = TABLE_X + TABLE_WIDTH - 16,
    BOTTOM_Y = 636,
    BUTTON_GAP = 9, BUTTON_WIDTH = (FULL_WIDTH - 3 * BUTTON_GAP) / 4,
    PLUGIN_ROWS = 4
};

static void panel(float x, float y, float width, float height)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, height, 0, 0.0f, 0.0f, 0.0f, 0.55f);
}

/* The head of a table: a darker band over the panel. */
static void head_band(float x, float y, float width, float height)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, height, 0, 0.0f, 0.0f, 0.0f, 0.4f);
}

static void rule(float x, float y, float width)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, 1.0f, 0, 1.0f, 1.0f, 1.0f, 0.2f);
}

/* The first row that the table shows, kept inside the list. */
static int first_row(const OverRosaJoin *j)
{
    int most = j->flow.offer.mod_count - TABLE_ROWS;

    if (most < 0)
        most = 0;
    return j->scroll < 0 ? 0 : (j->scroll > most ? most : j->scroll);
}

/* The number of rows of the table of mods: one for each mod, at least 2 and at most 6. */
static int top_rows(const OverRosaJoin *j)
{
    int rows = j->flow.offer.mod_count;

    return rows < 2 ? 2 : (rows > TABLE_ROWS ? TABLE_ROWS : rows);
}

static float table_height(int rows)
{
    return (float)(TABLE_HEAD + rows * ROW_HEIGHT + 4);
}

/* Where the table of plugins starts: under the total line of the table of mods. */
static float plugins_top(const OverRosaJoin *j)
{
    return (float)TABLE_Y + table_height(top_rows(j)) + 32.0f;
}

static int plugin_rows(const OverRosaJoin *j)
{
    int rows = j->flow.offer.plugin_count;

    return rows > PLUGIN_ROWS ? PLUGIN_ROWS : rows;
}

/* The height of the panel of the client mods: the table of mods, and the table of plugins when the server
 * sent it, so the panel is as tall as the tables at its left. */
static float side_height(const OverRosaJoin *j)
{
    if (plugin_rows(j) > 0)
        return plugins_top(j) + table_height(plugin_rows(j)) - (float)TABLE_Y;
    return table_height(top_rows(j));
}

/* ---- the items ---- */

void overrosa_join_items(OverRosaJoin *j)
{
    cl_data_menu_item_count = 0;
    createmenuitemempty();
    switch (j->phase) {
    case OR_PHASE_CONSENT: {
        int m, count = j->flow.offer.mod_count, optional = 0, row;

        j->scroll = first_row(j);
        for (m = 0; m < count; m++)
            optional += !j->flow.offer.mods[m].required;
        /* One row at the bottom, four buttons of the same width: Cancel, Remember my choice, and the two ways to join. */
        createmenubutton("Cancel", (float)MARGIN_LEFT, (float)BOTTOM_Y, (float)BUTTON_WIDTH, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        createmenubutton("Join", (float)(MARGIN_LEFT + 3 * (BUTTON_WIDTH + BUTTON_GAP)), (float)BOTTOM_Y, (float)BUTTON_WIDTH, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        if (optional > 0)
            createmenubutton("Join without optional mods", (float)(MARGIN_LEFT + 2 * (BUTTON_WIDTH + BUTTON_GAP)), (float)BOTTOM_Y, (float)BUTTON_WIDTH, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        else
            createmenuitemempty();
        createmenubutton("Remember my choice", (float)(MARGIN_LEFT + (BUTTON_WIDTH + BUTTON_GAP)), (float)BOTTOM_Y, (float)BUTTON_WIDTH, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_TOGGLE, &j->remember, 1);
        /* The arrows of the table, in its head, when the list is longer than the table. */
        if (count > TABLE_ROWS) {
            createmenubutton("^", (float)(TABLE_X + TABLE_WIDTH - 60), (float)(TABLE_Y + 2), 24.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            createmenubutton("v", (float)(TABLE_X + TABLE_WIDTH - 32), (float)(TABLE_Y + 2), 24.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            createmenuitemempty();
            createmenuitemempty();
        }
        /* One small button for each row of the table: it turns the mod on or off. A required mod has a button that cannot change. */
        for (row = 0; row < TABLE_ROWS && j->scroll + row < count; row++) {
            m = j->scroll + row;
            createmenubutton("", (float)COLUMN_TOGGLE - 4.0f, (float)(TABLE_Y + TABLE_HEAD + row * ROW_HEIGHT + 2), 28.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            setmenuitem(OPTION_TOGGLE, &j->take[m], 1);
            if (j->flow.offer.mods[m].required)
                setmenuitem(OPTION_DISABLED);
        }
        break;
    }
    case OR_PHASE_DL_FAILED:
        /* Two buttons side by side, centered under the text. */
        createmenubutton("Cancel", 410.0f, 380.0f, 192.0f, 32.0f, 16.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        createmenubutton("Try again", 614.0f, 380.0f, 192.0f, 32.0f, 16.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
        break;
    case OR_PHASE_INCOMPATIBLE:
    case OR_PHASE_FAILED:
        /* The button is under the text, in the middle. */
        createmenubutton("Back", 512.0f, 380.0f, 192.0f, 32.0f, 16.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        break;
    default:
        createmenubutton("Cancel", 0.0f, (float)BOTTOM_Y, 192.0f, 24.0f, 20.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        break;
    }
}

/* ---- the texts ---- */

/* The total size of the files of the taken mods. A file that two mods share counts once. */
static uint64_t chosen_bytes(const OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    uint64_t total = 0;
    int m, f, n, k;

    for (m = 0; m < offer->mod_count; m++) {
        if (!(offer->mods[m].required || j->take[m]))
            continue;
        for (f = 0; f < offer->mods[m].file_count; f++) {
            int seen = 0;

            for (n = 0; n <= m && !seen; n++) {
                if (!(offer->mods[n].required || j->take[n]))
                    continue;
                for (k = 0; k < offer->mods[n].file_count && (n < m || k < f); k++)
                    if (strcmp(offer->mods[n].files[k].sha256, offer->mods[m].files[f].sha256) == 0)
                        seen = 1;
            }
            if (!seen)
                total += offer->mods[m].files[f].size;
        }
    }
    return total;
}

static int mouse_in(float x, float y, float width, float height)
{
    return cl_data_input_mouse.x >= x && cl_data_input_mouse.x <= x + width && cl_data_input_mouse.y >= y &&
           cl_data_input_mouse.y <= y + height;
}

/* The table of the mods of the server: a toggle, the name, the version and the size. */
static void draw_table(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    int rows = top_rows(j), row, shown = offer->mod_count < TABLE_ROWS ? offer->mod_count : TABLE_ROWS;
    float height = table_height(rows);
    char text[160];

    panel((float)TABLE_X, (float)TABLE_Y, (float)TABLE_WIDTH, height);
    head_band((float)TABLE_X, (float)TABLE_Y, (float)TABLE_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("MODS", (float)COLUMN_NAME, (float)(TABLE_Y + 8), 14.0f, 0, 1.0f);
    write_text("VERSION", (float)COLUMN_VERSION, (float)(TABLE_Y + 8), 14.0f, 0, 1.0f);
    write_text("SIZE", (float)COLUMN_SIZE_RIGHT, (float)(TABLE_Y + 8), 14.0f, 2, 1.0f);
    rule((float)TABLE_X, (float)(TABLE_Y + TABLE_HEAD - 2), (float)TABLE_WIDTH);
    for (row = 0; row < shown; row++) {
        int m = j->scroll + row;
        const OfferMod *mod = &offer->mods[m];
        float y = (float)(TABLE_Y + TABLE_HEAD + row * ROW_HEIGHT);
        char name[70], version[40];
        uint64_t size = 0;
        int i;

        overrosa_safe_text(mod->name, name, sizeof name);
        overrosa_safe_text(mod->version, version, sizeof version);
        for (i = 0; i < mod->file_count; i++)
            size += mod->files[i].size;
        snprintf(text, sizeof text, "%.40s", name);
        write_text(text, (float)COLUMN_NAME, y + 8.0f, 14.0f, 0, 1.0f);
        write_text(version, (float)COLUMN_VERSION, y + 8.0f, 14.0f, 0, 1.0f);
        overrosa_size_text(size, text, sizeof text);
        write_text(text, (float)COLUMN_SIZE_RIGHT, y + 8.0f, 14.0f, 2, 1.0f);
        rule((float)TABLE_X, y + (float)ROW_HEIGHT - 1.0f, (float)TABLE_WIDTH);
    }
    if (offer->mod_count > TABLE_ROWS) {
        snprintf(text, sizeof text, "%d to %d of %d", j->scroll + 1, j->scroll + shown, offer->mod_count);
        write_text(text, (float)(TABLE_X + TABLE_WIDTH - 8), (float)TABLE_Y + height + 6.0f, 12.0f, 2, 1.0f);
    }
    {
        char size_text[24], line[80];

        overrosa_size_text(chosen_bytes(j), size_text, sizeof size_text);
        snprintf(line, sizeof line, "Total download: %s", size_text);
        write_text(line, (float)TABLE_X + 8.0f, (float)TABLE_Y + height + 6.0f, 14.0f, 0, 1.0f);
    }
}

/* The mods of the player, with the [i] at the right of the head that says who sees them. */
static void draw_side(OverRosaJoin *j)
{
    float height = side_height(j);
    int rows = (int)((height - (float)TABLE_HEAD - 4.0f) / (float)ROW_HEIGHT), count = asset_core_mod_count(), i;
    float info_x = (float)(SIDE_X + SIDE_WIDTH) - 32.0f;

    panel((float)SIDE_X, (float)TABLE_Y, (float)SIDE_WIDTH, height);
    head_band((float)SIDE_X, (float)TABLE_Y, (float)SIDE_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("CLIENT MODS", (float)SIDE_X + 12.0f, (float)(TABLE_Y + 8), 14.0f, 0, 1.0f);
    write_text("[i]", info_x, (float)(TABLE_Y + 6), 14.0f, 0, 1.0f);
    rule((float)SIDE_X, (float)(TABLE_Y + TABLE_HEAD - 2), (float)SIDE_WIDTH);
    for (i = 0; i < count && i < rows; i++) {
        char id[70];
        float y = (float)(TABLE_Y + TABLE_HEAD + i * ROW_HEIGHT);

        overrosa_safe_text(asset_core_mod_id(i), id, sizeof id);
        write_text(id, (float)SIDE_X + 12.0f, y + 8.0f, 14.0f, 0, 1.0f);
        rule((float)SIDE_X, y + (float)ROW_HEIGHT - 1.0f, (float)SIDE_WIDTH);
    }
    if (count == 0)
        write_text("None", (float)SIDE_X + 12.0f, (float)(TABLE_Y + TABLE_HEAD + 8), 14.0f, 0, 0.7f);
    if (mouse_in(info_x - 4.0f, (float)(TABLE_Y + 4), 32.0f, 20.0f)) {
        drawbitmap(NO_BITMAP_VALUE, info_x - 196.0f, (float)(TABLE_Y + 30), 228.0f, 22.0f, 0, 0.0f, 0.0f, 0.0f, 0.9f);
        write_text("The server can see this list.", info_x - 188.0f, (float)(TABLE_Y + 35), 12.0f, 0, 1.0f);
    }
}

static void draw_consent(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    char text[160], motd_lines[5][96];
    int i, lines;

    panel((float)MARGIN_LEFT, 8.0f, (float)TABLE_WIDTH, 40.0f);
    write_text(j->server_name, (float)(MARGIN_LEFT + TABLE_WIDTH / 2), 18.0f, 20.0f, 1, 1.0f);
    panel((float)MARGIN_LEFT, 54.0f, (float)TABLE_WIDTH, 140.0f);
    if (j->icon_loaded)
        drawbitmap(ICON_TEXTURE, (float)MARGIN_LEFT + 12.0f, 60.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    else
        drawbitmap(NO_BITMAP_VALUE, (float)MARGIN_LEFT + 12.0f, 60.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 0.15f, 0.15f, 0.15f, 0.6f);
    overrosa_safe_text(offer->motd, text, sizeof text);
    lines = overrosa_wrap(text, 62, motd_lines, 5);
    for (i = 0; i < lines; i++)
        write_text(motd_lines[i], (float)MARGIN_LEFT + 156.0f, (float)(64 + i * 22), 14.0f, 0, 1.0f);
    draw_table(j);
    draw_side(j);
    /* The plugins of the server, as information. The owner of the server decides to send the list, so
     * the client has no switch for it. */
    if (offer->plugin_count > 0) {
        int rows = plugin_rows(j);
        float top = plugins_top(j);

        panel((float)MARGIN_LEFT, top, (float)TABLE_WIDTH, table_height(rows));
        head_band((float)MARGIN_LEFT, top, (float)TABLE_WIDTH, (float)(TABLE_HEAD - 2));
        write_text("PLUGINS", (float)COLUMN_NAME, top + 8.0f, 14.0f, 0, 1.0f);
        write_text("VERSION", (float)COLUMN_VERSION, top + 8.0f, 14.0f, 0, 1.0f);
        rule((float)MARGIN_LEFT, top + (float)TABLE_HEAD - 2.0f, (float)TABLE_WIDTH);
        for (i = 0; i < rows; i++) {
            char name[70], version[40];
            float y = top + (float)(TABLE_HEAD + i * ROW_HEIGHT);

            overrosa_safe_text(offer->plugins[i].name, name, sizeof name);
            overrosa_safe_text(offer->plugins[i].version, version, sizeof version);
            snprintf(text, sizeof text, "%.40s", name);
            write_text(text, (float)COLUMN_NAME, y + 8.0f, 14.0f, 0, 1.0f);
            write_text(version, (float)COLUMN_VERSION, y + 8.0f, 14.0f, 0, 1.0f);
            rule((float)MARGIN_LEFT, y + (float)ROW_HEIGHT - 1.0f, (float)TABLE_WIDTH);
        }
    }
}

static void draw_download(OverRosaJoin *j)
{
    uint64_t done = 0, total = 0;
    char line[120], a[24], b[24];
    int file = 0;
    float fraction;

    join_task_progress(j->task, &done, &total, &file);
    overrosa_size_text(done, a, sizeof a);
    overrosa_size_text(total, b, sizeof b);
    snprintf(line, sizeof line, "Downloading... %d files (%s of %s)", j->flow.offer.mod_count > 0 ? file + 1 : 0, a, b);
    write_text(line, 512.0f, 24.0f, 20.0f, 1, 1.0f);
    fraction = total > 0 ? (float)((double)done / (double)total) : 0.0f;
    if (fraction > 1.0f)
        fraction = 1.0f;
    drawbitmap(NO_BITMAP_VALUE, 212.0f, 64.0f, 600.0f, 12.0f, 0, 0.2f, 0.2f, 0.2f, 0.8f);
    drawbitmap(NO_BITMAP_VALUE, 212.0f, 64.0f, 600.0f * fraction, 12.0f, 0, 0.9f, 0.9f, 0.9f, 1.0f);
}

/* A message in the middle of the screen, like the error screen of a game that cannot connect: a short
 * title, the description of the error with the simple reason in parentheses, and the buttons under
 * them. The name of a file goes under the text, in a dimmer color. */
static void draw_message(const char *title, const char *description, const char *reason, const char *file)
{
    char text[260], lines[4][96];
    float y = 232.0f;
    size_t length;
    int i, n;

    write_text(title, 512.0f, y, 20.0f, 1, 1.0f);
    y = (float)(y + 40.0);
    if (description != NULL) {
        overrosa_safe_text(description, text, sizeof text);
        if (reason != NULL && reason[0] != 0) {
            char plain[200];

            overrosa_safe_text(reason, plain, sizeof plain);
            length = strlen(text);
            if (length > 0 && text[length - 1] == '.')
                text[length - 1] = 0;
            snprintf(text + strlen(text), sizeof text - strlen(text), " (%s)", plain);
        }
        n = overrosa_wrap(text, 80, lines, 3);
        for (i = 0; i < n; i++) {
            write_text(lines[i], 512.0f, y, 16.0f, 1, 1.0f);
            y = (float)(y + 24.0);
        }
    }
    if (file != NULL)
        write_text(file, 512.0f, y + 8.0f, 14.0f, 1, 0.65f);
}

void overrosa_join_draw(OverRosaJoin *j)
{
    switch (j->phase) {
    case OR_PHASE_OFFER:
        write_text("Connecting...", 512.0f, 24.0f, 20.0f, 1, 1.0f);
        break;
    case OR_PHASE_CONSENT:
        draw_consent(j);
        break;
    case OR_PHASE_DOWNLOAD:
        draw_download(j);
        break;
    case OR_PHASE_DL_FAILED: {
        char name[100] = "";

        if (j->flow.failed_mod >= 0 && j->flow.failed_file >= 0)
            overrosa_safe_text(j->flow.offer.mods[j->flow.failed_mod].files[j->flow.failed_file].path, name, sizeof name);
        if (strstr(j->flow.error, "hash") != NULL)
            draw_message("Download failed", "A file from this server failed the hash check. Please try again.", NULL, name[0] != 0 ? name : NULL);
        else
            draw_message("Download failed", j->flow.error, NULL, name[0] != 0 ? name : NULL);
        break;
    }
    case OR_PHASE_INCOMPATIBLE:
        draw_message("Failed to connect", "Your client is incompatible with this server.", j->flow.error, NULL);
        break;
    case OR_PHASE_FAILED:
        draw_message("Failed to connect", j->flow.error, NULL, NULL);
        break;
    default:
        break;
    }
}
