#include "world/chunks.h"
#include "app/game_debug_lod.h"

#define chunks (ChunksMutableForTesting())
#include "world/terrain.h"
#include "world/world_state.h"
#include "world/block_edits.h"
#include "world/subvoxel_scene.h"
#include "world/world_environment.h"
#include "world/world_extension.h"
#include "world/world_persistence.h"
#include "world/world_surface_snapshot.h"
#include "world/world_cube.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TerrainMode terrainMode = TERRAIN_VARIED;

static int sectionLoadedNotifications = 0;
static int sectionUnloadPreparations = 0;
static int lastSectionLoaded = 0;
static int lastSectionPrepared = 0;
static pthread_mutex_t generationProbeMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t generationProbeCond = PTHREAD_COND_INITIALIZER;
static bool generationProbeEnabled = false;
static bool generationProbeRelease = false;
static int generationProbeActive = 0;
static int generationProbeMaxActive = 0;
static bool allowColumnGeneration = false;
static int testSurfaceOriginX = 0;
static int testSurfaceOriginZ = 0;

static int FindPendingMeshJobFor(int slotIndex, int sectionY);

static void AssertLodDslNumber(const char *name, double expected)
{
    DebugDslValue value = { 0 };
    assert(GameDebugLodDslResolve(name, &value));
    assert(value.type == DEBUG_DSL_VALUE_NUMBER);
    assert(value.as.number == expected);
}

static bool WaitForGenerationProbe(int target)
{
    struct timespec deadline;
    assert(clock_gettime(CLOCK_REALTIME, &deadline) == 0);
    deadline.tv_sec += 3;
    pthread_mutex_lock(&generationProbeMutex);
    while (generationProbeActive < target) {
        if (pthread_cond_timedwait(&generationProbeCond,
                                   &generationProbeMutex,
                                   &deadline) != 0) break;
    }
    bool reached = generationProbeActive >= target;
    pthread_mutex_unlock(&generationProbeMutex);
    return reached;
}

static void ReleaseGenerationProbe(void)
{
    pthread_mutex_lock(&generationProbeMutex);
    generationProbeRelease = true;
    pthread_cond_broadcast(&generationProbeCond);
    pthread_mutex_unlock(&generationProbeMutex);
}

static void ResetGenerationProbe(void)
{
    pthread_mutex_lock(&generationProbeMutex);
    generationProbeEnabled = true;
    generationProbeRelease = false;
    generationProbeActive = 0;
    generationProbeMaxActive = 0;
    pthread_mutex_unlock(&generationProbeMutex);
}

static void TestAdaptiveWorkerCountPolicy(void)
{
    assert(ChunksTestWorkerCountForCpu(1, 0) == 1);
    assert(ChunksTestWorkerCountForCpu(2, 0) == 1);
    assert(ChunksTestWorkerCountForCpu(4, 0) == 2);
    assert(ChunksTestWorkerCountForCpu(24, 0) ==
           MAX_CHUNK_WORKER_THREADS);
    assert(ChunksTestWorkerCountForCpu(128, 0) ==
           MAX_CHUNK_WORKER_THREADS);
    assert(ChunksTestWorkerCountForCpu(24, 3) == 3);
}

static void TestFailedColumnGenerationReleasesSlot(void)
{
    ChunksTestResetScheduler();
    ChunksTestFailNextColumnAllocation();
    assert(ChunksTestEnsureChunk(79, 0));

    int slotIndex = -1;
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        if (chunks[index].generating && chunks[index].cx == 79 &&
            chunks[index].cz == 0) {
            slotIndex = index;
            break;
        }
    }
    assert(slotIndex >= 0);
    assert(ChunksTestNextGenerationJobIndex() == 0);
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    assert(!chunks[slotIndex].generating);
    assert(!chunks[slotIndex].loaded);
    assert(ChunksGetStreamingStats().generationCanceled == 1);

    assert(ChunksTestEnsureChunk(79, 0));
    assert(chunks[slotIndex].generating);
    ChunksTestResetScheduler();
}

static void TestShutdownWithoutWorkersCancelsQueuedJobs(void)
{
    ChunksTestResetScheduler();
    ChunksTestSeedGenerationJob(0, 12, 34, 0, false);
    ChunksTestReleaseScheduler();
    ChunksShutdownGenThread();
    assert(!ChunksTestFindPendingGenerationJob(12, 34));
    assert(ChunksStartedWorkerCount() == 0);
    ChunksTestResetScheduler();
}

static void TestWorkerPoolRunsJobsConcurrently(void)
{
    ChunksTestReleaseScheduler();
    assert(ChunksConfigureWorkerCount(4));
    assert(ChunksStartGenThread());
    assert(ChunksConfiguredWorkerCount() == 4);
    assert(ChunksStartedWorkerCount() == 4);

    for (int index = 0; index < 4; index++) {
        ChunksTestConfigureChunk(index, 40 + index, 0, true, false);
        chunks[index].generation = (uint32_t)(100 + index);
    }
    ResetGenerationProbe();
    for (int index = 0; index < 4; index++) {
        assert(RequestChunkTerrainSection(40 + index, 0, 0));
    }
    assert(WaitForGenerationProbe(4));
    assert(ChunksActiveWorkerCount() == 4);
    assert(generationProbeMaxActive == 4);
    ReleaseGenerationProbe();
    DrainChunkGen();
    for (int index = 0; index < 4; index++) {
        assert(ChunkGetSectionConst(&chunks[index], 0) != NULL);
    }

    ResetGenerationProbe();
    allowColumnGeneration = true;
    assert(ChunksTestEnsureChunk(80, 0));
    assert(WaitForGenerationProbe(1));
    Chunk *destination = NULL;
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        if (chunks[index].generating && chunks[index].cx == 80 &&
            chunks[index].cz == 0) {
            destination = &chunks[index];
            break;
        }
    }
    assert(destination != NULL);
    assert(destination->sectionCount == 0);
    ReleaseGenerationProbe();
    DrainChunkGen();
    destination = FindChunk(80, 0);
    assert(destination != NULL && destination->loaded);
    assert(ChunkGetSectionConst(destination, 0) != NULL);

    generationProbeEnabled = false;
    allowColumnGeneration = false;
    for (int index = 0; index < 4; index++) {
        ChunksTestConfigureChunk(index, 44 + index, 0, true, false);
        chunks[index].generation = (uint32_t)(200 + index);
        assert(RequestChunkTerrainSection(44 + index, 0, 0));
    }
    ChunksTestSeedMeshJob(0, 0, 44, 0, 0, false);
    assert(ChunksRestartGenThreads(2));
    assert(ChunksConfiguredWorkerCount() == 2);
    assert(ChunksStartedWorkerCount() == 2);
    for (int index = 0; index < 4; index++) {
        assert(ChunkGetSectionConst(&chunks[index], 0) != NULL);
    }
    assert(ChunksTestMeshJobSlot(0) == -1);
    ChunksShutdownGenThread();
    assert(ChunksStartedWorkerCount() == 0);
    assert(ChunksActiveWorkerCount() == 0);
    ChunksTestResetScheduler();
}

static void TestOnChunkSectionLoaded(Chunk *chunk, int sectionY)
{
    assert(chunk != NULL);
    sectionLoadedNotifications++;
    lastSectionLoaded = sectionY;
}

static bool TestPrepareChunkSectionUnload(Chunk *chunk, int sectionY)
{
    assert(chunk != NULL);
    sectionUnloadPreparations++;
    lastSectionPrepared = sectionY;
    return true;
}

uint32_t WorldCurrentSurfaceId(void)
{
    return 1u;
}

int WorldSurfaceMapOriginX(void)
{
    return testSurfaceOriginX;
}

int WorldSurfaceMapOriginZ(void)
{
    return testSurfaceOriginZ;
}

WorldDimension WorldCurrentDimension(void)
{
    return WorldCurrentSurfaceContext().kind == WORLD_SURFACE_HOME
        ? WORLD_DIMENSION_HOME : WORLD_DIMENSION_PLANET;
}

WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return WorldCurrentSurfaceSnapshot()->context;
}

bool WorldIsSurfaceActive(void)
{
    return true;
}

bool WorldIsProceduralOceanWaterAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return false;
}

void WorldSetNetherActive(bool active)
{
    (void)active;
}

bool ShipBlockIsParkedCore(BlockType type)
{
    (void)type;
    return false;
}

void ShipForgetParkedAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
}

void ShipTrackParkedAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
}

BlockType TerrainBaseBlockAt(int x, int y, int z, TerrainMode mode)
{
    (void)x;
    (void)z;
    (void)mode;
    return y >= 0 && y <= 8 ? BLOCK_STONE : BLOCK_AIR;
}

bool GenerateChunkTerrainSectionBase(
    Chunk *chunk, int cx, int cz, int sectionY, TerrainMode mode)
{
    if (!chunk || ChunkGetSectionConst(chunk, sectionY)) return false;
    if (generationProbeEnabled) {
        pthread_mutex_lock(&generationProbeMutex);
        generationProbeActive++;
        if (generationProbeActive > generationProbeMaxActive) {
            generationProbeMaxActive = generationProbeActive;
        }
        pthread_cond_broadcast(&generationProbeCond);
        while (!generationProbeRelease) {
            pthread_cond_wait(&generationProbeCond, &generationProbeMutex);
        }
        generationProbeActive--;
        pthread_mutex_unlock(&generationProbeMutex);
    }
    int firstY = sectionY * SURFACE_SECTION_HEIGHT;
    int lastY = firstY + SURFACE_SECTION_HEIGHT;
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int y = firstY; y < lastY; y++) {
            for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                BlockType type = TerrainBaseBlockAt(
                    cx * CHUNK_SIZE + lx, y, cz * CHUNK_SIZE + lz, mode);
                if (type != BLOCK_AIR &&
                    !ChunkSetLocalBlock(chunk, lx, y, lz, type)) {
                    return false;
                }
            }
        }
    }
    return ChunkMarkTerrainSectionResolved(chunk, sectionY);
}

void GenerateChunkTerrain(Chunk *chunk, int cx, int cz, TerrainMode mode)
{
    if (allowColumnGeneration) {
        assert(GenerateChunkTerrainSectionBase(chunk, cx, cz, 0, mode));
        return;
    }
    assert(!"generation queue overflow fell back to synchronous terrain");
}

void ApplyEditsToChunk(Chunk *chunk)
{
    (void)chunk;
}

void ApplyEditsToChunkSection(Chunk *chunk, int sectionY)
{
    for (int index = 0; index < WorldGetEditCount(); index++) {
        BlockEdit edit;
        if (!WorldGetEditForCurrentDimension(index, &edit) ||
            SurfaceSectionYFromBlockY(edit.y) != sectionY) {
            continue;
        }
        int cx = 0;
        int cz = 0;
        int lx = 0;
        int lz = 0;
        WorldToChunkLocal(edit.x, edit.z, &cx, &cz, &lx, &lz);
        if (cx == chunk->cx && cz == chunk->cz) {
            assert(ChunkSetLocalBlock(chunk, lx, edit.y, lz, edit.type));
        }
    }
}

WorldBlockRegion WorldBlockRegionAt(int y)
{
    (void)y;
    return WORLD_BLOCK_REGION_SURFACE;
}

bool WorldCanAccessBlockY(int y)
{
    (void)y;
    return true;
}

BlockType SpaceBlockAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return BLOCK_AIR;
}

BlockType NetherBlockAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return BLOCK_AIR;
}

bool SpaceSetBlock(int x, int y, int z, BlockType type)
{
    (void)x;
    (void)y;
    (void)z;
    (void)type;
    return true;
}

bool NetherSetBlock(int x, int y, int z, BlockType type)
{
    (void)x;
    (void)y;
    (void)z;
    (void)type;
    return true;
}

static void AssertFreshStats(void)
{
    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.generationSubmitted == 0);
    assert(stats.meshSubmitted == 0);
    assert(stats.meshSnapshotBytes == 0);
    assert(stats.syncRebuilds == 0);
}

static void TestChunkDiagnosticsCaptureIsOwnedAndReadOnly(void)
{
    ChunksTestResetScheduler();
    ChunkDiagnostics empty = { 0 };
    ChunksCaptureDiagnostics(&empty);
    assert(empty.status == CHUNK_DIAGNOSTICS_VALID);
    assert(empty.captureSequence == 1u);
    assert(empty.pendingGenerationJobs == 0);
    assert(strcmp(empty.blockedReason, "none") == 0);
    assert(empty.blockedReasonSequence == 0u);
    assert(empty.lodConsistency == CHUNK_DIAGNOSTICS_LOD_NOT_CAPTURED);

    ChunksTestSeedGenerationJob(0, 12, 34, 0, false);
    ChunkDiagnostics pending = { 0 };
    ChunksCaptureDiagnostics(&pending);
    assert(pending.captureSequence == 2u);
    assert(pending.pendingGenerationJobs == 1);
    assert(strcmp(pending.blockedReason, "generation_pending") == 0);
    assert(pending.blockedReasonSequence > 0u);
    assert(pending.lodConsistency == CHUNK_DIAGNOSTICS_LOD_NOT_CAPTURED);

    ChunkDiagnostics detailed = { 0 };
    ChunksCaptureDetailedDiagnostics(&detailed);
    assert(detailed.lodConsistency == CHUNK_DIAGNOSTICS_LOD_CONSISTENT);
    assert(detailed.blockedReasonSequence == pending.blockedReasonSequence);

    DiagnosticsCaptureIdentity identity = {
        .captureId = 77u,
        .frameId = 12u,
        .simulationTick = 34u,
        .worldGeneration = 5u
    };
    ChunkDiagnostics tagged = { 0 };
    ChunksCaptureDiagnosticsAt(&tagged, &identity);
    assert(tagged.identity.captureId == 77u);
    assert(tagged.identity.frameId == 12u);
    assert(tagged.identity.simulationTick == 34u);
    assert(tagged.identity.worldGeneration == 5u);

    ChunksTestResetScheduler();
    assert(pending.pendingGenerationJobs == 1);
    assert(strcmp(pending.blockedReason, "generation_pending") == 0);
    assert(pending.blockedReasonSequence > 0u);
}

static Camera3D TestPerspectiveCamera(float fovY)
{
    return (Camera3D){
        .position = { 0.0f, 0.0f, 0.0f },
        .target = { 0.0f, 0.0f, 1.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .fovy = fovY,
        .projection = CAMERA_PERSPECTIVE
    };
}

static void TestFrustumSphereEdgesRemainVisible(void)
{
    Camera3D camera = TestPerspectiveCamera(90.0f);
    const float aspect = 16.0f / 9.0f;
    const float radius = sqrtf(8.0f * 8.0f * 3.0f);
    const float depth = 32.0f;
    const float verticalTan = tanf(camera.fovy * DEG2RAD * 0.5f);
    const float horizontalTan = verticalTan * aspect;
    const float horizontalLimit = depth * horizontalTan +
        radius * sqrtf(1.0f + horizontalTan * horizontalTan);
    const float verticalLimit = depth * verticalTan +
        radius * sqrtf(1.0f + verticalTan * verticalTan);

    assert(ChunksTestSphereInFrustum(
        &camera, (Vector3){ horizontalLimit - 0.05f, 0.0f, depth },
        radius, aspect));
    assert(!ChunksTestSphereInFrustum(
        &camera, (Vector3){ horizontalLimit + 0.05f, 0.0f, depth },
        radius, aspect));
    assert(ChunksTestSphereInFrustum(
        &camera, (Vector3){ 0.0f, verticalLimit - 0.05f, depth },
        radius, aspect));
    assert(!ChunksTestSphereInFrustum(
        &camera, (Vector3){ 0.0f, verticalLimit + 0.05f, depth },
        radius, aspect));
}

static void TestFrustumNearPlaneAndRenderAspect(void)
{
    Camera3D camera = TestPerspectiveCamera(90.0f);
    assert(!ChunksTestSphereInFrustum(
        &camera, (Vector3){ 0.0f, 0.0f, -2.0f }, 1.0f, 1.0f));
    assert(ChunksTestSphereInFrustum(
        &camera, (Vector3){ 0.0f, 0.0f, -0.5f }, 1.0f, 1.0f));

    const float logicalAspect = 1280.0f / 720.0f;
    const float renderAspect = 1692.0f / 926.0f;
    Vector3 edgeCenter = { 182.0f, 0.0f, 100.0f };
    assert(!ChunksTestSphereInFrustum(
        &camera, edgeCenter, 1.0f, logicalAspect));
    assert(ChunksTestSphereInFrustum(
        &camera, edgeCenter, 1.0f, renderAspect));
}

static void TestChunkFrustumUsesSparseSectionHeights(void)
{
    Camera3D camera = TestPerspectiveCamera(90.0f);
    camera.position = (Vector3){ 8.0f, -472.0f, 0.0f };
    camera.target = (Vector3){ 8.0f, -472.0f, 1.0f };
    Chunk chunk = { .cx = 0, .cz = 2 };
    ChunkSection *deep = ChunkGetSection(&chunk, -30, true);
    assert(deep != NULL);
    assert(ChunkSectionIntersectsCameraView(&chunk, deep, &camera));
    assert(ChunkIntersectsCameraView(&chunk, &camera));
    assert(!ChunkIntersectsCameraView(NULL, &camera));
    assert(!ChunkIntersectsCameraView(&chunk, NULL));
    ChunkClearBlockStorage(&chunk);
}

static void TestChunkLodSelectionUsesRingsAndHysteresis(void)
{
    assert(ChunkLodSelect(CHUNK_LOD_EXACT, false, 0, true) ==
           CHUNK_LOD_EXACT);
    assert(ChunkLodSelect(CHUNK_LOD_EXACT, false, 5, true) ==
           CHUNK_LOD_HALF);
    assert(ChunkLodSelect(CHUNK_LOD_EXACT, false, 9, true) ==
           CHUNK_LOD_QUARTER);

    assert(ChunkLodSelect(CHUNK_LOD_EXACT, true, 5, true) ==
           CHUNK_LOD_EXACT);
    assert(ChunkLodSelect(CHUNK_LOD_EXACT, true, 6, true) ==
           CHUNK_LOD_HALF);
    assert(ChunkLodSelect(CHUNK_LOD_HALF, true, 4, true) ==
           CHUNK_LOD_HALF);
    assert(ChunkLodSelect(CHUNK_LOD_HALF, true, 3, true) ==
           CHUNK_LOD_EXACT);
    assert(ChunkLodSelect(CHUNK_LOD_HALF, true, 9, true) ==
           CHUNK_LOD_HALF);
    assert(ChunkLodSelect(CHUNK_LOD_HALF, true, 10, true) ==
           CHUNK_LOD_QUARTER);
    assert(ChunkLodSelect(CHUNK_LOD_QUARTER, true, 8, true) ==
           CHUNK_LOD_QUARTER);
    assert(ChunkLodSelect(CHUNK_LOD_QUARTER, true, 7, true) ==
           CHUNK_LOD_HALF);
    assert(ChunkLodSelect(CHUNK_LOD_QUARTER, true, 12, false) ==
           CHUNK_LOD_EXACT);
}

static void TestChunkLodTargetsAndStatsTrackLoadedChunks(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    ChunksTestConfigureChunk(1, 5, 0, true, false);
    ChunksTestConfigureChunk(2, 9, 0, true, false);
    ChunksTestConfigureChunk(3, 12, 0, false, false);

    ChunksTestUpdateLodTargets((Vector3){ 0.5f, 80.0f, 0.5f }, true);
    ChunkLodStats stats = ChunksGetLodStats();
    assert(stats.coarseAllowed);
    assert(stats.targetChunks[CHUNK_LOD_EXACT] == 1u);
    assert(stats.targetChunks[CHUNK_LOD_HALF] == 1u);
    assert(stats.targetChunks[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.activeChunks[CHUNK_LOD_EXACT] == 3u);
    assert(stats.readySections[CHUNK_LOD_EXACT] == 0u);
    assert(stats.readySections[CHUNK_LOD_HALF] == 0u);
    assert(stats.readySections[CHUNK_LOD_QUARTER] == 0u);
    assert(stats.targetMissingSections == 0u);
    assert(stats.pendingJobs[CHUNK_LOD_EXACT] == 0u);
    assert(stats.pendingJobs[CHUNK_LOD_HALF] == 0u);
    assert(stats.pendingJobs[CHUNK_LOD_QUARTER] == 0u);
    assert(stats.targetChanges == 0u);

    DebugDslValue value = { 0 };
    assert(GameDebugLodDslResolve("stream.lod_coarse_allowed", &value));
    assert(value.type == DEBUG_DSL_VALUE_BOOL);
    assert(value.as.boolean);
    AssertLodDslNumber("stream.lod_target_changes", 0.0);
    AssertLodDslNumber("stream.lod_target_exact", 1.0);
    AssertLodDslNumber("stream.lod_target_half", 1.0);
    AssertLodDslNumber("stream.lod_target_quarter", 1.0);
    AssertLodDslNumber("stream.lod_active_exact", 3.0);
    AssertLodDslNumber("stream.lod_active_half", 0.0);
    AssertLodDslNumber("stream.lod_active_quarter", 0.0);
    AssertLodDslNumber("stream.lod_ready_exact_sections", 0.0);
    AssertLodDslNumber("stream.lod_ready_half_sections", 0.0);
    AssertLodDslNumber("stream.lod_ready_quarter_sections", 0.0);
    AssertLodDslNumber("stream.lod_target_missing_sections", 0.0);
    AssertLodDslNumber("stream.lod_proxy_flora_half", 0.0);
    AssertLodDslNumber("stream.lod_proxy_flora_quarter", 0.0);
    AssertLodDslNumber("stream.lod_jobs_exact", 0.0);
    AssertLodDslNumber("stream.lod_jobs_half", 0.0);
    AssertLodDslNumber("stream.lod_jobs_quarter", 0.0);
    assert(!GameDebugLodDslResolve("stream.surface_ready", &value));

    ChunksTestUpdateLodTargets((Vector3){ 16.5f, 80.0f, 0.5f }, true);
    stats = ChunksGetLodStats();
    assert(stats.targetChunks[CHUNK_LOD_EXACT] == 1u);
    assert(stats.targetChunks[CHUNK_LOD_HALF] == 1u);
    assert(stats.targetChunks[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.targetChanges == 0u);

    ChunksTestUpdateLodTargets((Vector3){ 0.5f, -80.0f, 0.5f }, false);
    stats = ChunksGetLodStats();
    assert(!stats.coarseAllowed);
    assert(stats.targetChunks[CHUNK_LOD_EXACT] == 3u);
    assert(stats.targetChanges == 2u);
}

static void TestChunkLodSwitchKeepsPreviousLevelUntilCacheIsReady(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 9, 0, true, true);
    ChunkSection *section = ChunkGetSection(&chunks[0], 0, false);
    assert(section != NULL);
    section->lodModelReady = true;
    section->lodModelStamp = section->dirtyStamp;
    section->lodModelLevel = CHUNK_LOD_QUARTER;
    section->hasLodFloraModel = true;
    section->lodFloraModelReady = true;
    section->lodFloraModelStamp = section->dirtyStamp;
    section->lodFloraModelLevel = CHUNK_LOD_QUARTER;

    ChunksTestUpdateLodTargets((Vector3){ 0.5f, 0.0f, 0.5f }, true);
    ChunkLodStats stats = ChunksGetLodStats();
    assert(stats.targetChunks[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.activeChunks[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.readySections[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.proxyFloraSections[CHUNK_LOD_QUARTER] == 1u);
    assert(stats.targetMissingSections == 0u);
    AssertLodDslNumber("stream.lod_proxy_flora_quarter", 1.0);
    assert(!section->dirty);

    ChunksTestUpdateLodTargets((Vector3){ 144.5f, 0.0f, 0.5f }, true);
    stats = ChunksGetLodStats();
    assert(stats.targetChunks[CHUNK_LOD_EXACT] == 1u);
    assert(stats.activeChunks[CHUNK_LOD_QUARTER] == 1u);
    assert(section->dirty);
    assert(stats.targetMissingSections == 1u);
    AssertLodDslNumber("stream.lod_target_missing_sections", 1.0);

    section->exactModelReady = true;
    section->exactModelStamp = section->dirtyStamp;
    ChunksTestUpdateLodTargets((Vector3){ 144.5f, 0.0f, 0.5f }, true);
    stats = ChunksGetLodStats();
    assert(stats.activeChunks[CHUNK_LOD_EXACT] == 1u);
    assert(stats.readySections[CHUNK_LOD_EXACT] == 1u);
    assert(stats.readySections[CHUNK_LOD_QUARTER] == 1u);
    assert(!section->dirty);
}

static void TestRenderCoverageSnapshotKeepsCommittedCounters(void)
{
    ChunksTestResetScheduler();
    ChunkRenderCoverageStats frame = { 0 };
    ChunksRenderCoverageBeginFrame(&frame, 41u, 800u, 625u, true);
    assert(frame.frameSequence == 1u);
    assert(frame.observationSequence == 41u);
    assert(frame.requested == 800u && frame.admitted == 625u && frame.saturated);
    frame.mainAdmissionCulledColumns = 2u;
    frame.mainDistanceCulledColumns = 3u;
    frame.mainCandidateSections = 11u;
    frame.mainFrustumCulledSections = 5u;
    frame.mainVisibleSections = 6u;
    frame.mainTargetLodMissingSections = 1u;
    frame.mainDrawnSections = 5u;
    frame.mainSolidDraws = 4u;
    frame.mainWaterDraws = 1u;
    frame.mainFloraDraws = 2u;
    frame.mainSolidTriangles = 400u;
    frame.mainWaterTriangles = 20u;
    frame.mainFloraTriangles = 10u;
    frame.shadowAdmissionCulledColumns = 7u;
    frame.shadowDistanceCulledColumns = 4u;
    frame.shadowCandidateSections = 9u;
    frame.shadowFrustumCulledSections = 3u;
    frame.shadowVisibleSections = 6u;
    frame.shadowTargetLodMissingSections = 2u;
    frame.shadowDrawnSections = 4u;
    frame.shadowSolidDraws = 4u;
    frame.shadowFloraDraws = 1u;
    frame.shadowSolidTriangles = 300u;
    frame.shadowFloraTriangles = 8u;
    ChunksRenderCoverageCommit(&frame);
    ChunkRenderCoverageStats committed = ChunksGetRenderCoverageStats();
    assert(committed.frameSequence == 1u &&
           committed.observationSequence == 41u);
    assert(committed.mainAdmissionCulledColumns == 2u &&
           committed.mainDistanceCulledColumns == 3u &&
           committed.mainCandidateSections == 11u &&
           committed.mainFrustumCulledSections == 5u &&
           committed.mainVisibleSections == 6u &&
           committed.mainTargetLodMissingSections == 1u &&
           committed.mainDrawnSections == 5u &&
           committed.mainSolidDraws == 4u &&
           committed.mainWaterDraws == 1u &&
           committed.mainFloraDraws == 2u &&
           committed.mainSolidTriangles == 400u &&
           committed.mainWaterTriangles == 20u &&
           committed.mainFloraTriangles == 10u);
    assert(committed.shadowAdmissionCulledColumns == 7u &&
           committed.shadowDistanceCulledColumns == 4u &&
           committed.shadowCandidateSections == 9u &&
           committed.shadowFrustumCulledSections == 3u &&
           committed.shadowVisibleSections == 6u &&
           committed.shadowTargetLodMissingSections == 2u &&
           committed.shadowDrawnSections == 4u &&
           committed.shadowSolidDraws == 4u &&
           committed.shadowWaterDraws == 0u &&
           committed.shadowFloraDraws == 1u &&
           committed.shadowWaterTriangles == 0u &&
           committed.shadowSolidTriangles == 300u &&
           committed.shadowFloraTriangles == 8u);
}

static void TestChunkLodRenderModelUsesActiveLevelAndFallbacks(void)
{
    Chunk chunk = { .loaded = true, .activeLod = CHUNK_LOD_EXACT };
    ChunkSection section = { 0 };
    assert(ChunksSectionSolidModel(&chunk, &section) == NULL);
    assert(ChunksSectionWaterModel(&chunk, &section) == NULL);

    section.hasLodModel = true;
    section.lodModelLevel = CHUNK_LOD_QUARTER;
    assert(ChunksSectionSolidModel(&chunk, &section) == &section.lodModel);

    section.hasModel = true;
    assert(ChunksSectionSolidModel(&chunk, &section) == &section.model);

    section.hasLodWaterModel = true;
    section.lodWaterModel = (Model){ 0 };
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.lodWaterModel);
    section.exactModelReady = true;
    assert(ChunksSectionWaterModel(&chunk, &section) == NULL);
    section.exactModelReady = false;
    section.hasWaterModel = true;
    section.waterModel = (Model){ 0 };
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.waterModel);

    chunk.activeLod = CHUNK_LOD_QUARTER;
    assert(ChunksSectionSolidModel(&chunk, &section) == &section.lodModel);
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.lodWaterModel);

    section.hasLodWaterModel = false;
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.waterModel);
    section.hasWaterModel = false;
    section.hasLodWaterModel = true;
    section.lodModelLevel = CHUNK_LOD_HALF;
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.lodWaterModel);

    chunk.activeLod = CHUNK_LOD_EXACT;
    section.hasWaterModel = true;
    assert(ChunksSectionWaterModel(&chunk, &section) ==
           &section.waterModel);

    chunk.activeLod = CHUNK_LOD_QUARTER;
    section.lodModelLevel = CHUNK_LOD_QUARTER;
    section.lodModelReady = true;
    section.lodModelStamp = section.dirtyStamp;
    section.hasLodModel = false;
    assert(ChunksSectionSolidModel(&chunk, &section) == NULL);
}

static void TestMeshJobsIncludeLodIdentityAndPrioritizeExactUpgrades(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 9, 0, true, true);

    ChunksTestUpdateLodTargets((Vector3){ 0.5f, 0.0f, 0.5f }, true);
    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 0.0f, 0.5f });
    assert(ChunksTestMeshJobSlot(0) == 0);
    assert(ChunksTestMeshJobLod(0) == CHUNK_LOD_QUARTER);
    assert(!ChunksTestMeshJobPriority(0));

    chunks[0].activeLod = CHUNK_LOD_QUARTER;
    ChunksTestUpdateLodTargets((Vector3){ 144.5f, 0.0f, 0.5f }, true);
    RebuildDirtyChunkMeshes((Vector3){ 144.5f, 0.0f, 0.5f });
    assert(GetPendingMeshJobCount() == 2);
    assert(ChunksTestMeshJobSlot(1) == 0);
    assert(ChunksTestMeshJobLod(1) == CHUNK_LOD_EXACT);
    assert(ChunksTestMeshJobPriority(1));
    assert(ChunksTestNextMeshJobIndex() == 1);
    ChunkLodStats stats = ChunksGetLodStats();
    assert(stats.pendingJobs[CHUNK_LOD_EXACT] == 1u);
    assert(stats.pendingJobs[CHUNK_LOD_HALF] == 0u);
    assert(stats.pendingJobs[CHUNK_LOD_QUARTER] == 1u);
    AssertLodDslNumber("stream.lod_jobs_exact", 1.0);
    AssertLodDslNumber("stream.lod_jobs_half", 0.0);
    AssertLodDslNumber("stream.lod_jobs_quarter", 1.0);

    ChunksTestCompleteMeshJob(0);
    ProcessFinishedMeshJobs(0.0);
    assert(ChunksTestMeshJobSlot(0) == -1);
    assert(ChunksTestChunkDirty(0));
    assert(ChunksGetStreamingStats().meshCanceled >= 1u);
}

static void ConfigureLodAccessoryPayload(int slotIndex, int cx)
{
    ChunksTestConfigureChunk(slotIndex, cx, 0, true, true);
    ChunkSection *section = ChunkGetSection(&chunks[slotIndex], 0, false);
    assert(section != NULL);
    section->blocks[1][0][1] = BLOCK_STONE;
    section->blocks[1][1][1] = BLOCK_TALL_GRASS;
    section->blocks[2][0][2] = BLOCK_STONE;
    section->blocks[2][1][2] = BLOCK_WATER;
}

static void TestMeshJobPayloadUsesLodAccessoryPolicy(void)
{
    ChunksTestResetScheduler();
    ConfigureLodAccessoryPayload(0, 0);
    ChunksTestUpdateLodTargets((Vector3){ 0.5f, 0.0f, 0.5f }, true);
    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 0.0f, 0.5f });
    assert(ChunksTestMeshJobLod(0) == CHUNK_LOD_EXACT);
    ChunkTestMeshPayloadInfo exact = { 0 };
    assert(ChunksTestBuildMeshJobPayload(0, &exact));
    assert(exact.waterVertices > 0);
    assert(exact.floraVertices > 0);
    assert(exact.floraInstances > 0);

    ChunksTestResetScheduler();
    ConfigureLodAccessoryPayload(0, 9);
    ChunksTestUpdateLodTargets((Vector3){ 0.5f, 0.0f, 0.5f }, true);
    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 0.0f, 0.5f });
    assert(ChunksTestMeshJobLod(0) == CHUNK_LOD_QUARTER);
    ChunkTestMeshPayloadInfo coarse = { 0 };
    assert(ChunksTestBuildMeshJobPayload(0, &coarse));
    assert(coarse.waterVertices > 0);
    assert(coarse.waterVertices < exact.waterVertices);
    assert(coarse.floraVertices == 0);
    assert(coarse.floraInstances == 0);
    ChunksTestResetScheduler();
}

static void TestSingleChunkUsesSingleJobAndNearestFirst(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 4, 4, true, true);
    ChunksTestConfigureChunk(1, 0, 0, true, true);
    ChunksTestConfigureChunk(2, 2, 0, true, true);

    ChunkStreamingStats stats = { 0 };
    for (int frame = 0; frame < 4 && stats.meshSubmitted < 3; frame++) {
        RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
        stats = ChunksGetStreamingStats();
    }
    const size_t boundaryBytes =
        (size_t)(CHUNK_SIZE + 2) * (SURFACE_SECTION_HEIGHT + 2) *
        (CHUNK_SIZE + 2) *
        (sizeof(unsigned short) + 2 * sizeof(unsigned char));
    assert(stats.meshSubmitted == 3);
    assert(stats.meshSnapshotBytes ==
           3u * (sizeof(unsigned short[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE]) +
                 sizeof(unsigned char[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE]) +
                 boundaryBytes));
    assert(stats.syncRebuilds == 0);
    assert(ChunksTestMeshJobSlot(0) == 1);
    assert(ChunksTestMeshJobSlot(1) == 2);
    assert(ChunksTestMeshJobSlot(2) == 0);
}

static void TestMeshBatchRespectsFreeSlots(void)
{
    ChunksTestResetScheduler();
    for (int i = 0; i < MAX_CHUNK_MESH_JOBS - 2; i++) {
        ChunksTestSeedMeshJob(i, i + 3, i + 3, 0, 0, false);
    }
    for (int i = 0; i < 3; i++) ChunksTestConfigureChunk(i, 2-i, 0, true, true);
    RebuildDirtyChunkMeshes((Vector3){0});
    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.meshSubmitted == 2 && stats.meshQueueFullEvents == 0);
    assert(ChunksTestMeshJobSlot(MAX_CHUNK_MESH_JOBS - 2) == 2);
    assert(ChunksTestMeshJobSlot(MAX_CHUNK_MESH_JOBS - 1) == 1);
    assert(ChunksTestChunkDirty(0));
    ChunksTestResetScheduler();
}

static void TestFullQueueLeavesDirtyChunkForLater(void)
{
    ChunksTestResetScheduler();
    for (int i = 0; i < 64; i++) {
        ChunksTestSeedMeshJob(
            i, i % MAX_ACTIVE_CHUNKS, i, 0, 0, false);
    }
    ChunksTestConfigureChunk(0, 0, 0, true, true);

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });

    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.meshSubmitted == 0);
    assert(stats.syncRebuilds == 0);
    /* Finding no free slot is an observation, not a refusal: nothing was turned
     * down, the chunk simply stays dirty for the next frame. Counting it made
     * the event counter grow with the frame rate. */
    assert(stats.meshQueueFullEvents == 0);
    assert(ChunksTestChunkDirty(0));
    ChunkDiagnostics diagnostics = { 0 };
    ChunksCaptureDiagnostics(&diagnostics);
    assert(strcmp(diagnostics.blockedReason, "mesh_queue_full") == 0);
}

static void TestReusedLowSlotsDoNotStarveOlderJobs(void)
{
    ChunksTestResetScheduler();
    ChunksTestSeedGenerationJob(63, 10, 20, 5, false);
    ChunksTestSeedGenerationJob(0, 11, 20, 5, false);
    assert(ChunksTestNextGenerationJobIndex() == 63);

    ChunksTestSeedMeshJob(63, 1, 10, 20, 5, false);
    ChunksTestSeedMeshJob(0, 2, 11, 20, 5, false);
    assert(ChunksTestNextMeshJobIndex() == 63);

    ChunksTestResetScheduler();
    ChunksTestSeedMeshJob(63, 1, 10, 20, 5, true);
    ChunksTestSeedMeshJob(0, 2, 11, 20, 5, true);
    ProcessFinishedMeshJobs(0.0);
    assert(ChunksTestMeshJobSlot(63) == -1);
    assert(ChunksTestMeshJobSlot(0) == 2);
}

static void TestPriorityMeshJobsBypassBackgroundWork(void)
{
    ChunksTestResetScheduler();
    ChunksTestSeedMeshJob(63, 1, 10, 20, 5, false);
    ChunksTestSeedMeshJob(0, 2, 11, 20, 5, false);
    ChunksTestSetMeshJobPriority(0, true);
    assert(ChunksTestNextMeshJobIndex() == 0);

    ChunksTestResetScheduler();
    ChunksTestSeedMeshJob(63, 1, 10, 20, 5, true);
    ChunksTestSeedMeshJob(0, 2, 11, 20, 5, true);
    ChunksTestSetMeshJobPriority(0, true);
    ProcessFinishedMeshJobs(0.0);
    assert(ChunksTestMeshJobSlot(0) == -1);
    assert(ChunksTestMeshJobSlot(63) == 1);
}

static void TestSimulationKeepsDirtySectionsOffMeshQueues(void)
{
    assert(!ChunksSimulationOnly());
    ChunksSetSimulationOnly(true);
    for (int workers = 0; workers <= 1; workers++) {
        ChunksTestResetScheduler();
        if (!workers) ChunksTestReleaseScheduler();
        ChunksTestConfigureChunk(0, 0, 0, true, true);
        for (int frame = 0; frame < MAX_CHUNK_MESH_JOBS + 1; frame++) {
            MarkChunkDirtyAtBlock(0, 0, 0);
            assert(!RebuildDirtyChunkMeshAt(0, 0, 0));
            RebuildDirtyChunkMeshes((Vector3){ 0 });
            ProcessFinishedMeshJobs(2.0);
        }
        ChunkStreamingStats stats = ChunksGetStreamingStats();
        assert(!stats.meshSubmitted && !stats.syncRebuilds && !stats.uploadedMeshes);
        assert(!stats.pendingMeshSnapshotBytesPeak && !GetPendingMeshJobCount());
        assert(ChunksTestChunkDirty(0));
        assert(!ChunksBlockMeshReadyAtMapPosition(0, 0, 0));
    }
    ChunksTestResetScheduler();
    ChunksSetSimulationOnly(false);
}

static void TestPriorityEditSupersedesInFlightSnapshot(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    RebuildDirtyChunkMeshes((Vector3){ 0 });
    assert(ChunksTestMeshJobSlot(0) == 0);
    assert(!ChunksTestMeshJobPriority(0));

    MarkChunkDirtyAtBlock(0, 0, 0);
    assert(RebuildDirtyChunkMeshAt(0, 0, 0));
    assert(GetPendingMeshJobCount() == 2);
    assert(ChunksTestMeshJobSlot(1) == 0);
    assert(ChunksTestMeshJobPriority(1));
    assert(ChunksTestNextMeshJobIndex() == 1);
}

static void TestPriorityEditFallsBackWhenBackgroundQueueIsSaturated(void)
{
    ChunksTestResetScheduler();
    for (int i = 0; i < MAX_CHUNK_MESH_JOBS - 1; i++) {
        ChunksTestSeedMeshJob(i, 1, 100 + i, 0, 0, false);
    }
    ChunksTestConfigureChunk(0, 0, 0, true, true);

    assert(RebuildDirtyChunkMeshAt(0, 0, 0));
    assert(GetPendingMeshJobCount() == MAX_CHUNK_MESH_JOBS - 1);
    assert(ChunksTestMeshJobSlot(MAX_CHUNK_MESH_JOBS - 1) == -1);
    assert(!ChunksTestChunkDirty(0));
    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.meshSubmitted == 0);
    assert(stats.syncRebuilds == 1);
}

static void TestSectionPipelineReportsMeshWaitStage(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    ChunkSection *section = ChunkGetSection(&chunks[0], 0, false);
    assert(section != NULL);
    MarkChunkDirty(0, 0);

    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 1.0f, 0.5f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);
    ChunkDiagnostics diagnostics = { 0 };
    ChunksCaptureDiagnostics(&diagnostics);
    assert(strcmp(diagnostics.blockedReason, "mesh_pending") == 0);
    ChunkSectionPipelineInfo info = { 0 };
    assert(ChunksGetSectionPipelineInfo(0, 0, 0, &info));
    assert(info.stage == CHUNK_PIPELINE_MESH_QUEUED);
    assert(info.stageAgeMs >= 0.0);
    assert(info.snapshotStamp == section->dirtyStamp);
    assert(info.currentStamp == section->dirtyStamp);

    ChunksTestSetMeshJobRunning(jobIndex, true);
    assert(ChunksGetSectionPipelineInfo(0, 0, 0, &info));
    assert(info.stage == CHUNK_PIPELINE_MESH_RUNNING);
    ChunksTestSetMeshJobRunning(jobIndex, false);
    ChunksTestCompleteMeshJob(jobIndex);
    assert(ChunksGetSectionPipelineInfo(0, 0, 0, &info));
    assert(info.stage == CHUNK_PIPELINE_MESH_DONE);
}

static void TestFullGenerationQueueDoesNotFallBackToMainThread(void)
{
    ChunksTestResetScheduler();
    ChunksTestFillGenerationQueue();

    /* Seeding the full queue is a fixture: it publishes the blocked reason but
     * is not a refused submission, so it must not move the event counter. A
     * counter that also grew on the fixture could not be compared with
     * `meshQueueFullEvents`, which only counts refusals. */
    ChunkStreamingStats seeded = ChunksGetStreamingStats();
    assert(seeded.generationQueueFullEvents == 0);

    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 0.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS
    });

    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.generationSubmitted == 0);
    assert(stats.generationCompleted == 0);
    assert(stats.generationQueuePeak == MAX_CHUNK_GEN_JOBS);
    assert(GetActiveChunkCount() == 0);
    /* Every chunk this frame tried to submit was refused, and each refusal
     * counted exactly once. */
    assert(stats.generationQueueFullEvents > 0);

    ChunkDiagnostics diagnostics = { 0 };
    ChunksCaptureDiagnostics(&diagnostics);
    assert(strcmp(diagnostics.blockedReason, "generation_queue_full") == 0);
    assert(diagnostics.blockedReasonSequence > 0u);
}

static void TestBudgetAndInvalidSlotCleanup(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(1, 1, 1, true, false);
    ChunksTestSeedMeshJob(0, -1, 0, 0, 0, true);
    ChunksTestSeedMeshJob(1, 1, 1, 1, 0, true);

    ProcessFinishedMeshJobs(0.0);

    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.meshCanceled == 1);
    assert(stats.uploadedMeshes == 0);
    assert(stats.uploadBudgetDeferrals == 1);
    assert(ChunksTestMeshJobSlot(0) == -1);
    assert(ChunksTestMeshJobSlot(1) == 1);
    ChunkDiagnostics waiting = { 0 };
    ChunksCaptureDiagnostics(&waiting);
    assert(strcmp(waiting.blockedReason, "mesh_upload_pending") == 0);
    assert(waiting.completedMeshJobs == 1);
    assert(waiting.pendingMeshJobs == 0);
    assert(strcmp(waiting.lastEvent.reason, "upload_budget_exhausted") == 0);
    assert(waiting.lastEvent.sequence > 0u);
    assert(waiting.lastEvent.timeMs > 0.0);
    assert(waiting.lastEvent.hasLocation && waiting.lastEvent.hasSection);
    assert(waiting.lastEvent.chunkX == 1 && waiting.lastEvent.chunkZ == 1);
    assert(waiting.lastEvent.sectionY == 0);

    ProcessFinishedMeshJobs(1000.0);
    ChunkDiagnostics drained = { 0 };
    ChunksCaptureDiagnostics(&drained);
    assert(drained.completedMeshJobs == 0 && drained.pendingMeshJobs == 0);
    assert(strcmp(drained.blockedReason, "none") == 0);
    assert(drained.lastEvent.sequence > waiting.lastEvent.sequence);
    assert(strcmp(drained.lastEvent.reason, "mesh_upload_failed") == 0);
    assert(strcmp(waiting.lastEvent.reason, "upload_budget_exhausted") == 0);
    ProcessFinishedMeshJobs(1000.0);
    ChunkDiagnostics idle = { 0 };
    ChunksCaptureDiagnostics(&idle);
    assert(strcmp(idle.blockedReason, "none") == 0);
    assert(idle.lastEvent.sequence == drained.lastEvent.sequence);
    assert(strcmp(idle.lastEvent.reason, drained.lastEvent.reason) == 0);
}

// H-1: an edit made after a mesh job snapshot must keep the section dirty so
// the edit is not silently lost when the stale snapshot is uploaded.
static int FindPendingMeshJobFor(int slotIndex, int sectionY)
{
    for (int i = 0; i < MAX_CHUNK_MESH_JOBS; i++) {
        if (ChunksTestMeshJobSlot(i) == slotIndex &&
            ChunksTestMeshJobSectionY(i) == sectionY) return i;
    }
    return -1;
}

static void TestEditDuringFlightKeepsSectionDirty(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);

    // The player edits the section after the snapshot was taken: the content
    // revision bumps (MarkSectionDirty semantics) while dirty stays set.
    ChunkSection *editedSection = ChunkGetSection(&chunks[0], 0, false);
    assert(editedSection != NULL);
    editedSection->dirtyStamp++;
    assert(editedSection->dirty);
    RebuildDirtyChunkMeshes((Vector3){ 0 });
    assert(GetPendingMeshJobCount() == 1);

    ChunksTestCompleteMeshJob(jobIndex);
    ProcessFinishedMeshJobs(0.0);

    // The uploaded mesh predates the edit, so the dirty flag must survive to
    // trigger a rebuild with the new content on the next frame. The stale
    // snapshot is discarded so it cannot flash an obsolete water border.
    assert(ChunksTestMeshJobSlot(jobIndex) == -1);
    assert(ChunksTestChunkDirty(0));
    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.uploadedMeshes == 0);
    assert(stats.meshCanceled >= 1);
}

// H-3: a completed mesh job from a previous chunk incarnation must be
// discarded instead of uploaded over freshly generated terrain at the same
// coordinates, and it must not clear the new section's dirty flag.
static void TestStaleJobDiscardedAfterChunkReload(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    chunks[0].generation = 1u;  // the slot was used before

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);

    // Evict the chunk and regenerate it into the same slot with the same
    // coordinates (new incarnation).
    ChunkClearBlockStorage(&chunks[0]);
    chunks[0].generation = 2u;
    chunks[0].loaded = true;
    ChunkSection *fresh = ChunkGetSection(&chunks[0], 0, true);
    assert(fresh != NULL);
    fresh->dirty = true;

    ChunksTestCompleteMeshJob(jobIndex);
    ProcessFinishedMeshJobs(0.0);

    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(ChunksTestMeshJobSlot(jobIndex) == -1);
    assert(stats.meshCanceled >= 1);
    // The stale job must not have cleared the fresh section's dirty flag.
    assert(ChunksTestChunkDirty(0));
}

static void TestStaleMeshJobDiscardedAfterSurfaceKeyChanges(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    chunks[0].generation = 3u;

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);

    chunks[0].surfaceKey.bodyId++;
    ChunksTestCompleteMeshJob(jobIndex);
    ProcessFinishedMeshJobs(0.0);

    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(ChunksTestMeshJobSlot(jobIndex) == -1);
    assert(stats.meshCanceled >= 1);
    assert(ChunksTestChunkDirty(0));
}

typedef struct WaterMeshBuildProbe {
    int jobIndex;
    bool passed;
} WaterMeshBuildProbe;

static void *BuildWaterMeshRepeatedly(void *argument)
{
    WaterMeshBuildProbe *probe = argument;
    probe->passed = true;
    for (int iteration = 0; iteration < 64; iteration++) {
        if (ChunksTestBuildWaterMeshJob(probe->jobIndex) != 5 * 6) {
            probe->passed = false;
            break;
        }
    }
    return NULL;
}

static void TestWaterMeshUsesSnapshottedNeighborBoundary(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    ChunksTestConfigureChunk(1, 1, 0, true, false);
    ChunkSection *current = ChunkGetSection(&chunks[0], 0, true);
    ChunkSection *east = ChunkGetSection(&chunks[1], 0, true);
    assert(current && east);
    current->blocks[CHUNK_SIZE - 1][1][8] = BLOCK_WATER;
    east->blocks[0][1][8] = BLOCK_WATER;

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);

    ChunkClearBlockStorage(&chunks[1]);
    chunks[1].loaded = true;
    assert(ChunksTestBuildWaterMeshJob(jobIndex) == 5 * 6);

    WaterMeshBuildProbe probe = { .jobIndex = jobIndex };
    pthread_t builder;
    assert(pthread_create(&builder, NULL, BuildWaterMeshRepeatedly, &probe) == 0);
    for (int iteration = 0; iteration < 64; iteration++) {
        ChunkClearBlockStorage(&chunks[1]);
        chunks[1].loaded = true;
        east = ChunkGetSection(&chunks[1], 0, true);
        assert(east);
        east->blocks[0][1][8] = BLOCK_WATER;
    }
    assert(pthread_join(builder, NULL) == 0);
    assert(probe.passed);
}

static int BuildSparseWaterBoundaryMesh(bool vertical, bool resolved)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    ChunkSection *current = ChunkGetSection(&chunks[0], 0, false);
    assert(current);

    if (vertical) {
        current->blocks[8][SURFACE_SECTION_HEIGHT - 1][8] = BLOCK_WATER;
        if (resolved) {
            assert(ChunkMarkTerrainSectionResolved(&chunks[0], 1));
        }
    } else {
        ChunksTestConfigureChunk(1, 1, 0, true, false);
        current->blocks[CHUNK_SIZE - 1][1][8] = BLOCK_WATER;
        if (resolved) {
            assert(ChunkMarkTerrainSectionResolved(&chunks[1], 0));
        }
    }

    RebuildDirtyChunkMeshes((Vector3){ 0.0f, 0.0f, 0.0f });
    int jobIndex = FindPendingMeshJobFor(0, 0);
    assert(jobIndex >= 0);
    return ChunksTestBuildWaterMeshJob(jobIndex);
}

static void TestSparseWaterBoundariesPreserveUnknownSections(void)
{
    assert(BuildSparseWaterBoundaryMesh(false, false) == 5 * 6);
    assert(BuildSparseWaterBoundaryMesh(false, true) == 6 * 6);
    assert(BuildSparseWaterBoundaryMesh(true, false) == 5 * 6);
    assert(BuildSparseWaterBoundaryMesh(true, true) == 6 * 6);
}

static void TestSparseSignedSectionStorage(void)
{
    ChunksTestResetScheduler();
    Chunk *chunk = &chunks[0];

    ChunkSection *high = ChunkGetSection(chunk, 700, true);
    ChunkSection *below = ChunkGetSection(chunk, -4, true);
    ChunkSection *middle = ChunkGetSection(chunk, 3, true);
    assert(high && below && middle);
    assert(chunk->sectionCount == 3);
    assert(chunk->sections[0] == below);
    assert(chunk->sections[1] == middle);
    assert(chunk->sections[2] == high);
    assert(ChunkGetSection(chunk, -4, false) == below);
    assert(ChunkGetSectionConst(chunk, 700) == high);
    assert(ChunkGetSectionConst(chunk, 699) == NULL);

    assert(ChunkMarkTerrainSectionResolved(chunk, 700));
    assert(ChunkMarkTerrainSectionResolved(chunk, -4));
    assert(ChunkMarkTerrainSectionResolved(chunk, 3));
    assert(ChunkMarkTerrainSectionResolved(chunk, 3));
    assert(chunk->resolvedTerrainSectionCount == 3);
    assert(chunk->resolvedTerrainSectionYs[0] == -4);
    assert(chunk->resolvedTerrainSectionYs[1] == 3);
    assert(chunk->resolvedTerrainSectionYs[2] == 700);

    chunk->loaded = true;
    below->dirty = true;
    high->dirty = true;
    RebuildDirtyChunkMeshes((Vector3){ 0.0f, -63.0f, 0.0f });
    assert(ChunksTestMeshJobSectionY(0) == -4);
    assert(ChunksTestMeshJobSectionY(1) == 700);

    ChunkClearBlockStorage(chunk);
    assert(chunk->sections == NULL);
    assert(chunk->sectionCount == 0);
    assert(chunk->sectionCapacity == 0);
    assert(chunk->resolvedTerrainSectionYs == NULL);
    assert(chunk->resolvedTerrainSectionCount == 0);
    assert(chunk->resolvedTerrainSectionCapacity == 0);
}

static void TestMaterializedAirDiffersFromMissingSection(void)
{
    ChunksTestResetScheduler();
    Chunk *chunk = &chunks[0];
    BlockType block = BLOCK_STONE;

    assert(!ChunkTryGetLocalBlock(chunk, 2, 17, 3, &block));
    assert(block == BLOCK_STONE);
    assert(ChunkGetLocalBlock(chunk, 2, 17, 3) == BLOCK_AIR);

    ChunkSection *section = ChunkGetSection(chunk, 1, true);
    assert(section != NULL);
    assert(ChunkTryGetLocalBlock(chunk, 2, 17, 3, &block));
    assert(block == BLOCK_AIR);

    section->blocks[2][1][3] = BLOCK_DIRT;
    assert(ChunkTryGetLocalBlock(chunk, 2, 17, 3, &block));
    assert(block == BLOCK_DIRT);

    assert(!ChunkTryGetLocalBlock(chunk, -1, 17, 3, &block));
    assert(!ChunkTryGetLocalBlock(chunk, 2, SURFACE_MAX_Y_EXCLUSIVE, 3,
                                  &block));
    assert(!ChunkTryGetLocalBlock(chunk, 2, 17, 3, NULL));
}


static void TestSectionGenerationJobsStageAndValidateResults(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 7, 0, true, false);
    chunks[0].generation = 11u;

    assert(RequestChunkTerrainSection(7, 0, 0));
    SurfaceAddress jobAddress = { 0 };
    assert(ChunksTestGenerationJobSurfaceAddress(0, &jobAddress));
    assert(SurfaceAddressEqual(jobAddress, chunks[0].surfaceAddress));
    assert(!RequestChunkTerrainSection(7, 0, 0));
    assert(GetPendingGenJobCount() == 1);
    assert(ChunksTestGenerationJobSectionY(0) == 0);
    ChunksTestRunGenerationJob(0);
    assert(ChunkGetSectionConst(&chunks[0], 0) == NULL);
    ProcessFinishedChunkJobs();

    const ChunkSection *generated = ChunkGetSectionConst(&chunks[0], 0);
    assert(generated != NULL);
    assert(generated->blocks[4][4][5] == BLOCK_STONE);
    assert(generated->dirty);
    assert(GetPendingGenJobCount() == 0);

    assert(RequestChunkTerrainSection(7, 1, 0));
    assert(ChunksTestGenerationJobSectionY(0) == 1);
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], 1) == NULL);
    assert(ChunkTerrainSectionIsResolved(&chunks[0], 1));
    assert(!RequestChunkTerrainSection(7, 1, 0));

    ChunksTestConfigureChunk(1, 8, 0, true, false);
    chunks[1].generation = 21u;
    assert(RequestChunkTerrainSection(8, 0, 0));
    ChunksTestRunGenerationJob(0);
    chunks[1].generation++;
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[1], 0) == NULL);
    assert(ChunksGetStreamingStats().generationCanceled == 1u);

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 9, 0, true, false);
    chunks[0].generation = 22u;
    assert(RequestChunkTerrainSection(9, 0, 0));
    ChunksTestRunGenerationJob(0);
    chunks[0].surfaceAddress.bodyId++;
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], 0) != NULL);
    assert(ChunksGetStreamingStats().generationCanceled == 0u);

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 10, 0, true, false);
    chunks[0].generation = 23u;
    assert(RequestChunkTerrainSection(10, 0, 0));
    ChunksTestRunGenerationJob(0);
    chunks[0].surfaceKey.bodyId++;
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], 0) == NULL);
    assert(ChunksGetStreamingStats().generationCanceled == 1u);
}

static void TestNearbySectionSchedulingPrioritizesPlayerSection(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    chunks[0].generation = 31u;

    int submitted = ChunksTestScheduleTerrainSections(
        (Vector3){ 0.5f, 20.0f, 0.5f }, 2);
    assert(submitted == 3);
    assert(ChunksTestGenerationJobSectionY(0) == 1);
    assert(ChunksTestGenerationJobSectionY(1) == 0);
    assert(ChunksTestGenerationJobSectionY(2) == 2);
    assert(ChunksTestScheduleTerrainSections(
        (Vector3){ 0.5f, 20.0f, 0.5f }, 2) == 0);

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    chunks[0].generation = 32u;
    submitted = ChunksTestScheduleTerrainSections(
        (Vector3){ 0.5f, -0.5f, 0.5f }, 2);
    assert(submitted == 3);
    assert(ChunksTestGenerationJobSectionY(0) == -1);
    assert(ChunksTestGenerationJobSectionY(1) == -2);
    assert(ChunksTestGenerationJobSectionY(2) == 0);
}

static void TestNearbySectionSchedulingUsesRenderDistance(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    ChunksTestConfigureChunk(1, 2, 0, true, false);
    chunks[0].generation = 41u;
    chunks[1].generation = 42u;

    int submitted = ChunksTestScheduleTerrainSections(
        (Vector3){ 0.5f, 20.0f, 0.5f }, 2);
    assert(submitted == 6);
    assert(ChunksTestGenerationJobSlot(0) == 0);
    assert(ChunksTestGenerationJobSlot(1) == 0);
    assert(ChunksTestGenerationJobSlot(2) == 0);
    assert(ChunksTestGenerationJobSlot(3) == 1);
    assert(ChunksTestGenerationJobSlot(4) == 1);
    assert(ChunksTestGenerationJobSlot(5) == 1);

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    ChunksTestConfigureChunk(1, 3, 0, true, false);
    chunks[0].generation = 43u;
    chunks[1].generation = 44u;
    assert(ChunksTestScheduleTerrainSections(
        (Vector3){ 0.5f, 20.0f, 0.5f }, 2) == 3);
}

static void TestNonEmptySectionsMaterialize(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 30, 0, true, false);
    chunks[0].generation = 51u;
    assert(RequestChunkTerrainSection(30, 0, 0));
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], 0) != NULL);
    assert(ChunkTerrainSectionIsResolved(&chunks[0], 0));

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 31, 0, true, false);
    chunks[0].generation = 52u;
    assert(RequestChunkTerrainSection(31, 0, 0));
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], 0) != NULL);
}

static void TestSavedEditForcesSectionMaterialization(void)
{
    const int cx = 40;
    assert(SetBlock(cx * CHUNK_SIZE + 2, 4, 3, BLOCK_GLASS));

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, cx, 0, true, false);
    chunks[0].generation = 53u;
    assert(RequestChunkTerrainSection(cx, 0, 0));
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();

    const ChunkSection *section = ChunkGetSectionConst(&chunks[0], 0);
    assert(section != NULL);
    assert(section->blocks[2][4][3] == BLOCK_GLASS);
    assert(section->blocks[3][4][3] == BLOCK_STONE);

    assert(SetBlock((cx + 1) * CHUNK_SIZE - 1, 4, 3, BLOCK_GLASS));
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, cx + 1, 0, true, false);
    chunks[0].generation = 54u;
    assert(RequestChunkTerrainSection(cx + 1, 0, 0));
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    const ChunkSection *neighborSection = ChunkGetSectionConst(
        &chunks[0], 0);
    assert(neighborSection != NULL);
    assert(neighborSection->blocks[0][4][3] == BLOCK_STONE);
}

static void TestExpandedBlockEditInstallationIsTransactional(void)
{
    const BlockEdit edits[] = {
        { 701, 4, 3, BLOCK_CHARRED_WOOD },
        { 702, 5, 3, BLOCK_CHARCOAL },
        { 703, 6, 3, BLOCK_FIRE_ASH },
        { 704, 7, 3, BLOCK_OAK_LOG },
        { 705, 8, 3, BLOCK_WILLOW_LEAVES },
        { 706, 9, 3, BLOCK_FIREWEED },
        { 707, 10, 3, BLOCK_SAGUARO }
    };
    const uint32_t dimensions[] = { 1u, 1u, 1u, 1u, 1u, 1u, 1u };
    SurfaceAddress addresses[7];
    SurfaceMapCell mapCells[7];
    for (int index = 0; index < 7; index++) {
        addresses[index] = SurfaceAddressFromMapCoordinates(
            1u, (float)edits[index].x, (float)edits[index].z,
            edits[index].y);
        mapCells[index] = SurfaceCanonicalMapCell(
            (float)edits[index].x, (float)edits[index].z);
    }
    assert(WorldPersistenceEditsValid(edits, 7));
    assert(WorldPersistenceInstallEdits(
        edits, dimensions, addresses, mapCells, 7));
    assert(WorldGetEditCount() == 7);
    for (int index = 0; index < 7; index++) {
        const BlockEdit *loaded = WorldGetEditAt(index);
        assert(loaded != NULL);
        assert(loaded->x == edits[index].x);
        assert(loaded->y == edits[index].y);
        assert(loaded->z == edits[index].z);
        assert(loaded->type == edits[index].type);
    }

    BlockEdit invalid = { 708, 4, 3, (BlockType)200 };
    uint32_t invalidDimension = 1u;
    SurfaceAddress invalidAddress = SurfaceAddressFromMapCoordinates(
        1u, (float)invalid.x, (float)invalid.z, invalid.y);
    assert(!WorldPersistenceEditsValid(&invalid, 1));
    assert(!WorldPersistenceInstallEdits(
        &invalid, &invalidDimension, &invalidAddress, mapCells, 1));
    assert(WorldGetEditCount() == 7);
    assert(WorldGetEditAt(6)->type == BLOCK_SAGUARO);

    invalid = (BlockEdit){
        708, SURFACE_MAX_Y_EXCLUSIVE, 3, BLOCK_ANDESITE
    };
    assert(!WorldPersistenceEditsValid(&invalid, 1));
    assert(!WorldPersistenceInstallEdits(
        &invalid, &invalidDimension, &invalidAddress, mapCells, 1));
    assert(WorldGetEditCount() == 7);
    assert(WorldGetEditAt(0)->type == BLOCK_CHARRED_WOOD);
}

static void TestNegativeSectionPruningKeepsVerticalWindow(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    Chunk *chunk = &chunks[0];

    ChunkSection *near = ChunkGetSection(chunk, -26, true);
    ChunkSection *far = ChunkGetSection(chunk, -27, true);
    ChunkSection *surface = ChunkGetSection(chunk, 2, true);
    assert(near && far && surface);
    assert(ChunkMarkTerrainSectionResolved(chunk, -26));
    assert(ChunkMarkTerrainSectionResolved(chunk, -27));
    assert(ChunkMarkTerrainSectionResolved(chunk, 2));

    assert(ChunksTestPruneTerrainSections(
        (Vector3){ 0.5f, -319.0f, 0.5f }) == 1);
    assert(ChunkGetSectionConst(chunk, -26) == near);
    assert(near->dirty);
    assert(ChunkGetSectionConst(chunk, -27) == NULL);
    assert(!ChunkTerrainSectionIsResolved(chunk, -27));
    assert(ChunkGetSectionConst(chunk, 2) == surface);
    assert(ChunkTerrainSectionIsResolved(chunk, 2));

    assert(RequestChunkTerrainSection(0, -27, 0));
    assert(ChunksTestGenerationJobSectionY(0) == -27);
}

static void TestNegativeSectionPruningPreservesRuntimeState(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    Chunk *chunk = &chunks[0];
    chunk->generation = 41u;

    ChunkSection *fluidRuntime = ChunkGetSection(chunk, -30, true);
    ChunkSection *fluidDirty = ChunkGetSection(chunk, -31, true);
    ChunkSection *meshPending = ChunkGetSection(chunk, -32, true);
    ChunkSection *plain = ChunkGetSection(chunk, -34, true);
    assert(fluidRuntime && fluidDirty && meshPending && plain);
    fluidRuntime->waterVolumes = malloc(1u);
    assert(fluidRuntime->waterVolumes != NULL);
    fluidDirty->fluidDirty = true;
    ChunksTestSeedMeshJob(0, 0, 0, 0, -32, false);

    assert(RequestChunkTerrainSection(0, -33, 0));
    ChunkSection *generationPending = ChunkGetSection(chunk, -33, true);
    assert(generationPending != NULL);

    assert(ChunksTestPruneTerrainSections(
        (Vector3){ 0.5f, -319.0f, 0.5f }) == 1);
    assert(ChunkGetSectionConst(chunk, -30) == fluidRuntime);
    assert(ChunkGetSectionConst(chunk, -31) == fluidDirty);
    assert(ChunkGetSectionConst(chunk, -32) == meshPending);
    assert(ChunkGetSectionConst(chunk, -33) == generationPending);
    assert(ChunkGetSectionConst(chunk, -34) == NULL);
}

static void TestDistantSectionJobsReleaseQueueCapacity(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    chunks[0].generation = 51u;

    assert(RequestChunkTerrainSection(0, -30, 0));
    ChunksTestRunGenerationJob(0);
    assert(RequestChunkTerrainSection(0, -31, 0));
    assert(RequestChunkTerrainSection(0, -20, 0));
    assert(RequestChunkTerrainSection(0, 2, 0));
    ChunksTestSetGenerationJobRunning(1, true);

    ChunksTestSeedMeshJob(0, 0, 0, 0, -32, false);
    ChunksTestSeedMeshJob(1, 0, 0, 0, -33, false);
    ChunksTestSeedMeshJob(2, 0, 0, 0, -21, false);
    ChunksTestSetMeshJobRunning(0, true);

    Vector3 playerPosition = { 0.5f, -319.0f, 0.5f };
    assert(ChunksTestCancelDistantSectionJobs(playerPosition) == 2);
    assert(ChunksTestGenerationJobSectionY(0) == INT_MIN);
    assert(ChunksTestGenerationJobSectionY(1) == -31);
    assert(ChunksTestGenerationJobSectionY(2) == -20);
    assert(ChunksTestGenerationJobSectionY(3) == 2);
    assert(ChunksTestMeshJobSlot(0) == 0);
    assert(ChunksTestMeshJobSlot(1) == -1);
    assert(ChunksTestMeshJobSlot(2) == 0);

    ChunksTestSetGenerationJobRunning(1, false);
    ChunksTestSetMeshJobRunning(0, false);
    assert(ChunksTestCancelDistantSectionJobs(playerPosition) == 2);
    assert(ChunksTestGenerationJobSectionY(1) == INT_MIN);
    assert(ChunksTestMeshJobSlot(0) == -1);
    assert(GetPendingGenJobCount() == 2);
    assert(GetPendingMeshJobCount() == 1);

    ProcessFinishedChunkJobs();
    assert(ChunkGetSectionConst(&chunks[0], -30) == NULL);
    ChunkStreamingStats stats = ChunksGetStreamingStats();
    assert(stats.generationCanceled == 2u);
    assert(stats.meshCanceled == 2u);
}

static void TestSectionLifecycleHooksPermitFluidRuntimePruning(void)
{
    ChunksTestResetScheduler();
    const WorldExtensionHooks hooks = {
        .onChunkSectionLoaded = TestOnChunkSectionLoaded,
        .prepareChunkSectionUnload = TestPrepareChunkSectionUnload
    };
    WorldInstallExtensionHooks(&hooks);
    sectionLoadedNotifications = 0;
    sectionUnloadPreparations = 0;

    ChunksTestConfigureChunk(0, 0, 0, true, false);
    Chunk *chunk = &chunks[0];
    chunk->generation = 61u;
    ChunkSection *runtime = ChunkGetSection(chunk, -30, true);
    assert(runtime != NULL);
    runtime->waterVolumes = malloc(1u);
    assert(runtime->waterVolumes != NULL);
    runtime->fluidDirty = true;

    assert(ChunksTestPruneTerrainSections(
        (Vector3){ 0.5f, -319.0f, 0.5f }) == 1);
    assert(sectionUnloadPreparations == 1);
    assert(lastSectionPrepared == -30);
    assert(ChunkGetSectionConst(chunk, -30) == NULL);

    assert(RequestChunkTerrainSection(0, 0, 0));
    ChunksTestRunGenerationJob(0);
    ProcessFinishedChunkJobs();
    assert(sectionLoadedNotifications == 1);
    assert(lastSectionLoaded == 0);
    assert(ChunkGetSectionConst(chunk, 0) != NULL);

    WorldInstallExtensionHooks(NULL);
}

static void TestWrappedBlockEditUsesCanonicalIdentity(void)
{
    WorldReset(DEFAULT_WORLD_SEED);
    const int x = 73;
    const int y = 4;
    const int z = -211;
    assert(SetBlock(x, y, z, BLOCK_GLASS));
    assert(WorldGetEditCount() == 1);
    assert(GetBlockAt(x + SURFACE_EQUATOR_BLOCKS, y, z) == BLOCK_GLASS);
    assert(SetBlock(x + SURFACE_EQUATOR_BLOCKS, y, z, BLOCK_BRICK));
    assert(WorldGetEditCount() == 1);
    assert(GetBlockAt(x, y, z) == BLOCK_BRICK);
}

static void AssertChunkAliasCanonicalizes(int rawCx, int rawCz)
{
    SurfaceChunkKey rawKey = ChunkSurfaceKeyAt(rawCx, rawCz);
    int canonicalCx = rawCx;
    int canonicalCz = rawCz;
    CanonicalizeSurfaceChunkCoordinates(&canonicalCx, &canonicalCz);
    assert(SurfaceChunkKeyEqual(
        rawKey, ChunkSurfaceKeyAt(canonicalCx, canonicalCz)));

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, canonicalCx, canonicalCz, true, false);
    assert(FindChunk(rawCx, rawCz) == &chunks[0]);
    assert(!ChunksTestEnsureChunk(rawCx, rawCz));
    assert(GetPendingGenJobCount() == 0);
}

static void TestSurfaceChunkAliasesUseOneCanonicalIdentity(void)
{
    const int equatorChunks = SURFACE_EQUATOR_BLOCKS / CHUNK_SIZE;
    const int poleChunk =
        SURFACE_POLE_TO_POLE_BLOCKS / (2 * CHUNK_SIZE);

    AssertChunkAliasCanonicalizes(17 + equatorChunks, -23);
    AssertChunkAliasCanonicalizes(17, poleChunk);
    AssertChunkAliasCanonicalizes(-19, -poleChunk - 1);

    ChunksTestResetScheduler();
    assert(ChunksTestEnsureChunk(31, 12));
    assert(GetPendingGenJobCount() == 1);
    assert(ChunksTestFindPendingGenerationJob(
        31 + equatorChunks, 12));
    assert(!ChunksTestEnsureChunk(31 + equatorChunks, 12));
    assert(GetPendingGenJobCount() == 1);
}

static void TestPolarChunkNeighborsBecomeDirty(void)
{
    const int pole = SURFACE_POLE_TO_POLE_BLOCKS / 2;
    const int poleChunk = pole / CHUNK_SIZE;
    int neighborCx = 0;
    int neighborCz = poleChunk;
    CanonicalizeSurfaceChunkCoordinates(&neighborCx, &neighborCz);

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, poleChunk - 1, true, false);
    ChunksTestConfigureChunk(
        1, neighborCx, neighborCz, true, false);
    assert(ChunkGetSection(&chunks[0], 0, true));
    assert(ChunkGetSection(&chunks[1], 0, true));
    assert(FindHorizontalChunkNeighbor(
               0, poleChunk - 1, 0, 1) == &chunks[1]);

    MarkChunkAndHorizontalNeighborsDirty(0, poleChunk - 1);
    assert(ChunksTestChunkDirty(0));
    assert(ChunksTestChunkDirty(1));

    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, poleChunk - 1, true, false);
    ChunksTestConfigureChunk(
        1, neighborCx, neighborCz, true, false);
    assert(ChunkGetSection(&chunks[0], 0, true));
    assert(ChunkGetSection(&chunks[1], 0, true));
    MarkChunkDirtyAtBlock(3, 4, pole - 1);
    assert(ChunksTestChunkDirty(0));
    assert(ChunksTestChunkDirty(1));
}

static void TestCanonicalChunkIdentityStatsDetectAliases(void)
{
    const int equatorChunks = SURFACE_EQUATOR_BLOCKS / CHUNK_SIZE;
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 23, -7, true, false);
    ChunksTestConfigureChunk(1, 23 + equatorChunks, -7, true, false);
    ChunksTestConfigureChunk(2, 24, -7, true, false);
    ChunksTestConfigureChunk(3, 25, -7, false, false);

    ChunkCanonicalIdentityStats stats = ChunksGetCanonicalIdentityStats();
    assert(stats.loaded == 3);
    assert(stats.unique == 2);
    assert(stats.duplicates == 1);

    /* Legacy keys are unused on the cube. Equal UV on different faces
     * must survive deduplication, and another body must be ignored. */
    for (int i = 0; i < 4; i++) {
        chunks[i].loaded = true;
        chunks[i].spherical = true;
        chunks[i].cubeGrid = true;
        chunks[i].surfaceKey = chunks[0].surfaceKey;
        chunks[i].cubeKey = (SurfaceCubeChunkKey){
            .bodyId = WorldCurrentSurfaceId() + (i == 3),
            .face = i == 1 ? SURFACE_FACE_NEG_X : SURFACE_FACE_POS_X,
            .u = 23, .v = 7
        };
    }
    stats = ChunksGetCanonicalIdentityStats();
    assert(stats.loaded == 3);
    assert(stats.unique == 2);
    assert(stats.duplicates == 1);
}

static void ConfigureLoadedChunkSquare(int radius)
{
    int slot = 0;
    for (int dz = -radius; dz <= radius; dz++) {
        for (int dx = -radius; dx <= radius; dx++) {
            assert(slot < MAX_ACTIVE_CHUNKS);
            ChunksTestConfigureChunk(slot++, dx, dz, true, false);
        }
    }
}

static void TestPredictivePreloadGeometry(void)
{
    // These fixtures request a four-chunk shift explicitly. Their expected
    // counts must not change when the default view distance or ship limit grows.
    const int preloadDistance = 4;
    const struct {
        const char *name;
        int radius;
        int offsetX;
        int offsetZ;
        int targetChunks;
    } cases[] = {
        { "disjoint axial regions", 1, 4, 0, 9 },
        { "disjoint diagonal regions", 1, 4, 4, 9 },
        { "first axial overlap", 2, 4, 0, 20 },
        { "first diagonal overlap", 2, 4, 4, 24 },
        { "large axial overlap", 10, 4, 0, 84 },
        { "large diagonal overlap", 10, 4, 4, 152 }
    };
    assert(preloadDistance <= CHUNK_PRELOAD_SHIP_MAX_DISTANCE);
    for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
        const int radius = cases[index].radius;
        const int side = radius * 2 + 1;
        assert(radius >= MIN_RENDER_DISTANCE_CHUNKS);
        assert(radius <= MAX_RENDER_DISTANCE_CHUNKS);
        assert(side * side + cases[index].targetChunks <= MAX_ACTIVE_CHUNKS);
        for (int direction = -1; direction <= 1; direction += 2) {
            ChunksTestResetScheduler();
            ConfigureLoadedChunkSquare(radius);
            const int offsetX = direction * cases[index].offsetX;
            const int offsetZ = direction * cases[index].offsetZ;
            UpdateChunks(&(ChunkStreamingRequest){
                .position = { 0.5f, 80.0f, 0.5f },
                .velocity = {
                    offsetX == 0 ? 0.0f : direction * 40.0f,
                    0.0f,
                    offsetZ == 0 ? 0.0f : direction * 40.0f
                },
                .effectiveRenderDistance = radius,
                .maxPreloadChunks = preloadDistance
            });

            ChunkPreloadInfo info = ChunksGetPreloadInfo();
            if (!info.active || info.offsetX != offsetX ||
                info.offsetZ != offsetZ ||
                info.targetChunks != cases[index].targetChunks) {
                fprintf(stderr, "%s (direction %d): active=%d, "
                        "offset=(%d,%d), targets=%d; expected (%d,%d), %d\n",
                        cases[index].name, direction, info.active,
                        info.offsetX, info.offsetZ, info.targetChunks,
                        offsetX, offsetZ, cases[index].targetChunks);
            }
            assert(info.active);
            assert(info.offsetX == offsetX);
            assert(info.offsetZ == offsetZ);
            assert(info.targetChunks == cases[index].targetChunks);
        }
    }
}

static void TestPredictivePreloadPrioritizesCurrentWork(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(MIN_RENDER_DISTANCE_CHUNKS);

    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 0.0f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    });

    ChunkPreloadInfo info = ChunksGetPreloadInfo();
    assert(info.active);
    assert(info.offsetX > 0);
    assert(info.offsetZ == 0);
    assert(info.loadedChunks == 0);
    assert(info.pendingGenerationJobs == 8);
    for (int index = 0; index < 8; index++) {
        assert(ChunksTestGenerationJobPreload(index));
    }

    int currentJob = ChunksTestNextGenerationJobIndex();
    assert(currentJob >= 8);
    assert(!ChunksTestGenerationJobPreload(currentJob));

    UpdateChunks(&(ChunkStreamingRequest){
        .position = { info.offsetX * CHUNK_SIZE + 0.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    });
    assert(!ChunksTestGenerationJobPreload(0));
    assert(ChunksTestNextGenerationJobIndex() == 0);
}

static void TestStreamingRejectsInvalidCoordinates(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    ChunkStreamingRequest valid = {
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 8.0f, 0.0f, 0.0f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = 2
    };
    UpdateChunks(&valid);
    ChunkPreloadInfo before = ChunksGetPreloadInfo();
    assert(before.active);

    const Vector3 invalidPositions[] = {
        { NAN, 80.0f, 0.5f },
        { INFINITY, 80.0f, 0.5f },
        { (float)INT_MAX, 80.0f, 0.5f },
        { 0.5f, NAN, 0.5f },
        { 0.5f, INFINITY, 0.5f },
        { 0.5f, 80.0f, (float)INT_MAX }
    };
    for (size_t index = 0; index < sizeof(invalidPositions) /
                                  sizeof(invalidPositions[0]); index++) {
        valid.position = invalidPositions[index];
        UpdateChunks(&valid);
        ChunkPreloadInfo after = ChunksGetPreloadInfo();
        assert(after.active == before.active);
        assert(after.offsetX == before.offsetX);
        assert(after.offsetZ == before.offsetZ);
        assert(after.targetChunks == before.targetChunks);
    }

    assert(ChunksTestScheduleTerrainSections(
               (Vector3){ NAN, 80.0f, 0.5f }, 2) == 0);
    assert(ChunksTestPruneTerrainSections(
               (Vector3){ 0.5f, INFINITY, 0.5f }) == 0);
    assert(ChunksTestCancelDistantSectionJobs(
               (Vector3){ 0.5f, NAN, 0.5f }) == 0);
}

static void TestPreloadSpeedAndDistanceLimits(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(MIN_RENDER_DISTANCE_CHUNKS);
    ChunkStreamingRequest request = {
        .position = { 0.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = -1
    };
    request.velocity = (Vector3){ 40.0f, 0.0f, 0.0f };
    UpdateChunks(&request);
    assert(!ChunksGetPreloadInfo().active);

    request.maxPreloadChunks = 0;
    UpdateChunks(&request);
    assert(!ChunksGetPreloadInfo().active);

    request.maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE + 10;
    request.velocity = (Vector3){ 0.49f, 0.0f, 0.0f };
    UpdateChunks(&request);
    assert(!ChunksGetPreloadInfo().active);

    request.velocity = (Vector3){ 0.5f, 0.0f, 0.0f };
    UpdateChunks(&request);
    ChunkPreloadInfo threshold = ChunksGetPreloadInfo();
    assert(!threshold.active);
    assert(threshold.offsetX == 0);
    assert(threshold.offsetZ == 0);

    // A fast request above the public limit must be clamped to that limit.
    request.velocity = (Vector3){ 1000.0f, 0.0f, 0.0f };
    UpdateChunks(&request);
    ChunkPreloadInfo clamped = ChunksGetPreloadInfo();
    assert(clamped.active);
    assert(clamped.offsetX == CHUNK_PRELOAD_SHIP_MAX_DISTANCE);
    assert(clamped.offsetZ == 0);
}

static void TestSphericalSeamUsesShortestStreamingOffset(void)
{
    testSurfaceOriginX = 0;
    testSurfaceOriginZ = 0;
    ChunksTestResetScheduler();
    const int seamChunk = SURFACE_EQUATOR_BLOCKS / (2 * CHUNK_SIZE) - 1;
    ChunksTestConfigureChunk(0, seamChunk, 0, true, false);

    UpdateChunks(&(ChunkStreamingRequest){
        .position = {
            seamChunk * CHUNK_SIZE + 0.5f, 80.0f, 0.5f
        },
        .velocity = { 8.0f, 0.0f, 0.0f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = 2
    });
    ChunkPreloadInfo info = ChunksGetPreloadInfo();
    assert(info.active);
    assert(info.offsetX == 1);
    assert(info.offsetZ == 0);
    testSurfaceOriginX = 0;
    testSurfaceOriginZ = 0;
}

static void TestRunningPreloadJobKeepsStableClassification(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(DEFAULT_RENDER_DISTANCE_CHUNKS);
    ChunkStreamingRequest request = {
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 0.0f },
        .effectiveRenderDistance = DEFAULT_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    };
    UpdateChunks(&request);
    assert(ChunksTestGenerationJobPreload(0));
    ChunksTestSetGenerationJobRunning(0, true);

    request.position.x = 64.5f;
    request.velocity = (Vector3){ 0 };
    UpdateChunks(&request);
    assert(ChunksTestGenerationJobPreload(0));

    ChunksTestSetGenerationJobRunning(0, false);
    UpdateChunks(&request);
    assert(!ChunksTestGenerationJobPreload(0));

    allowColumnGeneration = true;
    ChunksTestRunGenerationJob(0);
    allowColumnGeneration = false;
    ProcessFinishedChunkJobs();
    assert(ChunksGetPreloadInfo().loadedChunks == 0);
}

static void TestRunningPreloadMeshKeepsStableClassification(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, false);
    ChunksTestSeedMeshJob(0, 0, 0, 0, 0, false);
    ChunksTestSetMeshJobPreload(0, true);
    ChunksTestSetMeshJobRunning(0, true);

    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 1600.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS
    });
    assert(ChunksTestMeshJobSlot(0) == 0);
    assert(ChunksTestMeshJobPreload(0));

    ChunksTestSetMeshJobRunning(0, false);
    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 1600.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS
    });
    assert(ChunksTestMeshJobSlot(0) == -1);
    assert(ChunksGetStreamingStats().meshCanceled >= 1);
}

static void TestEvictedGeneratingColumnCancelsStaleJob(void)
{
    ChunksTestResetScheduler();
    assert(ChunksTestEnsureChunk(0, 0));

    Chunk *generating = NULL;
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        if (chunks[index].generating && chunks[index].cx == 0 &&
            chunks[index].cz == 0) {
            generating = &chunks[index];
            break;
        }
    }
    assert(generating != NULL);
    assert(ChunksTestFindPendingGenerationJob(0, 0));

    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 1600.5f, 80.0f, 0.5f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS
    });

    assert(!ChunksTestFindPendingGenerationJob(0, 0));
    assert(!FindChunk(0, 0));
    assert(ChunksGetStreamingStats().generationCanceled >= 1);
}

static void TestUploadedMeshSlotCanBeReused(void)
{
    ChunksTestResetScheduler();
    ChunksTestConfigureChunk(0, 0, 0, true, true);
    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 1.0f, 0.5f });
    assert(ChunksTestMeshJobSlot(0) == 0);
    ChunksTestCompleteMeshJob(0);
    ProcessFinishedMeshJobs(0.0);
    assert(ChunksTestMeshJobSlot(0) == -1);

    ChunkSection *section = ChunkGetSection(&chunks[0], 0, false);
    assert(section != NULL);
    section->dirty = true;
    RebuildDirtyChunkMeshes((Vector3){ 0.5f, 1.0f, 0.5f });
    assert(ChunksTestMeshJobSlot(0) == 0);
    assert(ChunksTestNextMeshJobIndex() == 0);
}

static void TestCompletedPreloadColumnBecomesLoadedPreload(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(DEFAULT_RENDER_DISTANCE_CHUNKS);
    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 0.0f },
        .effectiveRenderDistance = DEFAULT_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    });
    assert(ChunksTestGenerationJobPreload(0));
    allowColumnGeneration = true;
    ChunksTestRunGenerationJob(0);
    allowColumnGeneration = false;
    ProcessFinishedChunkJobs();
    ChunkPreloadInfo info = ChunksGetPreloadInfo();
    assert(info.loadedChunks >= 1);
    assert(info.pendingGenerationJobs < 8);
}

static void TestDiagonalPreloadReducesToAvailableCapacity(void)
{
    // Fix the requested shift alongside the expected two-chunk result.
    const int preloadDistance = 4;
    assert(preloadDistance <= CHUNK_PRELOAD_SHIP_MAX_DISTANCE);
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(MAX_RENDER_DISTANCE_CHUNKS - 1);
    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 40.0f },
        .effectiveRenderDistance = MAX_RENDER_DISTANCE_CHUNKS - 1,
        .maxPreloadChunks = preloadDistance
    });
    ChunkPreloadInfo info = ChunksGetPreloadInfo();
    assert(info.active);
    assert(info.offsetX == 2);
    assert(info.offsetZ == 2);
    const int side = (MAX_RENDER_DISTANCE_CHUNKS - 1) * 2 + 1;
    assert(info.targetChunks + side * side <= MAX_ACTIVE_CHUNKS);
}

static void TestPredictivePreloadReversesQueuedJobs(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(MIN_RENDER_DISTANCE_CHUNKS);
    ChunkStreamingRequest request = {
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 40.0f },
        .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    };
    UpdateChunks(&request);
    ChunkPreloadInfo diagonal = ChunksGetPreloadInfo();
    assert(diagonal.active);
    assert(diagonal.offsetX > 0);
    assert(diagonal.offsetZ == diagonal.offsetX);
    assert(diagonal.pendingGenerationJobs > 0);

    const uint64_t canceledBefore = ChunksGetStreamingStats().generationCanceled;
    request.velocity = (Vector3){ -40.0f, 0.0f, -40.0f };
    UpdateChunks(&request);
    ChunkPreloadInfo reversed = ChunksGetPreloadInfo();
    assert(reversed.active);
    assert(reversed.offsetX == -diagonal.offsetX);
    assert(reversed.offsetZ == -diagonal.offsetZ);
    assert(reversed.targetChunks == diagonal.targetChunks);
    assert(ChunksGetStreamingStats().generationCanceled - canceledBefore >=
           (uint64_t)diagonal.pendingGenerationJobs);
    assert(reversed.pendingGenerationJobs == diagonal.pendingGenerationJobs);
}

static void TestPreloadDisabledAtFullCapacity(void)
{
    ChunksTestResetScheduler();
    ConfigureLoadedChunkSquare(MAX_RENDER_DISTANCE_CHUNKS);
    UpdateChunks(&(ChunkStreamingRequest){
        .position = { 0.5f, 80.0f, 0.5f },
        .velocity = { 40.0f, 0.0f, 40.0f },
        .effectiveRenderDistance = MAX_RENDER_DISTANCE_CHUNKS,
        .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
    });
    ChunkPreloadInfo saturated = ChunksGetPreloadInfo();
    assert(!saturated.active);
    assert(saturated.offsetX == 0);
    assert(saturated.offsetZ == 0);
    assert(saturated.targetChunks == 0);
    assert(saturated.pendingGenerationJobs == 0);
}

static void TestPreloadRejectsNonFiniteVelocity(void)
{
    const Vector3 invalidVelocities[] = {
        { NAN, 0.0f, 40.0f },
        { 40.0f, 0.0f, NAN },
        { INFINITY, 0.0f, 40.0f },
        { 40.0f, 0.0f, -INFINITY }
    };
    for (size_t index = 0; index < sizeof(invalidVelocities) /
                                  sizeof(invalidVelocities[0]); index++) {
        ChunksTestResetScheduler();
        ConfigureLoadedChunkSquare(MIN_RENDER_DISTANCE_CHUNKS);
        ChunkStreamingRequest request = {
            .position = { 0.5f, 80.0f, 0.5f },
            .velocity = { 40.0f, 0.0f, 40.0f },
            .effectiveRenderDistance = MIN_RENDER_DISTANCE_CHUNKS,
            .maxPreloadChunks = CHUNK_PRELOAD_SHIP_MAX_DISTANCE
        };
        UpdateChunks(&request);
        assert(ChunksGetPreloadInfo().active);

        request.velocity = invalidVelocities[index];
        UpdateChunks(&request);
        ChunkPreloadInfo info = ChunksGetPreloadInfo();
        assert(!info.active);
        assert(info.offsetX == 0);
        assert(info.offsetZ == 0);
        assert(info.targetChunks == 0);
        assert(info.pendingGenerationJobs == 0);
    }
}

static void TestPreloadJobsYieldToCurrentWork(void)
{
    ChunksTestResetScheduler();
    ChunksTestSeedGenerationJob(0, 1, 0, 0, false);
    ChunksTestSeedGenerationJob(1, 2, 0, 0, false);
    ChunksTestSetGenerationJobPreload(0, true);
    assert(ChunksTestNextGenerationJobIndex() == 1);

    ChunksTestSeedMeshJob(0, 0, 1, 0, 0, false);
    ChunksTestSeedMeshJob(1, 1, 2, 0, 0, false);
    ChunksTestSetMeshJobPreload(0, true);
    assert(ChunksTestNextMeshJobIndex() == 1);
    ChunksTestSetMeshJobPriority(0, true);
    assert(ChunksTestNextMeshJobIndex() == 0);
}

static int collectedStone;

static bool ExchangeStone(BlockType type, bool collect)
{
    assert(type == BLOCK_STONE);
    if (collectedStone != (collect ? 0 : 1)) return false;
    collectedStone += collect ? 1 : -1;
    return true;
}

static void TestCubeHarvestMovesExactlyOneItem(void)
{
    ClearUndoHistory();
    WorldCubeClearEdits();
    WorldBlockAddress address = {
        .dimension = WORLD_DIMENSION_HOME,
        .at.surface = { 0, SURFACE_FACE_POS_Y, 100, 200, 8 }
    };
    WorldCell stone = { BLOCK_STONE, 0u }, cell;
    assert(WorldCubeSetCell(address, stone));
    collectedStone = 1;
    assert(!WorldCollectCubeBlock(address, BLOCK_STONE, ExchangeStone));
    assert(!UndoBlockEdit() && collectedStone == 1);
    assert(WorldCubeCellAt(address, &cell) && WorldCellEqual(cell, stone));
    collectedStone = 0;
    assert(!WorldCollectCubeBlock(address, BLOCK_GLASS, ExchangeStone));
    assert(WorldCollectCubeBlock(address, BLOCK_STONE, ExchangeStone));
    assert(WorldCubeCellAt(address, &cell) && cell.block == BLOCK_AIR);
    assert(!WorldCollectCubeBlock(address, BLOCK_AIR, ExchangeStone));
    assert(collectedStone == 1);

    // No inventory to return, then flooding in the vacant cell. Both
    // failures must preserve the item count and the same pending undo.
    collectedStone = 0;
    assert(!UndoBlockEdit() && collectedStone == 0);
    collectedStone = 1;
    assert(WorldCubeSetCell(address, (WorldCell){ BLOCK_AIR, 48u }));
    assert(!UndoBlockEdit() && collectedStone == 1);
    assert(WorldCubeCellAt(address, &cell) && cell.waterVolume == 48u);
    assert(WorldCubeSetCell(address, (WorldCell){ BLOCK_AIR, 0u }));
    assert(UndoBlockEdit() && collectedStone == 0);
    assert(WorldCubeCellAt(address, &cell) && WorldCellEqual(cell, stone));
    collectedStone = 1;
    assert(!RedoBlockEdit() && collectedStone == 1);
    assert(WorldCubeCellAt(address, &cell) && WorldCellEqual(cell, stone));
    collectedStone = 0;
    assert(RedoBlockEdit() && collectedStone == 1);
    assert(WorldCubeCellAt(address, &cell) && cell.block == BLOCK_AIR);
    ClearUndoHistory();
    WorldCubeClearEdits();
}

static void TestCubeCellUndoPreservesWater(void)
{
    ClearUndoHistory();
    WorldCubeClearEdits();
    WorldBlockAddress address = {
        .dimension = WORLD_DIMENSION_HOME,
        .at.surface = { 0, SURFACE_FACE_POS_Y, 100, 200, 8 }
    };
    WorldCell original = { BLOCK_FLOWER, 128u };
    assert(WorldCubeSetCell(address, original));
    WorldCell changed = WorldCellWithBlock(original, BLOCK_AIR);
    assert(WorldCubeSetCellWithUndo(address, changed));

    WorldCell current;
    assert(UndoBlockEdit());
    assert(WorldCubeCellAt(address, &current));
    assert(WorldCellEqual(current, original));
    assert(RedoBlockEdit());
    assert(WorldCubeCellAt(address, &current));
    assert(WorldCellEqual(current, changed));

    ClearUndoHistory();
    WorldCubeClearEdits();
}

int main(void)
{
    WorldSurfaceTopologyPolicy policy = WORLD_SURFACE_TOPOLOGY_DEFAULT;
    assert(WorldInstallTopologyPolicy(policy));
    const WorldSurfaceSnapshot home = {
        .context = { .active = true, .kind = WORLD_SURFACE_HOME,
                     .topology = policy.home, .seed = DEFAULT_WORLD_SEED }
    };
    assert(WorldInstallSurfaceSnapshot(&home));
    assert(SubvoxelScenePlace((Vector2){0}, 130, 0));
    assert(SubvoxelSceneCarve((SubvoxelBox){{27,0,-2},{43,8,2}}) == 512);
    assert(UndoBlockEdit() && RedoBlockEdit());
    WorldReset(DEFAULT_WORLD_SEED);
    assert(!SubvoxelSceneCurrent() && !UndoBlockEdit() && !RedoBlockEdit());
    const WorldSurfaceSnapshot snapshot = {
        .context = {
            .active = true,
            .kind = WORLD_SURFACE_PLANET,
            .topology = policy.planets,
            .bodyId = 1u,
            .seed = DEFAULT_WORLD_SEED
        }
    };
    assert(WorldInstallSurfaceSnapshot(&snapshot));
    memset(chunks, 0, sizeof(Chunk) * MAX_ACTIVE_CHUNKS);
    TestAdaptiveWorkerCountPolicy();
    TestFailedColumnGenerationReleasesSlot();
    TestShutdownWithoutWorkersCancelsQueuedJobs();
    AssertFreshStats();
    TestChunkDiagnosticsCaptureIsOwnedAndReadOnly();
    TestFrustumSphereEdgesRemainVisible();
    TestFrustumNearPlaneAndRenderAspect();
    TestChunkFrustumUsesSparseSectionHeights();
    TestChunkLodSelectionUsesRingsAndHysteresis();
    TestChunkLodTargetsAndStatsTrackLoadedChunks();
    TestChunkLodSwitchKeepsPreviousLevelUntilCacheIsReady();
    TestChunkLodRenderModelUsesActiveLevelAndFallbacks();
    TestRenderCoverageSnapshotKeepsCommittedCounters();
    TestMeshJobsIncludeLodIdentityAndPrioritizeExactUpgrades();
    TestMeshJobPayloadUsesLodAccessoryPolicy();
    TestSingleChunkUsesSingleJobAndNearestFirst();
    TestMeshBatchRespectsFreeSlots();
    TestFullQueueLeavesDirtyChunkForLater();
    TestReusedLowSlotsDoNotStarveOlderJobs();
    TestPriorityMeshJobsBypassBackgroundWork();
    TestSimulationKeepsDirtySectionsOffMeshQueues();
    TestPriorityEditSupersedesInFlightSnapshot();
    TestPriorityEditFallsBackWhenBackgroundQueueIsSaturated();
    TestSectionPipelineReportsMeshWaitStage();
    TestFullGenerationQueueDoesNotFallBackToMainThread();
    TestBudgetAndInvalidSlotCleanup();
    TestEditDuringFlightKeepsSectionDirty();
    TestStaleJobDiscardedAfterChunkReload();
    TestStaleMeshJobDiscardedAfterSurfaceKeyChanges();
    TestWaterMeshUsesSnapshottedNeighborBoundary();
    TestSparseWaterBoundariesPreserveUnknownSections();
    TestSparseSignedSectionStorage();
    TestMaterializedAirDiffersFromMissingSection();
    TestSectionGenerationJobsStageAndValidateResults();
    TestNearbySectionSchedulingPrioritizesPlayerSection();
    TestNearbySectionSchedulingUsesRenderDistance();
    TestNonEmptySectionsMaterialize();
    TestSavedEditForcesSectionMaterialization();
    TestExpandedBlockEditInstallationIsTransactional();
    TestNegativeSectionPruningKeepsVerticalWindow();
    TestNegativeSectionPruningPreservesRuntimeState();
    TestDistantSectionJobsReleaseQueueCapacity();
    TestSectionLifecycleHooksPermitFluidRuntimePruning();
    TestWrappedBlockEditUsesCanonicalIdentity();
    TestSurfaceChunkAliasesUseOneCanonicalIdentity();
    TestPolarChunkNeighborsBecomeDirty();
    TestCanonicalChunkIdentityStatsDetectAliases();
    TestStreamingRejectsInvalidCoordinates();
    TestPreloadSpeedAndDistanceLimits();
    TestSphericalSeamUsesShortestStreamingOffset();
    TestRunningPreloadJobKeepsStableClassification();
    TestRunningPreloadMeshKeepsStableClassification();
    TestEvictedGeneratingColumnCancelsStaleJob();
    TestUploadedMeshSlotCanBeReused();
    TestCompletedPreloadColumnBecomesLoadedPreload();
    TestDiagonalPreloadReducesToAvailableCapacity();
    TestPredictivePreloadGeometry();
    TestPredictivePreloadPrioritizesCurrentWork();
    TestPredictivePreloadReversesQueuedJobs();
    TestPreloadDisabledAtFullCapacity();
    TestPreloadRejectsNonFiniteVelocity();
    TestPreloadJobsYieldToCurrentWork();
    TestWorkerPoolRunsJobsConcurrently();
    TestCubeCellUndoPreservesWater();
    TestCubeHarvestMovesExactlyOneItem();
    ChunksTestResetScheduler();
    puts("chunk streaming tests passed");
    return 0;
}
