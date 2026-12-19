/* The skinned body of the humans (slice S5c).
 *
 * A body is a set of model files of version 2 that hold a skeleton and a skin (media_check.c). The game gives each human 15 bones. The rule of
 * src/common/skin_pose.c turns those bones into one matrix for each joint of the file, and the skin moves the vertices. Each human has its own
 * copy of the models (CONTENT_SKIN_HUMANS of them), because the render vertices of a model belong to one pose. The files are not trusted:
 * csm2_load and skin_rig_build read them only after media_check_csm passed.
 *
 * A file of settings next to the models, model/<name>.ini, has two keys:
 *   first_person = hidden | full | a list of arms, legs, torso, head      what the player sees of its own body (the default is hidden)
 *   hands        = none | fit | follow                                    how a held item meets the hand of the model (the default is follow)
 *   shoulder     = 0 to 1                                                 the part of the turn of an arm that its clavicle joint follows
 *                                                                         (default 0.3, 0 is off; needs a joint with no bone above the upper arm)
 * With hands=fit the arms of the model are scaled to the length of the arms of the game, so the hand stands where the game holds the item.
 * With hands=follow the arms are not changed, and the held item is drawn at the hand of the model (skin_body_grip).
 *
 * The first version reads one body for all humans, from the files that the name points to. The choice of the body by the server comes with S5d. */
#include "textures/skin_body.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_ids.h"
#include "body_records.h"
#include "client.h"
#include "collide.h"
#include "content_limits.h"
#include "media_check.h"
#include "skin_pose.h"
#include "skin_spring.h"
#include "sr_os.h"
#include "textures/prop_clips.h"
#include "sr_runtime.h"
#include "textures/loaders.h"
#include "textures/model_chunks.h"
#include "textures/models.h"
#include "vectors.h"

#define NORMAL_OFFSET 0x14
#define TEXCOORD_OFFSET 0xc
#define GL_CLAMP_TO_EDGE_VALUE 0x812f
#define GL_LINEAR_VALUE 0x2601

enum { GROUP_TORSO = 1, GROUP_HEAD = 2, GROUP_ARMS = 4, GROUP_LEGS = 8, GROUP_ALL = 15 };
enum { HANDS_NONE = 0, HANDS_FIT = 1, HANDS_FOLLOW = 2 };

typedef struct Part {
    uint32_t verts, tris;
    float *rest_pos, *rest_normal;
    uint8_t *skin;
    uint32_t *corner;   /* the vertex of each corner of each triangle */
    uint8_t *flat;      /* 1 when the triangle has flat shading */
    uint8_t *group;     /* the group of each vertex: the group of the bone of its strongest joint */
    uint8_t *side;      /* for a vertex of an arm: 0 or 1, the arm. Else 2. */
    float *texc;        /* u and v of the three corners of each triangle */
    float *arm_t;       /* for a vertex of an arm: 0 at the shoulder to 1 at the wrist, along the arm at rest */
    uint8_t *hide;      /* the cloth number of each triangle (HIDE chunk), or NULL */
    uint8_t *file;
    size_t file_size;
} Part;

static struct {
    int tried;
    int parts;
    SkinRig rig;
    Part part[CONTENT_SKIN_PARTS];
    uint8_t ready[2 * CONTENT_SKIN_HUMANS];  /* the sets of the humans, then the sets of their shadow bodies */
    unsigned unworn;        /* bit n is set when the part n is off: it is not drawn, and the body under it shows */
    int has_hide;           /* 1 when a part has a HIDE chunk with a cloth number */
    unsigned first_person;  /* the groups that the player sees of its own body */
    int hands;
    float shoulder;
    int dual;               /* 1: dual quaternion skinning */
    float wrist[CONTENT_SKIN_HUMANS][2][3];       /* the wrists of the model, in the last pose */
    float game_wrist[CONTENT_SKIN_HUMANS][2][3];  /* the wrist bones of the game, in the last pose */
    uint8_t posed[CONTENT_SKIN_HUMANS];
    BodyRecord record;      /* the record of the server (S5d): its keys win over model/<name>.ini */
    int has_record;
    CsmView spring_view;    /* the chunk SPRG of the first part: hair, a tail, a skirt */
    SkinSkeleton spring_skeleton;
    int has_spring;
    unsigned spring_mask;   /* the keys spring_stiffness, spring_drag, spring_gravity of model/<name>.ini that are set */
    float spring_tune[3];
    SpringState spring[CONTENT_SKIN_HUMANS];
    double spring_time[CONTENT_SKIN_HUMANS];
    uint8_t lod[CONTENT_SKIN_HUMANS];   /* 0: whole body, 1: no spring bones, 2: no body of its own (the base model) */
    float hits[15];         /* the chunk HITS of the first part */
    int has_hits;
} g;

static float g_out_pos[MEDIA_CSM_MAX_VERTS * 3], g_out_normal[MEDIA_CSM_MAX_VERTS * 3];

static uint32_t word(const uint8_t *bytes)
{
    uint32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    static uint8_t buffer[CSM2_MAX_FILE + 1];
    void *handle = asset_open(path);
    size_t got;
    uint8_t *copy;

    if (handle == NULL)
        return NULL;
    got = os_fread(buffer, 1, sizeof buffer, handle);
    os_fclose(handle);
    if (got == 0 || got > CSM2_MAX_FILE)
        return NULL;
    copy = malloc(got);
    if (copy == NULL)
        return NULL;
    memcpy(copy, buffer, got);
    *size = got;
    return copy;
}

/* One normal for each vertex from the triangles, for a file with no NORM chunk. */
static void make_normals(Part *part, const CsmView *view)
{
    uint32_t t, v;

    memset(part->rest_normal, 0, (size_t)part->verts * 12);
    for (t = 0; t < part->tris; t++) {
        const uint32_t *c = part->corner + (size_t)t * 3;
        const float *a = part->rest_pos + (size_t)c[0] * 3, *b = part->rest_pos + (size_t)c[1] * 3, *d = part->rest_pos + (size_t)c[2] * 3;
        const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
        const float n[3] = {uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
        int k;

        for (k = 0; k < 3; k++) {
            part->rest_normal[(size_t)c[k] * 3] += n[0];
            part->rest_normal[(size_t)c[k] * 3 + 1] += n[1];
            part->rest_normal[(size_t)c[k] * 3 + 2] += n[2];
        }
    }
    for (v = 0; v < part->verts; v++) {
        float *n = part->rest_normal + (size_t)v * 3;
        const float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);

        if (length > 1e-12f) {
            n[0] /= length;
            n[1] /= length;
            n[2] /= length;
        } else {
            n[0] = 0.0f;
            n[1] = 1.0f;
            n[2] = 0.0f;
        }
    }
    (void)view;
}

static unsigned group_of_bone(int32_t bone)
{
    if (bone == 2)
        return GROUP_HEAD;
    if (bone >= 3 && bone <= 8)
        return GROUP_ARMS;
    if (bone >= 9 && bone <= 14)
        return GROUP_LEGS;
    return GROUP_TORSO;
}

/* The words of the key first_person. A word that is not known gives the default (hidden). */
static unsigned parse_groups(const char *text)
{
    unsigned groups = 0;
    char word[16];
    size_t n = 0;

    for (;; text++) {
        if (*text == ',' || *text == 0 || *text == ' ') {
            word[n] = 0;
            if (!strcmp(word, "full"))
                groups |= GROUP_TORSO | GROUP_ARMS | GROUP_LEGS;
            else if (!strcmp(word, "arms"))
                groups |= GROUP_ARMS;
            else if (!strcmp(word, "legs"))
                groups |= GROUP_LEGS;
            else if (!strcmp(word, "torso"))
                groups |= GROUP_TORSO;
            else if (!strcmp(word, "head"))
                groups |= GROUP_HEAD;
            n = 0;
            if (*text == 0)
                break;
        } else if (n + 1 < sizeof word) {
            word[n++] = *text;
        }
    }
    return groups;
}

/* Read model/<name>.ini. A missing file or a missing key keeps the default. The file is not trusted: a line that does not fit is skipped. */
static void read_settings(const char *name)
{
    char path[256], text[1025], *line, *next;
    void *handle;
    size_t got;

    g.first_person = 0;
    g.hands = HANDS_FOLLOW;
    g.shoulder = 0.3f;
    g.dual = 0;
    g.unworn = 0;
    g.spring_mask = 0;
    snprintf(path, sizeof path, "model/%s.ini", name);
    handle = asset_open(path);
    if (handle == NULL)
        return;
    got = os_fread(text, 1, sizeof text - 1, handle);
    os_fclose(handle);
    text[got] = 0;
    for (line = text; line != NULL && *line != 0; line = next) {
        char *equals, *value, *end;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        equals = strchr(line, '=');
        if (equals == NULL)
            continue;
        *equals = 0;
        value = equals + 1;
        while (*line == ' ' || *line == '\t')
            line++;
        end = line + strlen(line);
        while (end > line && (end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        while (*value == ' ' || *value == '\t')
            value++;
        end = value + strlen(value);
        while (end > value && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
            *--end = 0;
        if (!strcmp(line, "first_person"))
            g.first_person = parse_groups(value);
        else if (!strcmp(line, "shoulder")) {
            const double number = atof(value);

            g.shoulder = number < 0.0 ? 0.0f : (number > 1.0 ? 1.0f : (float)number);
        } else if (!strcmp(line, "unworn")) {
            /* A list of part numbers, for example 3,4. */
            const char *at;

            for (at = value; *at != 0; at++)
                if (*at >= '0' && *at < '0' + CONTENT_SKIN_PARTS)
                    g.unworn |= 1u << (*at - '0');
        } else if (!strcmp(line, "spring_stiffness") || !strcmp(line, "spring_drag") || !strcmp(line, "spring_gravity")) {
            /* A value that replaces the number of every chain of the model. The range is cut in skin_spring_tune. */
            const int k = !strcmp(line, "spring_stiffness") ? 0 : (!strcmp(line, "spring_drag") ? 1 : 2);

            g.spring_tune[k] = (float)atof(value);
            g.spring_mask |= 1u << k;
        } else if (!strcmp(line, "skinning")) {
            g.dual = !strcmp(value, "dual");
        } else if (!strcmp(line, "hands"))
            g.hands = !strcmp(value, "fit") ? HANDS_FIT : (!strcmp(value, "none") ? HANDS_NONE : HANDS_FOLLOW);
    }
}

/* The keys of the record of the server win over the file of settings. The record is checked when it is read, so the values are in range. */
static void apply_record(void)
{
    const BodyRecord *r = &g.record;

    if (!g.has_record)
        return;
    if (r->has & BODY_HAS_FIRST_PERSON)
        g.first_person = parse_groups(r->first_person);
    if (r->has & BODY_HAS_HANDS)
        g.hands = !strcmp(r->hands, "fit") ? HANDS_FIT : (!strcmp(r->hands, "none") ? HANDS_NONE : HANDS_FOLLOW);
    if (r->has & BODY_HAS_SHOULDER)
        g.shoulder = r->shoulder;
    if (r->has & BODY_HAS_UNWORN)
        g.unworn = r->unworn;
    if (r->has & BODY_HAS_SKINNING)
        g.dual = r->dual;
}

static int load_part(Part *part, const char *model_path)
{
    CsmView view;
    uint32_t t;

    part->file = read_file(model_path, &part->file_size);
    if (part->file == NULL)
        return 0;
    if (media_check_csm(part->file, part->file_size, &view) != NULL || view.version != 2 || !view.have_skel || !view.have_skin)
        return 0;
    part->verts = view.verts;
    part->tris = view.tris;
    part->rest_pos = malloc((size_t)view.verts * 12);
    part->rest_normal = malloc((size_t)view.verts * 12);
    part->skin = malloc((size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    part->corner = malloc((size_t)view.tris * 12);
    part->flat = malloc(view.tris);
    part->group = malloc(view.verts);
    part->side = malloc(view.verts);
    part->arm_t = malloc((size_t)view.verts * sizeof(float));
    part->texc = malloc((size_t)view.tris * 24);
    if (view.have_hide) {
        part->hide = malloc(view.tris);
        if (part->hide == NULL)
            return 0;
        memcpy(part->hide, view.hide, view.tris);
        for (t = 0; t < view.tris; t++)
            if (part->hide[t] != 0)
                g.has_hide = 1;
    }
    if (part->side == NULL || part->texc == NULL || part->arm_t == NULL)
        return 0;
    if (view.have_texc)
        memcpy(part->texc, view.texc, (size_t)view.tris * 24);
    else
        memset(part->texc, 0, (size_t)view.tris * 24);
    if (part->rest_pos == NULL || part->rest_normal == NULL || part->skin == NULL || part->corner == NULL || part->flat == NULL || part->group == NULL)
        return 0;
    memcpy(part->rest_pos, view.vert, (size_t)view.verts * 12);
    memcpy(part->skin, view.skin, (size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    memcpy(part->corner, view.tri, (size_t)view.tris * 12);
    for (t = 0; t < view.tris; t++)
        part->flat[t] = view.have_shad ? (int32_t)word(view.shad + (size_t)t * 4) == -2 : 1;
    if (view.have_normal)
        memcpy(part->rest_normal, view.normal, (size_t)view.verts * 12);
    else
        make_normals(part, &view);
    return 1;
}

/* The group, the arm and the place along the arm of every vertex, from the rest pose that is final (after the fit of the arms). */
static void classify_part(Part *part)
{
    uint32_t v;

    for (v = 0; v < part->verts; v++) {
        const uint8_t *entry = part->skin + (size_t)v * MEDIA_SKIN_VERTEX_SIZE;
        int best = 0, k;
        int32_t owner;

        for (k = 1; k < 4; k++)
            if (entry[4 + k] > entry[4 + best])
                best = k;
        owner = entry[best] < g.rig.joints ? g.rig.owner[entry[best]] : -1;
        part->group[v] = (uint8_t)group_of_bone(owner);
        part->side[v] = (uint8_t)(owner >= 3 && owner <= 5 ? 0 : (owner >= 6 && owner <= 8 ? 1 : 2));
        part->arm_t[v] = 0.0f;
        if (part->side[v] < 2) {
            const float *shoulder = g.rig.rest_t[g.rig.joint_of_bone[part->side[v] == 0 ? 3 : 6]];
            const float *wrist = g.rig.rest_t[g.rig.joint_of_bone[part->side[v] == 0 ? 5 : 8]];
            const float *at = part->rest_pos + (size_t)v * 3;
            const float ax = wrist[0] - shoulder[0], ay = wrist[1] - shoulder[1], az = wrist[2] - shoulder[2];
            const float length2 = ax * ax + ay * ay + az * az;
            float along = length2 > 1e-12f ? ((at[0] - shoulder[0]) * ax + (at[1] - shoulder[1]) * ay + (at[2] - shoulder[2]) * az) / length2 : 0.0f;

            part->arm_t[v] = along < 0.0f ? 0.0f : (along > 1.0f ? 1.0f : along);
        }
    }
}

int skin_body_load(const char *name)
{
    char path[256];
    int p;

    if (g.tried || name == NULL || name[0] == 0)
        return g.parts;
    g.tried = 1;
    read_settings(name);
    apply_record();
    for (p = 0; p < CONTENT_SKIN_PARTS; p++) {
        CsmView view;
        Part *part = &g.part[p];

        snprintf(path, sizeof path, "model/%s_%d.csm", name, p);
        if (!load_part(part, path)) {
            if (part->file != NULL && p == 0) {
                g.parts = 0;
                return 0;
            }
            break;
        }
        if (p == 0) {
            if (media_check_csm(part->file, part->file_size, &view) != NULL || skin_rig_build(&g.rig, &view) != NULL) {
                g.parts = 0;
                return 0;
            }
            g.has_hits = media_csm_hits(part->file, part->file_size, g.hits);
            if (view.have_spring) {
                g.spring_view = view;
                g.has_spring = 1;
            }
            if (g.hands == HANDS_FIT)
                skin_rig_arm_scale(&g.rig);
        }
        if (g.hands == HANDS_FIT)
            skin_fit_arm_vertices(&g.rig, part->skin, part->verts, part->rest_pos);
        snprintf(path, sizeof path, "data/texture/%s_%d.png", name, p);
        if (!loadtexture2(CONTENT_TEXTURE_SKIN_FIRST + p, path, 0, GL_CLAMP_TO_EDGE_VALUE, GL_CLAMP_TO_EDGE_VALUE, GL_LINEAR_VALUE, GL_LINEAR_VALUE)) {
            g.parts = 0;
            return 0;
        }
        g.parts = p + 1;
    }
    if (g.parts > 0 && g.hands == HANDS_FIT)
        skin_rig_arm_apply(&g.rig);
    g.rig.shoulder_share = g.shoulder;
    if (g.has_spring) {
        /* The chains read the places at rest of the rig, which is the one that the fit of the arms left. */
        g.spring_skeleton.joints = g.rig.joints;
        memcpy(g.spring_skeleton.rest_t, g.rig.rest_t, sizeof g.spring_skeleton.rest_t);
        if (getenv("SR_SKIN_NOSPRING") != NULL)
            g.has_spring = 0;
    }
    for (p = 0; p < g.parts; p++)
        classify_part(&g.part[p]);
    return g.parts;
}

int skin_body_load_record(const BodyRecord *record)
{
    if (record == NULL || g.tried)
        return g.parts;
    g.record = *record;
    g.has_record = 1;
    return skin_body_load(record->model);
}

int skin_body_model_hits(float radii[15])
{
    if (g.parts == 0 || !g.has_hits)
        return 0;
    memcpy(radii, g.hits, sizeof g.hits);
    return 1;
}

int skin_body_parts(void)
{
    return g.parts;
}

int skin_body_model(int human, int part)
{
    return CONTENT_MODEL_SKIN_FIRST + human * CONTENT_SKIN_PARTS + part;
}

int skin_body_shadow_model(int human, int part)
{
    return skin_body_model(CONTENT_SKIN_HUMANS + human, part);
}

int skin_body_separate_shadow(void)
{
    return g.has_hide;
}

int skin_body_texture(int part)
{
    return CONTENT_TEXTURE_SKIN_FIRST + part;
}

/* Make the models of one human the first time: the same triangles and texture coordinates as the file, drawn with the render vertices that
 * this module rewrites every frame. */
static int prepare_human(int human)
{
    int p;

    for (p = 0; p < g.parts; p++)
        if (!csm2_load(skin_body_model(human, p), g.part[p].file, g.part[p].file_size))
            return 0;
    g.ready[human] = 1;
    return 1;
}

/* Write the render vertices of a part. A triangle that the view does not show is left out: the model gets fewer triangles, so the shadow of
 * the human has no stretched point either. In first person "move" is the shift that puts each arm on the wrist bone of the game, so the hands
 * stay where the game holds the item (the game draws its items for the camera at that place). */
/* 1 when the cloth with this number is worn: its part exists and is not in the list of the unworn parts. */
static int cloth_worn(unsigned number)
{
    return number >= 1 && number <= (unsigned)g.parts && !(g.unworn & (1u << (number - 1)));
}

static void write_part(Model *model, const Part *part, unsigned mask, const float move[2][3], int use_hide)
{
    const int stride = model->vertex_floats * 4;
    uint8_t *vertices = (uint8_t *)model->render_verts;
    uint32_t t;
    int shown = 0;
    int k;

    for (t = 0; t < part->tris; t++) {
        uint8_t *triangle = vertices + (size_t)shown * 3 * stride;
        const uint32_t *corner = part->corner + (size_t)t * 3;
        float place[3][3];
        vec3 normal;

        if (!(mask & part->group[corner[0]]) || !(mask & part->group[corner[1]]) || !(mask & part->group[corner[2]]))
            continue;
        /* The skin that a worn cloth covers is not drawn. The triangle stays in the file, so it shows again when the cloth is off. */
        if (use_hide && part->hide != NULL && part->hide[t] != 0 && cloth_worn(part->hide[t]))
            continue;
        for (k = 0; k < 3; k++) {
            memcpy(place[k], g_out_pos + (size_t)corner[k] * 3, 12);
            if (move != NULL && part->group[corner[k]] == GROUP_ARMS && part->side[corner[k]] < 2) {
                /* No shift at the shoulder and the whole shift at the wrist, so the arm stays joined to the body. */
                const float share = part->arm_t[corner[k]];

                place[k][0] += share * move[part->side[corner[k]]][0];
                place[k][1] += share * move[part->side[corner[k]]][1];
                place[k][2] += share * move[part->side[corner[k]]][2];
            }
        }
        generatetrinormal(&normal, (const vec3 *)place[0], (const vec3 *)place[1], (const vec3 *)place[2]);
        model->tri_normals[shown] = normal;
        for (k = 0; k < 3; k++) {
            const uint32_t v = corner[k];

            memcpy(triangle + k * stride, place[k], 12);
            memcpy(triangle + k * stride + TEXCOORD_OFFSET, part->texc + (size_t)t * 6 + (size_t)k * 2, 8);
            if (part->flat[t])
                memcpy(triangle + k * stride + NORMAL_OFFSET, &normal, 12);
            else
                memcpy(triangle + k * stride + NORMAL_OFFSET, g_out_normal + (size_t)v * 3, 12);
        }
        shown++;
    }
    model->num_tris = shown;
}

/* An optional log for the owner: SR_SPRING_LOG=1 writes one line for each call of the spring of a human to spring_log.csv (the time of the call,
 * the time since the call before, the steps that ran, the joints that ended inside a collider, and how far the hips moved). It shows what a
 * capture of the screen does not: the rhythm of the frames and the speed of the body while a person plays. */
static void spring_log(int human, double now, float dt, const float hips[3])
{
    static int enabled = -1;
    static FILE *file;
    static float last_hips[CONTENT_SKIN_HUMANS][3];
    static int have_last[CONTENT_SKIN_HUMANS];
    float moved = 0.0f;

    if (enabled < 0) {
        const char *text = getenv("SR_SPRING_LOG");

        enabled = text != NULL && atoi(text) != 0;
        if (enabled && (file = fopen("spring_log.csv", "w")) != NULL)
            fputs("time,human,dt,passes,inside,hips_moved,hips_speed\n", file);
        else
            enabled = 0;
    }
    if (!enabled || human < 0 || human >= CONTENT_SKIN_HUMANS)
        return;
    if (have_last[human]) {
        const float dx = hips[0] - last_hips[human][0], dy = hips[1] - last_hips[human][1], dz = hips[2] - last_hips[human][2];

        moved = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    memcpy(last_hips[human], hips, sizeof last_hips[human]);
    have_last[human] = 1;
    fprintf(file, "%.4f,%d,%.5f,%d,%d,%.4f,%.3f\n", now, human, dt, g.spring[human].last_passes, g.spring[human].last_inside, moved,
            dt > 0.0f ? moved / dt : 0.0f);
    fflush(file);
}

/* The distances of the levels of detail, set once from SR_SKIN_LOD. */
static float lod_limits(int step)
{
    static float limit[2] = {40.0f, 120.0f};
    static int ready;

    if (!ready) {
        const char *text = getenv("SR_SKIN_LOD");

        ready = 1;
        if (text != NULL)
            sscanf(text, "%f,%f", &limit[0], &limit[1]);
    }
    return limit[step];
}

void skin_body_distance(int human, float distance)
{
    const float first = lod_limits(0), second = lod_limits(1);
    const int now = human >= 0 && human < CONTENT_SKIN_HUMANS ? g.lod[human] : 0;

    if (human < 0 || human >= CONTENT_SKIN_HUMANS)
        return;
    /* A step goes up when the human is past its distance, and goes down only when it is 10 percent inside it. A limit of 0 turns the step off. */
    if (second > 0.0f && distance > (now >= 2 ? second * 0.9f : second))
        g.lod[human] = 2;
    else if (first > 0.0f && distance > (now >= 1 ? first * 0.9f : first))
        g.lod[human] = 1;
    else
        g.lod[human] = 0;
}

int skin_body_pose(int human, const Human *state, int first_person)
{
    float turn[MEDIA_SKIN_BONES][9];
    SkinJoint joints[MEDIA_SKIN_MAX_JOINTS];
    float hips[3], move[2][3];
    unsigned mask = first_person ? g.first_person : GROUP_ALL;
    int b, p, c, r;

    if (g.parts == 0 || human < 0 || human >= CONTENT_SKIN_HUMANS)
        return 0;
    if (first_person)
        g.lod[human] = 0;
    if (g.lod[human] >= 2) {
        /* Far away: the game draws its base model, and no part of the body is posed. */
        g.posed[human] = 0;
        skin_spring_reset(&g.spring[human]);
        return 0;
    }
    if (!g.ready[human] && !prepare_human(human))
        return 0;
    if ((first_person || g.has_hide) && !g.ready[CONTENT_SKIN_HUMANS + human] && !prepare_human(CONTENT_SKIN_HUMANS + human))
        return 0;
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        for (c = 0; c < 3; c++) {
            const vec3 *axis = &state->bones[b].rot[c];

            turn[b][0 * 3 + c] = axis->x;
            turn[b][1 * 3 + c] = axis->y;
            turn[b][2 * 3 + c] = axis->z;
        }
    (void)r;
    if (getenv("SR_SKIN_DEBUG") != NULL) {
        static unsigned calls;
        static const int look[6] = {3, 4, 5, 6, 7, 8};

        /* The turn of each arm bone from its rest, and where the bone points (the bone hangs along -y at rest). */
        if (++calls % 30 == 0) {
            for (c = 0; c < 6; c++) {
                const float *m = turn[look[c]];
                const float trace = m[0] + m[4] + m[8];
                const float angle = acosf(fminf(1.0f, fmaxf(-1.0f, (trace - 1.0f) * 0.5f))) * 57.29578f;

                fprintf(stderr, "SKINDEBUG human=%d bone=%d turn=%.1f points=%.2f %.2f %.2f\n", human, look[c], angle, -m[1], -m[4], -m[7]);
            }
        }
    }
    hips[0] = state->bones[0].pos.x;
    hips[1] = state->bones[0].pos.y;
    hips[2] = state->bones[0].pos.z;
    skin_rig_pose(&g.rig, turn, hips, joints);
    if (g.has_spring && g.lod[human] >= 1) {
        /* Far away the hair is not worth its time. It follows the head, and it starts at rest when the human comes near again. */
        skin_spring_reset(&g.spring[human]);
    } else if (g.has_spring) {
        /* The pose is in the space of the world, so a human that moves leaves its hair behind with no shift. A time of 0 (a second call in the same
         * frame) leaves the hair where it is. */
        static const float down[3] = {0.0f, -1.0f, 0.0f};
        const double now = prop_clips_clock();
        const float dt = g.spring[human].ready ? (float)(now - g.spring_time[human]) : 0.0f;

        g.spring_time[human] = now;
        /* The floor is under the feet: the lowest sole of the two feet. A tail or a skirt that hangs low lies on it. */
        {
            const float left = state->bones[11].pos.y - human_hit_radius(11), right = state->bones[14].pos.y - human_hit_radius(14);

            skin_spring_floor(&g.spring[human], 1, left < right ? left : right);
        }
        skin_spring_tune(&g.spring[human], g.spring_mask, g.spring_tune[0], g.spring_tune[1], g.spring_tune[2]);
        skin_spring_step(&g.spring[human], &g.spring_skeleton, &g.spring_view, joints, dt, NULL, down, joints);
        spring_log(human, now, dt, hips);
    }
    for (c = 0; c < 2; c++) {
        const int bone = c == 0 ? 5 : 8;
        const vec3 *game = &state->bones[bone].pos;

        skin_joint_place(&g.rig, joints, (uint32_t)g.rig.joint_of_bone[bone], g.wrist[human][c]);
        g.game_wrist[human][c][0] = game->x;
        g.game_wrist[human][c][1] = game->y;
        g.game_wrist[human][c][2] = game->z;
        move[c][0] = game->x - g.wrist[human][c][0];
        move[c][1] = game->y - g.wrist[human][c][1];
        move[c][2] = game->z - g.wrist[human][c][2];
    }
    for (p = 0; p < g.parts; p++) {
        /* A part that is off draws nothing, and casts no shadow. */
        const int off = (g.unworn >> p) & 1u;

        if (g.dual)
            skin_apply_dual(joints, g.rig.joints, g.part[p].skin, g.part[p].verts, g.part[p].rest_pos, g.part[p].rest_normal, g_out_pos, g_out_normal);
        else
            skin_apply(joints, g.part[p].skin, g.part[p].verts, g.part[p].rest_pos, g.part[p].rest_normal, g_out_pos, g_out_normal);
        write_part(&cl_data_model[skin_body_model(human, p)], &g.part[p], off ? 0u : mask, first_person && g.hands == HANDS_FOLLOW ? move : NULL, 1);
        /* The shadow comes from a whole body that is hidden. The body that the camera sees has holes (the head in first person, the skin under
         * cloth), and a hole makes a stretched point in the shadow. */
        if (first_person || g.has_hide)
            write_part(&cl_data_model[skin_body_model(CONTENT_SKIN_HUMANS + human, p)], &g.part[p], off ? 0u : GROUP_ALL, NULL, 0);
    }
    g.posed[human] = 1;
    return 1;
}

int skin_body_first_person_shows(void)
{
    return g.first_person != 0;
}

int skin_body_grip(int human, const vec3 *item, vec3 *shift)
{
    float best = 1.0f;
    int hand, found = -1;

    if (g.parts == 0 || g.hands != HANDS_FOLLOW || human < 0 || human >= CONTENT_SKIN_HUMANS || !g.posed[human])
        return 0;
    for (hand = 0; hand < 2; hand++) {
        const float *wrist = g.game_wrist[human][hand];
        const float x = item->x - wrist[0], y = item->y - wrist[1], z = item->z - wrist[2];
        const float distance = sqrtf(x * x + y * y + z * z);

        if (distance < best) {
            best = distance;
            found = hand;
        }
    }
    if (found < 0)
        return 0;
    shift->x = g.wrist[human][found][0] - g.game_wrist[human][found][0];
    shift->y = g.wrist[human][found][1] - g.game_wrist[human][found][1];
    shift->z = g.wrist[human][found][2] - g.game_wrist[human][found][2];
    return 1;
}
