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
#include <stdlib.h>

static uint64_t generation = 1;
static unsigned samples, released, draws, edges, lookups;
static Chunk local = {.surfaceAddress = {0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0}};
static LiveLodColumn owner = {.source = &local};
static Camera3D camera;

static void PrepareView(ChunkRenderCoverageStats *stats)
{
    SurfaceDrawView view = SurfaceDrawFromCamera(camera, 0, 0, true);
    PrepareSurfaceHorizon(&view, &owner, 1, stats);
}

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
static unsigned cancelled, shadows;
static bool blind;
bool WorldRendererShadowSphereVisible(Vector3 center, float radius)
{
    assert(isfinite(center.z) && radius == 1);
    return true;
}
void WorldRendererDrawShadowModelTransformed(const Model *model, Matrix transform)
{
    assert(model && isfinite(transform.m12) && transform.m15 == 1);
    shadows++;
}
static bool held, track, hideWater;
static unsigned horizonAhead, closeJobs;
// Each aligned square owns a contiguous interval in Morton order. Check the
// entire cut for overlaps without materializing every chunk on the globe.
typedef struct Interval { uint64_t start, end; } Interval;
static Interval *covered;
static size_t coveredCount, capacity;

static uint64_t Morton(int face, unsigned u, unsigned v)
{
    uint64_t index = 0;
    for (unsigned bit = 1; bit < SURFACE_FACE_CHUNKS; bit *= 2) {
        index += (uint64_t)(u & bit)*bit;
        index += (uint64_t)(v & bit)*bit*2;
    }
    return (uint64_t)face*SURFACE_FACE_CHUNKS*SURFACE_FACE_CHUNKS + index;
}

static int CompareIntervals(const void *pa, const void *pb)
{
    const Interval *a = pa, *b = pb;
    return (a->start > b->start) - (a->start < b->start);
}

static bool Covered(int face, unsigned u, unsigned v)
{
    uint64_t index = Morton(face,u,v);
    size_t lo = 0, hi = coveredCount;
    while (lo < hi) {
        size_t mid = (lo+hi)/2;
        if (covered[mid].end <= index) lo = mid+1;
        else hi = mid;
    }
    return lo < coveredCount && covered[lo].start <= index;
}
struct FarJob { int unused; };
static FarJob job;
double GetTime(void) { return 0; }
FarStatus FarQueuePatch(const FarPatch *p, FarLookup lookup, FarJob **ticket)
{
    FarNeighbor own = lookup(p->origin), exact = lookup(local.surfaceAddress);
    assert(!*ticket && own.size == p->size && own.step == p->step);
    if (!owner.deferred) assert(exact.size == CHUNK_SIZE && exact.step == 1);
    SurfaceAddress corner = p->origin;
    corner.u += p->size-1;
    corner.v += p->size-1;
    FarNeighbor far = lookup(corner);
    assert(far.size == own.size && far.step == own.step);
    assert(SurfaceAddressIsValid(p->origin));
    assert(p->origin.u % p->size == 0 && p->origin.v % p->size == 0);
    assert(p->size >= CHUNK_SIZE && p->step == p->size/16);
    if (held) {
        Vector3 point = FarPoint(p->origin.face,p->origin.u+p->size/2,p->origin.v+p->size/2,0);
        horizonAhead += p->size >= 128 && point.y > fabsf(point.z);
        closeJobs += p->size<=32;
    }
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
    SurfaceAddress mid = p->origin;
    mid.u += p->size/2;
    mid.v += p->size/2;
    p->anchor = SurfaceFrameAt(mid).preciseOrigin;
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
    SurfaceDrawView expected = SurfaceDrawFromCamera(camera, 0, 0, true);
    assert(Vector3Distance(view->position, expected.camera.position) == 0);
    return !blind && !(hideWater && radius == 2);
}
void WorldRendererDrawModelTransformed(const Model *model, Matrix transform, Color tint, bool water)
{
    (void)tint; (void)water;
    assert(model && isfinite(transform.m0) && transform.m15 == 1);
    if (track) {
        const FarPatch *patch = (const FarPatch *)((const char *)model - offsetof(FarPatch,terrain));
        SurfaceAddress origin = patch->origin;
        if (coveredCount == capacity) {
            capacity = capacity ? 2*capacity : 256;
            covered = realloc(covered, capacity*sizeof(*covered));
            assert(covered);
        }
        uint64_t start = Morton(origin.face,origin.u/CHUNK_SIZE,origin.v/CHUNK_SIZE);
        uint64_t width = patch->size/CHUNK_SIZE;
        covered[coveredCount++] = (Interval){start,start+width*width};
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
        PrepareView(&stats);
        assert(stats.farBuilt <= 96 && !stats.farMissing);
        total += stats.farBuilt;
        if (!stats.farPending) break;
    }
    assert(!stats.farPending);
    stats.farBuilt = total;
    assert(stats.farPatches && !stats.farMissing && samples-released == stats.farPatches+1);
    return stats;
}
static void TestCoarseFootprints(void)
{
    for (int step=1; step <= SURFACE_FACE_BLOCKS/8; step*=2) {
        int centres = 0;
        for (int j=0; j<8; j++) for (int i=0; i<8; i++) {
            SurfaceAddress a = {0,SURFACE_FACE_POS_X,i*step,j*step,0};
            SurfaceAddress sample = FarSampleAddress(a,step);
            assert(sample.u/step == i && sample.v/step == j);
            a.u += step-1;
            a.v += step-1;
            assert(SurfaceAddressEqual(sample,FarSampleAddress(a,step)));
            centres += sample.u%step == step/2 && sample.v%step == step/2;
        }
        assert(step >= 128 ? centres < 4 : centres == 64);
    }
}

// Hold every worker while the pilot advances and then doubles back.
// Pending children must never open holes in an already loaded area.
static void TestMovingCut(void)
{
    ConfigureSurfaceHorizon(160,2);
    camera=(Camera3D){.target={0,0,1}};
    generation++;
    local.surfaceAddress=(SurfaceAddress){0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0};
    Vector2 start;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection(local.surfaceAddress),&start));
    camera.position=(Vector3){start.x,0,start.y};
    Prepare();
    for (int tick=0; tick<=96; ++tick) {
        held=tick%6!=0;
        int stride=tick<=48 ? tick : 96-tick;
        local.surfaceAddress.u=SURFACE_FACE_BLOCKS/2+stride*CHUNK_SIZE;
        Vector3 bearing=SurfaceAddressDirection(local.surfaceAddress);
        Vector2 coords;
        assert(SurfaceMapCoordinatesFromDirection(bearing,&coords));
        camera.position=(Vector3){coords.x,0,coords.y};
        ChunkRenderCoverageStats stats={0};
        owner.deferred=true;
        PrepareView(&stats);
        assert(stats.liveBackup+stats.livePending==1);
        coveredCount=0;
        track=true;
        DrawSurfaceHorizon(false,WHITE,&stats);
        track=false;
        qsort(covered,coveredCount,sizeof(*covered),CompareIntervals);
        for (size_t i=1; i<coveredCount; ++i) assert(covered[i-1].end<=covered[i].start);
        for(int u=-24; u<=24; ++u) for(int v=-24; v<=24; ++v) {
            bool occupied=Covered(0, local.surfaceAddress.u/CHUNK_SIZE+u,
                                    local.surfaceAddress.v/CHUNK_SIZE+v);
            if (occupied != (u || v || owner.deferred)) {
                fprintf(stderr,"uncovered or overlapping at tick %d (%d,%d) covered=%d\n",tick,u,v,occupied);
                assert(false);
            }
        }
    }
    held=false;
    generation++;
}

// Switching from the ship camera to the cabin exit moves the eye several
// metres at once. Never replace an exact landing pad by a distant parent,
// even when the eye begins walking before the new cut is published.
static void TestDeckTransition(void)
{
    ConfigureSurfaceHorizon(160,2);
    generation++;
    local.surfaceAddress=(SurfaceAddress){0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0};
    Vector2 start;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection(local.surfaceAddress),&start));
    camera=(Camera3D){.position={start.x,3515,start.y}, .target={0,0,1}};
    owner=(LiveLodColumn){.source=&local,.local=true,.distance=2};
    Prepare();
    camera.position.z += 3;
    for (int i=0; i<60; i++) {
        if (i>0 && i<24) camera.position.z+=.08f;
        ChunkRenderCoverageStats stats={0};
        PrepareView(&stats);
        assert(stats.liveLocal==1 && stats.livePending==0 && !owner.deferred);
    }
    owner=(LiveLodColumn){.source=&local};
    generation++;
}

static void TestDetachedBedClearance(void)
{
    TerrainLayers layers = {0};
    assert(TerrainLayersAddCavity(&layers,-200,100,-50));
    assert(SurfaceLiveClearance(3516,952,&layers) == 2564);
    assert(TerrainLayersAddRock(&layers,2896,3515));
    assert(TerrainLayersAddRock(&layers,6900,7240));
    assert(SurfaceLiveClearance(3516,952,&layers) == 1);
    assert(SurfaceLiveClearance(2890,952,&layers) == 6);
    assert(SurfaceLiveClearance(6911,952,&layers) == 0);
    assert(SurfaceLiveClearance(6880,952,&layers) == 20);
    assert(SurfaceLiveClearance(973,952,&layers) == 21);
    assert(SurfaceLiveClearance(94,-512,&layers) == 94-HOME_SEA_LEVEL);
    assert(SurfaceLiveRadius(SurfaceLiveClearance(5200,952,&layers)) == 0);
    assert(SurfaceLiveRadius(SurfaceLiveClearance(0,952,&layers)) == LIVE_LOD_RADIUS);
}

int main(void)
{
    TestDetachedBedClearance();
    TestCoarseFootprints();
    assert(SurfaceLiveRadius(-8000) == LIVE_LOD_RADIUS);
    assert(SurfaceLiveRadius(1350) == 0);
    assert(SurfaceHorizonRangeAt(30000) > SurfaceHorizonRangeAt(100));
    for (int h=0; h<1500; ++h)
        assert(SurfaceLiveRadius(h) >= SurfaceLiveRadius(h+1));
    held = true;
    camera.target=(Vector3){0,0,1};
    for (int i = 0; i < 3; i++) {
        ChunkRenderCoverageStats waiting = {0};
        PrepareView(&waiting);
        assert(waiting.farPending == waiting.farPatches+1 && waiting.farPending > 256);
        assert(!waiting.farBuilt && !waiting.farMissing);
    }
    // The initial queue must contain both a northern skyline and close
    // replacements even before workers have completed their first job.
    assert(horizonAhead>=32 && closeJobs>=8);
    generation++;
    held = false;
    ChunkRenderCoverageStats a = Prepare();
    assert(cancelled == 256);
    assert(a.farRange == 2048 && a.farQuality == 2 && a.farBuilt == a.farPatches+1);
    DrawSurfaceHorizon(false, WHITE, &a);
    DrawSurfaceHorizon(true, WHITE, &a);
    assert(a.farDraws == a.farPatches && a.farWater == a.farDraws && draws == 2*a.farDraws);
    blind = true;
    ChunkRenderCoverageStats outside = Prepare();
    DrawSurfaceHorizon(false, WHITE, &outside);
    DrawSurfaceHorizonShadows(&outside);
    assert(!outside.farDraws && shadows == a.farPatches && outside.landscapeShadows == shadows);
    assert(fabsf(MatrixDeterminant(SurfaceHorizonFrame())-1) < .001f);
    blind = false;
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
    PrepareView(&changing);
    track = true;
    DrawSurfaceHorizon(false, WHITE, &changing);
    track = false;
    DrawSurfaceHorizon(true, WHITE, &changing);
    assert(changing.farPending && changing.farDraws && changing.farWater == changing.farDraws);
    DrawSurfaceHorizonShadows(&changing);
    assert(changing.landscapeShadows == changing.farDraws);
    qsort(covered, coveredCount, sizeof(*covered), CompareIntervals);
    for (size_t i = 1; i < coveredCount; i++) assert(covered[i-1].end <= covered[i].start);
    // Refinement can cull extra tiles beyond the range. Verify every chunk
    // center inside the requested range, including folds, exactly once.
    Vector3 origin = SurfaceFrameAtMapCoordinates(0,0,0,0).origin;
    // At a face center this cap fits within +/- 320 chunks even with
    // projection distortion. On a smaller fixture visit all six faces.
    int start = SURFACE_FACE_CHUNKS > 640 ? SURFACE_FACE_CHUNKS/2-320 : 0;
    for (int f = 0; f < SURFACE_FACE_COUNT; f++)
        for (int v = start; v < SURFACE_FACE_CHUNKS-start; v++)
            for (int u = start; u < SURFACE_FACE_CHUNKS-start; u++) {
                Vector3 point = FarPoint(f, (u+.5f)*CHUNK_SIZE, (v+.5f)*CHUNK_SIZE, 0);
                if (Vector3Distance(origin, point) > 160 * CHUNK_SIZE) continue;
                bool exact = f == (int)local.surfaceAddress.face && u == local.surfaceAddress.u/CHUNK_SIZE &&
                             v == local.surfaceAddress.v/CHUNK_SIZE;
                assert(Covered(f,u,v) == !exact);
            }
    coveredCount=0;
    held = false;
    assert(Prepare().farBuilt);
    ConfigureSurfaceHorizon(160,2);
    assert(Prepare().farBuilt);
    local.surfaceAddress.u += CHUNK_SIZE;
    assert(!Prepare().farBuilt && lookups > stable);
    stable = lookups;
    assert(!Prepare().farBuilt && lookups == stable);
    ConfigureSurfaceHorizon(16,1);
    ChunkRenderCoverageStats small = Prepare();
    assert(small.farPatches < a.farPatches && small.farFaces == 1 && released);
    ConfigureSurfaceHorizon(2*SURFACE_FACE_CHUNKS,2);
    unsigned before = lookups;
    ChunkRenderCoverageStats whole = Prepare();
    assert(whole.farFaces == 63 && edges);
    // Lookups must follow adjacent quadtree nodes, not the physical length
    // of a border in chunks. Includes the six faces and the exact hole.
    assert(lookups-before < 12*whole.farPatches);
    // A vertical ascent must change the cut even at fixed longitude and
    // latitude. The back hemisphere remains selected but is occluded.
    camera.position.y = 12000;
    ChunkRenderCoverageStats high = Prepare();
    track=true;
    DrawSurfaceHorizon(false, WHITE, &high);
    track=false;
    assert(high.farBuilt && high.farPatches < whole.farPatches);
    // The visible cap has many more and smaller patches per square
    // kilometre. Check its footprint and the antipode, independent of LOD.
    uint64_t area=0;
    for (size_t i=0; i<coveredCount; ++i)
        area+=covered[i].end-covered[i].start;
    assert(high.farDraws>0 && area>0);
    assert(area<(uint64_t)SURFACE_FACE_CHUNKS*SURFACE_FACE_CHUNKS);
    assert(!SurfaceHorizonVisible(&camera,(Vector3){0,-2*SURFACE_RADIUS_BLOCKS,0},1));
    coveredCount=0;
    assert(!Prepare().farBuilt);
    camera.position.y = 180000;
    ChunkRenderCoverageStats orbit = Prepare();
    DrawSurfaceHorizon(false, WHITE, &orbit);
    assert(orbit.farFaces == 63 && orbit.farPatches < high.farPatches);
    assert(orbit.farDraws > 0 && orbit.farDraws < orbit.farPatches);
    assert(whole.farPatches < 24000);
    Vector2 map;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection((SurfaceAddress){0,0,0,0,0}), &map));
    camera.position = (Vector3){map.x, 100, map.y};
    ConfigureSurfaceHorizon(16,2);
    ChunkRenderCoverageStats corner = Prepare();
    assert(__builtin_popcount((unsigned)corner.farFaces) == 3 && !Prepare().farBuilt);
    generation++;
    ChunkRenderCoverageStats cold = Prepare();
    assert(cold.farBuilt == corner.farPatches+1 && cold.farFaces == corner.farFaces);
    TestMovingCut();
    TestDeckTransition();
    free(covered);
    ResetSurfaceHorizon();
    assert(samples == released);
    puts("render horizon tests passed");
}
