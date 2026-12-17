/* Verify immutable terrain sampling, generation and material choices on
 * the cube. Snowpeak Lake needs a real climb from shore to ridge without
 * flooding the shore. These tests cover the bare ground, leaving gameplay,
 * decorations and visual checks to the surface replays. */
#include "world/terrain_cube_internal.h"
#include "world/terrain_glacier_internal.h"
#include "world/terrain_province_internal.h"
#include "world/surface_pose.h"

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
            .topology = SURFACE_TOPOLOGY_CUBE_V2, .bodyId = home ? 0 : 99, .seed = seed},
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
    const int positions[] = {0, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS-1};
    uint32_t body = TerrainCubeContextSnapshot(context)->context.bodyId;
    for (int face = 0; face < 6; face++) for (int u = 0; u < 3; u++) for (int v = 0; v < 3; v++) {
        TerrainCubeColumn column;
        assert(TerrainCubeSampleColumn(context,
            (SurfaceAddress){body, (SurfaceFace)face, positions[u], positions[v], 0}, &column));
        assert(column.terrain.elevation > TERRAIN_CUBE_MIN_RADIAL);
        int ceiling = body == 0 ? TERRAIN_CUBE_GROUND_CEILING + 1 : 256;
        assert(column.terrain.elevation < ceiling);
        for (int y = TERRAIN_CUBE_MIN_RADIAL; y < ceiling; y += 17) {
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
    assert(expected == 1938634806u);
    assert(dryHash == 2962687134u);
    TerrainCubeContextRelease(planet);
}

static uint64_t SampleIdentity(WorldSurfaceSnapshot snapshot, TerrainMode mode, uint64_t generation)
{
    TerrainCubeContext *context = TerrainCubeContextCreate(&snapshot, mode, generation);
    assert(context);
    uint64_t identity = TerrainCubeContextSampleIdentity(context);
    TerrainCubeContextRelease(context);
    return identity;
}

static void TestSampleIdentity(void)
{
    WorldSurfaceSnapshot planet = Snapshot(false, 1234);
    uint64_t id = SampleIdentity(planet, TERRAIN_VARIED, 1);
    assert(SampleIdentity(planet, TERRAIN_VARIED, 2) == id);
    assert(SampleIdentity(planet, TERRAIN_FLAT, 1) != id);
    planet.planetProfile.terrainRoughness += .125f;
    assert(SampleIdentity(planet, TERRAIN_VARIED, 1) != id);
}

static void TestHomeHeadlands(void)
{
    const uint32_t seeds[] = {1448040515u, 1234u};
    for (int i = 0; i < 2; ++i) {
        bool headland = false, beach = false, summit = false;
        const int stride = SURFACE_FACE_BLOCKS / 128;
        for (int u = stride/2; u < SURFACE_FACE_BLOCKS; u += stride)
            for (int v = stride/2; v < SURFACE_FACE_BLOCKS; v += stride) {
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
        {0, SURFACE_FACE_NEG_X, 0, SURFACE_FACE_BLOCKS-1, 0},
        {0, SURFACE_FACE_NEG_Y, 0, SURFACE_FACE_BLOCKS-1, 0},
        {0, SURFACE_FACE_NEG_Z, SURFACE_FACE_BLOCKS-1, SURFACE_FACE_BLOCKS-1, 0}
    };
    for (int i = 0; i < 3; ++i) {
        Vector3 direction = SurfaceAddressDirection(cells[i]);
        float height = TerrainHomeBaselineAtDirection(5, direction, NULL);
        assert(height > 2735 && height < 2740);
        if (i) {
            float first = TerrainHomeBaselineAtDirection(5, SurfaceAddressDirection(cells[0]), NULL);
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
        (SurfaceAddress){0, SURFACE_FACE_POS_X, 1697, 220243, 0}, &stack));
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
        (SurfaceAddress){0, SURFACE_FACE_POS_X, 1676, 220243, 0}, &channel));
    assert(TerrainCubeBlock(ctx, &channel, HOME_SEA_LEVEL, &block) && block == BLOCK_WATER);
    TerrainCubeContextRelease(ctx);
}

// Trace open water into the cliff, through a chunk boundary and up to a
// dry bench. The deep roof and the floor must be mineable strata even
// where the upper ground is too far away to load in the same section.
static void TestTidalInlet(const TerrainCubeContext *ctx)
{
    const int sea = HOME_SEA_LEVEL, v = 251980;
    for (int u=18214; u<=18281; ++u) {
        SurfaceAddress a = {0,SURFACE_FACE_POS_X,u,v,0};
        TerrainCubeColumn c;
        BlockType b;
        assert(TerrainCubeSampleColumn(ctx,a,&c));
        for (int y=sea+2; y<=sea+6; ++y)
            assert(TerrainCubeBlock(ctx,&c,y,&b) && b == BLOCK_AIR);
        if (u<=18275) {
            assert(TerrainCubeBlock(ctx,&c,sea,&b) && b == BLOCK_WATER);
            assert(TerrainCubeBlock(ctx,&c,sea+1,&b) && b == BLOCK_AIR);
        }
        if (u<=18240) {
            assert(c.terrain.elevation < sea && c.terrain.bathymetry.waterDepth > 0);
            assert(c.terrain.strata.layers.count == 0);
        }
        if (u<18243) continue;
        const TerrainLayers *t = &c.terrain.strata.layers;
        int bed = (int)lroundf(c.terrain.elevation)+1;
        assert(t->cavities == 1 && t->count == 1 && TerrainLayersFit(t,bed,bed));
        TerrainLayer span = t->spans[0];
        assert(TerrainCubeBlock(ctx,&c,span.low-1,&b) && b != BLOCK_AIR && b != BLOCK_WATER);
        assert(TerrainCubeBlock(ctx,&c,span.high,&b) && b != BLOCK_AIR && b != BLOCK_WATER);
        if (u<=18262) {
            assert(span.low <= sea-5 && span.waterEnd == sea+1 && span.high >= sea+18);
            assert(TerrainCubeBlock(ctx,&c,sea-5,&b) && b == BLOCK_WATER);
        }
        if (u>=18279) {
            assert(span.low == span.waterEnd && span.low == sea+2);
            assert(TerrainCubeBlock(ctx,&c,sea+1,&b) && b == BLOCK_DOLOMITE);
        }
    }
    SurfaceAddress a = {0,SURFACE_FACE_POS_X,18320,251914,0};
    TerrainCubeColumn wall, coarse;
    assert(TerrainCubeSampleColumn(ctx,a,&wall) && wall.terrain.elevation > sea+400);
    bool chalk=false, shale=false, limestone=false, sandstone=false;
    for (int y=sea+20; y<sea+165; ++y) {
        BlockType b;
        assert(TerrainCubeBlock(ctx,&wall,y,&b));
        assert(b != BLOCK_AIR && b != BLOCK_WATER);
        chalk |= b == BLOCK_CHALK;
        shale |= b == BLOCK_SHALE;
        limestone |= b == BLOCK_LIMESTONE;
        sandstone |= b == BLOCK_SANDSTONE;
    }
    assert(chalk && shale && limestone && sandstone);
    assert(TerrainCubeSampleColumnAtStep(ctx,a,128,&coarse));
    assert(coarse.terrain.strata.layers.count == 0);
    assert(wall.terrain.elevation == coarse.terrain.elevation);
}

static TerrainCubeColumn AlpineColumn(const TerrainCubeContext *ctx, int u, int v)
{
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(ctx, (SurfaceAddress){0, SURFACE_FACE_POS_X, u, v, 0}, &column));
    return column;
}

// Search for a route in either direction with at most a one-block jump.
// Ignore decorations here, but use the actual top block to reject caves.
static void CheckSummitRoute(const TerrainCubeContext *ctx)
{
    enum { U = 63575, V = 233199, W = 240, H = 280, N = W*H };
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
    int start = (233254 - V)*W + 63814 - U;
    int summit = (233221 - V)*W + 63576 - U;
    assert(ground[start] == 2244 && ground[summit] == 2391);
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
static void CheckAlpineBank(const TerrainCubeContext *ctx, int u0, int v, LandformKind kind, int expected)
{
    TerrainCubeColumn water = AlpineColumn(ctx, u0, v);
    assert(water.terrain.landform.kind == kind && water.terrain.landform.hasWater);
    int level = (int)floorf(water.terrain.landform.waterLevel);
    assert(level == expected);
    for (int u = u0 - 1; u >= u0 - 24; --u) {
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
    TerrainCubeColumn lake = AlpineColumn(ctx, 64805, 234379);
    assert(lake.terrain.landform.kind == LANDFORM_LAKE && lake.terrain.landform.hasWater);
    assert(floorf(lake.terrain.landform.waterLevel) == 2244);
    BlockType top;
    assert(TerrainCubeBlock(ctx, &lake, 2244, &top) && top == BLOCK_WATER);
    assert(TerrainCubeBlock(ctx, &lake, 2245, &top) && top == BLOCK_AIR);

    TerrainCubeColumn pass = AlpineColumn(ctx, 52178, 241779);
    TerrainCubeColumn secondary = AlpineColumn(ctx, 67500, 233500);
    TerrainCubeColumn main = AlpineColumn(ctx, 67885, 233879);
    assert(pass.terrain.landform.hasWater && pass.terrain.elevation < lake.terrain.landform.waterLevel);
    assert(secondary.terrain.elevation > lake.terrain.landform.waterLevel + 1800);
    assert(main.terrain.elevation > secondary.terrain.elevation + 300 && main.terrain.elevation < 5000);
    // The down-valley sill impounds the old 385 m reach as a lake.
    assert(pass.terrain.landform.kind == LANDFORM_LAKE);
    assert(floorf(pass.terrain.landform.waterLevel) == 453);
    CheckAlpineBank(ctx, 54264, 234750, LANDFORM_RIVER, 925);
    CheckAlpineBank(ctx, 63665, 233399, LANDFORM_LAKE, 2244);
    // Two adjacent basins at 1738 and 2244 used to switch levels in
    // a single metre. Walk the divide, including the former hanging bank.
    const int divides[][2] = {{63166,235074}, {63586,235672}};
    for (int i = 0; i < 2; ++i) {
        TerrainCubeColumn a = AlpineColumn(ctx, divides[i][0]-501, divides[i][1]);
        for (int dx = -500; dx <= 500; ++dx) {
            TerrainCubeColumn b = AlpineColumn(ctx, divides[i][0]+dx, divides[i][1]);
            assert(fabsf(b.terrain.elevation - a.terrain.elevation) < 8);
            if (a.terrain.landform.hasWater != b.terrain.landform.hasWater) {
                LandformSample wet = a.terrain.landform.hasWater ? a.terrain.landform : b.terrain.landform;
                float dry = a.terrain.landform.hasWater ? b.terrain.elevation : a.terrain.elevation;
                assert(lroundf(dry) >= floorf(wet.waterLevel));
            }
            a = b;
        }
    }
    // Nearest-reach switching at the confluence carved a 17 m step.
    float before = AlpineColumn(ctx, 54160, 238621).terrain.elevation;
    for (int u = 54161; u <= 54230; ++u) {
        float after = AlpineColumn(ctx, u, 238621).terrain.elevation;
        assert(fabsf(after - before) < 4);
        before = after;
    }
    CheckSummitRoute(ctx);
    // Follow the centreline of a steep alpine reach through at least
    // two lips. Each falling sheet must overlap the next water column.
    int drops = 0, total = 0, previous = 0, lastDrop = 0, deepest = 0;
    for (int v = 234501; v <= 235155; ++v) {
        TerrainCubeColumn c = AlpineColumn(ctx, 54272, v);
        LandformSample l = c.terrain.landform;
        int level = (int)floorf(l.waterLevel);
        int ground = (int)lroundf(l.elevation);
        assert(l.kind == LANDFORM_RIVER && l.hasWater && ground < level);
        assert(TerrainCubeBlock(ctx,&c,level,&top) && top == BLOCK_WATER);
        if (previous) {
            assert(level <= previous);
            int drop = previous - level;
            if (drop > 8) {
                if (v > lastDrop + 12) drops++;
                lastDrop = v;
                TerrainCubeColumn lip = AlpineColumn(ctx, 54272, v-1);
                assert(TerrainCubeBlock(ctx,&lip,level,&top) && top == BLOCK_WATER);
                total += drop;
            }
        }
        if (level-ground > deepest) deepest = level-ground;
        previous = level;
    }
    assert(drops >= 2 && total > 155 && deepest > 70);
    for (int v = 234650; v <= 234700; ++v) {
        for (int u = 54246; u <= 54298; ++u) {
            LandformSample a = AlpineColumn(ctx,u,v).terrain.landform;
            if (!a.hasWater) continue;
            for (int side = 0; side < 4; ++side) {
                int x = u + (side == 0) - (side == 1);
                int z = v + (side == 2) - (side == 3);
                LandformSample b = AlpineColumn(ctx,x,z).terrain.landform;
                if (b.hasWater && b.waterLevel < a.waterLevel - 8)
                    assert(lroundf(a.elevation) < floorf(b.waterLevel));
            }
        }
    }
    TerrainCubeContextRelease(ctx);
}

static TerrainCubeColumn RegionalColumn(const TerrainCubeContext *ctx, SurfaceFace face,
                                         int u, int v, TerrainProvinceKind kind)
{
    TerrainCubeColumn c;
    assert(TerrainCubeSampleColumn(ctx,(SurfaceAddress){0,face,u,v,0},&c));
    assert(c.terrain.strata.kind == kind);
    return c;
}

static double ArcMetres(SurfaceAddress a, SurfaceAddress b)
{
    SurfaceVector p, q;
    assert(SurfaceCellCenter(a,&p) && SurfaceCellCenter(b,&q));
    double chord = SurfaceVectorLength(SurfaceVectorSubtract(p,q));
    return 2*SURFACE_RADIUS_BLOCKS*asin(chord/(2*SURFACE_RADIUS_BLOCKS+1));
}

// Follow the geographic heading in planet-rift-flight.dsl. Check the waterway
// every metre and both walls every 25 m through the braking zone.
static void TestRiftFlight(const TerrainCubeContext *ctx, SurfaceAddress start)
{
    float longitude, latitude;
    SurfaceAddressLatLon(start,&longitude,&latitude);
    SurfacePose origin;
    assert(SurfacePoseFromGeographic(start.bodyId,longitude,latitude,2145,-1.749,0,&origin));
    for (int metres=0; metres<=2750; ++metres) {
        SurfacePose pilot;
        SurfaceAddress centre;
        assert(SurfacePoseDisplace(&origin,0,metres,0,&pilot));
        assert(SurfaceCellFromPoint(start.bodyId,pilot.position,&centre));
        TerrainCubeColumn lake = RegionalColumn(ctx,centre.face,centre.u,centre.v,PROVINCE_RIFT);
        assert(lake.terrain.landform.hasWater && floorf(lake.terrain.landform.waterLevel)==2037);
        BlockType block;
        TerrainCubeColumn distant;
        assert(TerrainCubeSampleColumnAtStep(ctx,lake.address,32,&distant));
        assert(TerrainCubeBlock(ctx,&lake,2037,&block) && block == BLOCK_WATER);
        assert(TerrainCubeBlock(ctx,&distant,2037,&block) && block == BLOCK_WATER);
        assert(TerrainCubeBlock(ctx,&lake,2038,&block) && block == BLOCK_AIR);
        assert(TerrainCubeBlock(ctx,&distant,2038,&block) && block == BLOCK_AIR);
        assert(TerrainCubeBlock(ctx,&lake,2145,&block) && block == BLOCK_AIR);
        if (metres%25) continue;
        for (int side=-1; side<=1; side+=2) {
            SurfacePose shoulder;
            SurfaceAddress edge;
            assert(SurfacePoseDisplace(&pilot,side*1750,0,0,&shoulder));
            assert(SurfaceCellFromPoint(start.bodyId,shoulder.position,&edge));
            TerrainCubeColumn wall = RegionalColumn(ctx,edge.face,edge.u,edge.v,PROVINCE_RIFT);
            double distance = ArcMetres(lake.address,wall.address);
            assert(distance > 1700 && distance < 1770);
            assert(wall.terrain.elevation > 3350);
            assert(TerrainCubeSampleColumnAtStep(ctx,wall.address,32,&distant));
            // Caves may cut the deep interior. Check the exposed rock face.
            int top = (int)lroundf(wall.terrain.elevation);
            assert(lroundf(distant.terrain.elevation) == top);
            BlockType rock;
            assert(TerrainCubeBlock(ctx,&wall,top,&rock));
            assert(rock == BLOCK_LIMESTONE || rock == BLOCK_SHALE || rock == BLOCK_GRANITE);
            assert(TerrainCubeBlock(ctx,&distant,top,&block) && block == rock);
            assert(TerrainCubeBlock(ctx,&distant,top+1,&block) && block == BLOCK_AIR);
        }
    }
}

// Keep the same valley and vary only climate or bed altitude. At warm
// latitudes the ice retreats uphill but the carved outlet remains open.
static void CheckGlacier(const TerrainCubeContext *ctx)
{
    float warm, north, south, high;
    float low = TerrainGlacierRelief(6100,220,.1f,0,0,120,1,0,&warm);
    float iced = TerrainGlacierRelief(6100,220,.1f,0,0,120,1,.95f,&north);
    TerrainGlacierRelief(6100,220,.1f,0,0,120,1,-.95f,&south);
    TerrainGlacierRelief(6100,220,.1f,0,0,3800,1,0,&high);
    assert(warm == 0 && north > 250 && north == south && high > 250);
    assert(fabsf(iced-north-low) < .01f);
    float outlet = TerrainGlacierRelief(10000,490,.5f,0,0,1800,1,0,&warm);
    assert(warm == 0 && outlet < -400 && 1800+outlet > HOME_SEA_LEVEL);

    // At the front, intact ice towers alternate with re-entrant cracks.
    int towers = 0;
    bool solid = false;
    for (int z=250; z<=950; z+=4) {
        float ice;
        TerrainGlacierRelief(7060,z,.8f,0,0,1600,1,.7f,&ice);
        if (ice > 330 && !solid) ++towers;
        solid = ice > 330;
    }
    assert(towers >= 3);

    // A broad deglaciated floor between two steep shoulders at the snout.
    TerrainCubeColumn left = RegionalColumn(ctx,4,104050,69800,PROVINCE_GLACIER);
    TerrainCubeColumn right = RegionalColumn(ctx,4,104050,73000,PROVINCE_GLACIER);
    float lo = INFINITY, hi = -INFINITY;
    for (int v=70500; v<=71600; v+=10) {
        TerrainCubeColumn c = RegionalColumn(ctx,4,104050,v,PROVINCE_GLACIER);
        assert(c.terrain.strata.iceDepth == 0);
        lo = fminf(lo,c.terrain.elevation);
        hi = fmaxf(hi,c.terrain.elevation);
    }
    assert(hi-lo < 350 && left.terrain.elevation > hi+900 && right.terrain.elevation > hi+900);

    // Continue below the inherited mountain surface downstream. Generating
    // the drainage atlas without the strata must produce the same bed.
    float lowest = INFINITY;
    for (int v=69000; v<=72300; v+=100) {
        Vector3 dir = SurfaceAddressDirection((SurfaceAddress){0,4,106400,v,0});
        TerrainStrata strata;
        float h = TerrainProvinceAt(DEFAULT_WORLD_SEED,dir,1800,1,0,&strata);
        if (h >= 1800) continue;
        assert(h == TerrainProvinceAt(DEFAULT_WORLD_SEED,dir,1800,1,0,NULL));
        if (h < 1400) assert(strata.kind == PROVINCE_GLACIER && !strata.iceDepth);
        lowest = fminf(lowest,h);
    }
    assert(lowest < 1400 && lowest > HOME_SEA_LEVEL);

    // On the polar flank a perennial reach leaves the glacier at the cube seam.
    TerrainCubeColumn source = RegionalColumn(ctx,2,41480,261376,PROVINCE_GLACIER);
    assert(source.terrain.strata.iceDepth > 250);
    for (int side=0; side<2; ++side) {
        SurfaceAddress a = {0,side ? 4 : 2,39680,side ? 768 : 261376,0};
        bool flowing = false;
        for (int du=-192; du<=192 && !flowing; du+=4) {
            TerrainCubeColumn c;
            assert(TerrainCubeSampleColumn(ctx,SurfaceAddressOffset(a,du,0,0),&c));
            if (!c.terrain.landform.hasWater || c.terrain.landform.kind != LANDFORM_RIVER) continue;
            assert(c.terrain.strata.kind == PROVINCE_GLACIER && !c.terrain.strata.iceDepth);
            int level = (int)floorf(c.terrain.landform.waterLevel);
            BlockType block;
            assert(level > lroundf(c.terrain.elevation) && level < source.terrain.elevation-250);
            assert(TerrainCubeBlock(ctx,&c,level,&block) && block == BLOCK_WATER);
            flowing = true;
        }
        assert(flowing);
    }
}

// Compare both flanks at successive cross sections of the dry gorge in
// planet-grand-expedition.dsl. This channel lies between summit spurs.
// Its geology and water checks differ from the flooded rift below.
static int GorgeHeight(const TerrainCubeContext *ctx, const SurfacePose *station,
                       int across)
{
    SurfacePose point;
    SurfaceAddress a;
    TerrainCubeColumn c;
    assert(SurfacePoseDisplace(station, across, 0, 0, &point));
    assert(SurfaceCellFromPoint(0, point.position, &a));
    assert(TerrainCubeSampleColumn(ctx, a, &c));
    assert(c.terrain.strata.kind == PROVINCE_PINNACLE);
    assert(!c.terrain.landform.hasWater);
    return (int)lroundf(c.terrain.elevation);
}

static void CheckDryGorge(const TerrainCubeContext *ctx)
{
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(330993.59375, 179915.84375);
    SurfacePose start;
    assert(SurfacePoseFromGeographic(0, p.longitude, p.latitude, 0, 1.4573499, 0, &start));
    int deepest = 0;
    for (int along = 340; along <= 1340; along += 10) {
        SurfacePose station;
        assert(SurfacePoseDisplace(&start, 0, along, 0, &station));
        int floor = GorgeHeight(ctx, &station, 0);
        // Approximate envelope between the three measured stops. The real
        // hull and continuous flight path are checked by the replay.
        double y = along <= 710 ? 1691 + (2013 - 1691) * along / 710.0
                                 : 2013 + (3461 - 2013) * (along - 710) / 630.0;
        assert(y - floor > 140 && y - floor < 400);
        int depth = INT_MAX, low = floor, offset = 0;
        for (int sign = -1; sign <= 1; sign += 2) {
            int rim = floor, last = floor, steepest = 0;
            for (int distance = 5; distance <= 1000; distance += 5) {
                int rock = GorgeHeight(ctx, &station, sign * distance);
                if (rock > rim) rim = rock;
                if (distance <= 250 && rock < low) {
                    low = rock;
                    offset = distance;
                }
                if (distance == 250) assert(rock - floor > 80);
                if (distance % 100 == 0) {
                    if (rock - last > steepest) steepest = rock - last;
                    last = rock;
                }
            }
            // A distant high peak alone should not qualify as a gorge.
            assert(steepest >= 110 && rim > y + 120);
            if (rim - floor < depth) depth = rim - floor;
        }
        // Follow the trough itself even where a lower valley runs beyond a spur.
        assert(offset < 100 && floor - low < 100);
        assert(depth > 500);
        if (depth > deepest) deepest = depth;
    }
    assert(deepest > 1500);
    // At the bend, the two shoulders are outside the pilot's live chunks.
    TerrainCubeColumn north = RegionalColumn(ctx, 2, 102544, 194803, PROVINCE_PINNACLE);
    TerrainCubeColumn south = RegionalColumn(ctx, 2, 101814, 196094, PROVINCE_PINNACLE);
    BlockType top;
    assert(TerrainCubeBlock(ctx, &north, 3430, &top) && top == BLOCK_SNOW);
    assert(TerrainCubeBlock(ctx, &south, 3490, &top) && top == BLOCK_SLATE);
}

static void TestProvinces(void)
{
    WorldSurfaceSnapshot world = Snapshot(true, DEFAULT_WORLD_SEED);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 1);
    assert(ctx);
    CheckDryGorge(ctx);
    TerrainCubeColumn lake = RegionalColumn(ctx,0,75292,130012,PROVINCE_RIFT);
    int level = (int)floorf(lake.terrain.landform.waterLevel);
    assert(level == 2037 && lake.terrain.landform.hasWater);
    TestRiftFlight(ctx,lake.address);
    for (int sign=-1; sign<=1; sign+=2) {
        TerrainCubeColumn rim = RegionalColumn(ctx,0,75292+sign*2016,130012+sign*2016,PROVINCE_RIFT);
        double reach = ArcMetres(lake.address,rim.address);
        assert(rim.terrain.elevation-level > 2250 && reach < 3300);
        printf("rift rim %.0f m above water, %.0f m away\n",rim.terrain.elevation-level,reach);
    }
    // A dry tributary embankment stopped at the first wet cell here.
    float last = AlpineColumn(ctx,75110,130080).terrain.elevation;
    for (int u=75111; u<=75170; ++u) {
        float y = AlpineColumn(ctx,u,130080).terrain.elevation;
        assert(fabsf(last-y)<12);
        last = y;
    }
    // A submerged drainage segment used to draw two straight dikes.
    for (int v=129700; v<130100; ++v) {
        TerrainCubeColumn c = AlpineColumn(ctx,75900,v);
        assert(c.terrain.landform.hasWater && floorf(c.terrain.landform.waterLevel)==level);
    }

    CheckGlacier(ctx);
    TerrainCubeColumn ice = RegionalColumn(ctx,4,103402,71579,PROVINCE_GLACIER);
    TerrainCubeColumn toe = RegionalColumn(ctx,4,103486,71579,PROVINCE_GLACIER);
    assert(ice.terrain.strata.iceDepth > 350 && toe.terrain.strata.iceDepth == 0);
    double length = ArcMetres(ice.address,toe.address);
    printf("glacier %.0f m fall over %.0f m\n", ice.terrain.elevation-toe.terrain.elevation,length);
    assert(ice.terrain.elevation-toe.terrain.elevation > 400 && length < 100);
    BlockType block;
    for (int d=1; d<ice.terrain.strata.iceDepth; ++d) {
        assert(TerrainCubeBlock(ctx,&ice,(int)lroundf(ice.terrain.elevation)-d,&block));
        assert(block == BLOCK_ICE || block == BLOCK_PACKED_ICE);
    }

    TerrainCubeColumn island = RegionalColumn(ctx,5,131056,35321,PROVINCE_VOLCANO);
    TerrainCubeColumn ring = RegionalColumn(ctx,5,131056,33641,PROVINCE_VOLCANO);
    assert(island.terrain.continentalness < .2f && island.terrain.landform.hasWater);
    assert(ring.terrain.elevation-island.terrain.landform.waterLevel > 2000);
    assert(TerrainCubeBlock(ctx,&island,(int)lroundf(island.terrain.elevation)-70,&block));
    assert(block == BLOCK_BASALT || block == BLOCK_ANDESITE || block == BLOCK_OBSIDIAN);
    TestTidalInlet(ctx);
    TerrainCubeColumn shore = AlpineColumn(ctx,18214,251980);
    TerrainCubeColumn cape = RegionalColumn(ctx,0,18414,251980,PROVINCE_HEADLAND);
    assert(shore.terrain.elevation < HOME_SEA_LEVEL && cape.terrain.elevation > 670);
    printf("cape %.0f m above sea, %.0f m from tidal flat\n",
           cape.terrain.elevation-HOME_SEA_LEVEL,ArcMetres(shore.address,cape.address));
    TerrainCubeColumn peak = RegionalColumn(ctx,1,190120,164621,PROVINCE_PINNACLE);
    // The narrow crest can move within the old summit's neighbourhood.
    float summit = peak.terrain.elevation;
    for (int du=-320; du<=320; du+=40) for (int dv=-320; dv<=320; dv+=40) {
        TerrainCubeColumn c = RegionalColumn(ctx,1,peak.address.u+du,peak.address.v+dv,
                                             PROVINCE_PINNACLE);
        summit = fmaxf(summit,c.terrain.elevation);
    }
    assert(summit > 7000);
    SurfaceTerrainSample other = {0};
    TerrainHomeBaselineAtDirection(991,peak.direction,&other);
    assert(other.strata.kind != PROVINCE_PINNACLE);

    SurfaceAddress near = {0,1,32210,161395,0}, far = near;
    for (int i=0; i<=8640; ++i) {
        far.u = near.u+i;
        far.v = near.v+i;
        TerrainCubeColumn c;
        assert(TerrainCubeSampleColumn(ctx,far,&c));
        assert(c.terrain.landform.hasWater && floorf(c.terrain.landform.waterLevel)==4563);
    }
    printf("alpine lake continuous transect %.0f m\n",ArcMetres(near,far));
    assert(ArcMetres(near,far) > 11000);
    TerrainCubeContextRelease(ctx);
}

// Look for distinct spurs around the summit on two independent worlds.
// A steep but continuous annular wall has few intervening valleys.
static void TestPinnacleRibs(uint32_t seed, SurfaceFace face, int u, int v)
{
    WorldSurfaceSnapshot world = Snapshot(true, seed);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 1);
    assert(ctx);
    TerrainCubeColumn high = RegionalColumn(ctx,face,u,v,PROVINCE_PINNACLE);
    for (int step=768; step>=12; step/=2) {
        SurfaceAddress a = high.address;
        for (int i=-1; i<=1; ++i) for (int j=-1; j<=1; ++j) {
            TerrainCubeColumn next;
            SurfaceAddress q = a;
            q.u += i*step;
            q.v += j*step;
            assert(TerrainCubeSampleColumn(ctx,q,&next));
            if (next.terrain.strata.kind == PROVINCE_PINNACLE &&
                next.terrain.elevation > high.terrain.elevation) high = next;
        }
    }
    assert(high.terrain.elevation > 4000 && high.terrain.elevation < 9100);
    enum { SAMPLES = 72 };
    int fluted = 0;
    // Track the highest visible ridge on successive rings. A radial cut
    // alone can mistake crossing the side of a spur for a secondary summit.
    float saddle = high.terrain.elevation, relief = 0, contrast = 0;
    for (int radius=375; radius<=2625; radius+=125) {
        float y[SAMPLES];
        for (int i=0; i<SAMPLES; ++i) {
            SurfaceAddress q = high.address;
            q.u += (int)lround(radius*cos(2*PI*i/SAMPLES));
            q.v += (int)lround(radius*sin(2*PI*i/SAMPLES));
            TerrainCubeColumn column;
            assert(TerrainCubeSampleColumn(ctx,q,&column));
            y[i] = column.terrain.elevation;
        }
        float crest = y[0];
        for (int i=0; i<SAMPLES; ++i) {
            crest = fmaxf(crest,y[i]);
            contrast = fmaxf(contrast,y[i]-y[(i+SAMPLES/2)%SAMPLES]);
        }
        saddle = fminf(saddle,crest);
        relief = fmaxf(relief,crest-saddle);
        if (radius < 1000 || radius%500 != 0) continue;
        // Count well-separated ribs that drop on both sides within 30 degrees.
        int ribs = 0;
        for (int i=0; i<SAMPLES; ++i) {
            if (y[i] <= y[(i+1)%SAMPLES] || y[i] < y[(i+SAMPLES-1)%SAMPLES]) continue;
            float threshold = y[i] - .047f*high.terrain.elevation;
            if (y[(i+6)%SAMPLES] < threshold && y[(i+SAMPLES-6)%SAMPLES] < threshold) ++ribs;
        }
        fprintf(stderr,"pinnacle seed=%u summit=%d,%d,%d height=%.0f radius=%d ribs=%d\n",
                seed,face,high.address.u,high.address.v,high.terrain.elevation,radius,ribs);
        if (ribs >= 3) ++fluted;
    }
    fprintf(stderr,"relief=%.0f contrast=%.0f\n",relief,contrast);
    assert(fluted >= 2);
    assert(relief > .04f*high.terrain.elevation);
    assert(contrast > .20f*high.terrain.elevation);
    TerrainCubeContextRelease(ctx);
}

// Sample a tilted group of outcrops in map space. Relief belongs to each
// connected island, so stacking three flat plates at different heights fails.
static void TestHangingBeds(uint32_t seed, SurfaceFace face, int u, int v)
{
    WorldSurfaceSnapshot world = Snapshot(true,seed);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world,TERRAIN_VARIED,1);
    assert(ctx);
    enum { SIDE = 65, STRIDE = SIDE+2, CELLS = STRIDE*STRIDE };
    TerrainLayer rock[CELLS] = {0};
    bool seen[CELLS] = {false};
    int queue[CELLS];
    for (int i=1; i<=SIDE; ++i) for (int j=1; j<=SIDE; ++j) {
        SurfaceAddress a = {0,face,u+(i-STRIDE/2)*96,v+(j-STRIDE/2)*96,0};
        TerrainCubeColumn c;
        assert(TerrainCubeSampleColumn(ctx,a,&c));
        TerrainLayers *layers = &c.terrain.strata.layers;
        if (layers->cavities == layers->count) continue;
        TerrainLayer bed = layers->spans[layers->cavities];
        assert(bed.low > c.terrain.elevation+180);
        assert(bed.high-bed.low >= 64);
        rock[i*STRIDE+j] = bed;
    }
    bool mainFound = false, opposite = false;
    int firstU = 0, firstV = 0;
    for (int start=0; start<CELLS; ++start) {
        if (seen[start] || !rock[start].high) continue;
        queue[0] = start;
        seen[start] = true;
        int size = 1, du = 0, dv = 0;
        int rim = 0, rimDepth = 0, coreDepth = 0;
        bool central = false;
        int top = INT_MIN, foot = INT_MAX, root = INT_MAX, lip = INT_MIN;
        for (int k=0; k<size; ++k) {
            int index = queue[k];
            if (index == CELLS/2) central = true;
            TerrainLayer b = rock[index];
            if (top < b.high) top = b.high;
            if (foot > b.high) foot = b.high;
            if (lip < b.low) lip = b.low;
            if (root > b.low) root = b.low;
            du += index/STRIDE-STRIDE/2;
            dv += index%STRIDE-STRIDE/2;
            bool edge = false;
            const int adjacent[] = {index-1,index+1,index-STRIDE,index+STRIDE};
            for (int n=0; n<4; ++n) {
                int next = adjacent[n];
                if (!rock[next].high) { edge = true; continue; }
                if (seen[next]) continue;
                queue[size++] = next;
                seen[next] = true;
            }
            if (edge) {
                ++rim;
                rimDepth += b.high-b.low;
            } else coreDepth += b.high-b.low;
        }
        if (size<12) continue; // A coarse grid can miss narrow connecting ridges.
        // Require thick interiors but let the hanging ribs recede at the
        // first row of cells along each margin, including the outliers.
        assert(rim>0 && rim<size);
        float core = (float)coreDepth/(size-rim);
        assert(core > (central ? 320 : 150));
        assert((float)rimDepth/rim < core*(central ? .5f : .67f));
        // Centroid directions from the landing pad must straddle it.
        if (central) mainFound = true;
        else if (!firstU && !firstV) { firstU = du; firstV = dv; }
        else if ((int64_t)firstU*du+(int64_t)firstV*dv < 0) opposite = true;
        assert(top-foot > (central ? 500 : 180));
        assert(lip-root > (central ? 450 : 150));
    }
    assert(mainFound && opposite);
    // At the centre there must be room to set down a small ship and walk.
    int minHeight = INT_MAX, maxHeight = INT_MIN;
    for (int i=-5; i<=5; ++i) for (int j=-5; j<=5; ++j) {
        TerrainCubeColumn c;
        assert(TerrainCubeSampleColumn(ctx,(SurfaceAddress){0,face,u+i,v+j,0},&c));
        TerrainLayers *layers = &c.terrain.strata.layers;
        assert(layers->cavities < layers->count);
        int high = layers->spans[layers->cavities].high;
        if (high>maxHeight) maxHeight = high;
        if (high<minHeight) minHeight = high;
    }
    assert(maxHeight-minHeight <= 2);
    TerrainCubeContextRelease(ctx);
}

static void TestMountainSurface(void)
{
    WorldSurfaceSnapshot snapshot = Snapshot(true, 1448040515u);
    TerrainCubeContext *context = TerrainCubeContextCreate(&snapshot, TERRAIN_VARIED, 101);
    assert(context);
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(context,
        (SurfaceAddress){0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 0}, &column));
    column.terrain.elevation = 83;
    column.terrain.biome = BIOME_MOUNTAIN;
    column.terrain.seaLevel = -1;
    column.terrain.bathymetry.waterDepth = 0;
    column.terrain.landform.sedimentDepth = 0;
    column.terrain.historicalDepth = 0;
    column.terrain.strata = (TerrainStrata){0};
    column.terrain.bathymetry.material = BATHYMETRY_MATERIAL_SEDIMENT;

    BlockType block = BLOCK_AIR;
    assert(TerrainCubeBlock(context, &column, 83, &block));
    assert(block == BLOCK_GRASS);
    assert(TerrainCubeBlock(context, &column, 82, &block));
    assert(block == BLOCK_DIRT);

    // The same elevation can hold a sheltered snowfield or an exposed cliff.
    // These are generated columns, including any channel or cave cut into them.
    const struct { int u, v, height; BlockType cap; } sites[] = {
        {143054, 206106, 816, BLOCK_GRASS},
        {91358, 247242, 882, BLOCK_GNEISS},
        {65685, 232498, 3282, BLOCK_SNOW},
        {65685, 232057, 3282, BLOCK_SLATE},
        {38502, 55138, 1788, BLOCK_SNOW},
        {260645, 129163, 8251, BLOCK_SNOW}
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
        assert(TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){0, (SurfaceFace)face, 0, SURFACE_FACE_CHUNKS-1}, 0, blocks));
        for (int u = 0; u < 16; u++) for (int y = 0; y < 16; y++) for (int v = 0; v < 16; v++)
            assert(blocks[u][y][v] == (y < 8 ? BLOCK_DIRT : y == 8 ? BLOCK_GRASS : BLOCK_AIR));
    }
    assert(!TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){1, SURFACE_FACE_POS_X, 0, 0}, 0, blocks));
    assert(!TerrainCubeGenerateSection(context, (SurfaceCubeChunkKey){0, SURFACE_FACE_POS_X, 0, 0}, INT_MAX, blocks));
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(context, (SurfaceAddress){0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 0}, &column));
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

// Track the sea surface along parallel transects across both ice margins.
// A submarine ridge used to punch holes in every second polar sample.
static void TestPolarPackIce(void)
{
    for (uint32_t seed = 0; seed < 2; ++seed) {
        WorldSurfaceSnapshot world = Snapshot(true, seed ? 991u : 1448040515u);
        TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 7u);
        assert(ctx);
        unsigned warm = 0, cold = 0, openMargin = 0, frozenMargin = 0, lakes = 0;
        unsigned edges = 0, pairs = 0;
        for (int face = SURFACE_FACE_POS_Y; face <= SURFACE_FACE_NEG_Y; ++face)
            for (int u = 8192; u < SURFACE_FACE_BLOCKS; u += 3072) {
                int previous = -1;
                for (int v = 8192; v < SURFACE_FACE_BLOCKS; v += 1024) {
                    TerrainCubeColumn c;
                    assert(TerrainCubeSampleColumn(ctx, (SurfaceAddress){0,face,u,v,0}, &c));
                    int sea = (int)c.terrain.seaLevel;
                    int level = (int)floorf(c.terrain.landform.waterLevel);
                    if (c.terrain.landform.hasWater && level > sea &&
                        lroundf(c.terrain.elevation) < level - 1 && fabsf(c.direction.y) > .98f) {
                        BlockType surface, water;
                        assert(TerrainCubeBlock(ctx, &c, level, &surface));
                        assert(TerrainCubeBlock(ctx, &c, level - 1, &water));
                        if (c.terrain.landform.kind == LANDFORM_LAKE) {
                            assert(surface == BLOCK_ICE);
                            ++lakes;
                        } else assert(surface == BLOCK_WATER);
                        assert(water == BLOCK_WATER);
                    }
                    if (lroundf(c.terrain.elevation) >= sea ||
                        (c.terrain.landform.hasWater && c.terrain.landform.waterLevel > sea)) {
                        previous = -1;
                        continue;
                    }
                    BlockType block;
                    assert(TerrainCubeBlock(ctx, &c, sea, &block));
                    assert(block == BLOCK_ICE || block == BLOCK_WATER);
                    int ice = block == BLOCK_ICE;
                    float pole = fabsf(c.direction.y);
                    if (pole > .98f) {
                        ++cold;
                        assert(ice);
                        if (lroundf(c.terrain.elevation) < sea-1) {
                            assert(TerrainCubeBlock(ctx, &c, sea-1, &block));
                            assert(block == BLOCK_WATER);
                        }
                    } else if (pole < .80f) {
                        ++warm;
                        assert(!ice);
                    } else if (pole > .88f && pole < .94f) {
                        if (pole < .91f) frozenMargin += ice;
                        else openMargin += !ice;
                    }
                    if (previous != -1) {
                        ++pairs;
                        edges += previous != ice;
                    }
                    previous = ice;
                }
            }
        printf("polar ocean %u warm %u cold %u open %u frozen, %u edges in %u pairs\n",
               warm, cold, openMargin, frozenMargin, edges, pairs);
        assert(warm > 100 && cold > 100 && openMargin > 30 && frozenMargin > 30);
        assert(lakes > 0);
        assert(pairs > 1000 && edges < pairs / 25);
        TerrainCubeContextRelease(ctx);
    }
}

int main(void)
{
    TestPolarPackIce();
    TestHomeHeadlands();
    TestSeaStackAndChannel();
    TestRidgeAcrossCorner();
    TestAlpineLake();
    TestProvinces();
    TestPinnacleRibs(DEFAULT_WORLD_SEED,2,100876,195673);
    TestPinnacleRibs(1234,0,49664,14336);
    TestHangingBeds(DEFAULT_WORLD_SEED,0,253291,224888);
    TestHangingBeds(1234,0,43601,24157);
    TestHangingBeds(DEFAULT_WORLD_SEED,2,106581,200803);
    TestMountainSurface();
    TestSectionsAndInvalid(); TestImmutableContext(); TestSampleIdentity();
    TestCubeAndLegacyHeightsAgree();
    puts("cube terrain tests passed");
    return 0;
}
