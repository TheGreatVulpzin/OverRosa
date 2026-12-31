/* The places of the locations. See location_places.h. */
#include "setup/location_places.h"

#include <stdlib.h>

LocationPlace *location_places;
int location_place_count;

static int room;
static unsigned version;

void location_places_read(int always)
{
    int n, i;

    if (!always && version == map_places_version())
        return;
    location_place_count = 0;
    version = map_places_version();
    for (n = 0; n < map_location_end(); n++) {
        MapPlaceList list = {0};

        map_places_of_location(&list, n);
        for (i = 0; i < list.count && location_place_count < LOCATION_PLACES_MAX; i++) {
            if (location_place_count == room) {
                LocationPlace *more = realloc(location_places, (size_t)(room + 64) * sizeof *more);

                if (more == NULL)
                    break;
                location_places = more;
                room += 64;
            }
            location_places[location_place_count].location = n;
            location_places[location_place_count++].place = list.items[i];
        }
        map_places_free(&list);
    }
}
