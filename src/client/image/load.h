/* Image loading by file or buffer. PNG is the only format. See load.c. */
#ifndef CL_IMAGE_LOAD_H
#define CL_IMAGE_LOAD_H
#include "sr_image_types.h"

char *stbi_failure_reason(void);
void stbi_image_free(void *pixels);

int stbi_png_test_file(void *file);
int stbi_png_test_memory(const uint8_t *buffer, int length);
uint8_t *stbi_png_load(const char *filename, int *x, int *y, int *comp, int requested);
uint8_t *stbi_png_load_from_file(void *file, int *x, int *y, int *comp, int requested);
uint8_t *stbi_png_load_from_memory(const uint8_t *buffer, int length, int *x, int *y, int *comp, int requested);
int stbi_png_info(const char *filename, int *x, int *y, int *comp);

uint8_t *stbi_load(const char *filename, int *x, int *y, int *comp, int requested);
uint8_t *stbi_load_from_file(void *file, int *x, int *y, int *comp, int requested);
uint8_t *stbi_load_from_memory(const uint8_t *buffer, int length, int *x, int *y, int *comp, int requested);

#endif
