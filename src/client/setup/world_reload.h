/* Load the world files again when their files change. See world_reload.c. */
#ifndef CL_SETUP_WORLD_RELOAD_H
#define CL_SETUP_WORLD_RELOAD_H

/* Remember which files the world was made from: the city, and the lists of the blocks and of the
 * material pictures. Call it once, after the client loaded the city. */
void world_remember(void);

/* Load the city again when its file changed. A change of the list of the blocks or of the material
 * pictures cannot be applied: the numbers of the blocks and of the materials are made at the start,
 * so the call changes nothing and returns -1. Call it between rounds, when no game runs. Return the
 * number of parts that loaded again, or -1. */
int world_reload_changed(void);

#endif /* CL_SETUP_WORLD_RELOAD_H */
