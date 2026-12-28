/* Where the shops of the mods are on the map (the key "location" of type=shop).
 *
 * createlevel tells each building that it places. A place of a shop is the box of a building, a named point of a building, or a prop. The name of a
 * building is its label (the role of a building file, or the default of its kind) or the name of its file, so a shop can go in a building of the
 * game and in one of a new map. */
#ifndef SR_SHOP_PLACES_H
#define SR_SHOP_PLACES_H

#include "building_chunks.h"
#include "shop_catalog.h"
#include "sr_types.h"

#define SHOP_POINT_REACH 2.0f /* meters from a named point */

typedef struct ShopBuilding {
    const char *file;
    const char *label; /* "" when it has none */
    int x, z;          /* the place in the map file, in cells of 4 meters */
    int size_x, size_z, floors;
    int turns;         /* quarter turns of the file. The sizes are the ones after the turn */
    const BuildingAnchor *anchors; /* of the file, in cells, before the turn */
    int anchor_count;
} ShopBuilding;

/* Forget the buildings. */
void shop_places_clear(void);
void shop_places_add(const ShopBuilding *building);

/* Find the places of all the shops again: after createlevel, and after a new catalog. Return 0 when the map has no building yet. */
int shop_places_match(const ShopCatalog *catalog);
/* The number of places that a shop has on this map. A prop counts one time. */
int shop_places_count(int shop);
/* The number of the shop where the human is, or 0. A prop counts before a point, and a point before a building. */
int shop_places_find(const Human *human);

#endif /* SR_SHOP_PLACES_H */
