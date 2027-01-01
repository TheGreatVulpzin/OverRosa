/* The memory of one OGG decoder, with a limit. See ogg_memory.c. */
#ifndef CL_AUDIO_OGG_MEMORY_H
#define CL_AUDIO_OGG_MEMORY_H

#include <setjmp.h>
#include <stddef.h>

typedef struct OggBlock OggBlock;

typedef struct OggMemory {
    OggBlock *blocks;
    size_t used, most; /* bytes, now and at the highest moment */
    jmp_buf out;       /* where a call of the library ends when it asks for too much */
} OggMemory;

/* From here on the library takes its memory from "memory". NULL: it gets none. */
void ogg_memory_use(OggMemory *memory);
/* Give back all blocks. */
void ogg_memory_free(OggMemory *memory);

#endif /* CL_AUDIO_OGG_MEMORY_H */
