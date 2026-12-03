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
enum { ITEM_CANCEL = 1, ITEM_JOIN = 2, ITEM_NO_OPTIONAL = 3, ITEM_REMEMBER = 4, ITEM_FIRST_MOD = 5 };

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

/* ---- the items ---- */

static void mod_label(const OfferMod *mod, char *out, size_t size)
{
    char name[70], version[40];

    overrosa_safe_text(mod->name, name, sizeof name);
    overrosa_safe_text(mod->version, version, sizeof version);
    snprintf(out, size, "%.44s  %.12s", name, version);
}

void overrosa_join_items(OverRosaJoin *j)
{
    cl_data_menu_item_count = 0;
    createmenuitemempty();
    switch (j->phase) {
    case OR_PHASE_CONSENT: {
        int m, optional = 0;
        float y = 224.0f;

        for (m = 0; m < j->flow.offer.mod_count; m++)
            optional += !j->flow.offer.mods[m].required;
        createmenubutton("Cancel", 0.0f, 636.0f, 192.0f, 24.0f, 20.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        createmenubutton("Join", 1020.0f, 636.0f, 192.0f, 24.0f, 20.0f, 10, 1.0f, 1.0f, 1.0f, 1.0f);
        if (optional > 0)
            createmenubutton("Join without optional mods", 1020.0f, 604.0f, 360.0f, 24.0f, 20.0f, 10, 1.0f, 1.0f, 1.0f, 1.0f);
        else
            createmenuitemempty();
        createmenubutton("Remember my choice", 4.0f, 604.0f, 256.0f, 24.0f, 16.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_TOGGLE, &j->remember, 1);
        for (m = 0; m < j->flow.offer.mod_count; m++) {
            char label[80];

            mod_label(&j->flow.offer.mods[m], label, sizeof label);
            createmenubutton(label, 24.0f, y, 560.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            setmenuitem(OPTION_TOGGLE, &j->take[m], 1);
            if (j->flow.offer.mods[m].required)
                setmenuitem(OPTION_DISABLED);
            y = (float)(y + 28.0);
        }
        break;
    }
    case OR_PHASE_DL_FAILED:
        createmenubutton("Cancel", 0.0f, 636.0f, 192.0f, 24.0f, 20.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        createmenubutton("Try again", 1020.0f, 636.0f, 192.0f, 24.0f, 20.0f, 10, 1.0f, 1.0f, 1.0f, 1.0f);
        break;
    case OR_PHASE_INCOMPATIBLE:
    case OR_PHASE_FAILED:
        createmenubutton("Back", 0.0f, 636.0f, 192.0f, 24.0f, 20.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(OPTION_KEY, KEY_ESCAPE);
        break;
    default:
        createmenubutton("Cancel", 0.0f, 636.0f, 192.0f, 24.0f, 20.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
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

static void draw_consent(OverRosaJoin *j)
{
    const Offer *offer = &j->flow.offer;
    char text[160], motd_lines[4][96];
    int m, i, lines;
    float y = 224.0f;
    uint64_t bytes;

    write_text(j->server_name, 512.0f, 16.0f, 20.0f, 1, 1.0f);
    if (j->icon_loaded)
        drawbitmap(ICON_TEXTURE, 24.0f, 56.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    else
        drawbitmap(NO_BITMAP_VALUE, 24.0f, 56.0f, (float)ICON_SIZE, (float)ICON_SIZE, 0, 0.15f, 0.15f, 0.15f, 0.6f);
    overrosa_safe_text(offer->motd, text, sizeof text);
    lines = overrosa_wrap(text, 56, motd_lines, 4);
    for (i = 0; i < lines; i++)
        write_text(motd_lines[i], 168.0f, (float)(60 + i * 20), 14.0f, 0, 1.0f);

    write_text("MODS", 24.0f, 196.0f, 14.0f, 0, 0.7f);
    write_text("SIZE", 640.0f, 196.0f, 14.0f, 2, 0.7f);
    for (m = 0; m < offer->mod_count; m++) {
        uint64_t size = 0;
        const OfferMod *mod = &offer->mods[m];

        for (i = 0; i < mod->file_count; i++)
            size += mod->files[i].size;
        overrosa_size_text(size, text, sizeof text);
        write_text(text, 640.0f, y + 4.0f, 14.0f, 2, 1.0f);
        if (mod->required)
            snprintf(text, sizeof text, "Required%s", mod->sim ? ": changes the map" : "");
        else
            snprintf(text, sizeof text, "Optional");
        write_text(text, 660.0f, y + 4.0f, 14.0f, 0, mod->required ? 1.0f : 0.7f);
        y = (float)(y + 28.0);
    }
    bytes = chosen_bytes(j);
    {
        char size_text[24], line[80];

        overrosa_size_text(bytes, size_text, sizeof size_text);
        snprintf(line, sizeof line, "Total download: %s", size_text);
        write_text(line, 24.0f, (float)(y + 4.0), 14.0f, 0, 1.0f);
    }
    /* The blocks under the list start below its last row. */
    y = (float)(y + 36.0);
    /* The plugins of the server, as information. */
    if (offer->plugin_count > 0) {
        write_text("SERVER PLUGINS (information only)", 24.0f, y, 14.0f, 0, 0.7f);
        for (i = 0; i < offer->plugin_count && i < 4; i++) {
            char name[70], version[40];

            overrosa_safe_text(offer->plugins[i].name, name, sizeof name);
            overrosa_safe_text(offer->plugins[i].version, version, sizeof version);
            snprintf(text, sizeof text, "%.40s %.12s", name, version);
            write_text(text, 24.0f, (float)(y + 18.0 + i * 16.0), 14.0f, 0, 1.0f);
        }
    }
    /* The mods that the player has on, with the [i] that says who sees them. */
    {
        int count = asset_core_mod_count();
        float info_x = 560.0f + 112.0f;

        write_text("YOUR MODS", 560.0f, y, 14.0f, 0, 0.7f);
        write_text("[i]", info_x, y, 14.0f, 0, 1.0f);
        for (i = 0; i < count && i < 4; i++) {
            char id[70];

            overrosa_safe_text(asset_core_mod_id(i), id, sizeof id);
            write_text(id, 560.0f, (float)(y + 18.0 + i * 16.0), 14.0f, 0, 1.0f);
        }
        if (mouse_in(info_x - 4.0f, y - 2.0f, 32.0f, 20.0f)) {
            drawbitmap(NO_BITMAP_VALUE, info_x + 24.0f, y + 2.0f, 260.0f, 22.0f, 0, 0.0f, 0.0f, 0.0f, 0.85f);
            write_text("The server can see this list.", info_x + 32.0f, y + 6.0f, 14.0f, 0, 1.0f);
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

static void draw_message(const char *title, const char *line, const char *detail)
{
    char text[200];

    write_text(title, 512.0f, 24.0f, 20.0f, 1, 1.0f);
    if (line != NULL)
        write_text(line, 512.0f, 72.0f, 16.0f, 1, 1.0f);
    if (detail != NULL) {
        char lines[4][96];
        int i, n;

        overrosa_safe_text(detail, text, sizeof text);
        n = overrosa_wrap(text, 70, lines, 4);
        for (i = 0; i < n; i++)
            write_text(lines[i], 512.0f, (float)(104 + i * 22), 16.0f, 1, 0.85f);
    }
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
        const OfferFile *file = NULL;
        char name[100];

        if (j->flow.failed_mod >= 0 && j->flow.failed_file >= 0)
            file = &j->flow.offer.mods[j->flow.failed_mod].files[j->flow.failed_file];
        if (strstr(j->flow.error, "hash") != NULL)
            draw_message("Download failed", "A file from this server failed the hash check. Please try again.", NULL);
        else
            draw_message("Download failed", NULL, j->flow.error);
        if (file != NULL) {
            overrosa_safe_text(file->path, name, sizeof name);
            write_text(name, 512.0f, 140.0f, 14.0f, 1, 0.7f);
        }
        break;
    }
    case OR_PHASE_INCOMPATIBLE:
        draw_message("You cannot join this server", "Your client is incompatible with this server:", j->flow.error);
        break;
    case OR_PHASE_FAILED:
        draw_message("You cannot join this server", NULL, j->flow.error);
        break;
    default:
        break;
    }
}
