#include "world/chunks_cube.h"
#include "world/chunks_internal.h"

#include <assert.h>

static Chunk *Resident(SurfaceCubeChunkKey key)
{
    for (int i = 0; i < MAX_ACTIVE_CHUNKS; i++)
        if ((chunks[i].loaded || chunks[i].generating) && chunks[i].cubeGrid &&
            SurfaceCubeChunkKeyEqual(chunks[i].cubeKey, key)) return &chunks[i];
    return NULL;
}

bool ChunksCubeColumnIsLoaded(SurfaceCubeChunkKey key)
{
    Chunk *chunk = Resident(key);
    return chunk && chunk->loaded;
}

static bool ContextMatches(TerrainCubeContext *context, SurfaceCubeChunkKey key)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    return snapshot && SurfaceCubeChunkKeyIsValid(key) &&
        key.bodyId == snapshot->context.bodyId &&
        ((snapshot->context.kind == WORLD_SURFACE_HOME && key.bodyId == 0) ||
         (snapshot->context.kind == WORLD_SURFACE_PLANET && key.bodyId != 0)) &&
        TerrainCubeContextGeneration(context) == WorldCurrentGeneration();
}

static bool SectionPending(const Chunk *chunk, int sectionY)
{
    bool found = false;
    pthread_mutex_lock(&genMutex);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        const ChunkGenJob *job = &chunkGenJobs[i];
        if (job->inUse && job->cubeGrid && job->scope == CHUNK_GEN_SCOPE_SECTION &&
            job->sectionY == sectionY && job->slotIndex == (int)(chunk - chunks) &&
            ChunkGenJobTargetMatchesChunk(job, chunk)) { found = true; break; }
    }
    pthread_mutex_unlock(&genMutex);
    return found;
}

static CubeChunkRequestResult Submit(TerrainCubeContext *context, Chunk *chunk,
                                      ChunkGenScope scope, int sectionY, bool preload)
{
    ChunkGenJob job = {.scope = scope, .sectionY = sectionY, .preload = preload,
        .slotIndex = (int)(chunk - chunks), .chunkGeneration = chunk->generation};
    if (!TerrainCubePrepareJob(context, chunk->cubeKey, &job)) return CUBE_CHUNK_UNAVAILABLE;
    if (ChunksStartedWorkerCount()) {
        if (QueueCubeChunkGenJob(&job, chunk)) return CUBE_CHUNK_PENDING;
        ReleaseChunkGenJob(&job);
        return CUBE_CHUNK_UNAVAILABLE;
    }
    double start = ChunkNowMs();
    GenerateChunkJobPayload(&job, preload);
    pthread_mutex_lock(&genMutex);
    streamingStats.generationSubmitted++;
    streamingStats.generationCompleted++;
    streamingStats.generationCpuMs += ChunkNowMs() - start;
    pthread_mutex_unlock(&genMutex);
    CompleteChunkGenJob(&job);
    bool ready = scope == CHUNK_GEN_SCOPE_COLUMN ? chunk->loaded :
        ChunkTerrainSectionIsResolved(chunk, sectionY) || ChunkGetSectionConst(chunk, sectionY);
    return ready ? CUBE_CHUNK_READY : CUBE_CHUNK_UNAVAILABLE;
}

static bool ReleaseCubeResident(Chunk *chunk)
{
    if (!chunk || !chunk->cubeGrid || (!chunk->loaded && !chunk->generating))
        return false;
    SurfaceCubeChunkKey key = chunk->cubeKey;
    MarkCubeColumnBoundariesChanged(chunk);
    ChunkIndexRemove(chunk);
    chunk->generation++;
    if (!chunk->generation) chunk->generation = 1;
    chunk->loaded = chunk->generating = chunk->preloaded = false;
    ChunkClearBlockStorage(chunk);
    pthread_mutex_lock(&genMutex);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        ChunkGenJob *job = &chunkGenJobs[i];
        if (!job->inUse || job->running || job->slotIndex != (int)(chunk - chunks) ||
            !job->cubeGrid || !SurfaceCubeChunkKeyEqual(job->cubeKey, key)) continue;
        ChunkTaskQueueRemove(&generationTaskQueue, i, job->queueSequence);
        ChunkTaskQueueRemove(&generationDoneQueue, i, job->queueSequence);
        ReleaseChunkGenJob(job);
        *job = (ChunkGenJob){0};
        streamingStats.generationCanceled++;
    }
    pthread_mutex_unlock(&genMutex);
    return true;
}

bool ChunksReleaseCubeColumn(SurfaceCubeChunkKey key)
{
    if (!SurfaceCubeChunkKeyIsValid(key)) return false;
    return ReleaseCubeResident(Resident(key));
}

CubeChunkRequestResult ChunksRequestCubeColumn(TerrainCubeContext *context,
                                               SurfaceCubeChunkKey key, bool preload)
{
    if (!ContextMatches(context, key)) return CUBE_CHUNK_UNAVAILABLE;
    Chunk *chunk = Resident(key);
    if (chunk && chunk->cubeWorldGeneration != WorldCurrentGeneration()) {
        ReleaseCubeResident(chunk);
        chunk = NULL;
    }
    if (chunk) {
        if (!preload) {
            chunk->preloaded = false;
            // Completion takes preload from the queued job, so promotion
            // must survive a worker that is already generating this column.
            pthread_mutex_lock(&genMutex);
            for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
                ChunkGenJob *job = &chunkGenJobs[i];
                if (job->inUse && job->cubeGrid &&
                    job->scope == CHUNK_GEN_SCOPE_COLUMN &&
                    job->slotIndex == (int)(chunk - chunks) &&
                    ChunkGenJobTargetMatchesChunk(job, chunk) && job->preload) {
                    job->preload = false;
                    if (job->queued) {
                        ChunkTaskQueueRemove(&generationTaskQueue, i, job->queueSequence);
                        job->queued = ChunkTaskQueuePushOrdered(
                            &generationTaskQueue, 0, i, job->queueSequence);
                    }
                }
            }
            pthread_mutex_unlock(&genMutex);
        }
        return chunk->loaded ? CUBE_CHUNK_READY : CUBE_CHUNK_PENDING;
    }
    for (int i = 0; i < MAX_ACTIVE_CHUNKS; i++)
        if (!chunks[i].loaded && !chunks[i].generating) { chunk = &chunks[i]; break; }
    if (!chunk) return CUBE_CHUNK_UNAVAILABLE;
    uint32_t generation = chunk->generation + 1;
    ChunkIndexRemove(chunk);
    ChunkClearBlockStorage(chunk);
    *chunk = (Chunk){.cx = key.u, .cz = key.v, .spherical = true, .cubeGrid = true,
        .cubeKey = key, .cubeWorldGeneration = WorldCurrentGeneration(),
        .generation = generation ? generation : 1, .generating = true, .preloaded = preload,
        .floraActivity = 1, .floraCapacity = 1};
    CubeChunkRequestResult result = Submit(context, chunk, CHUNK_GEN_SCOPE_COLUMN, 0, preload);
    if (result == CUBE_CHUNK_UNAVAILABLE) chunk->generating = false;
    return result;
}

CubeChunkRequestResult ChunksRequestCubeSection(TerrainCubeContext *context,
                                                SurfaceCubeChunkKey key, int sectionY)
{
    if (!ContextMatches(context, key) ||
        sectionY < TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT ||
        sectionY >= SURFACE_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT)
        return CUBE_CHUNK_UNAVAILABLE;
    Chunk *chunk = Resident(key);
    if (!chunk || !chunk->loaded || chunk->cubeWorldGeneration != WorldCurrentGeneration())
        return CUBE_CHUNK_UNAVAILABLE;
    if (ChunkTerrainSectionIsResolved(chunk, sectionY) || ChunkGetSectionConst(chunk, sectionY))
        return CUBE_CHUNK_READY;
    if (SectionPending(chunk, sectionY)) return CUBE_CHUNK_PENDING;
    return Submit(context, chunk, CHUNK_GEN_SCOPE_SECTION, sectionY, false);
}

/* Last coverage observation, retained for read-only diagnostics. The counters
 * describe the most recent ChunksUpdateCubeCoverage call; they never claim
 * full visual coverage and a saturated observation stays saturated. */
static CubeCoverageStatus lastCubeCoverage;
static CubeCoverageObservation lastCubeCoverageObservation;
static SurfaceCubeCoverageCandidate lastCubeCoverageAdmission[MAX_ACTIVE_CHUNKS];
typedef struct AdmissionIndex {
    unsigned entries[CHUNK_INDEX_CAPACITY]; // candidate position plus one, zero is vacant
} AdmissionIndex;
_Static_assert(CHUNK_INDEX_CAPACITY > MAX_ACTIVE_CHUNKS, "admission needs a vacant slot");
static AdmissionIndex lastAdmissionIndex;
static uint64_t lastCubeCoverageWorldGeneration;
static bool lastCubeCoverageValid;

void ChunksResetCubeCoverage(void)
{
    /* Keep the sequence monotonic across surface switches. */
    lastCubeCoverageValid = false;
}

typedef struct CubeCoveragePlan {
    Chunk *releases[MAX_ACTIVE_CHUNKS];
    Chunk *residents[MAX_ACTIVE_CHUNKS];
    AdmissionIndex index;
    unsigned releaseCount;
    unsigned duplicates;
    unsigned stale;
} CubeCoveragePlan;

static unsigned AdmissionSlot(const AdmissionIndex *index,
                              const SurfaceCubeCoverageCandidate *candidates,
                              SurfaceCubeChunkKey key)
{
    unsigned slot = SurfaceCubeChunkKeyHash(key) % CHUNK_INDEX_CAPACITY;
    while (index->entries[slot] &&
           !SurfaceCubeChunkKeyEqual(candidates[index->entries[slot] - 1].key, key))
        slot = (slot + 1) % CHUNK_INDEX_CAPACITY;
    return slot;
}

static bool BuildCubeCoveragePlan(TerrainCubeContext *context,
                                  const SurfaceCubeCoverageCandidate *candidates,
                                  unsigned admitted, CubeCoveragePlan *plan)
{
    if (!context || !candidates || !plan || admitted > MAX_ACTIVE_CHUNKS)
        return false;
    *plan = (CubeCoveragePlan){ 0 };
    for (unsigned i = 0; i < admitted; i++) {
        if (!ContextMatches(context, candidates[i].key)) return false;
        unsigned slot = AdmissionSlot(&plan->index, candidates, candidates[i].key);
        if (plan->index.entries[slot]) return false;
        plan->index.entries[slot] = i + 1;
    }

    uint64_t generation = WorldCurrentGeneration();
    for (int slot = 0; slot < MAX_ACTIVE_CHUNKS; slot++) {
        Chunk *chunk = &chunks[slot];
        if (!chunk->cubeGrid || (!chunk->loaded && !chunk->generating)) continue;
        unsigned entry = AdmissionSlot(&plan->index, candidates, chunk->cubeKey);
        int candidate = (int)plan->index.entries[entry] - 1;
        if (candidate < 0) {
            plan->releases[plan->releaseCount++] = chunk;
        } else if (chunk->cubeWorldGeneration != generation) {
            plan->stale++;
            plan->releases[plan->releaseCount++] = chunk;
        } else if (plan->residents[candidate]) {
            plan->duplicates++;
            plan->releases[plan->releaseCount++] = chunk;
        } else {
            plan->residents[candidate] = chunk;
        }
    }
    for (unsigned i = 0; i < admitted; i++) {
        if (plan->residents[i]) plan->duplicates++;
    }
    return true;
}

// A descending actor can reach the next section while the distant columns
// submitted on earlier frames are still queued. Temporarily defer those jobs,
// keeping nearby columns and sections together in their original FIFO order.
static void PrioritizeCubeSections(const CubeCoveragePlan *plan,
                                   const SurfaceCubeCoverageCandidate *candidates,
                                   int sectionY)
{
    bool defer[MAX_CHUNK_GEN_JOBS] = {false};
    bool pending = false;
    pthread_mutex_lock(&genMutex);
    if (!ChunkTaskQueueHasPending(&generationTaskQueue)) {
        pthread_mutex_unlock(&genMutex);
        return;
    }
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        const ChunkGenJob *job = &chunkGenJobs[i];
        if (!job->queued || !job->cubeGrid || job->preload) continue;
        unsigned slot = AdmissionSlot(&plan->index, candidates, job->cubeKey);
        unsigned entry = plan->index.entries[slot];
        if (!entry || !ChunkGenJobTargetMatchesChunk(job, plan->residents[entry - 1]))
            continue;
        // Four blocks cover the diagonal of the pilot's collision footprint.
        bool section = job->scope == CHUNK_GEN_SCOPE_SECTION;
        defer[i] = candidates[entry - 1].minimumDistance > 4.0 ||
            (section && abs(job->sectionY - sectionY) > 1);
        if (section && !defer[i]) pending = true;
    }
    // Move only changed entries. Removal leaves a tombstone in the source
    // lane and ordered insertion compacts only the other lane. When the last
    // nearby section starts or leaves the focus window, restore ordinary FIFO.
    for (int lane = pending ? 0 : 1; lane <= 1; lane++) {
        const ChunkTaskDeque *from = &generationTaskQueue.lanes[lane];
        for (int offset = 0; offset < from->used; offset++) {
            int index = (from->head + offset) % CHUNK_TASK_QUEUE_CAPACITY;
            ChunkTaskQueueEntry task = from->entries[index];
            if (!task.valid) continue;
            int target = pending && defer[task.slotIndex] ? 1 : 0;
            if (target == lane) continue;
            ChunkTaskQueueRemove(&generationTaskQueue, task.slotIndex, task.sequence);
            bool moved = ChunkTaskQueuePushOrdered(&generationTaskQueue, target,
                                                   task.slotIndex, task.sequence);
            assert(moved); // Each lane can hold every generation slot.
            (void)moved;
        }
    }
    pthread_mutex_unlock(&genMutex);
}

bool ChunksLastCubeCoverage(CubeCoverageStatus *out)
{
    if (!out || !lastCubeCoverageValid) return false;
    *out = lastCubeCoverage;
    return true;
}

bool ChunksCubeCoverageIsActive(void)
{
    return lastCubeCoverageValid;
}

bool ChunksCubeCoverageObservation(CubeCoverageObservation *outObservation)
{
    if (!outObservation || !lastCubeCoverageValid) return false;
    *outObservation = lastCubeCoverageObservation;
    return true;
}

bool ChunksCubeCoverageAdmissionAt(unsigned index,
                                   SurfaceCubeCoverageCandidate *outCandidate)
{
    if (!outCandidate || !lastCubeCoverageValid ||
        index >= lastCubeCoverageObservation.admitted) return false;
    *outCandidate = lastCubeCoverageAdmission[index];
    return true;
}

bool ChunksCubeCoverageContains(SurfaceCubeChunkKey key)
{
    if (!lastCubeCoverageValid || !SurfaceCubeChunkKeyIsValid(key) ||
        lastCubeCoverageWorldGeneration != WorldCurrentGeneration() ||
        key.bodyId != lastCubeCoverageObservation.bodyId) return false;
    unsigned slot = AdmissionSlot(&lastAdmissionIndex, lastCubeCoverageAdmission, key);
    return lastAdmissionIndex.entries[slot] != 0;
}

bool ChunksUpdateCubeCoverage(TerrainCubeContext *context, SurfaceVector focus,
                              double radius, unsigned budget,
                              CubeCoverageStatus *out)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    SurfaceAddress cell;
    SurfaceCubeChunkKey focusKey;
    SurfaceCubeCoverageCandidate candidates[MAX_ACTIVE_CHUNKS];
    SurfaceCubeCoverageResult coverage = {0};
    if (!out || !snapshot || !SurfaceCellFromPoint(snapshot->context.bodyId, focus, &cell) ||
        !SurfaceCubeChunkAt(cell, &focusKey) || !ContextMatches(context, focusKey) ||
        cell.radial < TERRAIN_CUBE_MIN_RADIAL || !isfinite(radius) ||
        radius < 0 || radius > SURFACE_COVERAGE_MAX_RADIUS) return false;

    // Empty admission also retires the old ground footprint. On descent,
    // prefetch a small patch at the return point before touching the grid.
    const int top = SURFACE_MAX_Y_EXCLUSIVE;
    if (cell.bodyId != 0 && cell.radial >= top) return false;
    if (cell.radial < top + 16 * CHUNK_SIZE) {
        if (cell.radial >= top) {
            cell.radial = top - 1;
            radius = fmin(radius, 2.0 * CHUNK_SIZE);
        }
        if (!SurfaceCoverageCollect(focusKey.bodyId, focus, radius, candidates,
                                     MAX_ACTIVE_CHUNKS, &coverage)) return false;
    }
    CubeCoveragePlan plan;
    if (!BuildCubeCoveragePlan(context, candidates, coverage.admitted, &plan))
        return false;
    CubeCoverageStatus status = {.requested = coverage.requested,
        .admitted = coverage.admitted, .saturated = coverage.saturated,
        .duplicates = plan.duplicates, .stale = plan.stale};
    for (unsigned i = 0; i < plan.releaseCount; i++)
        if (ReleaseCubeResident(plan.releases[i])) status.released++;
    int sectionY = SurfaceSectionYFromBlockY(cell.radial);
    PruneCubeTerrainSections(sectionY);

    // The physical result selects both retention and nearest-first scheduling.
    // A current-generation resident absorbs its request; stale or missing
    // columns consume the caller's submission budget in candidate order.
    for (unsigned i = 0; i < coverage.admitted; i++) {
        if (!plan.residents[i] && status.submitted < budget) {
            CubeChunkRequestResult result = ChunksRequestCubeColumn(context, candidates[i].key, false);
            if (result != CUBE_CHUNK_UNAVAILABLE) {
                status.submitted++;
                plan.residents[i] = Resident(candidates[i].key);
            }
        }
        Chunk *chunk = plan.residents[i];
        if (chunk && chunk->loaded) status.ready++;
        else if (chunk && chunk->generating) status.pending++;
        else status.missing++;

        // A missing radial layer under the pilot has priority over the outer
        // footprint. Column and section requests share the same frame budget.
        if (!chunk || !chunk->loaded || candidates[i].minimumDistance > 2.0 * CHUNK_SIZE)
            continue;
        static const int offsets[] = {0, -1, 1};
        for (int j = 0; j < 3 && status.submitted < budget; j++) {
            int y = sectionY + offsets[j];
            if (y < TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT ||
                y >= SURFACE_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT ||
                ChunkTerrainSectionIsResolved(chunk, y) || ChunkGetSectionConst(chunk, y) ||
                SectionPending(chunk, y)) continue;
            // The full column pass already resolved any trees or structures
            // crossing the gap. Publish remaining air through the same edit
            // and fluid restoration path as the open sky.
            if (ChunkAboveCubeShell(chunk, y) || (chunk->cubeShellCount > 0 &&
                y >= chunk->cubeGapFirst && y < chunk->cubeGapEnd)) {
                if (!PublishTerrainSection(chunk, y)) continue;
                MarkGeneratedSectionAndNeighborsDirty(chunk, y);
            } else if (ChunksRequestCubeSection(context, chunk->cubeKey, y) == CUBE_CHUNK_UNAVAILABLE)
                continue;
            status.submitted++;
        }
    }
    PrioritizeCubeSections(&plan, candidates, sectionY);
    lastAdmissionIndex = plan.index;
    lastCubeCoverage = status;
    lastCubeCoverageObservation = (CubeCoverageObservation){
        .sequence = lastCubeCoverageObservation.sequence == UINT64_MAX
            ? 1u : lastCubeCoverageObservation.sequence + 1u,
        .bodyId = focusKey.bodyId,
        .requested = status.requested,
        .admitted = status.admitted,
        .saturated = status.saturated
    };
    memcpy(lastCubeCoverageAdmission, candidates,
           status.admitted * sizeof(*lastCubeCoverageAdmission));
    lastCubeCoverageWorldGeneration = WorldCurrentGeneration();
    lastCubeCoverageValid = true;
    *out = status;
    return true;
}

unsigned ChunksCubeTargetLodReadyCount(void)
{
    unsigned ready = 0;
    for (int slot = 0; slot < MAX_ACTIVE_CHUNKS; slot++) {
        const Chunk *chunk = &chunks[slot];
        if (!chunk->cubeGrid || !chunk->loaded) continue;
        if (chunk->cubeWorldGeneration != WorldCurrentGeneration()) continue;
        if (!ChunksCubeCoverageContains(chunk->cubeKey)) continue;
        if (ChunkTargetLodReady(chunk)) ready++;
    }
    return ready;
}

unsigned ChunksCubeTargetLodMissingSections(void)
{
    unsigned missing = 0;
    for (int slot = 0; slot < MAX_ACTIVE_CHUNKS; slot++) {
        const Chunk *chunk = &chunks[slot];
        if (!chunk->cubeGrid || !chunk->loaded) continue;
        if (chunk->cubeWorldGeneration != WorldCurrentGeneration() ||
            !ChunksCubeCoverageContains(chunk->cubeKey)) continue;
        missing += ChunkTargetLodMissingSections(chunk);
    }
    return missing;
}
