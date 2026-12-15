#include "world/surface_lod_cache.h"
#include "world/surface_coverage.h"
#include "world/surface_lod.h"
#include "world/world_cube.h"
#include "world/world_state.h"
#include "world/world_surface_snapshot.h"

#include <math.h>
#include <stdlib.h>

// A complete replacement is always available before a local column leaves.
// Remember exactly the halo keys read by the mesh builder, including folded
// diagonals at face boundaries. Edits invalidate both sides of a seam.
typedef struct LiveTile {
    Chunk snapshot;
    uint64_t revision, touched, selected;
    struct LiveTile *next;
    SurfaceCubeChunkKey halo[9];
    uint64_t haloRevision[9];
    int neighbors;
    bool local;
} LiveTile;

static LiveTile *tiles[SURFACE_FACE_COUNT][SURFACE_FACE_CHUNKS][SURFACE_FACE_CHUNKS];
static LiveTile *cache, *building;
static uint64_t generation, frame;
static bool incomplete;
static void Sweep(bool all)
{
    LiveTile **link = &cache;
    while (*link) {
        LiveTile *tile = *link;
        if (!all && tile->touched == frame) {
            link = &tile->next;
            continue;
        }
        SurfaceCubeChunkKey key = tile->snapshot.cubeKey;
        tiles[key.face][key.u][key.v] = NULL;
        *link = tile->next;
        ChunkClearBlockStorage(&tile->snapshot);
        free(tile);
    }
}

void SurfaceLodClearWindow(void)
{
    Sweep(true);
    ChunksDebugDelayUpload(NULL, 0);
}

static LiveTile *Acquire(SurfaceCubeChunkKey key)
{
    LiveTile **slot = &tiles[key.face][key.u][key.v];
    LiveTile *tile = *slot;
    if (!tile) {
        tile = calloc(1, sizeof(*tile));
        if (!tile) return NULL;
        tile->next = cache;
        *slot = cache = tile;
    }
    if (tile->touched == frame) return tile;
    uint64_t revision = WorldCubeColumnRevision(key);
    if (!tile->snapshot.cubeGrid || tile->revision != revision) {
        ChunkClearBlockStorage(&tile->snapshot);
        tile->snapshot = (Chunk){0};
        if (!SurfaceLodSnapshot(key, &tile->snapshot)) {
            tile->snapshot.cubeGrid = false;
            tile->snapshot.cubeKey = key;
            return NULL;
        }
        tile->revision = revision;
    }
    tile->touched = frame;
    return tile;
}

static const Chunk *Lookup(SurfaceCubeChunkKey key)
{
    LiveTile *tile = Acquire(key);
    if (!tile) { incomplete = true; return NULL; }
    if (tile != building) {
        for (int i = 0; i < building->neighbors; i++)
            if (SurfaceCubeChunkKeyEqual(building->halo[i], key)) return &tile->snapshot;
        if (building->neighbors == 9) { incomplete = true; return NULL; }
        building->haloRevision[building->neighbors] = tile->revision;
        building->halo[building->neighbors++] = key;
    }
    return &tile->snapshot;
}

static bool PrepareTile(LiveTile *tile)
{
    if (tile->snapshot.loaded) {
        for (int i = 0; i < tile->neighbors; i++) {
            LiveTile *other = Acquire(tile->halo[i]);
            if (!other) return false;
            if (tile->haloRevision[i] != other->revision) tile->snapshot.loaded = false;
        }
    }
    if (!tile->snapshot.loaded) {
        building = tile;
        tile->neighbors = 0;
        incomplete = false;
        if (!SurfaceLodUpload(&tile->snapshot, Lookup) || incomplete) return false;
    }
    return true;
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
    Vector3 direction = SurfaceDirectionFromMapCoordinates(world.originX + camera.x, world.originZ + camera.z);
    SurfaceCubeCoverageResult result;
    if (!SurfaceCoverageCollect(world.bodyId, (SurfaceVector){direction.x,direction.y,direction.z},
        radius * CHUNK_SIZE, wanted, SURFACE_COVERAGE_MAX_CANDIDATES, &result) ||
        result.saturated) return NULL;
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
    stats->liveRequested = result.admitted;
    for (unsigned i = 0; i < result.admitted; i++) {
        SurfaceCubeChunkKey key = wanted[i].key;
        LiveTile *tile = Acquire(key);
        if (!tile || !PrepareTile(tile)) { stats->liveMissing++; continue; }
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
    if (stats->liveMissing || stats->liveDuplicates) {
        Sweep(true);
        return NULL;
    }
    Sweep(false);
    return sources;
}
