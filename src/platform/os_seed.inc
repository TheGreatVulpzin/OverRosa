/* The seed of the random numbers of the game (included at the end of os_calls.c, for every build).
 *
 * A run of the game differs from another run by two inputs that come from the system: the seed (the game takes it from the clock of the
 * system) and the clock of the frames. This is the first one. Every place that seeds a generator calls os_seed() and not the clock, so one
 * call of os_seed_set() decides it. A smoke script sets it (the variable SR_SEED, read by the native client), and a replay system can set it
 * from the file of a recording. The clock of the frames has the same bridge in src/client/textures/prop_clips.c. */
#include "sr_os.h"
#ifdef SR_CLIENT_NATIVE
#include <stdlib.h>
#endif

static int os_seed_forced;
static unsigned os_seed_value;

void os_seed_set(int forced, unsigned seed)
{
    os_seed_forced = forced;
    os_seed_value = seed;
}

unsigned os_seed(void)
{
#ifdef SR_CLIENT_NATIVE
    if (!os_seed_forced) {
        /* The first call looks at the variable SR_SEED, so a script needs no code of the game. */
        static int looked;

        if (!looked) {
            char text[16];
            const unsigned long size = GetEnvironmentVariableA("SR_SEED", text, sizeof text);

            looked = 1;
            if (size > 0 && size < sizeof text)
                os_seed_set(1, (unsigned)strtoul(text, NULL, 10));
        }
    }
#endif
    return os_seed_forced ? os_seed_value : (unsigned)os_time64(NULL);
}
