/* Spring bones (slice S5c): the secondary motion of hair, a skirt or a tail. The chunk SPRG of a model lists chains of joints (the layout is in
 * media_check.h). The first joint of a chain is the pivot and follows the body. Each next joint hangs from the one before it: it keeps its
 * speed (drag), it is pulled back to its place at rest (stiffness) and down (gravity), and its distance to the joint before it stays the same.
 * This is the model of VRM spring bones (VRMC_springBone), a verlet step for each joint.
 *
 * The step works in the space of the model. When the model moves in the world, the caller gives the shift of the frame, so the chain stays
 * behind and swings. A step with a jump of the pivot, a time that is not finite or a place that is not finite puts the chain back at rest, so
 * a teleport does not throw the hair away. A joint turns by the segment that comes into it, so a mesh that is skinned to it follows the chain.
 *
 * It reads a model that media_check_csm checked. It takes no memory. */
#ifndef SR_COMMON_SKIN_SPRING_H
#define SR_COMMON_SKIN_SPRING_H

#include "skin_clip.h"

/* The state of the chains of one model: where each joint is, and where it was in the step before. One state for each person that wears the model. */
typedef struct SpringState {
    float cur[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS][3];
    float prev[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS][3];
    int ready;
} SpringState;

/* The longest time of one step, in seconds. A longer time (a pause of the game) is cut to it. */
#define SPRING_MAX_STEP 0.05f
/* A pivot that is farther than this from its place in the step before is a jump: the chains go back to rest. */
#define SPRING_MAX_JUMP 2.0f

/* Put the chains back at rest at the next step. */
void skin_spring_reset(SpringState *state);

/* Move the chains by one step of dt seconds. pose is the skin matrices of the joints that the body or a clip moves (a joint of a chain that is not
 * the pivot is not read). shift is added to every stored place first (the move of the frame of the model, in the space of the model), or NULL.
 * down is the direction of gravity in the space of the model (a unit vector). out gets all the matrices of pose, and for each moving joint the
 * matrix of the chain. Return 1 when the model has chains, 0 when it has none (out is then a copy of pose). out and pose may be the same array. */
int skin_spring_step(SpringState *state, const SkinSkeleton *skeleton, const CsmView *view, const SkinJoint *pose, float dt, const float *shift,
                     const float down[3], SkinJoint *out);

#endif /* SR_COMMON_SKIN_SPRING_H */
