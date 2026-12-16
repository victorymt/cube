#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"
#include "world/chunks.h"
#include "world/terrain_cube_structures.h"
#include "world/surface_topology.h"
#include "world/terrain_cube_flora.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool GenerateCubeJob(const TerrainCubeContext *context,
                            SurfaceCubeChunkKey key, Chunk *staging,
                            ChunkGenScope scope, int sectionY)
{
    if (scope == CHUNK_GEN_SCOPE_COLUMN)
        return TerrainCubeGenerateChunk(context, key, staging);
    return scope == CHUNK_GEN_SCOPE_SECTION &&
        TerrainCubeGenerateChunkSection(context, staging, sectionY);
}

bool TerrainCubePrepareJob(TerrainCubeContext *context,
                           SurfaceCubeChunkKey key, ChunkGenJob *job)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!job || job->inUse || job->running || job->done || job->queued ||
        job->completionQueued || job->columnResult || job->cubeContext || !snapshot ||
        !SurfaceCubeChunkKeyIsValid(key) || key.bodyId != snapshot->context.bodyId ||
        (snapshot->context.kind == WORLD_SURFACE_HOME && key.bodyId != 0) ||
        (snapshot->context.kind == WORLD_SURFACE_PLANET && key.bodyId == 0) ||
        (job->scope != CHUNK_GEN_SCOPE_COLUMN && job->scope != CHUNK_GEN_SCOPE_SECTION) ||
        (job->scope == CHUNK_GEN_SCOPE_SECTION &&
         (job->sectionY < TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT ||
          job->sectionY >= SURFACE_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT))) return false;
    TerrainCubeContext *retained = TerrainCubeContextRetain(context);
    if (!retained) return false;
    job->cubeContext = retained;
    job->generateCube = GenerateCubeJob;
    job->releaseCube = TerrainCubeContextRelease;
    job->cubeGrid = true;
    job->spherical = true;
    job->cubeKey = key;
    job->worldGeneration = TerrainCubeContextGeneration(context);
    job->surfaceAddress = (SurfaceAddress){key.bodyId, key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, 0};
    job->cx = key.u;
    job->cz = key.v;
    return true;
}

/* Fills one section with its procedural base terrain and marks it resolved.
 *
 * A section object can already exist while it is not yet resolved: the tree and
 * cover stages create sections through ChunkGetSection(..., true) and write
 * single blocks into them. Refusing that case left such a section permanently
 * unresolved, and every later request then reported it ready because the object
 * existed. Those sections also held the only tree blocks above the ground shell,
 * so the base merge fills air cells only and never overwrites them. */
static bool GenerateCubeSectionBase(const TerrainCubeContext *context,
                                    Chunk *staging, int sectionY)
{
    if (!staging || staging->loaded || !staging->cubeGrid || !staging->spherical ||
        ChunkTerrainSectionIsResolved(staging, sectionY)) return false;
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    if (!TerrainCubeGenerateSection(context, staging->cubeKey, sectionY, blocks)) return false;
    ChunkSection *section = ChunkGetSection(staging, sectionY, false);
    bool any = section != NULL;
    for (int u = 0; u < CHUNK_SIZE; u++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int v = 0; v < CHUNK_SIZE; v++) {
                if (blocks[u][y][v] == BLOCK_AIR) continue;
                any = true;
                if (!section) {
                    section = ChunkGetSection(staging, sectionY, true);
                    if (!section) return false;
                }
                /* Blocks already written into this section by the decoration
                 * stages win: the base only fills what is still air. */
                if (section->blocks[u][y][v] == BLOCK_AIR)
                    section->blocks[u][y][v] = blocks[u][y][v];
            }
    if (any) {
        section->dirty = true;
        if (!section->dirtyStamp) section->dirtyStamp = 1;
    }
    return ChunkMarkTerrainSectionResolved(staging, sectionY);
}

/* Every section the decoration stages materialized must end up resolved, or the
 * streaming layer reports it ready forever and never bases it. */
static bool ResolveDecoratedSections(const TerrainCubeContext *context,
                                     Chunk *staging)
{
    for (int i = 0; i < staging->sectionCount; i++) {
        int sectionY = staging->sections[i]->sectionY;
        if (ChunkTerrainSectionIsResolved(staging, sectionY)) continue;
        if (!GenerateCubeSectionBase(context, staging, sectionY)) return false;
    }
    return true;
}

typedef struct StructureTarget {
    const TerrainCubeContext *context;
    Chunk *staging;
} StructureTarget;

static bool WriteStructureBlock(void *data, SurfaceAddress cell, BlockType block)
{
    StructureTarget *target = data;
    /* A structure op that leaves this chunk is not this chunk's to write. The
     * previous implementation checked this before writing; without it a wrong
     * unfold base would silently land the block in a neighbouring chunk. */
    SurfaceCubeChunkKey cellKey;
    if (!SurfaceCubeChunkAt(cell, &cellKey) ||
        !SurfaceCubeChunkKeyEqual(cellKey, target->staging->cubeKey)) return true;
    int section = SurfaceSectionYFromBlockY(cell.radial);
    if (!ChunkTerrainSectionIsResolved(target->staging, section) &&
        !GenerateCubeSectionBase(target->context, target->staging, section)) return false;
    return ChunkSetLocalBlock(target->staging, cell.u % CHUNK_SIZE, cell.radial,
                              cell.v % CHUNK_SIZE, block);
}

static bool GenerateCubeStructures(const TerrainCubeContext *context,
                                   Chunk *staging, int sectionY)
{
    StructureTarget target = {context, staging};
    int minY = sectionY == INT_MIN ? TERRAIN_CUBE_MIN_RADIAL : sectionY * SURFACE_SECTION_HEIGHT;
    int maxY = sectionY == INT_MIN ? SURFACE_MAX_Y_EXCLUSIVE : minY + SURFACE_SECTION_HEIGHT;
    return TerrainCubeVisitStructures(context, staging->cubeKey, minY, maxY,
                                     WriteStructureBlock, &target);
}

/* A section job runs four stages over the same chunk. Each of the base, cover
 * and structure stages samples that chunk's 256 columns, and the sample is a
 * pure function of the immutable context plus the cell, so priming the block
 * once turns the repeats into array reads. Trees still sample neighbours; those
 * lookups miss the block and are computed directly. */
bool TerrainCubeGenerateChunkSection(const TerrainCubeContext *context,
                                     Chunk *staging, int sectionY)
{
    bool primed = staging &&
        TerrainCubeColumnsPrime(context, staging->cubeKey);
    bool ok = primed &&
        GenerateCubeSectionBase(context, staging, sectionY) &&
        TerrainCubeGenerateHomeCover(context, staging, sectionY) &&
        TerrainCubeGenerateHomeTrees(context, staging, sectionY) &&
        GenerateCubeStructures(context, staging, sectionY) &&
        ResolveDecoratedSections(context, staging);
    TerrainCubeColumnsDrop();
    return ok;
}

// The union of exposed solid walls in a connected square is contiguous
// between its lowest and highest ground samples. Water above the floor is
// a separate band. A high plateau must not allocate its buried sea level.
enum { WATER_SURFACE_DEPTH = 6 * SURFACE_SECTION_HEIGHT };
typedef struct SurfaceBand { int first, last; } SurfaceBand;

static void IncludeHeight(SurfaceBand *band, int height)
{
    int section = SurfaceSectionYFromBlockY(height);
    if (section < band->first) band->first = section;
    if (section > band->last) band->last = section;
}

static bool GenerateBand(const TerrainCubeContext *context, Chunk *staging,
                         SurfaceBand band)
{
    if (band.first > band.last) return true;
    int first = band.first - 1, last = band.last + 1;
    if (first < SURFACE_SECTION_MIN_Y) first = SURFACE_SECTION_MIN_Y;
    if (last >= SURFACE_SECTION_MAX_Y_EXCLUSIVE) last = SURFACE_SECTION_MAX_Y_EXCLUSIVE - 1;
    for (int sy = first; sy <= last; ++sy)
        if (!ChunkTerrainSectionIsResolved(staging, sy) &&
            !GenerateCubeSectionBase(context, staging, sy)) return false;
    return true;
}

static bool GenerateExposedShell(const TerrainCubeContext *context, Chunk *staging)
{
    SurfaceBand ground = {INT_MAX, INT_MIN}, water = ground;
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        SurfaceAddress cell = staging->surfaceAddress;
        cell.u += u;
        cell.v += v;
        TerrainCubeColumn column;
        if (!TerrainCubeSampleColumn(context, cell, &column)) return false;
        const SurfaceTerrainSample *s = &column.terrain;
        int top = (int)lroundf(s->elevation);
        int liquid = (int)s->seaLevel;
        if (s->landform.hasWater && s->landform.waterLevel > liquid)
            liquid = (int)floorf(s->landform.waterLevel);
        if (liquid >= 0 && liquid > top) {
            IncludeHeight(&water, liquid);
            // A submerged abyss is invisible from the surface. Diving requests
            // the player's section and its neighbors through the normal queue.
            // A falling sheet is visible from the side at its full height.
            if (s->landform.kind == LANDFORM_RIVER) IncludeHeight(&water,top+1);
            else if (liquid - top > WATER_SURFACE_DEPTH) continue;
        }
        IncludeHeight(&ground, top);
        if (u && v && u != CHUNK_SIZE-1 && v != CHUNK_SIZE-1) continue;
        // Only exposed boundary cells need the neighboring floor. Integer
        // transport works across a fold and never samples a diagonal.
        for (int side = 0; side < 4; ++side) {
            if ((side < 2 ? u : v) != ((side & 1) ? CHUNK_SIZE - 1 : 0)) continue;
            SurfaceAddress other;
            TerrainCubeColumn across;
            if (!SurfaceCubeCellNeighbor(cell, (SurfaceCubeEdge)side, &other, NULL) ||
                !TerrainCubeSampleColumn(context, other, &across)) return false;
            int low = (int)lroundf(across.terrain.elevation);
            if (liquid >= 0 && low < liquid - WATER_SURFACE_DEPTH)
                low = liquid - WATER_SURFACE_DEPTH;
            if (low < top - SURFACE_SECTION_HEIGHT) IncludeHeight(&ground, low + 1);
        }
    }
    return GenerateBand(context, staging, ground) && GenerateBand(context, staging, water);
}

bool TerrainCubeGenerateChunk(const TerrainCubeContext *context,
                              SurfaceCubeChunkKey key, Chunk *staging)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!snapshot || !staging || staging->loaded || staging->sectionCount ||
        staging->resolvedTerrainSectionCount || !SurfaceCubeChunkKeyIsValid(key) ||
        key.bodyId != snapshot->context.bodyId) return false;
    staging->spherical = true;
    staging->cubeGrid = true;
    staging->cubeKey = key;
    staging->cubeWorldGeneration = TerrainCubeContextGeneration(context);
    staging->surfaceAddress = (SurfaceAddress){key.bodyId, key.face,
        key.u*CHUNK_SIZE, key.v*CHUNK_SIZE, 0};
    /* Sample the chunk's columns once and let every later stage read them: the
     * coverage sweep below, each base section, cover, and any section the
     * decoration stages materialize. Without this the same 256 columns are
     * sampled once per stage and once per section. */
    if (!TerrainCubeColumnsPrime(context, key)) return false;
    bool ok = GenerateExposedShell(context, staging) &&
        TerrainCubeGenerateHomeCover(context, staging, INT_MIN) &&
        TerrainCubeGenerateHomeTrees(context, staging, INT_MIN) &&
        GenerateCubeStructures(context, staging, INT_MIN) &&
        ResolveDecoratedSections(context, staging);
    TerrainCubeColumnsDrop();
    return ok;
}

// Only used on a short list of spawn sites before live streaming starts.
// Ask the final section generator, including structures, for the same
// support and headroom a player will meet on their first frame.
bool TerrainCubeSpawnClear(const TerrainCubeContext *ctx, SurfaceAddress ground)
{
    if (!ctx || !SurfaceAddressIsValid(ground)) return false;
    bool clear = true;
    Chunk *scratch = calloc(1, sizeof(*scratch));
    if (!scratch) return false;
    scratch->cubeGrid = scratch->spherical = true;
    clear = SurfaceCubeChunkAt(ground, &scratch->cubeKey);
    int u = ground.u % CHUNK_SIZE, v = ground.v % CHUNK_SIZE;
    // Keep the check inside one chunk. The map search has many alternatives
    // and can move a few cells sideways when a candidate straddles a seam.
    if (u < 2 || v < 2 || u >= CHUNK_SIZE-2 || v >= CHUNK_SIZE-2) clear = false;
    int top = ground.radial + 4;
    for (int sy = SurfaceSectionYFromBlockY(ground.radial);
         clear && sy <= SurfaceSectionYFromBlockY(top); ++sy)
        clear = TerrainCubeGenerateChunkSection(ctx,scratch,sy);
    if (clear) {
        WorldCell floor = ChunkGetLocalCell(scratch,u,ground.radial,v);
        clear = floor.block != BLOCK_AIR && !floor.waterVolume;
    }
    for (int x = u-2; clear && x <= u+2; ++x)
        for (int z = v-2; clear && z <= v+2; ++z)
            for (int y = ground.radial+1; clear && y <= top; ++y) {
                WorldCell cell = ChunkGetLocalCell(scratch,x,y,z);
                if (cell.waterVolume ||
                    (cell.block != BLOCK_AIR && !WorldCellBlockIsPlant(cell.block))) clear = false;
            }
    ChunkClearBlockStorage(scratch);
    free(scratch);
    return clear;
}
