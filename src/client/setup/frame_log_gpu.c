/* The time that the GPU takes for the frames, for the frame log (slice S13). It uses a timer query of OpenGL (ARB_timer_query), one for each stage
 * of the frame, one after the other. The result of a frame is read two frames later, so the read never makes the CPU wait for the GPU. See
 * frame_log_gpu.h. */
#include "setup/frame_log_gpu.h"

#include <stdio.h>
#include <string.h>

#include "GLee.h"
#include "setup/frame_log.h"

/* The 64 bit result of a timer query has no slot in GLee, except in the EXT form, so it is loaded here (the same call that GLee uses). */
#ifdef _WIN32
#define LOAD_GL(name) wglGetProcAddress(name)
#else
#define LOAD_GL(name) ((void *)0)
#endif
typedef void(APIENTRY *QueryResult64)(GLuint query, GLenum name, unsigned long long *result);
static QueryResult64 g_get_result64;

#define QUERIES 3
#define TIME_ELAPSED 0x88BF

static GLuint g_queries[QUERIES][GPU_STAGES];
static int g_used[QUERIES][GPU_STAGES];
static int g_index;
static int g_current = -1;
static int g_state; /* 0 not tried, 1 works, -1 not available */
static double g_stage_ms[GPU_STAGES];
static double g_last_ms = -1.0;

static void close_stage(void)
{
    if (g_current >= 0)
        glEndQuery(TIME_ELAPSED);
    g_current = -1;
}

void frame_log_gpu_stage(int stage)
{
    if (g_state != 1 || !frame_log_enabled() || stage < 0 || stage >= GPU_STAGES)
        return;
    close_stage();
    glBeginQuery(TIME_ELAPSED, g_queries[g_index][stage]);
    g_used[g_index][stage] = 1;
    g_current = stage;
}

void frame_log_gpu_begin(void)
{
    if (!frame_log_enabled())
        return;
    if (g_state == 0) {
        const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
        const int has_arb = extensions != NULL && strstr(extensions, "GL_ARB_timer_query") != NULL;

        if (has_arb || GLEE_EXT_timer_query) {
            g_get_result64 = (QueryResult64)LOAD_GL("glGetQueryObjectui64v");
            if (g_get_result64 == 0)
                g_get_result64 = (QueryResult64)LOAD_GL("glGetQueryObjectui64vEXT");
        }
        g_state = g_get_result64 != 0 && glGenQueries != 0 && glBeginQuery != 0 && glEndQuery != 0 ? 1 : -1;
        if (g_state == 1)
            glGenQueries(QUERIES * GPU_STAGES, &g_queries[0][0]);
        fprintf(stderr, "FRAMELOG gpu=%s version=%s timer_query=%d\n", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION),
                g_state == 1);
    }
    if (g_state != 1)
        return;
    memset(g_used[g_index], 0, sizeof g_used[g_index]);
    g_current = -1;
    frame_log_gpu_stage(GPU_STAGE_PREP);
}

void frame_log_gpu_end(void)
{
    int oldest, stage, last = -1;
    GLuint available = 0;

    if (g_state != 1 || !frame_log_enabled())
        return;
    close_stage();
    g_index = (g_index + 1) % QUERIES;
    /* The slot that comes next holds the oldest frame: two frames ago. The queries end in order, so when the last stage has its result, all have. */
    oldest = g_index;
    for (stage = 0; stage < GPU_STAGES; stage++)
        if (g_used[oldest][stage])
            last = stage;
    if (last < 0)
        return;
    glGetQueryObjectuiv(g_queries[oldest][last], GL_QUERY_RESULT_AVAILABLE, &available);
    if (!available)
        return;
    g_last_ms = 0.0;
    for (stage = 0; stage < GPU_STAGES; stage++) {
        unsigned long long nanoseconds = 0;

        g_stage_ms[stage] = 0.0;
        if (!g_used[oldest][stage])
            continue;
        g_get_result64(g_queries[oldest][stage], GL_QUERY_RESULT, &nanoseconds);
        g_stage_ms[stage] = (double)nanoseconds / 1000000.0;
        g_last_ms += g_stage_ms[stage];
    }
    memset(g_used[oldest], 0, sizeof g_used[oldest]);
}

double frame_log_gpu_ms(void)
{
    return g_last_ms;
}

double frame_log_gpu_stage_ms(int stage)
{
    return stage >= 0 && stage < GPU_STAGES ? g_stage_ms[stage] : 0.0;
}
