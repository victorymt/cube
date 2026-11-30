#include "world/terrain_cube.h"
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

static bool GenerateCubeSectionBase(const TerrainCubeContext *context,
                                    Chunk *staging, int sectionY)
{
    if (!staging || staging->loaded || !staging->cubeGrid || !staging->spherical ||
        ChunkTerrainSectionIsResolved(staging, sectionY) ||
        ChunkGetSectionConst(staging, sectionY)) return false;
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    if (!TerrainCubeGenerateSection(context, staging->cubeKey, sectionY, blocks)) return false;
    bool any = false;
    for (int u = 0; u < CHUNK_SIZE && !any; u++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT && !any; y++)
            for (int v = 0; v < CHUNK_SIZE; v++)
                if (blocks[u][y][v] != BLOCK_AIR) { any = true; break; }
    if (any) {
        ChunkSection *section = ChunkGetSection(staging, sectionY, true);
        if (!section) return false;
        memcpy(section->blocks, blocks, sizeof(blocks));
        section->dirty = true;
        section->dirtyStamp = 1;
    }
    return ChunkMarkTerrainSectionResolved(staging, sectionY);
}

typedef struct StructureTarget {
    const TerrainCubeContext *context;
    Chunk *staging;
} StructureTarget;

static bool WriteStructureBlock(void *data, SurfaceAddress cell, BlockType block)
{
    StructureTarget *target = data;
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

bool TerrainCubeGenerateChunkSection(const TerrainCubeContext *context,
                                     Chunk *staging, int sectionY)
{
    if (!GenerateCubeSectionBase(context, staging, sectionY) ||
        !TerrainCubeGenerateHomeCover(context, staging, sectionY) ||
        !TerrainCubeGenerateHomeTrees(context, staging, sectionY)) return false;
    return GenerateCubeStructures(context, staging, sectionY);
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
    enum {FIRST = TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT,
          LAST = SURFACE_GENERATION_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT};
    bool required[LAST - FIRST] = {false};
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        TerrainCubeColumn column;
        SurfaceAddress cell = {key.bodyId, key.face, key.u*CHUNK_SIZE + u, key.v*CHUNK_SIZE + v, 0};
        if (!TerrainCubeSampleColumn(context, cell, &column))
            return false;
        float surfaces[] = {column.terrain.elevation, column.terrain.seaLevel,
            column.terrain.landform.hasWater ? column.terrain.landform.waterLevel : column.terrain.elevation};
        for (unsigned i = 0; i < sizeof(surfaces)/sizeof(surfaces[0]); i++) {
            if (i == 1 && surfaces[i] < 0) continue;
            int center = (int)floorf(surfaces[i]/SURFACE_SECTION_HEIGHT);
            for (int sectionY = center - 1; sectionY <= center + 1; sectionY++)
                if (sectionY >= FIRST && sectionY < LAST) required[sectionY - FIRST] = true;
        }
    }
    for (int sectionY = FIRST; sectionY < LAST; sectionY++)
        if (required[sectionY - FIRST] &&
            !GenerateCubeSectionBase(context, staging, sectionY))
            return false;
    if (!TerrainCubeGenerateHomeCover(context, staging, INT_MIN) ||
        !TerrainCubeGenerateHomeTrees(context, staging, INT_MIN)) return false;
    return GenerateCubeStructures(context, staging, INT_MIN);
}
