/* The bond solver. See bonds.c. */
#ifndef SR_BONDS_H
#define SR_BONDS_H

void bondsimulation2(void);

/* The slots in use, from the lowest number up. bondsimulation2 fills the lists once for each tick, so the 32 solver passes do not read the
 * empty slots of the pools. The lists are valid only while bondsimulation2 runs. */
extern int bond_active_objects[];
extern int bond_num_active_objects;

#endif /* SR_BONDS_H */
