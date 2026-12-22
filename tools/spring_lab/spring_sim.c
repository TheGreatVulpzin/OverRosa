/* The spring step of the game as a small library for the desktop tool tools/spring_lab (slice S5c). It wraps src/common/skin_spring.c without
 * a change, so the tool shows what the game does. The tool passes the bytes of a part file. All state is in a handle, and the library takes
 * no memory beyond it. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "media_check.h"
#include "skin_spring.h"

#define EXPORT __declspec(dllexport)

typedef struct Sim {
    uint8_t *bytes;
    size_t size;
    CsmView view;
    SkinSkeleton skeleton;
    SpringState state;
} Sim;

/* Load a part file. Return a handle, or NULL. On a refusal the reason goes in "why" (a buffer of why_size bytes, may be NULL). */
EXPORT Sim *sim_load(const uint8_t *data, size_t size, char *why, size_t why_size)
{
    Sim *sim = (Sim *)calloc(1, sizeof *sim);
    const char *reason;

    if (sim == NULL)
        return NULL;
    sim->bytes = (uint8_t *)malloc(size ? size : 1);
    if (sim->bytes == NULL) {
        free(sim);
        return NULL;
    }
    memcpy(sim->bytes, data, size);
    sim->size = size;
    reason = media_check_csm(sim->bytes, size, &sim->view);
    if (reason == NULL && !sim->view.have_skel)
        reason = "the model has no skeleton";
    if (reason == NULL)
        reason = skin_skeleton_build(&sim->skeleton, &sim->view);
    if (reason != NULL) {
        if (why != NULL && why_size > 0) {
            strncpy(why, reason, why_size - 1);
            why[why_size - 1] = 0;
        }
        free(sim->bytes);
        free(sim);
        return NULL;
    }
    skin_spring_reset(&sim->state);
    return sim;
}

EXPORT void sim_free(Sim *sim)
{
    if (sim != NULL) {
        free(sim->bytes);
        free(sim);
    }
}

EXPORT int sim_joints(const Sim *sim) { return (int)sim->skeleton.joints; }
EXPORT int sim_chains(const Sim *sim) { return sim->view.have_spring ? (int)sim->view.springs : 0; }
EXPORT void sim_reset(Sim *sim) { skin_spring_reset(&sim->state); }
EXPORT void sim_floor(Sim *sim, int has_floor, float height) { skin_spring_floor(&sim->state, has_floor, height); }
EXPORT int sim_last_inside(const Sim *sim) { return sim->state.last_inside; }

/* One call of the step. pose and out hold 12 floats for each joint (r[9], t[3]), as the structure SkinJoint. Return what skin_spring_step returns. */
EXPORT int sim_step(Sim *sim, const float *pose, float dt, const float *shift, const float *down, float *out)
{
    return skin_spring_step(&sim->state, &sim->skeleton, &sim->view, (const SkinJoint *)pose, dt, shift, down, (SkinJoint *)out);
}

/* The place of each joint at rest (3 floats each) and its parent. */
EXPORT void sim_rest(const Sim *sim, float *place, int *parent)
{
    uint32_t j;

    for (j = 0; j < sim->skeleton.joints; j++) {
        memcpy(place + j * 3, sim->skeleton.rest_t[j], 12);
        parent[j] = sim->skeleton.parent[j];
    }
}
