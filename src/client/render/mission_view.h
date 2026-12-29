/* The lines of a mission that the server told about (mission_mods.h), for the map page of the display. */
#ifndef SR_CLIENT_MISSION_VIEW_H
#define SR_CLIENT_MISSION_VIEW_H

#define MISSION_VIEW_LINES 48
#define MISSION_VIEW_LINE_SIZE 96

typedef struct MissionLines {
    int count;
    char text[MISSION_VIEW_LINES][MISSION_VIEW_LINE_SIZE];
    unsigned char is_done[MISSION_VIEW_LINES]; /* 1: the line of an objective that is complete */
} MissionLines;

/* Write the lines of the mission in a slot. Return 0 for an empty slot. */
int mission_view_lines(int slot, MissionLines *out);

/* The clock in hours of 12 and minutes, for a time in ticks (display.c). */
void clock_parts(int ticks, int *hour, int *minute_tens, int *minute_ones);

#endif /* SR_CLIENT_MISSION_VIEW_H */
