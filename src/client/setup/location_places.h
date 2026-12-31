/* The places of all the locations (type=location) on the map now. The sounds and the effects of a location go on there. */
#ifndef CL_SETUP_LOCATION_PLACES_H
#define CL_SETUP_LOCATION_PLACES_H

#include "map_places.h"

#define LOCATION_PLACES_MAX 16383

typedef struct LocationPlace {
    int location;
    MapPlace place;
} LocationPlace;

/* The places of one location stand side by side. */
extern LocationPlace *location_places;
extern int location_place_count;

/* Find the places again on a new map, or always with "always". */
void location_places_read(int always);

#endif /* CL_SETUP_LOCATION_PLACES_H */
