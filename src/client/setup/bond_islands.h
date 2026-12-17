/* Islands of bonds for a solver on more than one thread (slice S13). See bond_islands.c. */
#ifndef SR_BOND_ISLANDS_H
#define SR_BOND_ISLANDS_H

/* Reads the switches (SR_ISLAND_LOG=path) and sets the hooks of the solver. Call it once, before the first tick. */
void bond_islands_install(void);

#endif /* SR_BOND_ISLANDS_H */
