/* The body of the humans that the mods choose (slice S5d of docs/modular.md). See body_mods.c. */
#ifndef SR_BODY_MODS_H
#define SR_BODY_MODS_H

#include "body_catalog.h"

/* Read the body records of the active mods (the files of content/ with type=body), keep the first, and set the hit radii of the humans from
 * it: the base radii for hit_mode=base, the keys hit<n> for manual. For model, the radii wait for body_mods_set_model_hits. The radii of
 * an earlier call go away first. A server (1) reads the chunk HITS from the model file for hit_mode=model, a client (0) gets it from
 * skin_body when it loads the body. Return the number of body records. */
int body_mods_reload(int server);

/* The catalog of the last reload. */
const BodyCatalog *body_mods_catalog(void);

/* The first record, or NULL when no mod chooses a body. */
const BodyRecord *body_mods_record(void);

/* The parts that the record of a body shows by default, as a mask (bit n is the part n), or 0 when the body does not exist. A plugin reads it to
 * build a mask for the item "parts" of the packet 0x4E. The item "parts_show" and "parts_hide" need no default. "entity" is BODY_FOR_HUMAN and so on,
 * "number" the number of the body from 1 (0 is the default body of the kind). */
unsigned body_mods_default_parts(int entity, int number);

/* The chunk HITS of the body model (15 radii) for hit_mode=model. A call with a record of another mode does nothing. */
void body_mods_set_model_hits(const float radii[15]);

#endif /* SR_BODY_MODS_H */
