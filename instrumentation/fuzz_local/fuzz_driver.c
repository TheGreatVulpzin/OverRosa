/* A local stand in for libFuzzer: read the seed files, mutate them at random and call the fuzz target. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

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
    int a, seeds = argc - 2;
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
        LLVMFuzzerTestOneInput(m, n);
        free(m);
    }
    printf("ran %ld mutations over %d seeds, no crash\n", iterations, seeds);
    return 0;
}
