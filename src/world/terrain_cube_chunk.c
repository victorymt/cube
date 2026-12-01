#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"
#include "world/chunks.h"
#include "world/terrain_cube_structures.h"
#include "world/surface_topology.h"
#include "world/terrain_cube_flora.h"

#include <limits.h>
#include <math.h>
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
    int maxY = sectionY == INT_MIN ? SURFACE_GENERATION_MAX_Y_EXCLUSIVE : minY + SURFACE_SECTION_HEIGHT;
    return TerrainCubeVisitStructures(context, staging->cubeKey, minY, maxY,
                                     WriteStructureBlock, &target);
}

/* A section job runs four stages over the same chunk. Each of the base, cover
 * and structure stages samples that chunk's 1024 columns, and the sample is a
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
     * decoration stages materialize. Without this the same 1024 columns are
     * sampled once per stage and once per section. */
    if (!TerrainCubeColumnsPrime(context, key)) return false;
    enum {FIRST = TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT,
          LAST = SURFACE_GENERATION_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT};
    bool required[LAST - FIRST] = {false};
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        TerrainCubeColumn column;
        SurfaceAddress cell = {key.bodyId, key.face, key.u*CHUNK_SIZE + u, key.v*CHUNK_SIZE + v, 0};
        if (!TerrainCubeSampleColumn(context, cell, &column)) {
            TerrainCubeColumnsDrop();
            return false;
        }
        float surfaces[] = {column.terrain.elevation, column.terrain.seaLevel,
            column.terrain.landform.hasWater ? column.terrain.landform.waterLevel : column.terrain.elevation};
        for (unsigned i = 0; i < sizeof(surfaces)/sizeof(surfaces[0]); i++) {
            if (i == 1 && surfaces[i] < 0) continue;
            int center = (int)floorf(surfaces[i]/SURFACE_SECTION_HEIGHT);
            for (int sectionY = center - 1; sectionY <= center + 1; sectionY++)
                if (sectionY >= FIRST && sectionY < LAST) required[sectionY - FIRST] = true;
        }
    }
    bool ok = true;
    for (int sectionY = FIRST; sectionY < LAST && ok; sectionY++)
        if (required[sectionY - FIRST])
            ok = GenerateCubeSectionBase(context, staging, sectionY);
    ok = ok &&
        TerrainCubeGenerateHomeCover(context, staging, INT_MIN) &&
        TerrainCubeGenerateHomeTrees(context, staging, INT_MIN) &&
        GenerateCubeStructures(context, staging, INT_MIN) &&
        ResolveDecoratedSections(context, staging);
    TerrainCubeColumnsDrop();
    return ok;
}
