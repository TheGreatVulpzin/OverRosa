/* A compressed picture of a mod (.dds) in a number of the texture registry. See registry_dds.c. */
#ifndef CL_TEXTURES_REGISTRY_DDS_H
#define CL_TEXTURES_REGISTRY_DDS_H

#include <stddef.h>
#include <stdint.h>

/* The bytes start with the signature of a DDS file. */
int registry_dds_sniff(const uint8_t *bytes, size_t size);

/* Check the file with the shared rules (media_check_dds) and make the texture. With S3TC, the texture keeps the blocks and the card
 * decodes them. Without it, the first level is decoded into plain points. Return 1 when the texture is made. A file that fails a check
 * changes nothing. */
int registry_dds_load(int texture, const uint8_t *file, size_t size, int wrap);

/* The same for a file of the game: read the file, and when it is a DDS file make the texture with the given wrap (GL_REPEAT for a material).
 * Return 1 when the texture is made, and 0 when the file is missing or fails a check. */
int registry_dds_load_file(int texture, const char *path, int wrap);

/* Free the levels above the first one of a texture that holds blocks. The caller then replaces level 0. */
void registry_dds_release(int texture);

#endif /* CL_TEXTURES_REGISTRY_DDS_H */
