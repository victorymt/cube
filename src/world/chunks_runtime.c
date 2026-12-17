#include "world/world_surface_snapshot.h"
#include "world/chunks_cube.h"
#include "world/surface_coverage.h"
#include "world/chunks_internal.h"
#include "world/surface_topology.h"
#include "world/surface_contract.h"

MeshJob meshJobs[MAX_MESH_JOBS];
static uint64_t nextMeshQueueSequence = 0u;

typedef struct MeshCandidate {
    int chunkIndex;
    int sectionIndex;
    int horizontalDistance;
    int verticalDistance;
} MeshCandidate;

static bool MeshCandidateBefore(const MeshCandidate *candidate,
                                const MeshCandidate *selected)
{
    return candidate->horizontalDistance < selected->horizontalDistance ||
           (candidate->horizontalDistance == selected->horizontalDistance &&
            candidate->verticalDistance < selected->verticalDistance);
}

static bool MeshCandidateInsert(MeshCandidate *candidates, int *count,
                                int limit, MeshCandidate candidate)
{
    if (!candidates || !count || limit <= 0 || *count < 0 || *count > limit) {
        return false;
    }
    int insert = *count;
    for (int selected = 0; selected < *count; selected++) {
        if (MeshCandidateBefore(&candidate, &candidates[selected])) {
            insert = selected;
            break;
        }
    }
    if (insert >= limit) return false;
    int last = *count < limit ? *count : limit - 1;
    for (int selected = last; selected > insert; selected--) {
        candidates[selected] = candidates[selected - 1];
    }
    candidates[insert] = candidate;
    if (*count < limit) (*count)++;
    return true;
}

void UpdateQueuePeaksLocked(void)
{
    uint64_t generation = 0;
    uint64_t mesh = 0;
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        if (chunkGenJobs[i].inUse && !chunkGenJobs[i].done) generation++;
    }
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        if (meshJobs[i].inUse && !meshJobs[i].done) mesh++;
    }
    if (generation > streamingStats.generationQueuePeak) {
        streamingStats.generationQueuePeak = generation;
    }
    if (mesh > streamingStats.meshQueuePeak) streamingStats.meshQueuePeak = mesh;
    uint64_t snapshotBytes = 0;
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        if (meshJobs[i].inUse) {
            snapshotBytes += sizeof(meshJobs[i].blocks) +
                             sizeof(meshJobs[i].waterVolumes) +
                             sizeof(meshJobs[i].boundary);
        }
    }
    streamingStats.pendingMeshSnapshotBytes = snapshotBytes;
    if (snapshotBytes > streamingStats.pendingMeshSnapshotBytesPeak) {
        streamingStats.pendingMeshSnapshotBytesPeak = snapshotBytes;
    }
}

bool HasPendingMeshJob(void)
{
    return ChunkTaskQueueHasPending(&meshTaskQueue);
}

bool HasPendingPriorityMeshJob(void)
{
    for (int lane = 0; lane < CHUNK_TASK_QUEUE_LANES; lane++) {
        const ChunkTaskDeque *deque = &meshTaskQueue.lanes[lane];
        for (int offset = 0; offset < deque->used; offset++) {
            int index = (deque->head + offset) % CHUNK_TASK_QUEUE_CAPACITY;
            const ChunkTaskQueueEntry *entry = &deque->entries[index];
            if (!entry->valid || entry->slotIndex < 0 ||
                entry->slotIndex >= MAX_MESH_JOBS) continue;
            const MeshJob *job = &meshJobs[entry->slotIndex];
            if (job->inUse && !job->running && !job->done &&
                job->priority && job->queueSequence == entry->sequence) {
                return true;
            }
        }
    }
    return false;
}

int MeshQueueLane(const MeshJob *job)
{
    if (!job) return 3;
    if (job->priority) return job->lod == CHUNK_LOD_EXACT ? 0 : 2;
    if (job->preload) return 3;
    return job->lod == CHUNK_LOD_EXACT ? 1 : 2;
}

static MeshJob *TakePendingMeshJobInternal(void)
{
    int slotIndex = -1;
    uint64_t sequence = 0u;
    while (ChunkTaskQueuePop(&meshTaskQueue, &slotIndex, &sequence)) {
        if (slotIndex < 0 || slotIndex >= MAX_MESH_JOBS) continue;
        MeshJob *job = &meshJobs[slotIndex];
        if (!job->inUse || job->running || job->done ||
            job->queueSequence != sequence) continue;
        job->queued = false;
        return job;
    }
    return NULL;
}

MeshJob *TakePendingMeshJob(void)
{
    return TakePendingMeshJobInternal();
}

MeshJob *NextPendingMeshJob(void)
{
    int slotIndex = -1;
    uint64_t sequence = 0u;
    while (ChunkTaskQueuePeek(&meshTaskQueue, &slotIndex, &sequence)) {
        if (slotIndex >= 0 && slotIndex < MAX_MESH_JOBS) {
            MeshJob *job = &meshJobs[slotIndex];
            if (job->inUse && !job->running && !job->done &&
                job->queueSequence == sequence) {
                return job;
            }
        }
        if (!ChunkTaskQueuePop(&meshTaskQueue, &slotIndex, &sequence)) break;
    }
    return NULL;
}

static MeshJob *FindPendingMeshJobForStamp(int slotIndex, int sectionY,
                                           uint32_t sectionStamp,
                                           ChunkLodLevel lod)
{
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        if (meshJobs[i].inUse && meshJobs[i].slotIndex == slotIndex &&
            meshJobs[i].sectionY == sectionY &&
            meshJobs[i].sectionStamp == sectionStamp &&
            meshJobs[i].lod == lod) return &meshJobs[i];
    }
    return NULL;
}

static bool FindPendingMeshJob(int slotIndex, int sectionY)
{
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        if (meshJobs[i].inUse && meshJobs[i].slotIndex == slotIndex &&
            meshJobs[i].sectionY == sectionY) return true;
    }
    return false;
}

static MeshJob *TakeCompletedMeshJobLocked(void)
{
    int slotIndex = -1;
    uint64_t sequence = 0u;
    while (ChunkTaskQueuePop(&meshDoneQueue, &slotIndex, &sequence)) {
        if (slotIndex < 0 || slotIndex >= MAX_MESH_JOBS) continue;
        MeshJob *job = &meshJobs[slotIndex];
        if (!job->inUse || !job->done ||
            job->queueSequence != sequence) continue;
        job->completionQueued = false;
        job->running = true;
        return job;
    }
    return NULL;
}

static bool ChunkSectionHasFluidRuntimeState(const ChunkSection *section)
{
    return section && (section->waterVolumes || section->fluidQueuedBits ||
                       section->fluidDeferredBits || section->fluidFlow ||
                       section->fluidDirty);
}

static bool ChunkSectionHasInFlightWork(
    int slotIndex, uint32_t chunkGeneration, int sectionY)
{
    bool pending = false;
    pthread_mutex_lock(&genMutex);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        const ChunkGenJob *job = &chunkGenJobs[i];
        if (job->inUse && job->scope == CHUNK_GEN_SCOPE_SECTION &&
            job->slotIndex == slotIndex &&
            job->chunkGeneration == chunkGeneration &&
            job->sectionY == sectionY) {
            pending = true;
            break;
        }
    }
    if (!pending) pending = FindPendingMeshJob(slotIndex, sectionY);
    pthread_mutex_unlock(&genMutex);
    return pending;
}

int PruneDistantNegativeTerrainSections(int playerSectionY)
{
    if (WorldCurrentSurfaceContext().kind == WORLD_SURFACE_NONE) return 0;

    int pruned = 0;
    for (int slotIndex = 0; slotIndex < MAX_ACTIVE_CHUNKS; slotIndex++) {
        Chunk *chunk = &chunks[slotIndex];
        if (!chunk->loaded) continue;

        int sectionIndex = 0;
        while (sectionIndex < chunk->sectionCount) {
            ChunkSection *section = chunk->sections[sectionIndex];
            int sectionY = section->sectionY;
            if (sectionY >= 0) break;
            if (!NegativeTerrainSectionOutsideWindow(
                    sectionY, playerSectionY)) {
                sectionIndex++;
                continue;
            }
            if (ChunkSectionHasInFlightWork(
                    slotIndex, chunk->generation, sectionY)) {
                sectionIndex++;
                continue;
            }
            if (ChunkSectionHasFluidRuntimeState(section) &&
                !WorldPrepareChunkSectionUnload(chunk, sectionY)) {
                sectionIndex++;
                continue;
            }
            if (ChunkRemoveTerrainSection(chunk, sectionY)) {
                pruned++;
                continue;
            }
            sectionIndex++;
        }
    }
    return pruned;
}

void LocalizeChunkMeshData(Mesh *mesh, int chunkX, int chunkZ)
{
    if (!mesh || !mesh->vertices || mesh->vertexCount <= 0) return;
    float originX = (float)(chunkX * CHUNK_SIZE);
    float originZ = (float)(chunkZ * CHUNK_SIZE);
    for (int vertex = 0; vertex < mesh->vertexCount; vertex++) {
        mesh->vertices[vertex * 3 + 0] -= originX;
        mesh->vertices[vertex * 3 + 2] -= originZ;
    }
}

void LocalizeChunkFloraInstances(FloraVisualInstance *instances, int count,
                                 int chunkX, int chunkZ)
{
    if (!instances || count <= 0) return;
    float originX = (float)(chunkX * CHUNK_SIZE);
    float originZ = (float)(chunkZ * CHUNK_SIZE);
    for (int index = 0; index < count; index++) {
        instances[index].anchor.x -= originX;
        instances[index].anchor.z -= originZ;
    }
}

static Vector3 CurveSurfacePoint(const SurfaceFrame *anchorFrame,
                                 uint32_t bodyId, float mapX, float localY,
                                 float mapZ, int radialBase)
{
    SurfaceFrame vertexFrame = SurfaceFrameAtMapCoordinates(
        bodyId,
        mapX, mapZ, radialBase);
    return SurfaceFrameTransformPoint(&vertexFrame, anchorFrame, (Vector3){0, localY, 0});
}

void CurveChunkMeshData(Mesh *mesh, int chunkX, int chunkZ, int sectionY,
                        uint32_t bodyId, int mapOriginX, int mapOriginZ)
{
    if (!mesh || !mesh->vertices || mesh->vertexCount <= 0) return;
    int radialBase = sectionY * SURFACE_SECTION_HEIGHT;
    float anchorX = (float)(mapOriginX + chunkX * CHUNK_SIZE);
    float anchorZ = (float)(mapOriginZ + chunkZ * CHUNK_SIZE);
    SurfaceFrame anchorFrame = SurfaceFrameAtMapCoordinates(
        bodyId, anchorX, anchorZ, radialBase);
    for (int vertex = 0; vertex < mesh->vertexCount; vertex++) {
        float mapX = (float)mapOriginX + mesh->vertices[vertex * 3 + 0];
        float localY = mesh->vertices[vertex * 3 + 1];
        float mapZ = (float)mapOriginZ + mesh->vertices[vertex * 3 + 2];
        Vector3 curved = CurveSurfacePoint(
            &anchorFrame, bodyId, mapX, localY, mapZ, radialBase);
        mesh->vertices[vertex * 3 + 0] = curved.x;
        mesh->vertices[vertex * 3 + 1] = curved.y;
        mesh->vertices[vertex * 3 + 2] = curved.z;

        if (mesh->normals) {
            SurfaceFrame vertexFrame = SurfaceFrameAtMapCoordinates(
                bodyId, mapX, mapZ, radialBase);
            Vector3 source = {
                mesh->normals[vertex * 3 + 0],
                mesh->normals[vertex * 3 + 1],
                mesh->normals[vertex * 3 + 2]
            };
            Vector3 planet = Vector3Add(
                Vector3Scale(vertexFrame.east, source.x),
                Vector3Scale(vertexFrame.up, source.y));
            planet = Vector3Add(
                planet, Vector3Scale(vertexFrame.north, source.z));
            Vector3 normal = {
                Vector3DotProduct(planet, anchorFrame.east),
                Vector3DotProduct(planet, anchorFrame.up),
                Vector3DotProduct(planet, anchorFrame.north)
            };
            normal = Vector3Normalize(normal);
            mesh->normals[vertex * 3 + 0] = normal.x;
            mesh->normals[vertex * 3 + 1] = normal.y;
            mesh->normals[vertex * 3 + 2] = normal.z;
        }
    }
}

void CurveChunkFloraInstances(
    FloraVisualInstance *instances, int count, int chunkX, int chunkZ,
    int sectionY, uint32_t bodyId, int mapOriginX, int mapOriginZ)
{
    if (!instances || count <= 0) return;
    int radialBase = sectionY * SURFACE_SECTION_HEIGHT;
    float localAnchorX = (float)(chunkX * CHUNK_SIZE);
    float localAnchorZ = (float)(chunkZ * CHUNK_SIZE);
    float mapAnchorX = (float)mapOriginX + localAnchorX;
    float mapAnchorZ = (float)mapOriginZ + localAnchorZ;
    SurfaceFrame anchorFrame = SurfaceFrameAtMapCoordinates(
        bodyId, mapAnchorX, mapAnchorZ, radialBase);
    for (int index = 0; index < count; index++) {
        float mapX = (float)mapOriginX + instances[index].anchor.x;
        float mapZ = (float)mapOriginZ + instances[index].anchor.z;
        instances[index].anchor = CurveSurfacePoint(
            &anchorFrame, bodyId, mapX, instances[index].anchor.y, mapZ,
            radialBase);
    }
}

static bool CubeShellContains(const Chunk *chunk, int sectionY)
{
    for (int i = 0; i < chunk->cubeShellCount; ++i) {
        if (chunk->cubeShellYs[i] == sectionY) return true;
        if (chunk->cubeShellYs[i] > sectionY) break;
    }
    return false;
}

static bool OutsideCubeWindow(int sectionY, int playerSectionY)
{
    return sectionY < playerSectionY - CUBE_SECTION_RETAIN_RADIUS ||
           sectionY > playerSectionY + CUBE_SECTION_RETAIN_RADIUS;
}

static int CancelSectionJobs(int playerSectionY, bool cube)
{
    int canceled = 0;
    pthread_mutex_lock(&genMutex);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        ChunkGenJob *job = &chunkGenJobs[i];
        if (!job->inUse || job->running ||
            job->scope != CHUNK_GEN_SCOPE_SECTION ||
            (cube ? !job->cubeGrid || !OutsideCubeWindow(job->sectionY, playerSectionY)
                  : !NegativeTerrainSectionOutsideWindow(job->sectionY, playerSectionY))) {
            continue;
        }
        ChunkTaskQueueRemove(&generationTaskQueue, i, job->queueSequence);
        ChunkTaskQueueRemove(&generationDoneQueue, i, job->queueSequence);
        ReleaseChunkGenJob(job);
        *job = (ChunkGenJob){ 0 };
        streamingStats.generationCanceled++;
        canceled++;
    }
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        MeshJob *job = &meshJobs[i];
        if (!job->inUse || job->running ||
            (cube ? !job->cubeGrid || !OutsideCubeWindow(job->sectionY, playerSectionY)
                  : !NegativeTerrainSectionOutsideWindow(job->sectionY, playerSectionY))) {
            continue;
        }
        if (cube && job->slotIndex >= 0 && job->slotIndex < MAX_ACTIVE_CHUNKS &&
            chunks[job->slotIndex].generation == job->chunkGeneration &&
            CubeShellContains(&chunks[job->slotIndex], job->sectionY)) continue;
        ChunkTaskQueueRemove(&meshTaskQueue, i, job->queueSequence);
        ChunkTaskQueueRemove(&meshDoneQueue, i, job->queueSequence);
        FreeMeshJobUploads(job);
        FreeMeshData(&job->mesh);
        FreeMeshData(&job->waterMesh);
        FreeMeshData(&job->floraMesh);
        FreeMeshData(&job->lodFloraMesh);
        free(job->floraInstances);
        *job = (MeshJob){ 0 };
        streamingStats.meshCanceled++;
        canceled++;
    }
    UpdateQueuePeaksLocked();
    pthread_mutex_unlock(&genMutex);
    return canceled;
}

int CancelDistantNegativeSectionJobs(int playerSectionY)
{
    if (WorldCurrentSurfaceContext().kind == WORLD_SURFACE_NONE) return 0;
    return CancelSectionJobs(playerSectionY, false);
}

void PruneCubeTerrainSections(int playerSectionY)
{
    CancelSectionJobs(playerSectionY, true);
    for (int slot = 0; slot < MAX_ACTIVE_CHUNKS; ++slot) {
        Chunk *chunk = &chunks[slot];
        if (!chunk->cubeGrid || !chunk->loaded ||
            chunk->resolvedTerrainSectionCount <= chunk->cubeShellCount) continue;
        // Walk backwards so removal preserves every remaining index. Air-only
        // results need eviction as well, especially during a long ascent.
        for (int i = chunk->resolvedTerrainSectionCount - 1; i >= 0; --i) {
            int y = chunk->resolvedTerrainSectionYs[i];
            if (!OutsideCubeWindow(y, playerSectionY) || CubeShellContains(chunk, y) ||
                ChunkSectionHasInFlightWork(slot, chunk->generation, y)) continue;
            ChunkSection *section = ChunkGetSection(chunk, y, false);
            if (!section) {
                ChunkForgetTerrainSectionResolved(chunk, y);
                MarkGeneratedSectionAndNeighborsDirty(chunk, y);
                continue;
            }
            if (ChunkSectionHasFluidRuntimeState(section) &&
                !WorldPrepareChunkSectionUnload(chunk, y)) continue;
            ChunkRemoveTerrainSection(chunk, y);
        }
    }
}

static bool UploadMeshJob(MeshJob *job)
{
    Chunk *chunk = NULL;
    ChunkSection *section = NULL;
    bool targetValid = false;
    bool snapshotCurrent = false;
    bool lodValid = job && job->lod >= CHUNK_LOD_EXACT &&
                    job->lod < CHUNK_LOD_COUNT;
    if (job && job->slotIndex >= 0 && job->slotIndex < MAX_ACTIVE_CHUNKS) {
        chunk = &chunks[job->slotIndex];
        section = ChunkGetSection(chunk, job->sectionY, false);
        targetValid = lodValid && chunk->loaded && chunk->cx == job->cx &&
                      chunk->cz == job->cz &&
                      chunk->generation == job->chunkGeneration &&
                      ChunkLodSanitize(chunk->targetLod) == job->lod &&
                      chunk->spherical == job->spherical &&
                      chunk->cubeGrid == job->cubeGrid &&
                      (job->cubeGrid ?
                          (SurfaceCubeChunkKeyEqual(chunk->cubeKey, job->cubeKey) &&
                           chunk->cubeWorldGeneration == job->cubeWorldGeneration &&
                           job->cubeWorldGeneration == WorldCurrentGeneration()) :
                          (!job->spherical || SurfaceChunkKeyEqual(
                              chunk->surfaceKey, job->surfaceKey))) &&
                      section != NULL;
        snapshotCurrent = targetValid &&
                          section->dirtyStamp == job->sectionStamp;
    }

    if (job && snapshotCurrent) {
        if (job->lod == CHUNK_LOD_EXACT) {
            section->strideModel = ReplaceChunkModel(
                &section->model, &section->hasModel,
                &job->mesh, job->hasMesh, false, &job->solidUpload, true);
            section->exactModelReady = true;
            section->exactModelStamp = job->sectionStamp;
            section->buriedEdges = job->buriedEdges;
        } else {
            section->strideLodModel = ReplaceChunkModel(
                &section->lodModel, &section->hasLodModel,
                &job->mesh, job->hasMesh, false, &job->solidUpload, false);
            section->lodModelReady = true;
            section->lodModelStamp = job->sectionStamp;
            section->lodModelLevel = job->lod;
        }
        if (job->lod == CHUNK_LOD_EXACT) {
            section->strideWater = ReplaceChunkModel(
                &section->waterModel, &section->hasWaterModel,
                &job->waterMesh, job->hasWaterMesh, false, &job->waterUpload, false);
            section->strideFlora = ReplaceChunkModel(
                &section->floraModel, &section->hasFloraModel,
                &job->floraMesh, job->hasFloraMesh, true, &job->floraUpload, false);
            InitializeFloraTargets(section, job->floraInstances,
                                   job->floraInstanceCount);
            section->floraVisualScale = 1.0f;
        } else {
            section->strideLodWater = ReplaceChunkModel(
                &section->lodWaterModel, &section->hasLodWaterModel,
                &job->waterMesh, job->hasWaterMesh, false, &job->waterUpload, false);
            section->strideLodFlora = ReplaceChunkModel(
                &section->lodFloraModel, &section->hasLodFloraModel,
                &job->lodFloraMesh, job->hasLodFloraMesh, false, &job->floraUpload, false);
            section->lodFloraModelReady = true;
            section->lodFloraModelStamp = job->sectionStamp;
            section->lodFloraModelLevel = job->lod;
        }
    } else if (job) {
        FreeMeshData(&job->mesh);
        FreeMeshData(&job->waterMesh);
        FreeMeshData(&job->floraMesh);
        FreeMeshData(&job->lodFloraMesh);
    }

    if (job) {
        FreeMeshJobUploads(job);
        free(job->floraInstances);
        job->floraInstances = NULL;
        job->floraInstanceCount = 0;
    }

    pthread_mutex_lock(&genMutex);
    if (job) {
        job->running = false;
        job->inUse = false;
    }
    bool pending = job && snapshotCurrent && FindPendingMeshJobForStamp(
        job->slotIndex, job->sectionY, section->dirtyStamp, job->lod);
    if (job && !snapshotCurrent) streamingStats.meshCanceled++;
    pthread_mutex_unlock(&genMutex);
    if (snapshotCurrent && !pending) {
        section->dirty = false;
        section->dirtySinceMs = 0.0;
        ChunkRefreshActiveLod(chunk);
    }
    return snapshotCurrent;
}

static void PrepareMeshJob(MeshJob *job, const Chunk *chunk,
                           const ChunkSection *section, ChunkLodLevel lod,
                           bool priority)
{
    CopyMeshJobCells(job, section);
    if (chunk->cubeGrid) CaptureCubeBoundary(&job->boundary, chunk->cubeKey, section->sectionY, lod);
    else CaptureSurfaceBoundary(
        &job->boundary, chunk->cx, chunk->cz, section->sectionY);
    if (lod == CHUNK_LOD_EXACT || chunk->cubeGrid) {
        job->floraStructureCount = chunk->floraStructureCount;
        if (job->floraStructureCount < 0) job->floraStructureCount = 0;
        if (job->floraStructureCount > MAX_CHUNK_FLORA_STRUCTURES) {
            job->floraStructureCount = MAX_CHUNK_FLORA_STRUCTURES;
        }
        memcpy(job->floraStructures, chunk->floraStructures,
               (size_t)job->floraStructureCount *
                   sizeof(FloraStructureInstance));
        job->nearbyCount = chunk->cubeGrid ? 0 : CollectNearbyTorchLights(
            chunk->cx * CHUNK_SIZE - (int)TORCH_LIGHT_RADIUS,
            chunk->cx * CHUNK_SIZE + CHUNK_SIZE - 1 +
                (int)TORCH_LIGHT_RADIUS,
            chunk->cz * CHUNK_SIZE - (int)TORCH_LIGHT_RADIUS,
            chunk->cz * CHUNK_SIZE + CHUNK_SIZE - 1 +
                (int)TORCH_LIGHT_RADIUS,
            job->nearbyIndices);
    } else {
        job->floraStructureCount = 0;
        job->nearbyCount = 0;
    }
    job->inUse = true;
    job->running = false;
    job->done = false;
    job->priority = priority;
    job->preload = chunk->preloaded;
    job->slotIndex = (int)(chunk - chunks);
    job->cx = chunk->cx;
    job->cz = chunk->cz;
    job->sectionY = section->sectionY;
    job->lod = lod;
    job->natureSeed = chunk->cubeGrid && WorldTerrainMode() == TERRAIN_VARIED ? WorldGetSeed() : 0;
    job->sectionStamp = section->dirtyStamp;
    job->chunkGeneration = chunk->generation;
    job->queueSequence = ++nextMeshQueueSequence;
    job->submittedAtMs = ChunkNowMs();
    job->startedAtMs = 0.0;
    job->completedAtMs = 0.0;
    job->cubeGrid = chunk->cubeGrid;
    job->cubeKey = chunk->cubeKey;
    job->cubeWorldGeneration = chunk->cubeWorldGeneration;
    job->spherical = chunk->spherical;
    job->surfaceAddress = chunk->surfaceAddress;
    job->surfaceKey = chunk->surfaceKey;
    job->surfaceMapOriginX = WorldSurfaceMapOriginX();
    job->surfaceMapOriginZ = WorldSurfaceMapOriginZ();
    job->mesh = (Mesh){ 0 };
    job->waterMesh = (Mesh){ 0 };
    job->floraMesh = (Mesh){ 0 };
    job->lodFloraMesh = (Mesh){ 0 };
    free(job->floraInstances);
    job->floraInstances = NULL;
    job->floraInstanceCount = 0;
    job->hasMesh = false;
    job->hasWaterMesh = false;
    job->hasFloraMesh = false;
    job->hasLodFloraMesh = false;
}

static bool SubmitMeshJob(Chunk *chunk, ChunkSection *section, bool priority)
{
    if (!chunk || !section) return false;
    if (genWorkerThreadsStarted == 0u) {
        ChunkDiagnosticsRecordReasonAt(
            "mesh_workers_unavailable", chunk->cx, section->sectionY, chunk->cz, true);
        return false;
    }

    pthread_mutex_lock(&genMutex);
    int slotIndex = (int)(chunk - chunks);
    ChunkLodLevel lod = ChunkLodSanitize(chunk->targetLod);
    bool exactUpgrade = lod == CHUNK_LOD_EXACT &&
                        ChunkLodSanitize(chunk->activeLod) !=
                            CHUNK_LOD_EXACT &&
                        !chunk->preloaded;
    MeshJob *current = FindPendingMeshJobForStamp(
        slotIndex, section->sectionY, section->dirtyStamp, lod);
    if (current) {
        if (priority || exactUpgrade) {
            current->priority = true;
            if (current->queued && !current->running && !current->done) {
                ChunkTaskQueueRemove(
                    &meshTaskQueue, (int)(current - meshJobs),
                    current->queueSequence);
                current->queued = ChunkTaskQueuePush(
                    &meshTaskQueue, MeshQueueLane(current),
                    (int)(current - meshJobs), current->queueSequence);
            }
            if (current->completionQueued && current->done) {
                ChunkTaskQueueRemove(
                    &meshDoneQueue, (int)(current - meshJobs),
                    current->queueSequence);
                current->completionQueued = ChunkTaskQueuePush(
                    &meshDoneQueue, MeshQueueLane(current),
                    (int)(current - meshJobs), current->queueSequence);
            }
        }
        current->preload = chunk->preloaded;
        ChunkDiagnosticsRecordReasonAtLocked(
            "mesh_pending", chunk->cx, section->sectionY, chunk->cz, true);
        pthread_cond_signal(&genCond);
        pthread_mutex_unlock(&genMutex);
        return true;
    }
    MeshJob *job = NULL;
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        if (!meshJobs[i].inUse) {
            job = &meshJobs[i];
            break;
        }
    }
    if (!job) {
        ChunkDiagnosticsRecordReasonAtLocked(
            "mesh_queue_full", chunk->cx, section->sectionY, chunk->cz, true);
        pthread_mutex_unlock(&genMutex);
        return false;
    }

    PrepareMeshJob(job, chunk, section, lod,
                   priority || exactUpgrade);
    job->queued = ChunkTaskQueuePush(
        &meshTaskQueue, MeshQueueLane(job), (int)(job - meshJobs),
        job->queueSequence);
    if (!job->queued) {
        *job = (MeshJob){ 0 };
        ChunkDiagnosticsRecordReasonAtLocked(
            "mesh_queue_full", chunk->cx, section->sectionY, chunk->cz, true);
        pthread_mutex_unlock(&genMutex);
        return false;
    }
    streamingStats.meshSubmitted++;
    streamingStats.meshSnapshotBytes += sizeof(job->blocks) +
                                        sizeof(job->waterVolumes) +
                                        sizeof(job->boundary);
    UpdateQueuePeaksLocked();
    ChunkDiagnosticsRecordReasonAtLocked(
        "mesh_pending", chunk->cx, section->sectionY, chunk->cz, true);
    pthread_cond_signal(&genCond);
    pthread_mutex_unlock(&genMutex);
    return true;
}

/* Soft limit for background uploads only. Saturated footprints need a
 * larger share of the frame to finish their longer queue of distant LODs. */
bool DeferCubeLodUpload(const MeshJob *job, const struct CubeCoverageStatus *coverage,
                       double spentMs)
{
    return coverage && job->cubeGrid && !job->priority && job->lod != CHUNK_LOD_EXACT &&
           spentMs >= (coverage->saturated ? 0.140 : 0.065);
}

static struct {
    SurfaceCubeChunkKey key;
    uint64_t world;
    uint32_t incarnation;
    int sectionY, frames;
    bool held;
} uploadDelay;

bool ChunksDebugDelayUpload(Chunk *chunk, int frames)
{
    uploadDelay.frames = 0;
    uploadDelay.held = false;
    if (!chunk || frames <= 0) return false;
    for (int i = chunk->sectionCount - 1; i >= 0; i--) {
        ChunkSection *section = chunk->sections[i];
        if (!section->hasModel && !section->hasWaterModel && !section->hasFloraModel) continue;
        uploadDelay.key = chunk->cubeKey;
        uploadDelay.world = chunk->cubeWorldGeneration;
        uploadDelay.incarnation = chunk->generation;
        uploadDelay.sectionY = section->sectionY;
        uploadDelay.frames = frames;
        MarkSectionDirty(section);
        return true;
    }
    return false;
}

bool ChunksDebugUploadHeld(SurfaceCubeChunkKey key)
{
    return uploadDelay.held && SurfaceCubeChunkKeyEqual(key, uploadDelay.key);
}

void ProcessFinishedMeshJobs(double uploadBudgetMs)
{
    if (ChunksSimulationOnly()) return;
    MeshJob *held = NULL;
    uploadDelay.held = false;
    int uploaded = 0;
    double startedMs = ChunkNowMs();
    if (!isfinite(uploadBudgetMs) || uploadBudgetMs < 0.0) {
        uploadBudgetMs = 0.0;
    }
    CubeCoverageStatus coverage;
    const CubeCoverageStatus *footprint = ChunksLastCubeCoverage(&coverage) ? &coverage : NULL;
    double spentMs = 0;
    while (uploaded < MAX_MESH_REBUILDS_PER_FRAME) {
        pthread_mutex_lock(&genMutex);
        MeshJob *job = TakeCompletedMeshJobLocked();
        if (!job) {
            pthread_mutex_unlock(&genMutex);
            break;
        }
        // Keep just this completion aside until the end of the pass. Requeueing
        // immediately would starve other uploads in the same priority lane.
        if (!held && uploadDelay.frames > 0 && job->cubeGrid && job->lod == CHUNK_LOD_EXACT &&
            job->cubeWorldGeneration == uploadDelay.world && job->chunkGeneration == uploadDelay.incarnation &&
            job->sectionY == uploadDelay.sectionY && SurfaceCubeChunkKeyEqual(job->cubeKey, uploadDelay.key)) {
            held = job;
            pthread_mutex_unlock(&genMutex);
            continue;
        }
        bool deferCoarse = DeferCubeLodUpload(job, footprint, spentMs);
        if (uploaded > 0 && (deferCoarse || ChunkNowMs() - startedMs >= uploadBudgetMs)) {
            streamingStats.uploadBudgetDeferrals++;
            ChunkDiagnosticsRecordReasonAtLocked(
                "upload_budget_exhausted", job->cx, job->sectionY, job->cz, true);
            job->running = false;
            if (ChunkTaskQueuePush(&meshDoneQueue, MeshQueueLane(job),
                                   (int)(job - meshJobs),
                                   job->queueSequence)) {
                job->completionQueued = true;
            }
            pthread_mutex_unlock(&genMutex);
            break;
        }
        pthread_mutex_unlock(&genMutex);
        double uploadStartedMs = ChunkNowMs();
        int eventCx = job->cx, eventCz = job->cz, eventSectionY = job->sectionY;
        bool uploadedJob = UploadMeshJob(job);
        double uploadElapsedMs = ChunkNowMs() - uploadStartedMs;
        pthread_mutex_lock(&genMutex);
        if (uploadedJob) streamingStats.uploadedMeshes++;
        else ChunkDiagnosticsRecordReasonAtLocked(
            "mesh_upload_failed", eventCx, eventSectionY, eventCz, true);
        spentMs += uploadElapsedMs;
        streamingStats.uploadCpuMs += uploadElapsedMs;
        if (uploadElapsedMs > streamingStats.maxUploadCpuMs) {
            streamingStats.maxUploadCpuMs = uploadElapsedMs;
        }
        pthread_mutex_unlock(&genMutex);
        uploaded++;
    }
    if (held) {
        pthread_mutex_lock(&genMutex);
        held->running = false;
        held->completionQueued = ChunkTaskQueuePush(&meshDoneQueue, MeshQueueLane(held),
            (int)(held - meshJobs), held->queueSequence);
        uploadDelay.held = held->completionQueued;
        pthread_mutex_unlock(&genMutex);
        if (!uploadDelay.held) UploadMeshJob(held);
        uploadDelay.frames--;
    }
}

void RebuildDirtyChunkMeshes(Vector3 focusPosition)
{
    if (ChunksSimulationOnly()) return;
    int submitted = 0;
    int focusCx = 0, focusCz = 0, localX = 0, localZ = 0;
    WorldToChunkLocal((int)floorf(focusPosition.x), (int)floorf(focusPosition.z),
                      &focusCx, &focusCz, &localX, &localZ);

    MeshCandidate candidates[MAX_MESH_REBUILDS_PER_FRAME] = { 0 };
    int candidateCount = 0;
    int focusSectionY = FloorDivInt((int)floorf(focusPosition.y), SURFACE_SECTION_HEIGHT);
    /* Match worker intake to the bounded upload batch. Without workers the
     * main thread also builds each mesh, so keep the smaller fallback. */
    int submissionLimit = genWorkerThreadsStarted ? MAX_MESH_REBUILDS_PER_FRAME
                                                 : MAX_SYNC_MESH_REBUILDS_PER_FRAME;
    MeshPendingLookup pending = { 0 };
    if (genWorkerThreadsStarted != 0u) {
        int availableSlots = 0;
        pthread_mutex_lock(&genMutex);
        for (int index = 0; index < MAX_MESH_JOBS; index++) {
            if (!meshJobs[index].inUse) availableSlots++;
            else MeshPendingLookupVisit(
                &pending, meshJobs[index].slotIndex,
                meshJobs[index].sectionY, meshJobs[index].lod, true);
        }
        pthread_mutex_unlock(&genMutex);
        if (availableSlots < submissionLimit) {
            submissionLimit = availableSlots;
            if (availableSlots == 0) {
                /* Observation, not a refusal: this frame simply found no free
                 * slot and will try again next frame. Counting it here made
                 * `mesh_queue_full` grow with the frame rate. */
                ChunkDiagnosticsNoteReason("mesh_queue_full");
            }
        }
    }
    if (submissionLimit <= 0) return;
    static int scanCursor = 0; int scanStart = scanCursor, scanned = 0, visitedSections = 0; bool scanBudgetHit = false;
    double scanStartedMs = ChunkThreadCpuNowMs();
    for (; scanned < MAX_ACTIVE_CHUNKS; scanned++) {
        if (scanned > 0 && (scanned & 7) == 0 && ChunkThreadCpuNowMs() - scanStartedMs >= 2.0) break;
        int i = (scanStart + scanned) % MAX_ACTIVE_CHUNKS;
        if (!chunks[i].loaded) continue;
        int distance = ChunkGridDistanceFrom(&chunks[i], focusCx, focusCz);
        for (int sectionIndex = 0; sectionIndex < chunks[i].sectionCount; sectionIndex++) {
            if ((visitedSections++ & 7) == 0 && ChunkThreadCpuNowMs() - scanStartedMs >= 1.5) { scanBudgetHit = true; break; }
            ChunkSection *section = chunks[i].sections[sectionIndex];
            if (!section->dirty || MeshPendingLookupVisit(
                    &pending, i, section->sectionY,
                    ChunkLodSanitize(chunks[i].targetLod), false)) {
                continue;
            }
            int verticalDistance = abs(section->sectionY - focusSectionY);
            MeshCandidate candidate = {
                .chunkIndex = i,
                .sectionIndex = sectionIndex,
                .horizontalDistance = distance,
                .verticalDistance = verticalDistance
            };
            MeshCandidateInsert(candidates, &candidateCount,
                                submissionLimit, candidate);
        }
        if (scanBudgetHit) { scanned++; break; }
    }
    scanCursor = (scanStart + scanned) % MAX_ACTIVE_CHUNKS;
    double submitStartedMs = ChunkThreadCpuNowMs(); while (submitted < candidateCount) {
        int chunkIndex = candidates[submitted].chunkIndex;
        ChunkSection *section = chunks[chunkIndex].sections[
            candidates[submitted].sectionIndex];

        if (genWorkerThreadsStarted == 0u) {
            ChunkDiagnosticsRecordReason("mesh_workers_unavailable");
            double startedMs = ChunkNowMs();
            RebuildChunkSectionMeshSync(&chunks[chunkIndex], section);
            double elapsedMs = ChunkNowMs() - startedMs;
            pthread_mutex_lock(&genMutex);
            streamingStats.syncRebuilds++;
            streamingStats.meshCpuMs += elapsedMs;
            pthread_mutex_unlock(&genMutex);
            submitted++;
            continue;
        }

        if (!SubmitMeshJob(&chunks[chunkIndex], section, false)) break;
        submitted++;
        if (ChunkThreadCpuNowMs() - submitStartedMs >= 4.0) break;
    }
}

bool ChunksRebuildDirtySectionMesh(Chunk *chunk, ChunkSection *section)
{
    if (ChunksSimulationOnly() || !chunk || !section || !section->dirty) return false;
    bool queueSaturated = genWorkerThreadsStarted != 0u &&
                          GetPendingMeshJobCount() >= MAX_MESH_JOBS - 1;
    if (genWorkerThreadsStarted != 0u && !queueSaturated &&
        SubmitMeshJob(chunk, section, true)) return true;

    if (genWorkerThreadsStarted == 0u) {
        ChunkDiagnosticsRecordReason("mesh_workers_unavailable");
    } else if (queueSaturated) {
        /* A policy fallback, not a refusal: no submission was attempted, the
         * work is done synchronously instead and counted in `syncRebuilds`.
         * SubmitMeshJob() is what increments `meshQueueFullEvents`, and only
         * when it actually has to turn a request down. */
        ChunkDiagnosticsNoteReason("mesh_queue_full");
    }
    double startedMs = ChunkNowMs();
    RebuildChunkSectionMeshSync(chunk, section);
    double elapsedMs = ChunkNowMs() - startedMs;
    pthread_mutex_lock(&genMutex);
    streamingStats.syncRebuilds++;
    streamingStats.meshCpuMs += elapsedMs;
    pthread_mutex_unlock(&genMutex);
    return true;
}

bool ChunkWithinDrawDistance(const Chunk *chunk, Vector3 cameraPosition, int effectiveRenderDistance)
{
    if (!chunk) return false;
    if (!ChunkWithinCoverageAdmission(chunk)) return false;
    double minimumDistance;
    int distanceChunks;
    if (!ChunkPhysicalDistanceFromFocus(chunk, cameraPosition,
                                        &minimumDistance, &distanceChunks))
        return false;
    if (chunk->cubeGrid)
        return minimumDistance <=
            effectiveRenderDistance * (double)CHUNK_SIZE + 1e-7;
    return distanceChunks <= effectiveRenderDistance;
}

bool ChunkWithinCoverageAdmission(const Chunk *chunk)
{
    if (!chunk) return false;
    if (WorldIsSurfaceActive()) {
        bool cubeTopology = SurfaceContractSupportsPhysicalCoverage(
            WorldCurrentSurfaceContract());
        if (chunk->cubeGrid != cubeTopology) return false;
    }
    if (!chunk->cubeGrid) return true;
    return ChunksCubeCoverageContains(chunk->cubeKey);
}

static bool SphereInFrustumWithAspect(const Camera3D *camera, Vector3 center,
                                      float radius, float aspect)
{
    if (!camera || !isfinite(radius) || radius < 0.0f ||
        !isfinite(aspect) || aspect <= 0.0f) {
        return false;
    }
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera->target, camera->position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera->up));
    Vector3 up = Vector3Normalize(Vector3CrossProduct(right, forward));
    Vector3 toCenter = Vector3Subtract(center, camera->position);

    float depth = Vector3DotProduct(toCenter, forward);
    if (depth + radius < CAMERA_NEAR_CULL_DISTANCE) return false;

    float visibleDepth = fmaxf(depth, CAMERA_NEAR_CULL_DISTANCE);
    float verticalTan = tanf(camera->fovy * DEG2RAD * 0.5f);
    float horizontalTan = verticalTan * aspect;
    float horizontalOffset = fabsf(Vector3DotProduct(toCenter, right));
    float verticalOffset = fabsf(Vector3DotProduct(toCenter, up));
    // The side-plane equations are not normalized, so scale the sphere
    // radius by each plane normal's length before comparing distances.
    float horizontalRadius = radius * sqrtf(1.0f + horizontalTan * horizontalTan);
    float verticalRadius = radius * sqrtf(1.0f + verticalTan * verticalTan);

    return horizontalOffset <= visibleDepth * horizontalTan + horizontalRadius &&
           verticalOffset <= visibleDepth * verticalTan + verticalRadius;
}

bool SphereInFrustum(const Camera3D *camera, Vector3 center, float radius)
{
    int renderWidth = GetRenderWidth();
    int renderHeight = GetRenderHeight();
    if (renderWidth <= 0 || renderHeight <= 0) {
        renderWidth = GetScreenWidth();
        renderHeight = GetScreenHeight();
    }
    float aspect = renderWidth > 0 && renderHeight > 0
        ? (float)renderWidth / (float)renderHeight : 1.0f;
    return SphereInFrustumWithAspect(camera, center, radius, aspect);
}

bool ChunkIntersectsCameraView(const Chunk *chunk, const Camera3D *camera)
{
    if (!chunk || !camera) return false;
    for (int index = 0; index < chunk->sectionCount; index++) {
        if (ChunkSectionIntersectsCameraView(
                chunk, chunk->sections[index], camera)) return true;
    }
    return false;
}

bool ChunkSectionIntersectsCameraView(const Chunk *chunk,
                                      const ChunkSection *section,
                                      const Camera3D *camera)
{
    if (!chunk || !section || !camera) return false;
    float half = (float)SURFACE_SECTION_HEIGHT * 0.5f;
    Vector3 center = {
        (float)(chunk->cx * CHUNK_SIZE) + (float)CHUNK_SIZE * 0.5f,
        (float)(section->sectionY * SURFACE_SECTION_HEIGHT) + half,
        (float)(chunk->cz * CHUNK_SIZE) + (float)CHUNK_SIZE * 0.5f
    };
    return SphereInFrustum(camera, center, sqrtf(half * half * 3.0f));
}

void ChunksResetStreamingStats(void)
{
    pthread_mutex_lock(&genMutex);
    streamingStats = (ChunkStreamingStats){ 0 };
    ChunkDiagnosticsResetReasonLocked();
    UpdateQueuePeaksLocked();
    pthread_mutex_unlock(&genMutex);
}

ChunkStreamingStats ChunksGetStreamingStats(void)
{
    pthread_mutex_lock(&genMutex);
    UpdateQueuePeaksLocked();
    ChunkStreamingStats result = streamingStats;
    pthread_mutex_unlock(&genMutex);
    return result;
}

#ifdef CHUNKS_TESTING
bool ChunksTestSphereInFrustum(const Camera3D *camera, Vector3 center,
                               float radius, float aspect)
{
    return SphereInFrustumWithAspect(camera, center, radius, aspect);
}

void ChunksTestResetScheduler(void)
{
    pthread_mutex_lock(&genMutex);
    ChunkIndexReset();
    ChunkTaskQueueReset(&generationTaskQueue);
    ChunkTaskQueueReset(&generationDoneQueue);
    ChunkTaskQueueReset(&meshTaskQueue);
    ChunkTaskQueueReset(&meshDoneQueue);
    for (int i = 0; i < MAX_ACTIVE_CHUNKS; i++) {
        ChunkClearBlockStorage(&chunks[i]);
    }
    memset(chunks, 0, sizeof(chunks));
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        ReleaseChunkGenJob(&chunkGenJobs[i]);
    }
    memset(chunkGenJobs, 0, sizeof(chunkGenJobs));
    for (int i = 0; i < MAX_MESH_JOBS; i++) {
        FreeMeshJobUploads(&meshJobs[i]);
        FreeMeshData(&meshJobs[i].mesh);
        FreeMeshData(&meshJobs[i].waterMesh);
        FreeMeshData(&meshJobs[i].floraMesh);
        FreeMeshData(&meshJobs[i].lodFloraMesh);
        free(meshJobs[i].floraInstances);
    }
    memset(meshJobs, 0, sizeof(meshJobs));
    chunkStreamingFocus = (ChunkStreamingFocus){ 0 };
    chunkDiagnosticsCaptureSequence = 0u;
    ChunkDiagnosticsResetReasonLocked();
    nextMeshQueueSequence = 0u;
    ChunksResetLodState();
    ChunksResetCubeCoverage();
    streamingStats = (ChunkStreamingStats){ 0 };
    genWorkerThreadsConfigured = 1u;
    genWorkerThreadsStarted = 1u;
    genShutdown = false;
    genWorkerThreadsActive = 0u;
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestConfigureChunk(int slotIndex, int cx, int cz, bool loaded, bool dirty)
{
    assert(slotIndex >= 0 && slotIndex < MAX_ACTIVE_CHUNKS);
    ChunkIndexRemove(&chunks[slotIndex]);
    ChunkClearBlockStorage(&chunks[slotIndex]);
    chunks[slotIndex] = (Chunk){ 0 };
    chunks[slotIndex].cx = cx;
    chunks[slotIndex].cz = cz;
    chunks[slotIndex].spherical = WorldIsSurfaceActive();
    if (chunks[slotIndex].spherical) {
        chunks[slotIndex].surfaceAddress = ChunkSurfaceAddressAt(cx, cz);
        chunks[slotIndex].surfaceKey = ChunkSurfaceKeyAt(cx, cz);
    }
    chunks[slotIndex].loaded = loaded;
    if (loaded) ChunkIndexInsert(&chunks[slotIndex]);
    if (dirty) {
        ChunkSection *section = ChunkGetSection(&chunks[slotIndex], 0, true);
        if (section) section->dirty = true;
    }
}

bool ChunksTestChunkDirty(int slotIndex)
{
    assert(slotIndex >= 0 && slotIndex < MAX_ACTIVE_CHUNKS);
    for (int sectionIndex = 0;
         sectionIndex < chunks[slotIndex].sectionCount; sectionIndex++) {
        if (chunks[slotIndex].sections[sectionIndex]->dirty) return true;
    }
    return false;
}

int ChunksTestMeshJobSlot(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    return meshJobs[jobIndex].inUse ? meshJobs[jobIndex].slotIndex : -1;
}

int ChunksTestMeshJobSectionY(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    return meshJobs[jobIndex].inUse ? meshJobs[jobIndex].sectionY : -1;
}

ChunkLodLevel ChunksTestMeshJobLod(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    return meshJobs[jobIndex].inUse
        ? meshJobs[jobIndex].lod : CHUNK_LOD_COUNT;
}

bool ChunksTestMeshJobPriority(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    return meshJobs[jobIndex].inUse && meshJobs[jobIndex].priority;
}

bool ChunksTestMeshJobPreload(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    return meshJobs[jobIndex].inUse && meshJobs[jobIndex].preload;
}

bool ChunksTestBuildMeshJobPayload(
    int jobIndex, ChunkTestMeshPayloadInfo *outInfo)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    MeshJob *job = &meshJobs[jobIndex];
    if (!job->inUse || !outInfo) return false;
    BuildMeshJobPayload(job);
    *outInfo = (ChunkTestMeshPayloadInfo){
        .solidVertices = job->hasMesh ? job->mesh.vertexCount : 0,
        .waterVertices = job->hasWaterMesh
            ? job->waterMesh.vertexCount : 0,
        .floraVertices = job->hasFloraMesh
            ? job->floraMesh.vertexCount : 0,
        .floraInstances = job->floraInstanceCount,
        .lodFloraVertices = job->hasLodFloraMesh
            ? job->lodFloraMesh.vertexCount : 0
    };
    FreeMeshJobUploads(job);
    FreeMeshData(&job->mesh);
    FreeMeshData(&job->waterMesh);
    FreeMeshData(&job->floraMesh);
    FreeMeshData(&job->lodFloraMesh);
    free(job->floraInstances);
    job->floraInstances = NULL;
    job->floraInstanceCount = 0;
    job->hasMesh = false;
    job->hasWaterMesh = false;
    job->hasFloraMesh = false;
    job->hasLodFloraMesh = false;
    return true;
}

int ChunksTestBuildWaterMeshJob(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    MeshJob *job = &meshJobs[jobIndex];
    assert(job->inUse);
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    Mesh mesh = { 0 };
    bool built = BuildSurfaceWaterMeshDataWithSnapshot(
        (const unsigned short (*)[CHUNK_SIZE])job->blocks,
        (const unsigned char *)job->waterVolumes,
        SURFACE_SECTION_HEIGHT,
        job->sectionY * SURFACE_SECTION_HEIGHT,
        job->cx, job->cz, faces, job->nearbyIndices, job->nearbyCount,
        &job->boundary, &mesh);
    int vertices = built ? mesh.vertexCount : 0;
    FreeMeshData(&mesh);
    return vertices;
}

void ChunksTestCompleteMeshJob(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    pthread_mutex_lock(&genMutex);
    if (meshJobs[jobIndex].inUse) {
        if (meshJobs[jobIndex].queued) {
            ChunkTaskQueueRemove(&meshTaskQueue, jobIndex,
                                 meshJobs[jobIndex].queueSequence);
            meshJobs[jobIndex].queued = false;
        }
        meshJobs[jobIndex].done = true;
        meshJobs[jobIndex].completedAtMs = ChunkNowMs();
        if (!meshJobs[jobIndex].completionQueued &&
            ChunkTaskQueuePush(&meshDoneQueue, MeshQueueLane(&meshJobs[jobIndex]), jobIndex,
                               meshJobs[jobIndex].queueSequence)) {
            meshJobs[jobIndex].completionQueued = true;
        }
    }
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestSeedMeshJob(int jobIndex, int slotIndex, int cx, int cz,
                           int sectionY, bool done)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    pthread_mutex_lock(&genMutex);
    if (meshJobs[jobIndex].inUse) {
        ChunkTaskQueueRemove(&meshTaskQueue, jobIndex,
                             meshJobs[jobIndex].queueSequence);
        ChunkTaskQueueRemove(&meshDoneQueue, jobIndex,
                             meshJobs[jobIndex].queueSequence);
    }
    meshJobs[jobIndex] = (MeshJob){
        .inUse = true,
        .done = done,
        .slotIndex = slotIndex,
        .cx = cx,
        .cz = cz,
        .sectionY = sectionY,
        .queueSequence = ++nextMeshQueueSequence,
        .submittedAtMs = ChunkNowMs(),
        .completedAtMs = done ? ChunkNowMs() : 0.0
    };
    if (done) {
        if (ChunkTaskQueuePush(&meshDoneQueue, MeshQueueLane(&meshJobs[jobIndex]), jobIndex,
                               meshJobs[jobIndex].queueSequence)) {
            meshJobs[jobIndex].completionQueued = true;
        }
    } else {
        meshJobs[jobIndex].queued = ChunkTaskQueuePush(
            &meshTaskQueue, MeshQueueLane(&meshJobs[jobIndex]), jobIndex,
            meshJobs[jobIndex].queueSequence);
    }
    if (meshJobs[jobIndex].inUse) {
        ChunkDiagnosticsRecordReasonLocked("mesh_pending");
    }
    UpdateQueuePeaksLocked();
    pthread_mutex_unlock(&genMutex);
}

int ChunksTestNextMeshJobIndex(void)
{
    pthread_mutex_lock(&genMutex);
    MeshJob *job = NextPendingMeshJob();
    int index = job ? (int)(job - meshJobs) : -1;
    pthread_mutex_unlock(&genMutex);
    return index;
}

void ChunksTestFillGenerationQueue(void)
{
    pthread_mutex_lock(&genMutex);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        chunkGenJobs[i] = (ChunkGenJob){
            .inUse = true,
            .slotIndex = -1,
            .cx = 10000 + i,
            .cz = 10000,
            .queueSequence = (uint64_t)(i + 1)
        };
        chunkGenJobs[i].queued = ChunkTaskQueuePush(
            &generationTaskQueue, 0, i, chunkGenJobs[i].queueSequence);
    }
    ChunkDiagnosticsNoteReasonLocked("generation_queue_full");
    UpdateQueuePeaksLocked();
    pthread_mutex_unlock(&genMutex);
}

int ChunksTestGenerationJobSectionY(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    int sectionY = chunkGenJobs[jobIndex].inUse &&
        chunkGenJobs[jobIndex].scope == CHUNK_GEN_SCOPE_SECTION
        ? chunkGenJobs[jobIndex].sectionY : INT_MIN;
    pthread_mutex_unlock(&genMutex);
    return sectionY;
}

int ChunksTestGenerationJobSlot(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    int slotIndex = chunkGenJobs[jobIndex].inUse &&
        chunkGenJobs[jobIndex].scope == CHUNK_GEN_SCOPE_SECTION
        ? chunkGenJobs[jobIndex].slotIndex : -1;
    pthread_mutex_unlock(&genMutex);
    return slotIndex;
}

bool ChunksTestGenerationJobSurfaceAddress(
    int jobIndex, SurfaceAddress *outAddress)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    bool spherical = chunkGenJobs[jobIndex].inUse &&
        chunkGenJobs[jobIndex].spherical;
    if (spherical && outAddress) {
        *outAddress = chunkGenJobs[jobIndex].surfaceAddress;
    }
    pthread_mutex_unlock(&genMutex);
    return spherical;
}

void ChunksTestRunGenerationJob(int jobIndex)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    ChunkGenJob *job = &chunkGenJobs[jobIndex];
    assert(job->inUse && !job->done);
    bool preload = job->preload;
    if (job->queued) {
        ChunkTaskQueueRemove(&generationTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    job->running = true;
    pthread_mutex_unlock(&genMutex);

    GenerateChunkJobPayload(job, preload);

    pthread_mutex_lock(&genMutex);
    job->running = false;
    job->done = true;
    streamingStats.generationCompleted++;
    if (!job->completionQueued &&
        ChunkTaskQueuePush(&generationDoneQueue, 0, jobIndex,
                           job->queueSequence)) {
        job->completionQueued = true;
    }
    pthread_mutex_unlock(&genMutex);
}

int ChunksTestScheduleTerrainSections(Vector3 playerPosition,
                                      int effectiveRenderDistance)
{
    if (!ChunkStreamingPositionIsValid(playerPosition)) return 0;
    ChunkStreamingRequest request = {
        .position = playerPosition,
        .effectiveRenderDistance = effectiveRenderDistance
    };
    ChunkStreamingFocus focus = {
        .renderDistance = effectiveRenderDistance
    };
    int localX = 0;
    int localZ = 0;
    WorldToChunkLocal((int)floorf(playerPosition.x),
                      (int)floorf(playerPosition.z),
                      &focus.currentCx, &focus.currentCz,
                      &localX, &localZ);
    focus.predictedCx = focus.currentCx;
    focus.predictedCz = focus.currentCz;
    return ScheduleNearbyTerrainSections(&request, &focus);
}

int ChunksTestPruneTerrainSections(Vector3 playerPosition)
{
    if (!ChunkStreamingPositionIsValid(playerPosition)) return 0;
    int playerY = (int)floorf(playerPosition.y);
    return InHeight(playerY)
        ? PruneDistantNegativeTerrainSections(
              SurfaceSectionYFromBlockY(playerY))
        : 0;
}

int ChunksTestCancelDistantSectionJobs(Vector3 playerPosition)
{
    if (!ChunkStreamingPositionIsValid(playerPosition)) return 0;
    int playerY = (int)floorf(playerPosition.y);
    return InHeight(playerY)
        ? CancelDistantNegativeSectionJobs(
              SurfaceSectionYFromBlockY(playerY))
        : 0;
}

void ChunksTestSetGenerationJobRunning(int jobIndex, bool running)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    ChunkGenJob *job = &chunkGenJobs[jobIndex];
    assert(job->inUse);
    if (running && job->queued) {
        ChunkTaskQueueRemove(&generationTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    job->running = running;
    if (!running && !job->done && !job->queued) {
        job->queued = ChunkTaskQueuePush(
            &generationTaskQueue, job->preload ? 3 : 0, jobIndex,
            job->queueSequence);
    }
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestSetGenerationJobPreload(int jobIndex, bool preload)
{
    assert(jobIndex >= 0 && jobIndex < MAX_CHUNK_GEN_JOBS);
    pthread_mutex_lock(&genMutex);
    ChunkGenJob *job = &chunkGenJobs[jobIndex];
    assert(job->inUse);
    if (job->queued) {
        ChunkTaskQueueRemove(&generationTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    job->preload = preload;
    if (!job->running && !job->done) {
        job->queued = ChunkTaskQueuePush(
            &generationTaskQueue, job->preload ? 3 : 0, jobIndex,
            job->queueSequence);
    }
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestSetMeshJobRunning(int jobIndex, bool running)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    pthread_mutex_lock(&genMutex);
    MeshJob *job = &meshJobs[jobIndex];
    assert(job->inUse);
    if (running && job->queued) {
        ChunkTaskQueueRemove(&meshTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    job->running = running;
    if (!running && !job->done && !job->queued) {
        job->queued = ChunkTaskQueuePush(
            &meshTaskQueue, MeshQueueLane(job), jobIndex,
            job->queueSequence);
    }
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestSetMeshJobPriority(int jobIndex, bool priority)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    pthread_mutex_lock(&genMutex);
    MeshJob *job = &meshJobs[jobIndex];
    assert(job->inUse);
    if (job->queued) {
        ChunkTaskQueueRemove(&meshTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    if (job->completionQueued) {
        ChunkTaskQueueRemove(&meshDoneQueue, jobIndex, job->queueSequence);
        job->completionQueued = false;
    }
    job->priority = priority;
    if (job->done) {
        job->completionQueued = ChunkTaskQueuePush(
            &meshDoneQueue, MeshQueueLane(job), jobIndex,
            job->queueSequence);
    } else if (!job->running) {
        job->queued = ChunkTaskQueuePush(
            &meshTaskQueue, MeshQueueLane(job), jobIndex,
            job->queueSequence);
    }
    pthread_mutex_unlock(&genMutex);
}

void ChunksTestSetMeshJobPreload(int jobIndex, bool preload)
{
    assert(jobIndex >= 0 && jobIndex < MAX_MESH_JOBS);
    pthread_mutex_lock(&genMutex);
    MeshJob *job = &meshJobs[jobIndex];
    assert(job->inUse);
    if (job->queued) {
        ChunkTaskQueueRemove(&meshTaskQueue, jobIndex,
                             job->queueSequence);
        job->queued = false;
    }
    if (job->completionQueued) {
        ChunkTaskQueueRemove(&meshDoneQueue, jobIndex, job->queueSequence);
        job->completionQueued = false;
    }
    job->preload = preload;
    if (job->done) {
        job->completionQueued = ChunkTaskQueuePush(
            &meshDoneQueue, MeshQueueLane(job), jobIndex,
            job->queueSequence);
    } else if (!job->running) {
        job->queued = ChunkTaskQueuePush(
            &meshTaskQueue, MeshQueueLane(job), jobIndex,
            job->queueSequence);
    }
    pthread_mutex_unlock(&genMutex);
}
#endif
