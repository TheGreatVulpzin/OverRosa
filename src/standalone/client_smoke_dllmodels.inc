/* The dllmodels scenario: a local tool, not a test. It maps a mod DLL that replaces the item
 * models (the path is in SR_MODEL_DLL) without running the start code of the DLL, gives its model
 * builder the mesh functions of this client, and saves every model that the builder makes as
 * model/dll_<number>.csm. Nothing in the DLL runs except the builder. The CI does not run it. */
#include <direct.h>

/* Game functions of other files. */
void __cdecl addboxtomodel(const vec3 *center, float half_x, float half_y, float half_z);
void __cdecl addcylindertomodel(const vec3 *center, const vec3 *rot, float radius, float length);
void __cdecl model_settritexcoord(int tri, float u, float v);
void __cdecl setupmodel(int model, int flat);
void __cdecl savemodelcsm(int model, const char *name);

typedef void(__cdecl *DllBuilder)(int model, int flag);

enum { DLL_BUILDER_RVA = 0x4760, DLL_CONTEXT_RVA = 0xFBB4, DLL_HOOK_RVA = 0xFBB8, DLL_CONTEXT_WORDS = 32,
       DLL_MODELTEMP_WORD = 8, DLL_ADDBOX_WORD = 23, DLL_CYLINDER_WORD = 24, DLL_SETUP_WORD = 25,
       DLL_TEXCOORD_WORD = 26 };

static void *dll_context[DLL_CONTEXT_WORDS];
static int dll_hook_record[8];
static unsigned char dll_zero[0x1000];
static int dll_saved;
static unsigned char *dll_image;
static int dll_tris[8192 * 3];

/* A table entry that this tool does not provide. */
static void __cdecl dll_trap(void)
{
    fprintf(stderr, "SMOKE DLLMODEL unexpected call into an unprovided function\n");
}

/* The function that the builder calls when the model is ready: store the model as the game does,
 * then write it to a file. */
static void __cdecl dll_setup(int model, int flat)
{
    char name[32];
    int verts = cl_data_modeltemp.num_verts, tris = cl_data_modeltemp.num_tris;

    if (verts <= 0 || tris <= 0 || tris > 8192)
        return;
    /* setupmodel numbers the corners of the stored triangles one by one. The file needs the vertex
     * numbers that the builder made, so keep them and write them over the triangle part of the file. */
    memcpy(dll_tris, cl_data_modeltemp.tris, (size_t)tris * 12);
    setupmodel(model, flat);
    snprintf(name, sizeof name, "dll_%02x.csm", model);
    savemodelcsm(model, name);
    {
        char path[64];
        FILE *file;

        snprintf(path, sizeof path, "model/%s", name);
        file = fopen(path, "r+b");
        if (file) {
            fseek(file, 20 + 36 * verts, SEEK_SET);
            fwrite(dll_tris, 12, (size_t)tris, file);
            fclose(file);
        }
    }
    dll_saved++;
    fprintf(stderr, "SMOKE DLLMODEL %d vertices %d triangles %d\n", model, verts, tris);
}

/* On the main thread: run the builder for each model number that the DLL handles. */
static void dll_task(void)
{
    static const int numbers[] = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x37};
    DllBuilder builder = (DllBuilder)(void *)(dll_image + DLL_BUILDER_RVA);
    size_t i;

    for (i = 0; i < sizeof numbers / sizeof numbers[0]; i++) {
        cl_data_modeltemp.num_verts = 0;
        cl_data_modeltemp.num_tris = 0;
        cl_data_modeltemp.num_quads = 0;
        cl_data_modeltemp.num_lines = 0;
        builder(numbers[i], 0);
    }
}

static int dllmodels(void)
{
    const char *path = getenv("SR_MODEL_DLL");
    unsigned char *base;
    HMODULE module;
    int i, ok;

    if (!path)
        return fail("SR_MODEL_DLL is not set");
    module = LoadLibraryExA(path, NULL, 0x1 /* DONT_RESOLVE_DLL_REFERENCES: no start code runs */);
    if (!module)
        return fail("cannot map the DLL");
    base = (unsigned char *)module;
    dll_image = base;
    for (i = 0; i < DLL_CONTEXT_WORDS; i++)
        dll_context[i] = i < DLL_MODELTEMP_WORD ? (void *)dll_zero : (void *)dll_trap;
    dll_context[DLL_MODELTEMP_WORD] = &cl_data_modeltemp;
    dll_context[DLL_ADDBOX_WORD] = (void *)addboxtomodel;
    dll_context[DLL_CYLINDER_WORD] = (void *)addcylindertomodel;
    dll_context[DLL_SETUP_WORD] = (void *)dll_setup;
    dll_context[DLL_TEXCOORD_WORD] = (void *)model_settritexcoord;
    *(void **)(base + DLL_CONTEXT_RVA) = dll_context;
    *(void **)(base + DLL_HOOK_RVA) = dll_hook_record;
    _mkdir("model");
    ok = run_on_main(dll_task);
    fprintf(stderr, "SMOKE DLLMODEL saved %d models\n", dll_saved);
    if (!ok || dll_saved <= 0)
        return fail("the builder made no model");
    return shot("dllmodels");
}
