/* The body of the humans that the mods choose (slice S5d of docs/modular.md). See body_mods.c. */
#ifndef SR_BODY_MODS_H
#define SR_BODY_MODS_H

#include "body_catalog.h"

/* Read the body records of the active mods (the files of content/ with type=body), and set the hit radii of the humans from the
 * default body: the base radii for hit_mode=base, the keys hit<n> for manual. For model, the radii wait for body_mods_set_model_hits. The radii of
 * an earlier call go away first. A server (1) reads the chunk HITS from the model file for hit_mode=model, a client (0) gets it from
 * skin_body when it loads the body. Return the number of body records. */
int body_mods_reload(int server);

/* The catalog of the last reload. */
const BodyCatalog *body_mods_catalog(void);

/* The record of the default body of the humans, or NULL when no mod has one. */
const BodyRecord *body_mods_record(void);

/* The chunk HITS of the body model (15 radii) for hit_mode=model. A call with a record of another mode does nothing. */
void body_mods_set_model_hits(const float radii[15]);

#endif /* SR_BODY_MODS_H */
