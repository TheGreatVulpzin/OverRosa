/* The lights of the effects.
 *
 * The shaders of the world are files of the game and know only the sun. So a light goes over the finished picture of the world: the depth picture
 * gives the distance of each pixel, the distance gives the place, and the places of the pixels around it give the side that the surface shows.
 * This is one square for each light, as large as its range on the screen, so a light that is far away costs almost nothing.
 *
 * The light multiplies the picture, so a surface keeps its color. A surface in full shadow is almost black, so a small part of the light adds to the
 * picture. A light has no shadow, and it goes through walls: only the side of a surface that faces the light gets it.
 */
#include "render/effect_light.h"

#include <math.h>
#include <string.h>

#include "client.h"
#include "gl_slots.h"
#include "render/effect_parts.h"
#include "render/programs.h"
#include "sr_runtime.h"
#include "textures/opengl.h"
#include "vectors.h"
#define WORLD_VIEW_KEEP_NAMES
#include "render/world_view.h"

enum { ONE = 1, DST_COLOR = 0x0306, CULL_FACE = 0x0b44, UNIFORM_PIXEL = 0, UNIFORM_PLACE = 1, UNIFORM_COLOR = 2, UNIFORM_DEPTH = 8 };

#define ADDED_PART 0.1f /* how much of the light adds to the picture. The rest multiplies it */
#define ALL_VIEW 12.0f  /* the half side of a square 1 unit before the eye that covers the whole view */

EffectLight effect_lights[EFFECT_LIGHTS_MAX];
int effect_light_count;

static int has_program;

static const char vertex_source[] =
    "varying vec3 viewvec;\n"
    "void main()\n"
    "  {\n"
    "  viewvec=vec3(gl_ModelViewMatrix*gl_Vertex);\n"
    "  gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;\n"
    "  }\n";

/* The depth picture has steps of 4 millimeters. The points for the side of the surface are about 10 centimeters away, so the steps do not show. Of
 * the two neighbors on a line, the nearer one is on the same surface. */
static const char fragment_source[] =
    "uniform sampler2D tex_depth;\n"
    "uniform vec2 ooresolution;\n"
    "uniform vec4 place;\n"
    "uniform vec4 light_color;\n"
    "varying vec3 viewvec;\n"
    "vec3 point(vec2 at,vec2 ray)\n"
    "  {\n"
    "  vec3 depth;\n"
    "  depth=texture2D(tex_depth,at).rgb;\n"
    "  return normalize(vec3(ray,-1.0))*(depth.r*255.0*256.0+depth.g*255.0+depth.b*255.0/256.0);\n"
    "  }\n"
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
    "  vec3 to;\n"
    "  vec3 side_x;\n"
    "  vec3 side_y;\n"
    "  float far;\n"
    "  float steps;\n"
    "  float light;\n"
    "  at=gl_FragCoord.xy*ooresolution;\n"
    "  ray=viewvec.xy/-viewvec.z;\n"
    "  across=dFdx(ray);\n"
    "  upward=dFdy(ray);\n"
    "  here=point(at,ray);\n"
    "  to=place.xyz-here;\n"
    "  far=length(to)*place.w;\n"
    "  if (far>=1.0)\n"
    "    discard;\n"
    "  steps=floor(clamp(0.1/(length(here)*length(across)),1.0,32.0));\n"
    "  step_x=vec2(steps*ooresolution.x,0.0);\n"
    "  step_y=vec2(0.0,steps*ooresolution.y);\n"
    "  across*=steps;\n"
    "  upward*=steps;\n"
    "  side_x=nearer(point(at+step_x,ray+across)-here,here-point(at-step_x,ray-across));\n"
    "  side_y=nearer(point(at+step_y,ray+upward)-here,here-point(at-step_y,ray-upward));\n"
    "  light=dot(normalize(cross(side_x,side_y)),normalize(to))*0.8+0.2;\n"
    "  far=1.0-far;\n"
    "  gl_FragColor=vec4(light_color.rgb*clamp(light,0.0,1.0)*far*far,1.0);\n"
    "  }\n";

void effect_light_setup_program(void)
{
    static const char *const names[] = {"ooresolution", "place", "light_color", "tex_depth"};
    static const int places[] = {UNIFORM_PIXEL, UNIFORM_PLACE, UNIFORM_COLOR, UNIFORM_DEPTH};
    ProgramObject *program = &cl_data_programs[PROGRAM_EFFECT_LIGHT];
    float pixel[2];
    int i;

    has_program = compileprogramobject(PROGRAM_EFFECT_LIGHT, vertex_source, fragment_source);
    if (!has_program)
        return;
    pixel[0] = (float)(1.0 / (float)cl_data_render_width);
    pixel[1] = (float)(1.0 / (float)cl_data_render_height);
    cl_glUseProgramObjectARB(program->program);
    for (i = 0; i < 4; i++)
        program->uniforms[places[i]] = cl_glGetUniformLocationARB(program->program, names[i]);
    cl_glUniform2fvARB(program->uniforms[UNIFORM_PIXEL], 1, pixel);
    cl_glUniform1iARB(program->uniforms[UNIFORM_DEPTH], 0);
    cl_glUseProgramObjectARB(0);
}

/* Put a light in the list, which stays in the order of the weights. A full list drops the weakest one. */
static void add_light(const EffectLight *light)
{
    int i = effect_light_count < EFFECT_LIGHTS_MAX ? effect_light_count++ : EFFECT_LIGHTS_MAX - 1;

    if (i == EFFECT_LIGHTS_MAX - 1 && effect_lights[i].weight >= light->weight && effect_lights[i].weight > 0.0f)
        return;
    for (; i > 0 && effect_lights[i - 1].weight < light->weight; i--)
        effect_lights[i] = effect_lights[i - 1];
    effect_lights[i] = *light;
}

void effect_light_collect(void)
{
    const vec3 *view = cl_data_audio_camera.rot;
    int i, k;

    effect_light_count = 0;
    memset(effect_lights, 0, sizeof effect_lights);
    for (i = 0; i < effect_part_count; i++) {
        const EffectPart *p = &effect_parts[i];
        const EffectRecord *e = effect_record(p->effect);
        const float range = e->light_range * p->scale;
        EffectLight light;
        vec3 pos, rot[3], to;
        float strength, life;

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
        subtractvectors(&to, &pos, &cl_data_audio_camera.pos);
        light.place[0] = dotproduct(&to, &view[0]);
        light.place[1] = dotproduct(&to, &view[1]);
        light.place[2] = dotproduct(&to, &view[2]);
        /* The view looks along its -z axis. */
        if (light.place[2] > range)
            continue;
        light.place[3] = 1.0f / range;
        mod_colors_at(&e->light_color, life, light.color);
        for (k = 0; k < 3; k++)
            light.color[k] *= strength;
        light.color[3] = 1.0f;
        light.weight = strength * range / (range + vectorlength(&to));
        add_light(&light);
    }
}

/* The square that holds the whole range of a light. From inside of the range it covers the view. */
static void draw_square(const EffectLight *light)
{
    const vec3 *view = cl_data_audio_camera.rot;
    const float range = 1.0f / light->place[3], far = sqrtf(light->place[0] * light->place[0] + light->place[1] * light->place[1] + light->place[2] * light->place[2]);
    static const float corners[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    vec3 way, right, up, middle;
    float side;
    int k;

    if (far > range * 1.05f) {
        scalevector(&way, &view[0], light->place[0] / far);
        scaleaddvectors(&way, &way, &view[1], light->place[1] / far);
        scaleaddvectors(&way, &way, &view[2], light->place[2] / far);
        crossproduct(&right, &way, fabsf(way.y) < 0.95f ? &view[1] : &view[0]);
        normalizevector(&right, &right);
        crossproduct(&up, &right, &way);
        side = range / sqrtf(1.0f - range * range / (far * far));
        scaleaddvectors(&middle, &cl_data_audio_camera.pos, &way, far);
    } else {
        right = view[0];
        up = view[1];
        side = ALL_VIEW;
        scaleaddvectors(&middle, &cl_data_audio_camera.pos, &view[2], -1.0f);
    }
    glBegin(GL_QUADS);
    for (k = 0; k < 4; k++) {
        vec3 corner;

        scaleaddvectors(&corner, &middle, &right, corners[k][0] * side);
        scaleaddvectors(&corner, &corner, &up, corners[k][1] * side);
        glVertex3fv(&corner.x);
    }
    glEnd();
}

void effect_light_draw(void)
{
    const ProgramObject *program = &cl_data_programs[PROGRAM_EFFECT_LIGHT];
    int i, k, added;

    if (!has_program || effect_light_count == 0)
        return;
    cl_glUseProgramObjectARB(program->program);
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(CULL_FACE);
    glDepthMask(0);
    glBindTexture(GL_TEXTURE_2D, cl_data_texture[sr_data_texturelist.sky].gl_name);
    for (added = 0; added < 2; added++) {
        glBlendFunc(added ? ONE : DST_COLOR, ONE);
        for (i = 0; i < effect_light_count; i++) {
            float color[4];

            for (k = 0; k < 4; k++)
                color[k] = effect_lights[i].color[k] * (added ? ADDED_PART : 1.0f);
            cl_glUniform4fvARB(program->uniforms[UNIFORM_PLACE], 1, effect_lights[i].place);
            cl_glUniform4fvARB(program->uniforms[UNIFORM_COLOR], 1, color);
            draw_square(&effect_lights[i]);
        }
    }
    cl_glUseProgramObjectARB(0);
    glEnable(GL_DEPTH_TEST);
}
