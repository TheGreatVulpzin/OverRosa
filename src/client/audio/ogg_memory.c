/* The memory that libogg and libvorbis take (third_party/vorbis/include/ogg/os_types.h).
 *
 * A few bytes of an OGG file can ask for gigabytes, and the libraries do not check each answer. So a request over the budget does not come back
 * with NULL: it leaves the library with longjmp, and the decoder gives back all its blocks. Only one thread decodes at a time.
 */
#include "audio/ogg_memory.h"

#include <stdlib.h>
#include <string.h>

#include <ogg/os_types.h>

/* A song of two channels takes less than 1 MB. */
#define BUDGET ((size_t)16 * 1024 * 1024)

struct OggBlock {
    OggBlock *next, *before;
    size_t size;
    size_t unused; /* the block after this head starts at a place that fits every type */
};

static OggMemory *current;

void ogg_memory_use(OggMemory *memory)
{
    current = memory;
}

static void unlink_block(OggBlock *b)
{
    if (b->before != NULL)
        b->before->next = b->next;
    else
        current->blocks = b->next;
    if (b->next != NULL)
        b->next->before = b->before;
    current->used -= b->size;
}

static void *link_block(OggBlock *b, size_t size)
{
    b->size = size;
    b->before = NULL;
    b->next = current->blocks;
    if (b->next != NULL)
        b->next->before = b;
    current->blocks = b;
    current->used += size;
    if (current->used > current->most)
        current->most = current->used;
    return b + 1;
}

void *ogg_memory_take(size_t size)
{
    OggBlock *b;

    if (current == NULL)
        abort();
    b = size <= BUDGET - current->used ? malloc(sizeof *b + size) : NULL;
    if (b == NULL)
        longjmp(current->out, 1);
    return link_block(b, size);
}

void *ogg_memory_take_clear(size_t count, size_t size)
{
    void *block;

    if (size != 0 && count > BUDGET / size)
        count = BUDGET / size + 1; /* too much in each case */
    block = ogg_memory_take(count * size);
    memset(block, 0, count * size);
    return block;
}

void *ogg_memory_resize(void *old, size_t size)
{
    const size_t before = old != NULL ? ((OggBlock *)old - 1)->size : 0;
    void *block = ogg_memory_take(size);

    if (old != NULL) {
        memcpy(block, old, before < size ? before : size);
        ogg_memory_give_back(old);
    }
    return block;
}

void ogg_memory_give_back(void *old)
{
    if (old == NULL)
        return;
    unlink_block((OggBlock *)old - 1);
    free((OggBlock *)old - 1);
}

void ogg_memory_free(OggMemory *memory)
{
    while (memory->blocks != NULL) {
        OggBlock *next = memory->blocks->next;

        free(memory->blocks);
        memory->blocks = next;
    }
    memory->used = 0;
}
