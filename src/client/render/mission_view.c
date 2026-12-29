/* The lines of a mission. See mission_view.h. */
#include "render/mission_view.h"

#ifdef SR_OVERROSA_TABLES

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "menu/overrosa_join.h"
#include "mission_mods.h"
#include "prop_mods.h"
#include "sr_runtime.h"
#include "teams.h"

#define LINE_LETTERS 63 /* the longest line in the missions of the game */
#define GAMETYPE_WORLD 4
#define CLOCK_MINUTE 3600

static void add_line(MissionLines *out, int is_done, const char *text)
{
    if (out->count == MISSION_VIEW_LINES)
        return;
    snprintf(out->text[out->count], MISSION_VIEW_LINE_SIZE, "%s", text);
    out->is_done[out->count++] = (unsigned char)is_done;
}

static void add_value(MissionLines *out, const char *format, ...)
{
    char text[MISSION_VIEW_LINE_SIZE];
    va_list values;

    va_start(values, format);
    vsnprintf(text, sizeof text, format, values);
    va_end(values);
    add_line(out, 0, text);
}

static void add_text(MissionLines *out, int is_done, const char *text)
{
    char lines[8][96];
    int i, count = overrosa_wrap(text, LINE_LETTERS, lines, 8);

    for (i = 0; i < count; i++)
        add_line(out, is_done, lines[i]);
}

static const char *vehicle_name(const MissionRecord *r, const char *mod)
{
    const int type = r->vehicle[0] != 0 ? object_mods_resolve(mod, r->vehicle) : -1;

    return type >= 0 && type < SR_OBJECTTYPE_CAPACITY ? sr_data_objecttype[type].name : "vehicle";
}

static void add_objectives(MissionLines *out, const MissionRecord *r, const WireMission *m, MissionValues *values)
{
    MissionGoal goals[MISSION_GOALS_MAX];
    const int count = mission_goals(r, goals);
    char text[2 * MISSION_LINE_SIZE];
    int i;

    for (i = 0; i < count && i < m->objective_count; i++) {
        const WireMissionObjective *o = &m->objectives[i];

        values->progress = (int)o->progress;
        values->goal = (int)o->goal;
        if (goals[i].description[0] == 0) {
            if (o->goal > 1)
                add_value(out, "Progress:            %d/%d", values->progress, values->goal);
            continue;
        }
        mission_text(text, sizeof text, goals[i].description, values);
        if (o->goal > 1 && strstr(goals[i].description, "{progress}") == NULL)
            snprintf(text + strlen(text), sizeof text - strlen(text), " %d/%d", values->progress, values->goal);
        add_text(out, (o->flags & WIRE_OBJECTIVE_COMPLETE) != 0, text);
    }
}

static void add_end(MissionLines *out, const WireMission *m)
{
    int hour, tens, ones;

    if ((m->flags & WIRE_MISSION_HAS_END) == 0)
        return;
    if (sr_data_game.gametype == GAMETYPE_WORLD) {
        clock_parts((int)(m->end % (24u * 60u)) * CLOCK_MINUTE, &hour, &tens, &ones);
        add_value(out, "This mission expires at %d:%d%d", hour, tens, ones);
    } else {
        add_value(out, "This mission expires at %u:%02u", m->end / 60u, m->end % 60u);
    }
}

int mission_view_lines(int slot, MissionLines *out)
{
    const WireMission *m = mission_told(slot);
    const MissionRecord *r;
    const char *mod, *description;
    MissionValues values = {0};
    char text[2 * MISSION_TEXT_SIZE], title[MOD_TITLE_SIZE + 1];
    const int team = sr_data_player[cl_data_audio_camera.player].team;
    int increase;

    out->count = 0;
    if (m == NULL)
        return 0;
    r = mission_mods_record(m->mission, &mod);
    values.item = (m->flags & WIRE_MISSION_HAS_ITEM) != 0 && m->item < SR_ITEMTYPE_CAPACITY ? sr_itemtypes[m->item].name : "item";
    values.vehicle = vehicle_name(r, mod);
    values.location = m->location;
    values.destination = m->destination;
    values.team = team_in_play(team) ? team_title(team) : "?";
    values.partner = (m->flags & WIRE_MISSION_HAS_PARTNER) != 0 && team_in_play(m->partner) ? team_title(m->partner) : "?";
    values.reward = (int)m->reward;
    values.money = (int)m->money;
    values.goal = 1;
    if (m->objective_count > 0) {
        values.progress = (int)m->objectives[0].progress;
        values.goal = (int)m->objectives[0].goal;
    }
    snprintf(title, sizeof title, "%s:", mission_title(r));
    add_line(out, 0, title);
    description = m->description[0] != 0 ? m->description : mission_description(r, m->role - 1, (m->flags & WIRE_MISSION_IN_BUILDING) != 0, m->money > 0);
    mission_text(text, sizeof text, description, &values);
    add_text(out, 0, text);
    add_objectives(out, r, m, &values);
    if (m->reward > 0)
        add_value(out, "Value:               $%u Bonus", m->reward);
    increase = (int)(mission_price_change(r, (int)m->reward, 0) * 100.0f + 0.5f);
    if (r->scope == MISSION_OF_TEAM && increase > 0 && team_has_shares(team))
        add_value(out, "Estimated stock increase:         %d%%", increase);
    add_end(out, m);
    return 1;
}

#endif
