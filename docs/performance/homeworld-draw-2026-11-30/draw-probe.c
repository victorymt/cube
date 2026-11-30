/* GNU ld wrappers for the separate function-cost experiment. See the accompanying README. */
#include "core/perf.h"
#include "presentation/render.h"
#include "presentation/surface_render_transform.h"
#include "world/chunks.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum Operation { ADMISSION, DISTANCE, TRANSFORM, BOUNDS, OPERATION_COUNT };
struct Pass {
    unsigned long calls[OPERATION_COUNT];
    double seconds[OPERATION_COUNT];
    double totalSeconds;
    unsigned frames;
};
static struct Pass mainPass, shadowPass;
static _Thread_local struct Pass *active;

static double Now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) abort();
    return ts.tv_sec + 1e-9 * ts.tv_nsec;
}

static double BeginPass(struct Pass *pass)
{
    int frame = PerfFrameIndex();
    if (PerfIsEnabled() && frame >= 120 && frame < 720) {
        active = pass;
        return Now();
    }
    return 0;
}

static void EndPass(const char *name, double start)
{
    if (!active) return;
    active->totalSeconds += Now() - start;
    if (++active->frames == 600) {
        static const char *const names[] = { "admission", "distance", "transform", "bounds" };
        printf("DRAW_PROBE %s frames=%u total_wall_mean_ms=%.6f", name, active->frames,
               active->totalSeconds * 1000 / active->frames);
        for (int i = 0; i < OPERATION_COUNT; i++)
            printf(" %s_calls=%lu %s_wall_mean_ms=%.6f", names[i], active->calls[i],
                   names[i], active->seconds[i] * 1000 / active->frames);
        putchar('\n');
    }
    active = NULL;
}

void __real_DrawWorld(const Camera3D *, Color, bool, const WorldLightingState *);
void __wrap_DrawWorld(const Camera3D *camera, Color tint, bool nether, const WorldLightingState *light)
{
    double start = BeginPass(&mainPass);
    __real_DrawWorld(camera, tint, nether, light);
    EndPass("world_main", start);
}

void __real_DrawWorldShadowMap(const Camera3D *, bool, const WorldLightingState *);
void __wrap_DrawWorldShadowMap(const Camera3D *camera, bool nether, const WorldLightingState *light)
{
    double start = BeginPass(&shadowPass);
    __real_DrawWorldShadowMap(camera, nether, light);
    EndPass("shadow", start);
}

/* Pause the outer context during a measured function so nested work is counted once. */
#define TIME_CALL(kind, type, expression)            \
    do {                                             \
        struct Pass *pass = active;                  \
        if (!pass) return (expression);              \
        active = NULL;                               \
        double start = Now();                        \
        type result = (expression);                  \
        pass->seconds[kind] += Now() - start;         \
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
