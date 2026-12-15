/* The pose of a skinned model (slice S5c). The game gives a turn for each of its 15 bones and a place for the hips. A model has its own
 * skeleton and its own rest pose. For each bone the rig works out one fixed offset when the model loads: the smallest turn from the
 * direction of the limb in the model at rest to the direction of the same limb in the game at rest. The world turn of a joint with a bone
 * is then (turn of the bone) * (offset) * (turn of the joint at rest). A joint with no bone follows its parent as the file says. The
 * reference of the rule, and its tests, are in tools/skin_retarget.py. Matrices are 3x3, row by row.
 *
 * The rig and the weights come from a file that media_check_csm has checked, so the counts are right. Every function here works with
 * fixed arrays and takes no memory. */
#ifndef SR_COMMON_SKIN_POSE_H
#define SR_COMMON_SKIN_POSE_H

#include <stddef.h>
#include <stdint.h>

#include "media_check.h"

typedef struct SkinRig {
    uint32_t joints;
    int32_t parent[MEDIA_SKIN_MAX_JOINTS];
    int32_t bone[MEDIA_SKIN_MAX_JOINTS];          /* the bone of the game, or -1 (a bone belongs to its first joint only) */
    float local_t[MEDIA_SKIN_MAX_JOINTS][3];      /* the move of a joint in the space of its parent */
    float local_r[MEDIA_SKIN_MAX_JOINTS][9];      /* its turn in the space of its parent */
    float rest_r[MEDIA_SKIN_MAX_JOINTS][9];       /* the world turn at rest */
    float rest_t[MEDIA_SKIN_MAX_JOINTS][3];       /* the world place at rest */
    int32_t joint_of_bone[MEDIA_SKIN_BONES];
    float offset[MEDIA_SKIN_BONES][9];            /* the fixed turn of each bone */
} SkinRig;

/* The matrix that takes a point at rest to the same point in a pose: p' = r * p + t. */
typedef struct SkinJoint {
    float r[9];
    float t[3];
} SkinJoint;

/* Build the rig from a checked model that has the 15 bones. Return NULL, or the reason that the model cannot be posed by the game. */
const char *skin_rig_build(SkinRig *rig, const CsmView *view);

/* The skin matrices of a pose. turn[b] is the world turn of bone b of the game from its rest (the three axes of the frame of the bone as
 * the columns), and hips is the place of the hips bone. out holds rig->joints matrices. */
void skin_rig_pose(const SkinRig *rig, const float turn[MEDIA_SKIN_BONES][9], const float hips[3], SkinJoint *out);

/* Move the vertices of a model. skin is the SKIN chunk (8 bytes for each vertex). rest_normal and out_normal may be NULL. */
void skin_apply(const SkinJoint *joints, const uint8_t *skin, uint32_t count, const float *rest_pos, const float *rest_normal,
                float *out_pos, float *out_normal);

#endif /* SR_COMMON_SKIN_POSE_H */
