/* The types and the memory of libogg and libvorbis. This file is of OverRosa: it takes the place of ogg/os_types.h of libogg.
 *
 * The libraries take their memory with these four names, so a file of a server cannot take more than the budget of its decoder
 * (src/client/audio/ogg_memory.h). */
#ifndef _OS_TYPES_H
#define _OS_TYPES_H

#include <stddef.h>
#include <stdint.h>

void *ogg_memory_take(size_t size);
void *ogg_memory_take_clear(size_t count, size_t size);
void *ogg_memory_resize(void *old, size_t size);
void ogg_memory_give_back(void *old);

#define _ogg_malloc ogg_memory_take
#define _ogg_calloc ogg_memory_take_clear
#define _ogg_realloc ogg_memory_resize
#define _ogg_free ogg_memory_give_back

typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;

#endif /* _OS_TYPES_H */
