/* GNU ld wrappers for the separate function-cost experiment. See the accompanying README.
 *
 * The measured window comes from the collector's own accessors, never from
 * literals here: the default build warms up 120 frames and samples 600, while a
 * PERF_TESTING build shrinks both, and a probe that hardcoded 120/720/600 would
 * silently time the wrong frames or none at all.
 *
 * A pass remembers the pass it replaced, so opening a nested pass no longer
 * overwrites the enclosing one: the outer pass keeps accumulating and still
 * prints. Each pass prints exactly once per window when its frame count reaches
 * the sample size, then clears its counters. A second `stream profile` in the
 * same process restarts the frame index at zero, which is detected as a new
 * window, so a repeat measurement reports itself instead of staying silent or
 * adding to the previous numbers.
 */
#include "core/perf.h"
#include "presentation/render.h"
#include "presentation/surface_render_transform.h"
#include "world/chunks.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum Operation { ADMISSION, DISTANCE, TRANSFORM, BOUNDS, OPERATION_COUNT };
struct Pass {
    const char *name;
    struct Pass *outer;
    unsigned long calls[OPERATION_COUNT];
    double seconds[OPERATION_COUNT];
    double totalSeconds;
    unsigned frames;
    bool printed;
};
static struct Pass mainPass, shadowPass;
static _Thread_local struct Pass *active;

static double Now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) abort();
    return ts.tv_sec + 1e-9 * ts.tv_nsec;
}

static bool InWindow(int frame)
{
    int warmup = PerfWarmupFrames();
    return PerfIsEnabled() && frame >= warmup && frame < warmup + PerfSampleFrames();
}

static void ClearPass(struct Pass *pass)
{
    for (int i = 0; i < OPERATION_COUNT; i++) {
        pass->calls[i] = 0;
        pass->seconds[i] = 0.0;
    }
    pass->totalSeconds = 0.0;
    pass->frames = 0;
}

static void PrepareWindow(struct Pass *pass, const char *name)
{
    /* PerfConfigure() resets the collector frame index, so a frame number below
     * the warmup length means a new sampling window: start its counters fresh. */
    if (pass->printed && PerfFrameIndex() < PerfWarmupFrames()) {
        pass->printed = false;
        ClearPass(pass);
    }
    pass->name = name;
}

static double BeginPass(struct Pass *pass, const char *name)
{
    if (!pass || pass->printed) return 0.0;
    int frame = PerfFrameIndex();
    PrepareWindow(pass, name);
    if (!InWindow(frame) || pass->printed) return 0.0;
    pass->outer = active;
    active = pass;
    return Now();
}

static void PrintPass(struct Pass *pass)
{
    static const char *const names[] = { "admission", "distance", "transform", "bounds" };
    printf("DRAW_PROBE %s frames=%u total_wall_mean_ms=%.6f", pass->name, pass->frames,
           pass->totalSeconds * 1000 / pass->frames);
    for (int i = 0; i < OPERATION_COUNT; i++)
        printf(" %s_calls=%lu %s_wall_mean_ms=%.6f", names[i], pass->calls[i],
               names[i], pass->seconds[i] * 1000 / pass->frames);
    putchar('\n');
    fflush(stdout);
    pass->printed = true;
    ClearPass(pass);
}

static void EndPass(double start)
{
    struct Pass *pass = active;
    if (start <= 0.0 || !pass) return;
    pass->totalSeconds += Now() - start;
    /* `>=` rather than `==`: a skipped or repeated frame index must not swallow
     * the only report a process is going to produce. */
    if (++pass->frames >= (unsigned)PerfSampleFrames()) PrintPass(pass);
    active = pass->outer;
}

void __real_DrawWorld(const Camera3D *, Color, bool, const WorldLightingState *);
void __wrap_DrawWorld(const Camera3D *camera, Color tint, bool nether, const WorldLightingState *light)
{
    double start = BeginPass(&mainPass, "world_main");
    __real_DrawWorld(camera, tint, nether, light);
    EndPass(start);
}

void __real_DrawWorldShadowMap(const Camera3D *, bool, const WorldLightingState *);
void __wrap_DrawWorldShadowMap(const Camera3D *camera, bool nether, const WorldLightingState *light)
{
    double start = BeginPass(&shadowPass, "shadow");
    __real_DrawWorldShadowMap(camera, nether, light);
    EndPass(start);
}

/* Pause the outer context during a measured function so nested work is counted once. */
#define TIME_CALL(kind, type, expression)            \
    do {                                             \
        struct Pass *pass = active;                  \
        if (!pass) return (expression);              \
        active = NULL;                               \
        double start = Now();                        \
        type result = (expression);                  \
        pass->seconds[kind] += Now() - start;        \
        pass->calls[kind]++;                         \
        active = pass;                               \
        return result;                               \
    } while (0)

bool __real_ChunkWithinCoverageAdmission(const Chunk *);
bool __wrap_ChunkWithinCoverageAdmission(const Chunk *chunk)
{
    TIME_CALL(ADMISSION, bool, __real_ChunkWithinCoverageAdmission(chunk));
}

bool __real_ChunkWithinDrawDistance(const Chunk *, Vector3, int);
bool __wrap_ChunkWithinDrawDistance(const Chunk *chunk, Vector3 camera, int radius)
{
    TIME_CALL(DISTANCE, bool, __real_ChunkWithinDrawDistance(chunk, camera, radius));
}

Matrix __real_SurfaceChunkRenderTransform(const Chunk *, int, Vector3, int, int);
Matrix __wrap_SurfaceChunkRenderTransform(const Chunk *chunk, int y, Vector3 camera, int ox, int oz)
{
    TIME_CALL(TRANSFORM, Matrix, __real_SurfaceChunkRenderTransform(chunk, y, camera, ox, oz));
}

bool __real_SurfaceChunkRenderBounds(const Chunk *, int, Vector3 *, float *);
bool __wrap_SurfaceChunkRenderBounds(const Chunk *chunk, int y, Vector3 *center, float *radius)
{
    TIME_CALL(BOUNDS, bool, __real_SurfaceChunkRenderBounds(chunk, y, center, radius));
}
