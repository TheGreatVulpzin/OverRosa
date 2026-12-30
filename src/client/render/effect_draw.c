/* The draw of the parts of the effects.
 *
 * A piece that has the light of the world and hides what is behind it goes in the list of the models of the frame, so it gets the shadows of the
 * world and shows in the depth picture. All the other parts draw here, after the world: first the ones that hide what is behind them, then the
 * rest from far to near.
 *
 * The program of the parts has three kinds of light (none, smooth, a few steps), a line around a part, and an edge that goes away near a wall. The
 * line is a larger copy behind the part: a picture is moved back by its size, and a model shows only the inside of the copy. */
#include "render/effect_parts.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "client.h"
#include "gl_slots.h"
#include "render/programs.h"
#include "render/view.h"
#include "setup/world_lock.h"
#include "sr_runtime.h"
#include "textures/opengl.h"
#include "vectors.h"
#define WORLD_VIEW_KEEP_NAMES
#include "render/world_view.h"

enum {
    CULL_FACE = 0x0b44, FRONT_CW = 0x900, FRONT_CCW = 0x901, ONE = 1, UNIT_COLOR = 0x84c0, UNIT_DEPTH = 0x84c1, ARRAY_POSITION = 0x8074,
    ARRAY_NORMAL = 0x8075, ARRAY_COLOR = 0x8076, ARRAY_TEXCOORD = 0x8078,
    UNIFORM_PIXEL = 0, UNIFORM_LOOK = 1, UNIFORM_COLOR = 8, UNIFORM_DEPTH = 9,
    KIND_PICTURE = 0, KIND_MODEL = 1, KIND_PLAIN_MODEL = 2, /* the numbers that the program knows */
    BATCH = 1024
};

#define TICKS_PER_SECOND 60.0f
#define SOFT_MIN 0.001f

typedef struct Corner {
    vec3 pos;
    float uv[4]; /* in the frame, and in the next frame */
    vec3 extra;  /* how far it is to the next frame, and the place in the picture in the axes of the view */
    float color[4];
} Corner;

/* What the program and the blend need to know. Pictures with the same values draw in one call. */
typedef struct Look {
    int texture, glow, shading, line, kind;
    float soft;
} Look;

/* One part of this frame. */
typedef struct Drawn {
    const EffectPart *part;
    const EffectRecord *record;
    const EffectLoaded *loaded;
    vec3 pos, rot[3];
    float size; /* the side of a picture, or the factor of a model */
    float color[4];
    float life; /* from 0 to 1 */
    float far;
    int line;
} Drawn;

static Drawn drawn[EFFECT_PARTS_MAX * 2];
static Corner batch[BATCH * 4];
static int batch_count;
static Look batch_look;

static const char vertex_source[] =
    "varying vec3 viewvec;\n"
    "varying vec3 normalvec;\n"
    "varying vec3 extra;\n"
    "void main()\n"
    "  {\n"
    "  viewvec=vec3(gl_ModelViewMatrix*gl_Vertex);\n"
    "  normalvec=gl_NormalMatrix*gl_Normal;\n"
    "  extra=gl_Normal;\n"
    "  gl_FrontColor=gl_Color;\n"
    "  gl_BackColor=gl_Color;\n"
    "  gl_TexCoord[0]=gl_MultiTexCoord0;\n"
    "  gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;\n"
    "  }\n";

/* look: the shading, 1 / soft edge, 1 for the line, the kind of part. The light of a picture is the one of a ball. */
static const char fragment_source[] =
    "uniform sampler2D tex_color;\n"
    "uniform sampler2D tex_depth;\n"
    "uniform vec2 ooresolution;\n"
    "uniform vec4 look;\n"
    "varying vec3 viewvec;\n"
    "varying vec3 normalvec;\n"
    "varying vec3 extra;\n"
    "void main()\n"
    "  {\n"
    "  vec4 color;\n"
    "  vec3 normal;\n"
    "  vec3 depth;\n"
    "  float light;\n"
    "  float behind;\n"
    "  color=vec4(1.0);\n"
    "  if (look.w<1.5)\n"
    "    color=texture2D(tex_color,gl_TexCoord[0].st);\n"
    "  if (look.w<0.5)\n"
    "    color=mix(color,texture2D(tex_color,gl_TexCoord[0].pq),extra.x);\n"
    "  else\n"
    "    color.a=1.0;\n"
    "  if (look.z>0.5)\n"
    "    color.rgb=vec3(1.0);\n"
    "  color*=gl_Color;\n"
    "  if (look.x>0.5&&look.z<0.5)\n"
    "    {\n"
    "    if (look.w<0.5)\n"
    "      normal=vec3(extra.y,extra.z,sqrt(max(1.0-extra.y*extra.y-extra.z*extra.z,0.0)));\n"
    "    else\n"
    "      normal=normalvec;\n"
    "    light=dot(normalize(normal),normalize(gl_LightSource[0].position.xyz));\n"
    "    if (look.x<1.5)\n"
    "      color.rgb*=gl_LightSource[0].ambient.rgb*(light*0.125+0.875)+gl_LightSource[0].diffuse.rgb*max(light,0.0);\n"
    "    else\n"
    "      {\n"
    "      light=light>0.5?1.0:(light>-0.1?0.72:0.45);\n"
    "      color.rgb*=min(gl_LightSource[0].ambient.rgb+gl_LightSource[0].diffuse.rgb,vec3(1.0))*light;\n"
    "      }\n"
    "    }\n"
    "  if (look.y>0.0)\n"
    "    {\n"
    "    depth=texture2D(tex_depth,gl_FragCoord.xy*ooresolution).rgb;\n"
    "    behind=depth.r*255.0*256.0+depth.g*255.0+depth.b*255.0/256.0;\n"
    "    color.a*=clamp((behind-length(viewvec))*look.y,0.0,1.0);\n"
    "    }\n"
    "  gl_FragColor=color;\n"
    "  }\n";

static int has_program;

void effects_setup_program(void)
{
    static const char *const names[] = {"ooresolution", "look", "tex_color", "tex_depth"};
    static const int places[] = {UNIFORM_PIXEL, UNIFORM_LOOK, UNIFORM_COLOR, UNIFORM_DEPTH};
    ProgramObject *program = &cl_data_programs[PROGRAM_EFFECT];
    float pixel[2];
    int i;

    has_program = compileprogramobject(PROGRAM_EFFECT, vertex_source, fragment_source);
    if (!has_program)
        return;
    pixel[0] = (float)(1.0 / (float)cl_data_render_width);
    pixel[1] = (float)(1.0 / (float)cl_data_render_height);
    cl_glUseProgramObjectARB(program->program);
    for (i = 0; i < 4; i++)
        program->uniforms[places[i]] = cl_glGetUniformLocationARB(program->program, names[i]);
    cl_glUniform2fvARB(program->uniforms[UNIFORM_PIXEL], 1, pixel);
    cl_glUniform1iARB(program->uniforms[UNIFORM_COLOR], 0);
    cl_glUniform1iARB(program->uniforms[UNIFORM_DEPTH], 1);
    cl_glUseProgramObjectARB(0);
}

static void use_look(const Look *look)
{
    const float values[4] = {(float)look->shading, look->soft > SOFT_MIN ? 1.0f / look->soft : 0.0f, (float)look->line, (float)look->kind};

    if (has_program)
        cl_glUniform4fvARB(cl_data_programs[PROGRAM_EFFECT].uniforms[UNIFORM_LOOK], 1, values);
    glBlendFunc(GL_SRC_ALPHA, look->glow && !look->line ? ONE : GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, cl_data_texture[look->texture].gl_name);
}

/* ---- one part ---- */

/* The axes with rot[2] against a direction. */
static void axes_along(vec3 rot[3], const vec3 *way)
{
    static const vec3 up = {0.0f, 1.0f, 0.0f}, side = {1.0f, 0.0f, 0.0f};

    scalevector(&rot[2], way, -1.0f);
    /* crossproduct gives the opposite of the usual a x b. */
    crossproduct(&rot[0], &rot[2], fabsf(way->y) < 0.95f ? &up : &side);
    normalizevector(&rot[0], &rot[0]);
    crossproduct(&rot[1], &rot[0], &rot[2]);
}

/* Find the place and the look of a part in this frame. Return 0 when it shows nothing. */
static int see(Drawn *d, const EffectPart *p)
{
    const EffectRecord *e = effect_record(p->effect);
    int i;

    memset(d, 0, sizeof *d);
    d->part = p;
    d->record = e;
    d->loaded = &effect_loaded[p->effect];
    d->life = p->life > 0 ? (float)p->age / (float)p->life : 0.0f;
    d->size = e->size.count > 0 ? mod_curve_at(&e->size, d->life, p->chance) : 0.0f;
    if (d->loaded->model >= 0)
        d->size = e->size.count == 0 ? 1.0f : d->loaded->side > 0.0f ? d->size / d->loaded->side : 0.0f;
    d->size *= p->scale;
    mod_colors_at(&e->color, d->life, d->color);
    d->color[3] = mod_curve_at(&e->alpha, d->life, p->chance);
    if (d->size <= 0.0f || d->color[3] <= 0.0f)
        return 0;
    d->pos = p->pos;
    memcpy(d->rot, p->rot, sizeof d->rot);
    if (p->entity != 0) {
        vec3 pos, rot[3];

        if (!effect_axes_of(sr_view_human, sr_view_item, sr_view_object, p->entity, p->index, &pos, rot))
            return 0;
        d->pos = effect_turned(rot, &p->pos);
        addvectors(&d->pos, &d->pos, &pos);
        for (i = 0; i < 3 && e->facing != EFFECT_FACE_UP; i++)
            d->rot[i] = effect_turned(rot, &p->rot[i]);
    }
    return 1;
}

/* The speed of a part in the world, in meters a second. */
static float speed_of(const EffectPart *p, vec3 *way)
{
    const float speed = p->rest ? 0.0f : vectorlength(&p->vel);

    if (speed < 0.0001f)
        return 0.0f;
    scalevector(way, &p->vel, 1.0f / speed);
    if (p->entity != 0)
        *way = effect_turned(p->last_rot, way);
    return speed * TICKS_PER_SECOND;
}

/* Turn a model for its key "facing", and give its axes the scale. */
static void model_axes(Drawn *d)
{
    float longer = 1.0f, speed;
    vec3 way;

    if (d->record->facing == EFFECT_FACE_CAMERA)
        memcpy(d->rot, cl_data_audio_camera.rot, sizeof d->rot);
    if (d->record->facing == EFFECT_FACE_VELOCITY) {
        speed = speed_of(d->part, &way);
        if (speed > 0.0f) {
            axes_along(d->rot, &way);
            if (d->loaded->side > 0.0f)
                longer += speed * d->record->stretch / (d->loaded->side * d->size);
        }
    }
    scalevector(&d->rot[0], &d->rot[0], d->size);
    scalevector(&d->rot[1], &d->rot[1], d->size);
    scalevector(&d->rot[2], &d->rot[2], d->size * longer);
}

/* A model with no texture is white, so it shows its color. A casing keeps the texture of the game. */
static int model_texture(const EffectLoaded *l, int *plain)
{
    const int casing = l->model == sr_data_modellist.bullet_flat[0];

    *plain = l->texture < 0 && !casing;
    return l->texture >= 0 ? l->texture : casing ? sr_data_texturelist.plain_orange : sr_data_texturelist.disc;
}

void effects_add_pieces(void (*add)(int model, int texture, const vec3 *pos, const vec3 rot[3], const vec3 *color))
{
    Drawn d;
    int i, plain;

    world_lock_enter(WORLD_LOCK_FX);
    for (i = 0; i < effect_part_count; i++) {
        const EffectLoaded *l = &effect_loaded[effect_parts[i].effect];
        vec3 color;

        if (l->model < 0 || l->see_through || !see(&d, &effect_parts[i]))
            continue;
        model_axes(&d);
        color = (vec3){d.color[0], d.color[1], d.color[2]};
        add(l->model, model_texture(l, &plain), &d.pos, d.rot, &color);
    }
    world_lock_leave(WORLD_LOCK_FX);
}

/* ---- the pictures ---- */

static void flush(void)
{
    if (batch_count == 0)
        return;
    use_look(&batch_look);
    glVertexPointer(3, GL_FLOAT, sizeof(Corner), &batch[0].pos);
    glTexCoordPointer(4, GL_FLOAT, sizeof(Corner), batch[0].uv);
    glNormalPointer(GL_FLOAT, sizeof(Corner), &batch[0].extra);
    glColorPointer(4, GL_FLOAT, sizeof(Corner), batch[0].color);
    glDrawArrays(GL_QUADS, 0, batch_count * 4);
    batch_count = 0;
}

/* The frame of a texture with more than one picture, and how far it is to the next one. */
static float frame_of(const Drawn *d, int *now, int *next)
{
    const EffectRecord *e = d->record;
    const int count = e->frames[0] * e->frames[1];
    const float at = e->frame_rate > 0.0f ? (float)d->part->age * e->frame_rate / TICKS_PER_SECOND : d->life * (float)count;
    const float whole = floorf(at);

    *now = *next = 0;
    if (count < 2)
        return 0.0f;
    *now = e->frame_rate > 0.0f ? (int)whole % count : whole < (float)count ? (int)whole : count - 1;
    *next = *now + 1 < count ? *now + 1 : e->frame_rate > 0.0f ? 0 : *now;
    return e->frame_blend ? at - whole : 0.0f;
}

/* The two sides of a picture, from its middle to its edge. */
static void picture_sides(const Drawn *d, float wide, float high, vec3 *right, vec3 *up)
{
    const EffectRecord *e = d->record;
    const vec3 *view = cl_data_audio_camera.rot;
    const float c = cosf(d->part->turn), s = sinf(d->part->turn);
    vec3 way, to, x = view[0], y = view[1];
    float speed;

    if (e->facing == EFFECT_FACE_SURFACE || e->facing == EFFECT_FACE_UP) {
        scalevector(right, &d->rot[0], wide);
        scalevector(up, &d->rot[2], -high);
        return;
    }
    speed = e->facing == EFFECT_FACE_VELOCITY ? speed_of(d->part, &way) : 0.0f;
    if (speed > 0.0f) {
        subtractvectors(&to, &cl_data_audio_camera.pos, &d->pos);
        crossproduct(&x, &way, &to);
        if (vectorlength(&x) > 0.0001f) {
            normalizevector(&x, &x);
            scalevector(right, &x, wide);
            scalevector(up, &way, high + speed * e->stretch * 0.5f);
            return;
        }
        x = view[0];
    }
    scalevector(right, &x, c * wide);
    scaleaddvectors(right, right, &y, s * wide);
    scalevector(up, &y, c * high);
    scaleaddvectors(up, up, &x, -s * high);
}

static void add_picture(const Drawn *d)
{
    static const float corners[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    const EffectRecord *e = d->record;
    const Texture *texture = &cl_data_texture[d->loaded->texture];
    const vec3 *view = cl_data_audio_camera.rot;
    const int columns = e->frames[0] > 0 ? e->frames[0] : 1, rows = e->frames[1] > 0 ? e->frames[1] : 1;
    const float part_wide = (float)texture->width / (float)columns, part_high = (float)texture->height / (float)rows;
    const float largest = part_wide > part_high ? part_wide : part_high, half = d->size * 0.5f, edge = d->line ? e->outline * d->part->scale : 0.0f;
    const Look look = {d->loaded->texture, e->glow, e->shading, d->line, KIND_PICTURE, e->soft_edge * d->part->scale};
    const float wide = largest > 0.0f ? half * part_wide / largest : half, high = largest > 0.0f ? half * part_high / largest : half;
    int frames[2], k, f;
    const float blend = frame_of(d, &frames[0], &frames[1]);
    vec3 right, up, middle = d->pos;

    if (batch_count == BATCH || (batch_count > 0 && memcmp(&look, &batch_look, sizeof look) != 0))
        flush();
    batch_look = look;
    picture_sides(d, wide + edge, high + edge, &right, &up);
    if (d->line) {
        vec3 to;

        /* The line goes behind the pictures around this one, so a cloud has one line around all of it. */
        subtractvectors(&to, &d->pos, &cl_data_audio_camera.pos);
        normalizevector(&to, &to);
        scaleaddvectors(&middle, &middle, &to, half * 0.5f);
    }
    for (k = 0; k < 4; k++) {
        Corner *c = &batch[batch_count * 4 + k];
        vec3 out;

        scalevector(&out, &right, corners[k][0]);
        scaleaddvectors(&out, &out, &up, corners[k][1]);
        addvectors(&c->pos, &middle, &out);
        c->extra = (vec3){blend, dotproduct(&out, &view[0]) / (half + edge), dotproduct(&out, &view[1]) / (half + edge)};
        for (f = 0; f < 2; f++) {
            c->uv[f * 2] = ((float)(frames[f] % columns) + (corners[k][0] + 1.0f) * 0.5f) / (float)columns;
            /* The first row of a picture file is the last one of a texture. */
            c->uv[f * 2 + 1] = 1.0f - ((float)(frames[f] / columns) + (1.0f - corners[k][1]) * 0.5f) / (float)rows;
        }
        memcpy(c->color, d->color, sizeof c->color);
        if (d->line)
            memcpy(c->color, e->outline_color, sizeof e->outline_color);
    }
    batch_count++;
}

/* ---- the models ---- */

static void draw_model(const Drawn *d, int line)
{
    const EffectRecord *e = d->record;
    const Model *model = &cl_data_model[d->loaded->model];
    const char *vertices = (const char *)model->render_verts;
    const int stride = model->vertex_floats * (int)sizeof(float);
    Drawn own = *d;
    int plain, i;
    Look look = {model_texture(d->loaded, &plain), e->glow, e->shading, line, KIND_MODEL, e->soft_edge * d->part->scale};

    look.kind = plain ? KIND_PLAIN_MODEL : KIND_MODEL;
    model_axes(&own);
    if (line) {
        const float side = d->loaded->side * d->size, grow = side > 0.0f ? 2.0f * e->outline * d->part->scale / side : 0.0f;
        const vec3 middle = effect_turned(own.rot, &d->loaded->middle);

        scaleaddvectors(&own.pos, &own.pos, &middle, -grow);
        for (i = 0; i < 3; i++)
            scalevector(&own.rot[i], &own.rot[i], 1.0f + grow);
        memcpy(own.color, e->outline_color, sizeof e->outline_color);
    }
    use_look(&look);
    glFrontFace(line ? FRONT_CCW : FRONT_CW);
    glPushMatrix();
    setupobjectrender(&own.pos, own.rot);
    glColor4f(own.color[0], own.color[1], own.color[2], own.color[3]);
    glVertexPointer(3, GL_FLOAT, stride, vertices + offsetof(ModelVertex, pos));
    glTexCoordPointer(2, GL_FLOAT, stride, vertices + offsetof(ModelVertex, texcoord));
    glNormalPointer(GL_FLOAT, stride, vertices + offsetof(ModelVertex, normal));
    glDrawArrays(GL_TRIANGLES, 0, model->num_tris * 3);
    glPopMatrix();
    glFrontFace(FRONT_CW);
}

static void draw_models_begin(int solid)
{
    glDisableClientState(ARRAY_COLOR);
    glEnable(CULL_FACE);
    glDepthMask((unsigned char)solid);
}

static void draw_model_and_line(const Drawn *d)
{
    if (d->record->outline > 0.0f)
        draw_model(d, 1);
    draw_model(d, 0);
}

/* ---- the frame ---- */

static int is_solid(const Drawn *d)
{
    return d->loaded->model >= 0 && !d->record->glow && d->record->soft_edge == 0.0f && d->color[3] >= 1.0f;
}

/* From far to near. Parts at the same distance keep one order, so nothing blinks. */
static int by_distance(const void *a, const void *b)
{
    const Drawn *x = a, *y = b;

    if (x->far != y->far)
        return x->far > y->far ? -1 : 1;
    return x->part->order != y->part->order ? (x->part->order < y->part->order ? -1 : 1) : y->line - x->line;
}

static int collect(void)
{
    int i, count = 0;

    for (i = 0; i < effect_part_count; i++) {
        const EffectLoaded *l = &effect_loaded[effect_parts[i].effect];
        Drawn *d = &drawn[count];

        if ((l->model >= 0 && !l->see_through) || !see(d, &effect_parts[i]))
            continue;
        d->far = vectordistance(&d->pos, &cl_data_audio_camera.pos);
        count++;
        if (l->model < 0 && d->record->outline > 0.0f) {
            drawn[count] = *d;
            drawn[count].line = 1;
            drawn[count++].far += d->size;
        }
    }
    return count;
}

static void draw_all(int count)
{
    int i, models = 1;

    draw_models_begin(1);
    for (i = 0; i < count; i++)
        if (is_solid(&drawn[i]))
            draw_model_and_line(&drawn[i]);
    glDepthMask(0);
    qsort(drawn, (size_t)count, sizeof drawn[0], by_distance);
    for (i = 0; i < count; i++) {
        const int model = drawn[i].loaded->model >= 0;

        if (is_solid(&drawn[i]))
            continue;
        if (model && !models) {
            flush();
            draw_models_begin(0);
        } else if (!model && models) {
            glEnableClientState(ARRAY_COLOR);
            glDisable(CULL_FACE);
        }
        models = model;
        if (model)
            draw_model_and_line(&drawn[i]);
        else
            add_picture(&drawn[i]);
    }
    flush();
}

void effects_draw(void)
{
    int count;

    world_lock_enter(WORLD_LOCK_FX);
    count = collect();
    if (count > 0) {
        glEnable(GL_BLEND);
        if (has_program) {
            cl_glUseProgramObjectARB(cl_data_programs[PROGRAM_EFFECT].program);
            cl_glActiveTextureARB(UNIT_DEPTH);
            glBindTexture(GL_TEXTURE_2D, cl_data_texture[sr_data_texturelist.sky].gl_name);
            cl_glActiveTextureARB(UNIT_COLOR);
        }
        glEnableClientState(ARRAY_POSITION);
        glEnableClientState(ARRAY_NORMAL);
        glEnableClientState(ARRAY_TEXCOORD);
        draw_all(count);
        glDisableClientState(ARRAY_COLOR);
        glDisableClientState(ARRAY_TEXCOORD);
        glDisableClientState(ARRAY_NORMAL);
        glDisableClientState(ARRAY_POSITION);
        if (has_program)
            cl_glUseProgramObjectARB(0);
    }
    world_lock_leave(WORLD_LOCK_FX);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(CULL_FACE);
    glDepthMask(1);
}
