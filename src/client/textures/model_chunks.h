/* The model files of version 2 (CSMo with chunks). See model_chunks.c. */
#ifndef CL_TEXTURES_MODEL_CHUNKS_H
#define CL_TEXTURES_MODEL_CHUNKS_H

#include <stddef.h>
#include <stdint.h>

/* The largest file of version 2. */
#define CSM2_MAX_FILE (1024 * 1024)

/* Read a whole file of version 2 (header included) into the model in work and store it as the
 * model number "model". Return 1 when every check passes. A file that fails a check changes nothing. */
int csm2_load(int model, const uint8_t *file, size_t size);

/* Write the model in work as a file of version 2. Call it before setupmodel: that function
 * renumbers the triangles. Return 1 when the file is written. */
int csm2_save_work(const char *path);

#endif /* CL_TEXTURES_MODEL_CHUNKS_H */
