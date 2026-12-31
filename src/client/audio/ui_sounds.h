/* The sounds of the menus (the records with type=ui). See ui_sounds.c. */
#ifndef CL_AUDIO_UI_SOUNDS_H
#define CL_AUDIO_UI_SOUNDS_H

#include "ui_records.h"

/* Read the records of the active mods. Call it after the effects. */
void ui_sounds_reload(void);

/* Say that something happened. Any thread can call it. The sound starts with the next frame, and two of the same event in one frame are one sound. */
void ui_sound(UiEvent event);

/* The records, for the music (sound_loops.c). */
const UiCatalog *ui_sounds_catalog(void);

/* Start the sounds of the frame. "menu" says if a menu of the game is open now, for the events open and close. */
void ui_sounds_frame(int menu);

#endif /* CL_AUDIO_UI_SOUNDS_H */
