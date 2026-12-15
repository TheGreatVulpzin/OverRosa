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
    int32_t owner[MEDIA_SKIN_MAX_JOINTS];         /* the bone of the joint, or of its nearest parent that has one, or -1 */
    float arm_scale[2];                           /* the factor that skin_rig_arm_scale found for each arm (1 when not used) */
    float arm_pivot[2][3];                        /* the shoulder of each arm at rest, before the fit */
    int32_t clavicle[2];                          /* the joint with no bone that is the parent of the upper arm joint (bone 3, bone 6), or -1 */
    float shoulder_share;                         /* the part of the turn of an upper arm that its clavicle follows, 0 to 1 (0: none) */
} SkinRig;

/* The matrix that takes a point at rest to the same point in a pose: p' = r * p + t. */
typedef struct SkinJoint {
    float r[9];
    float t[3];
} SkinJoint;

/* Build the rig from a checked model that has the 15 bones. Return NULL, or the reason that the model cannot be posed by the game. */
const char *skin_rig_build(SkinRig *rig, const CsmView *view);

/* A real shoulder lifts when the arm goes up, and the cloth that is bound to the clavicle goes with the arm. The game has no clavicle, so a
 * model that has one joint with no bone between the chest and each upper arm would keep that cloth on the chest. With shoulder_share above 0 the
 * clavicle joint follows that part of the turn of its upper arm (the reference is skin_retarget.pose). It does nothing for a model with no such joint. */

/* The length of an arm of the game, from the shoulder to the wrist, at rest. */
#define SKIN_GAME_ARM_LENGTH 0.75f

/* The arms of a model are as long as the model says. The rule gives a pose of the bones of the game, so a hand of the model may be away
 * from the hand bone, and an item that the game holds at the hand bone floats. One way to close the gap is to fit the arms to the game:
 * skin_rig_arm_scale finds one factor for each arm (the length of the arm of the game over the length of the arm of the model, kept from
 * 0.5 to 2), skin_fit_arm_vertices moves the vertices that the arm joints own, and skin_rig_arm_apply moves the joints. Call them in this order,
 * and call skin_fit_arm_vertices for every part of the model before skin_rig_arm_apply. */
void skin_rig_arm_scale(SkinRig *rig);
void skin_fit_arm_vertices(const SkinRig *rig, const uint8_t *skin, uint32_t count, float *pos);
void skin_rig_arm_apply(SkinRig *rig);

/* The place of a joint in a pose. */
void skin_joint_place(const SkinRig *rig, const SkinJoint *joints, uint32_t joint, float out[3]);

/* The skin matrices of a pose. turn[b] is the world turn of bone b of the game from its rest (the three axes of the frame of the bone as
 * the columns), and hips is the place of the hips bone. out holds rig->joints matrices. */
void skin_rig_pose(const SkinRig *rig, const float turn[MEDIA_SKIN_BONES][9], const float hips[3], SkinJoint *out);

/* Move the vertices of a model. skin is the SKIN chunk (8 bytes for each vertex). rest_normal and out_normal may be NULL. */
void skin_apply(const SkinJoint *joints, const uint8_t *skin, uint32_t count, const float *rest_pos, const float *rest_normal,
                float *out_pos, float *out_normal);

/* The same with dual quaternion skinning: a twist keeps the volume. joint_count is the number of matrices in "joints" (a vertex with a joint
 * number past it gets no weight from that joint). The matrices must be turns and shifts with no scale. */
void skin_apply_dual(const SkinJoint *joints, uint32_t joint_count, const uint8_t *skin, uint32_t count, const float *rest_pos,
                     const float *rest_normal, float *out_pos, float *out_normal);

#endif /* SR_COMMON_SKIN_POSE_H */
