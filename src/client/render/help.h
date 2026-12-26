/* The help lines of the screen. See help.c. */
#ifndef CL_RENDER_HELP_H
#define CL_RENDER_HELP_H

void __cdecl drawhelp(void);

#ifdef SR_CLIENT_NATIVE
#define HELP_HINT_NEW (-1) /* config.txt has no line about the hint yet */

/* 1: the player saw the hint. The key "helphintshown" of config.txt keeps it. */
extern int cl_help_hint_shown;

/* A frame with the help off: the line about F1 shows in the first minute of play of a new player, and then never again. */
void help_hint_draw(void);
/* The player has the help on, so the hint has no more use. */
void help_hint_end(void);
#endif

#endif /* CL_RENDER_HELP_H */
