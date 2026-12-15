#include "world/surface_lod.h"
#include "world/chunks_internal.h"
#include "world/surface_cube_contract.h"
#include "world/terrain_cube.h"
#include "world/world_cube.h"

#include <stdlib.h>

void SurfaceLodRelease(SurfaceLodPatch *patch)
{
    if (!patch) return;
    free(patch->roots);
    free(patch->runs);
    free(patch->columns);
    free(patch);
}

const SurfaceLodRun *SurfaceLodAt(const SurfaceLodPatch *patch,
                                  SurfaceLodColumn column, int radial)
{
    for (unsigned i = 0; i < column.count; i++) {
        const SurfaceLodRun *run = patch->runs + column.first + i;
        if (radial < run->bottom) break;
        if (radial < run->top) return run;
    }
    return NULL;
}

static bool Append(SurfaceLodPatch *patch, SurfaceLodColumn *column,
                   int y, WorldCell cell, uint32_t root)
{
    if (column->count) {
        SurfaceLodRun *last = patch->runs + patch->runCount - 1;
        if (last->top == y && last->block == cell.block &&
            last->water == cell.waterVolume && last->root == root) {
            last->top++;
            return true;
        }
    }
    if (patch->runCount % 65536 == 0) {
        size_t size = (size_t)patch->runCount + 65536;
        if (size > UINT32_MAX) return false;
        SurfaceLodRun *runs = realloc(patch->runs, size * sizeof(*runs));
        if (!runs) return false;
        patch->runs = runs;
    }
    patch->runs[patch->runCount++] = (SurfaceLodRun){
        y, y + 1, cell.block, cell.waterVolume, root
    };
    column->count++;
    return true;
}

static bool Extract(SurfaceLodPatch *patch, Chunk *chunk, int x, int z)
{
    unsigned base = patch->rootCount;
    if (chunk->floraStructureCount) {
        unsigned count = base + chunk->floraStructureCount;
        SurfaceAddress *roots = realloc(patch->roots, count * sizeof(*roots));
        if (!roots) return false;
        patch->roots = roots;
        for (int i = 0; i < chunk->floraStructureCount; i++)
            roots[patch->rootCount++] = chunk->floraStructures[i].rootAddress;
    }
    int n = chunk->resolvedTerrainSectionCount;
    FloraStructureOwners *owners = calloc(n, sizeof(*owners));
    if (!owners) return false;
    for (int i = 0; i < n; i++) {
        int sy = chunk->resolvedTerrainSectionYs[i];
        const ChunkSection *section = ChunkGetSectionConst(chunk, sy);
        FloraStructureOwnersBuild(owners + i, section ? section->blocks : NULL,
            sy * SURFACE_SECTION_HEIGHT, 0, 0, &chunk->cubeKey,
            chunk->floraStructures, chunk->floraStructureCount);
    }
    bool ok = true;
    for (int u = 0; ok && u < CHUNK_SIZE; u++) {
        for (int v = 0; ok && v < CHUNK_SIZE; v++) {
            SurfaceLodColumn *column = patch->columns + (z+v)*patch->width + x+u;
            column->first = patch->runCount;
            for (int i = 0; ok && i < n; i++) {
                int bottom = chunk->resolvedTerrainSectionYs[i] * SURFACE_SECTION_HEIGHT;
                for (int j = 0; ok && j < SURFACE_SECTION_HEIGHT; j++) {
                    int owner = owners[i].cells[u][j][v];
                    WorldCell cell = {0};
                    if (!ChunkTryGetLocalCell(chunk, u, bottom+j, v, &cell) &&
                        ChunkGetSectionConst(chunk, chunk->resolvedTerrainSectionYs[i])) {
                        ok = false;
                        break;
                    }
                    ok = Append(patch, column, bottom+j, cell,
                                owner < 0 ? 0 : base + owner + 1);
                }
            }
        }
    }
    free(owners);
    return ok;
}

static bool ResolveEdits(const TerrainCubeContext *context, Chunk *chunk)
{
    for (unsigned i = 0; i < WorldCubeEditCount(); i++) {
        WorldBlockAddress edit;
        WorldCell cell;
        SurfaceCubeChunkKey key;
        if (!WorldCubeCellEditAt(i, &edit, &cell)) return false;
        if (!SurfaceCubeChunkAt(edit.at.surface, &key) ||
            !SurfaceCubeChunkKeyEqual(key, chunk->cubeKey)) continue;
        int sy = SurfaceSectionYFromBlockY(edit.at.surface.radial);
        if (!ChunkTerrainSectionIsResolved(chunk, sy) &&
            !TerrainCubeGenerateChunkSection(context, chunk, sy)) return false;
    }
    return WorldCubeApplyEdits(chunk);
}

SurfaceLodPatch *SurfaceLodCapture(SurfaceAddress origin, int width)
{
    const TerrainCubeContext *context = SurfaceCubeContractTerrain(WorldCurrentSurfaceContract());
    if (!context || TerrainCubeContextGeneration(context) != WorldCurrentGeneration() ||
        !SurfaceContractAddressIsValid(origin) || width <= 0 || width > SURFACE_FACE_BLOCKS ||
        width % CHUNK_SIZE || origin.u % CHUNK_SIZE || origin.v % CHUNK_SIZE ||
        origin.u + width > SURFACE_FACE_BLOCKS || origin.v + width > SURFACE_FACE_BLOCKS)
        return NULL;
    SurfaceLodPatch *patch = calloc(1, sizeof(*patch));
    if (!patch) return NULL;
    patch->origin = origin;
    patch->width = width;
    patch->columns = calloc(width * width, sizeof(*patch->columns));
    bool ok = patch->columns != NULL;
    for (int z = 0; ok && z < width; z += CHUNK_SIZE) {
        for (int x = 0; ok && x < width; x += CHUNK_SIZE) {
            SurfaceCubeChunkKey key = {origin.bodyId, origin.face,
                (origin.u+x)/CHUNK_SIZE, (origin.v+z)/CHUNK_SIZE};
            Chunk staging = {0};
            ok = TerrainCubeGenerateChunk(context, key, &staging) &&
                 ResolveEdits(context, &staging) && Extract(patch, &staging, x, z);
            ChunkClearBlockStorage(&staging);
        }
    }
    if (ok) return patch;
    SurfaceLodRelease(patch);
    return NULL;
}
