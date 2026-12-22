/* The fuzzer of the picture decoder of the client (libFuzzer with AddressSanitizer): the PNG decoder and its inflate code
 * (src/client/image/png.c, zlib.c). The bytes are a PNG file from a server, so they are not trusted. The first byte picks the path:
 * 0 is load_png_limited, and 1 is the path of the client for a registry picture (loadimage), which runs media_check_png first and
 * then the plain decoder. The rest is the file. It goes to the decoder in a buffer of exactly its size, so a read past the end is an
 * error. Build and run it with tools\overfuzz.ps1. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "image/load.h"
#include "image/load_limited.h"
#include "media_check.h"
#include "sr_os.h"

/* The decoder runs on memory here, so the calls for files can be thin. The decoder opens no file of its own on this path. */
void *os_malloc(size_t size) { return malloc(size); }
void os_free(void *pointer) { free(pointer); }
#ifdef GUARD_ALLOC
/* The guard allocator has no realloc: a new block, a copy and a free keep each block guarded. The old size is in the word before the block. */
void *os_realloc(void *pointer, size_t size)
{
    void *block = malloc(size);

    if (block != NULL && pointer != NULL) {
        size_t old = *(size_t *)((unsigned char *)pointer - sizeof(size_t));

        memcpy(block, pointer, old < size ? old : size);
    }
    if (block != NULL)
        free(pointer);
    return block;
}
#else
void *os_realloc(void *pointer, size_t size) { return realloc(pointer, size); }
#endif
int os_fclose(void *file) { return file == NULL ? -1 : fclose((FILE *)file); }
int os_fgetc(void *file) { return fgetc((FILE *)file); }
size_t os_fread(void *buffer, size_t size, size_t count, void *file) { return fread(buffer, size, count, (FILE *)file); }
int os_fseek(void *file, long offset, int origin) { return fseek((FILE *)file, offset, origin); }
long os_ftell(void *file) { return ftell((FILE *)file); }
int os_feof(void *file) { return feof((FILE *)file); }
int os_fputc(int c, void *file) { return fputc(c, (FILE *)file); }
void *asset_open(const char *path) { (void)path; return NULL; }

#ifndef _MSC_VER
/* The decoder calls this function of the Windows C runtime when a check fails. A failed check stops the run, so the fuzzer reports it. */
void _wassert(const wchar_t *expression, const wchar_t *file, unsigned line)
{
    (void)expression;
    (void)file;
    (void)line;
    abort();
}
#endif

/* Largest picture the harness decodes: the shared image of the client has 4096 by 4096 points. */
#define FUZZ_MAX_SIDE 4096u
#define FUZZ_MAX_BYTES (16u << 20)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t *file;
    uint8_t *pixels;
    int x = 0, y = 0, comp = 0;

    if (size < 1)
        return 0;
    file = (uint8_t *)malloc(size - 1 > 0 ? size - 1 : 1);
    if (file == NULL)
        return 0;
    memcpy(file, data + 1, size - 1);
    if (data[0] % 2 == 0) {
        pixels = load_png_limited(file, size - 1, FUZZ_MAX_SIDE, FUZZ_MAX_BYTES, &x, &y, &comp, 4);
    } else {
        /* The client runs the shared rules first, so the decoder only sees a file that passed them. */
        pixels = media_check_png(file, size - 1) == NULL ? stbi_png_load_from_memory(file, (int)(size - 1), &x, &y, &comp, 4) : NULL;
    }
    if (pixels != NULL) {
        if (x <= 0 || y <= 0 || (uint32_t)x > FUZZ_MAX_SIDE || (uint32_t)y > FUZZ_MAX_SIDE)
            abort();
        stbi_image_free(pixels);
    }
    free(file);
    return 0;
}
