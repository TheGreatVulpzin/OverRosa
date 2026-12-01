/* The badfiles scenario: give the file readers of the client files that a hostile server could send.
 * Each bad file must be refused and must change nothing. The valid files must load. The guard build
 * must report no write past a data object. */
#include <direct.h>
#include "image/load.h"
#include "image/load_limited.h"
#include "textures/model_files.h"

enum { BAD_MODEL_SLOT = 1000, BAD_MAX_BODY = 8192 };

typedef enum { BAD_PLAIN, BAD_NAN, BAD_INDEX, BAD_INFINITY } BadMode;

static int bad_failed;

static void bad_check(const char *name, int expected, int got)
{
    int ok = expected == got;

    fprintf(stderr, "SMOKE ASSERT %s %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        bad_failed++;
}

static int bad_write(const char *name, const void *data, size_t size)
{
    char path[128];
    FILE *file;

    snprintf(path, sizeof path, "model/%s", name);
    file = fopen(path, "wb");
    if (!file)
        return 0;
    if (size)
        fwrite(data, 1, size, file);
    fclose(file);
    return 1;
}

/* A model file whose header says header_verts and header_tris and whose body holds body_verts and
 * body_tris entries. Plain values are a valid model. */
static void bad_model(const char *name, const char *magic, uint32_t version, uint32_t header_verts,
                      uint32_t header_tris, uint32_t body_verts, uint32_t body_tris, BadMode mode)
{
    static unsigned char file[20 + 36 * 2 * 8193];
    unsigned char *at = file;
    uint32_t i, floats = 8;
    float value;

    memcpy(at, magic, 4);
    memcpy(at + 4, &version, 4);
    memcpy(at + 8, &header_verts, 4);
    memcpy(at + 12, &floats, 4);
    memcpy(at + 16, &header_tris, 4);
    at += 20;
    for (i = 0; i < body_verts * 9; i++) {
        value = (i % 9) < 3 ? (float)(i % 7) * 0.25f : ((i % 9) == 5 ? 1.0f : 0.0f);
        if (mode == BAD_NAN && i == 4)
            memset(&value, 0xff, sizeof value);
        if (mode == BAD_INFINITY && i == body_verts * 6)
            { uint32_t bits = 0x7f800000u; memcpy(&value, &bits, 4); }
        memcpy(at + i * 4, &value, 4);
    }
    at += body_verts * 36;
    for (i = 0; i < body_tris * 3; i++) {
        uint32_t index = body_verts ? i % body_verts : 0;

        if (mode == BAD_INDEX && i == 1)
            index = body_verts;
        memcpy(at + i * 4, &index, 4);
    }
    at += body_tris * 12;
    memset(at, 0, body_tris * 12);
    memset(at + body_tris * 12, 0xff, body_tris * 12);
    at += body_tris * 24;
    bad_write(name, file, (size_t)(at - file));
}

static void bad_load(const char *name, int expected)
{
    char label[96];
    int before = cl_data_modeltemp.num_verts;
    int got = loadmodelcsm(BAD_MODEL_SLOT, name);

    snprintf(label, sizeof label, "csm-%s", name);
    bad_check(label, expected, got);
    if (!expected) {
        snprintf(label, sizeof label, "csm-%s-unchanged", name);
        bad_check(label, before, cl_data_modeltemp.num_verts);
    }
}

/* Load a buffer with load_png_limited and check if it gave pixels. */
static void bad_png(const char *name, const unsigned char *data, size_t size, int expect_pixels,
                    uint32_t max_side, uint32_t max_bytes)
{
    char label[64];
    int x = 0, y = 0, comp = 0;
    uint8_t *pixels = load_png_limited(data, size, max_side, max_bytes, &x, &y, &comp, 4);

    snprintf(label, sizeof label, "png-%s", name);
    bad_check(label, expect_pixels, pixels != NULL);
    if (pixels)
        stbi_image_free(pixels);
}

static void bad_put32(unsigned char *data, size_t offset, uint32_t value)
{
    data[offset] = (unsigned char)(value >> 24);
    data[offset + 1] = (unsigned char)(value >> 16);
    data[offset + 2] = (unsigned char)(value >> 8);
    data[offset + 3] = (unsigned char)value;
}

/* The PNG cases: a real image of the game and changed copies of it. */
static void bad_images(void)
{
    enum { SIDE = 4096, BYTES = 16 << 20 };
    static const unsigned char jpeg[64] = {0xff, 0xd8, 0xff, 0xe0};
    FILE *file = fopen("texture/mouse01.png", "rb");
    unsigned char *real, *work;
    size_t size, got;
    uint32_t width;

    if (!file) {
        fprintf(stderr, "SMOKE ASSERT png-source FAIL\n");
        bad_failed++;
        return;
    }
    fseek(file, 0, SEEK_END);
    size = (size_t)ftell(file);
    fseek(file, 0, SEEK_SET);
    real = malloc(size);
    work = malloc(size);
    got = (real && work) ? fread(real, 1, size, file) : 0;
    fclose(file);
    if (got != size || size < 200) {
        fprintf(stderr, "SMOKE ASSERT png-source FAIL\n");
        bad_failed++;
        free(real);
        free(work);
        return;
    }
    width = ((uint32_t)real[16] << 24) | ((uint32_t)real[17] << 16) | ((uint32_t)real[18] << 8) | real[19];

    bad_png("valid", real, size, 1, SIDE, BYTES);
    bad_png("side-limit", real, size, 0, 1, BYTES);
    bad_png("byte-limit", real, size, 0, SIDE, 16);
    bad_png("empty", real, 0, 0, SIDE, BYTES);
    bad_png("null", NULL, size, 0, SIDE, BYTES);
    bad_png("truncated-20", real, 20, 0, SIDE, BYTES);
    bad_png("truncated-100", real, 100, 0, SIDE, BYTES);
    bad_png("truncated-half", real, size / 2, 0, SIDE, BYTES);
    bad_png("jpeg", jpeg, sizeof jpeg, 0, SIDE, BYTES);
    memcpy(work, real, size);
    work[0] ^= 0xff;
    bad_png("signature", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 8, 14);
    bad_png("ihdr-length", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    work[12] = 'X';
    bad_png("ihdr-type", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 16, 65536);
    bad_png("width-65536", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 16, 0xffffffffu);
    bad_png("width-max", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 20, 0);
    bad_png("height-zero", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 16, 4096);
    bad_put32(work, 20, 4096);
    bad_png("bytes-too-large", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    work[24] = 16;
    bad_png("depth-16", work, size, 0, SIDE, BYTES);
    memcpy(work, real, size);
    bad_put32(work, 16, width + 1);
    bad_png("wrong-width", work, size, 0, SIDE, BYTES);
    {
        /* The chunk after the header starts at byte 33. A chunk length is hostile input. */
        size_t at;

        for (at = 12; at + 8 < size; at++)
            if (memcmp(real + at, "IDAT", 4) == 0)
                break;
        memcpy(work, real, size);
        bad_put32(work, 33, 0xffffffffu);
        bad_png("chunk-length-max", work, size, 0, SIDE, BYTES);
        memcpy(work, real, size);
        bad_put32(work, 33, 0x80000000u);
        bad_png("chunk-length-2gb", work, size, 0, SIDE, BYTES);
        memcpy(work, real, size);
        bad_put32(work, 33, (uint32_t)size);
        bad_png("chunk-past-end", work, size, 0, SIDE, BYTES);
        if (at + 8 < size) {
            memcpy(work, real, size);
            bad_put32(work, at - 4, 0xfffffff0u);
            bad_png("idat-length-wrap", work, size, 0, SIDE, BYTES);
            memcpy(work, real, size);
            bad_put32(work, at - 4, (uint32_t)(size - at + 100000));
            bad_png("idat-past-end", work, size, 0, SIDE, BYTES);
        }
    }
    free(real);
    free(work);
}

/* The fuzzfiles scenario: change the bytes of real files at random and give the result to the
 * readers. The run stops after SR_SMOKE_FUZZ_SECONDS (60 if not set). A crash leaves the last case in
* the folder: model/fz_<seed>.csm. The same seed gives the same cases. SR_SMOKE_FUZZ_SKIP replays. */
enum { FZ_CAP = 1 << 20, FZ_CORPUS = 8, FZ_BATCH = 64 };

static uint32_t fz_state = 2463534242u;

static uint32_t fz_next(void)
{
    fz_state ^= fz_state << 13;
    fz_state ^= fz_state >> 17;
    fz_state ^= fz_state << 5;
    return fz_state;
}

static uint32_t fz_below(uint32_t limit)
{
    return limit ? fz_next() % limit : 0;
}

static const uint32_t fz_values[] = {0, 1, 2, 3, 13, 33, 4096, 4097, 8191, 8192, 8193, 0xffff, 0x10000, 0x20000000u,
                                     0x7fffffffu, 0x80000000u, 0xffffffffu, 0x3f800000u, 0x7f800000u,
                                     0xff800000u, 0x7fc00000u};

/* Change the bytes of data at random, one to four times. The size may change up to cap. */
static size_t fz_mutate(unsigned char *data, size_t size, size_t cap)
{
    uint32_t times = 1 + fz_below(4);

    while (times--) {
        uint32_t at, length, how = fz_below(7);

        switch (how) {
        case 0:
            if (size) data[fz_below((uint32_t)size)] ^= (unsigned char)(1u << fz_below(8));
            break;
        case 1:
            if (size) data[fz_below((uint32_t)size)] = (unsigned char)fz_next();
            break;
        case 2:
            if (size >= 4) {
                uint32_t value = fz_values[fz_below(sizeof fz_values / sizeof fz_values[0])];

                if (fz_below(2))
                    value = (value >> 24) | ((value >> 8) & 0xff00u) | ((value << 8) & 0xff0000u) | (value << 24);
                memcpy(data + fz_below((uint32_t)size - 3), &value, 4);
            }
            break;
        case 3:
            size = fz_below((uint32_t)size + 1);
            break;
        case 4:
            length = 1 + fz_below(16);
            if (size + length <= cap) {
                while (length--) data[size++] = (unsigned char)fz_next();
            }
            break;
        case 5:
            if (size > 16) {
                length = 1 + fz_below(16);
                at = fz_below((uint32_t)size - length);
                memmove(data + fz_below((uint32_t)size - length), data + at, length);
            }
            break;
        default:
            if (size > 16) {
                length = 1 + fz_below(16);
                memset(data + fz_below((uint32_t)size - length), (int)fz_below(256), length);
            }
            break;
        }
    }
    return size;
}

static unsigned char *fz_read(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data;

    *size = 0;
    if (!file)
        return NULL;
    data = malloc(FZ_CAP);
    if (data)
        *size = fread(data, 1, FZ_CAP, file);
    fclose(file);
    if (data && (*size == 0 || *size >= FZ_CAP)) {
        free(data);
        data = NULL;
        *size = 0;
    }
    return data;
}

static int fuzzfiles(void)
{
    static const char *const model_files[] = {"data/weapon/ak47.csm", "model/ok.csm"};
    static const char *const png_files[] = {"texture/mouse01.png", "texture/mic.png", "texture/twitter01.png",
                                            "texture/dotmatrixfont.png"};
    unsigned char *model_corpus[FZ_CORPUS], *png_corpus[FZ_CORPUS];
    size_t model_size[FZ_CORPUS], png_size[FZ_CORPUS];
    int models = 0, pngs = 0, i;
    unsigned char *work = malloc(FZ_CAP + 64);
    const char *seconds_text = getenv("SR_SMOKE_FUZZ_SECONDS");
    const char *seed_text = getenv("SR_SMOKE_FUZZ_SEED");
    unsigned seconds = seconds_text ? (unsigned)atoi(seconds_text) : 60;
    unsigned seed = seed_text ? (unsigned)strtoul(seed_text, NULL, 10) : (unsigned)GetTickCount();
    DWORD end, next_report;
    unsigned long long cases = 0, accepted = 0, model_cases = 0;
    /* SR_SMOKE_FUZZ_SKIP=n makes the cases up to number n without loading them. Then every case
     * after it is printed before it loads, so a crash names its case. */
    const char *skip_text = getenv("SR_SMOKE_FUZZ_SKIP");
    unsigned long long skip = skip_text ? strtoull(skip_text, NULL, 10) : 0;
    int replay = skip_text != NULL;
    char model_name[64], model_path[96];

    if (!work)
        return fail("no memory for the fuzz buffer");
    fz_state = seed ? seed : 1u;
    _mkdir("model");
    bad_model("ok.csm", "CSMo", 1, 4, 2, 4, 2, BAD_PLAIN);
    for (i = 0; i < (int)(sizeof model_files / sizeof model_files[0]); i++)
        if ((model_corpus[models] = fz_read(model_files[i], &model_size[models])) != NULL) models++;
    for (i = 0; i < (int)(sizeof png_files / sizeof png_files[0]); i++)
        if ((png_corpus[pngs] = fz_read(png_files[i], &png_size[pngs])) != NULL) pngs++;
    if (models == 0 || pngs == 0)
        return fail("the fuzz corpus has no file");
    snprintf(model_name, sizeof model_name, "fz_%u.csm", seed);
    snprintf(model_path, sizeof model_path, "model/%s", model_name);
    fprintf(stderr, "SMOKE FUZZ start seed=%u seconds=%u models=%d pngs=%d\n", seed, seconds, models, pngs);
    end = GetTickCount() + seconds * 1000u;
    next_report = GetTickCount() + 5000u;
    while ((int)(end - GetTickCount()) > 0) {
        int batch;

        fprintf(stderr, "SMOKE FUZZ batch %llu\n", cases + 1);
        for (batch = 0; batch < FZ_BATCH; batch++) {
            size_t size;
            int run;

            cases++;
            run = cases > skip;
            if (replay && run)
                fprintf(stderr, "SMOKE FUZZ case %llu\n", cases);
            if (fz_below(2)) {
                int pick = (int)fz_below((uint32_t)models);
                int before = cl_data_modeltemp.num_verts, got;

                memcpy(work, model_corpus[pick], model_size[pick]);
                size = fz_mutate(work, model_size[pick], FZ_CAP);
                if (!run)
                    continue;
                bad_write(model_name, work, size);
                got = loadmodelcsm(BAD_MODEL_SLOT, model_name);
                model_cases++;
                accepted += (unsigned)got;
                if (!got && before != cl_data_modeltemp.num_verts) {
                    fprintf(stderr, "SMOKE FUZZ a refused model changed the model in work (seed %u, case %llu)\n", seed, cases);
                    return fail("a refused model file changed the model in work");
                }
            } else {
                int pick = (int)fz_below((uint32_t)pngs);
                int x = 0, y = 0, comp = 0;
                uint8_t *pixels;

                memcpy(work, png_corpus[pick], png_size[pick]);
                size = fz_mutate(work, png_size[pick], FZ_CAP);
                if (!run)
                    continue;
                pixels = load_png_limited(work, size, 4096, 16u << 20, &x, &y, &comp, 4);
                if (pixels) { accepted++; stbi_image_free(pixels); }
            }
        }
        if ((int)(GetTickCount() - next_report) >= 0) {
            fprintf(stderr, "SMOKE FUZZ cases=%llu accepted=%llu\n", cases, accepted);
            next_report = GetTickCount() + 5000u;
        }
    }
    fprintf(stderr, "SMOKE FUZZ done seed=%u cases=%llu accepted=%llu model_cases=%llu\n", seed, cases, accepted, model_cases);
    remove(model_path);
    free(work);
    return shot("fuzzfiles");
}

static int badfiles(void)
{
    static const char long_name[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.csm";
    FILE *real;

    _mkdir("model");
    bad_model("ok.csm", "CSMo", 1, 4, 2, 4, 2, BAD_PLAIN);
    bad_model("max.csm", "CSMo", 1, 8192, 8192, 8192, 8192, BAD_PLAIN);
    bad_model("magic.csm", "CSMx", 1, 4, 2, 4, 2, BAD_PLAIN);
    bad_model("version.csm", "CSMo", 2, 4, 2, 4, 2, BAD_PLAIN);
    bad_model("zero_verts.csm", "CSMo", 1, 0, 2, 0, 2, BAD_PLAIN);
    bad_model("zero_tris.csm", "CSMo", 1, 4, 0, 4, 0, BAD_PLAIN);
    bad_model("over_verts.csm", "CSMo", 1, 8193, 2, 8193, 2, BAD_PLAIN);
    bad_model("over_tris.csm", "CSMo", 1, 4, 8193, 4, 8193, BAD_PLAIN);
    bad_model("huge_verts.csm", "CSMo", 1, 0x7fffffffu, 2, 4, 2, BAD_PLAIN);
    bad_model("neg_verts.csm", "CSMo", 1, 0xffffffffu, 2, 4, 2, BAD_PLAIN);
    bad_model("neg_tris.csm", "CSMo", 1, 4, 0xffffffffu, 4, 2, BAD_PLAIN);
    bad_model("wrap_verts.csm", "CSMo", 1, 0x20000000u, 2, 4, 2, BAD_PLAIN);
    bad_model("short.csm", "CSMo", 1, 5, 2, 4, 2, BAD_PLAIN);
    bad_model("long.csm", "CSMo", 1, 4, 2, 5, 2, BAD_PLAIN);
    bad_model("nan.csm", "CSMo", 1, 4, 2, 4, 2, BAD_NAN);
    bad_model("infinity.csm", "CSMo", 1, 4, 2, 4, 2, BAD_INFINITY);
    bad_model("index.csm", "CSMo", 1, 4, 2, 4, 2, BAD_INDEX);
    bad_write("header_only.csm", "CSMo\1\0\0\0", 8);
    bad_write("empty.csm", NULL, 0);

    bad_load("ok.csm", 1);
    bad_check("csm-ok-stored", 2, cl_data_model[BAD_MODEL_SLOT].num_tris);
    bad_load("max.csm", 1);
    bad_load("magic.csm", 0);
    bad_load("version.csm", 0);
    bad_load("zero_verts.csm", 0);
    bad_load("zero_tris.csm", 0);
    bad_load("over_verts.csm", 0);
    bad_load("over_tris.csm", 0);
    bad_load("huge_verts.csm", 0);
    bad_load("neg_verts.csm", 0);
    bad_load("neg_tris.csm", 0);
    bad_load("wrap_verts.csm", 0);
    bad_load("short.csm", 0);
    bad_load("long.csm", 0);
    bad_load("nan.csm", 0);
    bad_load("infinity.csm", 0);
    bad_load("index.csm", 0);
    bad_load("header_only.csm", 0);
    bad_load("empty.csm", 0);
    bad_load("missing.csm", 0);
    bad_load("../ok.csm", 0);
    bad_load("a/b.csm", 0);
    bad_load("a:b.csm", 0);
    bad_load(long_name, 0);
    bad_load("", 0);

    real = fopen("data/weapon/ak47.csm", "rb");
    if (real) {
        unsigned char *copy = malloc(1 << 16);
        size_t size = copy ? fread(copy, 1, 1 << 16, real) : 0;

        fclose(real);
        if (size) {
            bad_write("ak47.csm", copy, size);
            bad_load("ak47.csm", 1);
            bad_check("csm-ak47-tris", 221, cl_data_model[BAD_MODEL_SLOT].num_tris);
        }
        free(copy);
    }
    bad_images();
    fprintf(stderr, "SMOKE ASSERT badfiles-all %s\n", bad_failed == 0 ? "PASS" : "FAIL");
    if (bad_failed)
        return fail("a bad file was not refused, or a valid file did not load");
    return shot("badfiles");
}
