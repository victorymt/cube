#include "world/surface_lod_cache.h"
#include "world/surface_coverage.h"
#include "world/surface_lod.h"
#include "world/world_cube.h"
#include "world/world_state.h"
#include "world/world_surface_snapshot.h"

#include <math.h>
#include <stdlib.h>

// Prepare an extra ring before the camera crosses the live boundary.
// Remember exactly the halo keys read by the mesh builder, including folded
// diagonals at face boundaries. Edits invalidate both sides of a seam.
typedef struct LiveTile {
    Chunk snapshot;
    SurfaceLodJob *job;
    uint64_t revision, touched, selected, prepared;
    struct LiveTile *next, *bucketNext;
    SurfaceCubeChunkKey halo[9];
    uint64_t haloRevision[9];
    int neighbors;
    bool local;
} LiveTile;

// The cache is proportional to the active columns and their halo. Lookup
// includes the body so overlapping requests cannot alias across worlds.
enum { BUCKET_COUNT = 2 * SURFACE_COVERAGE_MAX_CANDIDATES };
static LiveTile *buckets[BUCKET_COUNT];
static LiveTile *cache;
static uint64_t generation, frame;
static unsigned generating, meshing;
static struct { unsigned uploads, captures, errors; double start; } budget;

static LiveTile **FindTile(SurfaceCubeChunkKey key)
{
    LiveTile **slot = &buckets[SurfaceCubeChunkKeyHash(key) % BUCKET_COUNT];
    while (*slot && !SurfaceCubeChunkKeyEqual(key, (*slot)->snapshot.cubeKey))
        slot = &(*slot)->bucketNext;
    return slot;
}

static void Cancel(LiveTile *tile)
{
    if (!tile->job) return;
    if (tile->snapshot.cubeGrid) meshing--;
    else generating--;
    SurfaceLodCancel(tile->job);
    tile->job = NULL;
}

static void Sweep(bool all)
{
    LiveTile **link = &cache;
    while (*link) {
        LiveTile *tile = *link;
        if (!all && tile->touched == frame) {
            // Halo-only columns no longer need a mesh ticket. Leaving an
            // unpolled one here could eventually occupy every mesh slot.
            if (tile->prepared != frame && tile->snapshot.cubeGrid) Cancel(tile);
            link = &tile->next;
            continue;
        }
        SurfaceCubeChunkKey key = tile->snapshot.cubeKey;
        *FindTile(key) = tile->bucketNext;
        *link = tile->next;
        Cancel(tile);
        ChunkClearBlockStorage(&tile->snapshot);
        free(tile);
    }
}

void SurfaceLodClearWindow(void)
{
    Sweep(true);
    SurfaceLodStop();
    ChunksDebugDelayUpload(NULL, 0);
}

static LiveTile *Acquire(SurfaceCubeChunkKey key)
{
    LiveTile **slot = FindTile(key);
    LiveTile *tile = *slot;
    if (!tile) {
        tile = calloc(1, sizeof(*tile));
        if (!tile) return NULL;
        tile->snapshot.cubeKey = key;
        tile->next = cache;
        *slot = cache = tile;
    }
    if (tile->touched == frame) return tile;
    tile->touched = frame;
    uint64_t revision = WorldCubeColumnRevision(key);
    if (tile->snapshot.cubeGrid && tile->revision != revision) {
        Cancel(tile);
        ChunkClearBlockStorage(&tile->snapshot);
        tile->snapshot = (Chunk){.cubeKey = key};
        tile->neighbors = 0;
    }
    if (!tile->snapshot.cubeGrid) {
        if (tile->job) {
            bool ok = SurfaceLodPoll(&tile->job, &tile->snapshot);
            if (!tile->job) {
                generating--;
                if (!ok) budget.errors++;
                tile->revision = revision;
            }
        } else if (generating < 48) {
            tile->job = SurfaceLodGenerate(key);
            if (tile->job) generating++;
            else budget.errors++;
        }
    }
    return tile;
}

static const Chunk *Lookup(SurfaceCubeChunkKey key)
{
    LiveTile *tile = *FindTile(key);
    return tile && tile->snapshot.cubeGrid ? &tile->snapshot : NULL;
}

// Match CaptureCubeBoundaryFrom, including the U-then-transported-V
// diagonal at a folded corner. Resolve the halo before copying any cells.
static bool Halo(LiveTile *tile)
{
    if (!tile->neighbors) {
        for (int u = -1; u <= 1; u++) for (int v = -1; v <= 1; v++) {
            if (!u && !v) continue;
            SurfaceAddress cell = tile->snapshot.surfaceAddress;
            if (u > 0) cell.u += CHUNK_SIZE - 1;
            if (v > 0) cell.v += CHUNK_SIZE - 1;
            if (!SurfaceCellOffset(cell, u, v, 0, &cell) ||
                !SurfaceCubeChunkAt(cell, &tile->halo[tile->neighbors])) {
                tile->neighbors = 0;
                budget.errors++;
                return false;
            }
            tile->neighbors++;
        }
    }
    bool complete = true;
    for (int i = 0; i < tile->neighbors; i++) {
        LiveTile *other = Acquire(tile->halo[i]);
        if (!other || !other->snapshot.cubeGrid) complete = false;
        if (!other || !other->snapshot.cubeGrid || tile->haloRevision[i] != other->revision) {
            Cancel(tile);
            tile->snapshot.loaded = false;
        }
        if (other) tile->haloRevision[i] = other->revision;
    }
    return complete;
}

static bool PrepareTile(LiveTile *tile)
{
    tile->prepared = frame;
    if (!tile->snapshot.cubeGrid || !Halo(tile)) return false;
    if (tile->snapshot.loaded) return true;
    if (tile->job) {
        if (budget.uploads >= 24 || (budget.uploads && GetTime()-budget.start >= .002)) return false;
        bool ok = SurfaceLodPoll(&tile->job, &tile->snapshot);
        if (!tile->job) {
            meshing--;
            budget.uploads++;
            if (!ok) budget.errors++;
        }
        return ok;
    }
    if (meshing < 32 && budget.captures < 24 &&
        (!budget.captures || GetTime()-budget.start < .002)) {
        tile->job = SurfaceLodMesh(&tile->snapshot, Lookup);
        if (tile->job) meshing++;
        else budget.errors++;
        budget.captures++;
    }
    return false;
}

static bool ResidentHalo(const LiveTile *tile)
{
    for (int i = 0; i < tile->neighbors; i++) {
        const Chunk *neighbor = FindCubeChunk(tile->halo[i]);
        if (!neighbor || !neighbor->loaded || neighbor->cubeWorldGeneration != generation)
            return false;
    }
    return true;
}

const SurfaceLodSources *SurfaceLodWindow(Vector3 camera, int radius, int range,
                                         ChunkRenderCoverageStats *stats)
{
    static SurfaceCubeCoverageCandidate wanted[SURFACE_COVERAGE_MAX_CANDIDATES];
    static SurfaceLodSources sources[SURFACE_COVERAGE_MAX_CANDIDATES];
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    if (generation != WorldCurrentGeneration()) {
        SurfaceLodClearWindow();
        generation = WorldCurrentGeneration();
    }
    if (!world.active || world.kind != WORLD_SURFACE_HOME || WorldTerrainMode() != TERRAIN_VARIED)
        return NULL;
    SurfaceFrame reference = SurfaceFrameAtMapCoordinates(world.bodyId,
        (double)world.originX+camera.x, (double)world.originZ+camera.z, 0);
    Vector3 direction = reference.up;
    // Only the geometric candidates are reusable. Re-evaluate edits,
    // pending work and local availability even for a stationary camera.
    static struct {
        uint64_t generation;
        Vector3 direction;
        int radius;
        unsigned admitted, prefetch;
    } last;
    static SurfaceCubeCoverageCandidate ahead[SURFACE_COVERAGE_MAX_CANDIDATES];
    if (last.generation != generation || last.radius != radius ||
        last.direction.x != direction.x || last.direction.y != direction.y ||
        last.direction.z != direction.z) {
        SurfaceCubeCoverageResult fresh = {0};
        last.radius = -1;
        if (radius && (!SurfaceCoverageCollect(world.bodyId, (SurfaceVector){direction.x,direction.y,direction.z},
            (radius + 1) * CHUNK_SIZE, wanted, SURFACE_COVERAGE_MAX_CANDIDATES, &fresh) ||
            fresh.saturated)) return NULL;
        last.admitted = last.prefetch = 0;
        for (unsigned i = 0; i < fresh.admitted; i++) {
            if (wanted[i].minimumDistance > radius * CHUNK_SIZE + 1e-7)
                ahead[last.prefetch++] = wanted[i];
            else wanted[last.admitted++] = wanted[i];
        }
        last.generation = generation;
        last.radius = radius;
        last.direction = direction;
    }
    SurfaceCubeCoverageResult result = {.admitted = last.admitted};
    // Edited columns keep their full vertical spans even outside the live
    // radius. Include their four neighbors so a cut on an edge exposes the
    // matching face and a floating edit never fills the gap beneath it.
    SurfaceVector focus = {direction.x, direction.y, direction.z};
    // Coverage candidates report arc length. Selection measures a chord at
    // the reference radius, so convert once before comparing edits.
    double diameter = 2.0 * SURFACE_RADIUS_BLOCKS;
    double arcLimit = diameter * asin(fmin(1.0, range * CHUNK_SIZE / diameter));
    for (unsigned i = 0; i < WorldCubeEditCount(); i++) {
        WorldBlockAddress edit;
        WorldCell cell;
        SurfaceCubeChunkKey key;
        SurfaceCubeCoverageCandidate candidate;
        if (!WorldCubeCellEditAt(i, &edit, &cell) || edit.at.surface.bodyId != world.bodyId ||
            !SurfaceCubeChunkAt(edit.at.surface, &key) ||
            !SurfaceCubeChunkDistance(key, focus, &candidate) ||
            candidate.minimumDistance > arcLimit) continue;
        for (int side = -1; side < 4; side++) {
            SurfaceCubeChunkKey neighbor = key;
            if (side >= 0 && (!SurfaceCubeChunkNeighbor(key, side, &neighbor, NULL) ||
                              !SurfaceCubeChunkDistance(neighbor, focus, &candidate))) continue;
            unsigned j = 0;
            while (j < result.admitted && !SurfaceCubeChunkKeyEqual(neighbor,wanted[j].key)) j++;
            if (j < result.admitted) continue;
            if (j == SURFACE_COVERAGE_MAX_CANDIDATES) { stats->farMissing++; continue; }
            wanted[result.admitted++] = candidate;
            stats->farEdited++;
        }
    }
    frame++;
    budget.uploads = budget.captures = budget.errors = 0;
    budget.start = GetTime();
    stats->liveRequested = result.admitted;
    for (unsigned i = 0; i < result.admitted; i++) {
        SurfaceCubeChunkKey key = wanted[i].key;
        LiveTile *tile = Acquire(key);
        sources[i] = (SurfaceLodSources){0};
        if (!tile) { stats->liveMissing++; continue; }
        if (!PrepareTile(tile)) { stats->livePending++; continue; }
        if (tile->selected == frame) { stats->liveDuplicates++; continue; }
        Chunk *local = FindCubeChunk(key);
        sources[i] = (SurfaceLodSources){
            .backup = &tile->snapshot, .local = local,
            .haloReady = local && ResidentHalo(tile), .held = ChunksDebugUploadHeld(key),
            .hadOwner = tile->selected && tile->selected + 1 == frame,
            .previousLocal = tile->local, .usesLocal = &tile->local,
            .distance = wanted[i].minimumDistance, .centerDistance = wanted[i].centerDistance
        };
        tile->selected = frame;
    }
    for (unsigned i = 0; i < last.prefetch; i++) {
        LiveTile *tile = Acquire(ahead[i].key);
        if (tile && tile->selected != frame) PrepareTile(tile);
    }
    stats->liveMissing += budget.errors;
    Sweep(false);
    return sources;
}
