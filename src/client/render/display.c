/* The display of the game on the 2D layer: the stock prices and the missions of the map page,
 * the clock and the timers, the player list, the money of the player and the chat lines. */
#include "render/display.h"

#include <stdio.h>
#include <string.h>

#include "client.h"
#include "input/bindings.h"
#include "render/draw2d.h"
#include "render/mission_view.h"
#include "render/pages.h"
#include "render/player_info.h"
#include "render/text.h"
#include "sr_runtime.h"
#include "logic.h"
#include "mission_mods.h"
#include "render/world_view.h"

#define g_view_player cl_data_audio_camera.player
#define g_game_state sr_data_game.state
#define g_keyboard cl_data_keyboard
#define g_map_shown sr_data_game.map_shown
#define g_fontnum cl_data_fontnum
#define g_debug_toggle cl_data_input_debug_toggle
#define g_chat_head cl_data_chat_head
#define g_chatmessage cl_data_chatmessage
#define g_display_text cl_data_display_text
#define g_round_ticks sr_data_game.round_ticks
#define g_round_goal sr_data_game.round_goal
#define g_input_blocked cl_data_audio_input_blocked

enum {
    NO_PLAYER = -1,
    NO_TEAM = -1,
    STOCKS_IN_ROW = 3,
    STOCKS_OF_PAGE = 9,
    GAMETYPE_TEAMS = 3,
    GAMETYPE_DAY_CYCLE = 4,
    STATE_START = 0,
    STATE_WAIT = 1,
    STATE_PLAY = 2,
    STATE_RESTART = 3,
    ROUND_MODE_TIMED = 3,
    MENU_PLAYER_LIST = 2,
    MAX_MISSIONS = 16,
    MISSION_LINE_HEIGHT = 16,
    TICKS_PER_MINUTE = 0xe10,
    MINUTES_PER_HOUR = 0x3c,
    BUILDING_RECORD_SIZE = 0x9dc,
    KEY_HOLD_LIST = 11,
    KEY_DEBUG_FIRST_TEAM = 13,
    KEY_DEBUG_THIRD_TEAM = 17,
    KEY_DEBUG_FOURTH_TEAM = 16,
    CHAT_RING = 0x100,
    CHAT_PLAYER_KIND = 0,
    CHAT_HUMAN_KIND = 1,
    CHAT_SYSTEM_KIND = 4,
    HOUR_CLOCK_MODULUS = 12
};
#define MISSION_X 520.0f
#define MISSION_TOP 160.0f
#define MISSION_LOW 520.0f
#define MISSION_STYLE 16.0f, 0, 0.0f, 0.0f, 0.0f, 1.0f
#define TIMER_STYLE 1020.0f, 4.0f, 24.0f, 2, 1.0f, 1.0f, 1.0f, 1.0f

/* The kinds of mission. */
enum { GAME_FIND = 0, GAME_LIMO = 1, GAME_SELL = 2, GAME_BUY = 3, GAME_BUY_NOW = 4,
       GAME_TRADE = 5, GAME_TRADE_NOW = 6 };

/* The mission of a team in the game block of the client. */
static const Mission *team_mission(int team, int index)
{
    return &team_missions(team)[index];
}

/* The names of a mission. The partner and the item come from the server, and their numbers can be out of the tables. */
static const char *partner_name(const Mission *mission)
{
    return (unsigned)mission->partner < TEAM_NONE ? team_title(mission->partner) : "?";
}

static const char *mission_item(const Mission *mission)
{
    return (unsigned)mission->item_type < SR_ITEMTYPE_CAPACITY ? sr_itemtypes[mission->item_type].name : "?";
}

/* One line of a mission without values. */
static void mission_line(const char *text, float y)
{
    drawtext(text, MISSION_X, y, MISSION_STYLE);
}

/* The percent of the value that the stocks of the team rise by. */
static int stock_increase(const Mission *mission)
{
    return cl_ftoi((double)(mission->cash + 1) * 0.0024999999441206455);
}

/* The line with the value of a mission. */
static void mission_value(const Mission *mission, float y)
{
    drawtext("Value:               $/i Bonus", MISSION_X, y, MISSION_STYLE, mission->cash);
}

/* The place of the disk of a find mission: the name of the item and the two roads of the
 * building. */
static void mission_place(const Mission *mission, float y)
{
    const int *roads;

    /* The site has 16 bits, and a city has fewer buildings. */
    if ((unsigned)mission->site >= (unsigned)sr_data_city.num_buildings) {
        mission_line("We do not know where the disk is located.", y);
        return;
    }
    drawtext("The /s is in a building near the", MISSION_X, y, MISSION_STYLE, mission_item(mission));
    roads = (const int *)((const char *)&sr_data_city.street_roads + mission->site * BUILDING_RECORD_SIZE);
    if (roads[0] != -1 && roads[1] != -1)
        drawtext("/s and /s intersection", MISSION_X, (float)(y + 16.0), MISSION_STYLE, sr_data_city.roads[roads[0]].name,
                 sr_data_city.roads[roads[1]].name);
}

/* The text of one mission. The result is the next row. */
static float draw_mission(const Mission *mission, float y)
{
    int stock = stock_increase(mission);

    if (mission->kind == GAME_FIND) {
        mission_line("Acquisition:", y);
        mission_line("We have received reports that Megacorp has disks containing", (float)(y + 16.0));
        y = (float)(y + 16.0 + 16.0);
        mission_line("information that will be beneficial to one of our subsidiaries.", y);
        y = (float)(y + 16.0);
        mission_place(mission, y);
        y = (float)(y + 16.0);
        mission_value(mission, (float)(y + 16.0));
        y = (float)(y + 16.0 + 16.0);
        drawtext("Estimated stock increase:         /i%", MISSION_X, y, MISSION_STYLE, stock);
        y = (float)(y + 16.0);
    }
    if (mission->kind == GAME_LIMO) {
        mission_line("Acquisition:", y);
        mission_line("We have received reports that Megacorp has disks containing", (float)(y + 16.0));
        y = (float)(y + 16.0 + 16.0);
        mission_line("information that will be beneficial to one of our subsidiaries.", y);
        y = (float)(y + 16.0);
        drawtext("The /s is in a limo driving around randomly.", MISSION_X, y, MISSION_STYLE,
                 mission_item(mission));
        y = (float)(y + 16.0);
        mission_value(mission, y);
        y = (float)(y + 16.0);
        drawtext("Estimated stock increase:         /i%", MISSION_X, y, MISSION_STYLE, stock);
        y = (float)(y + 16.0);
    }
    if (mission->kind == GAME_SELL) {
        mission_line("Transaction:", y);
        mission_line("We have acquired a disk that has information that can be", (float)(y + 16.0));
        y = (float)(y + 16.0 + 16.0);
        mission_line("traded for money with another corporation.", y);
        y = (float)(y + 16.0);
        mission_line("Negotiate the best terms and execute the deal.", y);
        y = (float)(y + 16.0);
        drawtext("/s value:               $/i Bonus", MISSION_X, y, MISSION_STYLE,
                 mission_item(mission), mission->cash);
        y = (float)(y + 16.0);
        drawtext("Estimated stock increase:         /i%", MISSION_X, y, MISSION_STYLE, stock);
        y = (float)(y + 16.0);
    }
    if (mission->kind == GAME_BUY || mission->kind == GAME_BUY_NOW) {
        mission_line("Transaction:", y);
        drawtext("We have received reports that /s has acquired a disk", MISSION_X, (float)(y + 16.0), MISSION_STYLE,
                 partner_name(mission));
        y = (float)(y + 16.0 + 16.0);
        mission_line("containing information that will be beneficial to one of our", y);
        y = (float)(y + 16.0);
        if (mission->kind == GAME_BUY) {
            mission_line("subsidiaries.  Negotiate the best terms and execute the deal.", y);
            y = (float)(y + 16.0);
            drawtext("You have been provided with $/i.", MISSION_X, y, MISSION_STYLE, mission->stake);
        } else {
            mission_line("subsidiaries.  Acquire the disk by any means neccessary.", y);
        }
        y = (float)(y + 16.0);
        drawtext("/s value:               $/i Bonus", MISSION_X, y, MISSION_STYLE,
                 mission_item(mission), mission->cash);
        drawtext("Estimated stock increase:         /i%", MISSION_X, (float)(y + 16.0), MISSION_STYLE, stock);
        y = (float)(y + 16.0 + 16.0);
    }
    if (mission->kind == GAME_TRADE || mission->kind == GAME_TRADE_NOW) {
        mission_line("Three-way Deal:", y);
        drawtext("We have received reports that /s has acquired a disk", MISSION_X, (float)(y + 16.0), MISSION_STYLE,
                 partner_name(mission));
        y = (float)(y + 16.0 + 16.0);
        mission_line("containing information that will be beneficial to one of our", y);
        y = (float)(y + 16.0);
        if (mission->kind == GAME_TRADE) {
            mission_line("subsidiaries.  We have a disk to trade with another", y);
            y = (float)(y + 16.0);
            mission_line("corporation.  Execute the deal.", y);
        } else {
            mission_line("subsidiaries.  Acquire the disk by any means neccessary.", y);
        }
        y = (float)(y + 16.0);
        drawtext("/s value:               $/i Bonus", MISSION_X, y, MISSION_STYLE,
                 mission_item(mission), mission->cash);
        drawtext("Estimated stock increase:         /i%", MISSION_X, (float)(y + 16.0), MISSION_STYLE, stock);
        y = (float)(y + 16.0 + 16.0);
    }
    return y;
}

void clock_parts(int ticks, int *hour, int *minute_tens, int *minute_ones)
{
    int minutes = (ticks / TICKS_PER_MINUTE) % MINUTES_PER_HOUR;

    *hour = ((ticks / TICKS_PER_MINUTE) / MINUTES_PER_HOUR) % HOUR_CLOCK_MODULUS;
    if (*hour == 0)
        *hour = HOUR_CLOCK_MODULUS;
    *minute_tens = (minutes / 10) % 6;
    *minute_ones = minutes % 10;
}

/* The companies with a price. The list keeps the order of the numbers while it fits on one page. A longer list starts with the company of the player, and
 * the highest prices come next. */
static int list_stocks(int own, int list[TEAM_NUMBERS])
{
    int team, at, count = 0;

    for (team = 0; team < team_end(); ++team)
        if (team < TEAM_COMPANIES || (team_has_shares(team) && sr_data_game.gametype == GAMETYPE_DAY_CYCLE))
            list[count++] = team;
    if (count <= STOCKS_OF_PAGE)
        return count;
    for (int i = 1; i < count; ++i) {
        const int price = TEAM_STOCK(list[i])->price_int;

        team = list[i];
        for (at = i; at > 0 && list[at - 1] != own && (team == own || TEAM_STOCK(list[at - 1])->price_int < price); --at)
            list[at] = list[at - 1];
        list[at] = team;
    }
    return count;
}

/* The stock prices of the companies at the top of the map page. */
static void draw_stock_prices(const int *list, int count)
{
    float x = 520.0f;
    float y = 32.0f;
    int i;

    drawbitmap(-1, 512.0f, 32.0f, 512.0f, 512.0f, 0, 0.75f, 0.75f, 0.75f, 1.0f);
    g_fontnum = 1;
    for (i = 0; i < count; ++i) {
        sprintf(g_display_text, "%s: $%d", team_title(list[i]), TEAM_STOCK(list[i])->price_int);
        drawtext("/s", x, y, 16.0f, 0, 0.0f, 0.0f, 0.0f, 1.0f, g_display_text);
        x = (float)(x + 176.0);
        if (i % STOCKS_IN_ROW == STOCKS_IN_ROW - 1) {
            x = 520.0f;
            y = (float)(y + 16.0);
        }
    }
    g_fontnum = 0;
}

/* The rows that draw_mission writes for each kind, with the row of the time and the empty row under it. */
static int mission_rows(const Mission *mission)
{
    switch (mission->kind) {
    case GAME_FIND:
    case GAME_BUY:
    case GAME_TRADE: return 9;
    default: return 8;
    }
}

/* A place in the list of the missions. */
typedef struct MissionPlace {
    int page, shown;
    float y;
} MissionPlace;

/* Make room for a number of rows. A mission that does not fit on the rest of the page goes to the next one. */
static void place_rows(MissionPlace *at, int rows)
{
    if (at->y > MISSION_TOP && at->y + (float)(rows * MISSION_LINE_HEIGHT) > MISSION_LOW) {
        ++at->page;
        at->y = MISSION_TOP;
    }
}

/* A mission with its time. */
static void draw_game_mission(const Mission *mission, float y)
{
    int hour;
    int tens;
    int ones;

    y = draw_mission(mission, y);
    clock_parts(mission->expire, &hour, &tens, &ones);
    drawtext("This mission expires at /i:/i/i", MISSION_X, y, MISSION_STYLE, hour, tens, ones);
}

/* Go over the missions of a team and the ones that the server told about, and draw the ones of a page. With page -1 it draws nothing. Return the number of
 * the pages. */
static int draw_mission_list(int team, int page, int *shown)
{
    MissionPlace at = {0, 0, MISSION_TOP};
    int index;

    for (index = 0; team_in_play(team) && index < MAX_MISSIONS; ++index) {
        const Mission *mission = team_mission(team, index);

        if (mission->active == 0)
            continue;
        place_rows(&at, mission_rows(mission));
        if (at.page == page)
            draw_game_mission(mission, at.y);
        at.y += (float)(mission_rows(mission) * MISSION_LINE_HEIGHT);
        ++at.shown;
    }
#ifdef SR_OVERROSA_TABLES
    for (index = 0; index < WIRE_MISSION_SLOTS; ++index) {
        static MissionLines lines;
        int i;

        if (!mission_view_lines(index, &lines))
            continue;
        place_rows(&at, lines.count + 1);
        for (i = 0; i < lines.count; ++i) {
            const float shade = lines.is_done[i] ? 0.45f : 0.0f;

            /* A mission can be longer than a page. */
            place_rows(&at, 1);
            if (at.page == page)
                drawtext("/s", MISSION_X, at.y, 16.0f, 0, shade, shade, shade, 1.0f, lines.text[i]);
            at.y += (float)MISSION_LINE_HEIGHT;
        }
        at.y += (float)MISSION_LINE_HEIGHT;
        ++at.shown;
    }
#endif
    if (shown != NULL)
        *shown = at.shown;
    return at.page + 1;
}

/* The missions of a team and of the player. */
static void draw_missions(int team, int page)
{
    int shown;

#ifdef SR_CLIENT_NATIVE
    drawtext("Press /s to toggle info", 512.0f, 0.0f, 20.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f, binding_name(ACTION_INFO));
#else
    drawtext("Press C to toggle info", 512.0f, 0.0f, 20.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
#endif
    g_fontnum = 1;
    if (team_in_play(team))
        drawtext("/s", MISSION_X, 96.0f, MISSION_STYLE, team_title(team));
    mission_line("Missions:", 128.0f);
    draw_mission_list(team, page, &shown);
    if (shown == 0)
        mission_line("No current missions", MISSION_TOP);
    g_fontnum = 0;
}

/* The team whose missions show. The debug mode shows the ones of another team. */
static int mission_team(int view)
{
    if (sr_data_debugit != 0) {
        if (g_keyboard[KEY_DEBUG_FOURTH_TEAM] != 0)
            return 3;
        if (g_keyboard[KEY_DEBUG_THIRD_TEAM] != 0)
            return 2;
        if (g_keyboard[KEY_DEBUG_FIRST_TEAM] != 0)
            return 0;
    }
    return sr_data_player[view].team;
}

/* The right half of the map page: the prices and the missions. The two lists turn together, and the shorter one stays at its last page. */
static void draw_info(int view)
{
    const Player *viewer = &sr_data_player[view];
    const int team = mission_team(view);
    int stocks[TEAM_NUMBERS], shown = 0;
    const int all_pages = draw_mission_list(team, -1, &shown);
    /* A mission can also belong to a player with no team. */
    const int has_missions = ((sr_data_game.gametype == GAMETYPE_DAY_CYCLE || sr_data_game.gametype == GAMETYPE_TEAMS) && team_in_play(viewer->team)) || shown > 0;
    const int count = list_stocks(viewer->team, stocks), stock_pages = pages_for(count, STOCKS_OF_PAGE);
    const int mission_pages = has_missions ? all_pages : 1;
    const int page = pages_show(PAGES_INFO, stock_pages > mission_pages ? stock_pages : mission_pages);
    const int first = (page < stock_pages ? page : stock_pages - 1) * STOCKS_OF_PAGE;
    char text[24];

    draw_stock_prices(stocks + first, count - first < STOCKS_OF_PAGE ? count - first : STOCKS_OF_PAGE);
    if (has_missions)
        draw_missions(team, page < mission_pages ? page : mission_pages - 1);
    if (pages_text(PAGES_INFO, text, sizeof text)) {
        g_fontnum = 1;
        drawtext("/s", 1016.0f, 524.0f, 16.0f, 2, 0.0f, 0.0f, 0.0f, 1.0f, text);
        g_fontnum = 0;
    }
}

/* The timer of a game of type 3, by the state of the game. */
static void draw_round_timer(void)
{
    int timer = sr_data_game.timer;

    if (sr_data_game.state == STATE_START)
        drawtext("Start: /i:/i/i", TIMER_STYLE, timer / TICKS_PER_MINUTE, (timer / 600) % 6, (timer / 0x3c) % 10);
    else if (sr_data_game.state == STATE_WAIT)
        drawtext("Start: /i:/i/i", TIMER_STYLE, timer / TICKS_PER_MINUTE, (timer / 600) % 6, (timer / 0x3c) % 10);
    else if (sr_data_game.state == STATE_PLAY) {
        if (sr_data_game.round_mode == ROUND_MODE_TIMED) {
            if (g_round_ticks < 1)
                drawtext("Get Ready", TIMER_STYLE);
            else
                drawtext("/i:/i/i./i", TIMER_STYLE, g_round_ticks / TICKS_PER_MINUTE, (g_round_ticks / 600) % 6,
                         (g_round_ticks / 0x3c) % 10, (g_round_ticks / 6) % 10);
        } else {
            drawtext("/i:/i/i", TIMER_STYLE, timer / TICKS_PER_MINUTE, (timer / 600) % 6, (timer / 0x3c) % 10);
        }
    } else if (sr_data_game.state == STATE_RESTART) {
        drawtext("Restart: /i:/i/i", TIMER_STYLE, timer / TICKS_PER_MINUTE, (timer / 600) % 6, (timer / 0x3c) % 10);
    }
}

/* The chat lines in the order of the ring, from the oldest. A line fades with its time. */
static void draw_chat(int view)
{
    float y = 400.0f;
    unsigned index = g_chat_head;

    while (index = (index + 1) & 0xff, index != (g_chat_head & 0xff)) {
        const ChatMessage *message = &g_chatmessage[index];
        int timer;
        int speaker;

        if (!((message->kind == CHAT_PLAYER_KIND || message->kind == CHAT_SYSTEM_KIND ||
               (sr_data_debugit != 0 && g_debug_toggle != 0)) &&
              message->timer > 0 && message->delay > 0))
            continue;
        timer = message->timer;
        if (!(g_game_state == STATE_RESTART || view == NO_PLAYER || sr_data_player[view].human_id == -1 ||
              sr_data_human[sr_data_player[view].human_id].health < 1 || message->target == -1 ||
              (sr_data_debugit != 0 && g_debug_toggle != 0)))
            continue;
        speaker = -1;
        if (message->kind == CHAT_HUMAN_KIND && message->target != -1)
            speaker = sr_data_human[message->target].player_id;
        if (message->kind == CHAT_PLAYER_KIND)
            speaker = message->target;
        if (speaker == -1)
            strcpy(g_display_text, message->text);
        else
            sprintf(g_display_text, "%s: %s", sr_data_player[speaker].name, message->text);
        drawtext(g_display_text, 4.0f, y, 20.0f, 0x60, 1.0f, 1.0f, 1.0f, (float)((float)timer / 200.0));
        y = (float)(y + 20.0);
    }
}

/* Draw the display of the game for the viewed player. */
void __cdecl drawdisplay(void)
{
    int view = g_view_player;
    const Player *viewer;

    if (view == NO_PLAYER)
        return;
    viewer = &sr_data_player[view];
    if (g_map_shown != 0)
        draw_info(view);
    if (sr_data_game.gametype == GAMETYPE_DAY_CYCLE) {
        int hour;
        int tens;
        int ones;

        clock_parts(sr_data_game_world.clock, &hour, &tens, &ones);
        drawtext("/i:/i/i", TIMER_STYLE, hour, tens, ones);
    }
    if (sr_data_game.gametype == GAMETYPE_TEAMS)
        draw_round_timer();
    if ((g_game_state == STATE_WAIT && viewer->menu == MENU_PLAYER_LIST) || g_game_state == STATE_RESTART ||
        (sr_data_game.gametype == GAMETYPE_TEAMS && g_input_blocked == 0 && g_keyboard[KEY_HOLD_LIST] != 0))
        drawplayerinfo();
    drawtext("$/I", 4.0f, 4.0f, 24.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, viewer->money);
    if (team_has_shares(viewer->team))
        drawtext("$/I", 192.0f, 4.0f, 24.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f,
                 viewer->stocks * TEAM_STOCK(viewer->team)->price_int);
    if (sr_data_game.gametype == GAMETYPE_TEAMS && sr_data_game.round_mode == ROUND_MODE_TIMED) {
        if (g_game_state == STATE_PLAY)
            drawtext("/i///i", 512.0f, 16.0f, 32.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, viewer->round_points, g_round_goal);
        if (g_game_state == STATE_RESTART)
            drawtext("/i:/i/i./i", 512.0f, 16.0f, 24.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f, g_round_ticks / TICKS_PER_MINUTE,
                     (g_round_ticks / 600) % 6, (g_round_ticks / 0x3c) % 10, (g_round_ticks / 6) % 10);
    }
    draw_chat(view);
}
