/* Exercise fixed face selection and ownership without a GPU. The distant
 * terrain replay covers actual cube neighbor transforms, materials and water. */
#include "presentation/render_horizon.h"
#include "presentation/home_orbit.h"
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
static float clearance = INFINITY;

static void PrepareView(ChunkRenderCoverageStats *stats)
{
    SurfaceDrawView view = SurfaceDrawFromCamera(camera, 0, 0, true);
    PrepareSurfaceHorizon(&view, &owner, 1, clearance, stats);
}

static WorldSurfaceContext world = {.active=true, .kind=WORLD_SURFACE_HOME, .seed=5};
WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return world;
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
static bool blind, shaderReady = true;
bool WorldRendererIsReady(void) { return shaderReady; }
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
static bool held, track, hideWater, countJobs, failOnce;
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
static double elapsed, uploadDelay;
double GetTime(void) { return elapsed; }
FarStatus FarQueuePatch(const FarPatch *p, FarLookup lookup, bool atlas, FarJob **ticket)
{
    assert(atlas == shaderReady);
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
    if (countJobs) {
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
    if (failOnce) { failOnce=false; return FAR_FAILED; }
    if (borderChanged) return FAR_PENDING;
    if (!p->solid) samples++;
    SurfaceAddress mid = p->origin;
    mid.u += p->size/2;
    mid.v += p->size/2;
    p->anchor = SurfaceFrameAt(mid).preciseOrigin;
    elapsed += uploadDelay;
    p->gpuVertexBytes = 3072;
    p->cpuVertexBytes = 132;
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
        assert(stats.farBuilt <= stats.farUploadLimit && !stats.farMissing);
        assert(stats.farUploadBytes == 3072 * stats.farBuilt);
        assert(stats.farGpuVertexBytes == 3072 * (samples-released));
        assert(stats.farTickets <= 256 && stats.farTickets <= stats.farPending);
        total += stats.farBuilt;
        if (!stats.farPending) break;
    }
    assert(!stats.farPending);
    assert(stats.farResident == stats.farPatches+1);
    assert(stats.farPublished == stats.farResident);
    stats.farBuilt = total;
    assert(stats.farPatches && !stats.farMissing && samples-released == stats.farPatches+1);
    return stats;
}
static void TestSpaceProjection(void)
{
    Vector3 sites[] = {{0}, {336623.0625f,0,183695.8125f}, {-524288,0,-262144},
                       {524287.96875f,0,262143.96875f}};
    Vector3 axes[] = {{0,1,0}, {1,0,0}, {0,-1,0}, {0,0,1}, {.33f,.15f,-.68f}};
    Vector3 sun = {.3f,.92f,.1f}, front = {.3f,-.94f,.18f};
    for (unsigned i=0; i<sizeof sites/sizeof *sites; ++i) {
        SurfaceFrame launch=SurfaceFrameAtMapCoordinates(0,sites[i].x,sites[i].z,0);
        for (unsigned j=0; j<sizeof axes/sizeof *axes; ++j) {
            Vector3 radial=Vector3Normalize(axes[j]);
            Vector3 pos=Vector3Scale(radial,1+400000/SURFACE_RADIUS_BLOCKS);
            Camera3D space={.position=pos, .target=Vector3Add(pos,front),
                            .up={0,1,0}, .fovy=90, .projection=CAMERA_PERSPECTIVE};
            HomeOrbitView orbit={.lighting.sunDirection=sun};
            assert(HomeOrbitProject(&orbit,space,Vector3Zero(),1,sites[i]));
            Camera3D eye=orbit.view.camera;
            assert(fabsf(eye.position.y-400000)<.1f && eye.fovy==space.fovy);
            assert(fabsf(eye.position.x)<=32 && fabsf(eye.position.z)<=32);
            SurfaceFrame localFrame=SurfaceFrameAtMapCoordinates(0,
                orbit.view.originX+(double)eye.position.x, orbit.view.originZ+(double)eye.position.z, 0);
            Vector3 up=SurfaceFrameTransformVector(&localFrame,&launch,(Vector3){0,1,0});
            Vector3 sunBack=SurfaceFrameTransformVector(&localFrame,&launch,orbit.lighting.sunDirection);
            Vector3 frontBack=SurfaceFrameTransformVector(&localFrame,&launch,
                Vector3Normalize(Vector3Subtract(eye.target,eye.position)));
            assert(Vector3Distance(up,radial)<1e-5f);
            assert(Vector3Distance(sunBack,sun)<1e-5f);
            assert(Vector3Distance(frontBack,Vector3Normalize(front))<1e-5f);
            assert(Vector3Distance(SurfaceFrameTransformVector(&localFrame,&launch,eye.up),space.up)<1e-5f);
        }
    }
}

static ChunkRenderCoverageStats PrepareOrbit(void)
{
    SurfaceDrawView view=SurfaceDrawFromCamera(camera,0,0,true);
    ChunkRenderCoverageStats stats={0};
    PrepareSurfaceHorizon(&view,NULL,0,INFINITY,&stats);
    DrawSurfaceHorizon(false,WHITE,&stats);
    DrawSurfaceHorizon(true,WHITE,&stats);
    assert(stats.farFaces==63 && !stats.farMissing);
    return stats;
}

static void TestOrbitHandoff(void)
{
    ResetSurfaceHorizon();
    held=false;
    owner.deferred=true;
    camera.position=(Vector3){0,394000,0};
    ConfigureSurfaceHorizon(16,2);
    assert(PrepareOrbit().farPending);
    ChunkRenderCoverageStats ready=PrepareOrbit();
    assert(!ready.farPending && ready.farDraws && ready.farWater);
    unsigned before=samples;
    generation++;
    world.kind=WORLD_SURFACE_NONE;
    world.active=false;
    camera.position=(Vector3){-524288,10500,0};
    ChunkRenderCoverageStats space=PrepareOrbit();
    assert(!space.farPending && space.farDraws && space.farWater && samples==before);
    // Rounding the chord between antipodes can put it a few centimetres
    // beyond the diameter. The complete globe still covers both observers.
    camera.position=(Vector3){88557,10500,16989};
    assert(!PrepareOrbit().farPending);
    camera.position=(Vector3){88557-SURFACE_EQUATOR_BLOCKS/2,10500,-16989};
    assert(!PrepareOrbit().farPending && samples==before);
    generation++;
    world.kind=WORLD_SURFACE_HOME;
    world.active=true;
    camera.position=(Vector3){0,396000,0};
    ChunkRenderCoverageStats landed=PrepareOrbit();
    assert(!landed.farPending && landed.farDraws && landed.farWater && samples==before);
    ++world.seed;
    generation++;
    world.kind=WORLD_SURFACE_NONE;
    world.active=false;
    assert(PrepareOrbit().farPending);
    unsigned inFlight=cancelled;
    generation++;
    world.kind=WORLD_SURFACE_HOME;
    world.active=true;
    assert(PrepareOrbit().farPending && cancelled>inFlight);
    assert(!PrepareOrbit().farPending && samples>before);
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

// A pilot crossing a high shelf can outrun local streaming. The exact
// backup already under the camera must not be displaced by a coarse tile
// merely because the next horizon was selected during a cruise.
static void TestShelfBackup(void)
{
    ConfigureSurfaceHorizon(160,2);
    generation++;
    local.surfaceAddress=(SurfaceAddress){0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0};
    Vector2 start;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection(local.surfaceAddress),&start));
    camera=(Camera3D){.position={start.x,3580,start.y}, .target={0,0,1}};
    owner=(LiveLodColumn){.source=&local};
    Prepare();
    for (int tick=0; tick<16; ++tick) {
        camera.position.z += tick<8 ? 2 : -2;
        ChunkRenderCoverageStats stats={0};
        owner.deferred=true;
        PrepareView(&stats);
        assert(stats.liveBackup==1 && !stats.livePending && !owner.deferred);
    }
    // Live meshes cover at most four chunks at cruise speed. The next
    // ring must see the same detail as at low altitude, even with a gap
    // of several kilometres to the ground under the shelf.
    camera.position.z=start.y;
    generation++;
    ChunkRenderCoverageStats high=Prepare();
    clearance=100;
    ChunkRenderCoverageStats shelf=Prepare();
    assert(shelf.farBuilt && shelf.farPatches>high.farPatches);
    assert(shelf.farRange==high.farRange && shelf.farFaces==high.farFaces);
    assert(!Prepare().farBuilt);
    clearance=INFINITY;
    assert(Prepare().farPatches==high.farPatches);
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

// A failed quality reset can leave the same view using the legacy shader.
// It cannot draw previously packed UVs, even for an unchanged footprint.
static void TestAtlasFallback(void)
{
    camera = (Camera3D){.target={0,0,1}};
    local.surfaceAddress=(SurfaceAddress){0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0};
    ConfigureSurfaceHorizon(2048,2);
    generation++;
    shaderReady = true;
    ChunkRenderCoverageStats first = Prepare();
    assert(first.farBuilt && !Prepare().farBuilt);
    unsigned oldReleased = released;
    shaderReady = false;
    ChunkRenderCoverageStats fallback = Prepare();
    assert(fallback.farBuilt == first.farBuilt);
    assert(fallback.farResident == first.farResident && fallback.farPublished == first.farPublished);
    assert(released-oldReleased == first.farBuilt && !Prepare().farBuilt);
    // Float UVs remain valid after the shader recovers.
    shaderReady = true;
    assert(!Prepare().farBuilt);
    ResetSurfaceHorizon();
    assert(samples == released);

    // Fail during refinement, with the first cover visible and jobs queued.
    ChunkRenderCoverageStats waiting = {0};
    for (int i=0; i<8 && !waiting.farPublished; ++i) {
        waiting=(ChunkRenderCoverageStats){0};
        PrepareView(&waiting);
    }
    assert(waiting.farPublished && waiting.farTickets);
    oldReleased = released;
    unsigned oldCancelled = cancelled;
    shaderReady = false;
    ChunkRenderCoverageStats rebuilding = {0};
    PrepareView(&rebuilding);
    assert(!rebuilding.farPublished && !rebuilding.farBuilt && rebuilding.farTickets);
    assert(released-oldReleased == waiting.farPublished);
    assert(cancelled-oldCancelled == waiting.farTickets);
    assert(Prepare().farBuilt == first.farBuilt);
    ResetSurfaceHorizon();
    assert(samples == released);
}

static void TestUploadBudgets(void)
{
    camera = (Camera3D){.target={0,0,1}};
    local.surfaceAddress=(SurfaceAddress){0,0,SURFACE_FACE_BLOCKS/2,SURFACE_FACE_BLOCKS/2,0};
    for (int detail=1; detail<=3; ++detail) {
        shaderReady = detail != 1;
        ConfigureSurfaceHorizon(2048,detail);
        generation++;
        ChunkRenderCoverageStats stats = {0};
        PrepareView(&stats);
        assert(!stats.farBuilt && !stats.farPublished);
        assert(stats.farTickets == stats.farPending && stats.farTickets <= 256);
        uint64_t bytesPerTile = stats.farCpuTileBytes / stats.farResident;
        stats = (ChunkRenderCoverageStats){0};
        PrepareView(&stats);
        assert(stats.farBuilt == (uint64_t)(detail+1)*32);
        assert(stats.farUploadBytes == stats.farGpuVertexBytes);
        assert(stats.farCpuTileBytes == bytesPerTile * stats.farResident + 132 * stats.farBuilt);
        // At 1.1 ms per tile the three deadlines allow 2, 3 and 4 uploads.
        uploadDelay = .0011;
        stats = (ChunkRenderCoverageStats){0};
        PrepareView(&stats);
        assert(stats.farUploadBudgetUs == (uint64_t)(detail+1)*1000);
        assert(stats.farBuilt == (uint64_t)(detail+1));
        // The first ready tile can take longer than the time budget.
        uploadDelay = .010;
        stats = (ChunkRenderCoverageStats){0};
        PrepareView(&stats);
        assert(stats.farBuilt == 1 && stats.farUploadBytes == 3072 && stats.farPending);
        uploadDelay = 0;
        ResetSurfaceHorizon();
        assert(samples == released);
    }
}

// A pilot arriving above the ocean has no live columns to hide missing
// leaves. Verify both sides of a face edge throughout the first refinement.
static void TestColdArrival(void)
{
    ConfigureSurfaceHorizon(2048,2);
    generation++;
    owner.deferred=true;
    SurfaceAddress origin={0,0,12,SURFACE_FACE_BLOCKS/2,0};
    Vector2 map;
    assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection(origin),&map));
    camera=(Camera3D){.position={map.x,1680,map.y},.target={map.x+1,1680,map.y}};
    unsigned first=0;
    // A failed upload on the first batch must retry without revealing a gap.
    failOnce=true;
    for (int tick=0; tick<100; ++tick) {
        SurfaceDrawView view=SurfaceDrawFromCamera(camera,0,0,true);
        ChunkRenderCoverageStats stats={0};
        PrepareSurfaceHorizon(&view,NULL,0,INFINITY,&stats);
        coveredCount=0;
        track=true;
        DrawSurfaceHorizon(false,WHITE,&stats);
        track=false;
        DrawSurfaceHorizon(true,WHITE,&stats);
        assert(stats.farMissing==(tick==1) && stats.farBuilt<=stats.farUploadLimit);
        if (stats.farMissing) assert(!stats.farPublished && stats.farTickets);
        if (!stats.farPublished) {
            assert(!first && stats.farPending && !stats.farDraws && !stats.farWater);
            continue;
        }
        if (!first) {
            first=stats.farPublished;
            assert(stats.farPending && first<stats.farPatches);
            origin=SurfaceAddressOffset(origin,-24,0,0);
            assert(origin.face==4);
            assert(SurfaceMapCoordinatesFromDirection(SurfaceAddressDirection(origin),&map));
            camera.position=(Vector3){map.x,1680,map.y};
            camera.target=(Vector3){map.x+1,1680,map.y};
            held=true;
        } else if (held) {
            assert(first==stats.farPublished && !stats.farBuilt && stats.farPending);
            held=false;
        }
        assert(stats.farDraws && stats.farWater);
        qsort(covered,coveredCount,sizeof(*covered),CompareIntervals);
        for (size_t i=1; i<coveredCount; ++i) assert(covered[i-1].end<=covered[i].start);
        for (int u=-16; u<=16; ++u) for (int v=-16; v<=16; ++v) {
            SurfaceAddress cell=SurfaceAddressOffset(origin,u*CHUNK_SIZE,v*CHUNK_SIZE,0);
            assert(Covered(cell.face,cell.u/CHUNK_SIZE,cell.v/CHUNK_SIZE));
        }
        if (!stats.farPending) {
            assert(stats.farPublished==stats.farResident && stats.farPublished>first);
            ResetSurfaceHorizon();
            return;
        }
    }
    assert(false);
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
    countJobs = true;
    camera.target=(Vector3){0,0,1};
    unsigned initialTickets = 0;
    for (int i = 0; i < 3; i++) {
        ChunkRenderCoverageStats waiting = {0};
        PrepareView(&waiting);
        assert(waiting.farPending == waiting.farPatches+1 && waiting.farPending <= 256);
        assert(!waiting.farBuilt && !waiting.farMissing);
        assert(waiting.farTickets == waiting.farPending && !waiting.farGpuVertexBytes);
        assert(!waiting.farPublished);
        initialTickets=waiting.farTickets;
        assert(waiting.farCpuTileBytes >= waiting.farResident * sizeof(FarPatch));
    }
    // The initial queue must contain both a northern skyline and close
    // replacements even before workers have completed their first job.
    assert(horizonAhead>=16 && closeJobs>=8);
    generation++;
    held = false;
    ChunkRenderCoverageStats preview = {0};
    for (int i=0; i<8 && !preview.farPublished; i++) {
        preview=(ChunkRenderCoverageStats){0};
        horizonAhead=closeJobs=0;
        PrepareView(&preview);
        assert(!preview.farMissing && preview.farBuilt <= preview.farUploadLimit);
        if (!preview.farPublished) {
            DrawSurfaceHorizon(false, WHITE, &preview);
            DrawSurfaceHorizon(true, WHITE, &preview);
            assert(!preview.farDraws && !preview.farWater && preview.farPending);
        }
    }
    assert(cancelled == initialTickets);
    assert(preview.farPublished == initialTickets && preview.farTickets == 256);
    assert(preview.farPending > 256 && preview.farPatches > preview.farPublished);
    assert(horizonAhead>=32 && closeJobs>=8);
    countJobs=false;
    held=true;
    ChunkRenderCoverageStats paused={0};
    PrepareView(&paused);
    DrawSurfaceHorizon(false, WHITE, &paused);
    DrawSurfaceHorizon(true, WHITE, &paused);
    assert(paused.farPublished == initialTickets && paused.farPublished == paused.farDraws+1);
    assert(paused.farDraws == paused.farWater && !paused.farBuilt && paused.farPending);
    held=false;
    draws=0;
    ChunkRenderCoverageStats a = Prepare();
    assert(a.farUploadLimit == 96 && a.farUploadBudgetUs == 3000);
    assert(a.farRange == 2048 && a.farQuality == 2 && a.farBuilt == paused.farPending);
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
    unsigned previousReleases = released;
    assert(!Prepare().farBuilt && released == previousReleases && lookups == stable);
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
    assert(changing.farGpuVertexBytes == a.farGpuVertexBytes && !changing.farUploadBytes);
    assert(changing.farCpuTileBytes > a.farCpuTileBytes && changing.farTickets);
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
    TestShelfBackup();
    TestSpaceProjection();
    TestOrbitHandoff();
    ResetSurfaceHorizon();
    assert(samples == released);
    TestAtlasFallback();
    TestUploadBudgets();
    TestColdArrival();
    free(covered);
    assert(samples == released);
    puts("render horizon tests passed");
}
