#include "world/chunks_internal.h"

#include "world/flora_taxa.h"
#include "world/home_tree_shape.h"
#include "world/home_tree_wood.h"
#include "world/surface_pose.h"

#include <limits.h>
#include <math.h>

static bool BuildFloraMeshDataWithSnapshot(
    const unsigned short (*blocks)[CHUNK_SIZE], int height, int layerY,
    int chunkX, int chunkZ, const int faces[6][3],
    const int *nearbyTorchIndices, int nearbyTorchCount,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh)
{
    ChunkMeshBuildRequest request = {
        .blocks = blocks,
        .height = height,
        .layerY = layerY,
        .chunkX = chunkX,
        .chunkZ = chunkZ,
        .boundary = boundary,
        .plantsOnly = true,
        .faces = faces,
        .nearbyTorchIndices = nearbyTorchIndices,
        .nearbyTorchCount = nearbyTorchCount,
        .greedyMaxSpan = GREEDY_MESH_MAX_SPAN
    };
    return BuildChunkMeshData(&request, outMesh);
}

bool BuildFloraMeshData(
    const unsigned short (*blocks)[CHUNK_SIZE], int height, int layerY,
    int chunkX, int chunkZ, const int faces[6][3],
    const int *nearbyTorchIndices, int nearbyTorchCount, Mesh *outMesh)
{
    return BuildFloraMeshDataWithSnapshot(
        blocks, height, layerY, chunkX, chunkZ, faces,
        nearbyTorchIndices, nearbyTorchCount, NULL, outMesh);
}

static bool FloraStructureExpectedBlockAt(
    const FloraStructureInstance *structure,
    int worldX, int y, int worldZ, BlockType *outBlock)
{
    if (worldX < structure->minX || worldX > structure->maxX ||
        y < structure->minY || y > structure->maxY ||
        worldZ < structure->minZ || worldZ > structure->maxZ) return false;

    int base = structure->groundY + 1;
    int offsetX = worldX - structure->rootX;
    int offsetZ = worldZ - structure->rootZ;
    switch (structure->kind) {
    case FLORA_STRUCTURE_HOME_TREE:
        return HomeTreeShapeBlockAt(
            &(HomeTreeShapeSpec){
                .rootX = structure->rootX,
                .baseY = base,
                .rootZ = structure->rootZ,
                .taxonId = structure->taxonId,
                .shapeHash = structure->shapeHash,
                .primaryBlock = structure->primaryBlock,
                .accentBlock = structure->accentBlock
            },
            worldX, y, worldZ, outBlock);
    case FLORA_STRUCTURE_ALIEN_CANOPY: {
        int trunkHeight = structure->maxY - base - 1;
        int radius = structure->maxX - structure->rootX;
        int distance = abs(offsetX) + abs(offsetZ);
        if (offsetX == 0 && offsetZ == 0 &&
            y == base + trunkHeight + 1) {
            *outBlock = BLOCK_LUMINOUS_POD;
            return true;
        }
        if ((y == base + trunkHeight - 1 && distance <= radius + 1) ||
            (y == base + trunkHeight && distance < 2)) {
            *outBlock = structure->accentBlock;
            return true;
        }
        if (offsetX == 0 && offsetZ == 0 &&
            y >= base && y < base + trunkHeight) {
            *outBlock = structure->primaryBlock;
            return true;
        }
    } break;
    case FLORA_STRUCTURE_CRYSTAL: {
        int height = structure->maxY - base + 1;
        if (offsetX == 0 && offsetZ == 0 &&
            y >= base && y < base + height) {
            *outBlock = y == base + height - 1 ?
                        structure->accentBlock : structure->primaryBlock;
            return true;
        }
        bool branch = structure->shapeHash & 1u ?
            ((offsetX == -1 && offsetZ == 0 && y == base + 1) ||
             (offsetX == 1 && offsetZ == 0 && y == base)) :
            ((offsetX == 0 && offsetZ == -1 && y == base + 1) ||
             (offsetX == 0 && offsetZ == 1 && y == base));
        if (branch) {
            *outBlock = structure->accentBlock;
            return true;
        }
    } break;
    case FLORA_STRUCTURE_SPORE: {
        int stemHeight = structure->maxY - base - 1;
        int distance = abs(offsetX) + abs(offsetZ);
        if (offsetX == 0 && offsetZ == 0 &&
            y == base + stemHeight + 1) {
            *outBlock = BLOCK_LUMINOUS_POD;
            return true;
        }
        if (y == base + stemHeight && distance <= 1) {
            *outBlock = structure->accentBlock;
            return true;
        }
        if (offsetX == 0 && offsetZ == 0 &&
            y >= base && y < base + stemHeight) {
            *outBlock = structure->primaryBlock;
            return true;
        }
    } break;
    case FLORA_STRUCTURE_THERMAL_VENT: {
        int height = structure->maxY - base;
        if (offsetX == 0 && offsetZ == 1 && y == base + height) {
            *outBlock = structure->accentBlock;
            return true;
        }
        if (offsetX == 0 && offsetZ == 0 && y == base + height) {
            *outBlock = BLOCK_LUMINOUS_POD;
            return true;
        }
        if (abs(offsetX) == 1 && offsetZ == 0 && y == base) {
            *outBlock = BLOCK_SCORIA;
            return true;
        }
        if (offsetX == 0 && offsetZ == 0 &&
            y >= base && y < base + height) {
            *outBlock = structure->primaryBlock;
            return true;
        }
    } break;
    }
    return false;
}

static bool FloraStructureExpectedCubeBlockAt(
    const FloraStructureInstance *structure, int deltaU, int deltaV, int y,
    BlockType *outBlock)
{
    if (!structure || !outBlock || !structure->cubeNative ||
        deltaU < structure->minU || deltaU > structure->maxU ||
        deltaV < structure->minV || deltaV > structure->maxV ||
        y < structure->minY || y > structure->maxY) return false;
    if (structure->kind != FLORA_STRUCTURE_HOME_TREE) return false;
    int base = structure->groundY + 1;
    return HomeTreeShapeBlockAt(
        &(HomeTreeShapeSpec){
            .rootX = structure->rootX,
            .baseY = base,
            .rootZ = structure->rootZ,
            .taxonId = structure->taxonId,
            .shapeHash = structure->shapeHash,
            .primaryBlock = structure->primaryBlock,
            .accentBlock = structure->accentBlock
        },
        structure->rootX + deltaU, y, structure->rootZ + deltaV, outBlock);
}

static int FloraStructureOwnerAt(
    const FloraStructureInstance *structures, int structureCount,
    int worldX, int y, int worldZ, BlockType actualBlock)
{
    for (int index = structureCount - 1; index >= 0; index--) {
        if (structures[index].cubeNative) continue;
        BlockType expectedBlock = BLOCK_AIR;
        if (FloraStructureExpectedBlockAt(
                &structures[index], worldX, y, worldZ, &expectedBlock) &&
            actualBlock == expectedBlock) return index;
    }
    return -1;
}

void FloraStructureOwnersBuild(
    FloraStructureOwners *owners,
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount)
{
    if (!owners) return;
    for (int i = 0; i < MAX_CHUNK_FLORA_STRUCTURES; i++)
        owners->hasWood[i] = owners->hasLeaves[i] = false;
    for (int lx = 0; lx < CHUNK_SIZE; lx++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int lz = 0; lz < CHUNK_SIZE; lz++)
                owners->cells[lx][y][lz] = -1;
    if (!blocks || !structures || structureCount <= 0) return;
    int startX = chunkX * CHUNK_SIZE;
    int startZ = chunkZ * CHUNK_SIZE;
    for (int structureIndex = 0; structureIndex < structureCount;
         structureIndex++) {
        const FloraStructureInstance *structure = &structures[structureIndex];
        if (!structure->cubeNative) {
            for (int lx = 0; lx < CHUNK_SIZE; lx++)
                for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
                    for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                        BlockType actual = (BlockType)blocks[lx][y][lz];
                        if (FloraStructureOwnerAt(
                                structures, structureCount,
                                startX + lx, layerY + y, startZ + lz,
                                actual) == structureIndex)
                            owners->cells[lx][y][lz] = (int16_t)structureIndex;
                    }
            continue;
        }
        if (!cubeKey) continue;
        int first = structure->minY > layerY ? structure->minY : layerY;
        int last = layerY + SURFACE_SECTION_HEIGHT - 1;
        if (structure->maxY < last) last = structure->maxY;
        if (first > last) continue;
        /* Edge transport depends on U/V only. Resolve each column once. */
        for (int du = structure->minU; du <= structure->maxU; du++) {
            for (int dv = structure->minV; dv <= structure->maxV; dv++) {
                SurfaceAddress cell;
                SurfaceCubeChunkKey cellKey;
                if (!SurfaceCellOffset(structure->rootAddress, du, dv, first, &cell) ||
                    !SurfaceCubeChunkAt(cell, &cellKey) ||
                    !SurfaceCubeChunkKeyEqual(cellKey, *cubeKey)) continue;
                int lx = cell.u % CHUNK_SIZE, lz = cell.v % CHUNK_SIZE;
                for (int radial = first; radial <= last; radial++) {
                    int y = radial - layerY;
                    BlockType actual = (BlockType)blocks[lx][y][lz];
                    if (actual != structure->primaryBlock && actual != structure->accentBlock) continue;
                    BlockType expected;
                    if (!FloraStructureExpectedCubeBlockAt(
                            structure, du, dv, radial, &expected) ||
                        (BlockType)blocks[lx][y][lz] != expected) continue;
                    owners->cells[lx][y][lz] = (int16_t)structureIndex;
                }
            }
        }
    }
    if (!cubeKey) return;
    /* Resolve overlaps before deciding which parts survive this section. */
    for (int x = 0; x < CHUNK_SIZE; x++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int z = 0; z < CHUNK_SIZE; z++) {
                int i = owners->cells[x][y][z];
                if (i < 0 || i >= MAX_CHUNK_FLORA_STRUCTURES) continue;
                if (blocks[x][y][z] == structures[i].primaryBlock) owners->hasWood[i] = true;
                if (blocks[x][y][z] == structures[i].accentBlock) owners->hasLeaves[i] = true;
            }
}

bool ChunkFloraStructureOwnsBlock(
    const Chunk *chunk, int worldX, int y, int worldZ, BlockType block)
{
    return chunk && FloraStructureOwnerAt(
        chunk->floraStructures, chunk->floraStructureCount,
        worldX, y, worldZ, block) >= 0;
}

int ChunkFloraStructureOwnerAtBlock(
    const Chunk *chunk, int worldX, int y, int worldZ, BlockType block)
{
    return chunk ? FloraStructureOwnerAt(
        chunk->floraStructures, chunk->floraStructureCount,
        worldX, y, worldZ, block) : -1;
}

static int FloraStructureOwnerAtCubeCell(
    const FloraStructureInstance *structures, int structureCount,
    SurfaceAddress address, BlockType actualBlock)
{
    for (int index = structureCount - 1; index >= 0; index--) {
        const FloraStructureInstance *structure = &structures[index];
        if (!structure->cubeNative || address.radial < structure->minY ||
            address.radial > structure->maxY ||
            (actualBlock != structure->primaryBlock &&
             actualBlock != structure->accentBlock)) continue;
        SurfaceAddress root = structure->rootAddress;
        if (root.face == address.face && root.bodyId == address.bodyId) {
            BlockType expected;
            if (FloraStructureExpectedCubeBlockAt(structure, address.u - root.u,
                    address.v - root.v, address.radial, &expected) &&
                actualBlock == expected) return index;
            continue;
        }
        // Across a face edge the local U/V axes can rotate. Only the queried
        // radial layer can own this cell.
        for (int du = structure->minU; du <= structure->maxU; du++)
            for (int dv = structure->minV; dv <= structure->maxV; dv++) {
                SurfaceAddress candidate;
                BlockType expected;
                if (SurfaceCellOffset(root, du, dv, address.radial, &candidate) &&
                    SurfaceAddressEqual(candidate, address) &&
                    FloraStructureExpectedCubeBlockAt(structure, du, dv,
                        address.radial, &expected) && actualBlock == expected) return index;
            }
    }
    return -1;
}

const Chunk *ChunkFloraStructureOwnerChunkAtCubeCell(
    SurfaceAddress address, BlockType block, int *outOwner)
{
    if (outOwner) *outOwner = -1;
    SurfaceCubeChunkKey key;
    if (!SurfaceCubeChunkAt(address, &key)) return NULL;
    Chunk *chunk = FindCubeChunk(key);
    if (!chunk || !chunk->loaded) return NULL;
    int owner = FloraStructureOwnerAtCubeCell(
        chunk->floraStructures, chunk->floraStructureCount, address, block);
    if (owner >= 0 && outOwner) *outOwner = owner;
    return owner >= 0 ? chunk : NULL;
}

bool ChunkRemoveFloraStructure(Chunk *chunk, int structureIndex)
{
    if (!chunk || structureIndex < 0 ||
        structureIndex >= chunk->floraStructureCount) return false;
    const FloraStructureInstance structure = chunk->floraStructures[structureIndex];
    if (structure.cubeNative) {
        bool dirtySections[256] = { false };
        for (int du = structure.minU; du <= structure.maxU; du++)
            for (int dv = structure.minV; dv <= structure.maxV; dv++)
                for (int radial = structure.minY; radial <= structure.maxY;
                     radial++) {
                    SurfaceAddress cell;
                    if (!SurfaceCellOffset(structure.rootAddress, du, dv,
                                           radial, &cell)) continue;
                    SurfaceCubeChunkKey key;
                    if (!SurfaceCubeChunkAt(cell, &key) ||
                        !SurfaceCubeChunkKeyEqual(key, chunk->cubeKey)) continue;
                    BlockType expected = BLOCK_AIR;
                    if (!FloraStructureExpectedCubeBlockAt(
                            &structure, du, dv, radial, &expected)) continue;
                    int lx = cell.u % CHUNK_SIZE;
                    int lz = cell.v % CHUNK_SIZE;
                    if (ChunkGetLocalBlock(chunk, lx, radial, lz) != expected)
                        continue;
                    (void)ChunkSetLocalBlock(chunk, lx, radial, lz, BLOCK_AIR);
                    int section = SurfaceSectionYFromBlockY(radial);
                    if (section >= 0 && section < 256) dirtySections[section] = true;
                }
        for (int section = 0; section < 256; section++)
            if (dirtySections[section])
                MarkGeneratedSectionAndNeighborsDirty(chunk, section);
    } else {
        for (int y = structure.minY; y <= structure.maxY; y++) {
            for (int z = structure.minZ; z <= structure.maxZ; z++) {
                for (int x = structure.minX; x <= structure.maxX; x++) {
                    BlockType expected = BLOCK_AIR;
                    if (!FloraStructureExpectedBlockAt(&structure, x, y, z,
                                                       &expected)) continue;
                    int lx = x - chunk->cx * CHUNK_SIZE;
                    int lz = z - chunk->cz * CHUNK_SIZE;
                    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 ||
                        lz >= CHUNK_SIZE || !InHeight(y) ||
                        ChunkGetLocalBlock(chunk, lx, y, lz) != expected) continue;
                    int owner = FloraStructureOwnerAt(
                        chunk->floraStructures, chunk->floraStructureCount,
                        x, y, z, expected);
                    if (owner != structureIndex) continue;
                    (void)ChunkSetLocalBlock(chunk, lx, y, lz, BLOCK_AIR);
                    MarkChunkDirtyAtBlock(x, y, z);
                }
            }
        }
    }
    memmove(&chunk->floraStructures[structureIndex],
            &chunk->floraStructures[structureIndex + 1],
            (size_t)(chunk->floraStructureCount - structureIndex - 1) *
                sizeof(chunk->floraStructures[0]));
    chunk->floraStructureCount--;
    return true;
}

static ChunkFloraFloodStats floraFloodStats;

ChunkFloraFloodStats ChunksGetFloraFloodStats(void)
{
    return floraFloodStats;
}

void ChunksAdvanceFloraFlood(float dtSeconds)
{
    floraFloodStats = (ChunkFloraFloodStats){ 0 };
    if (!isfinite(dtSeconds) || dtSeconds <= 0.0f) return;
    for (int chunkIndex = 0; chunkIndex < MAX_ACTIVE_CHUNKS; chunkIndex++) {
        Chunk *chunk = &chunks[chunkIndex];
        if (!chunk->loaded) continue;
        for (int structureIndex = 0;
             structureIndex < chunk->floraStructureCount;) {
            FloraStructureInstance *structure =
                &chunk->floraStructures[structureIndex];
            int rootY = structure->groundY + 1;
            unsigned water = 0u;
            if (structure->cubeNative) {
                SurfaceCubeChunkKey rootKey;
                Chunk *rootChunk = SurfaceCubeChunkAt(
                    structure->rootAddress, &rootKey)
                    ? FindCubeChunk(rootKey) : NULL;
                if (rootChunk && rootChunk->loaded && InHeight(rootY)) {
                    water = ChunkGetLocalWaterVolume(
                        rootChunk, structure->rootAddress.u % CHUNK_SIZE,
                        rootY, structure->rootAddress.v % CHUNK_SIZE);
                }
            } else {
                int rootLocalX = structure->rootX - chunk->cx * CHUNK_SIZE;
                int rootLocalZ = structure->rootZ - chunk->cz * CHUNK_SIZE;
                if (rootLocalX >= 0 && rootLocalX < CHUNK_SIZE &&
                    rootLocalZ >= 0 && rootLocalZ < CHUNK_SIZE &&
                    InHeight(rootY)) {
                    water = ChunkGetLocalWaterVolume(
                        chunk, rootLocalX, rootY, rootLocalZ);
                }
            }
            FloraFloodTolerance tolerance =
                FloraFloodToleranceForBlock(structure->primaryBlock);
            FloraFloodState state = {
                structure->floodExposureSeconds,
                structure->floodDamage,
                structure->floodDead
            };
            state = FloraFloodAdvance(tolerance, water, dtSeconds, state);
            structure->floodExposureSeconds = state.exposureSeconds;
            structure->floodDamage = state.damage;
            structure->floodDead = state.dead;
            if (state.exposureSeconds > 0.0f) floraFloodStats.affected++;
            if (state.damage > 0.0f) floraFloodStats.damaged++;
            if (state.dead) {
                if (ChunkRemoveFloraStructure(chunk, structureIndex)) {
                    floraFloodStats.dead++;
                    continue;
                }
            }
            structureIndex++;
        }
    }
}

void CopyBlocksWithoutFloraStructureOwners(
    unsigned short destination[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned short source[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const FloraStructureOwners *owners)
{
    memcpy(destination, source,
           sizeof(unsigned short) * CHUNK_SIZE * SURFACE_SECTION_HEIGHT * CHUNK_SIZE);
    if (!owners) return;
    for (int lx = 0; lx < CHUNK_SIZE; lx++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int lz = 0; lz < CHUNK_SIZE; lz++)
                if (owners->cells[lx][y][lz] >= 0)
                    destination[lx][y][lz] = (unsigned short)BLOCK_AIR;
}

void CopyBlocksWithoutFloraStructures(
    unsigned short destination[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned short source[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount)
{
    FloraStructureOwners owners;
    FloraStructureOwnersBuild(&owners, source, layerY, chunkX, chunkZ,
                              cubeKey, structures, structureCount);
    CopyBlocksWithoutFloraStructureOwners(destination, source, &owners);
}

bool MergeMeshData(Mesh *target, Mesh *source)
{
    if (!target || !source || target->vertexCount < 0 ||
        source->vertexCount < 0 || target->triangleCount < 0 ||
        source->triangleCount < 0) {
        return false;
    }
    if (source->vertexCount <= 0) {
        FreeMeshData(source);
        return true;
    }
    if (target->vertexCount <= 0) {
        *target = *source;
        *source = (Mesh){ 0 };
        return true;
    }

    int targetVertexCount = target->vertexCount;
    int sourceVertexCount = source->vertexCount;
    if (targetVertexCount > INT_MAX - sourceVertexCount ||
        target->triangleCount > INT_MAX - source->triangleCount ||
        !target->vertices || !target->texcoords || !target->texcoords2 ||
        !target->normals || !target->colors || !source->vertices ||
        !source->texcoords || !source->texcoords2 || !source->normals ||
        !source->colors) {
        return false;
    }
    int vertexCount = targetVertexCount + sourceVertexCount;
    Mesh merged = { 0 };
    if (!ChunkMeshWorkerScratchAcquireMesh(&merged, vertexCount)) {
        FreeMeshData(source);
        return false;
    }

    memcpy(merged.vertices, target->vertices,
           (size_t)targetVertexCount * 3u * sizeof(float));
    memcpy(merged.vertices + targetVertexCount * 3, source->vertices,
           (size_t)sourceVertexCount * 3u * sizeof(float));
    memcpy(merged.texcoords, target->texcoords,
           (size_t)targetVertexCount * 2u * sizeof(float));
    memcpy(merged.texcoords + targetVertexCount * 2, source->texcoords,
           (size_t)sourceVertexCount * 2u * sizeof(float));
    memcpy(merged.texcoords2, target->texcoords2,
           (size_t)targetVertexCount * 2u * sizeof(float));
    memcpy(merged.texcoords2 + targetVertexCount * 2, source->texcoords2,
           (size_t)sourceVertexCount * 2u * sizeof(float));
    memcpy(merged.normals, target->normals,
           (size_t)targetVertexCount * 3u * sizeof(float));
    memcpy(merged.normals + targetVertexCount * 3, source->normals,
           (size_t)sourceVertexCount * 3u * sizeof(float));
    memcpy(merged.colors, target->colors, (size_t)targetVertexCount * 4u);
    memcpy(merged.colors + targetVertexCount * 4, source->colors,
           (size_t)sourceVertexCount * 4u);

    int triangleCount = target->triangleCount + source->triangleCount;
    merged.vertexCount = vertexCount;
    merged.triangleCount = triangleCount;
    FreeMeshData(target);
    FreeMeshData(source);
    *target = merged;
    return true;
}

typedef struct FloraMeshBuilder {
    Mesh mesh;
    int vertexCapacity;
} FloraMeshBuilder;

typedef struct FloraInstanceBuilder {
    FloraVisualInstance *data;
    int count;
    int capacity;
} FloraInstanceBuilder;

static _Thread_local FloraVisualInstance *floraInstanceScratch;
static _Thread_local int floraInstanceScratchCapacity;

void ChunkFloraWorkerScratchShutdown(void)
{
    free(floraInstanceScratch);
    floraInstanceScratch = NULL;
    floraInstanceScratchCapacity = 0;
}

static void FloraMeshBuilderRelease(FloraMeshBuilder *builder)
{
    if (!builder) return;
    FreeMeshData(&builder->mesh);
    builder->vertexCapacity = 0;
}

static bool FloraMeshBuilderReserve(
    FloraMeshBuilder *builder, int minimumVertexCount)
{
    if (minimumVertexCount <= builder->vertexCapacity) return true;

    int capacity = builder->vertexCapacity > 0 ? builder->vertexCapacity : 12;
    while (capacity < minimumVertexCount) {
        if (capacity > INT_MAX - capacity) {
            capacity = minimumVertexCount;
            break;
        }
        capacity *= 2;
    }

    Mesh resized = { 0 };
    if (!ChunkMeshWorkerScratchAcquireMesh(&resized, capacity)) {
        return false;
    }

    int vertexCount = builder->mesh.vertexCount;
    if (vertexCount > 0) {
        memcpy(resized.vertices, builder->mesh.vertices,
               (size_t)vertexCount * 3u * sizeof(float));
        memcpy(resized.texcoords, builder->mesh.texcoords,
               (size_t)vertexCount * 2u * sizeof(float));
        memcpy(resized.texcoords2, builder->mesh.texcoords2,
               (size_t)vertexCount * 2u * sizeof(float));
        memcpy(resized.normals, builder->mesh.normals,
               (size_t)vertexCount * 3u * sizeof(float));
        memcpy(resized.colors, builder->mesh.colors, (size_t)vertexCount * 4u);
    }
    ChunkMeshWorkerScratchReleaseMesh(&builder->mesh,
                                      builder->vertexCapacity);
    builder->mesh = resized;
    builder->mesh.vertexCount = vertexCount;
    builder->mesh.triangleCount = vertexCount / 3;
    builder->vertexCapacity = capacity;
    return true;
}

static bool FloraMeshBuilderAppend(
    FloraMeshBuilder *builder, Mesh *source)
{
    if (!builder || !source) return false;
    if (source->vertexCount <= 0) {
        FreeMeshData(source);
        return true;
    }
    if (builder->mesh.vertexCount <= 0) {
        builder->mesh = *source;
        builder->vertexCapacity = source->vertexCount;
        *source = (Mesh){ 0 };
        return true;
    }

    if (source->vertexCount > INT_MAX - builder->mesh.vertexCount) {
        return false;
    }
    int oldVertexCount = builder->mesh.vertexCount;
    int newVertexCount = oldVertexCount + source->vertexCount;
    if (!FloraMeshBuilderReserve(builder, newVertexCount)) return false;

    memcpy(builder->mesh.vertices + oldVertexCount * 3,
           source->vertices,
           (size_t)source->vertexCount * 3u * sizeof(float));
    memcpy(builder->mesh.texcoords + oldVertexCount * 2,
           source->texcoords,
           (size_t)source->vertexCount * 2u * sizeof(float));
    memcpy(builder->mesh.texcoords2 + oldVertexCount * 2,
           source->texcoords2,
           (size_t)source->vertexCount * 2u * sizeof(float));
    memcpy(builder->mesh.normals + oldVertexCount * 3,
           source->normals,
           (size_t)source->vertexCount * 3u * sizeof(float));
    memcpy(builder->mesh.colors + oldVertexCount * 4,
           source->colors,
           (size_t)source->vertexCount * 4u);
    builder->mesh.vertexCount = newVertexCount;
    builder->mesh.triangleCount += source->triangleCount;
    FreeMeshData(source);
    return true;
}

static void FloraMeshBuilderTake(FloraMeshBuilder *builder, Mesh *outMesh)
{
    *outMesh = builder->mesh;
    *builder = (FloraMeshBuilder){ 0 };
}

static void FloraInstanceBuilderRelease(FloraInstanceBuilder *builder)
{
    if (!builder) return;
    if (builder->data && ChunkMeshWorkerScratchIsActive() &&
        !floraInstanceScratch) {
        floraInstanceScratch = builder->data;
        floraInstanceScratchCapacity = builder->capacity;
    } else {
        free(builder->data);
    }
    *builder = (FloraInstanceBuilder){ 0 };
}

static bool FloraInstanceBuilderReserve(
    FloraInstanceBuilder *builder, int minimumCount)
{
    if (minimumCount <= builder->capacity) return true;
    if (!builder->data && ChunkMeshWorkerScratchIsActive() &&
        floraInstanceScratch) {
        builder->data = floraInstanceScratch;
        builder->capacity = floraInstanceScratchCapacity;
        floraInstanceScratch = NULL;
        floraInstanceScratchCapacity = 0;
        if (minimumCount <= builder->capacity) return true;
    }
    int capacity = builder->capacity > 0 ? builder->capacity : 8;
    while (capacity < minimumCount) {
        if (capacity > INT_MAX - capacity) {
            capacity = minimumCount;
            break;
        }
        capacity *= 2;
    }
    FloraVisualInstance *resized = realloc(
        builder->data, (size_t)capacity * sizeof(*resized));
    if (!resized) return false;
    builder->data = resized;
    builder->capacity = capacity;
    return true;
}

static bool AppendFloraVisualInstance(
    FloraInstanceBuilder *builder,
    FloraVisualInstance instance)
{
    if (!builder || builder->count == INT_MAX) return false;
    if (!FloraInstanceBuilderReserve(builder, builder->count + 1)) {
        return false;
    }
    builder->data[builder->count++] = instance;
    return true;
}

static bool FloraInstanceBuilderAppendArray(
    FloraInstanceBuilder *builder, const FloraVisualInstance *instances,
    int count)
{
    if (!builder || count < 0 || (count > 0 && !instances) ||
        count > INT_MAX - builder->count) {
        return false;
    }
    if (count == 0) return true;
    if (!FloraInstanceBuilderReserve(builder, builder->count + count)) {
        return false;
    }
    memcpy(builder->data + builder->count, instances,
           (size_t)count * sizeof(*instances));
    builder->count += count;
    return true;
}

static bool AppendPlantMeshInstances(
    FloraInstanceBuilder *builder, const Mesh *mesh, int firstVertexOffset,
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int startX, int startZ)
{
    for (int firstVertex = 0; firstVertex < mesh->vertexCount;
         ) {
        float firstX = mesh->vertices[firstVertex * 3];
        float firstY = mesh->vertices[firstVertex * 3 + 1];
        float firstZ = mesh->vertices[firstVertex * 3 + 2];
        int lx = (int)floorf(firstX) - startX;
        int localY = (int)floorf(firstY);
        int lz = (int)floorf(firstZ) - startZ;
        FloraTaxonId taxonId = FLORA_TAXON_COUNT;
        const FloraTaxon *taxon = NULL;
        BlockType block = BLOCK_AIR;
        if (lx >= 0 && lx < CHUNK_SIZE &&
            localY >= 0 && localY < SURFACE_SECTION_HEIGHT &&
            lz >= 0 && lz < CHUNK_SIZE) {
            block = (BlockType)blocks[lx][localY][lz];
            taxonId = FloraTaxonIdForBlock(block);
            taxon = FloraTaxonAt(taxonId);
        }
        int vertexCount = BlockRenderShapeFor(block) == BLOCK_RENDER_CROSS
            ? 18 : 12;
        if (vertexCount > mesh->vertexCount - firstVertex) {
            vertexCount = mesh->vertexCount - firstVertex;
        }
        float groundY = INFINITY;
        float topY = -INFINITY;
        for (int vertex = firstVertex;
             vertex < firstVertex + vertexCount; vertex++) {
            groundY = fminf(groundY, mesh->vertices[vertex * 3 + 1]);
            topY = fmaxf(topY, mesh->vertices[vertex * 3 + 1]);
        }
        if (!AppendFloraVisualInstance(
                builder, (FloraVisualInstance){
                    .firstVertex = firstVertexOffset + firstVertex,
                    .vertexCount = vertexCount,
                    .taxonId = taxonId,
                    .anchor = {
                        floorf(firstX) + 0.5f,
                        groundY,
                        floorf(firstZ) + 0.5f
                    },
                    .height = topY - groundY,
                    .windResponse = taxon ? taxon->windResponse :
                        (topY - groundY < 0.10f ? 0.05f : 1.0f)
                })) {
            return false;
        }
        firstVertex += vertexCount;
    }
    return true;
}

static bool SetLodFloraBlock(
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int lx, int y, int lz, BlockType type)
{
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE ||
        y < 0 || y >= SURFACE_SECTION_HEIGHT || type == BLOCK_AIR)
        return false;
    if (blocks[lx][y][lz] == BLOCK_AIR) blocks[lx][y][lz] = type;
    return true;
}

// Clip each tier to the mesh that owns it. Transport the footprint before
// taking bounds because the cube axes may turn at a face edge.
static void EmitTreeTier(ChunkMeshEmitter *emitter, SurfaceCubeChunkKey key,
                         int layerY, SurfaceAddress root, BlockType type,
                         int bottom, int top, int ru, int rv)
{
    if (bottom < layerY) bottom = layerY;
    if (top >= layerY + SURFACE_SECTION_HEIGHT) top = layerY + SURFACE_SECTION_HEIGHT - 1;
    if (top < bottom) return;
    int x0 = INT_MAX, x1 = INT_MIN, z0 = INT_MAX, z1 = INT_MIN;
    for (int du = -ru; du <= ru; du++) {
        for (int dv = -rv; dv <= rv; dv++) {
            SurfaceAddress cell;
            SurfaceCubeChunkKey owner;
            if (!SurfaceCellOffset(root, du, dv, bottom, &cell) ||
                !SurfaceCubeChunkAt(cell, &owner) ||
                !SurfaceCubeChunkKeyEqual(owner, key)) continue;
            if (cell.u < x0) x0 = cell.u;
            if (cell.u > x1) x1 = cell.u;
            if (cell.v < z0) z0 = cell.v;
            if (cell.v > z1) z1 = cell.v;
        }
    }
    if (x0 > x1) return;
    for (int face = 0; face < 6; face++) {
        Vector3 corners[6], normal;
        Vector2 uvs[6];
        const float ao[6] = {1, 1, 1, 1, 1, 1};
        int width = face < 2 ? z1 - z0 + 1 : x1 - x0 + 1;
        int height = face == 2 || face == 3 ? z1 - z0 + 1 : top - bottom + 1;
        GreedyFaceGeometry(face, face == 0 ? x1 : x0,
            (face == 2 ? top : bottom) - layerY, face == 4 ? z1 : z0,
            width, height, corners, &normal);
        AtlasRepeatedUVs(TextureForBlockFace(type, face), width, height, uvs);
        AddMeshFaceLighting(emitter, corners, normal, uvs, WHITE, ao, 0.0f);
    }
}

static bool BuildCubeTreeProxies(int layerY, SurfaceCubeChunkKey key,
                                 const FloraStructureInstance *trees, int count,
                                 const FloraStructureOwners *owners, Mesh *mesh)
{
    ChunkMeshEmitter emitter = {.mesh = mesh, .dynamicCapacity = true};
    for (int i = 0; i < count && !emitter.failed; i++) {
        if (owners && !owners->hasLeaves[i]) continue;
        const FloraStructureInstance *tree = &trees[i];
        if (!tree->cubeNative || tree->kind != FLORA_STRUCTURE_HOME_TREE ||
            !FloraTaxonIsTree(tree->taxonId)) continue;
        int base = tree->groundY + 1;
        int height = tree->maxY - tree->groundY;
        if (height <= 0 || base >= layerY + SURFACE_SECTION_HEIGHT || tree->maxY < layerY) continue;
        HomeTreeTier tiers[3];
        int n = HomeTreeCrown(tree->taxonId, tree->shapeHash, height,
                              tree->maxU - tree->minU + 1, tree->maxV - tree->minV + 1, tiers);
        for (int j = 0; j < n; j++) {
            HomeTreeTier t = tiers[j];
            EmitTreeTier(&emitter, key, layerY, tree->rootAddress, tree->accentBlock,
                         base + t.bottom, base + t.top, t.halfU, t.halfV);
        }
    }
    if (emitter.failed || !emitter.vertexIndex) {
        FreeMeshData(mesh);
        return false;
    }
    mesh->vertexCount = emitter.vertexIndex;
    mesh->triangleCount = emitter.vertexIndex / 3;
    return true;
}

bool BuildChunkLodFloraMeshData(
    int layerY, int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceCubeChunkKey *cubeKey, const FloraStructureOwners *owners,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh)
{
    if (!outMesh || !structures || structureCount <= 0 ||
        (lod != CHUNK_LOD_HALF && lod != CHUNK_LOD_QUARTER)) {
        return false;
    }

    if (cubeKey) return BuildCubeTreeProxies(layerY, *cubeKey, structures, structureCount, owners, outMesh);

    unsigned short proxyBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                              [CHUNK_SIZE] = { 0 };
    int startX = chunkX * CHUNK_SIZE;
    int startZ = chunkZ * CHUNK_SIZE;
    bool hasTree = false;
    for (int index = 0; index < structureCount; index++) {
        const FloraStructureInstance *structure = &structures[index];
        if (structure->kind != FLORA_STRUCTURE_HOME_TREE ||
            !FloraTaxonIsTree(structure->taxonId)) continue;

        int base = structure->groundY + 1;
        int height = structure->maxY - structure->groundY;
        int trunkHeight = lod == CHUNK_LOD_HALF ? 5 : 3;
        if (trunkHeight > height) trunkHeight = height;
        if (trunkHeight <= 0) continue;

        if (structure->cubeNative) continue;
        hasTree = true;

        for (int y = base; y < base + trunkHeight; y++) {
            SetLodFloraBlock(
                proxyBlocks, structure->rootX - startX, y - layerY,
                structure->rootZ - startZ, structure->primaryBlock);
        }

        int extentX = structure->maxX - structure->minX + 1;
        int extentZ = structure->maxZ - structure->minZ + 1;
        int radiusX = lod == CHUNK_LOD_HALF ? extentX / 3 : extentX / 4;
        int radiusZ = lod == CHUNK_LOD_HALF ? extentZ / 3 : extentZ / 4;
        if (radiusX < 1) radiusX = 1;
        if (radiusZ < 1) radiusZ = 1;
        int canopyBase = base + trunkHeight - 1;
        int canopyLayers = lod == CHUNK_LOD_HALF ? 2 : 1;
        bool conifer = structure->taxonId == FLORA_TAXON_SPRUCE ||
                       structure->taxonId == FLORA_TAXON_PINE;
        for (int layer = 0; layer < canopyLayers; layer++) {
            int rx = radiusX;
            int rz = radiusZ;
            if (conifer) {
                rx = radiusX - layer;
                rz = radiusZ - layer;
                if (rx < 1) rx = 1;
                if (rz < 1) rz = 1;
            }
            for (int dx = -rx; dx <= rx; dx++) {
                for (int dz = -rz; dz <= rz; dz++) {
                    if (dx * dx * rz * rz + dz * dz * rx * rx >
                        rx * rx * rz * rz) continue;
                    SetLodFloraBlock(
                        proxyBlocks,
                        structure->rootX + dx - startX,
                        canopyBase + layer - layerY,
                        structure->rootZ + dz - startZ,
                        structure->accentBlock);
                }
            }
        }
    }
    if (!hasTree) return false;

    Mesh solid = { 0 };
    Mesh transparent = { 0 };
    ChunkMeshBuildRequest request = {
        .blocks = (const unsigned short (*)[CHUNK_SIZE])proxyBlocks,
        .height = SURFACE_SECTION_HEIGHT,
        .layerY = layerY,
        .chunkX = chunkX,
        .chunkZ = chunkZ,
        .boundary = boundary,
        .includePlants = true,
        .faces = faces,
        .greedyMaxSpan = GREEDY_MESH_MAX_SPAN
    };
    bool hasSolid = BuildChunkMeshData(&request, &solid);
    request.transparent = true;
    bool hasTransparent = BuildChunkMeshData(&request, &transparent);
    if ((!hasSolid && !hasTransparent) ||
        (hasSolid && !MergeMeshData(outMesh, &solid)) ||
        (hasTransparent && !MergeMeshData(outMesh, &transparent))) {
        FreeMeshData(&solid);
        FreeMeshData(&transparent);
        FreeMeshData(outMesh);
        return false;
    }
    return outMesh->vertexCount > 0;
}

bool BuildChunkSurfaceSolidMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, int greedyMaxSpan,
    const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh)
{
    unsigned short solidBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    FloraStructureOwners owners;
    FloraStructureOwnersBuild(&owners, blocks, layerY, chunkX, chunkZ,
                              cubeKey, structures, structureCount);
    CopyBlocksWithoutFloraStructureOwners(solidBlocks, blocks, &owners);
    ChunkMeshBuildRequest request = {
        .blocks = (const unsigned short (*)[CHUNK_SIZE])solidBlocks,
        .height = SURFACE_SECTION_HEIGHT,
        .layerY = layerY,
        .chunkX = chunkX,
        .chunkZ = chunkZ,
        .boundary = boundary,
        .faces = faces,
        .nearbyTorchIndices = nearbyTorchIndices,
        .nearbyTorchCount = nearbyTorchCount,
        .greedyMaxSpan = greedyMaxSpan
    };
    return BuildChunkMeshData(&request, outMesh);
}

bool BuildChunkSurfaceWaterMeshDataWithSnapshot(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char *waterVolumes, int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh)
{
    unsigned short waterBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    FloraStructureOwners owners;
    FloraStructureOwnersBuild(&owners, blocks, layerY, chunkX, chunkZ,
                              cubeKey, structures, structureCount);
    CopyBlocksWithoutFloraStructureOwners(waterBlocks, blocks, &owners);
    return BuildSurfaceWaterMeshDataWithSnapshot(
        (const unsigned short (*)[CHUNK_SIZE])waterBlocks,
        waterVolumes, SURFACE_SECTION_HEIGHT, layerY, chunkX, chunkZ,
        faces, nearbyTorchIndices, nearbyTorchCount, boundary, outMesh);
}

// Cut a step out of one side of each natural leaf cell. Both tiers meet
// at the same plane. Only the uncovered ledge gets a horizontal face.
static void LeafFace(ChunkMeshEmitter *out, BlockType type, int face,
                     Vector3 low, Vector3 high)
{
    Vector3 corners[6], normal;
    Vector2 uv[6];
    GreedyFaceGeometry(face, 0, 0, 0, 1, 1, corners, &normal);
    AtlasUVs(TextureForBlockFace(type, face), uv);
    for (int i = 0; i < 6; i++) {
        corners[i].x = corners[i].x ? high.x : low.x;
        corners[i].y = corners[i].y ? high.y : low.y;
        corners[i].z = corners[i].z ? high.z : low.z;
    }
    AddMeshFaceLighting(out, corners, normal, uv, WHITE, NULL, 0);
}

static void LeafCluster(ChunkMeshEmitter *out, BlockType type, int x, int y, int z,
                        unsigned hash)
{
    float split = y + (3 + ((hash >> 2) % 3)) * .125f;
    float inset = (2 + ((hash >> 5) & 1)) * .125f;
    Vector3 base = {x, y, z}, edge = {x+1, split, z+1};
    Vector3 foot = {x, split, z}, top = {x+1, y+1, z+1};
    Vector3 ledge = foot, end = edge;
    switch (hash & 3) {
        case 0: end.x = foot.x += inset; break;
        case 1: ledge.x = top.x -= inset; break;
        case 2: end.z = foot.z += inset; break;
        case 3: ledge.z = top.z -= inset; break;
    }
    LeafFace(out, type, 2, ledge, end);
    LeafFace(out, type, 2, foot, top);
    LeafFace(out, type, 3, base, edge);
    for (int face = 0; face < 6; face++) {
        if (face == 2 || face == 3) continue;
        LeafFace(out, type, face, base, edge);
        LeafFace(out, type, face, foot, top);
    }
}

bool BuildChunkFloraMeshDataFromSnapshot(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const FloraStructureOwners *owners,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh,
    FloraVisualInstance **outInstances, int *outInstanceCount)
{
    *outMesh = (Mesh){ 0 };
    *outInstances = NULL;
    *outInstanceCount = 0;

    unsigned short floraBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    CopyBlocksWithoutFloraStructureOwners(floraBlocks, blocks, owners);

    FloraMeshBuilder combined = { 0 };
    FloraInstanceBuilder instances = { 0 };
    Mesh plants = { 0 };
    int startX = chunkX * CHUNK_SIZE;
    int startZ = chunkZ * CHUNK_SIZE;
    if (BuildFloraMeshDataWithSnapshot(
            (const unsigned short (*)[CHUNK_SIZE])floraBlocks,
            SURFACE_SECTION_HEIGHT, layerY, chunkX, chunkZ, faces,
            nearbyTorchIndices, nearbyTorchCount, boundary, &plants)) {
        if (!AppendPlantMeshInstances(
                &instances, &plants, 0, floraBlocks, startX, startZ) ||
            !FloraMeshBuilderAppend(&combined, &plants)) {
            FreeMeshData(&plants);
            FloraMeshBuilderRelease(&combined);
            FloraInstanceBuilderRelease(&instances);
            return false;
        }
    }

    for (int structureIndex = 0; structureIndex < structureCount;
         structureIndex++) {
        unsigned short instanceBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE] = { 0 };
        const FloraStructureInstance *structure = &structures[structureIndex];
        bool native = structure->cubeNative && structure->kind == FLORA_STRUCTURE_HOME_TREE;
        FloraMeshBuilder instanceMesh = {0};
        ChunkMeshEmitter leaves = {.mesh = &instanceMesh.mesh, .dynamicCapacity = true};
        bool hasBlocks = false;
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
                for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                    unsigned short block = blocks[lx][y][lz];
                    if (owners->cells[lx][y][lz] != structureIndex) continue;
                    if (block == (unsigned short)BLOCK_AIR) continue;
                    if (native) {
                        // Wood is appended separately after cube projection.
                        if (block == structure->accentBlock)
                            LeafCluster(&leaves, block, startX+lx, y, startZ+lz,
                                Hash3D(startX+lx, layerY+y, startZ+lz) ^ structure->shapeHash);
                        continue;
                    }
                    instanceBlocks[lx][y][lz] = block;
                    hasBlocks = true;
                }
            }
        }
        if (leaves.failed) {
            FloraMeshBuilderRelease(&instanceMesh);
            FloraMeshBuilderRelease(&combined);
            FloraInstanceBuilderRelease(&instances);
            return false;
        }
        if (!hasBlocks && !leaves.vertexIndex) continue;
        instanceMesh.mesh.vertexCount = leaves.vertexIndex;
        instanceMesh.mesh.triangleCount = leaves.vertexIndex / 3;

        if (hasBlocks) {
            Mesh solid = { 0 };
            Mesh transparent = { 0 };
            Mesh crossed = { 0 };
            ChunkMeshBuildRequest request = {
                .blocks = (const unsigned short (*)[CHUNK_SIZE])instanceBlocks,
                .height = SURFACE_SECTION_HEIGHT,
                .layerY = layerY,
                .chunkX = chunkX,
                .chunkZ = chunkZ,
                .boundary = boundary,
                .faces = faces,
                .nearbyTorchIndices = nearbyTorchIndices,
                .nearbyTorchCount = nearbyTorchCount,
                .greedyMaxSpan = GREEDY_MESH_MAX_SPAN
            };
            if (BuildChunkMeshData(&request, &solid) &&
                !FloraMeshBuilderAppend(&instanceMesh, &solid)) {
                FreeMeshData(&solid);
                FloraMeshBuilderRelease(&instanceMesh);
                FloraMeshBuilderRelease(&combined);
                FloraInstanceBuilderRelease(&instances);
                return false;
            }
            request.transparent = true;
            request.excludeWater = true;
            if (BuildChunkMeshData(&request, &transparent) &&
                !FloraMeshBuilderAppend(&instanceMesh, &transparent)) {
                FreeMeshData(&transparent);
                FloraMeshBuilderRelease(&instanceMesh);
                FloraMeshBuilderRelease(&combined);
                FloraInstanceBuilderRelease(&instances);
                return false;
            }
            if (BuildFloraMeshDataWithSnapshot(
                    (const unsigned short (*)[CHUNK_SIZE])instanceBlocks,
                    SURFACE_SECTION_HEIGHT, layerY, chunkX, chunkZ, faces,
                    nearbyTorchIndices, nearbyTorchCount, boundary, &crossed) &&
                !FloraMeshBuilderAppend(&instanceMesh, &crossed)) {
                FreeMeshData(&crossed);
                FloraMeshBuilderRelease(&instanceMesh);
                FloraMeshBuilderRelease(&combined);
                FloraInstanceBuilderRelease(&instances);
                return false;
            }
        }
        if (instanceMesh.mesh.vertexCount <= 0) {
            FloraMeshBuilderRelease(&instanceMesh);
            continue;
        }

        int firstVertex = combined.mesh.vertexCount;
        int vertexCount = instanceMesh.mesh.vertexCount;
        Mesh completedInstanceMesh = { 0 };
        FloraMeshBuilderTake(&instanceMesh, &completedInstanceMesh);
        SurfaceVector rootCenter = {0};
        bool cubeAnchor = structure->cubeNative &&
            SurfaceCellCenter(structure->rootAddress, &rootCenter);
        if (!FloraMeshBuilderAppend(&combined, &completedInstanceMesh) ||
            !AppendFloraVisualInstance(
                &instances, (FloraVisualInstance){
                    .firstVertex = firstVertex,
                    .vertexCount = vertexCount,
                    .taxonId = structure->taxonId,
                    .anchor = cubeAnchor
                        ? (Vector3){ (float)rootCenter.x, (float)rootCenter.y,
                                     (float)rootCenter.z }
                        : (Vector3){ (float)structure->rootX + 0.5f,
                                     (float)(structure->groundY - layerY) + 1.0f,
                                     (float)structure->rootZ + 0.5f },
                    .height = (float)(structure->maxY - structure->groundY),
                    .windResponse = structure->windResponse,
                    .cubeNative = structure->cubeNative,
                    .rootAddress = structure->rootAddress
                })) {
            FreeMeshData(&completedInstanceMesh);
            FloraMeshBuilderRelease(&instanceMesh);
            FloraMeshBuilderRelease(&combined);
            FloraInstanceBuilderRelease(&instances);
            return false;
        }
    }

    if (combined.mesh.vertexCount <= 0) {
        FloraMeshBuilderRelease(&combined);
        FloraInstanceBuilderRelease(&instances);
        return false;
    }
    FloraMeshBuilderTake(&combined, outMesh);
    *outInstances = instances.data;
    *outInstanceCount = instances.count;
    instances = (FloraInstanceBuilder){ 0 };
    return true;
}

bool BuildChunkFloraMeshData(
    const Chunk *chunk, const int faces[6][3],
    const int *nearbyTorchIndices, int nearbyTorchCount, Mesh *outMesh,
    FloraVisualInstance **outInstances, int *outInstanceCount)
{
    if (!chunk || !outMesh || !outInstances || !outInstanceCount) return false;
    *outMesh = (Mesh){ 0 };
    *outInstances = NULL;
    *outInstanceCount = 0;

    FloraMeshBuilder combined = { 0 };
    FloraInstanceBuilder instances = { 0 };
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        const ChunkSection *section = chunk->sections[sectionIndex];
        int sectionY = section->sectionY;
        Mesh part = { 0 };
        FloraVisualInstance *partInstances = NULL;
        int partCount = 0;
        FloraStructureOwners owners;
        FloraStructureOwnersBuild(&owners, section->blocks, sectionY * SURFACE_SECTION_HEIGHT,
            chunk->cx, chunk->cz, chunk->cubeGrid ? &chunk->cubeKey : NULL,
            chunk->floraStructures, chunk->floraStructureCount);
        if (!BuildChunkFloraMeshDataFromSnapshot(
                section->blocks, sectionY * SURFACE_SECTION_HEIGHT,
                chunk->cx, chunk->cz, &owners,
                chunk->floraStructures,
                chunk->floraStructureCount, faces, nearbyTorchIndices,
                nearbyTorchCount, NULL, &part, &partInstances,
                &partCount)) continue;
        float layerY = (float)(sectionY * SURFACE_SECTION_HEIGHT);
        for (int vertex = 0; vertex < part.vertexCount; vertex++) {
            part.vertices[vertex * 3 + 1] += layerY;
        }
        for (int i = 0; i < partCount; i++) {
            partInstances[i].anchor.y += layerY;
        }
        int firstVertex = combined.mesh.vertexCount;
        for (int i = 0; i < partCount; i++) {
            partInstances[i].firstVertex += firstVertex;
        }
        if (!FloraInstanceBuilderAppendArray(
                &instances, partInstances, partCount)) {
            free(partInstances);
            FreeMeshData(&part);
            FloraMeshBuilderRelease(&combined);
            FloraInstanceBuilderRelease(&instances);
            return false;
        }
        free(partInstances);
        if (!FloraMeshBuilderAppend(&combined, &part)) {
            FreeMeshData(&part);
            FloraMeshBuilderRelease(&combined);
            FloraInstanceBuilderRelease(&instances);
            return false;
        }
    }
    if (combined.mesh.vertexCount <= 0) {
        FloraMeshBuilderRelease(&combined);
        FloraInstanceBuilderRelease(&instances);
        return false;
    }
    FloraMeshBuilderTake(&combined, outMesh);
    *outInstances = instances.data;
    *outInstanceCount = instances.count;
    return true;
}
