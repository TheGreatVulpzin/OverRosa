/* The identifiers of the models, textures and sounds. See asset_ids.c. */
#ifndef SR_ASSET_IDS_H
#define SR_ASSET_IDS_H

void assign_asset_ids(void);

/* The model and the texture of a human. The first humans use the slots of the lists of the original game. A human above
 * them has a slot in the table above the registries (content_limits.h, CONTENT_MODEL_HUMAN_FIRST). */
int human_model_id(int human);
int human_texture_id(int human);

#endif /* SR_ASSET_IDS_H */
