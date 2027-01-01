/* The lights of the effects, of the things and of the map.
 *
 * The game draws the depth of the world before its colors. Between the two, this file draws the light of all lamps in a picture of its own: the depth
 * gives the place of each pixel, and the places of the pixels around it give the side that the surface shows. Then the shaders of the world take the
 * light from that picture and multiply it with the color of the surface. So a lamp is as strong at night as at noon, and the number of lamps does not
 * change the shaders of the world. This is a light pre-pass.
 *
 * The shaders of the world are files of the game and know only the sun. effect_light_source puts the lines for the picture in the text that the game
 * read. The files do not change. A shader with other text has no lamps.
 *
 * All lamps go to the card in one call: each one is a square as large as its range on the screen, or as the box of its building. A lamp has no shadow,
 * and it goes through walls: only the side of a surface that faces it gets the light. A lamp of the map with inside_only ends at the box of its building.
 */
#include "render/effect_light.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "area.h"
#include "client.h"
#include "gl_slots.h"
#include "render/effect_parts.h"
#include "render/gl_state.h"
#include "render/lamp_shadow.h"
#include "render/map_lights.h"
#include "render/programs.h"
#include "render/thing_looks.h"
#include "render/view.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/opengl.h"
#include "textures/prop_clips.h"
#include "vectors.h"
#include "setup/world_lock.h"
#define WORLD_VIEW_KEEP_NAMES
#include "render/world_view.h"

enum { ONE = 1, LEQUAL = 0x203, GEQUAL = 0x206, CULL_FACE = 0x0b44, ARRAY_POSITION = 0x8074, ARRAY_NORMAL = 0x8075, ARRAY_COLOR = 0x8076, ARRAY_TEXCOORD = 0x8078, FRAMEBUFFER = 0x8d40, COLOR_ATTACHMENT = 0x8ce0,
       FRAMEBUFFER_COMPLETE = 0x8cd5, CLEAR_COLOR = 0x4000, CLEAR_STENCIL = 0x400, SCISSOR_TEST = 0xc11, STENCIL_TEST = 0xb90, STENCIL_EQUAL = 0x202, STENCIL_KEEP = 0x1e00, PROGRAM_SHADOW = 4, CLAMP_TO_EDGE = 0x812f, UNIT_COLOR = 0x84c0, LIGHT_UNIT = 3, FORMAT_RGBA8 = 0x8058, FORMAT_RGBA16F = 0x881a,
       GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803, GL_UNSIGNED_BYTE = 0x1401,
       SIDE_UNIT = 1, LIGHT_VECTORS = 6, FLARES_MAX = 8192, FLARE_CORNERS_MAX = 65536 };

#define ALL_VIEW 4.0f   /* the half side of a square 1 unit before the eye that covers the whole view */
#define NEAR_BOX 0.25f  /* a box that starts nearer than this covers the whole view */

#define BEAM_FULL 0.6f  /* the part of the angle of a beam with the full light. From there to the edge it gets weaker */
#define FLARE_CORE 0.3f /* the part of a glow that is almost white */
#define FLARE_LEAST 0.004f /* the size of a far glow over its distance. A far lamp stays a point of a few pixels and gets weaker */
#define FLARE_WEAKEST 0.05f
#define DEGREE 0.017453292f
#define WALL 0.1f       /* the outer side of a wall is at the edge of the box of its building, and it is not inside */
#define SIDE_SPACING 0.02f /* m, between two points of the depth that give the side of a surface */
#define SIDE_SPACING_COARSE 0.1f
#define MODEL_SIDE_FAR 60.0f
#define MODEL_NORMAL 0x14 /* where the normal stands in a corner of a model */
#define MODEL_HIDDEN 2    /* as ENTRY_HIDDEN in frame_models.c */
#define SHADOW_FAR 50.0f   /* m, the lamps with a shadow are nearer to the eye */
#define SHADOW_FADE 15.0f  /* the shadow gets weaker over this distance before */
#define SHADOW_LAMPS_MAX 16
#define SOFT_EDGE 0.2f     /* the part of a light that goes around an edge */
#define ROOM_LARGEST 128.0f /* a light with a longer range gets no search for its room */
#define HIGH 1000.0f    /* half the height of a box with no limit */
#define SMALL 0.004f    /* a light whose range is smaller than this part of its distance does not show */

/* A corner of the square of a light. The square has the whole light in each corner. */
typedef struct LightCorner {
    vec3 pos;
    float vectors[LIGHT_VECTORS][4]; /* place, color, way and box of EffectLight */
} LightCorner;

typedef struct FlareCorner {
    vec3 pos;
    float color[4];
} FlareCorner;

/* The glow of a lamp in this frame. */
typedef struct Flare {
    vec3 pos;
    float color[3], alpha, size, far;
} Flare;

static Flare flares[FLARES_MAX];
static int flare_count;

EffectLight effect_lights[EFFECT_LIGHTS_ON_PARTS];

static EffectLight *lights; /* all lights of this frame */
static int light_count, light_room;
static LightCorner *corners;
static int corner_room;
static FlareCorner flare_corners[FLARE_CORNERS_MAX];

static int has_program;
static uint32_t picture, sides, dark; /* the light, the sides of the surfaces, and one black pixel for a frame with no light */
static int picture_width, picture_height;

static const char vertex_source[] =
    "varying vec3 viewvec;\n"
    "varying vec4 place;\n"
    "varying vec4 light_color;\n"
    "varying vec4 way;\n"
    "varying vec4 box_x;\n"
    "varying vec4 box_y;\n"
    "varying vec4 box_z;\n"
    "void main()\n"
    "  {\n"
    "  place=gl_MultiTexCoord0;\n"
    "  light_color=gl_MultiTexCoord1;\n"
    "  way=gl_MultiTexCoord2;\n"
    "  box_x=gl_MultiTexCoord3;\n"
    "  box_y=gl_MultiTexCoord4;\n"
    "  box_z=gl_MultiTexCoord5;\n"
    "  viewvec=vec3(gl_ModelViewMatrix*gl_Vertex);\n"
    "  gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;\n"
    "  }\n";

#define POINT_SOURCE \
    "uniform sampler2D tex_depth;\n" \
    "uniform vec2 ooresolution;\n" \
    "varying vec3 viewvec;\n" \
    "vec3 point(vec2 at,vec2 ray)\n" \
    "  {\n" \
    "  vec4 depth;\n" \
    "  depth=texture2D(tex_depth,at);\n" \
    "  return normalize(vec3(ray,-1.0))*(depth.r*255.0*256.0+depth.g*255.0+depth.b*255.0/256.0+depth.a/256.0);\n" \
    "  }\n"

/* The side that each surface shows, one time for all lights. The points for the side of a near surface are place.x away, which is much more than a
 * step of the depth, so the steps do not show. Of the two neighbors on a line, the nearer one is on the same surface. */
static const char side_source[] =
    POINT_SOURCE
    "varying vec4 place;\n"
    "vec3 nearer(vec3 a,vec3 b)\n"
    "  {\n"
    "  return dot(a,a)<dot(b,b)?a:b;\n"
    "  }\n"
    "void main()\n"
    "  {\n"
    "  vec2 at;\n"
    "  vec2 ray;\n"
    "  vec2 across;\n"
    "  vec2 upward;\n"
    "  vec2 step_x;\n"
    "  vec2 step_y;\n"
    "  vec3 here;\n"
    "  vec3 side_x;\n"
    "  vec3 side_y;\n"
    "  float steps;\n"
    "  at=gl_FragCoord.xy*ooresolution;\n"
    "  ray=viewvec.xy/-viewvec.z;\n"
    "  across=dFdx(ray);\n"
    "  upward=dFdy(ray);\n"
    "  here=point(at,ray);\n"
    "  steps=floor(clamp(place.x/(length(here)*length(across)),1.0,32.0));\n"
    "  step_x=vec2(steps*ooresolution.x,0.0);\n"
    "  step_y=vec2(0.0,steps*ooresolution.y);\n"
    "  across*=steps;\n"
    "  upward*=steps;\n"
    "  side_x=nearer(point(at+step_x,ray+across)-here,here-point(at-step_x,ray-across));\n"
    "  side_y=nearer(point(at+step_y,ray+upward)-here,here-point(at-step_y,ray-upward));\n"
    "  gl_FragColor=vec4(normalize(cross(side_x,side_y))*0.5+0.5,1.0);\n"
    "  }\n";

/* The side of a model comes from its own normals: the depth has no corners as small as the ones of a hand or a door of a car. */
static const char model_vertex_source[] =
    "varying vec3 side;\n"
    "void main()\n"
    "  {\n"
    "  side=gl_NormalMatrix*gl_Normal;\n"
    "  gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;\n"
    "  }\n";

static const char model_side_source[] =
    "varying vec3 side;\n"
    "void main()\n"
    "  {\n"
    "  gl_FragColor=vec4(normalize(side)*0.5+0.5,1.0);\n"
    "  }\n";

static const char fragment_source[] =
    POINT_SOURCE
    "uniform sampler2D tex_side;\n"
    "varying vec4 place;\n"
    "varying vec4 light_color;\n"
    "varying vec4 way;\n"
    "varying vec4 box_x;\n"
    "varying vec4 box_y;\n"
    "varying vec4 box_z;\n"
    "void main()\n"
    "  {\n"
    "  vec2 at;\n"
    "  vec3 here;\n"
    "  vec3 to;\n"
    "  vec3 side;\n"
    "  float far;\n"
    "  float light;\n"
    "  float gloss;\n"
    "  at=gl_FragCoord.xy*ooresolution;\n"
    "  here=point(at,viewvec.xy/-viewvec.z);\n"
    "  to=place.xyz-here;\n"
    "  far=length(to)*place.w;\n"
    "  if (far>=1.0)\n"
    "    discard;\n"
    "  if (abs(dot(here,box_x.xyz)-box_x.w)>1.0||abs(dot(here,box_y.xyz)-box_y.w)>1.0||abs(dot(here,box_z.xyz)-box_z.w)>1.0)\n"
    "    discard;\n"
    "  to=normalize(to);\n"
    "  side=texture2D(tex_side,at).rgb*2.0-1.0;\n"
    "  light=dot(side,to)*(1.0-light_color.a)+light_color.a;\n"
    "  light=clamp(light,0.0,1.0)*clamp(dot(-to,way.xyz)-way.w,0.0,1.0);\n"
    "  far=1.0-far;\n"
    "  light*=far*far;\n"
    /* The gloss has the form of the one of the sun in the model shader of the game. */
    "  gloss=pow(max(dot(reflect(to,side),normalize(here)),0.0),16.0);\n"
    "  gl_FragColor=vec4(light_color.rgb,max(light_color.r,max(light_color.g,light_color.b))*gloss)*light;\n"
    "  }\n";

/* The lines that go in the text of a shader of the world: before "place" goes "line". The picture holds half of the light, so it has room for a light
 * that is stronger than the sun. Its alpha holds the gloss of the lamps. */
static const struct WorldShader {
    int program;
    const char *place, *line;
} world_shaders[] = {
    /* The game keeps the depth in red, green and blue, in steps of 4 millimeters. The free alpha gets the rest, or a near wall shows rings of light. */
    {5, "gl_FragColor=color;", "color.a=fract(fragdepth*256.0);\n  "},
    {0, "gl_FragColor=color;", "color.rgb+=texcolor*lamps();\n  "},
    {1, "if (shine>0.5)", "color.rgb+=texcolor*lamps();\n  "},
    {3, "gl_FragColor=color;", "color.rgb+=diffusecolor*gl_Color.rgb*lamps()+shine*lamps_gloss();\n  "},
    {9, "gl_FragColor=color;", "color.rgb+=texture2D(tex_detail,gl_TexCoord[1].st).rgb*texture2D(tex_color,gl_TexCoord[0].st).rgb*lamps();\n  "},
};

static const char lamps_source[] =
    "uniform sampler2D tex_light;\n"
    "uniform vec2 light_pixel;\n"
    "vec3 lamps()\n"
    "  {\n"
    "  return texture2D(tex_light,gl_FragCoord.xy*light_pixel).rgb*2.0;\n"
    "  }\n"
    /* The picture has no room for the color of the gloss, so it has the color of all the light at this point. */
    "vec3 lamps_gloss()\n"
    "  {\n"
    "  vec4 light;\n"
    "  light=texture2D(tex_light,gl_FragCoord.xy*light_pixel);\n"
    "  return light.rgb*(light.a*2.0/max(max(light.r,max(light.g,light.b)),0.001));\n"
    "  }\n";

char *effect_light_source(int program, char *source)
{
    size_t i;

    for (i = 0; source != NULL && i < sizeof world_shaders / sizeof world_shaders[0]; i++) {
        const struct WorldShader *w = &world_shaders[i];
        char *place = NULL, *next = source, *out;

        if (w->program != program || strncmp(source, "#version", 8) == 0)
            continue;
        /* The last one counts: a shader can have the same text in a comment before. */
        while ((next = strstr(next, w->place)) != NULL)
            place = next++;
        if (place == NULL)
            return source;
        out = os_malloc(strlen(source) + sizeof lamps_source + strlen(w->line));
        if (out == NULL)
            return source;
        sprintf(out, "%s%.*s%s%s", lamps_source, (int)(place - source), source, w->line, place);
        os_free(source);
        return out;
    }
    return source;
}

static void setup_program(int number, const float pixel[2])
{
    const uint32_t program = cl_data_programs[number].program;

    cl_glUseProgramObjectARB(program);
    cl_glUniform2fvARB(cl_glGetUniformLocationARB(program, "ooresolution"), 1, pixel);
    cl_glUniform1iARB(cl_glGetUniformLocationARB(program, "tex_depth"), 0);
    cl_glUniform1iARB(cl_glGetUniformLocationARB(program, "tex_side"), SIDE_UNIT);
    cl_glUseProgramObjectARB(0);
}

void effect_light_setup_program(void)
{
    const float pixel[2] = {1.0f / (float)cl_data_render_width, 1.0f / (float)cl_data_render_height};
    size_t i;

    for (i = 0; i < sizeof world_shaders / sizeof world_shaders[0]; i++) {
        const uint32_t world = cl_data_programs[world_shaders[i].program].program;

        cl_glUseProgramObjectARB(world);
        cl_glUniform1iARB(cl_glGetUniformLocationARB(world, "tex_light"), LIGHT_UNIT);
        cl_glUniform2fvARB(cl_glGetUniformLocationARB(world, "light_pixel"), 1, pixel);
    }
    cl_glUseProgramObjectARB(0);
    has_program = compileprogramobject(PROGRAM_EFFECT_LIGHT, vertex_source, fragment_source) && compileprogramobject(PROGRAM_LIGHT_SIDE, vertex_source, side_source) &&
                  compileprogramobject(PROGRAM_MODEL_SIDE, model_vertex_source, model_side_source);
    if (!has_program)
        return;
    setup_program(PROGRAM_EFFECT_LIGHT, pixel);
    setup_program(PROGRAM_LIGHT_SIDE, pixel);
}

/* Keep the strongest lights for the parts of the effects, in the order of the weights. */
static void keep_strongest(const EffectLight *light)
{
    int i = EFFECT_LIGHTS_ON_PARTS - 1;

    if (effect_lights[i].weight >= light->weight)
        return;
    for (; i > 0 && effect_lights[i - 1].weight < light->weight; i--)
        effect_lights[i] = effect_lights[i - 1];
    effect_lights[i] = *light;
}

static void add_light(const EffectLight *light)
{
    if (light_count == light_room) {
        const int wanted = light_room == 0 ? 256 : light_room * 2;
        EffectLight *more = realloc(lights, (size_t)wanted * sizeof *more);

        if (more == NULL)
            return;
        lights = more;
        light_room = wanted;
    }
    lights[light_count++] = *light;
    keep_strongest(light);
}

/* The place of a point of the world in the axes of the view. This runs for each lamp of the city, so it calls nothing. */
static void place_of(float place[3], const vec3 *pos)
{
    const vec3 *view = cl_data_audio_camera.rot, *eye = &cl_data_audio_camera.pos;
    const float x = pos->x - eye->x, y = pos->y - eye->y, z = pos->z - eye->z;
    int k;

    for (k = 0; k < 3; k++)
        place[k] = x * view[k].x + y * view[k].y + z * view[k].z;
}

/* Say if a ball can show in the view. "place" is its middle in the axes of the view, and the view looks along its -z axis. */
static int is_in_view(const float place[3], float radius)
{
    const float wide = cl_data_audio_camera.projection, high = wide * (float)cl_data_render_height / (float)cl_data_render_width;
    const float far = sqrtf(place[0] * place[0] + place[1] * place[1] + place[2] * place[2]);

    return place[2] < radius && radius > far * SMALL && fabsf(place[0]) + place[2] * wide < radius * sqrtf(1.0f + wide * wide) &&
           fabsf(place[1]) + place[2] * high < radius * sqrtf(1.0f + high * high);
}

/* Let a light end at the box of a place. Its square holds only the part of the box that the light reaches, and it stands at the front of this part, so
 * the walls of the building hide the light from the street. Return 0 when nothing of it is in the view. */
static int set_box(EffectLight *light, const vec3 *pos, float range, const MapPlace *box)
{
    const vec3 *view = cl_data_audio_camera.rot;
    const float wide = cl_data_audio_camera.projection, high = wide * (float)cl_data_render_height / (float)cl_data_render_width;
    const float s = sinf(box->heading), c = cosf(box->heading), height = box->height > 0.0f ? box->height * 0.5f : HIGH;
    const float half[3] = {fmaxf(box->width * 0.5f - WALL, WALL), height, fmaxf(box->depth * 0.5f - WALL, WALL)};
    const vec3 axes[3] = {{c, 0.0f, s}, {0.0f, 1.0f, 0.0f}, {-s, 0.0f, c}};
    float eye[3], turned[3][3], ends[3][2], low[2] = {1e9f, 1e9f}, top[2] = {-1e9f, -1e9f}, nearest = 1e9f, farthest = -1e9f;
    vec3 middle = box->pos, to;
    int i, k;

    middle.y += box->height > 0.0f ? height : 0.0f;
    subtractvectors(&to, pos, &middle);
    place_of(eye, &middle);
    for (i = 0; i < 3; i++) {
        const float at = dotproduct(&axes[i], &to);

        for (k = 0; k < 3; k++) {
            turned[i][k] = axes[i].x * view[k].x + axes[i].y * view[k].y + axes[i].z * view[k].z;
            light->box[i][k] = turned[i][k] / half[i];
        }
        light->box[i][3] = (eye[0] * turned[i][0] + eye[1] * turned[i][1] + eye[2] * turned[i][2]) / half[i];
        ends[i][0] = fmaxf(-half[i], at - range);
        ends[i][1] = fminf(half[i], at + range);
        if (ends[i][0] >= ends[i][1])
            return 0;
    }
    for (i = 0; i < 8; i++) {
        float far = -eye[2], side[2] = {eye[0], eye[1]};

        for (k = 0; k < 3; k++) {
            const float along = ends[k][i >> k & 1];

            side[0] += along * turned[k][0];
            side[1] += along * turned[k][1];
            far -= along * turned[k][2];
        }
        nearest = fminf(nearest, far);
        farthest = fmaxf(farthest, far);
        far = fmaxf(far, NEAR_BOX);
        side[0] /= far;
        side[1] /= far;
        for (k = 0; k < 2; k++) {
            low[k] = fminf(low[k], side[k]);
            top[k] = fmaxf(top[k], side[k]);
        }
    }
    if (farthest < 0.0f)
        return 0;
    if (nearest < NEAR_BOX)
        return 1;
    low[0] = fmaxf(low[0], -wide);
    low[1] = fmaxf(low[1], -high);
    top[0] = fminf(top[0], wide);
    top[1] = fminf(top[1], high);
    if (low[0] >= top[0] || low[1] >= top[1])
        return 0;
    light->is_apart = 1;
    for (i = 0; i < 4; i++) {
        scaleaddvectors(&light->square[i], &cl_data_audio_camera.pos, &view[2], -nearest);
        scaleaddvectors(&light->square[i], &light->square[i], &view[0], (i == 1 || i == 2 ? top[0] : low[0]) * nearest);
        scaleaddvectors(&light->square[i], &light->square[i], &view[1], (i >= 2 ? top[1] : low[1]) * nearest);
    }
    return 1;
}

/* Set the square that holds the whole range of a light. It stands right before the range, so a wall between the light and the eye hides it. From inside
 * of the range the light has no square and covers the view. */
static void set_square(EffectLight *light, float range)
{
    static const float sides[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    const vec3 *view = cl_data_audio_camera.rot;
    const float far = sqrtf(light->place[0] * light->place[0] + light->place[1] * light->place[1] + light->place[2] * light->place[2]);
    vec3 way, right, up, middle;
    float side;
    int k;

    if (far <= range * 1.05f)
        return;
    light->is_apart = 1;
    scalevector(&way, &view[0], light->place[0] / far);
    scaleaddvectors(&way, &way, &view[1], light->place[1] / far);
    scaleaddvectors(&way, &way, &view[2], light->place[2] / far);
    crossproduct(&right, &way, fabsf(way.y) < 0.95f ? &view[1] : &view[0]);
    normalizevector(&right, &right);
    crossproduct(&up, &right, &way);
    side = (far - range) * range / sqrtf(far * far - range * range);
    scaleaddvectors(&middle, &cl_data_audio_camera.pos, &way, far - range);
    for (k = 0; k < 4; k++) {
        scaleaddvectors(&light->square[k], &middle, &right, sides[k][0] * side);
        scaleaddvectors(&light->square[k], &light->square[k], &up, sides[k][1] * side);
    }
}

/* Put a light at a place of the world in the list. "beam" is NULL for a light to all sides, or the direction of the beam. "box" may be NULL. */
static void shine_at(const vec3 *pos, const float color[3], float strength, float range, const vec3 *beam, float angle, const MapPlace *box)
{
    const vec3 *view = cl_data_audio_camera.rot;
    EffectLight light = {0};
    float far;
    int k;

    if (!(strength > 0.0f) || !(range > 0.0f))
        return;
    place_of(light.place, pos);
    if (!is_in_view(light.place, range))
        return;
    far = sqrtf(light.place[0] * light.place[0] + light.place[1] * light.place[1] + light.place[2] * light.place[2]);
    for (k = 0; k < 3; k++)
        light.color[k] = color[k] * strength;
    light.place[3] = 1.0f / range;
    light.pos = *pos;
    light.range = range;
    light.far = far;
    light.is_open = box != NULL && box->kind != MAP_PLACE_BOX;
    /* A light goes a little around an edge, as if the floor sent some of it back: so a ceiling over a lamp is not black. An open lamp of the map stands
     * near walls and roofs, and its light must not pass to their other side. A lamp in a room has the box of its building for that. */
    light.color[3] = box == NULL || box->kind == MAP_PLACE_BOX ? SOFT_EDGE : 0.0f;
    /* The program takes clamp(dot(the way to the surface, way.xyz) - way.w, 0, 1). To all sides that is always 1. */
    light.way[3] = -1.0f;
    if (beam != NULL) {
        const float edge = cosf(angle * 0.5f * DEGREE), factor = 1.0f / (cosf(angle * 0.5f * BEAM_FULL * DEGREE) - edge);

        for (k = 0; k < 3; k++)
            light.way[k] = dotproduct(beam, &view[k]) * factor;
        light.way[3] = edge * factor;
    }
    light.weight = strength * range / (range + far);
    if (box == NULL || box->kind != MAP_PLACE_BOX)
        set_square(&light, range);
    else if (!set_box(&light, pos, range, box))
        return;
    add_light(&light);
}

static void add_flare(const vec3 *pos, const ModLight *light, float strength, const vec3 *beam)
{
    Flare *f = &flares[flare_count];
    vec3 to;
    float far, size = light->flare_size;

    subtractvectors(&to, &cl_data_audio_camera.pos, pos);
    far = vectorlength(&to);
    if (size < far * FLARE_LEAST) {
        strength *= size / (far * FLARE_LEAST);
        size = far * FLARE_LEAST;
        if (strength < FLARE_WEAKEST)
            return;
    }
    if (far > 0.001f)
        scalevector(&to, &to, 1.0f / far);
    /* The lamp of a beam does not glow to the back. */
    if (beam != NULL)
        strength *= fmaxf(dotproduct(beam, &to), 0.0f);
    if (!(size > 0.0f) || !(strength > 0.0f) || flare_count == FLARES_MAX)
        return;
    flare_count++;
    /* The lamp itself must not hide its glow. */
    scaleaddvectors(&f->pos, pos, &to, fminf(size * 0.5f, far * 0.5f));
    memcpy(f->color, light->color, sizeof f->color);
    f->alpha = fminf(strength, 1.0f);
    f->size = size;
    f->far = far;
}

static void collect_things(void)
{
    const double now = prop_clips_clock();
    int i;

    for (i = 0; i < thing_light_count; i++) {
        const ThingLight *t = &thing_lights[i];
        const ModLight *light = t->light;
        const float strength = thing_light_strength(t, now);
        vec3 pos, rot[3], way, beam = {light->direction[0], light->direction[1], light->direction[2]};

        if (!(strength > 0.0f) || !effect_axes_of(sr_view_human, sr_view_item, sr_view_object, t->entity, t->index, &pos, rot))
            continue;
        way = effect_turned(rot, &t->point);
        addvectors(&pos, &pos, &way);
        if (light->cone_angle > 0.0f) {
            beam = effect_turned(rot, &beam);
            normalizevector(&beam, &beam);
        }
        shine_at(&pos, light->color, strength, light->range, light->cone_angle > 0.0f ? &beam : NULL, light->cone_angle, NULL);
        add_flare(&pos, light, strength, light->cone_angle > 0.0f ? &beam : NULL);
    }
}

/* Say if the view can see the room of a light with inside_only. The rays of raycast.c mark the interiors that the game draws in this frame, and the
 * marks are for 8 blocks along x and z, and 2 blocks up. The surfaces that the light reaches are in the marked places, or nobody sees them. */
static int is_room_seen(const MapLight *m)
{
    const float scale = sr_data_area[0].inv_block_size, range = m->record->light.range;
    const float floor_y = m->box.pos.y, roof = m->box.height > 0.0f ? floor_y + m->box.height : m->pos.y + range;
    const float low = m->pos.y - range > floor_y ? m->pos.y - range : floor_y, top = m->pos.y + range < roof ? m->pos.y + range : roof;
    const int x0 = (int)((m->pos.x - range) * scale) >> 3, x1 = (int)((m->pos.x + range) * scale) >> 3;
    const int y0 = (int)(low * scale) >> 1, y1 = (int)(top * scale) >> 1;
    const int z0 = (int)((m->pos.z - range) * scale) >> 3, z1 = (int)((m->pos.z + range) * scale) >> 3;
    int x, y, z, cell;

    if (range > ROOM_LARGEST)
        return 1;
    for (z = z0; z <= z1; z++)
        for (x = x0; x <= x1; x++)
            for (y = y0; y <= y1; y++) {
                const int sector = area_blocksector(0, x * 8, y * 2, z * 8, &cell);

                if (sector != -1 && sr_data_area_sector.records[sector].interior_used[y & 3] != 0)
                    return 1;
            }
    return 0;
}

/* Each place has its own start of the pattern, so the lamps of a street do not blink together. */
static void collect_map(void)
{
    const double now = prop_clips_clock();
    int c, i;

    for (c = 0; c < map_light_cell_count; c++) {
        const MapLightCell *cell = &map_light_cells[c];
        float place[3];

        place_of(place, &cell->middle);
        if (!is_in_view(place, cell->radius))
            continue;
        for (i = cell->first; i < cell->first + cell->count; i++) {
            const MapLight *m = &map_lights[i];
            const ModLight *light = &m->record->light;
            const vec3 *beam = light->cone_angle > 0.0f ? &m->beam : NULL;
            float strength;

            if (!map_light_is_on(m))
                continue;
            place_of(place, &m->pos);
            if (!is_in_view(place, fmaxf(light->range, light->flare_size)) && !(light->flare_size > 0.0f))
                continue;
            if (m->box.kind == MAP_PLACE_BOX && !is_room_seen(m))
                continue;
            strength = light->brightness * mod_light_pattern(light, now + i * BLINK_APART);
            shine_at(&m->pos, light->color, strength, light->range, beam, light->cone_angle, &m->box);
            if (light->flare_size > 0.0f)
                add_flare(&m->pos, light, strength, beam);
        }
    }
}

static void collect(void)
{
    int i;

    light_count = flare_count = 0;
    memset(effect_lights, 0, sizeof effect_lights);
    for (i = 0; i < effect_part_count; i++) {
        const EffectPart *p = &effect_parts[i];
        const EffectRecord *e = effect_record(p->effect);
        vec3 pos, rot[3], to;
        float strength, life, color[3];

        if (e->light.count == 0)
            continue;
        life = p->life > 0 ? (float)p->age / (float)p->life : 0.0f;
        strength = mod_curve_at(&e->light, life, p->chance);
        if (strength <= 0.0f)
            continue;
        pos = p->pos;
        if (p->entity != 0) {
            if (!effect_axes_of(sr_view_human, sr_view_item, sr_view_object, p->entity, p->index, &pos, rot))
                continue;
            to = effect_turned(rot, &p->pos);
            addvectors(&pos, &pos, &to);
        }
        mod_colors_at(&e->light_color, life, color);
        shine_at(&pos, color, strength, e->light_range * p->scale, NULL, 0.0f, NULL);
    }
    collect_things();
    collect_map();
}

/* Make a picture, or give an old one a new size. "pixels" may be NULL. */
static void set_picture(uint32_t *name, int format, int width, int height, const void *pixels)
{
    if (*name == 0)
        glGenTextures(1, name);
    glBindTexture(GL_TEXTURE_2D, *name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

/* Make the pictures as large as the view. A card that cannot draw in a picture with half floats takes one with bytes. */
static void make_pictures(int has_framebuffer)
{
    static const unsigned char black[4];

    if (dark == 0)
        set_picture(&dark, FORMAT_RGBA8, 1, 1, black);
    if (picture != 0 && picture_width == cl_data_render_width && picture_height == cl_data_render_height)
        return;
    picture_width = cl_data_render_width;
    picture_height = cl_data_render_height;
    set_picture(&sides, FORMAT_RGBA8, picture_width, picture_height, NULL);
    set_picture(&picture, has_framebuffer ? FORMAT_RGBA16F : FORMAT_RGBA8, picture_width, picture_height, NULL);
    if (!has_framebuffer)
        return;
    cl_glFramebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT, GL_TEXTURE_2D, picture, 0);
    if (cl_glCheckFramebufferStatus(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE)
        set_picture(&picture, FORMAT_RGBA8, picture_width, picture_height, NULL);
}

/* Draw in a picture from here on. With no frame buffer the card draws on the screen, and end_picture copies it. */
static void start_picture(int has_framebuffer, uint32_t name)
{
    if (has_framebuffer)
        cl_glFramebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT, GL_TEXTURE_2D, name, 0);
}

static void end_picture(int has_framebuffer, uint32_t name)
{
    if (has_framebuffer)
        return;
    glBindTexture(GL_TEXTURE_2D, name);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, picture_width, picture_height);
}

static void draw_sides(int has_framebuffer)
{
    const vec3 *view = cl_data_audio_camera.rot;
    int k;

    cl_glUseProgramObjectARB(cl_data_programs[PROGRAM_LIGHT_SIDE].program);
    glDisable(GL_DEPTH_TEST);
    glBegin(GL_QUADS);
    /* The screen can have no alpha, and then the depth has steps of 4 millimeters. */
    glTexCoord2f(has_framebuffer ? SIDE_SPACING : SIDE_SPACING_COARSE, 0.0f);
    for (k = 0; k < 4; k++) {
        vec3 corner;

        scaleaddvectors(&corner, &cl_data_audio_camera.pos, &view[2], -1.0f);
        scaleaddvectors(&corner, &corner, &view[0], k == 1 || k == 2 ? ALL_VIEW : -ALL_VIEW);
        scaleaddvectors(&corner, &corner, &view[1], k >= 2 ? ALL_VIEW : -ALL_VIEW);
        glVertex3fv(&corner.x);
    }
    glEnd();
    glEnable(GL_DEPTH_TEST);
}

/* Draw the near models again over the picture of the sides. A far model is small, and the depth is good enough for it. */
static void draw_model_sides(void)
{
    int i;

    if (sr_data_debug.world_view)
        return;
    cl_glUseProgramObjectARB(cl_data_programs[PROGRAM_MODEL_SIDE].program);
    glEnable(CULL_FACE);
    glEnableClientState(ARRAY_POSITION);
    glEnableClientState(ARRAY_NORMAL);
    for (i = 0; i < cl_data_frame_model_count; i++) {
        const FrameEntry *entry = &cl_data_frame_models[cl_data_frame_model_order[i]];
        const Model *model = &cl_data_model[entry->model];
        const int stride = model->vertex_floats * 4;
        const uint8_t *vertices = (const uint8_t *)model->render_verts;
        const vec3 *corner = (const vec3 *)vertices;
        vec3 to;

        if (entry->flags & MODEL_HIDDEN || model->num_tris == 0)
            continue;
        /* The distance is the one of a corner: the body of a human has its corners in the world, and the place of its entry is 0. */
        scaleaddvectors(&to, &entry->pos, &entry->rot[0], corner->x);
        scaleaddvectors(&to, &to, &entry->rot[1], corner->y);
        scaleaddvectors(&to, &to, &entry->rot[2], corner->z);
        subtractvectors(&to, &to, &cl_data_audio_camera.pos);
        if (dotproduct(&to, &to) > MODEL_SIDE_FAR * MODEL_SIDE_FAR)
            continue;
        glPushMatrix();
        setupobjectrender(&entry->pos, entry->rot);
        glVertexPointer(3, GL_FLOAT, stride, vertices);
        glNormalPointer(GL_FLOAT, stride, vertices + MODEL_NORMAL);
        glDrawArrays(GL_TRIANGLES, 0, model->num_tris * 3);
        glPopMatrix();
    }
    glDisableClientState(ARRAY_NORMAL);
    glDisableClientState(ARRAY_POSITION);
    glDisable(CULL_FACE);
}

static int by_weight(const void *a, const void *b)
{
    const float x = ((const EffectLight *)a)->weight, y = ((const EffectLight *)b)->weight;

    return x < y ? 1 : x > y ? -1 : 0;
}

/* Write the four corners of the square of a light, with a part of its strength. */
static int write_square(int count, const EffectLight *light, float part)
{
    const vec3 *view = cl_data_audio_camera.rot;
    int k, n;

    for (k = 0; k < 4; k++) {
        LightCorner *c = &corners[count++];

        if (light->is_apart) {
            c->pos = light->square[k];
        } else {
            const float back = fminf(1.0f / light->place[3] - light->place[2], cl_data_view_far * 0.9f), side = back * ALL_VIEW;

            scaleaddvectors(&c->pos, &cl_data_audio_camera.pos, &view[2], -back);
            scaleaddvectors(&c->pos, &c->pos, &view[0], k == 1 || k == 2 ? side : -side);
            scaleaddvectors(&c->pos, &c->pos, &view[1], k >= 2 ? side : -side);
        }
        memcpy(c->vectors[0], light->place, sizeof c->vectors[0]);
        for (n = 0; n < 3; n++)
            c->vectors[1][n] = light->color[n] * part;
        c->vectors[1][3] = light->color[3];
        memcpy(c->vectors[2], light->way, sizeof c->vectors[2]);
        memcpy(c->vectors[3], light->box, sizeof light->box);
    }
    return count;
}

/* Write the squares of the lights that stand apart from the eye (is_apart = 1) or around it (0) after "count" corners, without the part that a shadow
 * can stop. */
static int write_corners(int count, int is_apart)
{
    int i;

    for (i = 0; i < light_count; i++)
        if (lights[i].is_apart == is_apart && lights[i].shadow < 1.0f)
            count = write_square(count, &lights[i], 1.0f - lights[i].shadow);
    return count;
}

/* Choose the nearest lamps for the shadows. */
static int find_shadow_lamps(int *found)
{
    static int most = -1;
    int count = 0, i, k;

    if (most < 0) {
        const char *text = getenv("SR_LAMP_SHADOWS");

        most = text != NULL ? atoi(text) : 0;
        most = most < 0 ? 0 : most > SHADOW_LAMPS_MAX ? SHADOW_LAMPS_MAX : most;
    }
    for (i = 0; i < light_count && most > 0; i++) {
        if (!lights[i].is_open || lights[i].far >= SHADOW_FAR || (count == most && lights[i].far >= lights[found[count - 1]].far))
            continue;
        if (count < most)
            count++;
        for (k = count - 1; k > 0 && lights[found[k - 1]].far > lights[i].far; k--)
            found[k] = found[k - 1];
        found[k] = i;
    }
    for (k = 0; k < count; k++)
        lights[found[k]].shadow = fminf((SHADOW_FAR - lights[found[k]].far) / SHADOW_FADE, 1.0f);
    return count;
}

/* Turn the arrays of the corners and the state of the light program on. */
static void start_lights(void)
{
    int k;

    cl_glUseProgramObjectARB(cl_data_programs[PROGRAM_EFFECT_LIGHT].program);
    glEnable(GL_BLEND);
    glBlendFunc(ONE, ONE);
    glEnable(GL_DEPTH_TEST);
    glDisable(CULL_FACE);
    glColorMask(1, 1, 1, 1); /* the game draws with no alpha */
    glVertexPointer(3, GL_FLOAT, sizeof corners[0], &corners[0].pos);
    for (k = 0; k < LIGHT_VECTORS; k++) {
        cl_glClientActiveTextureARB(UNIT_COLOR + k);
        glEnableClientState(ARRAY_TEXCOORD);
        glTexCoordPointer(4, GL_FLOAT, sizeof corners[0], corners[0].vectors[k]);
    }
}

static void end_lights(void)
{
    int k;

    for (k = LIGHT_VECTORS - 1; k >= 0; k--) {
        cl_glClientActiveTextureARB(UNIT_COLOR + k);
        glDisableClientState(ARRAY_TEXCOORD);
    }
    glDisable(GL_BLEND);
}

/* The square of a light around the eye stands at the end of its range: a surface that is farther hides it. */
static void draw_squares(int first, int count, int is_apart)
{
    glDepthFunc(is_apart ? LEQUAL : GEQUAL);
    glDrawArrays(GL_QUADS, first, count);
}

/* Let the shadow of a lamp write only in the pixels that the lamp can light. A lamp around the eye can light all of them. */
static void limit_to_square(const EffectLight *light)
{
    const vec3 *view = cl_data_audio_camera.rot;
    const float wide = cl_data_view_fov, high = cl_data_view_fov * cl_data_viewport_height / cl_data_viewport_width;
    float low[2] = {1.0f, 1.0f}, top[2] = {0.0f, 0.0f};
    int k, n, from[2], to[2];

    if (!light->is_apart)
        return;
    for (k = 0; k < 4; k++) {
        float at[2];
        vec3 way;

        subtractvectors(&way, &light->square[k], &cl_data_audio_camera.pos);
        at[0] = -dotproduct(&way, &view[2]);
        if (at[0] < cl_data_view_near)
            return;
        at[1] = dotproduct(&way, &view[1]) / (at[0] * high) * 0.5f + 0.5f;
        at[0] = dotproduct(&way, &view[0]) / (at[0] * wide) * 0.5f + 0.5f;
        for (n = 0; n < 2; n++) {
            low[n] = fminf(low[n], at[n]);
            top[n] = fmaxf(top[n], at[n]);
        }
    }
    for (n = 0; n < 2; n++) {
        const float size = n == 0 ? cl_data_viewport_width : cl_data_viewport_height;

        from[n] = (int)(fmaxf(low[n], 0.0f) * size);
        to[n] = (int)(fminf(top[n], 1.0f) * size) + 1;
    }
    if (to[0] <= from[0] || to[1] <= from[1])
        return;
    glEnable(SCISSOR_TEST);
    glScissor(from[0], from[1], to[0] - from[0], to[1] - from[1]);
}

/* Draw a lamp with its shadow: mark the pixels in the volumes as for the sun (depth.c), then light the others. */
static void draw_shadow_lamp(const EffectLight *light, int first)
{
    limit_to_square(light);
    glStencilMask(UINT32_MAX);
    glClearStencil(0);
    glClear(CLEAR_STENCIL);
    glstateshadowtwoside();
    cl_glUseProgramObjectARB(cl_data_programs[PROGRAM_SHADOW].program);
    lamp_shadow_draw(&light->pos, light->range);
    disabletwosidedstencil();
    glStencilOp(STENCIL_KEEP, STENCIL_KEEP, STENCIL_KEEP);
    glStencilFunc(STENCIL_EQUAL, 0, UINT32_MAX);
    start_lights();
    draw_squares(first, 4, light->is_apart);
    end_lights();
    glDisable(SCISSOR_TEST);
    glDisable(STENCIL_TEST);
    glEnable(GL_TEXTURE_2D);
}

static void draw_lights(int has_framebuffer)
{
    int shadow_lamps[SHADOW_LAMPS_MAX], shadow_count, k, apart, count;

    if (light_count > EFFECT_LIGHTS_MAX) {
        qsort(lights, (size_t)light_count, sizeof lights[0], by_weight);
        light_count = EFFECT_LIGHTS_MAX;
    }
    if (light_count + SHADOW_LAMPS_MAX > corner_room) {
        LightCorner *more = realloc(corners, (size_t)(light_room + SHADOW_LAMPS_MAX) * 4 * sizeof *more);

        if (more == NULL)
            return;
        corners = more;
        corner_room = light_room + SHADOW_LAMPS_MAX;
    }
    shadow_count = find_shadow_lamps(shadow_lamps);
    apart = write_corners(0, 1);
    count = write_corners(apart, 0);
    for (k = 0; k < shadow_count; k++)
        write_square(count + k * 4, &lights[shadow_lamps[k]], lights[shadow_lamps[k]].shadow);
    glDisable(CULL_FACE);
    glDepthMask(0);
    start_picture(has_framebuffer, sides);
    glBindTexture(GL_TEXTURE_2D, cl_data_texture[sr_data_texturelist.sky].gl_name);
    draw_sides(has_framebuffer);
    draw_model_sides();
    end_picture(has_framebuffer, sides);
    start_picture(has_framebuffer, picture);
    glColorMask(1, 1, 1, 1);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(CLEAR_COLOR);
    cl_glActiveTextureARB(UNIT_COLOR + SIDE_UNIT);
    glBindTexture(GL_TEXTURE_2D, sides);
    cl_glActiveTextureARB(UNIT_COLOR);
    glBindTexture(GL_TEXTURE_2D, cl_data_texture[sr_data_texturelist.sky].gl_name);
    glEnableClientState(ARRAY_POSITION);
    start_lights();
    draw_squares(0, apart, 1);
    draw_squares(apart, count - apart, 0);
    end_lights();
    for (k = 0; k < shadow_count; k++)
        draw_shadow_lamp(&lights[shadow_lamps[k]], count + k * 4);
    glDepthFunc(LEQUAL);
    glDisableClientState(ARRAY_POSITION);
    cl_glUseProgramObjectARB(0);
    glEnable(CULL_FACE);
    glDepthMask(1);
    glColorMask(1, 1, 1, 0);
    end_picture(has_framebuffer, picture);
}

void effect_light_prepare(int has_framebuffer, int has_depth)
{
    if (!has_program)
        return;
    world_lock_enter(WORLD_LOCK_FX);
    memset(effect_lights, 0, sizeof effect_lights);
    collect();
    make_pictures(has_framebuffer);
    if (light_count > 0 && has_depth)
        draw_lights(has_framebuffer);
    world_lock_leave(WORLD_LOCK_FX);
    cl_glActiveTextureARB(UNIT_COLOR + LIGHT_UNIT);
    glBindTexture(GL_TEXTURE_2D, light_count > 0 && has_depth ? picture : dark);
    cl_glActiveTextureARB(UNIT_COLOR);
}

/* A round glow that is strong in its middle, in rings of colors. A small one has fewer sides. Return the new number of corners. */
static int write_flare(const Flare *f, int count)
{
    static const float ring[3] = {0.0f, FLARE_CORE, 1.0f}, part[3] = {1.0f, 0.45f, 0.0f}, white[3] = {0.85f, 0.25f, 0.0f};
    const vec3 *view = cl_data_audio_camera.rot;
    const float wide = f->size / (f->far + 0.01f);
    const int sides = wide > 0.05f ? 16 : wide > 0.015f ? 8 : 4;
    int r, i, k, c;

    for (r = 0; r < 2; r++)
        for (i = 0; i < sides; i++)
            for (k = 0; k < 4; k++) {
                const int out = r + (k == 1 || k == 2);
                const float angle = (float)(i + (k >= 2)) * (6.2831853f / (float)sides), side = f->size * 0.5f * ring[out];
                FlareCorner *corner = &flare_corners[count++];

                for (c = 0; c < 3; c++)
                    corner->color[c] = f->color[c] + (1.0f - f->color[c]) * white[out];
                corner->color[3] = f->alpha * part[out];
                scaleaddvectors(&corner->pos, &f->pos, &view[0], cosf(angle) * side);
                scaleaddvectors(&corner->pos, &corner->pos, &view[1], sinf(angle) * side);
            }
    return count;
}

void effect_light_draw_flares(void)
{
    int i, count = 0;

    for (i = 0; i < flare_count && count + 128 <= FLARE_CORNERS_MAX; i++)
        count = write_flare(&flares[i], count);
    if (count == 0)
        return;
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDisable(CULL_FACE);
    glDisable(GL_TEXTURE_2D);
    glDepthMask(0);
    glBlendFunc(GL_SRC_ALPHA, ONE);
    glEnableClientState(ARRAY_POSITION);
    glEnableClientState(ARRAY_COLOR);
    glVertexPointer(3, GL_FLOAT, sizeof flare_corners[0], &flare_corners[0].pos);
    glColorPointer(4, GL_FLOAT, sizeof flare_corners[0], flare_corners[0].color);
    glDrawArrays(GL_QUADS, 0, count);
    glDisableClientState(ARRAY_COLOR);
    glDisableClientState(ARRAY_POSITION);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}
