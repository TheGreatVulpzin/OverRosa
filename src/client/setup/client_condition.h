/* The conditions that a client asks on its own, for a sound (mod_condition.h). */
#ifndef SR_CLIENT_CONDITION_H
#define SR_CLIENT_CONDITION_H

#include "mod_condition.h"

/* Say if a condition is true for the player who watches this screen. A player with no body has the values of the human that the camera follows. */
int client_condition_true(const Condition *condition);

#endif /* SR_CLIENT_CONDITION_H */
