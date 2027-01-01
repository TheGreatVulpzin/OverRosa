/* See client_condition.h. */
#include "setup/client_condition.h"

#include "actions.h"
#include "client.h"
#include "render/night_sky.h"
#include "setup/combat_view.h"
#include "sr_runtime.h"

/* The human that the camera shows, or -1. */
static int human_shown(int own)
{
    const int other = sr_data_game.spectator_human;

    if (own != -1)
        return own;
    return (unsigned)other < SR_HUMAN_CAPACITY && sr_humans[other].active ? other : -1;
}

static int get_value(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    const int player = cl_data_audio_camera.player, own = player != -1 ? sr_players[player].human_id : -1, human = human_shown(own);

    (void)user;
    (void)number;
    if (who != CONDITION_USER)
        return 0;
    switch (value) {
    /* With no human there is no fight, so !combat is true. */
    case CONDITION_COMBAT: *out = combat_view_level(human); return 1;
    case CONDITION_SPECTATOR: *out = player != -1 && (own == -1 || sr_humans[own].health < 1); return player != -1;
    /* The sun on the screen: a server can give a client another hour. */
    case CONDITION_NIGHT: *out = condition_is_night(night_sky_sun()->y); return 1;
    case CONDITION_ROUND_TIME:
    case CONDITION_HOUR: return player != -1 && actions_game_value(value, out);
    default: return human != -1 && actions_human_value(human, value, out);
    }
}

int client_condition_true(const Condition *condition)
{
    return condition_true(condition, get_value, NULL);
}
