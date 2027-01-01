/* The sky of the active mods. See sky_mods.h. */
#include "sky_mods.h"

#ifdef SR_OVERROSA_TABLES

#include <time.h>

#include "mod_files.h"

static SkyRecord rules;
static int is_read;

void sky_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);

    sky_rules_build(&rules, text, length);
    is_read = 1;
}

const SkyRecord *sky_rules(void)
{
    if (!is_read) {
        sky_rules_build(&rules, "", 0);
        is_read = 1;
    }
    return &rules;
}

double sky_height(double angle)
{
    return sky_sun_up(sky_rules(), angle, (double)time(NULL));
}

#endif
