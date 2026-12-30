/* The skinned body of the humans (slice S5c). See skin_body.c. */
#ifndef CL_TEXTURES_SKIN_BODY_H
#define CL_TEXTURES_SKIN_BODY_H

#include "body_catalog.h"
#include "body_records.h"
#include "sr_types.h"
#include "wire.h"

/* Read the files of the body once: the parts model/<name>_0.csm, model/<name>_1.csm and so on, with the pictures
 * model/<name>_N.png. Return the number of parts, or 0 when there is no body or a file fails a check. A later call does nothing. */
int skin_body_load(const char *name);

/* Forget every body, so the next load reads the files of the mods that are active then. Call it when the mods change. */
void skin_body_unload(void);

/* Load every body for humans of the catalog (S5d): up to CONTENT_SKIN_BODIES, numbered from 1 as the packet 0x70 counts them. The name of the files is
 * the model of the record, and the keys of the record win over model/<name>.ini. Return the number of bodies that loaded. */
int skin_body_load_catalog(const BodyCatalog *catalog);

/* The texture number of a part of a body (the number from 1) in a set of pictures (0 is the set of the model). */
int skin_body_slot_texture(int number, int part, int set);

/* Choose the body of a human (S5d) from its appearance: the number, the parts, the set of pictures and the scale. NULL, or a field that the
 * appearance does not set, gives the default: the body with default=true and the values of its record. The body 255, no default body, and a body that did not load draw the base
 * model. */
void skin_body_set(int human, const WireAppearance *appearance);

/* The chunk HITS of the default body: copy the 15 radii and return 1, or return 0 when there is none. */
int skin_body_model_hits(float radii[15]);

/* The number of parts of the body that a human wears, or 0 when it wears none. */
int skin_body_parts(int human);

/* Pose the body of one human from its 15 bones. first_person is 1 when the player looks out of the eyes of this human: only the groups that
 * the file of settings names are drawn then (see skin_body.c). Return 0 when the human has no body of its own (index past
 * CONTENT_SKIN_HUMANS, or no body loaded). */
int skin_body_pose(int human, const Human *state, int first_person);

/* Tell the body how far its human is from the camera, in units of the game. Call it before skin_body_pose for each human. A human farther than the first
 * distance has no spring bones (the hair stays at rest and follows the head). A human farther than the second distance has no body of its own:
 * skin_body_pose returns 0, and the game draws its base model. Both limits have a margin, so a human at the edge does not flicker. The own body of the
 * player (first person) is always whole. The defaults are 40 and 120. SR_SKIN_LOD="40,120" changes them, and a 0 turns that step off. */
void skin_body_distance(int human, float distance);

/* 1 when a human that is seen in first person still shows some part of its body. */
int skin_body_first_person_shows(int human);

/* The shift of a held item. With the setting hands=follow, an item that the game holds at its hand bone is moved to the hand of the model:
 * the shift is the place of the wrist of the model minus the place of the wrist bone of the game, for the wrist nearest to the item. Return 0
 * when there is no shift (another setting, no pose, or no wrist near the item). */
int skin_body_grip(int human, const vec3 *item, vec3 *shift);

/* 1 when the human shows this part of its body. A part that is off has no model. */
int skin_body_part_shows(int human, int part);

/* The model number and the texture number of a part. */
int skin_body_model(int human, int part);
/* The whole body of a human, drawn hidden for its shadow only. Written by skin_body_pose when first_person is 1, or when a part has a HIDE
 * chunk (see skin_body_separate_shadow). */
int skin_body_shadow_model(int human, int part);
/* 1 when the body that is seen has holes in every view (the skin under cloth), so its shadow comes from the whole hidden body. */
int skin_body_separate_shadow(int human);
int skin_body_texture(int human, int part);

#endif /* CL_TEXTURES_SKIN_BODY_H */
