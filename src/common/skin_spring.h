/* Spring bones (slice S5c): the secondary motion of hair, a skirt or a tail. The chunk SPRG of a model lists chains of joints (the layout is in
 * media_check.h). The first joint of a chain is the pivot and follows the body. Each next joint hangs from the one before it: it keeps its
 * speed (drag), it is pulled back to its place at rest (stiffness) and down (gravity), and its distance to the joint before it stays the same.
 * This is the model of VRM spring bones (VRMC_springBone), a verlet step for each joint.
 *
 * The step works in the space of the model. When the model moves in the world, the caller gives the shift of the frame, so the chain stays
 * behind and swings. A step with a jump of the pivot, a time that is not finite or a place that is not finite puts the chain back at rest, so
 * a teleport does not throw the hair away. A joint turns by the segment that comes into it, so a mesh that is skinned to it follows the chain.
 *
 * The chains hit the colliders of the model (spheres that are fixed to joints, from the VRM colliders) and, when the caller gives one, a floor.
 *
 * It reads a model that media_check_csm checked. It takes no memory. */
#ifndef SR_COMMON_SKIN_SPRING_H
#define SR_COMMON_SKIN_SPRING_H

#include "skin_clip.h"

/* How far a joint stays from the surface that it hit, in units of the model (the thickness of the hair). */
#define SPRING_THICKNESS 0.015f
/* The most that a segment can turn from its rest direction, as the pivot holds it: the cosine of 70 degrees. A tail in front of a body that walks
 * back, or hair in a jump, swings as far as the side and does not fold through the body. */
#define SPRING_MAX_TURN_COS 0.3420f
/* How many times a joint is pushed out of the colliders and pulled back to its length in one step. */
#define SPRING_ROUNDS 3
/* A joint that starts inside a collider (hair on a head) stays no closer to its center than this part of its distance at rest, and not at all
 * when that distance is shorter than SPRING_DEPTH_MIN. */
#define SPRING_DEPTH_KEEP 0.9f
#define SPRING_DEPTH_MIN 0.02f
/* A touch of a segment with a sphere that is nearer to the joint before than this part of the segment is pushed as a touch at this part, so the push is
 * at most 1 / SPRING_SEGMENT_MIN of the depth. */
#define SPRING_SEGMENT_MIN 0.25f

/* The state of the chains of one model: where each joint is, and where it was in the step before. One state for each person that wears the model. */
typedef struct SpringState {
    float cur[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS][3];
    float prev[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS][3];
    /* The colliders that a joint was inside of when the chain was put at rest. A tail starts inside the hips of its body, and hair lies in the head,
     * so those spheres do not push the joint out to the surface. They only keep it from going deeper than it was. */
    uint32_t skip[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS];
    /* The same for the segment that ends at a joint: the colliders that the segment touched at rest. A lock of hair that lies in the head is not pushed
     * out of it. The other colliders keep the whole segment out, not only its end points. */
    uint32_t skip_segment[MEDIA_SPRG_MAX_CHAINS][MEDIA_SPRG_MAX_JOINTS];
    int ready;
    float accum;            /* the time that is not spent in a step yet */
    int has_floor;
    float floor;            /* the height of the floor */
    unsigned tune_mask;     /* bit 0: stiffness, bit 1: drag, bit 2: gravity of every chain come from "tune" and not from the model */
    float tune[3];
    /* For a log: what the last call did. The steps that ran, and how many joints ended inside a collider that should push them out. */
    int last_passes;
    int last_inside;
} SpringState;

/* The time of one step of the chains, in seconds (60 steps for each second). */
#define SPRING_STEP (1.0f / 60.0f)
/* A frame that is this much shorter than a step still runs the step (the clock does not give exact numbers). */
#define SPRING_STEP_TOLERANCE 0.0002f
/* The longest time of one call, in seconds. A longer time (a pause of the game) is cut to it. */
#define SPRING_MAX_STEP 0.1f
/* The most steps that one call runs. */
#define SPRING_MAX_PASSES 6
/* A pivot that is farther than this from its place in the step before is a jump: the chains go back to rest. */
#define SPRING_MAX_JUMP 2.0f

/* Put the chains back at rest at the next step, and clear the tune. */
void skin_spring_reset(SpringState *state);

/* Replace a number of every chain with a value of the person who runs the game (a body that swings more or less than its author made it). The values
 * are cut to the range of the chunk. mask has the bits of skin_spring_step: 1 stiffness, 2 drag, 4 gravity. */
void skin_spring_tune(SpringState *state, unsigned mask, float stiffness, float drag, float gravity);

/* Give the height of the floor (has_floor 0: no floor) in the space of the model. Call it before skin_spring_step. The chains stay above it. */
void skin_spring_floor(SpringState *state, int has_floor, float floor_height);

/* Move the chains by one step of dt seconds. pose is the skin matrices of the joints that the body or a clip moves (a joint of a chain that is not
 * the pivot is not read). shift is added to every stored place first (the move of the frame of the model, in the space of the model), or NULL.
 * down is the direction of gravity in the space of the model (a unit vector). out gets all the matrices of pose, and for each moving joint the
 * matrix of the chain. Return 1 when the model has chains, 0 when it has none (out is then a copy of pose). out and pose may be the same array. */
int skin_spring_step(SpringState *state, const SkinSkeleton *skeleton, const CsmView *view, const SkinJoint *pose, float dt, const float *shift,
                     const float down[3], SkinJoint *out);

#endif /* SR_COMMON_SKIN_SPRING_H */
