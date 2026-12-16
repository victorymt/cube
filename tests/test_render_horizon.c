/* Exercise fixed face selection and ownership without a GPU. The distant
 * terrain replay covers actual cube neighbor transforms, materials and water. */
#include "presentation/render_horizon.h"
#include "presentation/world_renderer.h"
#include "world/surface_far.h"
#include "world/world_surface_snapshot.h"
#include "raymath.h"
#include <assert.h>
#include <stdio.h>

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
bool FarSamplePatch(FarPatch *p)
{
    assert(SurfaceAddressIsValid(p->origin));
    assert(p->origin.u % p->size == 0 && p->origin.v % p->size == 0);
    assert(p->size >= CHUNK_SIZE && (p->step == 1 || p->step == p->size/8));
    SurfaceAddress a = local.surfaceAddress;
    assert(a.face != p->origin.face || a.u/p->size != p->origin.u/p->size ||
           a.v/p->size != p->origin.v/p->size);
    samples++;
    return true;
}
bool FarBuildPatch(FarPatch *p, FarLookup lookup)
{
    assert(lookup(p->origin) == p && !lookup(local.surfaceAddress));
    p->solid = p->wet = true;
    return true;
}
void FarReleasePatch(FarPatch *p) { assert(p->solid); released++; }
bool SphereInFrustum(const Camera3D *view, Vector3 center, float radius)
{
    (void)center; (void)radius;
    return view == &camera;
}
void WorldRendererDrawModelTransformed(const Model *model, Matrix transform, Color tint, bool water)
{
    (void)tint; (void)water;
    assert(model && isfinite(transform.m0) && transform.m15 == 1);
    draws++;
}
void WorldRendererDrawOcean(const Model *model, Matrix transform, Color tint)
{
    WorldRendererDrawModelTransformed(model, transform, tint, true);
}
static ChunkRenderCoverageStats Prepare(void)
{
    ChunkRenderCoverageStats stats = {0};
    PrepareSurfaceHorizon(&camera, &owner, 1, &stats);
    assert(stats.farPatches && !stats.farMissing && samples-released == stats.farPatches);
    return stats;
}
int main(void)
{
    ChunkRenderCoverageStats a = Prepare();
    assert(a.farRange == 160 && a.farQuality == 2 && a.farBuilt == a.farPatches);
    DrawSurfaceHorizon(false, WHITE, &a);
    DrawSurfaceHorizon(true, WHITE, &a);
    assert(a.farDraws == a.farPatches && a.farWater == a.farDraws && draws == 2*a.farDraws);
    unsigned stable = lookups;
    assert(!Prepare().farBuilt && !released && lookups == stable);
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
