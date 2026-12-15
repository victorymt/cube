#include "world/chunks.h"
#include "world/chunks_internal.h"
#include "world/home_tree_shape.h"

#define chunks (ChunksMutableForTesting())
#include "world/terrain.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"
#include "world/block_edits.h"
#include "world/world_persistence.h"

#include <assert.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int terrainBaseBlockLookups = 0;

static void TestPartialBlockDoesNotOccludeWholeFace(void)
{
    unsigned short blocks[CHUNK_SIZE][CHUNK_SIZE] = {{0}};
    blocks[1][0] = BLOCK_SLAB;
    assert(ChunkFaceIsVisibleWithSnapshot(
        blocks, 1, 0, 0, 0, NULL, 0, 0, 0, 1, 0, 0));
    blocks[1][0] = BLOCK_STONE;
    assert(!ChunkFaceIsVisibleWithSnapshot(
        blocks, 1, 0, 0, 0, NULL, 0, 0, 0, 1, 0, 0));
}

typedef struct HomeTreeTestEmitterContext {
    Chunk *chunk;
    BlockType accentBlock;
    bool includeAccent;
} HomeTreeTestEmitterContext;

static bool EmitHomeTreeTestBlock(void *opaque, int x, int y, int z,
                                  BlockType block, bool replace)
{
    HomeTreeTestEmitterContext *context = opaque;
    if (!context->includeAccent && block == context->accentBlock) return true;
    int cx = 0;
    int cz = 0;
    int lx = 0;
    int lz = 0;
    WorldToChunkLocal(x, z, &cx, &cz, &lx, &lz);
    if (cx != context->chunk->cx || cz != context->chunk->cz) return true;
    if (replace || ChunkGetLocalBlock(context->chunk, lx, y, lz) == BLOCK_AIR) {
        ChunkSetLocalBlock(context->chunk, lx, y, lz, block);
    }
    return true;
}

uint32_t WorldCurrentSurfaceId(void)
{
    return 1u;
}

int WorldSurfaceMapOriginX(void)
{
    return 0;
}

int WorldSurfaceMapOriginZ(void)
{
    return 0;
}

bool WorldIsSurfaceActive(void)
{
    return true;
}

WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return WorldCurrentSurfaceSnapshot()->context;
}

BlockType TerrainBaseBlockAt(int x, int y, int z, TerrainMode mode)
{
    terrainBaseBlockLookups++;
    (void)x;
    (void)y;
    (void)z;
    (void)mode;
    return BLOCK_AIR;
}

WorldBlockRegion WorldBlockRegionAt(int y)
{
    (void)y;
    return WORLD_BLOCK_REGION_SURFACE;
}

bool WorldCanAccessBlockY(int y)
{
    (void)y;
    return true;
}

BlockType SpaceBlockAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return BLOCK_AIR;
}

BlockType NetherBlockAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return BLOCK_AIR;
}

static void FreeTestMesh(Mesh *mesh)
{
    free(mesh->vertices);
    free(mesh->texcoords);
    free(mesh->texcoords2);
    free(mesh->normals);
    free(mesh->colors);
    *mesh = (Mesh){ 0 };
}

typedef enum TestMeshPartition {
    TEST_MESH_SOLID = 0,
    TEST_MESH_WATER,
    TEST_MESH_FLORA
} TestMeshPartition;

static const int TEST_CHUNK_FACES[6][3] = {
    { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
    { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
};

static bool BuildTestMesh(
    const unsigned short (*blocks)[CHUNK_SIZE], TestMeshPartition partition,
    Mesh *mesh)
{
    switch (partition) {
    case TEST_MESH_SOLID:
        return BuildSurfaceSolidMeshData(
            blocks, WORLD_HEIGHT, 0, 0, 0, TEST_CHUNK_FACES, NULL, 0, mesh);
    case TEST_MESH_WATER:
        return BuildSurfaceWaterMeshData(
            blocks, NULL, WORLD_HEIGHT, 0, 0, 0, TEST_CHUNK_FACES, NULL, 0,
            mesh);
    case TEST_MESH_FLORA:
        return BuildFloraMeshData(
            blocks, WORLD_HEIGHT, 0, 0, 0, TEST_CHUNK_FACES, NULL, 0, mesh);
    }
    return false;
}

static bool BuildGreedySolidMeshWithBoundary(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int maximumSpan, const ChunkTestBoundarySnapshot *boundary, Mesh *mesh)
{
    ChunkMeshBuildRequest request = {
        .blocks = (const unsigned short (*)[CHUNK_SIZE])blocks,
        .height = SURFACE_SECTION_HEIGHT,
        .faces = TEST_CHUNK_FACES,
        .greedyMaxSpan = maximumSpan,
        .boundary = (const SurfaceBoundarySnapshot *)boundary
    };
    return BuildChunkMeshData(&request, mesh);
}

static bool BuildGreedySolidMesh(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int maximumSpan, Mesh *mesh)
{
    return BuildGreedySolidMeshWithBoundary(blocks, maximumSpan, NULL, mesh);
}

static void AssertMeshWellFormed(const Mesh *mesh, int expectedVertexCount)
{
    if (mesh->vertexCount != expectedVertexCount) {
        fprintf(stderr, "mesh vertex count: expected=%d actual=%d\n",
                expectedVertexCount, mesh->vertexCount);
    }
    assert(mesh->vertexCount == expectedVertexCount);
    assert(mesh->vertexCount % 6 == 0);
    assert(mesh->triangleCount == mesh->vertexCount / 3);
    assert(mesh->vertices != NULL);
    assert(mesh->normals != NULL);
    assert(mesh->texcoords != NULL);
    assert(mesh->texcoords2 != NULL);
    assert(mesh->colors != NULL);

    for (int vertex = 0; vertex < mesh->vertexCount; vertex++) {
        for (int component = 0; component < 3; component++) {
            assert(isfinite(mesh->vertices[vertex * 3 + component]));
            assert(isfinite(mesh->normals[vertex * 3 + component]));
        }
        for (int component = 0; component < 2; component++) {
            assert(isfinite(mesh->texcoords[vertex * 2 + component]));
            assert(isfinite(mesh->texcoords2[vertex * 2 + component]));
        }
        assert(mesh->colors[vertex * 4 + 3] > 0);
    }
}

static void AssertSpecialBlockMeshContracts(void)
{
    typedef struct SpecialBlockCase {
        BlockType type;
        TestMeshPartition partition;
        int expectedVertexCount;
    } SpecialBlockCase;
    static const SpecialBlockCase cases[] = {
        { BLOCK_TORCH, TEST_MESH_WATER, 36 },
        { BLOCK_ALBUM, TEST_MESH_WATER, 30 },
        { BLOCK_SLAB, TEST_MESH_SOLID, 36 },
        { BLOCK_DOOR, TEST_MESH_SOLID, 30 },
        { BLOCK_DOOR_OPEN, TEST_MESH_SOLID, 30 },
        { BLOCK_STONE_STAIRS, TEST_MESH_SOLID, 72 },
        { BLOCK_WOOD_STAIRS, TEST_MESH_SOLID, 72 },
        { BLOCK_FENCE_GATE, TEST_MESH_SOLID, 18 },
        { BLOCK_FENCE_GATE_OPEN, TEST_MESH_SOLID, 18 },
        { BLOCK_GLASS_PANE, TEST_MESH_WATER, 30 },
        { BLOCK_FLOWER, TEST_MESH_FLORA, 18 },
        { BLOCK_MUSHROOM, TEST_MESH_FLORA, 18 },
        { BLOCK_TALL_GRASS, TEST_MESH_FLORA, 18 },
        { BLOCK_FERN, TEST_MESH_FLORA, 18 },
        { BLOCK_REED, TEST_MESH_FLORA, 18 },
        { BLOCK_MOSS_CARPET, TEST_MESH_FLORA, 12 },
        { BLOCK_LICHEN, TEST_MESH_FLORA, 18 },
        { BLOCK_MICROBIAL_MAT, TEST_MESH_FLORA, 12 },
        { BLOCK_MYCELIUM, TEST_MESH_FLORA, 12 },
        { BLOCK_CHEMO_MAT, TEST_MESH_FLORA, 12 },
        { BLOCK_OAK_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_OAK_LEAVES, TEST_MESH_WATER, 36 },
        { BLOCK_BIRCH_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_BIRCH_LEAVES, TEST_MESH_WATER, 36 },
        { BLOCK_ASPEN_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_ASPEN_LEAVES, TEST_MESH_WATER, 36 },
        { BLOCK_SPRUCE_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_SPRUCE_NEEDLES, TEST_MESH_WATER, 36 },
        { BLOCK_PINE_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_PINE_NEEDLES, TEST_MESH_WATER, 36 },
        { BLOCK_WILLOW_LOG, TEST_MESH_SOLID, 36 },
        { BLOCK_WILLOW_LEAVES, TEST_MESH_WATER, 36 },
        { BLOCK_BIG_BLUESTEM, TEST_MESH_FLORA, 18 },
        { BLOCK_BRACKEN, TEST_MESH_FLORA, 18 },
        { BLOCK_COMMON_REED, TEST_MESH_FLORA, 18 },
        { BLOCK_SPHAGNUM, TEST_MESH_FLORA, 12 },
        { BLOCK_HEATHER, TEST_MESH_FLORA, 18 },
        { BLOCK_FIREWEED, TEST_MESH_FLORA, 18 },
        { BLOCK_SAGUARO, TEST_MESH_SOLID, 36 },
        { BLOCK_LIVING_STEM, TEST_MESH_SOLID, 36 },
        { BLOCK_CANOPY_FROND, TEST_MESH_WATER, 36 },
        { BLOCK_LUMINOUS_POD, TEST_MESH_WATER, 36 },
        { BLOCK_FUNGAL_STEM, TEST_MESH_SOLID, 36 },
        { BLOCK_SPORE_CAP, TEST_MESH_WATER, 36 },
        { BLOCK_CRYSTAL_BLOOM, TEST_MESH_SOLID, 36 },
        { BLOCK_VENT_CHIMNEY, TEST_MESH_SOLID, 36 },
        { BLOCK_SPACESHIP, TEST_MESH_SOLID, 576 },
        { BLOCK_SPACESHIP_CORE_NORTH, TEST_MESH_SOLID, 576 },
        { BLOCK_SPACESHIP_CORE_EAST, TEST_MESH_SOLID, 576 },
        { BLOCK_SPACESHIP_CORE_SOUTH, TEST_MESH_SOLID, 576 },
        { BLOCK_SPACESHIP_CORE_WEST, TEST_MESH_SOLID, 576 }
    };
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];

    for (int index = 0; index < (int)(sizeof(cases) / sizeof(cases[0])); index++) {
        memset(blocks, 0, sizeof(blocks));
        blocks[5][6][7] = (unsigned short)cases[index].type;
        Mesh mesh = { 0 };
        assert(BuildTestMesh(
            (const unsigned short (*)[CHUNK_SIZE])blocks,
            cases[index].partition, &mesh));
        AssertMeshWellFormed(&mesh, cases[index].expectedVertexCount);
        FreeTestMesh(&mesh);
    }

    memset(blocks, 0, sizeof(blocks));
    blocks[5][6][7] = BLOCK_SPACESHIP_OCCUPIED;
    Mesh occupied = { 0 };
    assert(!BuildTestMesh(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        TEST_MESH_SOLID, &occupied));
    assert(occupied.vertexCount == 0);
    assert(occupied.vertices == NULL);
}

static void AssertEcologyPlantMeshShapes(void)
{
    typedef struct PlantShapeCase {
        BlockType type;
        float expectedHeight;
        bool carpet;
    } PlantShapeCase;
    static const PlantShapeCase cases[] = {
        { BLOCK_FLOWER, 0.62f, false },
        { BLOCK_MUSHROOM, 0.36f, false },
        { BLOCK_TALL_GRASS, 0.78f, false },
        { BLOCK_FERN, 0.62f, false },
        { BLOCK_REED, 0.96f, false },
        { BLOCK_MOSS_CARPET, 0.0f, true },
        { BLOCK_LICHEN, 0.34f, false },
        { BLOCK_MICROBIAL_MAT, 0.0f, true },
        { BLOCK_MYCELIUM, 0.0f, true },
        { BLOCK_CHEMO_MAT, 0.0f, true }
        , { BLOCK_BIG_BLUESTEM, 0.96f, false }
        , { BLOCK_BRACKEN, 0.68f, false }
        , { BLOCK_COMMON_REED, 0.98f, false }
        , { BLOCK_SPHAGNUM, 0.0f, true }
        , { BLOCK_HEATHER, 0.62f, false }
        , { BLOCK_FIREWEED, 0.90f, false }
    };
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    for (size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
        memset(blocks, 0, sizeof(blocks));
        blocks[5][6][7] = (unsigned short)cases[index].type;
        Mesh mesh = { 0 };
        assert(BuildTestMesh(
            (const unsigned short (*)[CHUNK_SIZE])blocks,
            TEST_MESH_FLORA, &mesh));
        AssertMeshWellFormed(&mesh, cases[index].carpet ? 12 : 18);
        float minX = INFINITY;
        float minY = INFINITY;
        float minZ = INFINITY;
        float maxX = -INFINITY;
        float maxY = -INFINITY;
        float maxZ = -INFINITY;
        for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
            minX = fminf(minX, mesh.vertices[vertex * 3]);
            minY = fminf(minY, mesh.vertices[vertex * 3 + 1]);
            minZ = fminf(minZ, mesh.vertices[vertex * 3 + 2]);
            maxX = fmaxf(maxX, mesh.vertices[vertex * 3]);
            maxY = fmaxf(maxY, mesh.vertices[vertex * 3 + 1]);
            maxZ = fmaxf(maxZ, mesh.vertices[vertex * 3 + 2]);
        }
        assert(fabsf((maxY - minY) - cases[index].expectedHeight) < 0.0001f);
        if (cases[index].carpet) {
            assert(maxX - minX > 0.9f);
            assert(maxZ - minZ > 0.9f);
        } else {
            assert(maxX - minX < 0.7f);
            assert(maxZ - minZ < 0.7f);
        }
        FreeTestMesh(&mesh);
    }
}

static void AssertFenceMeshContracts(void)
{
    typedef struct FenceCase {
        BlockType neighbor;
        int expectedVertexCount;
    } FenceCase;
    static const FenceCase cases[] = {
        { BLOCK_AIR, 36 },
        { BLOCK_FENCE, 72 },
        { BLOCK_FENCE_GATE, 54 },
        { BLOCK_FENCE_GATE_OPEN, 54 },
        { BLOCK_STONE, 60 }
    };
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];

    for (int index = 0; index < (int)(sizeof(cases) / sizeof(cases[0])); index++) {
        memset(blocks, 0, sizeof(blocks));
        blocks[5][6][7] = BLOCK_FENCE;
        blocks[6][6][7] = (unsigned short)cases[index].neighbor;
        Mesh mesh = { 0 };
        assert(BuildTestMesh(
            (const unsigned short (*)[CHUNK_SIZE])blocks,
            TEST_MESH_SOLID, &mesh));
        AssertMeshWellFormed(&mesh, cases[index].expectedVertexCount);
        FreeTestMesh(&mesh);
    }
}

static void AssertStandardBlockCullingAndPartitions(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    memset(blocks, 0, sizeof(blocks));
    blocks[2][4][2] = BLOCK_STONE;
    blocks[3][4][2] = BLOCK_STONE;
    blocks[8][4][8] = BLOCK_WATER;
    blocks[11][4][11] = BLOCK_FLOWER;

    Mesh solid = { 0 };
    Mesh water = { 0 };
    Mesh flora = { 0 };
    assert(BuildTestMesh(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        TEST_MESH_SOLID, &solid));
    assert(BuildTestMesh(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        TEST_MESH_WATER, &water));
    assert(BuildTestMesh(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        TEST_MESH_FLORA, &flora));
    AssertMeshWellFormed(&solid, 36);
    AssertMeshWellFormed(&water, 36);
    AssertMeshWellFormed(&flora, 18);
    FreeTestMesh(&solid);
    FreeTestMesh(&water);
    FreeTestMesh(&flora);
}

static void AssertGreedyMeshingContracts(void)
{
    static unsigned short
        blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    Mesh mesh = { 0 };

    memset(blocks, 0, sizeof(blocks));
    blocks[2][4][2] = BLOCK_STONE;
    blocks[3][4][2] = BLOCK_DIRT;
    assert(BuildGreedySolidMesh(blocks, GREEDY_MESH_MAX_SPAN, &mesh));
    AssertMeshWellFormed(&mesh, 60);
    FreeTestMesh(&mesh);

    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
            for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                blocks[lx][y][lz] = BLOCK_STONE;
            }
        }
    }
    assert(BuildGreedySolidMesh(blocks, GREEDY_MESH_MAX_SPAN, &mesh));
    AssertMeshWellFormed(&mesh, 36);
    for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
        assert(mesh.texcoords[vertex * 2] < 0.0f);
        assert(mesh.texcoords[vertex * 2 + 1] < 0.0f);
    }
    for (int firstVertex = 0; firstVertex < mesh.vertexCount;
         firstVertex += 6) {
        float tileX = -1.0f;
        float tileY = -1.0f;
        for (int offset = 0; offset < 6; offset++) {
            int vertex = firstVertex + offset;
            float logicalU = -mesh.texcoords[vertex * 2] - 1.0f;
            float logicalV = -mesh.texcoords[vertex * 2 + 1] - 1.0f;
            float currentTileX = floorf(
                logicalU / (float)GREEDY_MESH_UV_STRIDE);
            float currentTileY = floorf(
                logicalV / (float)GREEDY_MESH_UV_STRIDE);
            if (offset == 0) {
                tileX = currentTileX;
                tileY = currentTileY;
            } else {
                assert(currentTileX == tileX);
                assert(currentTileY == tileY);
            }
            float localU = logicalU -
                currentTileX * (float)GREEDY_MESH_UV_STRIDE;
            float localV = logicalV -
                currentTileY * (float)GREEDY_MESH_UV_STRIDE;
            assert(localU >= 0.0f && localU <= (float)CHUNK_SIZE);
            assert(localV >= 0.0f && localV <= (float)CHUNK_SIZE);
        }
    }
    FreeTestMesh(&mesh);

    assert(BuildGreedySolidMesh(
        blocks, GREEDY_MESH_SPHERICAL_MAX_SPAN, &mesh));
    int rectanglesPerFace =
        (CHUNK_SIZE / GREEDY_MESH_SPHERICAL_MAX_SPAN) *
        (CHUNK_SIZE / GREEDY_MESH_SPHERICAL_MAX_SPAN);
    AssertMeshWellFormed(&mesh, rectanglesPerFace * 6 * 6);
    FreeTestMesh(&mesh);

    memset(blocks, 0, sizeof(blocks));
    blocks[4][4][4] = BLOCK_STONE;
    blocks[5][4][4] = BLOCK_STONE;
    blocks[3][5][4] = BLOCK_STONE;
    assert(BuildGreedySolidMesh(blocks, GREEDY_MESH_MAX_SPAN, &mesh));
    int lowerTopFaces = 0;
    bool preservedAoGradient = false;
    for (int firstVertex = 0; firstVertex < mesh.vertexCount;
         firstVertex += 6) {
        float minX = INFINITY;
        float maxX = -INFINITY;
        float minY = INFINITY;
        float maxY = -INFINITY;
        float minAo = INFINITY;
        float maxAo = -INFINITY;
        for (int offset = 0; offset < 6; offset++) {
            int vertex = firstVertex + offset;
            minX = fminf(minX, mesh.vertices[vertex * 3]);
            maxX = fmaxf(maxX, mesh.vertices[vertex * 3]);
            minY = fminf(minY, mesh.vertices[vertex * 3 + 1]);
            maxY = fmaxf(maxY, mesh.vertices[vertex * 3 + 1]);
            minAo = fminf(minAo, mesh.texcoords2[vertex * 2]);
            maxAo = fmaxf(maxAo, mesh.texcoords2[vertex * 2]);
        }
        if (mesh.normals[firstVertex * 3 + 1] < 0.9f ||
            fabsf(minY - 5.0f) > 0.001f ||
            fabsf(maxY - 5.0f) > 0.001f || minX < 3.999f ||
            maxX > 6.001f) {
            continue;
        }
        lowerTopFaces++;
        assert(fabsf((maxX - minX) - 1.0f) < 0.001f);
        if (minX < 4.5f && maxAo - minAo > 0.1f) {
            preservedAoGradient = true;
        }
    }
    assert(lowerTopFaces == 2);
    assert(preservedAoGradient);
    FreeTestMesh(&mesh);

    /* Unknown halo cells are unknown, not solid. A flat exposed top must not
     * inherit fake corner occlusion from uncompressed neighboring chunks. */
    memset(blocks, 0, sizeof(blocks));
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            blocks[lx][8][lz] = BLOCK_STONE;
        }
    }
    ChunkTestBoundarySnapshot unknownBoundary = { 0 };
    assert(BuildGreedySolidMeshWithBoundary(
        blocks, GREEDY_MESH_MAX_SPAN, &unknownBoundary, &mesh));
    int flatTopFaces = 0;
    for (int firstVertex = 0; firstVertex < mesh.vertexCount;
         firstVertex += 6) {
        if (mesh.normals[firstVertex * 3 + 1] < 0.9f) continue;
        for (int offset = 0; offset < 6; offset++) {
            int vertex = firstVertex + offset;
            assert(fabsf(mesh.texcoords2[vertex * 2] - 1.0f) < 0.001f);
        }
        flatTopFaces++;
    }
    assert(flatTopFaces > 0);
    FreeTestMesh(&mesh);
}

static void AssertSolidFacesRemainVisibleUnderwater(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    memset(blocks, 0, sizeof(blocks));
    blocks[4][4][4] = BLOCK_STONE;
    blocks[5][4][4] = BLOCK_WATER;

    Mesh solid = { 0 };
    Mesh water = { 0 };
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_SOLID, &solid));
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_WATER, &water));
    AssertMeshWellFormed(&solid, 36);
    AssertMeshWellFormed(&water, 30);
    FreeTestMesh(&solid);
    FreeTestMesh(&water);
}

static void AssertWetBankStopsAtDryStone(void)
{
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE] = { 0 };
    ChunkTestBoundarySnapshot boundary = { 0 };
    blocks[4][0][4] = blocks[4][0][5] = BLOCK_STONE;
    // The water is in the section below, outside the +X face of the first stone.
    boundary.known[6][0][5] = 1;
    boundary.blocks[6][0][5] = BLOCK_WATER;
    boundary.volumes[6][0][5] = WATER_VOLUME_CAPACITY;
    Mesh mesh = { 0 };
    assert(BuildGreedySolidMeshWithBoundary(blocks, CHUNK_SIZE, &boundary, &mesh));
    int wet = 0, dry = 0;
    for (int i = 0; i < mesh.vertexCount; i++) {
        if (mesh.normals[i*3] != 1.0f) continue;
        const unsigned char *rgb = &mesh.colors[i*4];
        if (rgb[0] < rgb[2]) {
            assert(mesh.vertices[i*3+2] <= 5.0f);
            wet++;
        } else {
            assert(rgb[0] == 255 && mesh.vertices[i*3+2] >= 5.0f);
            dry++;
        }
    }
    assert(wet == 6 && dry == 6);
    FreeTestMesh(&mesh);

    blocks[5][0][4] = BLOCK_WATER;
    assert(BuildGreedySolidMeshWithBoundary(blocks, CHUNK_SIZE, &boundary, &mesh));
    for (int i = 0; i < mesh.vertexCount; i++) {
        assert(mesh.colors[i*4] == 255);
    }
    FreeTestMesh(&mesh);
}

static void AssertUnknownWaterNeighborsAreConservative(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    memset(blocks, 0, sizeof(blocks));
    memset(chunks, 0, sizeof(Chunk) * MAX_ACTIVE_CHUNKS);
    blocks[CHUNK_SIZE - 1][4][8] = BLOCK_WATER;

    Mesh water = { 0 };
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_WATER, &water));
    // The east face is hidden while the streamed neighbor is unknown.
    AssertMeshWellFormed(&water, 30);
    FreeTestMesh(&water);

    chunks[0].loaded = true;
    chunks[0].spherical = true;
    chunks[0].cx = 1;
    chunks[0].cz = 0;
    chunks[0].surfaceAddress = ChunkSurfaceAddressAt(1, 0);
    chunks[0].surfaceKey = ChunkSurfaceKeyAt(1, 0);
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_WATER, &water));
    // A loaded chunk with an unresolved section is still unknown.
    AssertMeshWellFormed(&water, 30);
    FreeTestMesh(&water);

    assert(ChunkMarkTerrainSectionResolved(&chunks[0], 0));
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_WATER, &water));
    // A resolved empty section makes the actual exposed face visible.
    AssertMeshWellFormed(&water, 36);
    FreeTestMesh(&water);

    ChunkSection *neighbor = ChunkGetSection(&chunks[0], 0, true);
    assert(neighbor != NULL);
    neighbor->blocks[0][4][8] = BLOCK_WATER;
    assert(BuildTestMesh((const unsigned short (*)[CHUNK_SIZE])blocks,
                         TEST_MESH_WATER, &water));
    // Matching water on both sides of the chunk border has no internal face.
    AssertMeshWellFormed(&water, 30);
    FreeTestMesh(&water);
    ChunkClearBlockStorage(&chunks[0]);
    memset(chunks, 0, sizeof(Chunk) * MAX_ACTIVE_CHUNKS);
}

static void AssertLightingVertexData(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    memset(blocks, 0, sizeof(blocks));
    blocks[4][4][4] = BLOCK_STONE;
    blocks[5][5][4] = BLOCK_STONE;
    blocks[4][5][5] = BLOCK_STONE;
    blocks[5][5][5] = BLOCK_STONE;
    Mesh mesh = { 0 };
    assert(BuildSurfaceSolidMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &mesh));
    assert(mesh.texcoords2 != NULL);
    bool sawOpenCorner = false;
    bool sawOccludedCorner = false;
    for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
        float ao = mesh.texcoords2[vertex * 2];
        float localLight = mesh.texcoords2[vertex * 2 + 1];
        assert(ao >= 0.48f && ao <= 1.0f);
        assert(localLight == 0.0f);
        if (ao > 0.99f) sawOpenCorner = true;
        if (ao < 0.60f) sawOccludedCorner = true;
    }
    assert(sawOpenCorner);
    assert(sawOccludedCorner);
    FreeTestMesh(&mesh);
}

static void AssertSurfaceFloraMeshPartition(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    memset(blocks, 0, sizeof(blocks));
    blocks[2][4][3] = BLOCK_STONE;
    blocks[5][5][6] = BLOCK_FLOWER;
    blocks[9][6][9] = BLOCK_MUSHROOM;
    blocks[8][4][8] = BLOCK_WATER;

    Mesh legacySolid = { 0 };
    Mesh legacyTransparent = { 0 };
    Mesh solid = { 0 };
    Mesh water = { 0 };
    Mesh flora = { 0 };
    assert(BuildMeshData((const unsigned short (*)[CHUNK_SIZE])blocks,
                         WORLD_HEIGHT, 0, 0, 0, false, faces,
                         NULL, 0, &legacySolid));
    assert(BuildMeshData((const unsigned short (*)[CHUNK_SIZE])blocks,
                         WORLD_HEIGHT, 0, 0, 0, true, faces,
                         NULL, 0, &legacyTransparent));
    assert(BuildSurfaceSolidMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &solid));
    assert(BuildSurfaceWaterMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        NULL, WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &water));
    assert(BuildFloraMeshData((const unsigned short (*)[CHUNK_SIZE])blocks,
                              WORLD_HEIGHT, 0, 0, 0, faces,
                              NULL, 0, &flora));
    assert(flora.vertexCount == 36);
    unsigned char baseColors[36 * 4];
    memcpy(baseColors, flora.colors, sizeof(baseColors));
    const float centers[2][2] = { { 5.5f, 6.5f }, { 9.5f, 9.5f } };
    for (int group = 0; group < 2; group++) {
        int firstVertex = group * 18;
        for (int vertex = firstVertex; vertex < firstVertex + 18; vertex++) {
            assert(fabsf(flora.vertices[vertex * 3] - centers[group][0]) <
                   0.33f);
            assert(fabsf(flora.vertices[vertex * 3 + 2] - centers[group][1]) <
                   0.33f);
        }
    }
    const float presence[2] = { 0.0f, 1.0f };
    const FloraVisualInstance plantInstances[2] = {
        { .firstVertex = 0, .vertexCount = 18,
          .anchor = { 5.5f, 5.0f, 6.5f }, .height = 0.62f,
          .windResponse = 1.0f },
        { .firstVertex = 18, .vertexCount = 18,
          .anchor = { 9.5f, 6.0f, 9.5f }, .height = 0.36f,
          .windResponse = 1.0f }
    };
    assert(ApplyFloraMeshInstancePresenceColors(
        flora.colors, baseColors, flora.vertexCount, presence,
        plantInstances, 2, 1.0f));
    for (int vertex = 0; vertex < 18; vertex++) {
        int color = vertex * 4;
        assert(flora.colors[color] ==
               (unsigned char)lroundf((float)baseColors[color] * 0.55f));
        assert(flora.colors[color + 1] ==
               (unsigned char)lroundf((float)baseColors[color + 1] * 0.42f));
        assert(flora.colors[color + 2] ==
               (unsigned char)lroundf((float)baseColors[color + 2] * 0.32f));
        assert(flora.colors[color + 3] == baseColors[color + 3]);
    }
    for (int vertex = 18; vertex < 36; vertex++) {
        int color = vertex * 4;
        assert(memcmp(&flora.colors[color], &baseColors[color], 4) == 0);
    }
    assert(!ApplyFloraMeshInstancePresenceColors(
        flora.colors, baseColors, flora.vertexCount, presence,
        plantInstances, 2, 1.0f));

    memcpy(flora.colors, baseColors, sizeof(baseColors));
    const FloraVisualInstance instances[2] = {
        { .firstVertex = 0, .vertexCount = 6,
          .anchor = { 0 }, .height = 0.4f, .windResponse = 1.0f },
        { .firstVertex = 6, .vertexCount = 30,
          .anchor = { 0 }, .height = 2.5f, .windResponse = 0.25f }
    };
    assert(ApplyFloraMeshInstancePresenceColors(
        flora.colors, baseColors, flora.vertexCount, presence,
        instances, 2, 1.0f));
    for (int vertex = 0; vertex < 6; vertex++) {
        int color = vertex * 4;
        assert(flora.colors[color] ==
               (unsigned char)lroundf((float)baseColors[color] * 0.55f));
        assert(flora.colors[color + 1] ==
               (unsigned char)lroundf((float)baseColors[color + 1] * 0.42f));
        assert(flora.colors[color + 2] ==
               (unsigned char)lroundf((float)baseColors[color + 2] * 0.32f));
        assert(flora.colors[color + 3] == baseColors[color + 3]);
    }
    assert(memcmp(&flora.colors[6 * 4], &baseColors[6 * 4],
                  (size_t)30 * 4u) == 0);
    assert(!ApplyFloraMeshInstancePresenceColors(
        flora.colors, baseColors, flora.vertexCount, presence,
        instances, 2, 1.0f));
    assert(legacySolid.vertexCount == solid.vertexCount);
    assert(legacyTransparent.vertexCount == water.vertexCount + flora.vertexCount);

    FreeTestMesh(&legacySolid);
    FreeTestMesh(&legacyTransparent);
    FreeTestMesh(&solid);
    FreeTestMesh(&water);
    FreeTestMesh(&flora);
}

static void AssertPartialWaterVolumeHeight(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static unsigned char volumes[CHUNK_SIZE * WORLD_HEIGHT * CHUNK_SIZE];
    memset(blocks, 0, sizeof(blocks));
    memset(volumes, 0, sizeof(volumes));
    const int lx = 4;
    const int y = 10;
    const int lz = 4;
    blocks[lx][y][lz] = BLOCK_WATER;
    volumes[(lx * WORLD_HEIGHT + y) * CHUNK_SIZE + lz] = 127u;

    Mesh mesh = { 0 };
    assert(BuildSurfaceWaterMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks, volumes,
        WORLD_HEIGHT, 0, 0, 0, TEST_CHUNK_FACES, NULL, 0, &mesh));
    AssertMeshWellFormed(&mesh, 36);
    float expectedTop = (float)y + 127.0f / 255.0f;
    float maximumY = -INFINITY;
    for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
        float vertexY = mesh.vertices[vertex * 3 + 1];
        if (vertexY > maximumY) maximumY = vertexY;
        assert(vertexY <= expectedTop + 0.0001f);
        assert(vertexY >= (float)y - 0.0001f);
    }
    assert(fabsf(maximumY - expectedTop) < 0.0001f);
    FreeTestMesh(&mesh);
}

static void AssertStairsMeshCapacity(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    memset(blocks, 0, sizeof(blocks));
    blocks[4][5][7] = BLOCK_STONE_STAIRS;

    Mesh mesh = { 0 };
    assert(BuildSurfaceSolidMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &mesh));
    assert(mesh.vertexCount == 12 * 6);
    assert(mesh.triangleCount == 12 * 2);
    FreeTestMesh(&mesh);
}

static void AssertDoorMeshCapacityWithOcclusion(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    memset(blocks, 0, sizeof(blocks));
    blocks[4][5][7] = BLOCK_DOOR;
    blocks[4][5][6] = BLOCK_STONE;

    Mesh mesh = { 0 };
    assert(BuildSurfaceSolidMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &mesh));
    assert(mesh.vertexCount == (4 + 5) * 6);
    FreeTestMesh(&mesh);
}

static void AssertSpaceshipMeshCapacityAndBounds(void)
{
    static unsigned short blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    const int blockX = 4;
    const int blockY = 5;
    const int blockZ = 7;
    memset(blocks, 0, sizeof(blocks));
    blocks[blockX][blockY][blockZ] = BLOCK_SPACESHIP;

    Mesh mesh = { 0 };
    assert(BuildSurfaceSolidMeshData(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &mesh));
    assert(mesh.vertexCount == 96 * 6);
    assert(mesh.triangleCount == 96 * 2);

    float minX = INFINITY;
    float minY = INFINITY;
    float minZ = INFINITY;
    float maxX = -INFINITY;
    float maxY = -INFINITY;
    float maxZ = -INFINITY;
    for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
        float x = mesh.vertices[vertex * 3 + 0];
        float y = mesh.vertices[vertex * 3 + 1];
        float z = mesh.vertices[vertex * 3 + 2];
        minX = fminf(minX, x);
        minY = fminf(minY, y);
        minZ = fminf(minZ, z);
        maxX = fmaxf(maxX, x);
        maxY = fmaxf(maxY, y);
        maxZ = fmaxf(maxZ, z);

        float nx = mesh.normals[vertex * 3 + 0];
        float ny = mesh.normals[vertex * 3 + 1];
        float nz = mesh.normals[vertex * 3 + 2];
        assert(fabsf(nx * nx + ny * ny + nz * nz - 1.0f) < 0.001f);
    }
    assert(minX >= (float)blockX && maxX <= (float)blockX + 1.0f);
    assert(minY >= (float)blockY && maxY <= (float)blockY + 1.0f);
    assert(minZ >= (float)blockZ && maxZ <= (float)blockZ + 1.0f);
    assert(maxX - minX > 0.85f);
    assert(maxY - minY < 0.90f);
    assert(maxZ - minZ > 0.80f);
    FreeTestMesh(&mesh);

    for (int direction = 0; direction < 4; direction++) {
        memset(blocks, 0, sizeof(blocks));
        blocks[blockX][blockY][blockZ] =
            (unsigned short)(BLOCK_SPACESHIP_CORE_NORTH + direction);
        blocks[blockX + 1][blockY][blockZ] = BLOCK_SPACESHIP_OCCUPIED;
        assert(BuildSurfaceSolidMeshData(
            (const unsigned short (*)[CHUNK_SIZE])blocks,
            WORLD_HEIGHT, 0, 0, 0, faces, NULL, 0, &mesh));
        assert(mesh.vertexCount == 96 * 6);

        minX = minY = minZ = INFINITY;
        maxX = maxY = maxZ = -INFINITY;
        for (int vertex = 0; vertex < mesh.vertexCount; vertex++) {
            float x = mesh.vertices[vertex * 3];
            float y = mesh.vertices[vertex * 3 + 1];
            float z = mesh.vertices[vertex * 3 + 2];
            minX = fminf(minX, x);
            minY = fminf(minY, y);
            minZ = fminf(minZ, z);
            maxX = fmaxf(maxX, x);
            maxY = fmaxf(maxY, y);
            maxZ = fmaxf(maxZ, z);
            float nx = mesh.normals[vertex * 3];
            float ny = mesh.normals[vertex * 3 + 1];
            float nz = mesh.normals[vertex * 3 + 2];
            assert(fabsf(nx * nx + ny * ny + nz * nz - 1.0f) < 0.001f);
        }
        assert(minX >= (float)blockX - 1.0f);
        assert(maxX <= (float)blockX + 3.0f);
        assert(minY >= (float)blockY);
        assert(maxY <= (float)blockY + 2.0f);
        assert(minZ >= (float)blockZ - 1.0f);
        assert(maxZ <= (float)blockZ + 3.0f);
        assert(maxX - minX > 3.70f);
        assert(maxZ - minZ > 3.70f);
        FreeTestMesh(&mesh);
    }
}

static void AssertFloraStructureInstancePartition(void)
{
    static Chunk chunk;
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    memset(&chunk, 0, sizeof(chunk));
    chunk.loaded = true;
    chunk.floraStructureCount = 4;
    chunk.floraStructures[0] = (FloraStructureInstance){
        .kind = FLORA_STRUCTURE_ALIEN_CANOPY,
        .taxonId = -1,
        .shapeHash = 0u,
        .rootX = 2, .groundY = 3, .rootZ = 2,
        .minX = 0, .minY = 4, .minZ = 0,
        .maxX = 4, .maxY = 8, .maxZ = 4,
        .primaryBlock = BLOCK_LIVING_STEM,
        .accentBlock = BLOCK_CANOPY_FROND,
        .windResponse = 1.0f
    };
    chunk.floraStructures[1] = (FloraStructureInstance){
        .kind = FLORA_STRUCTURE_CRYSTAL,
        .taxonId = -1,
        .shapeHash = 1u,
        .rootX = 8, .groundY = 3, .rootZ = 2,
        .minX = 7, .minY = 4, .minZ = 1,
        .maxX = 9, .maxY = 6, .maxZ = 3,
        .primaryBlock = BLOCK_CRYSTAL_BLOOM,
        .accentBlock = BLOCK_CRYSTAL_BLOOM,
        .windResponse = 0.12f
    };
    chunk.floraStructures[2] = (FloraStructureInstance){
        .kind = FLORA_STRUCTURE_SPORE,
        .taxonId = -1,
        .shapeHash = 0u,
        .rootX = 2, .groundY = 3, .rootZ = 9,
        .minX = 1, .minY = 4, .minZ = 8,
        .maxX = 3, .maxY = 8, .maxZ = 10,
        .primaryBlock = BLOCK_FUNGAL_STEM,
        .accentBlock = BLOCK_SPORE_CAP,
        .windResponse = 0.65f
    };
    chunk.floraStructures[3] = (FloraStructureInstance){
        .kind = FLORA_STRUCTURE_THERMAL_VENT,
        .taxonId = -1,
        .shapeHash = 0u,
        .rootX = 8, .groundY = 3, .rootZ = 9,
        .minX = 7, .minY = 4, .minZ = 9,
        .maxX = 9, .maxY = 7, .maxZ = 10,
        .primaryBlock = BLOCK_VENT_CHIMNEY,
        .accentBlock = BLOCK_CHEMO_MAT,
        .windResponse = 0.05f
    };

    ChunkSetLocalBlock(&chunk, 2, 6, 2, BLOCK_CANOPY_FROND);
    ChunkSetLocalBlock(&chunk, 2, 8, 2, BLOCK_LUMINOUS_POD);
    ChunkSetLocalBlock(&chunk, 2, 5, 2, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 4, 4, 4, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 8, 4, 2, BLOCK_CRYSTAL_BLOOM);
    ChunkSetLocalBlock(&chunk, 8, 5, 2, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 9, 5, 3, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 2, 7, 9, BLOCK_SPORE_CAP);
    ChunkSetLocalBlock(&chunk, 2, 5, 9, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 3, 4, 10, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 8, 4, 9, BLOCK_VENT_CHIMNEY);
    ChunkSetLocalBlock(&chunk, 8, 5, 9, BLOCK_STONE);
    ChunkSetLocalBlock(&chunk, 9, 5, 10, BLOCK_STONE);

    Mesh flora = { 0 };
    FloraVisualInstance *instances = NULL;
    int instanceCount = 0;
    assert(BuildChunkFloraMeshData(
        &chunk, faces, NULL, 0, &flora, &instances, &instanceCount));
    assert(instanceCount == 4);
    const int expectedVertexCounts[4] = { 72, 36, 36, 36 };
    int firstVertex = 0;
    for (int index = 0; index < instanceCount; index++) {
        assert(instances[index].firstVertex == firstVertex);
        assert(instances[index].vertexCount == expectedVertexCounts[index]);
        assert(instances[index].taxonId == -1);
        assert(instances[index].anchor.x ==
               (float)chunk.floraStructures[index].rootX + 0.5f);
        assert(instances[index].anchor.y ==
               (float)chunk.floraStructures[index].groundY + 1.0f);
        assert(instances[index].anchor.z ==
               (float)chunk.floraStructures[index].rootZ + 0.5f);
        assert(instances[index].height ==
               (float)(chunk.floraStructures[index].maxY -
                       chunk.floraStructures[index].groundY));
        assert(instances[index].windResponse ==
               chunk.floraStructures[index].windResponse);
        firstVertex += expectedVertexCounts[index];
    }
    assert(flora.vertexCount == firstVertex);

    const ChunkSection *section = ChunkGetSectionConst(&chunk, 0);
    assert(section);
    Mesh rawTransparent = { 0 };
    assert(BuildSurfaceWaterMeshData(
        (const unsigned short (*)[CHUNK_SIZE])section->blocks, NULL,
        SURFACE_SECTION_HEIGHT, 0, 0, 0, faces, NULL, 0,
        &rawTransparent));
    AssertMeshWellFormed(&rawTransparent, 102);
    FreeTestMesh(&rawTransparent);
    Mesh waterWithoutFlora = { 0 };
    assert(!ChunksTestBuildSurfaceWaterMeshDataWithSnapshot(
        section->blocks, NULL, 0, 0, 0,
        chunk.floraStructures, chunk.floraStructureCount,
        faces, NULL, 0, NULL, &waterWithoutFlora));
    assert(waterWithoutFlora.vertexCount == 0);

    free(instances);
    FreeTestMesh(&flora);
}

static void AssertHomeTreeFloraMeshPartition(void)
{
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    const FloraTaxon *taxon = FloraTaxonAt(FLORA_TAXON_OAK);
    assert(taxon);
    HomeTreeShapeSpec spec = {
        .rootX = 8,
        .baseY = 15,
        .rootZ = 8,
        .taxonId = FLORA_TAXON_OAK,
        .shapeHash = 0x53a19c7du,
        .primaryBlock = taxon->primaryBlock,
        .accentBlock = taxon->accentBlock
    };
    HomeTreeShapeBounds bounds = { 0 };
    assert(HomeTreeShapeBoundsAt(&spec, &bounds));
    assert(SurfaceSectionYFromBlockY(bounds.minY) == 0);
    assert(SurfaceSectionYFromBlockY(bounds.maxY) >= 1);

    Chunk full = { .cx = 0, .cz = 0, .loaded = true };
    Chunk logsOnly = { .cx = 0, .cz = 0, .loaded = true };
    FloraStructureInstance structure = {
        .kind = FLORA_STRUCTURE_HOME_TREE,
        .taxonId = FLORA_TAXON_OAK,
        .shapeHash = spec.shapeHash,
        .rootX = spec.rootX,
        .groundY = spec.baseY - 1,
        .rootZ = spec.rootZ,
        .minX = bounds.minX,
        .minY = bounds.minY,
        .minZ = bounds.minZ,
        .maxX = bounds.maxX,
        .maxY = bounds.maxY,
        .maxZ = bounds.maxZ,
        .primaryBlock = taxon->primaryBlock,
        .accentBlock = taxon->accentBlock,
        .windResponse = taxon->windResponse
    };
    full.floraStructures[0] = structure;
    full.floraStructureCount = 1;
    logsOnly.floraStructures[0] = structure;
    logsOnly.floraStructureCount = 1;
    HomeTreeTestEmitterContext fullContext = {
        .chunk = &full,
        .accentBlock = taxon->accentBlock,
        .includeAccent = true
    };
    HomeTreeTestEmitterContext logContext = {
        .chunk = &logsOnly,
        .accentBlock = taxon->accentBlock,
        .includeAccent = false
    };
    assert(HomeTreeShapeEmit(&spec, EmitHomeTreeTestBlock, &fullContext));
    assert(HomeTreeShapeEmit(&spec, EmitHomeTreeTestBlock, &logContext));

    int leafCount = 0;
    for (int sectionIndex = 0; sectionIndex < full.sectionCount;
         sectionIndex++) {
        const ChunkSection *section = full.sections[sectionIndex];
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
                for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                    if (section->blocks[lx][y][lz] == taxon->accentBlock) {
                        leafCount++;
                    }
                }
            }
        }
        Mesh solid = { 0 };
        assert(!BuildChunkSurfaceSolidMeshData(
            section->blocks,
            section->sectionY * SURFACE_SECTION_HEIGHT,
            full.cx, full.cz, NULL, full.floraStructures,
            full.floraStructureCount, faces, NULL, 0,
            GREEDY_MESH_MAX_SPAN, NULL, &solid));
        assert(solid.vertexCount == 0);

        unsigned short lodBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                                [CHUNK_SIZE];
        CopyBlocksWithoutFloraStructures(
            lodBlocks, section->blocks,
            section->sectionY * SURFACE_SECTION_HEIGHT,
            full.cx, full.cz, NULL, full.floraStructures,
            full.floraStructureCount);
        assert(lodBlocks[8][15][8] == BLOCK_AIR);
    }
    assert(leafCount > 20);

    Mesh fullMesh = { 0 };
    FloraVisualInstance *fullInstances = NULL;
    int fullInstanceCount = 0;
    assert(BuildChunkFloraMeshData(
        &full, faces, NULL, 0, &fullMesh,
        &fullInstances, &fullInstanceCount));
    Mesh logMesh = { 0 };
    FloraVisualInstance *logInstances = NULL;
    int logInstanceCount = 0;
    assert(BuildChunkFloraMeshData(
        &logsOnly, faces, NULL, 0, &logMesh,
        &logInstances, &logInstanceCount));
    assert(fullInstanceCount >= 2);
    assert(logInstanceCount >= 2);
    assert(fullMesh.vertexCount > logMesh.vertexCount);
    for (int index = 0; index < fullInstanceCount; index++) {
        assert(fullInstances[index].taxonId == FLORA_TAXON_OAK);
        assert(fullInstances[index].windResponse == taxon->windResponse);
        assert(fullInstances[index].anchor.x == 8.5f);
        assert(fullInstances[index].anchor.y == 15.0f);
        assert(fullInstances[index].anchor.z == 8.5f);
    }

    Mesh halfProxy = { 0 };
    Mesh quarterProxy = { 0 };
    assert(BuildChunkLodFloraMeshData(
        0, 0, 0, CHUNK_LOD_HALF, NULL, NULL, &structure, 1, faces, NULL,
        &halfProxy));
    assert(BuildChunkLodFloraMeshData(
        0, 0, 0, CHUNK_LOD_QUARTER, NULL, NULL, &structure, 1, faces, NULL,
        &quarterProxy));
    assert(halfProxy.vertexCount >= quarterProxy.vertexCount);
    FreeTestMesh(&halfProxy);
    FreeTestMesh(&quarterProxy);

    free(fullInstances);
    free(logInstances);
    FreeTestMesh(&fullMesh);
    FreeTestMesh(&logMesh);
    ChunkClearBlockStorage(&full);
    ChunkClearBlockStorage(&logsOnly);
}

static void AssertSolidSnapshotDoesNotReadLiveChunks(void)
{
    UnloadAllChunks();

    unsigned short blocks[CHUNK_SIZE]
                         [SURFACE_SECTION_HEIGHT]
                         [CHUNK_SIZE] = { 0 };
    blocks[CHUNK_SIZE - 1][8][8] = BLOCK_STONE;

    ChunkTestBoundarySnapshot boundary = { 0 };
    boundary.blocks[CHUNK_SIZE + 1][8 + 1][8 + 1] = BLOCK_STONE;
    boundary.blocks[0][8 + 1][8 + 1] = BLOCK_WATER;
    boundary.volumes[0][8 + 1][8 + 1] = WATER_VOLUME_CAPACITY;
    boundary.known[0][8 + 1][8 + 1] = 1u;

    BlockType boundaryBlock = BLOCK_AIR;
    unsigned char boundaryVolume = 0u;
    assert(ChunksTestSurfaceBoundaryCellAt(
        &boundary, -1, 8, 8, &boundaryBlock, &boundaryVolume));
    assert(boundaryBlock == BLOCK_WATER);
    assert(boundaryVolume == WATER_VOLUME_CAPACITY);

    terrainBaseBlockLookups = 0;
    Mesh mesh = { 0 };
    assert(ChunksTestBuildMeshDataFilteredWithSnapshot(
        (const unsigned short (*)[CHUNK_SIZE])blocks,
        SURFACE_SECTION_HEIGHT, 0, 0, 0,
        false, false, false, false, TEST_CHUNK_FACES,
        NULL, 0, &boundary, &mesh));
    AssertMeshWellFormed(&mesh, 30);
    assert(terrainBaseBlockLookups == 0);
    FreeTestMesh(&mesh);
}

static int LodTestTerrainHeight(int worldX, int worldZ)
{
    (void)worldX;
    return 3 + PositiveMod(worldZ, 12) / 4;
}

static void FillLodTestTerrain(
    int chunkX, int chunkZ,
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    ChunkTestBoundarySnapshot *boundary)
{
    memset(blocks, 0, sizeof(unsigned short[CHUNK_SIZE]
                            [SURFACE_SECTION_HEIGHT][CHUNK_SIZE]));
    memset(boundary, 0, sizeof(*boundary));
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            int height = LodTestTerrainHeight(
                chunkX * CHUNK_SIZE + lx, chunkZ * CHUNK_SIZE + lz);
            for (int y = 0; y < height; y++) {
                blocks[lx][y][lz] = BLOCK_STONE;
            }
        }
    }
    for (int px = 0; px < CHUNK_SIZE + 2; px++) {
        for (int py = 0; py < SURFACE_SECTION_HEIGHT + 2; py++) {
            for (int pz = 0; pz < CHUNK_SIZE + 2; pz++) {
                int localY = py - 1;
                int height = LodTestTerrainHeight(
                    chunkX * CHUNK_SIZE + px - 1,
                    chunkZ * CHUNK_SIZE + pz - 1);
                boundary->known[px][py][pz] = 1u;
                if (localY >= 0 && localY < height) {
                    boundary->blocks[px][py][pz] = BLOCK_STONE;
                }
            }
        }
    }
}

static float MeshMaximumYAt(const Mesh *mesh, float x, float z)
{
    float maximum = -INFINITY;
    for (int vertex = 0; vertex < mesh->vertexCount; vertex++) {
        float vx = mesh->vertices[vertex * 3];
        float vy = mesh->vertices[vertex * 3 + 1];
        float vz = mesh->vertices[vertex * 3 + 2];
        if (fabsf(vx - x) < 0.001f && fabsf(vz - z) < 0.001f) {
            maximum = fmaxf(maximum, vy);
        }
    }
    return maximum;
}

static void AssertChunkLodHeightfieldContracts(void)
{
    unsigned short leftBlocks[CHUNK_SIZE]
                             [SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    unsigned short rightBlocks[CHUNK_SIZE]
                              [SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    ChunkTestBoundarySnapshot leftBoundary;
    ChunkTestBoundarySnapshot rightBoundary;
    FillLodTestTerrain(0, 0, leftBlocks, &leftBoundary);
    FillLodTestTerrain(1, 0, rightBlocks, &rightBoundary);

    Mesh half = { 0 };
    Mesh quarter = { 0 };
    assert(ChunksTestBuildLodHeightfieldMeshData(
        leftBlocks, 0, 0, CHUNK_LOD_HALF, &leftBoundary, &half));
    assert(ChunksTestBuildLodHeightfieldMeshData(
        rightBlocks, 1, 0, CHUNK_LOD_QUARTER,
        &rightBoundary, &quarter));
    // Three exposed risers across the chunk. No skirts inside solid ground.
    AssertMeshWellFormed(&half, (4*4 + 3*4)*6);
    AssertMeshWellFormed(&quarter, (4*2 + 3*2)*6);

    float minU = INFINITY;
    float maxU = -INFINITY;
    float minV = INFINITY;
    float maxV = -INFINITY;
    for (int vertex = 0; vertex < 6; vertex++) {
        float u = half.texcoords[vertex * 2];
        float v = half.texcoords[vertex * 2 + 1];
        assert(u < 0.0f && v < 0.0f);
        minU = fminf(minU, u);
        maxU = fmaxf(maxU, u);
        minV = fminf(minV, v);
        maxV = fmaxf(maxV, v);
        assert(half.normals[vertex * 3 + 1] > 0.0f);
    }
    assert(fabsf((maxU - minU) - 4.0f) < 0.001f);
    assert(fabsf((maxV - minV) - 4.0f) < 0.001f);

    for (int z = 0; z <= CHUNK_SIZE; z += 4) {
        float leftY = MeshMaximumYAt(&half, (float)CHUNK_SIZE, (float)z);
        float rightY = MeshMaximumYAt(
            &quarter, (float)CHUNK_SIZE, (float)z);
        assert(isfinite(leftY));
        assert(isfinite(rightY));
        assert(fabsf(leftY - rightY) < 0.001f);
    }
    assert(MeshMaximumYAt(&half, (float)CHUNK_SIZE, 0.0f) > 0.0f);
    for (int i = 0; i < 2; i++) {
        const Mesh *mesh = i ? &quarter : &half;
        for (int v = 0; v < mesh->vertexCount; v++) {
            float y = mesh->vertices[3*v+1];
            assert(y == floorf(y) && y >= 3 && y <= 5);
            assert(fabsf(mesh->normals[3*v+1]) + fabsf(mesh->normals[3*v+2]) == 1);
        }
    }

    Mesh exact = { 0 };
    assert(!ChunksTestBuildLodHeightfieldMeshData(
        leftBlocks, 0, 0, CHUNK_LOD_EXACT, &leftBoundary, &exact));
    unsigned short empty[CHUNK_SIZE]
                        [SURFACE_SECTION_HEIGHT][CHUNK_SIZE] = { 0 };
    ChunkTestBoundarySnapshot emptyBoundary = { 0 };
    for (int px = 0; px < CHUNK_SIZE + 2; px++) {
        for (int py = 0; py < SURFACE_SECTION_HEIGHT + 2; py++) {
            for (int pz = 0; pz < CHUNK_SIZE + 2; pz++) {
                emptyBoundary.known[px][py][pz] = 1u;
            }
        }
    }
    Mesh emptyMesh = { 0 };
    assert(!ChunksTestBuildLodHeightfieldMeshData(
        empty, 0, 0, CHUNK_LOD_HALF, &emptyBoundary, &emptyMesh));
    assert(emptyMesh.vertices == NULL);
    // Unloaded neighbours must not produce walls on buried sections.
    ChunkTestBoundarySnapshot unloaded = { 0 };
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int z = 0; z < CHUNK_SIZE; z++) {
            for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
                empty[x][y][z] = BLOCK_STONE;
            unloaded.known[x+1][SURFACE_SECTION_HEIGHT+1][z+1] = 1;
            unloaded.blocks[x+1][SURFACE_SECTION_HEIGHT+1][z+1] = BLOCK_STONE;
        }
    }
    assert(!ChunksTestBuildLodHeightfieldMeshData(
        empty, 0, 0, CHUNK_LOD_QUARTER, &unloaded, &emptyMesh));
    memset(empty, 0, sizeof(empty));
    // The strip crosses the old x=4 split. Only the sand cap should split
    // the top and the sides. The end faces still span the full width.
    for (int x = 2; x < 10; x++) empty[x][0][3] = x == 8 ? BLOCK_SAND : BLOCK_STONE;
    Mesh strip = { 0 };
    assert(ChunksTestBuildLodHeightfieldMeshData(
        empty, 0, 0, CHUNK_LOD_QUARTER, &emptyBoundary, &strip));
    AssertMeshWellFormed(&strip, (3 + 2*3 + 2)*6);
    FreeTestMesh(&strip);
    memset(empty, 0, sizeof(empty));
    // A one-block pillar inside a coarse tile must keep its flat cap and
    // two distinct side materials. The next section can hide only the cap.
    for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
        empty[1][y][1] = y < 3 ? BLOCK_STONE : BLOCK_SAND;
    for (int ceiling = 0; ceiling < 2; ceiling++) {
        emptyBoundary.blocks[2][SURFACE_SECTION_HEIGHT+1][2] = ceiling ? BLOCK_STONE : BLOCK_AIR;
        Mesh pillar = { 0 };
        assert(ChunksTestBuildLodHeightfieldMeshData(
            empty, 0, 0, CHUNK_LOD_QUARTER, &emptyBoundary, &pillar));
        AssertMeshWellFormed(&pillar, (9-ceiling)*6);
        for (int v = 0; v < pillar.vertexCount; v++) {
            float x = pillar.vertices[3*v], z = pillar.vertices[3*v+2];
            assert((x == 1 || x == 2) && (z == 1 || z == 2));
            if (ceiling) assert(pillar.normals[3*v+1] == 0);
        }
        FreeTestMesh(&pillar);
    }
    FreeTestMesh(&half);
    FreeTestMesh(&quarter);
}

static void FillLodTestWater(
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    unsigned char volumes[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    ChunkTestBoundarySnapshot *boundary)
{
    memset(blocks, 0, sizeof(unsigned short[CHUNK_SIZE]
                            [SURFACE_SECTION_HEIGHT][CHUNK_SIZE]));
    memset(volumes, 0, sizeof(unsigned char[CHUNK_SIZE]
                             [SURFACE_SECTION_HEIGHT][CHUNK_SIZE]));
    memset(boundary, 0, sizeof(*boundary));
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            blocks[lx][6][lz] = BLOCK_WATER;
            volumes[lx][6][lz] = WATER_VOLUME_CAPACITY / 2;
        }
    }
    for (int px = 0; px < CHUNK_SIZE + 2; px++) {
        for (int py = 0; py < SURFACE_SECTION_HEIGHT + 2; py++) {
            for (int pz = 0; pz < CHUNK_SIZE + 2; pz++) {
                boundary->known[px][py][pz] = 1u;
            }
        }
    }
    for (int px = 0; px < CHUNK_SIZE + 2; px++) {
        for (int pz = 0; pz < CHUNK_SIZE + 2; pz++) {
            boundary->blocks[px][7][pz] = BLOCK_WATER;
            boundary->volumes[px][7][pz] = WATER_VOLUME_CAPACITY / 2;
        }
    }
}

static void AssertChunkLodWaterHeightfieldContracts(void)
{
    unsigned short blocks[CHUNK_SIZE]
                         [SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    unsigned char volumes[CHUNK_SIZE]
                         [SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    ChunkTestBoundarySnapshot boundary;
    FillLodTestWater(blocks, volumes, &boundary);

    Mesh half = { 0 };
    Mesh quarter = { 0 };
    assert(ChunksTestBuildLodWaterHeightfieldMeshData(
        blocks, volumes, 0, 0, CHUNK_LOD_HALF, &boundary, &half));
    assert(ChunksTestBuildLodWaterHeightfieldMeshData(
        blocks, volumes, 1, 0, CHUNK_LOD_QUARTER,
        &boundary, &quarter));
    AssertMeshWellFormed(&half, 384);
    AssertMeshWellFormed(&quarter, 96);
    float expectedHeight = 6.0f +
        (float)(WATER_VOLUME_CAPACITY / 2) /
        (float)WATER_VOLUME_CAPACITY;
    for (int z = 0; z <= CHUNK_SIZE; z += 4) {
        float leftY = MeshMaximumYAt(&half, (float)CHUNK_SIZE, (float)z);
        float rightY = MeshMaximumYAt(
            &quarter, (float)CHUNK_SIZE, (float)z);
        assert(isfinite(leftY));
        assert(isfinite(rightY));
        assert(fabsf(leftY - expectedHeight) < 0.001f);
        assert(fabsf(leftY - rightY) < 0.001f);
    }

    Mesh exact = { 0 };
    assert(!ChunksTestBuildLodWaterHeightfieldMeshData(
        blocks, volumes, 0, 0, CHUNK_LOD_EXACT, &boundary, &exact));
    memset(blocks, 0, sizeof(blocks));
    memset(volumes, 0, sizeof(volumes));
    memset(&boundary, 0, sizeof(boundary));
    Mesh empty = { 0 };
    assert(!ChunksTestBuildLodWaterHeightfieldMeshData(
        blocks, volumes, 0, 0, CHUNK_LOD_HALF, &boundary, &empty));
    assert(empty.vertices == NULL);
    FreeTestMesh(&half);
    FreeTestMesh(&quarter);
}

static void AssertFluidStateOverridesAirAndWaterEdits(void)
{
    memset(chunks, 0, sizeof(Chunk) * MAX_ACTIVE_CHUNKS);
    Chunk *chunk = &chunks[0];
    chunk->loaded = true;
    chunk->spherical = true;
    chunk->surfaceAddress = ChunkSurfaceAddressAt(0, 0);
    chunk->surfaceKey = ChunkSurfaceKeyAt(0, 0);
    assert(ChunkMarkTerrainSectionResolved(chunk, 0));
    ChunkSection *section = ChunkGetSection(chunk, 0, true);
    assert(section);
    uint32_t dimension = 1u;
    SurfaceMapCell cell = { 2, 2 };
    SurfaceAddress address = SurfaceAddressFromMapCoordinates(dimension, 2.0f, 2.0f, 2);
    BlockEdit edit = { .x = 2, .y = 2, .z = 2, .type = BLOCK_AIR };
    assert(WorldPersistenceInstallEdits(&edit, &dimension, &address, &cell, 1));
    assert(GetBlockBaseAt(2, 2, 2) == BLOCK_AIR);
    section->waterVolumes = calloc(CHUNK_SIZE * SURFACE_SECTION_HEIGHT * CHUNK_SIZE, 1u);
    assert(section->waterVolumes);
    section->waterVolumes[(2 * SURFACE_SECTION_HEIGHT + 2) * CHUNK_SIZE + 2] = 255u;
    section->blocks[2][2][2] = BLOCK_WATER;
    assert(GetBlockBaseAt(2, 2, 2) == BLOCK_WATER);
    edit.type = BLOCK_WATER;
    assert(WorldPersistenceInstallEdits(&edit, &dimension, &address, &cell, 1));
    section->waterVolumes[(2 * SURFACE_SECTION_HEIGHT + 2) * CHUNK_SIZE + 2] = 0u;
    section->blocks[2][2][2] = BLOCK_AIR;
    assert(GetBlockBaseAt(2, 2, 2) == BLOCK_AIR);
    edit.type = BLOCK_STONE;
    assert(WorldPersistenceInstallEdits(&edit, &dimension, &address, &cell, 1));
    assert(GetBlockBaseAt(2, 2, 2) == BLOCK_STONE);
    assert(WorldPersistenceInstallEdits(NULL, NULL, NULL, NULL, 0));
    ChunkClearBlockStorage(chunk);
    memset(chunks, 0, sizeof(Chunk) * MAX_ACTIVE_CHUNKS);
}

int main(void)
{
    WorldSurfaceTopologyPolicy policy = WORLD_SURFACE_TOPOLOGY_DEFAULT;
    assert(WorldInstallTopologyPolicy(policy));
    const WorldSurfaceSnapshot snapshot = {
        .context = {
            .active = true,
            .kind = WORLD_SURFACE_PLANET,
            .topology = policy.planets,
            .bodyId = 1u,
            .seed = DEFAULT_WORLD_SEED
        }
    };
    assert(WorldInstallSurfaceSnapshot(&snapshot));
    WorldToChunkLocal(0, 0, NULL, NULL, NULL, NULL);
    Mesh overflowTarget = { .vertexCount = INT_MAX, .triangleCount = 1 };
    Mesh overflowSource = { .vertexCount = 1, .triangleCount = 1 };
    assert(!MergeMeshData(&overflowTarget, &overflowSource));
    AssertSpecialBlockMeshContracts();
    AssertEcologyPlantMeshShapes();
    AssertFenceMeshContracts();
    TestPartialBlockDoesNotOccludeWholeFace();
    AssertStandardBlockCullingAndPartitions();
    AssertGreedyMeshingContracts();
    AssertSolidFacesRemainVisibleUnderwater();
    AssertWetBankStopsAtDryStone();
    AssertUnknownWaterNeighborsAreConservative();
    AssertSurfaceFloraMeshPartition();
    AssertPartialWaterVolumeHeight();
    AssertLightingVertexData();
    AssertStairsMeshCapacity();
    AssertDoorMeshCapacityWithOcclusion();
    AssertSpaceshipMeshCapacityAndBounds();
    AssertFloraStructureInstancePartition();
    AssertHomeTreeFloraMeshPartition();
    AssertSolidSnapshotDoesNotReadLiveChunks();
    AssertChunkLodHeightfieldContracts();
    AssertChunkLodWaterHeightfieldContracts();
    AssertFluidStateOverridesAirAndWaterEdits();
    puts("chunk atlas tests passed");
    return 0;
}
