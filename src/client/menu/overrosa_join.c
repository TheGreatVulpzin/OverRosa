/* The screens of the OverRosa join. See overrosa_join.h and docs/consent-screen.md. */
#include "menu/overrosa_join.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_core.h"
#include "client.h"
#include "menu/draw.h"
#include "menu/items.h"
#include "menu/mod_manager_menu.h"
#include "overrosa/asset_cache.h"
#include "overrosa/cache_disk.h"
#include "overrosa/fetch_winsock.h"
#include "overrosa/offer_memory.h"
#include "overrosa/trusted_hosts.h"
#include "overrosa/url_winhttp.h"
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
#define OPTION_LABEL 21
#define OPTION_HIDDEN 23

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
enum { ITEM_CANCEL = 1, ITEM_JOIN = 2, ITEM_NO_OPTIONAL = 3, ITEM_REMEMBER = 4, ITEM_MANAGER = 5, ITEM_TAB_MODS = 6, ITEM_TAB_INFO = 7, ITEM_FIRST_ROW = 10, ITEM_SCROLL_UP = 16, ITEM_SCROLL_DOWN = 17, ITEM_SCROLL_TRACK = 18, ITEM_SCROLL_THUMB = 19 };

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
    hooks.url_io = url_winhttp_io();
    hooks.client_name = client_name;
    hooks.client_version[1] = 1;
    hooks.can_load_maps = 1;
    hooks.limits = offer_default_limits();
    cache_init(cache_disk_fs(), ASSET_CACHE_ROOT, CACHE_DEFAULT_LIMIT);
    offer_memory_init(cache_disk_fs(), OFFER_MEMORY_PATH);
    trusted_hosts_init(cache_disk_fs(), TRUSTED_HOSTS_PATH);
    j->started = hooks.fetch_io != NULL && join_flow_start(&j->flow, &hooks, host, cl_overrosa_enabled != 0);
    if (j->started) {
        static char trusted[TRUSTED_HOSTS_MAX][URL_HOST_MAX + 1];
        int count = trusted_hosts_load(trusted, TRUSTED_HOSTS_MAX), t;

        for (t = 0; t < count; t++)
            join_flow_allow_host(&j->flow, trusted[t]);
    }
    snprintf(j->server_name, sizeof j->server_name, "%s", host);
    for (i = 0; i < cl_data_join_server_count; i++)
        if (cl_data_join_servers[i].address == sr_data_server.address && cl_data_join_servers[i].port == sr_data_server.port) {
            char name[33];

            memcpy(name, cl_data_join_servers[i].name, 32);
            name[32] = 0;
            if (name[0] != 0)
                overrosa_safe_text(name, j->server_name, sizeof j->server_name);
            j->list_known = 1;
            j->list_players = cl_data_join_servers[i].players;
            j->list_max = cl_data_join_servers[i].max_players;
            j->list_mode = cl_data_join_servers[i].game_type;
            j->list_ping = cl_data_join_servers[i].ping;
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

enum { TABLE_ROWS = 6 };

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

static int offer_has_info(const Offer *offer);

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
    j->scroll = 0;
    j->tab = OR_TAB_MODS;
    load_icon(j);
    j->phase = OR_PHASE_CONSENT;
}

/* The files may come from websites that the player did not allow: ask first. The answer starts as "no", so a
 * player who only presses Join never allows a website. With no such website the download starts at once. */
static void begin_sources(OverRosaJoin *j)
{
    memset(j->source_allow, 0, sizeof j->source_allow);
    j->source_trust = 0;
    j->source_count = join_flow_sources(&j->flow, &j->choice, j->sources, JOIN_MAX_SOURCES);
    if (j->source_count > 0)
        j->phase = OR_PHASE_SOURCES;
    else
        start_download(j);
}

/* A server without mods that says something about itself: show it before the join. */
static void begin_info(OverRosaJoin *j)
{
    load_icon(j);
    j->tab = OR_TAB_INFO;
    j->phase = OR_PHASE_INFO;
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

/* Say if a button was pressed, and use the press up. The menu keeps a press until the next click, so a screen
 * that takes the place of this one would read the same press again. */
static int pressed(int item)
{
    int result = item < cl_data_menu_item_count && cl_data_menu_items[item].pressed != 0;

    if (result)
        cl_data_menu_items[item].pressed = 0;
    return result;
}

static void scroll_update(OverRosaJoin *j);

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
        else if (offer_has_info(&j->flow.offer))
            begin_info(j); /* JOIN_NONE: no mods, but the server has something to say */
        else
            j->phase = OR_PHASE_DONE; /* JOIN_NONE: the server has nothing for this client */
        break;
    case OR_PHASE_CONSENT:
        scroll_update(j);
        if (pressed(ITEM_MANAGER))
            modmanagermenu();
        if (pressed(ITEM_TAB_MODS))
            j->tab = OR_TAB_MODS;
        if (pressed(ITEM_TAB_INFO))
            j->tab = OR_TAB_INFO;
        {
            int cancel = pressed(ITEM_CANCEL), join = pressed(ITEM_JOIN), only_required = pressed(ITEM_NO_OPTIONAL);

            if (cancel) {
                j->leave = 1;
            } else if (join || only_required) {
                int m;

                memset(&j->choice, 0, sizeof j->choice);
                for (m = 0; m < j->flow.offer.mod_count; m++)
                    j->choice.take[m] = j->flow.offer.mods[m].required || (!only_required && j->take[m]);
                begin_sources(j);
            }
        }
        break;
    case OR_PHASE_SOURCES:
        if (pressed(ITEM_CANCEL)) {
            j->phase = OR_PHASE_CONSENT;
        } else if (pressed(ITEM_JOIN)) {
            int s;

            for (s = 0; s < j->source_count; s++)
                if (j->source_allow[s]) {
                    join_flow_allow_host(&j->flow, j->sources[s].host);
                    if (j->source_trust)
                        trusted_hosts_add(j->sources[s].host);
                }
            start_download(j);
        }
        break;
    case OR_PHASE_INFO:
        if (pressed(ITEM_MANAGER))
            modmanagermenu();
        if (pressed(ITEM_CANCEL))
            j->leave = 1;
        else if (pressed(ITEM_JOIN))
            j->phase = OR_PHASE_DONE;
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
    TITLE_HEIGHT = 40, HEADER_Y = 54, HEADER_HEIGHT = 140,
    TAB_WIDTH = 150, TAB_HEIGHT = 26, TAB_GAP = 6,
    ROW_HEIGHT = 28, TABLE_HEAD = 28, TABLE_PAD = 4, TABLE_GAP = 10,
    LEFT_WIDTH = 632, SIDE_X = 672, SIDE_WIDTH = MARGIN_RIGHT - 672,
    COLUMN_TOGGLE = 32, COLUMN_NAME = 72, COLUMN_VERSION = MARGIN_LEFT + LEFT_WIDTH / 2, COLUMN_SIZE_RIGHT = MARGIN_LEFT + LEFT_WIDTH - 16,
    BOTTOM_Y = 636, CONTENT_BOTTOM = 600,
    BUTTON_GAP = 9, BUTTON_WIDTH = (FULL_WIDTH - 3 * BUTTON_GAP) / 4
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

/* A table is as tall as its rows. */
static float table_height(int rows)
{
    return (float)(TABLE_HEAD + rows * ROW_HEIGHT + TABLE_PAD);
}

/* The first row that the table of mods shows, kept inside the list. */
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

/* The server says something about itself: a message, an image, plugins, lines of information or players. */
static int offer_has_info(const Offer *offer)
{
    return offer->motd[0] != 0 || offer->has_icon || offer->plugin_count > 0 || offer->detail_count > 0 || offer->player_count > 0;
}

/* The tab of the server information exists when there is something to put in it. The message, the image
 * and the plugins of a server that has mods are on the other tab. */
static int has_info_tab(const OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;

    return j->list_known || offer->detail_count > 0 || offer->player_count > 0;
}

/* The two tabs show only when both have content. */
static int show_tabs(const OverRosaJoin *j)
{
    return j->phase == OR_PHASE_CONSENT && j->flow.offer.mod_count > 0 && has_info_tab(j);
}

static int current_tab(const OverRosaJoin *j)
{
    if (j->phase == OR_PHASE_INFO || j->flow.offer.mod_count == 0)
        return OR_TAB_INFO;
    if (!has_info_tab(j))
        return OR_TAB_MODS;
    return j->tab;
}

/* The panel with the image and the message of the server shows only when it has one of them. */
static int show_header(const OverRosaJoin *j)
{
    return j->icon_loaded || j->flow.offer.motd[0] != 0;
}

static float tabs_y(const OverRosaJoin *j)
{
    return show_header(j) ? (float)(HEADER_Y + HEADER_HEIGHT + 8) : (float)HEADER_Y;
}

/* Where the table of the active tab starts. */
static float body_y(const OverRosaJoin *j)
{
    return show_tabs(j) ? tabs_y(j) + (float)(TAB_HEIGHT + 6) : tabs_y(j);
}

/* The scroll bar of the table of mods, as in a window: an arrow at each end, a track between them and a thumb
 * on the track. It stands at the right edge of the rows, as tall as the rows. The table has it when the list
 * is longer than the rows. An arrow scrolls one row, and again while the button is down. A click on the track
 * moves the thumb to the mouse, and the thumb follows the mouse while the button is down. The wheel scrolls
 * one row for each step. The items of the bar are the last ones (ITEM_SCROLL_UP and the next three). */
enum { BAR_WIDTH = 16, ARROW_FIRST_MS = 400, ARROW_REPEAT_MS = 60 };

static int mouse_in(float x, float y, float width, float height);

static int bar_wanted(const OverRosaJoin *j)
{
    return j->flow.offer.mod_count > TABLE_ROWS;
}

static float bar_x(void)
{
    return (float)(MARGIN_LEFT + LEFT_WIDTH - BAR_WIDTH);
}

static float bar_top(const OverRosaJoin *j)
{
    return body_y(j) + (float)TABLE_HEAD;
}

static float bar_height(void)
{
    return (float)(TABLE_ROWS * ROW_HEIGHT);
}

/* The track is the part between the two arrows. */
static float track_top(const OverRosaJoin *j)
{
    return bar_top(j) + (float)BAR_WIDTH;
}

static float track_height(void)
{
    return bar_height() - (float)(2 * BAR_WIDTH);
}

static float arrow_down_y(const OverRosaJoin *j)
{
    return bar_top(j) + bar_height() - (float)BAR_WIDTH;
}

static float thumb_height(const OverRosaJoin *j)
{
    float height = track_height() * (float)TABLE_ROWS / (float)j->flow.offer.mod_count;

    return height < (float)BAR_WIDTH ? (float)BAR_WIDTH : height;
}

static float thumb_y(const OverRosaJoin *j)
{
    int most = j->flow.offer.mod_count - TABLE_ROWS;

    if (most < 1)
        return track_top(j);
    return track_top(j) + (track_height() - thumb_height(j)) * (float)first_row(j) / (float)most;
}

static void scroll_update(OverRosaJoin *j)
{
    int most = j->flow.offer.mod_count - TABLE_ROWS;
    int up = pressed(ITEM_SCROLL_UP), down = pressed(ITEM_SCROLL_DOWN);
    int thumb = pressed(ITEM_SCROLL_THUMB), track = pressed(ITEM_SCROLL_TRACK);

    if (most < 1 || current_tab(j) != OR_TAB_MODS) {
        j->dragging = 0;
        j->arrow = 0;
        return;
    }
    j->scroll = first_row(j) + cl_data_input_mouse.wheel_down - cl_data_input_mouse.wheel_up;
    cl_data_input_mouse.wheel_down = 0;
    cl_data_input_mouse.wheel_up = 0;
    if (up || down) {
        j->arrow = down ? 1 : -1;
        j->arrow_next = SDL_GetTicks() + ARROW_FIRST_MS;
        j->scroll += j->arrow;
    } else if (j->arrow != 0) {
        /* The arrow stays down: one more row each ARROW_REPEAT_MS, while the mouse is on that arrow. */
        float y = j->arrow > 0 ? arrow_down_y(j) : bar_top(j);

        if (cl_data_input_mouse.left == 0 || !mouse_in(bar_x(), y, (float)BAR_WIDTH, (float)BAR_WIDTH))
            j->arrow = 0;
        else if (SDL_GetTicks() >= j->arrow_next) {
            j->scroll += j->arrow;
            j->arrow_next += ARROW_REPEAT_MS;
        }
    }
    if (thumb) {
        j->dragging = 1;
        j->grab = (float)cl_data_input_mouse.y - thumb_y(j);
    } else if (track) {
        j->dragging = 1;
        j->grab = thumb_height(j) * 0.5f;
    }
    if (cl_data_input_mouse.left == 0)
        j->dragging = 0;
    if (j->dragging) {
        float place = ((float)cl_data_input_mouse.y - j->grab - track_top(j)) / (track_height() - thumb_height(j));

        j->scroll = (int)(place * (float)most + 0.5f);
    }
    j->scroll = first_row(j);
}

/* Where the table of plugins starts: under the total line of the table of mods. */
static float plugins_top(const OverRosaJoin *j)
{
    return body_y(j) + table_height(top_rows(j)) + 32.0f;
}

/* The table of plugins takes the rows that fit above the buttons, and at least 2. */
static int plugin_rows(const OverRosaJoin *j)
{
    int rows = j->flow.offer.plugin_count, fit;

    if (rows == 0)
        return 0;
    fit = (int)(((float)CONTENT_BOTTOM - plugins_top(j) - (float)(TABLE_HEAD + TABLE_PAD)) / (float)ROW_HEIGHT);
    if (fit < 2)
        fit = 2;
    return rows > fit ? fit : rows;
}

/* The height of the panel of the client mods: the table of mods, and the table of plugins when the server
 * sent it, so the panel is as tall as the tables at its left. */
static float side_height(const OverRosaJoin *j)
{
    if (plugin_rows(j) > 0)
        return plugins_top(j) + table_height(plugin_rows(j)) - body_y(j);
    return table_height(top_rows(j));
}

/* ---- the items ---- */

/* The buttons of the bottom row. On the consent screen there are four places of the same width: Cancel,
 * Remember my choice, Join without optional mods and Join. On the screen without mods, Cancel is at the left,
 * Join is at the right and the Mod Manager is a button in the middle. The items go in a fixed order, so
 * their numbers do not change. Item 5 is the Mod Manager: on the consent screen it is the title CLIENT MODS
 * of the panel of the player. */
static void bottom_items(OverRosaJoin *j)
{
    int consent = j->phase == OR_PHASE_CONSENT, optional = 0, m;
    float slot[4], width = (float)BUTTON_WIDTH, y = (float)BOTTOM_Y;

    for (m = 0; consent && m < j->flow.offer.mod_count; m++)
        optional += !j->flow.offer.mods[m].required;
    for (m = 0; m < 4; m++)
        slot[m] = (float)(MARGIN_LEFT + m * (BUTTON_WIDTH + BUTTON_GAP));
    createmenubutton("Cancel", slot[0], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(OPTION_KEY, KEY_ESCAPE);
    createmenubutton("Join", slot[3], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    if (optional > 0)
        createmenubutton("Join without optional mods", slot[2], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    else
        createmenuitemempty();
    if (consent) {
        createmenubutton("Remember my choice", slot[1], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_TOGGLE, &j->remember, 1);
    } else {
        createmenuitemempty();
    }
    if (consent && current_tab(j) == OR_TAB_MODS) {
        /* The title of the panel opens the Mod Manager. */
        createmenubutton("CLIENT MODS", (float)SIDE_X, body_y(j), (float)(SIDE_WIDTH - 40), (float)(TABLE_HEAD - 2), 14.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_LABEL, (double)(SIDE_X + 12), (double)(body_y(j) + 8.0f), 14.0);
    } else if (!consent && asset_core_mod_count() > 0) {
        createmenubutton("Mod Manager", (float)(MARGIN_LEFT + (FULL_WIDTH - BUTTON_WIDTH) / 2), y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    } else {
        createmenuitemempty();
    }
}

/* The screen about the websites: the table is under the title of the server. */
static float sources_top(void)
{
    return (float)(HEADER_Y);
}

/* The bottom row of this screen has the same slots as the consent screen: Cancel at the left, the toggle
 * that keeps the answers in the second slot, and Join at the right. Items 5 to 9 are empty, so the toggles
 * of the websites start at ITEM_FIRST_ROW. */
static void sources_items(OverRosaJoin *j)
{
    float slot[4], width = (float)BUTTON_WIDTH, y = (float)BOTTOM_Y;
    int m;

    for (m = 0; m < 4; m++)
        slot[m] = (float)(MARGIN_LEFT + m * (BUTTON_WIDTH + BUTTON_GAP));
    createmenubutton("Cancel", slot[0], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(OPTION_KEY, KEY_ESCAPE);
    createmenubutton("Join", slot[3], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    createmenuitemempty();
    createmenubutton("Add to my trusted list", slot[1], y, width, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(OPTION_TOGGLE, &j->source_trust, 1);
    for (m = 0; m < 5; m++)
        createmenuitemempty();
}

void overrosa_join_items(OverRosaJoin *j)
{
    cl_data_menu_item_count = 0;
    createmenuitemempty();
    switch (j->phase) {
    case OR_PHASE_CONSENT:
    case OR_PHASE_INFO: {
        int tab = current_tab(j), m, count = j->flow.offer.mod_count;
        float y = tabs_y(j);

        bottom_items(j);
        if (show_tabs(j)) {
            createmenubutton("Server Mods", (float)MARGIN_LEFT, y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 14.0f, 0, 1.0f, 1.0f, 1.0f, tab == OR_TAB_MODS ? 1.0f : 0.7f);
            createmenubutton("Server Info", (float)(MARGIN_LEFT + TAB_WIDTH + TAB_GAP), y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 14.0f, 0, 1.0f, 1.0f, 1.0f, tab == OR_TAB_INFO ? 1.0f : 0.7f);
        } else {
            createmenuitemempty();
            createmenuitemempty();
        }
        if (j->phase == OR_PHASE_CONSENT && tab == OR_TAB_MODS) {
            int row;

            j->scroll = first_row(j);
            /* Items 8 and 9 stay empty. The scroll bar comes after the rows. */
            createmenuitemempty();
            createmenuitemempty();
            /* One small button for each row of the table of mods: it turns the mod on or off. A required mod has a button that cannot change. */
            for (row = 0; row < TABLE_ROWS && j->scroll + row < count; row++) {
                m = j->scroll + row;
                createmenubutton("", (float)COLUMN_TOGGLE - 4.0f, body_y(j) + (float)(TABLE_HEAD + row * ROW_HEIGHT + 2), 28.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
                setmenuitem(OPTION_TOGGLE, &j->take[m], 1);
                if (j->flow.offer.mods[m].required)
                    setmenuitem(OPTION_DISABLED);
            }
            if (bar_wanted(j)) {
                /* The areas of the two arrows, the track and the thumb. They draw nothing: draw_table draws the bar. */
                createmenubutton("", bar_x(), bar_top(j), (float)BAR_WIDTH, (float)BAR_WIDTH, 14.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
                setmenuitem(OPTION_HIDDEN);
                createmenubutton("", bar_x(), arrow_down_y(j), (float)BAR_WIDTH, (float)BAR_WIDTH, 14.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
                setmenuitem(OPTION_HIDDEN);
                createmenubutton("", bar_x(), track_top(j), (float)BAR_WIDTH, track_height(), 14.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
                setmenuitem(OPTION_HIDDEN);
                createmenubutton("", bar_x(), thumb_y(j), (float)BAR_WIDTH, thumb_height(j), 14.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
                setmenuitem(OPTION_HIDDEN);
            }
        }
        break;
    }
    case OR_PHASE_SOURCES: {
        int s;

        sources_items(j);
        for (s = 0; s < j->source_count; s++) {
            createmenubutton("", (float)COLUMN_TOGGLE - 4.0f, sources_top() + (float)(TABLE_HEAD + s * ROW_HEIGHT + 2), 28.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            setmenuitem(OPTION_TOGGLE, &j->source_allow[s], 1);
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

/* One row of a table of the information tab: two texts. */
typedef struct InfoRow {
    char a[72];
    char b[56];
} InfoRow;

static void put_row(InfoRow *row, const char *a, const char *b)
{
    overrosa_safe_text(a, row->a, sizeof row->a);
    overrosa_safe_text(b, row->b, sizeof row->b);
}

static int same_name(const InfoRow *rows, int count, const char *name)
{
    int i;

    for (i = 0; i < count; i++) {
        const char *p = rows[i].a, *q = name;

        while (*p != 0 && *q != 0 && (*p | 32) == (*q | 32)) {
            p++;
            q++;
        }
        if (*p == 0 && *q == 0)
            return 1;
    }
    return 0;
}

/* A table of two columns. When there are more rows than the table shows, the last row says how many are left. */
static float draw_pairs(float x, float y, float width, float indent, const char *head_a, const char *head_b, const InfoRow *rows, int count, int shown)
{
    float height = table_height(shown), second = x + width * 0.5f, left = x + indent;
    int visible = count > shown ? shown - 1 : count, i;
    char text[80];

    panel(x, y, width, height);
    head_band(x, y, width, (float)(TABLE_HEAD - 2));
    write_text(head_a, left, y + 8.0f, 14.0f, 0, 1.0f);
    if (head_b != NULL)
        write_text(head_b, second, y + 8.0f, 14.0f, 0, 1.0f);
    rule(x, y + (float)(TABLE_HEAD - 2), width);
    for (i = 0; i < visible; i++) {
        float row_y = y + (float)(TABLE_HEAD + i * ROW_HEIGHT);

        snprintf(text, sizeof text, "%.40s", rows[i].a);
        write_text(text, left, row_y + 8.0f, 14.0f, 0, 1.0f);
        if (head_b != NULL) {
            snprintf(text, sizeof text, "%.40s", rows[i].b);
            write_text(text, second, row_y + 8.0f, 14.0f, 0, 1.0f);
        }
        rule(x, row_y + (float)ROW_HEIGHT - 1.0f, width);
    }
    if (count > visible) {
        snprintf(text, sizeof text, "and %d more", count - visible);
        write_text(text, left, y + (float)(TABLE_HEAD + visible * ROW_HEIGHT) + 8.0f, 14.0f, 0, 0.65f);
    }
    return height;
}

static int mouse_in(float x, float y, float width, float height)
{
    return cl_data_input_mouse.x >= x && cl_data_input_mouse.x <= x + width && cl_data_input_mouse.y >= y &&
           cl_data_input_mouse.y <= y + height;
}

/* The arrow of the scroll bar: a button of the menu (the same drawing as the buttons of the rows) with a
 * triangle. It is lit under the mouse. */
static void draw_arrow(float x, float y, int down)
{
    int lit = mouse_in(x, y, (float)BAR_WIDTH, (float)BAR_WIDTH), row;

    drawmenubutton2(x, y, (float)BAR_WIDTH, (float)BAR_WIDTH, lit, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    for (row = 0; row < 4; row++) {
        int n = down ? 3 - row : row;

        drawbitmap(NO_BITMAP_VALUE, x + 7.0f - (float)n, y + 6.0f + (float)row, (float)(2 * n + 2), 1.0f, 0, 0.875f, 0.875f, 0.875f, 1.0f);
    }
}

/* The scroll bar of the table of mods (see scroll_update). The thumb is a button of the menu too. */
static void draw_bar(const OverRosaJoin *j)
{
    float top = bar_top(j), thumb_top = thumb_y(j), thumb_size = thumb_height(j);
    int lit = j->dragging || mouse_in(bar_x(), thumb_top, (float)BAR_WIDTH, thumb_size), line;

    drawbitmap(NO_BITMAP_VALUE, bar_x(), top, (float)BAR_WIDTH, bar_height(), 0, 0.0f, 0.0f, 0.0f, 0.55f);
    drawbitmap(NO_BITMAP_VALUE, bar_x(), top, 1.0f, bar_height(), 0, 1.0f, 1.0f, 1.0f, 0.2f);
    draw_arrow(bar_x(), top, 0);
    draw_arrow(bar_x(), arrow_down_y(j), 1);
    drawmenubutton2(bar_x() + 1.0f, thumb_top, (float)(BAR_WIDTH - 1), thumb_size, lit, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    /* Three lines in the middle of a tall thumb. */
    if (thumb_size >= 24.0f)
        for (line = -1; line <= 1; line++)
            drawbitmap(NO_BITMAP_VALUE, bar_x() + 5.0f, thumb_top + thumb_size * 0.5f + (float)(line * 3), 7.0f, 1.0f, 0, 0.875f, 0.875f, 0.875f, 0.6f);
}

/* The table of the mods of the server: a toggle, the name, the version and the size. */
static void draw_table(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    float top = body_y(j);
    int rows = top_rows(j), row, shown = offer->mod_count < TABLE_ROWS ? offer->mod_count : TABLE_ROWS;
    float height = table_height(rows);
    /* The sizes stop before the scroll bar. */
    float size_right = (float)COLUMN_SIZE_RIGHT - (bar_wanted(j) ? (float)BAR_WIDTH : 0.0f);
    char text[160];

    panel((float)MARGIN_LEFT, top, (float)LEFT_WIDTH, height);
    head_band((float)MARGIN_LEFT, top, (float)LEFT_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("MODS", (float)COLUMN_NAME, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("VERSION", (float)COLUMN_VERSION, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("SIZE", size_right, top + 8.0f, 14.0f, 2, 1.0f);
    rule((float)MARGIN_LEFT, top + (float)(TABLE_HEAD - 2), (float)LEFT_WIDTH);
    for (row = 0; row < shown; row++) {
        int m = j->scroll + row;
        const OfferMod *mod = &offer->mods[m];
        float y = top + (float)(TABLE_HEAD + row * ROW_HEIGHT);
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
        write_text(text, size_right, y + 8.0f, 14.0f, 2, 1.0f);
        rule((float)MARGIN_LEFT, y + (float)ROW_HEIGHT - 1.0f, (float)LEFT_WIDTH);
    }
    if (bar_wanted(j))
        draw_bar(j);
    if (offer->mod_count > TABLE_ROWS) {
        snprintf(text, sizeof text, "%d to %d of %d", j->scroll + 1, j->scroll + shown, offer->mod_count);
        write_text(text, (float)(MARGIN_LEFT + LEFT_WIDTH - 8), top + height + 6.0f, 12.0f, 2, 1.0f);
    }
    {
        char size_text[24], line[80];

        overrosa_size_text(chosen_bytes(j), size_text, sizeof size_text);
        snprintf(line, sizeof line, "Total download: %s", size_text);
        write_text(line, (float)MARGIN_LEFT + 8.0f, top + height + 6.0f, 14.0f, 0, 1.0f);
    }
}

/* The mods of the player, with the [i] at the right of the head that says who sees them. The title is the
 * button of the Mod Manager (see bottom_items). */
static void draw_side(OverRosaJoin *j)
{
    float top = body_y(j), height = side_height(j);
    int rows = (int)((height - (float)TABLE_HEAD - 4.0f) / (float)ROW_HEIGHT), count = asset_core_mod_count(), i;
    float info_x = (float)(SIDE_X + SIDE_WIDTH) - 32.0f;

    panel((float)SIDE_X, top, (float)SIDE_WIDTH, height);
    head_band((float)SIDE_X, top, (float)SIDE_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("[i]", info_x, top + 6.0f, 14.0f, 0, 1.0f);
    rule((float)SIDE_X, top + (float)(TABLE_HEAD - 2), (float)SIDE_WIDTH);
    for (i = 0; i < count && i < rows; i++) {
        char id[70];
        float y = top + (float)(TABLE_HEAD + i * ROW_HEIGHT);

        overrosa_safe_text(asset_core_mod_id(i), id, sizeof id);
        write_text(id, (float)SIDE_X + 12.0f, y + 8.0f, 14.0f, 0, 1.0f);
        rule((float)SIDE_X, y + (float)ROW_HEIGHT - 1.0f, (float)SIDE_WIDTH);
    }
    if (count == 0)
        write_text("None", (float)SIDE_X + 12.0f, top + (float)(TABLE_HEAD + 8), 14.0f, 0, 0.7f);
    if (mouse_in(info_x - 4.0f, top + 4.0f, 32.0f, 20.0f)) {
        drawbitmap(NO_BITMAP_VALUE, info_x - 196.0f, top + 30.0f, 228.0f, 22.0f, 0, 0.0f, 0.0f, 0.0f, 0.9f);
        write_text("The server can see this list.", info_x - 188.0f, top + 35.0f, 12.0f, 0, 1.0f);
    }
}

/* The plugins of the server, as information, under the table of mods. The owner of the server decides to
 * send the list, so the client has no switch for it. */
static void draw_plugins(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    InfoRow plugins[OFFER_MAX_PLUGINS];
    int i;

    if (offer->plugin_count == 0)
        return;
    for (i = 0; i < offer->plugin_count; i++)
        put_row(&plugins[i], offer->plugins[i].name, offer->plugins[i].version);
    draw_pairs((float)MARGIN_LEFT, plugins_top(j), (float)LEFT_WIDTH, (float)(COLUMN_NAME - MARGIN_LEFT), "PLUGINS", "VERSION", plugins,
               offer->plugin_count, plugin_rows(j));
}

/* The lines of the first table: what the server list knows, then the lines the server sends. */
static int fill_details(const OverRosaJoin *j, InfoRow *rows)
{
    const Offer *offer = &j->flow.offer;
    char text[56];
    int count = 0, i;

    if (j->list_known) {
        if (j->list_mode == 3 || j->list_mode == 4)
            put_row(&rows[count++], "Game mode", j->list_mode == 3 ? "Round" : "World");
        if (j->list_max > 0 && j->list_players >= 0) {
            snprintf(text, sizeof text, "%d / %d", j->list_players, j->list_max);
            put_row(&rows[count++], "Players", text);
        }
        if (j->list_ping >= 0 && j->list_ping < 10000) {
            snprintf(text, sizeof text, "%d ms", j->list_ping);
            put_row(&rows[count++], "Ping", text);
        }
    }
    for (i = 0; i < offer->detail_count && count < OFFER_MAX_DETAILS + 3; i++) {
        if (same_name(rows, count, offer->details[i].name))
            continue;
        put_row(&rows[count++], offer->details[i].name, offer->details[i].value);
    }
    return count;
}

/* The tab of the information of the server: the lines (game mode, players, ping, and what the server
 * sends), the plugins, and the names of the players. A table that has no rows is left out, and the
 * others take its place. */
static void draw_info(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    InfoRow details[OFFER_MAX_DETAILS + 3], plugins[OFFER_MAX_PLUGINS], names[OFFER_MAX_PLAYERS];
    int detail_count = fill_details(j, details), plugin_count = offer->mod_count > 0 ? 0 : offer->plugin_count, player_count = offer->player_count;
    int detail_rows = 0, plugin_rows = 0, rows_left, tables, i;
    float top = body_y(j), available = (float)CONTENT_BOTTOM - top, left_width, left_height = 0.0f, y = top;

    for (i = 0; i < plugin_count; i++)
        put_row(&plugins[i], offer->plugins[i].name, offer->plugins[i].version);
    for (i = 0; i < player_count; i++)
        put_row(&names[i], offer->players[i], "");
    tables = (detail_count > 0) + (plugin_count > 0);
    rows_left = (int)((available - (float)(tables * (TABLE_HEAD + TABLE_PAD)) - (tables == 2 ? (float)TABLE_GAP : 0.0f)) / (float)ROW_HEIGHT);
    if (rows_left < tables)
        rows_left = tables;
    if (detail_count > 0 && plugin_count > 0) {
        plugin_rows = plugin_count < 4 ? plugin_count : 4;
        if (plugin_rows > rows_left - 1)
            plugin_rows = rows_left - 1;
        detail_rows = detail_count < rows_left - plugin_rows ? detail_count : rows_left - plugin_rows;
    } else if (plugin_count > 0) {
        plugin_rows = plugin_count < rows_left ? plugin_count : rows_left;
    } else if (detail_count > 0) {
        detail_rows = detail_count < rows_left ? detail_count : rows_left;
    }
    left_width = player_count > 0 && tables > 0 ? (float)LEFT_WIDTH : (float)FULL_WIDTH;
    if (detail_rows > 0) {
        y += draw_pairs((float)MARGIN_LEFT, y, left_width, 16.0f, "DETAILS", "VALUE", details, detail_count, detail_rows) + (float)TABLE_GAP;
        left_height = y - top - (float)TABLE_GAP;
    }
    if (plugin_rows > 0) {
        y += draw_pairs((float)MARGIN_LEFT, y, left_width, 16.0f, "PLUGINS", "VERSION", plugins, plugin_count, plugin_rows) + (float)TABLE_GAP;
        left_height = y - top - (float)TABLE_GAP;
    }
    if (player_count > 0) {
        char head[40];
        int shown;

        snprintf(head, sizeof head, "PLAYERS (%d)", player_count);
        if (tables > 0) {
            shown = (int)((left_height - (float)(TABLE_HEAD + TABLE_PAD)) / (float)ROW_HEIGHT);
            if (shown < 2)
                shown = 2;
            draw_pairs((float)SIDE_X, top, (float)SIDE_WIDTH, 16.0f, head, NULL, names, player_count, player_count < shown ? player_count : shown);
        } else {
            shown = (int)((available - (float)(TABLE_HEAD + TABLE_PAD)) / (float)ROW_HEIGHT);
            draw_pairs((float)MARGIN_LEFT, top, (float)FULL_WIDTH, 16.0f, head, NULL, names, player_count, player_count < shown ? player_count : shown);
        }
    }
}

static void draw_tabs(const OverRosaJoin *j)
{
    float y = tabs_y(j);
    int tab = current_tab(j), t;

    for (t = 0; t < 2; t++) {
        float x = (float)(MARGIN_LEFT + t * (TAB_WIDTH + TAB_GAP));

        panel(x, y, (float)TAB_WIDTH, (float)TAB_HEIGHT);
        if (t == tab) {
            drawbitmap(NO_BITMAP_VALUE, x, y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 0, 1.0f, 1.0f, 1.0f, 0.12f);
            drawbitmap(NO_BITMAP_VALUE, x, y + (float)(TAB_HEIGHT - 2), (float)TAB_WIDTH, 2.0f, 0, 1.0f, 1.0f, 1.0f, 0.9f);
        }
    }
}

/* The screen with the offer of the server: the name, the image and the message, the tabs, and the active tab. */
static void draw_offer(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    char text[160], motd_lines[5][96];
    int i, lines;

    panel((float)MARGIN_LEFT, 8.0f, (float)FULL_WIDTH, (float)TITLE_HEIGHT);
    write_text(j->server_name, (float)(MARGIN_LEFT + FULL_WIDTH / 2), 18.0f, 20.0f, 1, 1.0f);
    if (show_header(j)) {
        panel((float)MARGIN_LEFT, (float)HEADER_Y, (float)FULL_WIDTH, (float)HEADER_HEIGHT);
        if (j->icon_loaded)
            drawbitmap(ICON_TEXTURE, (float)MARGIN_LEFT + 12.0f, 60.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 1.0f, 1.0f, 1.0f, 1.0f);
        else
            drawbitmap(NO_BITMAP_VALUE, (float)MARGIN_LEFT + 12.0f, 60.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 0.15f, 0.15f, 0.15f, 0.6f);
        overrosa_safe_text(offer->motd, text, sizeof text);
        lines = overrosa_wrap(text, 80, motd_lines, 5);
        for (i = 0; i < lines; i++)
            write_text(motd_lines[i], (float)MARGIN_LEFT + 156.0f, (float)(64 + i * 22), 14.0f, 0, 1.0f);
    }
    if (show_tabs(j))
        draw_tabs(j);
    if (current_tab(j) == OR_TAB_MODS) {
        draw_table(j);
        draw_side(j);
        draw_plugins(j);
    } else {
        draw_info(j);
    }
}

/* The websites that the server wants to use: a toggle, the name of the website, the files and their size. The
 * websites that stay off are skipped, and the server sends those files itself. */
static void draw_sources(OverRosaJoin *j)
{
    float top = sources_top(), height = table_height(j->source_count);
    int s;

    panel((float)MARGIN_LEFT, 8.0f, (float)FULL_WIDTH, (float)TITLE_HEIGHT);
    write_text(j->server_name, (float)(MARGIN_LEFT + FULL_WIDTH / 2), 18.0f, 20.0f, 1, 1.0f);
    panel((float)MARGIN_LEFT, top, (float)FULL_WIDTH, height);
    head_band((float)MARGIN_LEFT, top, (float)FULL_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("WEBSITES", (float)COLUMN_NAME, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("FILES", (float)(MARGIN_LEFT + FULL_WIDTH - 160), top + 8.0f, 14.0f, 2, 1.0f);
    write_text("SIZE", (float)(MARGIN_RIGHT - 16), top + 8.0f, 14.0f, 2, 1.0f);
    rule((float)MARGIN_LEFT, top + (float)(TABLE_HEAD - 2), (float)FULL_WIDTH);
    for (s = 0; s < j->source_count; s++) {
        float y = top + (float)(TABLE_HEAD + s * ROW_HEIGHT);
        char text[40], host[URL_HOST_MAX + 1];

        overrosa_safe_text(j->sources[s].host, host, sizeof host);
        write_text(host, (float)COLUMN_NAME, y + 8.0f, 14.0f, 0, 1.0f);
        snprintf(text, sizeof text, "%d", j->sources[s].files);
        write_text(text, (float)(MARGIN_LEFT + FULL_WIDTH - 160), y + 8.0f, 14.0f, 2, 1.0f);
        overrosa_size_text(j->sources[s].bytes, text, sizeof text);
        write_text(text, (float)(MARGIN_RIGHT - 16), y + 8.0f, 14.0f, 2, 1.0f);
        rule((float)MARGIN_LEFT, y + (float)ROW_HEIGHT - 1.0f, (float)FULL_WIDTH);
    }
    write_text("This server sends some files from websites that you do not trust yet.", (float)MARGIN_LEFT + 8.0f, top + height + 8.0f, 14.0f, 0, 1.0f);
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
    case OR_PHASE_INFO:
        draw_offer(j);
        break;
    case OR_PHASE_SOURCES:
        draw_sources(j);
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
