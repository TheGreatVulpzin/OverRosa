/* The time that the GPU takes for the frames, for the frame log (slice S13). It uses a timer query of OpenGL (EXT_timer_query). The result of a frame is read
 * two frames later, so the read never makes the CPU wait for the GPU. See frame_log.h. */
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

static GLuint g_queries[QUERIES];
static int g_started[QUERIES];
static int g_index;
static int g_state; /* 0 not tried, 1 works, -1 not available */
static double g_last_ms = -1.0;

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
            glGenQueries(QUERIES, g_queries);
        fprintf(stderr, "FRAMELOG gpu=%s version=%s timer_query=%d\n", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION),
                g_state == 1);
    }
    if (g_state != 1)
        return;
    glBeginQuery(0x88BF, g_queries[g_index]);
}

void frame_log_gpu_end(void)
{
    GLuint available = 0;
    int oldest;

    if (g_state != 1 || !frame_log_enabled())
        return;
    glEndQuery(0x88BF);
    g_started[g_index] = 1;
    g_index = (g_index + 1) % QUERIES;
    /* The query of the slot that comes next is the oldest one: two frames ago. */
    oldest = g_index;
    if (!g_started[oldest])
        return;
    glGetQueryObjectuiv(g_queries[oldest], GL_QUERY_RESULT_AVAILABLE, &available);
    if (available) {
        unsigned long long nanoseconds = 0;

        g_get_result64(g_queries[oldest], GL_QUERY_RESULT, &nanoseconds);
        g_last_ms = (double)nanoseconds / 1000000.0;
        g_started[oldest] = 0;
    }
}

double frame_log_gpu_ms(void)
{
    return g_last_ms;
}
