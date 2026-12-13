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
    Vector3 normal;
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
            BaseColor(sample), { 0, 0, 0 } };
        if (sample.waterDepth > 0) point->normal = Vector3Normalize(ray);
    }
    grid->complete = true;
}

typedef struct HorizonVertex {
    Vector3 p;
    Color color;
    bool valid;
    unsigned outside;
} HorizonVertex;

static Vector3 TerrainNormal(HorizonPoint *point)
{
    if (Vector3LengthSqr(point->normal) > 0) return point->normal;
    HorizonPoint *east = PointAt(active, point->x + 1, point->z);
    HorizonPoint *north = PointAt(active, point->x, point->z + 1);
    if (!Matches(east, point->x + 1, point->z) || !Matches(north, point->x, point->z + 1))
        return Vector3Normalize(point->planet);
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(
        Vector3Subtract(east->planet, point->planet),
        Vector3Subtract(north->planet, point->planet)));
    if (Vector3DotProduct(normal, point->planet) < 0) normal = Vector3Negate(normal);
    point->normal = normal;
    return normal;
}

// A quad can safely be discarded only if all four corners lie outside
// the same clip plane. Keep straddling quads for the GPU to clip.
static unsigned OutsidePlanes(Vector3 p, const Matrix *m)
{
    float x = m->m0*p.x + m->m4*p.y + m->m8*p.z + m->m12;
    float y = m->m1*p.x + m->m5*p.y + m->m9*p.z + m->m13;
    float w = m->m3*p.x + m->m7*p.y + m->m11*p.z + m->m15;
    return (x < -w) | ((x > w) << 1) | ((y < -w) << 2) | ((y > w) << 3);
}

static HorizonVertex Project(HorizonPoint *point, const SurfaceFrame *view,
                             const Matrix *clip, Vector3 sun,
                             Vector3 camera, float radius, const WorldLightingState *light)
{
    Vector3 p = SurfaceFramePlanetToLocal(view, point->planet);
    float range = sqrtf(p.x*p.x + p.z*p.z);
    // Bury the inner skirt under the real voxel terrain. The sampled water
    // must stay below the transparent water pass even at grazing angles.
    float overlap = Clamp((radius - range)/(radius*0.42f), 0, 1);
    p.y -= 1.5f + 40*overlap*overlap;
    if (range <= radius*0.42f) return (HorizonVertex){ 0 };
    float diffuse = fmaxf(0, Vector3DotProduct(TerrainNormal(point), sun));
    float daylight = Clamp(light->ambientStrength*0.80f + light->directStrength*diffuse*0.24f, 0.1f, 1);
    Color base = ColorLerp(BLACK, point->albedo, daylight);
    float distance = sqrtf(range*range + (p.y-camera.y)*(p.y-camera.y));
    float haze = 1 - expf(-fmaxf(distance - light->fogStart, 0)*light->fogDensity);
    Color color = ColorLerp(base, light->fogColor, haze);
    p.x += camera.x;
    p.z += camera.z;
    return (HorizonVertex){ p, color, true, OutsidePlanes(p, clip) };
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
    Vector3 sun = Vector3Subtract(SurfaceFrameLocalToPlanet(&view, lighting->sunDirection),
                                  view.origin);
    Matrix clip = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    HorizonVertex rows[2][SIDE];
    bool drawing = false;
    for (int j = 0; j < SIDE; j++) {
        HorizonVertex *row = rows[j%2], *prev = rows[1-j%2];
        for (int i = 0; i < SIDE; i++) {
            int x = cx + i - HALF, z = cz + j - HALF;
            HorizonPoint *point = PointAt(grid, x, z);
            row[i] = Matches(point, x, z)
                ? Project(point, &view, &clip, sun, camera, radius, lighting)
                : (HorizonVertex){ 0 };
            if (!i || !j || !row[i].valid || !row[i-1].valid ||
                !prev[i].valid || !prev[i-1].valid) continue;
            if (row[i].outside & row[i-1].outside & prev[i].outside & prev[i-1].outside)
                continue;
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
