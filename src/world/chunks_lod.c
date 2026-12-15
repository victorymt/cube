#include "world/chunks_internal.h"
#include "world/surface_topology.h"

static uint64_t chunkLodTargetChanges = 0u;
static bool chunkLodCoarseAllowed = false;
static Vector3 previousCubeFocus;
static bool haveCubeFocus;
static ChunkRenderCoverageStats committedRenderCoverage;
static uint64_t renderCoverageFrameSequence = 0u;

bool MeshPendingLookupVisit(MeshPendingLookup *lookup, int slot, int y,
                            ChunkLodLevel lod, bool insert)
{
    uint32_t hash = (uint32_t)slot * 0x9e3779b1u ^ (uint32_t)y ^
                    (uint32_t)lod * 0x85ebca6bu;
    for (int probe = 0; probe < MESH_PENDING_LOOKUP_CAPACITY; probe++) {
        int at = (int)((hash + (uint32_t)probe) %
                       MESH_PENDING_LOOKUP_CAPACITY);
        if (!lookup->used[at] && insert) {
            lookup->used[at] = true;
            lookup->slots[at] = slot;
            lookup->ys[at] = y;
            lookup->lods[at] = lod;
        }
        if (!lookup->used[at] ||
            (lookup->slots[at] == slot && lookup->ys[at] == y &&
             lookup->lods[at] == lod)) {
            return lookup->used[at];
        }
    }
    return false;
}

ChunkLodLevel ChunkLodSanitize(ChunkLodLevel lod)
{
    if (lod < CHUNK_LOD_EXACT || lod >= CHUNK_LOD_COUNT) {
        return CHUNK_LOD_EXACT;
    }
    return lod;
}

ChunkLodLevel ChunkLodSelect(ChunkLodLevel current, bool initialized,
                             int distance, bool coarseAllowed)
{
    if (!coarseAllowed) return CHUNK_LOD_EXACT;
    if (distance < 0) distance = 0;

    ChunkLodLevel base = distance <= CHUNK_LOD_EXACT_MAX_DISTANCE
        ? CHUNK_LOD_EXACT
        : (distance <= CHUNK_LOD_HALF_MAX_DISTANCE
               ? CHUNK_LOD_HALF : CHUNK_LOD_QUARTER);
    if (!initialized) return base;

    current = ChunkLodSanitize(current);
    if (current == CHUNK_LOD_EXACT) {
        return distance > CHUNK_LOD_EXACT_MAX_DISTANCE +
                              CHUNK_LOD_HYSTERESIS
            ? base : CHUNK_LOD_EXACT;
    }
    if (current == CHUNK_LOD_HALF) {
        if (distance < CHUNK_LOD_EXACT_MAX_DISTANCE) {
            return CHUNK_LOD_EXACT;
        }
        if (distance > CHUNK_LOD_HALF_MAX_DISTANCE +
                           CHUNK_LOD_HYSTERESIS) {
            return CHUNK_LOD_QUARTER;
        }
        return CHUNK_LOD_HALF;
    }
    return distance < CHUNK_LOD_HALF_MAX_DISTANCE
        ? base : CHUNK_LOD_QUARTER;
}

bool ChunkSectionLodReady(const ChunkSection *section, ChunkLodLevel lod)
{
    if (!section) return false;
    lod = ChunkLodSanitize(lod);
    if (lod == CHUNK_LOD_EXACT) {
        return section->exactModelReady &&
               section->exactModelStamp == section->dirtyStamp;
    }
    return section->lodModelReady &&
           section->lodModelStamp == section->dirtyStamp &&
           section->lodModelLevel == lod;
}

bool ChunkTargetLodReady(const Chunk *chunk)
{
    if (!chunk || !chunk->loaded || chunk->sectionCount <= 0) return false;
    ChunkLodLevel target = ChunkLodSanitize(chunk->targetLod);
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        if (!ChunkSectionLodReady(chunk->sections[sectionIndex], target))
            return false;
    }
    return true;
}

unsigned ChunkTargetLodMissingSections(const Chunk *chunk)
{
    if (!chunk || !chunk->loaded) return 0u;
    ChunkLodLevel target = ChunkLodSanitize(chunk->targetLod);
    unsigned missing = 0u;
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        if (!ChunkSectionLodReady(chunk->sections[sectionIndex], target))
            missing++;
    }
    return missing;
}

void ChunkRefreshActiveLod(Chunk *chunk)
{
    if (!chunk || !chunk->loaded || chunk->sectionCount == 0) return;
    ChunkLodLevel target = ChunkLodSanitize(chunk->targetLod);
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        if (!ChunkSectionLodReady(chunk->sections[sectionIndex], target)) {
            return;
        }
    }
    // Only cross-fade two complete versions of the same geometry. A newly
    // allocated column also starts as EXACT but has no outgoing models.
    if (chunk->cubeGrid && (chunk->activeLod == CHUNK_LOD_EXACT) != (target == CHUNK_LOD_EXACT)) {
        bool canFade = chunk->lodInitialized;
        for (int i = 0; i < chunk->sectionCount && canFade; ++i)
            canFade = ChunkSectionLodReady(chunk->sections[i], chunk->activeLod);
        chunk->lodFadeRemaining = canFade ? CHUNK_LOD_FADE_TICKS - chunk->lodFadeRemaining : 0;
    }
    chunk->activeLod = target;
    if (chunk->lodFadeRemaining) return;
    // A reversed transition can leave a partial second set even if active == target.
    // Retire only GPU resources and exact flora animation, never the voxel storage.
    if (chunk->cubeGrid) {
        for (int i = 0; i < chunk->sectionCount; i++) {
            ChunkSection *section = chunk->sections[i];
            if (target == CHUNK_LOD_EXACT) {
                if (section->lodModelReady) ChunkReleaseCoarseModels(section);
            } else if (section->exactModelReady) ChunkReleaseExactModels(section);
        }
    }
}

const Model *ChunksSectionSolidModel(const Chunk *chunk,
                                     const ChunkSection *section)
{
    if (!chunk || !section) return NULL;
    ChunkLodLevel active = ChunkLodSanitize(chunk->activeLod);
    if (active == CHUNK_LOD_EXACT) {
        if (ChunkSectionLodReady(section, active)) {
            return section->hasModel ? &section->model : NULL;
        }
        if (section->hasModel) return &section->model;
        return section->hasLodModel ? &section->lodModel : NULL;
    }
    if (ChunkSectionLodReady(section, active)) {
        return section->hasLodModel ? &section->lodModel : NULL;
    }
    if (section->hasLodModel && section->lodModelLevel == active) {
        return &section->lodModel;
    }
    if (section->hasModel) return &section->model;
    return section->hasLodModel ? &section->lodModel : NULL;
}

const Model *ChunksSectionWaterModel(const Chunk *chunk,
                                     const ChunkSection *section)
{
    if (!chunk || !section) return NULL;
    ChunkLodLevel active = ChunkLodSanitize(chunk->activeLod);
    if (active == CHUNK_LOD_EXACT) {
        if (ChunkSectionLodReady(section, active))
            return section->hasWaterModel ? &section->waterModel : NULL;
        if (section->hasWaterModel) return &section->waterModel;
        return section->hasLodWaterModel ? &section->lodWaterModel : NULL;
    }
    if (section->hasLodWaterModel &&
        section->lodModelLevel == active) {
        return &section->lodWaterModel;
    }
    if (section->hasWaterModel) return &section->waterModel;
    return section->hasLodWaterModel ? &section->lodWaterModel : NULL;
}

static void QueueChunkLodTarget(Chunk *chunk, ChunkLodLevel target)
{
    if (!chunk) return;
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        ChunkSection *section = chunk->sections[sectionIndex];
        if (ChunkSectionLodReady(section, target)) {
            section->dirty = false;
            section->dirtySinceMs = 0.0;
            continue;
        }
        if (!section->dirty) section->dirtySinceMs = ChunkNowMs();
        section->dirty = true;
    }
}

void ChunksUpdateLodTargets(Vector3 focusPosition, bool coarseAllowed)
{
    chunkLodCoarseAllowed = coarseAllowed;
    if (!isfinite(focusPosition.x) || !isfinite(focusPosition.z)) return;

    // A jump wider than the hysteresis band has no continuous approach.
    // Compare positions on the sphere so a map wrap or rebase is still a step.
    Vector3 focus = SurfaceDirectionFromMapCoordinates(
        WorldSurfaceMapOriginX() + focusPosition.x,
        WorldSurfaceMapOriginZ() + focusPosition.z);
    float band = CHUNK_SIZE * CHUNK_LOD_HYSTERESIS / SURFACE_RADIUS_BLOCKS;
    bool continuous = haveCubeFocus &&
        Vector3DistanceSqr(focus, previousCubeFocus) <= band * band;
    previousCubeFocus = focus;
    haveCubeFocus = true;

    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        Chunk *chunk = &chunks[index];
        if (!chunk->loaded) continue;
        double minimumDistance;
        int distance;
        if (!ChunkPhysicalDistanceFromFocus(chunk, focusPosition,
                                            &minimumDistance, &distance))
            continue;
        ChunkLodLevel previous = ChunkLodSanitize(chunk->targetLod);
        bool useHistory = chunk->lodInitialized && (!chunk->cubeGrid || continuous);
        ChunkLodLevel next = ChunkLodSelect(previous, useHistory, distance, coarseAllowed);
        if (chunk->lodInitialized && previous != next) {
            chunkLodTargetChanges++;
        }
        if (!continuous) chunk->lodFadeRemaining = 0;
        else if (chunk->lodFadeRemaining) chunk->lodFadeRemaining--;
        chunk->targetLod = next;
        chunk->activeLod = ChunkLodSanitize(chunk->activeLod);
        chunk->lodInitialized = useHistory;
        QueueChunkLodTarget(chunk, next);
        ChunkRefreshActiveLod(chunk);
        chunk->lodInitialized = true;
    }
}

ChunkLodStats ChunksGetLodStatsLocked(void)
{
    ChunkLodStats stats = {
        .targetChanges = chunkLodTargetChanges,
        .coarseAllowed = chunkLodCoarseAllowed
    };
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        const Chunk *chunk = &chunks[index];
        if (!chunk->loaded) continue;
        ChunkLodLevel target = ChunkLodSanitize(chunk->targetLod);
        ChunkLodLevel active = ChunkLodSanitize(chunk->activeLod);
        stats.targetChunks[target]++;
        stats.activeChunks[active]++;
        stats.targetMissingSections += ChunkTargetLodMissingSections(chunk);
        for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
             sectionIndex++) {
            const ChunkSection *section = chunk->sections[sectionIndex];
            for (ChunkLodLevel lod = CHUNK_LOD_EXACT;
                 lod < CHUNK_LOD_COUNT; lod++) {
                if (ChunkSectionLodReady(section, lod)) {
                    stats.readySections[lod]++;
                }
            }
            if (section->hasLodFloraModel &&
                section->lodFloraModelReady &&
                section->lodFloraModelStamp == section->dirtyStamp &&
                section->lodFloraModelLevel > CHUNK_LOD_EXACT &&
                section->lodFloraModelLevel < CHUNK_LOD_COUNT) {
                stats.proxyFloraSections[section->lodFloraModelLevel]++;
            }
        }
    }
    for (int index = 0; index < MAX_MESH_JOBS; index++) {
        const MeshJob *job = &meshJobs[index];
        if (!job->inUse) continue;
        stats.pendingJobs[ChunkLodSanitize(job->lod)]++;
    }
    return stats;
}

ChunkLodStats ChunksGetLodStats(void)
{
    pthread_mutex_lock(&genMutex);
    ChunkLodStats stats = ChunksGetLodStatsLocked();
    pthread_mutex_unlock(&genMutex);
    return stats;
}

void ChunksRenderCoverageBeginFrame(ChunkRenderCoverageStats *out,
                                    uint64_t observationSequence,
                                    unsigned requested, unsigned admitted,
                                    bool saturated)
{
    if (!out) return;
    renderCoverageFrameSequence = renderCoverageFrameSequence == UINT64_MAX
        ? 1u : renderCoverageFrameSequence + 1u;
    *out = (ChunkRenderCoverageStats){
        .frameSequence = renderCoverageFrameSequence,
        .observationSequence = observationSequence,
        .requested = requested,
        .admitted = admitted,
        .saturated = saturated,
        .lod = ChunksGetLodStats()
    };
}

void ChunksRenderCoverageCommit(const ChunkRenderCoverageStats *snapshot)
{
    if (snapshot) committedRenderCoverage = *snapshot;
}

ChunkRenderCoverageStats ChunksGetRenderCoverageStats(void)
{
    return committedRenderCoverage;
}

void ChunksResetLodState(void)
{
    haveCubeFocus = false;
    chunkLodTargetChanges = 0u;
    chunkLodCoarseAllowed = false;
    committedRenderCoverage = (ChunkRenderCoverageStats){ 0 };
    renderCoverageFrameSequence = 0u;
}

#ifdef CHUNKS_TESTING
void ChunksTestUpdateLodTargets(Vector3 focusPosition, bool coarseAllowed)
{
    ChunksUpdateLodTargets(focusPosition, coarseAllowed);
}
#endif
