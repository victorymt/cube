#include "world/terrain_cube.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static WorldSurfaceSnapshot Snapshot(bool home, uint32_t seed)
{
    return (WorldSurfaceSnapshot){
        .context = {.active = true, .kind = home ? WORLD_SURFACE_HOME : WORLD_SURFACE_PLANET,
            .topology = {SURFACE_TOPOLOGY_CUBE_GRID, 1}, .bodyId = home ? 0 : 99, .seed = seed},
        .planetProfile = {.seed = seed, .style = SOLAR_STYLE_DESERT,
            .hasSolidSurface = true, .physicalRadiusKm = 5000, .surfaceGravity = 7,
            .rotationRate = 180, .equilibriumTempK = 288, .radiativeTempK = 255,
            .surfacePressureAtm = 1, .atmosphereDensity = 1, .receivedIrradiance = 1,
            .terrainRoughness = .8f, .yearLength = 365, .ageGyr = 4}
    };
}

static uint32_t Fingerprint(const TerrainCubeContext *context)
{
    uint32_t hash = 2166136261u;
    const int positions[] = {0, 2048, 4095};
    uint32_t body = TerrainCubeContextSnapshot(context)->context.bodyId;
    for (int face = 0; face < 6; face++) for (int u = 0; u < 3; u++) for (int v = 0; v < 3; v++) {
        TerrainCubeColumn column;
        assert(TerrainCubeSampleColumn(context,
            (SurfaceAddress){body, (SurfaceFace)face, positions[u], positions[v], 0}, &column));
        assert(column.terrain.elevation > TERRAIN_CUBE_MIN_RADIAL);
        assert(column.terrain.elevation < 256);
        for (int y = TERRAIN_CUBE_MIN_RADIAL; y < 256; y += 17) {
            BlockType block;
            assert(TerrainCubeBlock(context, &column, y, &block));
            if (y == TERRAIN_CUBE_MIN_RADIAL) assert(block == BLOCK_BEDROCK);
            hash = (hash ^ (unsigned)block)*16777619u;
        }
    }
    return hash;
}

typedef struct Worker { TerrainCubeContext *context; uint32_t fingerprint; } Worker;
static void *Generate(void *data)
{
    Worker *worker = data;
    worker->fingerprint = Fingerprint(worker->context);
    TerrainCubeContextRelease(worker->context);
    return NULL;
}

static void TestImmutableContext(void)
{
    WorldSurfaceSnapshot snapshot = Snapshot(true, 1234);
    TerrainCubeContext *home = TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 123);
    assert(home);
    uint32_t expected = Fingerprint(home);
    Worker workers[4]; pthread_t threads[4];
    for (int i = 0; i < 4; i++) {
        workers[i] = (Worker){TerrainCubeContextRetain(home), 0};
        assert(workers[i].context);
        assert(pthread_create(&threads[i], NULL, Generate, &workers[i]) == 0);
    }
    // Mutating the caller's snapshot and releasing the owning world must not
    // change or destroy worker inputs, including the immutable drainage atlas.
    snapshot.context.bodyId = 77;
    snapshot.context.seed = 987;
    TerrainCubeContextRelease(home);
    for (int i = 0; i < 4; i++) {
        assert(pthread_join(threads[i], NULL) == 0);
        assert(workers[i].fingerprint == expected);
    }
    WorldSurfaceSnapshot dry = Snapshot(false, 1234);
    TerrainCubeContext *planet = TerrainCubeContextCreate(&dry, TERRAIN_VARIED, 124);
    assert(planet);
    uint32_t dryHash = Fingerprint(planet);
    assert(dryHash != expected);
    fprintf(stderr, "home=%u desert=%u\n", expected, dryHash);
    assert(expected == 2186754455u);
    assert(dryHash == 1510604102u);
    TerrainCubeContextRelease(planet);
}

static void TestHomeHeadlands(void)
{
    const uint32_t seeds[] = {1448040515u, 1234u};
    for (int i = 0; i < 2; ++i) {
        bool headland = false, beach = false, summit = false;
        for (int u = 16; u < SURFACE_FACE_BLOCKS; u += 32)
            for (int v = 16; v < SURFACE_FACE_BLOCKS; v += 32) {
                SurfaceAddress cell = {0, SURFACE_FACE_POS_X, u, v, 0};
                SurfaceTerrainSample sample = {0};
                float h = TerrainHomeBaselineAtDirection(seeds[i],
                    SurfaceAddressDirection(cell), &sample);
                if (h > 165 && sample.ridge > .8f) summit = true;
                if (sample.continentalness < .51f || sample.continentalness > .54f) continue;
                if (sample.ridge > .8f && h >= HOME_SEA_LEVEL + 24) headland = true;
                if (sample.ridge < .2f && h <= HOME_SEA_LEVEL + 6) beach = true;
            }
        assert(headland && beach && summit);
    }
}

static void TestSeaStackAndChannel(void)
{
    WorldSurfaceSnapshot snapshot = Snapshot(true, 1448040515u);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 1);
    TerrainCubeColumn stack, channel;
    assert(ctx && TerrainCubeSampleColumn(ctx,
        (SurfaceAddress){0, SURFACE_FACE_POS_X, 1863, 1857, 0}, &stack));
    assert(stack.terrain.continentalness < .5f);
    assert(stack.terrain.bathymetry.waterDepth == 0);
    assert(stack.terrain.elevation > HOME_SEA_LEVEL + 20);
    int top = (int)lroundf(stack.terrain.elevation);
    BlockType block;
    for (int y = HOME_SEA_LEVEL - 16; y <= top; ++y) {
        assert(TerrainCubeBlock(ctx, &stack, y, &block));
        assert(block == BLOCK_BASALT || block == BLOCK_STONE ||
               block == BLOCK_SHALE || block == BLOCK_LIMESTONE);
    }
    assert(TerrainCubeBlock(ctx, &stack, top + 1, &block) && block == BLOCK_AIR);
    assert(TerrainCubeSampleColumn(ctx,
        (SurfaceAddress){0, SURFACE_FACE_POS_X, 1871, 1827, 0}, &channel));
    assert(TerrainCubeBlock(ctx, &channel, HOME_SEA_LEVEL, &block) && block == BLOCK_WATER);
    TerrainCubeContextRelease(ctx);
}

static void TestMountainSurfaceUsesAltitude(void)
{
    WorldSurfaceSnapshot snapshot = Snapshot(true, 1448040515u);
    TerrainCubeContext *context = TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 101);
    assert(context);
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(context,
        (SurfaceAddress){0, SURFACE_FACE_POS_Y, 2048, 2048, 0}, &column));
    column.terrain.elevation = 83;
    column.terrain.biome = BIOME_MOUNTAIN;
    column.terrain.seaLevel = -1;
    column.terrain.bathymetry.waterDepth = 0;
    column.terrain.landform.sedimentDepth = 0;
    column.terrain.historicalDepth = 0;

    BlockType block = BLOCK_AIR;
    assert(TerrainCubeBlock(context, &column, 83, &block));
    assert(block == BLOCK_GRASS);
    assert(TerrainCubeBlock(context, &column, 82, &block));
    assert(block == BLOCK_DIRT);

    assert(column.terrain.biome == BIOME_MOUNTAIN);
    column.terrain.elevation = 125;
    assert(TerrainCubeBlock(context, &column, 125, &block));
    assert(block == BLOCK_STONE);
    assert(TerrainCubeBlock(context, &column, 124, &block));
    assert(block == BLOCK_STONE);

    column.terrain.elevation = 164;
    assert(TerrainCubeBlock(context, &column, 164, &block));
    assert(block == BLOCK_STONE);
    column.terrain.elevation = 165;
    assert(TerrainCubeBlock(context, &column, 165, &block));
    assert(block == BLOCK_SNOW);
    TerrainCubeContextRelease(context);
}

static void TestSectionsAndInvalid(void)
{
    WorldSurfaceSnapshot snapshot = Snapshot(true, 77);
    TerrainCubeContext *context = TerrainCubeContextCreate(&snapshot, TERRAIN_FLAT, 100);
    assert(context && TerrainCubeContextGeneration(context) == 100);
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    for (int face = 0; face < 6; face++) {
        assert(TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){0, (SurfaceFace)face, 0, 255}, 0, blocks));
        for (int u = 0; u < 16; u++) for (int y = 0; y < 16; y++) for (int v = 0; v < 16; v++)
            assert(blocks[u][y][v] == (y < 8 ? BLOCK_DIRT : y == 8 ? BLOCK_GRASS : BLOCK_AIR));
    }
    assert(!TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){1, SURFACE_FACE_POS_X, 0, 0}, 0, blocks));
    assert(!TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){0, SURFACE_FACE_POS_X, 0, 0}, INT_MAX, blocks));
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(context, (SurfaceAddress){0, SURFACE_FACE_POS_Y, 2048, 2048, 0}, &column));
    BlockType block = BLOCK_GLASS;
    assert(!TerrainCubeBlock(context, &column, INT_MIN, &block));
    assert(block == BLOCK_GLASS);
    column.generation++;
    assert(!TerrainCubeBlock(context, &column, 0, &block));
    TerrainCubeContextRelease(context);
    snapshot.context.topology.kind = SURFACE_TOPOLOGY_LEGACY_MAP;
    assert(!TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 100));
    snapshot.context.topology.kind = SURFACE_TOPOLOGY_CUBE_GRID;
    snapshot.context.topology.version++;
    assert(!TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 100));
}

/* Cube and legacy home terrain must agree at the same direction. If they do
 * not, a landing spot chosen with one height function is ocean in the other,
 * which is exactly how a spawn can end up under the sea. */
static void TestCubeAndLegacyHeightsAgree(void)
{
    WorldSurfaceTopologyPolicy cubePolicy = {
        { SURFACE_TOPOLOGY_CUBE_GRID, SURFACE_CUBE_TOPOLOGY_VERSION },
        { SURFACE_TOPOLOGY_CUBE_GRID, SURFACE_CUBE_TOPOLOGY_VERSION }
    };
    assert(WorldInstallTopologyPolicy(cubePolicy));
    WorldSurfaceSnapshot world = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = cubePolicy.home, .seed = 1448040515u}};
    assert(WorldInstallSurfaceSnapshot(&world));
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 1u);
    assert(ctx);

    int agreements = 0, disagreements = 0;
    for (int i = 0; i < 64; i++) {
        float mapX = (float)(i * 137 - 4000);
        float mapZ = (float)(i * 61 - 2000);
        Vector3 direction = SurfaceDirectionFromMapCoordinates(mapX, mapZ);
        SurfaceAddress address = SurfaceAddressFromDirection(0, direction, 0);
        TerrainCubeColumn column;
        if (!TerrainCubeSampleColumn(ctx, address, &column)) continue;
        double cubeElevation = (double)column.terrain.elevation;
        double legacyElevation = (double)TerrainHomeBaselineElevation(
            1448040515u, (int)mapX, (int)mapZ, NULL);
        if (fabs(cubeElevation - legacyElevation) <= 1.0) agreements++;
        else {
            disagreements++;
            if (disagreements <= 3)
                fprintf(stderr, "map(%.0f,%.0f) cube=%.1f legacy=%.1f\n",
                        mapX, mapZ, cubeElevation, legacyElevation);
        }
    }
    fprintf(stderr, "agreements=%d disagreements=%d\n", agreements, disagreements);
    assert(agreements > disagreements);

    TerrainCubeContextRelease(ctx);
    assert(WorldInstallSurfaceSnapshot(NULL));
    WorldResetTopologyPolicy();
}

int main(void)
{
    TestHomeHeadlands();
    TestSeaStackAndChannel();
    TestMountainSurfaceUsesAltitude();
    TestSectionsAndInvalid(); TestImmutableContext();
    TestCubeAndLegacyHeightsAgree();
    puts("cube terrain tests passed");
    return 0;
}
