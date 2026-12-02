/* The textures that the client makes at the start of the game. See textures.c. */
#ifndef CL_TEXTURES_TEXTURES_H
#define CL_TEXTURES_TEXTURES_H

#include <stdint.h>

uint32_t pack_pixel(int red, int green, int blue, int alpha);
int addwindowatlas(int texture, int type);
void texture_from_image(int texture, int wrap_s, int wrap_t, int mag_filter, int min_filter);
void __cdecl generatemipmap(int texture);
void __cdecl generatetexture(int texture, int mipmap, int wrap_s, int wrap_t, int mag_filter, int min_filter);
/* Make again each generated texture whose picture (the file of a mod) changed. Call it on the main
 * thread. Return the number of textures made again. */
int generated_textures_reload_changed(void);
void __cdecl generatetexture_randomvec(int texture);
void __cdecl generatetexture_carpet(int material);
void __cdecl generatetexture_billboard(int material);
void __cdecl generatetexture_newspaper(void);
void __cdecl generatematerialwindowtexture(int material, int mipmap, int wrap_s, int wrap_t, int mag_filter,
                                           int min_filter);
void __cdecl generatehumantexture(int human);
void __cdecl generatematerialtexture(int material, int mipmap, int wrap_s, int wrap_t, int mag_filter,
                                     int min_filter);

#endif /* CL_TEXTURES_TEXTURES_H */
