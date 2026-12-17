/* The bond solver. See bonds.c. */
#ifndef SR_BONDS_H
#define SR_BONDS_H

void bondsimulation2(void);

/* The slots in use, from the lowest number up. bondsimulation2 fills the lists once for each tick, so the 32 solver passes do not read the
 * empty slots of the pools. The lists are valid only while bondsimulation2 runs. */
extern int bond_active_objects[];
extern int bond_num_active_objects;

/* A test hook, NULL in normal play. When it is set, bondsimulation2 calls it after each pass with the largest velocity change of that pass (one
 * number for the particles and one for the bones of the humans). It tells how many of the 32 passes still change anything. */
extern void (*bond_pass_probe)(int pass, float particles, float bones, int over_a, int over_b, int total);

#endif /* SR_BONDS_H */
