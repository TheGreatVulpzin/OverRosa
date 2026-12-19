/* Force included: every malloc block ends exactly at the end of a page, and the next page cannot be read or written. A read or a write past the end of a block stops the program at once, as AddressSanitizer would. */
#include <stdlib.h>

/* A harness checks this to know that malloc and free have a block header here, so it must make its own realloc. */
#define GUARD_ALLOC 1
#include <string.h>
#include <windows.h>

static void *guard_malloc(size_t size)
{
    SYSTEM_INFO info;
    size_t page, pages, total;
    unsigned char *base, *end;
    DWORD old;

    GetSystemInfo(&info);
    page = info.dwPageSize;
    pages = (size + sizeof(size_t) + page - 1) / page;
    total = (pages + 1) * page;
    base = VirtualAlloc(NULL, total, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (base == NULL)
        return NULL;
    VirtualProtect(base + pages * page, page, PAGE_NOACCESS, &old);
    end = base + pages * page;
    *(size_t *)(end - size - sizeof(size_t)) = size;
    return end - size;
}

static void guard_free(void *p)
{
    if (p != NULL) {
        unsigned char *q = p;
        size_t size = *(size_t *)(q - sizeof(size_t));
        SYSTEM_INFO info;
        size_t page;

        GetSystemInfo(&info);
        page = info.dwPageSize;
        /* the block starts inside the first page of the region: find the region base */
        VirtualFree((void *)(((size_t)(q + size) - ((size + sizeof(size_t) + page - 1) / page) * page)), 0, MEM_RELEASE);
    }
}

static void *guard_calloc(size_t n, size_t m)
{
    void *p = guard_malloc(n * m);

    if (p != NULL)
        memset(p, 0, n * m);
    return p;
}

#define malloc guard_malloc
#define free guard_free
#define calloc guard_calloc
