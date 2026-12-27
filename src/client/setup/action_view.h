/* What the actions of the mods show in a local game. See action_view.c. */
#ifndef CL_SETUP_ACTION_VIEW_H
#define CL_SETUP_ACTION_VIEW_H

/* Give the actions of the game their output (game/actions.h). In a game of a server the packets do this, and no action runs here. */
void action_view_install(void);

#endif /* CL_SETUP_ACTION_VIEW_H */
