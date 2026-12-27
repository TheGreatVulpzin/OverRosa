/* A local stand in for libFuzzer: read the seed files, mutate them at random and call the fuzz target. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#ifdef _WIN32
/* Print where the program stopped, as addresses inside the module. Match them with the /MAP file of the link. */
static LONG WINAPI report_crash(EXCEPTION_POINTERS *info)
{
    void *frames[24];
    USHORT count, k;
    unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);

    printf("crash %08lx at rva %lx, access address %p\n", info->ExceptionRecord->ExceptionCode,
           (unsigned long)((unsigned char *)info->ExceptionRecord->ExceptionAddress - base),
           info->ExceptionRecord->NumberParameters > 1 ? (void *)info->ExceptionRecord->ExceptionInformation[1] : NULL);
    count = CaptureStackBackTrace(0, 24, frames, NULL);
    for (k = 0; k < count; k++)
        printf("  frame rva %lx\n", (unsigned long)((unsigned char *)frames[k] - base));
    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

static uint64_t state = 88172645463325252ull;

static uint32_t rnd(void)
{
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return (uint32_t)(state >> 11);
}

int main(int argc, char **argv)
{
    long iterations = atol(argv[1]), i;
#ifdef _WIN32
    SetUnhandledExceptionFilter(report_crash);
#endif
    int a, seeds = argc - 2;
    /* FUZZ_SEED gives other mutations, so more than one run can work at the same time. */
    if (getenv("FUZZ_SEED") != NULL)
        state ^= (uint64_t)strtoul(getenv("FUZZ_SEED"), NULL, 10) * 0x9E3779B97F4A7C15ull;
    uint8_t *buf[64];
    size_t len[64];

    if (seeds > 64)
        seeds = 64;
    for (a = 0; a < seeds; a++) {
        FILE *f = fopen(argv[a + 2], "rb");

        if (!f)
            return 2;
        fseek(f, 0, SEEK_END);
        len[a] = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        buf[a] = malloc(len[a] + 1);
        if (fread(buf[a], 1, len[a], f) != len[a])
            return 2;
        fclose(f);
        LLVMFuzzerTestOneInput(buf[a], len[a]);
    }
    for (i = 0; i < iterations; i++) {
        int s = (int)(rnd() % (uint32_t)seeds), k, edits = 1 + (int)(rnd() % 6);
        size_t n = len[s];
        uint8_t *m = malloc(n + 8);

        memcpy(m, buf[s], n);
        for (k = 0; k < edits; k++) {
            uint32_t kind = rnd() % 6;
            size_t at = n ? rnd() % n : 0;

            if (kind == 0 && n)
                m[at] ^= (uint8_t)(1u << (rnd() % 8));
            else if (kind == 1 && n)
                m[at] = (uint8_t)rnd();
            else if (kind == 2 && n > 1)
                n = at + 1;
            else if (kind == 3 && n > 140)
                m[4 + rnd() % 124] = (uint8_t)rnd(); /* the header of a DDS file */
            else if (kind == 4 && n)
                m[at] = (uint8_t)(rnd() % 2 ? 0xff : 0);
            else {
                m[n] = (uint8_t)rnd();
                n++;
            }
        }
        if (getenv("FUZZ_LAST") != NULL) {
            char name[512];
            FILE *mark;

            snprintf(name, sizeof name, "%s.i", getenv("FUZZ_LAST"));
            mark = fopen(name, "wb");
            if (mark) {
                fprintf(mark, "%ld", i);
                fclose(mark);
            }
        }
        /* Keep the input before the call, so a crash leaves the file that caused it. */
        if (getenv("FUZZ_LAST") != NULL) {
            FILE *last = fopen(getenv("FUZZ_LAST"), "wb");

            if (last) {
                fwrite(m, 1, n, last);
                fclose(last);
            }
        }
        LLVMFuzzerTestOneInput(m, n);
        free(m);
    }
    printf("ran %ld mutations over %d seeds, no crash\n", iterations, seeds);
    return 0;
}
