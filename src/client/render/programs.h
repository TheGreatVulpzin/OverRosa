/* The shader programs of the renderer. See programs.c. */
#ifndef CL_RENDER_PROGRAMS_H
#define CL_RENDER_PROGRAMS_H

void __cdecl setupprogramobjects(void);
#define PROGRAM_EFFECT 10 /* the program of effect_draw.c. The other numbers are in programs.c */
#define PROGRAM_EFFECT_LIGHT 11 /* the programs of effect_light.c */
#define PROGRAM_LIGHT_SIDE 12
#define PROGRAM_MODEL_SIDE 13
int __cdecl compileprogramobject(int program, const char *vertex_source, const char *fragment_source);

#endif /* CL_RENDER_PROGRAMS_H */
