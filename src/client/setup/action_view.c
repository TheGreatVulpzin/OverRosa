/* What the actions of the mods show in a local game: the client plays the effects and shows the texts itself, with the same functions as for the
 * packets of a server. */
#include "setup/action_view.h"

#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "action_show.h"
#include "client.h"
#include "effect_mods.h"
#include "mission_mods.h"
#include "setup/game_packets.h"
#include "setup/scene_packets.h"
#include "setup/scene_text.h"

static void show_effect(const ActionEffect *shown)
{
    WireEffect effect = {0};
    const int number = effect_catalog_to_wire(effect_mods_catalog(), shown->effect);

    if (number < 0)
        return;
    effect.effect = (uint16_t)number;
    effect.entity = (uint8_t)action_show_entity(shown->follow);
    effect.index = (uint16_t)(effect.entity != 0 ? shown->index : 0);
    memcpy(effect.place, &shown->pos, sizeof effect.place);
    memcpy(effect.dir, &shown->dir, sizeof effect.dir);
    scene_effect(&effect, NULL);
}

static void show_message(int player, const char *text)
{
    WireText message = {ACTION_MESSAGE_KIND, ACTION_MESSAGE_TENTHS, {255, 255, 255}, {0, ACTION_MESSAGE_SIZE, WIRE_STYLE_SHADOW, 255, 0}, ""};

    if (player != cl_data_audio_camera.player)
        return;
    snprintf(message.text, sizeof message.text, "%s", text);
    scene_text(&message);
}

static void show_progress(int player, const char *text, int ticks)
{
    WireWidget widget = {0};

    if (player != cl_data_audio_camera.player)
        return;
    widget.slot = ACTION_PROGRESS_SLOT;
    if (text != NULL) {
        widget.kind = WIRE_WIDGET_BAR;
        widget.moves = 1;
        action_show_bar(ticks, &widget.tenths, &widget.end);
        snprintf(widget.text, sizeof widget.text, "%s", text);
    }
    game_packets_widget(&widget);
}

static int show_status(int player, int slot, int status, int ticks)
{
    const WireStatus shown = {(uint8_t)slot, (uint16_t)status, (uint32_t)action_show_seconds(ticks)};

    /* The view can go to the player later, so the call must come again. */
    if (player != cl_data_audio_camera.player)
        return 0;
    scene_status(&shown);
    return 1;
}

static int show_shop(int player, const WireShop *shop)
{
    if (player != cl_data_audio_camera.player)
        return 0;
    scene_shop(shop);
    return 1;
}

/* The client is the server too, so it has the bases and the prices. */
static int show_team(int player, const WireTeam *team)
{
    (void)player;
    (void)team;
    return 1;
}

/* The client has the states of the things too. */
static int show_entity_state(int player, const WireEntityState *state)
{
    (void)player;
    (void)state;
    return 1;
}

/* The client has the missions of the game too, also the ones of a new team. */
static int show_mission(int player, const WireMission *mission)
{
    if (player != cl_data_audio_camera.player)
        return 0;
    if (mission->slot < MISSION_RUN_SLOTS)
        missions_told(mission);
    return 1;
}

/* The game of a local player reads the records itself. */
static int has_records(int player)
{
    return player == cl_data_audio_camera.player;
}

/* A local game has no console of a server, so the warnings of the mods go to the error stream of the client. */
static void show_warning(const char *text)
{
    fprintf(stderr, "warning: %s\n", text);
}

void action_view_install(void)
{
    static const ActionOutput output = {show_effect, show_message, show_progress, show_status, show_shop, show_team, show_mission, show_entity_state, has_records, show_warning};

    actions_set_output(&output);
}
