/* The clips of a skinned model (slice S5c). A clip is a list of tracks. A track moves one joint with rotation keys and position keys (the
 * layout is in media_check.h). The sampler gives the skin matrices of a pose at a time, so the same skin_apply that poses a human can draw a
 * prop that moves: a bolt, a door, a rotor. Rotation keys use spherical interpolation, position keys use linear interpolation, and a time
 * before the first key or after the last one holds that key. A joint with no track, or with no key of a kind, keeps its rest value.
 *
 * It reads a model that media_check_csm checked, so the counts are right. It takes no memory: a skeleton is a fixed array. */
#ifndef SR_COMMON_SKIN_CLIP_H
#define SR_COMMON_SKIN_CLIP_H

#include "skin_pose.h"

typedef struct SkinSkeleton {
    uint32_t joints;
    int32_t parent[MEDIA_SKIN_MAX_JOINTS];
    float local_t[MEDIA_SKIN_MAX_JOINTS][3];
    float local_q[MEDIA_SKIN_MAX_JOINTS][4]; /* x, y, z, w */
    float rest_r[MEDIA_SKIN_MAX_JOINTS][9];
    float rest_t[MEDIA_SKIN_MAX_JOINTS][3];
} SkinSkeleton;

/* Read the joints of the model, in their rest pose. Any skeleton works: the model does not need the 15 bones of the human. Return NULL, or the
 * reason that it cannot. */
const char *skin_skeleton_build(SkinSkeleton *skeleton, const CsmView *view);

/* The number of a clip by name, or -1. */
int skin_clip_find(const CsmView *view, const char *name);

/* The length of a clip in seconds, or 0 when the number is wrong. */
float skin_clip_length(const CsmView *view, int clip);

/* The skin matrices of a clip at a time, for skin_apply (out holds skeleton->joints matrices). With loop 1 the time wraps at the length. Return
 * 0 when the clip number is wrong. */
int skin_clip_pose(const SkinSkeleton *skeleton, const CsmView *view, int clip, float time, int loop, SkinJoint *out);

#endif /* SR_COMMON_SKIN_CLIP_H */
