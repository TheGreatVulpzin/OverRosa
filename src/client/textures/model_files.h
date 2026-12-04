/* The model files of the client. See model_files.c. */
#ifndef CL_TEXTURES_MODEL_FILES_H
#define CL_TEXTURES_MODEL_FILES_H

#include "sr_types.h"

void __cdecl savemodelcsm(int model, const char *name);
int __cdecl loadmodelcsm(int model, const char *name);
/* The same reader for a file that the asset layer chose already: a game path of the model folder, or the
 * path of a mod file or of a cache file. Return 1 when the file passes every check. */
int loadmodelcsm_file(int model, const char *path);

#endif /* CL_TEXTURES_MODEL_FILES_H */
