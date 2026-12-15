#include "presentation/render_horizon.h"

#include "core/config.h"
#include "core/perf.h"
#include "world/world_surface_snapshot.h"
#include "world/world_state.h"
#include "raymath.h"
#include "rlgl.h"

#include <math.h>
#include <string.h>

// Nested lattices share one tangent frame. Each ring doubles the stride,
// from half a chunk near the player to eight chunks at the outer edge.
// Two spare rows keep the old footprint intact while the next one fills.
enum { HALF = 16, SIDE = 2*HALF + 1, CACHE = SIDE + 2, LEVELS = 5,
       STEP = CHUNK_SIZE/2, SAMPLES_PER_FRAME = 80 };

typedef struct HorizonPoint {
    int x, z;
    bool valid;
    Vector3 planet;
    Color albedo;
    Vector3 normal;
} HorizonPoint;

typedef struct HorizonRing {
    HorizonPoint points[CACHE][CACHE];
    int next;
    int cx, cz;
    int targetX, targetZ;
    bool ready;
} HorizonRing;

typedef struct HorizonGrid {
    SurfaceFrame frame;
    HorizonRing rings[LEVELS];
} HorizonGrid;

static HorizonGrid grids[2];
static HorizonGrid *active, *pending;
static uint64_t generation;
static Vector3 lastOrigin;

void ResetSurfaceHorizon(void)
{
    active = pending = NULL;
}

static Color BaseColor(SurfaceContractSample s)
{
    if (s.waterDepth > 0) {
        float depth = Clamp((s.waterDepth - 1)/12.0f, 0, 1);
        return ColorLerp((Color){ 45, 129, 151, 255 }, (Color){ 23, 75, 119, 255 }, depth);
    }
    switch (s.biome) {
    case BIOME_MOUNTAIN: return (Color){ 105, 112, 120, 255 };
    case BIOME_SNOW: return (Color){ 183, 201, 213, 255 };
    case BIOME_DESERT: return (Color){ 168, 137, 94, 255 };
    case BIOME_FOREST: return (Color){ 50, 103, 67, 255 };
    default: return (Color){ 92, 137, 68, 255 };
    }
}

static HorizonPoint *PointAt(HorizonRing *ring, int x, int z)
{
    return &ring->points[(z%CACHE + CACHE)%CACHE][(x%CACHE + CACHE)%CACHE];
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

static bool SampleGrid(HorizonGrid *grid, Vector3 origin,
                       const SurfaceContract *contract, int *budget)
{
    // Invert the radial projection of the tangent plane when sliding it.
    Vector3 offset = SurfaceFramePlanetToLocal(&grid->frame, origin);
    offset = Vector3Scale(offset, SURFACE_RADIUS_BLOCKS/(SURFACE_RADIUS_BLOCKS + offset.y));
    for (int level = 0; level < LEVELS; ++level) {
        HorizonRing *ring = &grid->rings[level];
        int step = STEP << level;
        // Even coordinates make all four corners vertices of the next ring.
        int cx = 2*(int)roundf(offset.x/(2*step));
        int cz = 2*(int)roundf(offset.z/(2*step));
        // Finish each strip before taking another step. A diagonal move
        // needs more samples than one frame can provide.
        if (ring->next == SIDE*SIDE && (cx != ring->cx || cz != ring->cz)) {
            ring->targetX = ring->cx + (int)Clamp(cx - ring->cx, -2, 2);
            ring->targetZ = ring->cz + (int)Clamp(cz - ring->cz, -2, 2);
            ring->next = 0;
        }
        for (; ring->next < SIDE*SIDE; ring->next++) {
            int x = ring->targetX + ring->next%SIDE - HALF;
            int z = ring->targetZ + ring->next/SIDE - HALF;
            HorizonPoint *point = PointAt(ring, x, z);
            if (Matches(point, x, z)) continue;
            if (level > 0) {
                HorizonPoint *inner = PointAt(ring - 1, 2*x, 2*z);
                if (Matches(inner, 2*x, 2*z)) {
                    *point = *inner;
                    point->x = x;
                    point->z = z;
                    continue;
                }
            }
            if (!*budget) return false;
            (*budget)--;
            Vector3 local = { x*step, 0, z*step };
            Vector3 ray = SurfaceFrameLocalToPlanet(&grid->frame, local);
            SurfaceAddress address = SurfaceAddressFromDirection(
                grid->frame.anchor.bodyId, ray, 0);
            SurfaceContractSample sample;
            if (!SurfaceContractSampleAt(contract, address, &sample)) return false;
            float height = sample.waterDepth > 0 ? sample.waterSurface : sample.elevation + 1;
            Vector3 up = Vector3Normalize(ray);
            *point = (HorizonPoint){ x, z, true,
                Vector3Scale(up, SURFACE_RADIUS_BLOCKS + height),
                BaseColor(sample), { 0, 0, 0 } };
            if (sample.waterDepth > 0) point->normal = up;
        }
        ring->cx = ring->targetX;
        ring->cz = ring->targetZ;
        ring->ready = true;
    }
    return true;
}

typedef struct HorizonVertex {
    Vector3 p;
    Color color;
    bool valid;
    unsigned outside;
} HorizonVertex;

static Vector3 TerrainNormal(HorizonRing *ring, HorizonPoint *point)
{
    if (Vector3LengthSqr(point->normal) > 0) return point->normal;
    HorizonPoint *east = PointAt(ring, point->x + 1, point->z);
    HorizonPoint *north = PointAt(ring, point->x, point->z + 1);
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

static HorizonVertex Project(HorizonRing *ring, HorizonPoint *point,
                             const SurfaceFrame *view,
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
    float diffuse = fmaxf(0, Vector3DotProduct(TerrainNormal(ring, point), sun));
    float daylight = Clamp(light->ambientStrength*0.58f + light->directStrength*diffuse*0.48f, 0.1f, 1);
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
    if (!active || generation != WorldCurrentGeneration() || travel > 1024*1024 ||
        Vector3DistanceSqr(view.origin, lastOrigin) > 64*64) {
        ResetSurfaceHorizon();
        active = StartGrid(grids, view);
        generation = WorldCurrentGeneration();
    } else if (!pending && travel > 512*512) {
        // Keep the old plane sliding while the next anchor fills in. Only
        // publish complete replacements, never a sweep of half-drawn rows.
        pending = StartGrid(active == grids ? grids + 1 : grids, view);
    }
    lastOrigin = view.origin;
    int budget = SAMPLES_PER_FRAME;
    SampleGrid(active, view.origin, contract, &budget);
    if (pending && SampleGrid(pending, view.origin, contract, &budget)) {
        active = pending;
        pending = NULL;
    }
    float radius = (float)distanceChunks * CHUNK_SIZE;
    Vector3 sun = Vector3Subtract(SurfaceFrameLocalToPlanet(&view, lighting->sunDirection),
                                  view.origin);
    Matrix clip = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    HorizonVertex rows[2][SIDE];
    bool drawing = false;
    for (int level = 0; level < LEVELS; level++) {
        HorizonRing *ring = &active->rings[level];
        if (!ring->ready) break;
        HorizonRing *inner = level ? ring - 1 : NULL;
        int left = inner ? (inner->cx - HALF)/2 : 0;
        int right = left + HALF;
        int top = inner ? (inner->cz - HALF)/2 : 0;
        int bottom = top + HALF;
        for (int j = 0; j < SIDE; j++) {
            HorizonVertex *row = rows[j%2], *prev = rows[1-j%2];
            int z = ring->cz + j - HALF;
            for (int i = 0; i < SIDE; i++) {
                int x = ring->cx + i - HALF;
                if (inner && x > left && x < right && z > top && z < bottom) {
                    row[i] = (HorizonVertex){ 0 };
                    continue;
                }
                // Snap odd vertices to the coarser lattice. Use the same
                // point and normal on both sides of each shared edge.
                bool edge = !i || !j || i == SIDE-1 || j == SIDE-1;
                HorizonRing *source = ring;
                int sx = x, sz = z;
                if (edge && level+1 < LEVELS && ring[1].ready) {
                    source = ring + 1;
                    sx = (x - i%2)/2;
                    sz = (z - j%2)/2;
                }
                HorizonPoint *point = PointAt(source, sx, sz);
                row[i] = Matches(point, sx, sz)
                    ? Project(source, point, &view, &clip, sun, camera, radius, lighting)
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
    }
    if (drawing) {
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
}
