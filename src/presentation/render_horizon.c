#include "presentation/render_horizon.h"

#include "core/config.h"
#include "core/perf.h"
#include "world/world_surface_snapshot.h"
#include "world/world_state.h"
#include "raymath.h"
#include "rlgl.h"

#include <math.h>
#include <string.h>

// Slide a fixed lattice across a tangent plane. Its planet-space points stay
// fixed when walking, rotating the camera or crossing a map seam. Only new
// rows need sampling. Rebase the plane before projection stretches appreciably.
enum { HALF = 32, SIDE = 2*HALF + 1, STEP = 16, SAMPLES_PER_FRAME = 80 };

typedef struct HorizonPoint {
    int x, z;
    bool valid;
    Vector3 planet;
    Color albedo;
} HorizonPoint;

typedef struct HorizonGrid {
    SurfaceFrame frame;
    HorizonPoint points[SIDE][SIDE];
    int next;
    int cx, cz;
    bool complete;
} HorizonGrid;

static HorizonGrid grids[2];
static HorizonGrid *active, *pending;
static uint64_t generation;

void ResetSurfaceHorizon(void)
{
    active = pending = NULL;
}

static Color BaseColor(SurfaceContractSample s)
{
    if (s.waterDepth > 0) return (Color){ 36, 98, 134, 255 };
    switch (s.biome) {
    case BIOME_MOUNTAIN: return (Color){ 80, 92, 104, 255 };
    case BIOME_SNOW: return (Color){ 183, 201, 213, 255 };
    case BIOME_DESERT: return (Color){ 168, 137, 94, 255 };
    case BIOME_FOREST: return (Color){ 42, 79, 69, 255 };
    default: return (Color){ 77, 111, 72, 255 };
    }
}

static HorizonPoint *PointAt(HorizonGrid *grid, int x, int z)
{
    return &grid->points[(z%SIDE + SIDE)%SIDE][(x%SIDE + SIDE)%SIDE];
}

static bool Matches(const HorizonPoint *point, int x, int z)
{
    return point->valid && point->x == x && point->z == z;
}

static HorizonGrid *StartGrid(HorizonGrid *grid, SurfaceFrame frame)
{
    memset(grid, 0, sizeof(*grid));
    grid->frame = frame;
    return grid;
}

static void SampleGrid(HorizonGrid *grid, const SurfaceContract *contract, int *budget)
{
    if (grid->complete) return;
    int cx = grid->cx, cz = grid->cz;
    for (int i = 0; i < SIDE*SIDE; ++i) {
        if (!*budget) return;
        int index = grid->next;
        grid->next = (index + 1) % (SIDE*SIDE);
        int x = cx + index%SIDE - HALF, z = cz + index/SIDE - HALF;
        HorizonPoint *point = PointAt(grid, x, z);
        if (Matches(point, x, z)) continue;
        (*budget)--;
        Vector3 local = { x*STEP, 0, z*STEP };
        Vector3 ray = SurfaceFrameLocalToPlanet(&grid->frame, local);
        SurfaceAddress address = SurfaceAddressFromDirection(
            grid->frame.anchor.bodyId, ray, 0);
        SurfaceContractSample sample;
        if (!SurfaceContractSampleAt(contract, address, &sample)) return;
        float height = sample.waterDepth > 0 ? sample.waterSurface : sample.elevation + 1;
        *point = (HorizonPoint){ x, z, true,
            Vector3Scale(Vector3Normalize(ray), SURFACE_RADIUS_BLOCKS + height),
            BaseColor(sample) };
    }
    grid->complete = true;
}

typedef struct HorizonVertex {
    Vector3 p;
    Color color;
    bool valid;
} HorizonVertex;

static HorizonVertex Project(const HorizonPoint *point, const SurfaceFrame *view,
                             Vector3 camera, float radius, const WorldLightingState *light)
{
    Vector3 p = SurfaceFramePlanetToLocal(view, point->planet);
    float range = sqrtf(p.x*p.x + p.z*p.z);
    // Bury the inner skirt under the real voxel terrain. The sampled water
    // must stay below the transparent water pass even at grazing angles.
    float overlap = Clamp((radius - range)/(radius*0.42f), 0, 1);
    p.y -= 1.5f + 40*overlap*overlap;
    float daylight = Clamp(light->ambientStrength + light->directStrength*0.20f, 0.1f, 1);
    Color base = ColorLerp(BLACK, point->albedo, daylight);
    float haze = 1 - expf(-fmaxf(range - light->fogStart, 0)*light->fogDensity);
    Color color = ColorLerp(base, light->fogColor, haze);
    p.x += camera.x;
    p.z += camera.z;
    return (HorizonVertex){ p, color, range > radius*0.42f };
}

static void Emit(HorizonVertex v)
{
    rlColor4ub(v.color.r, v.color.g, v.color.b, 255);
    rlVertex3f(v.p.x, v.p.y, v.p.z);
}

void DrawSurfaceHorizon(Vector3 camera, int distanceChunks,
                        const WorldLightingState *lighting)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    if (!lighting || lighting->underwaterAmount > 0.01f || !context.active ||
        context.kind != WORLD_SURFACE_HOME || WorldTerrainMode() != TERRAIN_VARIED ||
        distanceChunks < 1) return;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    if (!contract) return;
    SurfaceFrame view = SurfaceFrameAtMapCoordinates(context.bodyId,
        context.originX + camera.x, context.originZ + camera.z, 0);
    float travel = active ? Vector3DistanceSqr(view.origin, active->frame.origin) : 0;
    if (!active || generation != WorldCurrentGeneration() || travel > 1024*1024) {
        ResetSurfaceHorizon();
        active = StartGrid(grids, view);
        generation = WorldCurrentGeneration();
    } else if (!pending && travel > 512*512) {
        // Keep the old plane sliding while the next anchor fills in. Only
        // publish complete replacements, never a sweep of half-drawn rows.
        pending = StartGrid(active == grids ? grids + 1 : grids, view);
    }
    int budget = SAMPLES_PER_FRAME;
    HorizonGrid *grid = active;
    Vector3 offset = SurfaceFramePlanetToLocal(&grid->frame, view.origin);
    int cx = (int)roundf(offset.x/STEP), cz = (int)roundf(offset.z/STEP);
    if (grid->cx != cx || grid->cz != cz) {
        grid->cx = cx;
        grid->cz = cz;
        grid->complete = false;
    }
    SampleGrid(grid, contract, &budget);
    if (pending) {
        SampleGrid(pending, contract, &budget);
        if (pending->complete) {
            grid = active = pending;
            cx = grid->cx;
            cz = grid->cz;
            pending = NULL;
        }
    }
    float radius = (float)distanceChunks * CHUNK_SIZE;
    HorizonVertex rows[2][SIDE];
    bool drawing = false;
    for (int j = 0; j < SIDE; j++) {
        HorizonVertex *row = rows[j%2], *prev = rows[1-j%2];
        for (int i = 0; i < SIDE; i++) {
            int x = cx + i - HALF, z = cz + j - HALF;
            HorizonPoint *point = PointAt(grid, x, z);
            row[i] = Matches(point, x, z) ? Project(point, &view, camera, radius, lighting)
                                          : (HorizonVertex){ 0 };
            if (!i || !j || !row[i].valid || !row[i-1].valid ||
                !prev[i].valid || !prev[i-1].valid) continue;
            if (!drawing) {
                rlDrawRenderBatchActive();
                rlDisableBackfaceCulling();
                rlBegin(RL_TRIANGLES);
                PerfRecordDrawCall(PERF_DRAW_SOLID);
                drawing = true;
            }
            Emit(prev[i-1]); Emit(row[i-1]); Emit(row[i]);
            Emit(prev[i-1]); Emit(row[i]); Emit(prev[i]);
        }
    }
    if (drawing) {
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
}
