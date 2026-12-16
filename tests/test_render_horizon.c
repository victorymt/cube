/* Exercise fixed face selection and ownership without a GPU. The distant
 * terrain replay covers actual cube neighbor transforms, materials and water. */
#include "presentation/render_horizon.h"
#include "presentation/world_renderer.h"
#include "world/surface_far.h"
#include "world/world_surface_snapshot.h"
#include "raymath.h"
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

static uint64_t generation = 1;
static unsigned samples, released, draws, edges, lookups;
static Chunk local = {.surfaceAddress = {0,0,2048,2048,0}};
static LiveLodColumn owner = {.source = &local};
static Camera3D camera;

WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return (WorldSurfaceContext){.active=true, .kind=WORLD_SURFACE_HOME};
}
uint64_t WorldCurrentGeneration(void) { return generation; }

Vector3 FarPoint(SurfaceFace face, float u, float v, float height)
{
    return Vector3Scale(SurfaceAddressDirection((SurfaceAddress){0,face,u,v,0}),
                        SURFACE_RADIUS_BLOCKS + height);
}
SurfaceAddress FarAcross(SurfaceAddress cell, int side)
{
    lookups++;
    SurfaceAddress a = SurfaceAddressOffset(cell, (side==1)-(side==0), (side==3)-(side==2), 0);
    edges += a.face != cell.face;
    return a;
}
static unsigned cancelled;
static bool held, track, hideWater;
static unsigned char covered[SURFACE_FACE_COUNT][SURFACE_FACE_CHUNKS][SURFACE_FACE_CHUNKS];
struct FarJob { int unused; };
static FarJob job;
double GetTime(void) { return 0; }
FarStatus FarQueuePatch(const FarPatch *p, FarLookup lookup, FarJob **ticket)
{
    assert(!*ticket && lookup(p->origin) == p && !lookup(local.surfaceAddress));
    assert(SurfaceAddressIsValid(p->origin));
    assert(p->origin.u % p->size == 0 && p->origin.v % p->size == 0);
    assert(p->size >= CHUNK_SIZE && (p->step == 1 || p->step == p->size/8));
    *ticket = &job;
    return FAR_PENDING;
}
FarStatus FarPublishPatch(FarPatch *p, FarJob **ticket, bool borderChanged)
{
    assert(*ticket == &job);
    if (held) return FAR_PENDING;
    *ticket = NULL;
    if (borderChanged) return FAR_PENDING;
    if (!p->solid) samples++;
    p->solid = p->wet = true;
    p->waterRadius = 2;
    p->radius = 1;
    return FAR_READY;
}
void FarCancelPatch(FarJob **ticket) { if (*ticket) cancelled++; *ticket = NULL; }
void FarReleasePatch(FarPatch *p) { if (p->solid) released++; }
void FarStopWorkers(void) {}
bool SphereInFrustum(const Camera3D *view, Vector3 center, float radius)
{
    (void)center;
    return view == &camera && !(hideWater && radius == 2);
}
void WorldRendererDrawModelTransformed(const Model *model, Matrix transform, Color tint, bool water)
{
    (void)tint; (void)water;
    assert(model && isfinite(transform.m0) && transform.m15 == 1);
    if (track) {
        const FarPatch *patch = (const FarPatch *)((const char *)model - offsetof(FarPatch,terrain));
        SurfaceAddress origin = patch->origin;
        for (int v = 0; v < patch->size; v += CHUNK_SIZE)
            for (int u = 0; u < patch->size; u += CHUNK_SIZE) {
                unsigned char *slot = &covered[origin.face][(origin.u+u)/CHUNK_SIZE][(origin.v+v)/CHUNK_SIZE];
                assert(!*slot);
                *slot = 1;
            }
    }
    draws++;
}
void WorldRendererDrawOcean(const Model *model, Matrix transform, Color tint)
{
    WorldRendererDrawModelTransformed(model, transform, tint, true);
}
static ChunkRenderCoverageStats Prepare(void)
{
    ChunkRenderCoverageStats stats = {0};
    unsigned total = 0;
    for (int i = 0; i < 500; i++) {
        stats = (ChunkRenderCoverageStats){0};
        PrepareSurfaceHorizon(&camera, &owner, 1, &stats);
        assert(stats.farBuilt <= 96 && !stats.farMissing);
        total += stats.farBuilt;
        if (!stats.farPending) break;
    }
    assert(!stats.farPending);
    stats.farBuilt = total;
    assert(stats.farPatches && !stats.farMissing && samples-released == stats.farPatches);
    return stats;
}
int main(void)
{
    held = true;
    for (int i = 0; i < 3; i++) {
        ChunkRenderCoverageStats waiting = {0};
        PrepareSurfaceHorizon(&camera, &owner, 1, &waiting);
        assert(waiting.farPending == waiting.farPatches && waiting.farPending > 256);
        assert(!waiting.farBuilt && !waiting.farMissing);
    }
    generation++;
    held = false;
    ChunkRenderCoverageStats a = Prepare();
    assert(cancelled == 256);
    assert(a.farRange == 160 && a.farQuality == 2 && a.farBuilt == a.farPatches);
    DrawSurfaceHorizon(false, WHITE, &a);
    DrawSurfaceHorizon(true, WHITE, &a);
    assert(a.farDraws == a.farPatches && a.farWater == a.farDraws && draws == 2*a.farDraws);
    hideWater = true;
    ChunkRenderCoverageStats landOnly = Prepare();
    DrawSurfaceHorizon(false, WHITE, &landOnly);
    DrawSurfaceHorizon(true, WHITE, &landOnly);
    assert(landOnly.farDraws == a.farDraws && !landOnly.farWater);
    hideWater = false;
    unsigned stable = lookups;
    assert(!Prepare().farBuilt && !released && lookups == stable);
    // Hold every new child. Refining the same terrain must keep the
    // previous cut drawable for both passes until the group is ready.
    held = true;
    ConfigureSurfaceHorizon(160,3);
    ChunkRenderCoverageStats changing = {0};
    PrepareSurfaceHorizon(&camera, &owner, 1, &changing);
    track = true;
    DrawSurfaceHorizon(false, WHITE, &changing);
    track = false;
    DrawSurfaceHorizon(true, WHITE, &changing);
    assert(changing.farPending && changing.farDraws && changing.farWater == changing.farDraws);
    // Refinement can cull extra tiles beyond the range. Verify every chunk
    // center inside the requested range, including folds, exactly once.
    Vector3 origin = SurfaceFrameAtMapCoordinates(0,0,0,0).origin;
    for (int f = 0; f < SURFACE_FACE_COUNT; f++)
        for (int v = 0; v < SURFACE_FACE_CHUNKS; v++)
            for (int u = 0; u < SURFACE_FACE_CHUNKS; u++) {
                Vector3 point = FarPoint(f, (u+.5f)*CHUNK_SIZE, (v+.5f)*CHUNK_SIZE, 0);
                if (Vector3Distance(origin, point) > 160 * CHUNK_SIZE) continue;
                bool exact = f == (int)local.surfaceAddress.face && u == local.surfaceAddress.u/CHUNK_SIZE &&
                             v == local.surfaceAddress.v/CHUNK_SIZE;
                assert(covered[f][u][v] == !exact);
            }
    held = false;
    assert(Prepare().farBuilt);
    ConfigureSurfaceHorizon(160,2);
    assert(Prepare().farBuilt);
    local.surfaceAddress.u += CHUNK_SIZE;
    assert(Prepare().farBuilt && lookups > stable);
    stable = lookups;
    assert(!Prepare().farBuilt && lookups == stable);
    ConfigureSurfaceHorizon(16,1);
    ChunkRenderCoverageStats small = Prepare();
    assert(small.farPatches < a.farPatches && small.farFaces == 1 && released);
    ConfigureSurfaceHorizon(320,3);
    assert(Prepare().farFaces == 63 && edges);
    Vector2 map;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection((SurfaceAddress){0,0,0,0,0}), &map));
    camera.position = (Vector3){map.x, 100, map.y};
    ConfigureSurfaceHorizon(16,2);
    ChunkRenderCoverageStats corner = Prepare();
    assert(__builtin_popcount((unsigned)corner.farFaces) == 3 && !Prepare().farBuilt);
    generation++;
    ChunkRenderCoverageStats cold = Prepare();
    assert(cold.farBuilt == corner.farPatches && cold.farFaces == corner.farFaces);
    ResetSurfaceHorizon();
    assert(samples == released);
    puts("render horizon tests passed");
}
