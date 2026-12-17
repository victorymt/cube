#include "presentation/subvoxel_gallery.h"
#include "presentation/render_lod.h"
#include "presentation/render_lod_live.h"
#include "presentation/windmill.h"
#include "presentation/render.h"
#include "presentation/micro_rock.h"
#include "presentation/coastal_landmark.h"
#include "presentation/render_horizon.h"
#include "presentation/home_orbit.h"
#include "presentation/render_monument.h"
#include "presentation/render_dependencies.h"
#include "presentation/render_internal.h"
#include "presentation/surface_render_transform.h"

#include "core/simulation_time.h"
#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"

#include <limits.h>

static TransparentRenderItem *surfaceTransparentItems;
static int surfaceTransparentCount;
static int surfaceTransparentCapacity;
static int worldFrameCameraCx;
static int worldFrameCameraCz;
static int worldFrameShadowChunkRadius;
static int worldFrameEffectiveRenderDistance;
static bool worldFrameDrawSurfaceChunks;
static bool worldWaterDebugEnabled;
static bool worldWaterDebugThrough;
static WorldWaterRenderDebugInfo worldWaterDebugSnapshot;
static ChunkRenderCoverageStats worldFrameRenderCoverage;
/* Cache the common vertical span. Extra sections use caller scratch and
 * remain fully drawable without allocating a world-height array. */
#define CACHED_SECTIONS_PER_COLUMN 16
static SurfaceRenderItem surfaceItems[MAX_ACTIVE_CHUNKS][CACHED_SECTIONS_PER_COLUMN];
static uint64_t surfaceFrame;
static LiveLodColumn *live;
static int liveCount;
static SurfaceDrawView surfaceView;

static const SurfaceRenderItem *FrameItem(
    int slot, int index, const Chunk *chunk, Vector3 camera, int originX,
    int originZ, SurfaceRenderItem *scratch)
{
    SurfaceRenderItem *item;
    if (slot >= 0 && index < CACHED_SECTIONS_PER_COLUMN) item = &surfaceItems[slot][index];
    else {
        *scratch = (SurfaceRenderItem){0};
        item = scratch;
    }
    return SurfaceRenderItemPrepare(item, surfaceFrame, chunk, chunk->sections[index],
                                    camera, originX, originZ) ? item : NULL;
}
static int ModelTriangleCount(const Model *model);

static void AddModelTriangles(uint64_t *total, const Model *model)
{
    int count = ModelTriangleCount(model);
    if (count <= 0) return;
    if (*total > UINT64_MAX - (uint64_t)count) *total = UINT64_MAX;
    else *total += (uint64_t)count;
}

#define MAX_OTHER_TRANSPARENT_ITEMS (MAX_SPACE_CHUNKS + MAX_NETHER_CHUNKS)

static bool EnsureSurfaceTransparentCapacity(int required)
{
    if (required <= surfaceTransparentCapacity) return true;
    int capacity = surfaceTransparentCapacity > 0
        ? surfaceTransparentCapacity : 256;
    while (capacity < required) {
        if (capacity > INT_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if ((size_t)capacity > SIZE_MAX / sizeof(*surfaceTransparentItems)) {
        return false;
    }
    TransparentRenderItem *items = realloc(
        surfaceTransparentItems, (size_t)capacity * sizeof(*items));
    if (!items) return false;
    surfaceTransparentItems = items;
    surfaceTransparentCapacity = capacity;
    return true;
}

static Vector3 ChunkRenderCenter(int cx, int cz, float centerY)
{
    return (Vector3){
        (float)(cx * CHUNK_SIZE) + (float)CHUNK_SIZE * 0.5f,
        centerY,
        (float)(cz * CHUNK_SIZE) + (float)CHUNK_SIZE * 0.5f
    };
}

void WorldRenderFramePrepare(const Camera3D *camera,
                             int effectiveRenderDistance,
                             bool drawSurfaceChunks)
{
    if (++surfaceFrame == 0) {
        memset(surfaceItems, 0, sizeof(surfaceItems));
        surfaceFrame = 1;
    }
    bool home = drawSurfaceChunks && !PlanetWorldIsActive();
    WindmillPrepare(home, SpaceElapsedSimulationTime());
    CoastalRockPrepare(home);
    surfaceTransparentCount = 0;
    worldWaterDebugSnapshot = (WorldWaterRenderDebugInfo){
        .enabled = worldWaterDebugEnabled,
        .through = worldWaterDebugThrough
    };
    worldFrameCameraCx = 0;
    worldFrameCameraCz = 0;
    worldFrameEffectiveRenderDistance = effectiveRenderDistance;
    worldFrameDrawSurfaceChunks = drawSurfaceChunks;
    int cameraX = (int)floorf(camera->position.x);
    int cameraZ = (int)floorf(camera->position.z);
    worldFrameCameraCx = cameraX >= 0 ? cameraX / CHUNK_SIZE :
        -((-cameraX + CHUNK_SIZE - 1) / CHUNK_SIZE);
    worldFrameCameraCz = cameraZ >= 0 ? cameraZ / CHUNK_SIZE :
        -((-cameraZ + CHUNK_SIZE - 1) / CHUNK_SIZE);
    worldFrameShadowChunkRadius = WorldRendererShadowChunkRadius();
    if (worldFrameShadowChunkRadius > effectiveRenderDistance) {
        worldFrameShadowChunkRadius = effectiveRenderDistance;
    }
    SurfaceCoverageObservation coverage = { 0 };
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    bool physical = contract && SurfaceContractSupportsPhysicalCoverage(contract);
    surfaceView = SurfaceDrawFromCamera(*camera, WorldSurfaceMapOriginX(),
                                        WorldSurfaceMapOriginZ(), physical && drawSurfaceChunks);
    if (physical) (void)SurfaceContractCoverageObservation(contract, &coverage);
    ChunksRenderCoverageBeginFrame(&worldFrameRenderCoverage,
                                   coverage.sequence, coverage.requested,
                                   coverage.admitted, coverage.saturated);
    RenderDebugMode debug = WorldRendererDebugMode();
    float clearance;
    live = home && RenderDebugModeUsesHorizon(debug)
        ? PrepareLiveLod(camera->position, effectiveRenderDistance,
                         &worldFrameRenderCoverage, &liveCount, &clearance)
        : NULL;
    if (live) {
        worldFrameShadowChunkRadius = WorldRendererShadowChunkRadius();
        PrepareSurfaceHorizon(&surfaceView, live, liveCount, clearance, &worldFrameRenderCoverage);
    }
}

void WorldRenderSetWaterDebug(bool enabled)
{
    worldWaterDebugEnabled = enabled;
    worldWaterDebugSnapshot.enabled = enabled;
}

void WorldRenderSetWaterDebugThrough(bool enabled)
{
    worldWaterDebugThrough = enabled;
    worldWaterDebugSnapshot.through = enabled;
}

bool WorldRenderWaterDebugEnabled(void)
{
    return worldWaterDebugEnabled;
}

WaterRenderDebugInfo WorldRenderWaterDebugSnapshot(void)
{
    return worldWaterDebugSnapshot;
}

// A section can gain or lose geometry (including all foliage) at the
// handoff. Count the actual draws, but count the section just once.
static bool DrawSurfaceGeometry(const SurfaceRenderItem *item, ChunkLodLevel lod,
                                Color tint, bool shadow)
{
    bool fade = !live && item->previousCoverage > 0 && WorldRendererIsReady() &&
                WorldRendererDebugMode() == RENDER_DEBUG_MODE_FINAL;
    bool submitted = false;
    ChunkRenderCoverageStats *stats = &worldFrameRenderCoverage;
    for (int previous = 0; previous <= (int)fade; previous++) {
        const Model *solid = previous ? item->previousSolid : item->solid;
        const Model *flora = previous ? item->previousFlora : item->flora;
        if (!solid && !flora) continue;
        if (fade) {
            bool exact = lod == CHUNK_LOD_EXACT;
            float fraction = exact ? 1 - item->previousCoverage : item->previousCoverage;
            WorldRendererSetLodCoverage(shadow, fraction, exact != previous ? 1 : -1);
        }
        if (solid) {
            if (shadow) {
                WorldRendererDrawShadowModelTransformed(solid, item->transform);
                stats->shadowSolidDraws++;
                AddModelTriangles(&stats->shadowSolidTriangles, solid);
            } else {
                PerfRecordDrawCall(PERF_DRAW_SOLID);
                WorldRendererDrawModelTransformed(solid, item->transform, tint, false);
                stats->mainSolidDraws++;
                AddModelTriangles(&stats->mainSolidTriangles, solid);
            }
        }
        if (flora) {
            if (shadow) {
                WorldRendererDrawShadowModelTransformedTwoSided(flora, item->transform);
                stats->shadowFloraDraws++;
                AddModelTriangles(&stats->shadowFloraTriangles, flora);
            } else {
                PerfRecordDrawCall(PERF_DRAW_FLORA);
                WorldRendererDrawModelTransformedTwoSided(flora, item->transform, tint);
                stats->mainFloraDraws++;
                AddModelTriangles(&stats->mainFloraTriangles, flora);
            }
        }
        submitted = true;
    }
    if (fade) WorldRendererSetLodCoverage(shadow, 0, 0);
    return submitted;
}

static const Chunk *FrameColumn(int index, Vector3 camera, bool shadow, int *slot)
{
    ChunkRenderCoverageStats *stats = &worldFrameRenderCoverage;
    int distance = shadow ? worldFrameShadowChunkRadius : worldFrameEffectiveRenderDistance;
    if (live) {
        if (live[index].deferred) return NULL;
        *slot = live[index].landmarkSlot;
        if (shadow && live[index].distance > distance * CHUNK_SIZE) {
            stats->shadowDistanceCulledColumns++;
            return NULL;
        }
        return live[index].source;
    }
    *slot = index;
    const Chunk *chunk = ChunksView() + index;
    if (!chunk->loaded) return NULL;
    if (!ChunkWithinCoverageAdmission(chunk)) {
        if (shadow) stats->shadowAdmissionCulledColumns++;
        else stats->mainAdmissionCulledColumns++;
        return NULL;
    }
    if (!ChunkWithinDrawDistance(chunk, Vector3Add(camera, surfaceView.offset), distance)) {
        if (shadow) stats->shadowDistanceCulledColumns++;
        else stats->mainDistanceCulledColumns++;
        return NULL;
    }
    return chunk;
}

static void CollectSurfaceRenderItems(const Camera3D *camera, Color tint)
{
    if (!worldFrameDrawSurfaceChunks) return;

    int mapOriginX = surfaceView.originX;
    int mapOriginZ = surfaceView.originZ;
    int stableOrder = 0;
    for (int index = 0; index < (live ? liveCount : MAX_ACTIVE_CHUNKS); index++) {
        int i;
        const Chunk *chunk = FrameColumn(index, camera->position, false, &i);
        if (!chunk) continue;
        if (i >= 0) WindmillDraw(i, &surfaceView, false, tint, &worldFrameRenderCoverage);
        if (i >= 0) CoastalRockDraw(i, &surfaceView, false, tint, &worldFrameRenderCoverage);
        for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
             sectionIndex++) {
            worldFrameRenderCoverage.mainCandidateSections++;
              SurfaceRenderItem scratch;
              const SurfaceRenderItem *item = FrameItem(i, sectionIndex, chunk,
                  camera->position, mapOriginX, mapOriginZ, &scratch);
              if (!item) continue;
              bool frustumVisible = SphereInFrustum(camera, item->center, item->radius);
            PerfRecordWorldCandidate(true, frustumVisible);
            if (!frustumVisible) {
                worldFrameRenderCoverage.mainFrustumCulledSections++;
                continue;
            }
            worldFrameRenderCoverage.mainVisibleSections++;
              if (!item->ready)
                worldFrameRenderCoverage.mainTargetLodMissingSections++;
            bool submitted = false;
              const Model *waterModel = item->water;
            if (waterModel &&
                EnsureSurfaceTransparentCapacity(surfaceTransparentCount + 1)) {
                if (TransparentRenderItemAppendTransformed(
                    surfaceTransparentItems, surfaceTransparentCapacity,
                    &surfaceTransparentCount,
                      waterModel, item->transform, item->center,
                    camera->position, TRANSPARENT_RENDER_SURFACE,
                    chunk->cx, chunk->cz, stableOrder)) {
                    surfaceTransparentItems[surfaceTransparentCount - 1].sectionY =
                          item->sectionY;
                    worldFrameRenderCoverage.mainWaterDraws++;
                    AddModelTriangles(&worldFrameRenderCoverage.mainWaterTriangles,
                                      waterModel);
                    submitted = true;
                }
            }
            stableOrder++;
            if (DrawSurfaceGeometry(item, chunk->activeLod, tint, false)) submitted = true;
            if (submitted) worldFrameRenderCoverage.mainDrawnSections++;
        }
    }
}

void WorldRenderFrameShutdown(void)
{
    ResetLiveLod();
    live = NULL;
    ResetLodSample();
    memset(surfaceItems, 0, sizeof(surfaceItems));
    SubvoxelGalleryClear();
    MicroRockShutdown();
    CoastalRockShutdown();
    WindmillShutdown();
    RenderMonumentsShutdown();
    ResetSurfaceHorizon();
    surfaceFrame = 0;
    free(surfaceTransparentItems);
    surfaceTransparentItems = NULL;
    surfaceTransparentCount = 0;
    surfaceTransparentCapacity = 0;
    worldWaterDebugSnapshot = (WorldWaterRenderDebugInfo){
        .enabled = worldWaterDebugEnabled,
        .through = worldWaterDebugThrough
    };
}

static int ModelTriangleCount(const Model *model)
{
    if (!model || !model->meshes || model->meshCount <= 0) return 0;
    int total = 0;
    for (int meshIndex = 0; meshIndex < model->meshCount; meshIndex++) {
        int triangles = model->meshes[meshIndex].triangleCount;
        if (triangles <= 0) continue;
        if (total > INT_MAX - triangles) return INT_MAX;
        total += triangles;
    }
    return total;
}

static Vector3 WaterDebugPoint(
    const TransparentRenderItem *item, float x, float y, float z)
{
    Vector3 point = { x, y, z };
    return item->transformed
        ? Vector3Transform(point, item->transform)
        : Vector3Add(point, item->translation);
}

static void DrawWaterDebugBounds(const TransparentRenderItem *items, int count)
{
    if (!worldWaterDebugEnabled) return;
    if (worldWaterDebugThrough) rlDisableDepthTest();
    Color color = Fade(SKYBLUE, 0.78f);
    for (int index = 0; index < count; index++) {
        if (items[index].dimension != TRANSPARENT_RENDER_SURFACE) continue;
        const TransparentRenderItem *item = &items[index];
        Vector3 corners[8] = {
            WaterDebugPoint(item, 0.0f, 0.0f, 0.0f),
            WaterDebugPoint(item, (float)CHUNK_SIZE, 0.0f, 0.0f),
            WaterDebugPoint(item, (float)CHUNK_SIZE,
                            (float)SURFACE_SECTION_HEIGHT, 0.0f),
            WaterDebugPoint(item, 0.0f, (float)SURFACE_SECTION_HEIGHT, 0.0f),
            WaterDebugPoint(item, 0.0f, 0.0f, (float)CHUNK_SIZE),
            WaterDebugPoint(item, (float)CHUNK_SIZE, 0.0f,
                            (float)CHUNK_SIZE),
            WaterDebugPoint(item, (float)CHUNK_SIZE,
                            (float)SURFACE_SECTION_HEIGHT,
                            (float)CHUNK_SIZE),
            WaterDebugPoint(item, 0.0f, (float)SURFACE_SECTION_HEIGHT,
                            (float)CHUNK_SIZE)
        };
        static const unsigned char edges[12][2] = {
            { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
            { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },
            { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
        };
        for (int edge = 0; edge < 12; edge++) {
            DrawLine3D(corners[edges[edge][0]], corners[edges[edge][1]], color);
        }
    }
    if (worldWaterDebugThrough) rlEnableDepthTest();
}

static void CollectSpaceRenderItems(
    const Camera3D *camera, int cameraCx, int cameraCz, Color tint,
    TransparentRenderItem *transparent, int *transparentCount)
{
    const SpaceChunk *spaceChunks = SpaceChunksView();
    Vector3 translation = { -surfaceView.offset.x, (float)SPACE_LAYER_Y, -surfaceView.offset.z };
    for (int i = 0; i < MAX_SPACE_CHUNKS; i++) {
        const SpaceChunk *chunk = &spaceChunks[i];
        if (!chunk->loaded) continue;
        bool distanceVisible = abs(chunk->cx - cameraCx) <= SPACE_RENDER_DISTANCE_CHUNKS &&
                               abs(chunk->cz - cameraCz) <= SPACE_RENDER_DISTANCE_CHUNKS;
        Vector3 center = ChunkRenderCenter(
            chunk->cx, chunk->cz,
            (float)SPACE_LAYER_Y + (float)SPACE_LAYER_HEIGHT * 0.5f);
        center = Vector3Subtract(center, surfaceView.offset);
        bool frustumVisible = distanceVisible && SphereInFrustum(camera, center, 66.0f);
        PerfRecordWorldCandidate(distanceVisible, frustumVisible);
        if (!distanceVisible || !frustumVisible) continue;
        if (chunk->hasModel) {
            PerfRecordDrawCall(PERF_DRAW_SPACE);
            WorldRendererDrawModel(&chunk->model, translation, tint, false);
        }
        if (chunk->hasWaterModel) {
            TransparentRenderItemAppend(
                transparent, MAX_OTHER_TRANSPARENT_ITEMS, transparentCount,
                &chunk->waterModel, translation, center, camera->position,
                TRANSPARENT_RENDER_SPACE, chunk->cx, chunk->cz, i);
        }
    }
}

static void CollectNetherRenderItems(
    const Camera3D *camera, int cameraCx, int cameraCz, Color tint,
    TransparentRenderItem *transparent, int *transparentCount)
{
    const NetherChunk *netherChunks = NetherChunksView();
    Vector3 translation = { 0.0f, (float)NETHER_LAYER_Y, 0.0f };
    for (int i = 0; i < MAX_NETHER_CHUNKS; i++) {
        const NetherChunk *chunk = &netherChunks[i];
        if (!chunk->loaded) continue;
        bool distanceVisible = abs(chunk->cx - cameraCx) <= NETHER_RENDER_DISTANCE_CHUNKS &&
                               abs(chunk->cz - cameraCz) <= NETHER_RENDER_DISTANCE_CHUNKS;
        Vector3 center = ChunkRenderCenter(
            chunk->cx, chunk->cz, (float)NETHER_LAYER_Y + 16.0f);
        bool frustumVisible = distanceVisible && SphereInFrustum(camera, center, 34.0f);
        PerfRecordWorldCandidate(distanceVisible, frustumVisible);
        if (!distanceVisible || !frustumVisible) continue;
        if (chunk->hasModel) {
            PerfRecordDrawCall(PERF_DRAW_NETHER);
            WorldRendererDrawModel(&chunk->model, translation, tint, false);
        }
        if (chunk->hasWaterModel) {
            TransparentRenderItemAppend(
                transparent, MAX_OTHER_TRANSPARENT_ITEMS, transparentCount,
                &chunk->waterModel, translation, center, camera->position,
                TRANSPARENT_RENDER_NETHER, chunk->cx, chunk->cz, i);
        }
    }
}

void DrawWorld(Color tint, bool drawNetherChunks,
               const WorldLightingState *lighting, const HomeOrbitView *orbit)
{
    // Draw surface geometry and its depth/reflectance passes in the same
    // small chart. Gameplay, entities and other dimensions retain their camera.
    bool shifted = surfaceView.offset.x != 0 || surfaceView.offset.z != 0;
    Matrix originalView = rlGetMatrixModelview();
    if (shifted) {
        rlDrawRenderBatchActive();
        rlSetMatrixModelview(GetCameraMatrix(surfaceView.camera));
    }
    if (lighting) WorldRendererPrepare(lighting, surfaceView.offset);
    TransparentRenderItem transparent[MAX_OTHER_TRANSPARENT_ITEMS];
    int transparentCount = 0;
    bool far = live && !drawNetherChunks;
    WorldRendererBeginSurfaceBatch();
    if (far) DrawSurfaceHorizon(false, tint, &worldFrameRenderCoverage);
    CollectSurfaceRenderItems(&surfaceView.camera, tint);
    if (worldFrameDrawSurfaceChunks && !drawNetherChunks)
        RenderMonuments(&surfaceView,false,tint,&worldFrameRenderCoverage);
    WorldRendererEndSurfaceBatch();
    if (worldFrameDrawSurfaceChunks && !drawNetherChunks) {
        MicroRockDraw(&surfaceView, false, tint, &worldFrameRenderCoverage);
        SubvoxelGalleryDraw(&surfaceView, false, tint, &worldFrameRenderCoverage);
    }

    CollectSpaceRenderItems(&surfaceView.camera, worldFrameCameraCx, worldFrameCameraCz,
                            tint, transparent, &transparentCount);
    if (drawNetherChunks)
        CollectNetherRenderItems(&surfaceView.camera, worldFrameCameraCx, worldFrameCameraCz,
                                 tint, transparent, &transparentCount);

    TransparentRenderItem *water = surfaceTransparentItems;
    int waterCount = surfaceTransparentCount;
    SortTransparentRenderItems(water, waterCount);
    worldWaterDebugSnapshot.visibleSectionCount = waterCount;
    worldWaterDebugSnapshot.drawItemCount = waterCount;
    worldWaterDebugSnapshot.triangleCount = 0;
    worldWaterDebugSnapshot.hasNearest = false;
    float nearestDistanceSquared = INFINITY;
    for (int index = 0; index < waterCount; index++) {
        if (!worldWaterDebugSnapshot.hasNearest ||
            water[index].distanceSquared < nearestDistanceSquared) {
            worldWaterDebugSnapshot.hasNearest = true;
            nearestDistanceSquared = water[index].distanceSquared;
            worldWaterDebugSnapshot.nearestChunkX = water[index].cx;
            worldWaterDebugSnapshot.nearestChunkZ = water[index].cz;
            worldWaterDebugSnapshot.nearestSectionY = water[index].sectionY;
        }
        int triangles = ModelTriangleCount(water[index].model);
        if (triangles == INT_MAX ||
            worldWaterDebugSnapshot.triangleCount > INT_MAX - triangles) {
            worldWaterDebugSnapshot.triangleCount = INT_MAX;
            continue;
        }
        if (worldWaterDebugSnapshot.triangleCount != INT_MAX) {
            worldWaterDebugSnapshot.triangleCount += triangles;
        }
    }
    BeginBlendMode(BLEND_ALPHA);
    if (waterCount > 0 || far) {
        WorldRendererBeginWaterPass();
        WorldRendererBeginSurfaceBatch();
    }
    if (far) DrawSurfaceHorizon(true, tint, &worldFrameRenderCoverage);
    for (int i = 0; i < waterCount; i++) {
        PerfRecordDrawCall(PERF_DRAW_WATER);
        if (water[i].transformed) {
            WorldRendererDrawModelTransformed(
                water[i].model, water[i].transform, tint, true);
        } else {
            WorldRendererDrawModel(water[i].model, water[i].translation,
                                   tint, true);
        }
    }
    if (waterCount > 0 || far) {
        WorldRendererEndSurfaceBatch();
        WorldRendererEndWaterPass();
    }
    EndBlendMode();
    DrawWaterDebugBounds(water, waterCount);

    SortTransparentRenderItems(transparent, transparentCount);
    BeginBlendMode(BLEND_ALPHA);
    for (int i = 0; i < transparentCount; i++) {
        PerfDrawKind kind = transparent[i].dimension == TRANSPARENT_RENDER_SPACE
            ? PERF_DRAW_SPACE : PERF_DRAW_NETHER;
        PerfRecordDrawCall(kind);
        WorldRendererDrawModel(transparent[i].model, transparent[i].translation,
                               tint, true);
    }
    EndBlendMode();
    if (shifted) {
        rlDrawRenderBatchActive();
        rlSetMatrixModelview(originalView);
    }
    if (orbit && orbit->active) {
        DrawHomeOrbit(orbit, tint, &worldFrameRenderCoverage);
        WorldRendererPrepare(lighting, surfaceView.offset);
    }
    ChunksRenderCoverageCommit(&worldFrameRenderCoverage);
}

void DrawWorldShadowMap(bool drawNetherChunks,
                        const WorldLightingState *lighting)
{
    ChunkRenderCoverageStats *stats = &worldFrameRenderCoverage;
    const Camera3D *camera = &surfaceView.camera;
    LandscapeAction action = WorldRendererBeginLandscapeShadow(camera, lighting,
            live && !drawNetherChunks ? WorldCurrentGeneration() : 0,
            SurfaceHorizonFrame(), stats->farPending != 0,
            stats->farBuilt != 0);
    stats->landscapePending = action == LANDSCAPE_DEFER;
    if (action == LANDSCAPE_DRAW) {
        WorldRendererBeginSurfaceBatch();
        DrawSurfaceHorizonShadows(stats);
        RenderMonuments(&surfaceView, true, WHITE, stats);
        WorldRendererEndSurfaceBatch();
        WorldRendererEndShadow();
    }
    if (!WorldRendererBeginShadow(camera, lighting)) return;
    if (worldFrameDrawSurfaceChunks) {
        WorldRendererBeginSurfaceBatch();
        int mapOriginX = surfaceView.originX;
        int mapOriginZ = surfaceView.originZ;
        for (int index = 0; index < (live ? liveCount : MAX_ACTIVE_CHUNKS); index++) {
            int i;
            const Chunk *chunk = FrameColumn(index, camera->position, true, &i);
            if (!chunk) continue;
            if (i >= 0) WindmillDraw(i, &surfaceView, true, WHITE, &worldFrameRenderCoverage);
            if (i >= 0) CoastalRockDraw(i, &surfaceView, true, WHITE, &worldFrameRenderCoverage);
            for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
                 sectionIndex++) {
                worldFrameRenderCoverage.shadowCandidateSections++;
                SurfaceRenderItem scratch;
                const SurfaceRenderItem *item = FrameItem(i, sectionIndex, chunk,
                    camera->position, mapOriginX, mapOriginZ, &scratch);
                if (!item) continue;
                if (!WorldRendererShadowSphereVisible(item->center, item->radius)) {
                    worldFrameRenderCoverage.shadowFrustumCulledSections++;
                    continue;
                }
                worldFrameRenderCoverage.shadowVisibleSections++;
                if (!item->ready)
                    worldFrameRenderCoverage.shadowTargetLodMissingSections++;
                if (DrawSurfaceGeometry(item, chunk->activeLod, WHITE, true))
                    worldFrameRenderCoverage.shadowDrawnSections++;
            }
        }
        if (!drawNetherChunks) RenderMonuments(&surfaceView,true,WHITE,&worldFrameRenderCoverage);
        WorldRendererEndSurfaceBatch();
        if (!drawNetherChunks) {
            MicroRockDraw(&surfaceView, true, WHITE, &worldFrameRenderCoverage);
            SubvoxelGalleryDraw(&surfaceView, true, WHITE, &worldFrameRenderCoverage);
        }
    }
    const NetherChunk *netherChunks = NetherChunksView();
    if (drawNetherChunks) {
        Vector3 translation = { 0.0f, (float)NETHER_LAYER_Y, 0.0f };
        for (int i = 0; i < MAX_NETHER_CHUNKS; i++) {
            const NetherChunk *chunk = &netherChunks[i];
            if (!chunk->loaded || !chunk->hasModel ||
                abs(chunk->cx - worldFrameCameraCx) > worldFrameShadowChunkRadius ||
                abs(chunk->cz - worldFrameCameraCz) > worldFrameShadowChunkRadius) {
                continue;
            }
            WorldRendererDrawShadowModel(&chunk->model, translation);
        }
    }
    WorldRendererEndShadow();
}

Color SolarStyleColor(SolarBodyStyle style)
{
    switch (style) {
    case SOLAR_STYLE_LAVA:   return (Color){ 235, 120, 70, 255 };
    case SOLAR_STYLE_ICE:    return (Color){ 170, 210, 240, 255 };
    case SOLAR_STYLE_DESERT: return (Color){ 226, 196, 132, 255 };
    case SOLAR_STYLE_GAS:    return (Color){ 190, 170, 230, 255 };
    case SOLAR_STYLE_CRATER: return (Color){ 150, 152, 158, 255 };
    case SOLAR_STYLE_TEMPERATE: return (Color){ 74, 152, 104, 255 };
    default:                 return (Color){ 200, 200, 200, 255 };
    }
}

static void FormatCelestialDistance(char *out, size_t outSize,
                                    float gameDistance)
{
    if (!out || outSize == 0) return;
    double kilometers = SpaceUnitsGameDistanceToKilometers(gameDistance);
    double au = kilometers / SPACE_UNITS_ASTRONOMICAL_UNIT_KM;
    if (au >= 0.1) {
        snprintf(out, outSize, "%.3g AU", au);
    } else {
        snprintf(out, outSize, "%.3g km", kilometers);
    }
}

static void DrawCelestialLabel(Vector2 center, float radiusPixels,
                               const char *text, int fontSize, Color color)
{
    if (!text) return;
    int screenWidth = GetScreenWidth();
    int screenHeight = GetScreenHeight();
    int textWidth = UiMeasureText(text, fontSize);
    int clearance = (int)ceilf(fmaxf(radiusPixels, 4.0f)) + 8;
    int textX = (int)center.x + clearance;
    if (textX + textWidth > screenWidth - 8) {
        textX = (int)center.x - clearance - textWidth;
    }
    int textY = (int)center.y - fontSize / 2;
    textX = (int)Clamp((float)textX, 8.0f,
                       fmaxf(8.0f, (float)screenWidth - textWidth - 8.0f));
    textY = (int)Clamp((float)textY, 8.0f,
                       fmaxf(8.0f, (float)screenHeight - 96.0f));
    UiDrawText(text, textX, textY, fontSize, color);
}

static void DrawEdgeIndicator(float px, float py, bool behind, Vector3 origin, Vector3 center,
                              Color color, float spaceFade, const char *label)
{
    int sw = GetScreenWidth();
    int sh = GetScreenHeight();
    float cx = (float)sw * 0.5f;
    float cy = (float)sh * 0.5f;
    float dx = px - cx;
    float dy = py - cy;
    if (behind) {
        dx = -dx;
        dy = -dy;
    }
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) {
        dx = 0.0f;
        dy = -1.0f;
        len = 1.0f;
    }
    dx /= len;
    dy /= len;
    float margin = 30.0f;
    float tx = ((float)sw * 0.5f - margin) / fmaxf(fabsf(dx), 1e-5f);
    float ty = ((float)sh * 0.5f - margin) / fmaxf(fabsf(dy), 1e-5f);
    float t = fminf(tx, ty);
    float ex = cx + dx * t;
    float ey = cy + dy * t;

    DrawTriangle((Vector2){ ex - dy * 5.0f, ey + dx * 5.0f },
                 (Vector2){ ex + dy * 5.0f, ey - dx * 5.0f },
                 (Vector2){ ex + dx * 12.0f, ey + dy * 12.0f },
                 Fade(color, 0.9f * spaceFade));

    if (label) {
        float dist = Vector3Distance(origin, center);
        char distance[32];
        FormatCelestialDistance(distance, sizeof(distance), dist);
        const char *indicator = TextFormat("%s - %s", label, distance);
        int textWidth = UiMeasureText(indicator, 15);
        int textX = dx > 0.0f ? (int)ex - textWidth - 16 : (int)ex + 16;
        int textY = (int)ey - 10;
        textX = (int)Clamp((float)textX, 8.0f,
                           fmaxf(8.0f, (float)sw - textWidth - 8.0f));
        textY = (int)Clamp((float)textY, 8.0f,
                           fmaxf(8.0f, (float)sh - 96.0f));
        UiDrawText(indicator, textX, textY, 15,
                 Fade(WHITE, 0.9f * spaceFade));
    }
}

bool FindSystemForGuide(Vector3 pos, SolarSystemDef *sys, float *dist)
{
    static const float probes[3] = {
        STAR_SYSTEM_SPACING * 2.15f,
        STAR_SYSTEM_SPACING * 5.0f,
        STAR_SYSTEM_SPACING * 10.0f
    };
    for (int i = 0; i < 3; i++) {
        if (FindNearestSystem(pos, probes[i], sys, dist)) return true;
    }
    return false;
}

void DrawSolarOrbitTrajectories(const Camera3D *camera, float spaceFade)
{
    if (!camera || spaceFade <= 0.05f) return;

    SolarSystemDef system = { 0 };
    float systemDistance = 0.0f;
    if (!FindNearestSystem(camera->position, STAR_SYSTEM_SPACING * 1.9f,
                           &system, &systemDistance)) return;

    const int samples = 64;
    double now = SimulationTimePeriodic(SpaceElapsedSimulationTime());
    for (int i = 0; i < system.planetCount; i++) {
        PlanetProfile profile = SolarPlanetProfile(&system, i);
        double period = SolarSystemPlanetOrbitPeriodGameTime(&system, i);
        if (period <= 0.0) continue;

        Color color = ColorLerp(SpectrumColor(system.spectrum),
                                SolarStyleColor(profile.style), 0.45f);
        color.a = (unsigned char)(Clamp(spaceFade, 0.0f, 1.0f) * 88.0f);

        Vector3 previous = SolarSystemPlanetPositionAtTime(&system, i, now);
        for (int sample = 1; sample <= samples; sample++) {
            double sampleTime = now + (double)period * (double)sample / (double)samples;
            Vector3 current = SolarSystemPlanetPositionAtTime(&system, i, sampleTime);
            DrawLine3D(previous, current, color);
            previous = current;
        }
    }
}

void DrawSolarGuide(const Camera3D *camera, float spaceFade)
{
    if (spaceFade <= 0.05f) return;

    SpaceBodyInfo bodies[48];
    int count = SpaceBodiesNear(camera->position, SOLAR_SYSTEM_QUERY_RADIUS,
                                bodies, 48);
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera->target, camera->position));
    int sw = GetScreenWidth();
    int sh = GetScreenHeight();

    for (int i = 0; i < count; i++) {
        if (!bodies[i].isStar && bodies[i].systemAnchorX == 0 &&
            bodies[i].systemAnchorZ == 0 && bodies[i].bodyId == 3u) {
            continue;
        }
        Vector3 toBody = Vector3Subtract(bodies[i].center, camera->position);
        bool behind = Vector3DotProduct(toBody, forward) < 0.0f;
        Vector2 screen = GetWorldToScreen(bodies[i].center, *camera);
        float px = screen.x;
        float py = screen.y;
        bool onScreen = !behind && px > -10.0f && px < (float)sw + 10.0f &&
                        py > -10.0f && py < (float)sh + 10.0f;

        if (bodies[i].isStar) {
            Color color = SpectrumColor(bodies[i].spectrum);
            if (onScreen) {
                float scale = Clamp(1400.0f / bodies[i].dist, 5.0f, 28.0f);
                DrawCircleGradient((Vector2){ (float)(int)px, (float)(int)py },
                                   (int)(scale * 1.7f),
                                   Fade(color, 0.30f * spaceFade), BLANK);
                DrawCircle((int)px, (int)py, (int)scale,
                           Fade((Color){ 255, 244, 200, 255 }, spaceFade));
                DrawLine((int)px - (int)(scale * 2.0f), (int)py, (int)px + (int)(scale * 2.0f), (int)py,
                         Fade(color, 0.30f * spaceFade));
                DrawLine((int)px, (int)py - (int)(scale * 2.0f), (int)px, (int)py + (int)(scale * 2.0f),
                         Fade(color, 0.30f * spaceFade));
                if (bodies[i].dist < 350.0f) {
                    UiDrawText(bodies[i].name, (int)px + (int)scale + 6,
                             (int)py - 8, 15,
                             Fade(WHITE, 0.85f * spaceFade));
                }
            } else {
                DrawEdgeIndicator(px, py, behind, camera->position, bodies[i].center, color, spaceFade,
                                  bodies[i].name);
            }
            continue;
        }

        Color color = SolarStyleColor(bodies[i].style);
        if (onScreen) {
            float radiusPixels = CelestialRadiusPixels(
                camera, bodies[i].center, bodies[i].physicalRadiusGame);
            if (radiusPixels < 0.75f) {
                DrawCircle((int)px, (int)py, 4.0f,
                           Fade(color, spaceFade));
            }
            if (bodies[i].dist < 350.0f) {
                DrawCelestialLabel((Vector2){ px, py }, radiusPixels,
                                   bodies[i].name, 15,
                                   Fade(WHITE, 0.85f * spaceFade));
            }
        }
    }

    Vector3 homeCenter = HomeWorldCenter();
    float homeDist = Vector3Distance(camera->position, homeCenter);
    if ((!HomeWorldSurfaceIsActive() && !PlanetWorldIsActive()) ||
        homeDist > 90.0f) {
        Vector3 toHome = Vector3Subtract(homeCenter, camera->position);
        bool behind = Vector3DotProduct(toHome, forward) < 0.0f;
        Vector2 homeScreen = GetWorldToScreen(homeCenter, *camera);
        bool onScreen = !behind && homeScreen.x > -10.0f && homeScreen.x < (float)sw + 10.0f &&
                        homeScreen.y > -10.0f && homeScreen.y < (float)sh + 10.0f;
        Color homeColor = (Color){ 130, 202, 255, 255 };
        if (onScreen) {
            char distance[32];
            FormatCelestialDistance(distance, sizeof(distance), homeDist);
            float earthRadius = (float)SpaceUnitsKilometersToGameDistance(
                SPACE_UNITS_EARTH_RADIUS_KM);
            float radiusPixels = CelestialRadiusPixels(
                camera, homeCenter, earthRadius);
            if (radiusPixels < 0.75f) {
                DrawCircle((int)homeScreen.x, (int)homeScreen.y, 6.0f,
                           Fade(homeColor, 0.9f * spaceFade));
            }
            DrawCelestialLabel(homeScreen, radiusPixels,
                               TextFormat("Earth - %s", distance), 15,
                               Fade(WHITE, 0.9f * spaceFade));
        } else {
            DrawEdgeIndicator(homeScreen.x, homeScreen.y, behind, camera->position,
                              homeCenter, homeColor, spaceFade, "Earth");
        }
    }

    if (count == 0) {
        SolarSystemDef sys;
        float sysDist = 0.0f;
        if (FindSystemForGuide(camera->position, &sys, &sysDist)) {
            Vector3 toSys = Vector3Subtract(sys.center, camera->position);
            bool behind = Vector3DotProduct(toSys, forward) < 0.0f;
            Vector2 screen = GetWorldToScreen(sys.center, *camera);
            Color color = SpectrumColor(sys.spectrum);
            DrawEdgeIndicator(screen.x, screen.y, behind, camera->position, sys.center, color, spaceFade,
                              sys.name);
        }
    }
}
