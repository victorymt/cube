/* Verify immutable terrain sampling, generation and material choices on
 * the cube. Snowpeak Lake needs a real climb from shore to ridge without
 * flooding the shore. These tests cover the bare ground, leaving gameplay,
 * decorations and visual checks to the surface replays. */
#include "world/terrain_cube.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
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
    assert(expected == 1215084646u);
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

// Three adjacent columns straddle a new ridge on the -X, -Y and -Z faces.
// Its summit and flanks must keep the same frame across the cube corner.
static void TestRidgeAcrossCorner(void)
{
    SurfaceAddress cells[] = {
        {0, SURFACE_FACE_NEG_X, 0, 4095, 0},
        {0, SURFACE_FACE_NEG_Y, 0, 4095, 0},
        {0, SURFACE_FACE_NEG_Z, 4095, 4095, 0}
    };
    for (int i = 0; i < 3; ++i) {
        Vector3 direction = SurfaceAddressDirection(cells[i]);
        float height = TerrainHomeBaselineAtDirection(1234, direction, NULL);
        assert(height > 150 && height < 160);
        if (i) {
            float first = TerrainHomeBaselineAtDirection(1234, SurfaceAddressDirection(cells[0]), NULL);
            assert(fabsf(first - height) < 2);
        }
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

static TerrainCubeColumn AlpineColumn(const TerrainCubeContext *ctx, int u, int v)
{
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(ctx, (SurfaceAddress){0, SURFACE_FACE_POS_Y, u, v, 0}, &column));
    return column;
}

// Search for a route in either direction with at most a one-block jump.
// Ignore decorations here, but use the actual top block to reject caves.
static void CheckSummitRoute(const TerrainCubeContext *ctx)
{
    enum { U = 3790, V = 3750, W = 80, H = 140, N = W*H };
    int ground[N] = {0}, queue[N];
    bool reached[N] = {false};
    for (int i = 0; i < N; i++) {
        TerrainCubeColumn c = AlpineColumn(ctx, U + i%W, V + i/W);
        if (c.terrain.landform.hasWater) continue;
        int h = (int)lroundf(c.terrain.elevation);
        BlockType block;
        assert(TerrainCubeBlock(ctx, &c, h, &block));
        if (block != BLOCK_AIR && block != BLOCK_WATER) ground[i] = h;
    }
    int start = (3875 - V)*W + 3847 - U;
    int summit = (3764 - V)*W + 3811 - U;
    assert(ground[start] == 156 && ground[summit] == 237);
    int count = 0;
    queue[count++] = start;
    reached[start] = true;
    for (int i = 0; i < count; i++) {
        int at = queue[i];
        int neighbors[] = {at-W, at+W, at%W ? at-1 : -1, at%W < W-1 ? at+1 : -1};
        for (int j = 0; j < 4; j++) {
            int next = neighbors[j];
            if (next < 0 || next >= N || reached[next] || !ground[next] ||
                abs(ground[next] - ground[at]) > 1) continue;
            reached[next] = true;
            queue[count++] = next;
        }
    }
    assert(reached[summit]);
}

// Follow the water to the first dry column. The inlet and the high lake
// used to end in exposed vertical walls seven and fifteen blocks deep.
static void CheckAlpineBank(const TerrainCubeContext *ctx, int v, LandformKind kind)
{
    TerrainCubeColumn water = AlpineColumn(ctx, 3919, v);
    assert(water.terrain.landform.kind == kind && water.terrain.landform.hasWater);
    int level = (int)floorf(water.terrain.landform.waterLevel);
    assert(level == 158);
    for (int u = 3918; u >= 3896; --u) {
        TerrainCubeColumn bank = AlpineColumn(ctx, u, v);
        BlockType block;
        assert(TerrainCubeBlock(ctx, &bank, level, &block));
        if (!bank.terrain.landform.hasWater) {
            assert(lroundf(bank.terrain.elevation) >= level);
            assert(block != BLOCK_AIR && block != BLOCK_WATER);
            return;
        }
        assert(block == BLOCK_WATER);
    }
    assert(false && "missing dry bank");
}

static void TestAlpineLake(void)
{
    WorldSurfaceSnapshot world = Snapshot(true, DEFAULT_WORLD_SEED);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 1);
    assert(ctx);
    TerrainCubeColumn lake = AlpineColumn(ctx, 3945, 3945);
    assert(lake.terrain.landform.kind == LANDFORM_LAKE && lake.terrain.landform.hasWater);
    assert(floorf(lake.terrain.landform.waterLevel) == 156);
    BlockType top;
    assert(TerrainCubeBlock(ctx, &lake, 156, &top) && top == BLOCK_WATER);
    assert(TerrainCubeBlock(ctx, &lake, 157, &top) && top == BLOCK_AIR);

    // The lower pass separates the two silhouettes and drains the lake.
    TerrainCubeColumn pass = AlpineColumn(ctx, 3760, 3824);
    TerrainCubeColumn secondary = AlpineColumn(ctx, 3704, 3831);
    TerrainCubeColumn main = AlpineColumn(ctx, 3811, 3764);
    assert(pass.terrain.landform.hasWater && pass.terrain.elevation < lake.terrain.landform.waterLevel);
    assert(secondary.terrain.elevation > lake.terrain.landform.waterLevel + 40);
    assert(main.terrain.elevation > secondary.terrain.elevation + 20 && main.terrain.elevation <= 240);
    CheckAlpineBank(ctx, 3847, LANDFORM_RIVER);
    CheckAlpineBank(ctx, 3768, LANDFORM_LAKE);
    CheckSummitRoute(ctx);
    TerrainCubeContextRelease(ctx);
}

static void TestMountainSurface(void)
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

    // The same elevation can hold a sheltered snowfield or an exposed cliff.
    // These are generated columns, including any channel or cave cut into them.
    const struct { int u, v, height; BlockType cap; } sites[] = {
        {3847, 3875, 156, BLOCK_GRASS},
        {3888, 3812, 163, BLOCK_GNEISS},
        {3857, 3734, 201, BLOCK_SNOW},
        {3784, 3764, 201, BLOCK_SLATE},
        {3704, 3831, 206, BLOCK_SNOW},
        {3811, 3764, 237, BLOCK_SNOW}
    };
    for (unsigned i = 0; i < sizeof(sites)/sizeof(sites[0]); ++i) {
        column = AlpineColumn(context, sites[i].u, sites[i].v);
        assert(column.terrain.biome == BIOME_MOUNTAIN);
        assert(lroundf(column.terrain.elevation) == sites[i].height);
        assert(TerrainCubeBlock(context, &column, sites[i].height, &block));
        assert(block == sites[i].cap);
        assert(TerrainCubeBlock(context, &column, sites[i].height - 1, &block));
        assert(block == BLOCK_STONE);
    }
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
    TestRidgeAcrossCorner();
    TestAlpineLake();
    TestMountainSurface();
    TestSectionsAndInvalid(); TestImmutableContext();
    TestCubeAndLegacyHeightsAgree();
    puts("cube terrain tests passed");
    return 0;
}
