/* The keys of the sky, and the way of the sun. See sky_records.h. */
#include "sky_records.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(SkyRecord, f), sizeof(((SkyRecord *)0)->f)
#define DEGREE 0.017453292519943295
#define DAY 86400.0
#define START 946728000.0 /* 2000-01-01 12:00 UTC */
#define BRIGHTNESS_MOST 10.0
#define YEAR_FIRST 1800 /* the years of the numbers for the planets (src/client/render/planets.c) */
#define YEAR_LAST 2050

/* A number from 0 to 1, or the word auto. */
static int read_auto(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    double number;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    if (mod_name_equal(value, "auto")) {
        *(float *)field = SKY_AUTO;
        return 1;
    }
    if (!mod_read_number(value, MOD_UNIT_NONE, 0.0, 1.0, &number))
        return 0;
    *(float *)field = (float)number;
    return 1;
}

/* The days from 1970-01-01 to a day of the calendar. */
static int days_of(int year, int month, int day)
{
    const int y = month <= 2 ? year - 1 : year, m = month <= 2 ? month + 9 : month - 3;

    return 365 * y + y / 4 - y / 100 + y / 400 + (153 * m + 2) / 5 + day - 1 - 719468;
}

static int digits(const char *text, int count)
{
    int out = 0, i;

    for (i = 0; i < count; i++) {
        if (text[i] < '0' || text[i] > '9')
            return -1;
        out = out * 10 + text[i] - '0';
    }
    return out;
}

static int read_date(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    static const int lengths[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int year, month, day;

    (void)name;
    (void)part;
    if (mod_name_equal(value, "today")) {
        *(int *)field = SKY_TODAY;
        return 1;
    }
    if (strlen(value) != 10 || value[4] != '-' || value[7] != '-')
        return 0;
    year = digits(value, 4);
    month = digits(value + 5, 2);
    day = digits(value + 8, 2);
    if (year < 0 || month < 1 || month > 12 || day < 1)
        return 0;
    if (day > lengths[month - 1] || (month == 2 && day == 29 && (year % 4 != 0 || (year % 100 == 0 && year % 400 != 0)))) {
        snprintf(why, why_size, "no such day: \"%s\"", value);
        return 0;
    }
    if (year < YEAR_FIRST || year > YEAR_LAST) {
        snprintf(why, why_size, "year %d out of range, expected %d to %d", year, YEAR_FIRST, YEAR_LAST);
        return 0;
    }
    *(int *)field = days_of(year, month, day);
    return 1;
}

static const ModKey own[] = {
    {"night_brightness", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(night_brightness), .min = 0, .max = BRIGHTNESS_MOST, .standard = "1",
     .help = "The natural light of a night with no moon. 0 is black, and 1 is the night of the game"},
    {"moon_brightness", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(moon_brightness), .min = 0, .max = BRIGHTNESS_MOST, .standard = "1", .help = "The light that the moon gives to the world"},
    {"star_brightness", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(star_brightness), .min = 0, .max = BRIGHTNESS_MOST, .standard = "1",
     .help = "The light of the stars, the planets and the Milky Way. 0 is a sky with no stars"},
    {"light_pollution", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(light_pollution), .read = read_auto, .standard = "auto", .expected = "a number from 0 to 1, or auto",
     .help = "How much of the night sky the light of the cities hides. 0 shows all the stars, and 1 only the strongest ones. auto takes the lamps of the map"},
    {"moon_phase", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(moon_phase), .read = read_auto, .standard = "auto", .expected = "a number from 0 to 1, or auto",
     .help = "0 is the new moon, 0.25 the first quarter, 0.5 the full moon and 0.75 the last quarter. auto takes the real moon of the date"},
    {"date", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(date), .read = read_date, .standard = "today", .expected = "a date such as 1985-07-04, or today",
     .help = "The day that the sky shows: the way of the sun, the moon, the planets and the stars of the season"},
    {"latitude", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, FIELD(latitude), .min = -90, .max = 90, .standard = "0",
     .help = "How far north of the equator the map is. South is below 0. It changes the way of the sun, the length of the day and the stars"},
    {"longitude", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, FIELD(longitude), .min = -180, .max = 180, .standard = "0",
     .help = "How far east of Greenwich the map is. West is below 0. It moves the noon of the date by some hours, so it changes the moon a little"},
    {"north_offset", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, FIELD(north_offset), .min = 0, .max = 360, .standard = "0",
     .help = "Turns the whole sky to the right, so the sun comes up at another side of the map"},
};

static int finish_sky(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    (void)why;
    (void)why_size;
    ((SkyRecord *)data)->has_place = mod_seen(seen, "date") || mod_seen(seen, "latitude") || mod_seen(seen, "longitude");
    return 1;
}

typedef struct SkyEntry {
    char mod[MOD_NAME_SIZE];
    SkyRecord record;
} SkyEntry;

static const ModKeyGroup groups[] = {MOD_OWN(own)};

const ModType mod_type_sky = {
    .name = "sky", .record_size = sizeof(SkyRecord), .max_sections = SKY_RECORDS_MAX, .max_records = SKY_RECORDS_MAX, .first_number = 0,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish_sky, .last_wins = 1,
    .help = "The sky of the map: its date, its place on the Earth and the light of its nights. The last record of all the mods wins",
};

void sky_rules_build(SkyRecord *sky, const char *text, size_t length)
{
    static SkyEntry entries[SKY_RECORDS_MAX];
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ModTable table = {0};
    int i;

    table.type = &mod_type_sky;
    table.entries = entries;
    table.entry_size = sizeof entries[0];
    table.record_at = offsetof(SkyEntry, record);
    table.issues = issues;
    mod_table_read(&table, text, length);
    for (i = table.count - 1; i >= 0 && entries[i].mod[0] == 0; i--)
        ;
    if (i >= 0) {
        *sky = entries[i].record;
        return;
    }
    memset(sky, 0, sizeof *sky);
    sky->night_brightness = sky->moon_brightness = sky->star_brightness = 1.0f;
    sky->light_pollution = sky->moon_phase = SKY_AUTO;
    sky->date = SKY_TODAY;
}

double sky_time(const SkyRecord *sky, double now)
{
    return sky->date == SKY_TODAY ? now : ((double)sky->date + 0.5 - (double)sky->longitude / 360.0) * DAY;
}

/* The short form of the Astronomical Almanac. Its error is a hundredth of a degree from 1950 to 2050. */
void sky_sun_place(double time, double *longitude, double *declination)
{
    const double days = (time - START) / DAY, turn = fmod(357.528 + 0.9856003 * days, 360.0) * DEGREE;
    const double tilt = (23.439 - 0.0000004 * days) * DEGREE;
    const double at = fmod(280.460 + 0.9856474 * days + 1.915 * sin(turn) + 0.020 * sin(2.0 * turn), 360.0);

    *longitude = at < 0.0 ? at + 360.0 : at;
    *declination = asin(sin(tilt) * sin(at * DEGREE)) / DEGREE;
}

double sky_sun_up(const SkyRecord *sky, double angle, double now)
{
    double longitude, declination;

    if (!sky->has_place)
        return cos(angle);
    sky_sun_place(sky_time(sky, now), &longitude, &declination);
    return sin(sky->latitude * DEGREE) * sin(declination * DEGREE) + cos(sky->latitude * DEGREE) * cos(declination * DEGREE) * cos(angle);
}
