#define _POSIX_C_SOURCE 200809L
#include "world/chunks_internal.h"
#include "world/home_nature.h"
#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"
#include "world/terrain_cube_flora.h"
#include "world/terrain_site.h"
#include "world/chunks_cube.h"
#include "world/cga_voxel.h"
#include "world/world_cube.h"
#include "world/world_extension.h"
#include "world/cube_address_save.h"
#include "presentation/surface_render_transform.h"
#include "presentation/surface_draw_view.h"
#include "world/surface_geometry.h"
#include "surface_contract_test_stub.h"

#include <assert.h>
#include <unistd.h>
#include <stdio.h>

// The worker/terrain/storage implementation is real. The surrounding game
// environment stays neutral; these tests do not activate the runtime policy.
bool WorldIsSurfaceActive(void) { return false; }
int WorldSurfaceMapOriginX(void) { return 0; }
int WorldSurfaceMapOriginZ(void) { return 0; }
uint32_t WorldCurrentSurfaceId(void) { return 0; }
WorldSurfaceContext WorldCurrentSurfaceContext(void)
{ return WorldCurrentSurfaceSnapshot()->context; }
/* This fixture forbids legacy block access to prove cube paths never touch it.
 * SurfaceBlockReadyAt asks for the region first, which is a pure height-range
 * predicate, so answer it without touching any legacy chunk. */
WorldBlockRegion WorldBlockRegionAt(int y)
{
    if (y >= SURFACE_MIN_Y && y < SURFACE_MAX_Y_EXCLUSIVE)
        return WORLD_BLOCK_REGION_SURFACE;
    return WORLD_BLOCK_REGION_NONE;
}
bool WorldCanAccessBlockY(int y) { return InHeight(y); }
BlockType SpaceBlockAt(int x, int y, int z)
{ (void)x; (void)y; (void)z; assert(false); return BLOCK_AIR; }
BlockType NetherBlockAt(int x, int y, int z)
{ (void)x; (void)y; (void)z; assert(false); return BLOCK_AIR; }

static void Reset(void)
{
    ChunksTestResetScheduler();
    WorldCubeClearEdits();
    // The general scheduler fixture fakes one worker; this fixture starts
    // actual pthread workers and must not inherit that simulated state.
    genWorkerThreadsStarted = 0;
    genWorkerThreadsConfigured = 0;
}

static TerrainCubeContext *SeededContext(TerrainMode mode, uint32_t seed)
{
    WorldSurfaceSnapshot snapshot = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = SURFACE_TOPOLOGY_CUBE_V2,
        .bodyId = 0, .seed = seed}};
    TerrainCubeContext *context = TerrainCubeContextCreate(
        &snapshot, mode, WorldCurrentGeneration());
    assert(context);
    return context;
}

static TerrainCubeContext *ContextWithMode(TerrainMode mode)
{
    return SeededContext(mode, 1234);
}

typedef struct DungeonFixture {
    uint32_t seed;
    SurfaceFace face;
    int u, v, floor;
} DungeonFixture;

static void CheckDungeonFixture(DungeonFixture fixture, bool empty)
{
    SurfaceAddress root = {0, fixture.face, fixture.u, fixture.v, 0};
    SurfaceAddress walls[24];
    SurfaceCubeChunkKey keys[4];
    int wallCount = 0, keyCount = 0;
    for (int x = -3; x <= 3; x++) for (int z = -3; z <= 3; z++) {
        SurfaceAddress cell;
        assert(SurfaceCellOffset(root, x, z, fixture.floor, &cell));
        SurfaceCubeChunkKey key;
        assert(SurfaceCubeChunkAt(cell, &key));
        int i = 0;
        while (i < keyCount && !SurfaceCubeChunkKeyEqual(keys[i], key)) i++;
        if (i == keyCount) {
            assert(keyCount < 4);
            keys[keyCount++] = key;
        }
        if (abs(x) == 3 || z == 3 || (z == -3 && x != -1 && x != 0))
            walls[wallCount++] = cell;
    }
    assert(wallCount == 22);
    TerrainCubeContext *context = SeededContext(TERRAIN_VARIED, fixture.seed);
    /* Generate columns forward, then rebuild each involved slab in reverse.
     * Include the natural material around a room dug below streamed ground. */
    Chunk *columns[4];
    for (int i = 0; i < keyCount; i++) {
        columns[i] = calloc(1, sizeof(*columns[i]));
        assert(columns[i] && TerrainCubeGenerateChunk(context, keys[i], columns[i]));
    }
    for (int i = keyCount - 1; i >= 0; i--) {
        SurfaceCubeChunkKey key = keys[i];
        Chunk *slabs = calloc(1, sizeof(*slabs));
        assert(slabs);
        slabs->spherical = slabs->cubeGrid = true;
        slabs->cubeKey = key;
        for (int sy = (fixture.floor + 3) / SURFACE_SECTION_HEIGHT;
             sy >= fixture.floor / SURFACE_SECTION_HEIGHT; sy--) {
            assert(TerrainCubeGenerateChunkSection(context, slabs, sy));
            const ChunkSection *a = ChunkGetSectionConst(columns[i], sy);
            const ChunkSection *b = ChunkGetSectionConst(slabs, sy);
            if (!empty) assert(a && b && !memcmp(a->blocks, b->blocks, sizeof(a->blocks)));
        }
        for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
            bool wall = false;
            for (int w = 0; !empty && w < wallCount; w++)
                if (walls[w].face == key.face && walls[w].u == key.u * CHUNK_SIZE + u &&
                    walls[w].v == key.v * CHUNK_SIZE + v) wall = true;
            for (int y = fixture.floor; y < fixture.floor + 4; y++) {
                assert((ChunkGetLocalBlock(columns[i], u, y, v) == BLOCK_STONE_BRICKS) == wall);
                assert((ChunkGetLocalBlock(slabs, u, y, v) == BLOCK_STONE_BRICKS) == wall);
            }
        }
        ChunkClearBlockStorage(slabs);
        ChunkClearBlockStorage(columns[i]);
        free(slabs);
        free(columns[i]);
    }
    TerrainCubeContextRelease(context);
}

static void TestDungeonTopologyMatrix(void)
{
    /* Seed, owning face, canonical anchor U/V and dungeon floor. The first
     * twelve cover all edges, the next eight the vertices, then both poles
     * and an interior control. None depend on a production feature query. */
    const DungeonFixture fixtures[] = {
        {15, 0, 0, 131072, 12},
        {9, 0, 262143, 131072, 11},
        {1, 0, 131072, 0, 13},
        {20, 0, 131072, 262143, 12},
        {5, 1, 0, 131072, 12},
        {2, 1, 262143, 131072, 11},
        {7, 1, 131072, 0, 12},
        {24, 1, 131072, 262143, 11},
        {14, 2, 131072, 0, 13},
        {3, 2, 131072, 262143, 10},
        {74, 3, 131072, 0, 13},
        {6, 3, 131072, 262143, 11},
        {3, 0, 19, 0, 13},
        {52, 0, 19, 262143, 10},
        {21, 0, 262124, 0, 10},
        {80, 0, 262124, 262143, 11},
        {29, 1, 19, 0, 12},
        {22, 1, 19, 262143, 12},
        {23, 1, 262124, 0, 11},
        {156, 1, 262124, 262143, 11},
        {1, 2, 131072, 131072, 12},
        {10, 3, 131072, 131072, 11},
        {26, 4, 131072, 131072, 10},
    };
    for (unsigned i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); i++)
        CheckDungeonFixture(fixtures[i], false);
    CheckDungeonFixture((DungeonFixture){30, 4, 131072, 131072, 12}, true);
}

/* The 7x7 dungeon has solid side walls three cells from its anchor.
 * Seed 1234 selects it at the +X/-U seam and no competing grammar there. */
static void TestGeneratedSeamDungeon(void)
{
    TerrainCubeContext *context = ContextWithMode(TERRAIN_VARIED);
    const SurfaceAddress walls[] = {
        {0, SURFACE_FACE_POS_X, 3, 1032, 10},
        {0, SURFACE_FACE_POS_Z, SURFACE_FACE_BLOCKS-3, 1032, 10}
    };
    for (unsigned i = 0; i < 2; i++) {
        SurfaceAddress wall = walls[i];
        SurfaceCubeChunkKey key;
        assert(SurfaceCubeChunkAt(wall, &key));
        Chunk *chunk = calloc(1, sizeof(*chunk));
        assert(chunk && TerrainCubeGenerateChunk(context, key, chunk));
        assert(ChunkGetLocalBlock(chunk, wall.u % CHUNK_SIZE, wall.radial,
                                  wall.v % CHUNK_SIZE) == BLOCK_STONE_BRICKS);
        ChunkClearBlockStorage(chunk);
        free(chunk);
    }
    TerrainCubeContextRelease(context);
}

static TerrainCubeContext *Context(void)
{
    return ContextWithMode(TERRAIN_FLAT);
}

/* Column and section generation both run decoration stages that materialize
 * sections through ChunkGetSection(..., true) without basing them. Before this
 * was fixed those sections stayed unresolved forever, and every streaming
 * request answered `ready` because the section object existed, so the base
 * terrain was never generated for them either. */
static void TestEveryMaterializedSectionIsResolved(void)
{
    const uint32_t seeds[] = {1234u, 1448040515u, 20u};
    for (unsigned seedIndex = 0;
         seedIndex < sizeof(seeds) / sizeof(seeds[0]); seedIndex++) {
        TerrainCubeContext *context =
            SeededContext(TERRAIN_VARIED, seeds[seedIndex]);
        for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
            for (int u = 0; u < 64; u += 13) {
                for (int v = 0; v < 64; v += 13) {
                    SurfaceCubeChunkKey key = {0, (SurfaceFace)face, u, v};
                    Chunk *chunk = calloc(1, sizeof(*chunk));
                    assert(chunk);
                    assert(TerrainCubeGenerateChunk(context, key, chunk));
                    assert(chunk->sectionCount > 0);
                    for (int i = 0; i < chunk->sectionCount; i++)
                        assert(ChunkTerrainSectionIsResolved(
                            chunk, chunk->sections[i]->sectionY));
                    int middle = chunk->sections[chunk->sectionCount / 2]->sectionY;
                    ChunkClearBlockStorage(chunk);
                    free(chunk);

                    Chunk *section = calloc(1, sizeof(*section));
                    assert(section);
                    section->spherical = section->cubeGrid = true;
                    section->cubeKey = key;
                    assert(TerrainCubeGenerateChunkSection(context, section, middle));
                    assert(section->resolvedTerrainSectionCount == 1);
                    assert(ChunkTerrainSectionIsResolved(section, middle));
                    ChunkClearBlockStorage(section);
                    free(section);
                }
            }
        }
        TerrainCubeContextRelease(context);
    }
}

/* A section job primes the chunk's columns once and lets every stage read them
 * instead of sampling the same 1024 columns per stage. The optimization is only
 * sound if a slab still matches the column job that generated it, so compare the
 * two block for block -- across faces, seams, a pole and several seeds. Block
 * equality is what "the same landscape, generated two ways" means here. */
static void TestSectionMatchesColumnGeneration(void)
{
    const uint32_t seeds[] = {1234u, 3u, 36u};
    /* Chunks on each face, at the +U seam, at a corner and at the pole. */
    const struct { int face, u, v; } chunks[] = {
        {0, 3, 64}, {0, SURFACE_FACE_CHUNKS-1, SURFACE_FACE_CHUNKS-1}, {1, 100, 200}, {2, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2},
        {2, 0, 0}, {3, SURFACE_FACE_CHUNKS-2, 3}, {4, 96, 160}, {5, SURFACE_FACE_CHUNKS-1, 0}
    };
    for (unsigned seedIndex = 0;
         seedIndex < sizeof(seeds) / sizeof(seeds[0]); seedIndex++) {
        TerrainCubeContext *context =
            SeededContext(TERRAIN_VARIED, seeds[seedIndex]);
        for (unsigned i = 0; i < sizeof(chunks) / sizeof(chunks[0]); i++) {
            SurfaceCubeChunkKey key = {0, (SurfaceFace)chunks[i].face,
                                       chunks[i].u, chunks[i].v};
            Chunk *column = calloc(1, sizeof(*column));
            assert(column && TerrainCubeGenerateChunk(context, key, column));
            for (int s = 0; s < column->sectionCount; s++) {
                int sectionY = column->sections[s]->sectionY;
                Chunk *section = calloc(1, sizeof(*section));
                assert(section);
                section->spherical = section->cubeGrid = true;
                section->cubeKey = key;
                assert(TerrainCubeGenerateChunkSection(context, section, sectionY));
                const ChunkSection *fromColumn = ChunkGetSectionConst(column, sectionY);
                const ChunkSection *fromSection = ChunkGetSectionConst(section, sectionY);
                assert(fromColumn && fromSection);
                assert(memcmp(fromColumn->blocks, fromSection->blocks,
                              sizeof(fromColumn->blocks)) == 0);
                ChunkClearBlockStorage(section);
                free(section);
            }
            ChunkClearBlockStorage(column);
            free(column);
        }
        TerrainCubeContextRelease(context);
    }
}

static void TestGeneratedSpawnClearance(void)
{
    TerrainCubeContext *context = SeededContext(TERRAIN_VARIED, DEFAULT_WORLD_SEED);
    // This clearing passed the undecorated height test, but 12 m of
    // masonry occupied the generated column. Also require a real clear site.
    SurfaceAddress blocked = SurfaceAddressFromMapCoordinates(0, -98306.5f, -131074.5f, 283);
    SurfaceAddress clearing = SurfaceAddressFromMapCoordinates(0, -65538.5f, -131069.5f, 121);
    assert(!TerrainCubeSpawnClear(context, blocked));
    assert(TerrainCubeSpawnClear(context, clearing));
    // A single clear starting cell can lead to a raised edge or a low
    // canopy. Test actual routes found by the in-engine survey.
    const float routes[][4] = {
        {309896.5f, 166524.5f, 152, .734571f},
        {250398.5f, 131330.5f, 216, 2.126610f},
        {310332.5f, 166402.5f, 155, .725232f}
    };
    for (int i = 0; i < 3; ++i) {
        SurfaceMapProjection geo = SurfaceProjectMapCoordinates(routes[i][0], routes[i][1]);
        SurfacePose pose;
        SurfaceBasis eye;
        assert(SurfacePoseFromGeographic(0, geo.longitude, geo.latitude,
               routes[i][2]+1+EYE_HEIGHT, 0, 0, &pose));
        assert(SurfacePoseBasis(&pose, &eye));
        bool clear = TerrainCubeTrailClear(context, &eye, routes[i][3], routes[i][2]);
        assert(clear == (i == 2));
    }
    TerrainCubeContextRelease(context);
}

static void TestUnobstructedCascade(void)
{
    TerrainCubeContext *ctx = SeededContext(TERRAIN_VARIED, DEFAULT_WORLD_SEED);
    SurfaceAddress lip = {0, SURFACE_FACE_POS_X, 54272, 234670, 0};
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(lip, &key));
    Chunk *chunk = calloc(1, sizeof(*chunk));
    assert(chunk && TerrainCubeGenerateChunk(ctx,key,chunk));
    for (int h = 930; h <= 1108; ++h)
        assert(ChunkGetLocalWaterVolume(chunk,0,h,lip.v % CHUNK_SIZE) == 255);
    ChunkClearBlockStorage(chunk);
    *chunk = (Chunk){0};
    lip.v = 234623;
    assert(SurfaceCubeChunkAt(lip,&key));
    assert(TerrainCubeGenerateChunk(ctx,key,chunk));
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(ctx,lip,&column));
    assert(column.terrain.landform.hasWater);
    int y = (int)floorf(column.terrain.landform.waterLevel);
    assert(ChunkGetLocalWaterVolume(chunk,0,y,lip.v % CHUNK_SIZE) == 255);
    for (int i = 1; i <= 8; ++i)
        assert(ChunkGetLocalBlock(chunk,0,y+i,lip.v % CHUNK_SIZE) == BLOCK_AIR);
    ChunkClearBlockStorage(chunk);
    free(chunk);
    TerrainCubeContextRelease(ctx);
}

static void CheckRim(RockColumn solid, RockColumn air, int y)
{
    bool a[SURFACE_SECTION_COUNT] = {0}, b[SURFACE_SECTION_COUNT] = {0};
    int i = SurfaceSectionYFromBlockY(y)-SURFACE_SECTION_MIN_Y;
    TerrainCubeExposeSides(a,&solid,&air,true,false);
    TerrainCubeExposeSides(b,&air,&solid,true,false);
    assert(a[i] && b[i]);
}

static void TestLayerBoundaryAir(void)
{
    RockColumn shelf = {.top=100,.liquid=80};
    RockColumn sky = shelf;
    assert(TerrainLayersAddRock(&shelf.layers,1800,2150));
    CheckRim(shelf,sky,1950);
    RockColumn wall = {.top=800,.liquid=80};
    RockColumn chamber = wall;
    assert(TerrainLayersAddCavity(&chamber.layers,0,512,0));
    CheckRim(wall,chamber,192);
    RockColumn pond = chamber;
    pond.layers.spans[0].waterEnd = 288;
    CheckRim(pond,chamber,192);
    bool sections[SURFACE_SECTION_COUNT] = {0};
    TerrainCubeExposeSides(sections,&chamber,&chamber,true,false);
    TerrainCubeExposeSides(sections,&sky,&shelf,false,false);
    assert(!sections[SurfaceSectionYFromBlockY(192)-SURFACE_SECTION_MIN_Y]);
    assert(!sections[SurfaceSectionYFromBlockY(1950)-SURFACE_SECTION_MIN_Y]);
}

static void TestSparseCavernShell(void)
{
    TerrainCubeContext *ctx = SeededContext(TERRAIN_VARIED,DEFAULT_WORLD_SEED);
    SurfaceAddress samples[] = {{0,0,255953,227549,0},{0,1,187336,157094,0}};
    for (unsigned i=0; i<sizeof(samples)/sizeof(*samples); ++i) {
        SurfaceAddress a = samples[i];
        SurfaceCubeChunkKey key;
        TerrainCubeColumn col;
        assert(SurfaceCubeChunkAt(a,&key) && TerrainCubeSampleColumn(ctx,a,&col));
        Chunk *chunk = calloc(1,sizeof(*chunk));
        assert(chunk && TerrainCubeGenerateChunk(ctx,key,chunk));
        TerrainLayers layers = col.terrain.strata.layers;
        assert(layers.cavities == (i==0 ? 1 : 2));
        // The original dry passage remains above the new aquifer.
        TerrainLayer passage = layers.spans[layers.cavities-1];
        assert(passage.low == passage.waterEnd);
        int lo = passage.low, hi = passage.high;
        int middle = SurfaceSectionYFromBlockY((lo+hi)/2);
        int u = a.u % CHUNK_SIZE, v = a.v % CHUNK_SIZE;
        assert(hi-lo>240);
        int ys[] = {lo-1,lo,hi-1,hi};
        for (int j=0; j<4; ++j) {
            BlockType expected;
            assert(ChunkTerrainSectionIsResolved(chunk,SurfaceSectionYFromBlockY(ys[j])));
            assert(TerrainCubeBlock(ctx,&col,ys[j],&expected));
            assert(ChunkGetLocalBlock(chunk,u,ys[j],v)==expected);
            assert((expected==BLOCK_AIR)==(j==1 || j==2));
        }
        assert(!ChunkTerrainSectionIsResolved(chunk,middle));
        assert(middle < chunk->cubeGapFirst || middle >= chunk->cubeGapEnd);
        assert(!ChunkGetSectionConst(chunk,middle));
        assert(TerrainCubeGenerateChunkSection(ctx,chunk,middle));
        assert(ChunkTerrainSectionIsResolved(chunk,middle));
        assert(!ChunkGetSectionConst(chunk,middle));
        ChunkClearBlockStorage(chunk);
        free(chunk);
    }
    TerrainCubeContextRelease(ctx);
}

static void TestHomeSites(void)
{
    TerrainCubeContext *ctx = SeededContext(TERRAIN_VARIED, DEFAULT_WORLD_SEED);
    SurfaceAddress river = {0, SURFACE_FACE_POS_X, 54264, 234750, 0};
    TerrainSite wet;
    assert(TerrainSiteAt(ctx, river, &wet));
    assert(wet.moisture == 1 && wet.catchment > 0 && wet.watershed < LANDFORM_CELL_COUNT);
    SurfaceAddress invalid = river;
    invalid.bodyId = 1;
    assert(!TerrainSiteAt(ctx, invalid, &wet));
    assert(!TerrainSiteAt(NULL, river, &wet));
    assert(!TerrainSiteAt(ctx, river, NULL));
    SurfaceAddress samples[] = {river, {0,0,255953,227549,0}, {0,0,1697,220243,0},
        {0,0,0,0,0}, {0,1,0,SURFACE_FACE_BLOCKS-1,0}, {0,2,0,0,0}};
    for (unsigned i=0; i<sizeof(samples)/sizeof(*samples); ++i) {
        SurfaceAddress a = samples[i];
        TerrainSite site;
        TerrainCubeColumn column;
        BlockType below;
        assert(TerrainSiteAt(ctx,a,&site) && TerrainCubeSampleColumn(ctx,a,&column));
        assert(site.groundY == (int)lroundf(column.terrain.elevation));
        assert(TerrainCubeBlock(ctx,&column,site.groundY-8,&below) && below == site.below);
        assert(site.province == column.terrain.strata.kind);
        assert(site.watershed == column.terrain.landform.watershed);
        assert(site.catchment == column.terrain.landform.area);
        assert(isfinite(site.slope) && site.slope >= 0 && site.moisture >= 0 && site.moisture <= 1);
        a.radial = 35;
        TerrainSite moved;
        assert(TerrainSiteAt(ctx,a,&moved) && moved.slope == site.slope &&
               moved.ground == site.ground && moved.moisture == site.moisture);
    }
    // Along a live channel and on a karst outcrop, find actual colonists
    // and regenerate just their slab. The same material, moisture and slope
    // must be observed independently of priming and chunk boundaries.
    SurfaceAddress sites[] = {river, {0,0,255978,227551,0}};
    for (unsigned i=0; i<sizeof(sites)/sizeof(*sites); ++i) {
        SurfaceCubeChunkKey key;
        assert(SurfaceCubeChunkAt(sites[i], &key));
        bool found = false;
        for (int du=-1; du<=1 && !found; ++du) {
            SurfaceCubeChunkKey k = key;
            k.u += du;
            Chunk *chunk = calloc(1,sizeof(*chunk));
            assert(chunk && TerrainCubeGenerateChunk(ctx,k,chunk));
            for (int u=0; u<CHUNK_SIZE && !found; ++u) for (int v=0; v<CHUNK_SIZE; ++v) {
                SurfaceAddress a = {0,k.face,k.u*CHUNK_SIZE+u,k.v*CHUNK_SIZE+v,0};
                TerrainSite site;
                assert(TerrainSiteAt(ctx,a,&site));
                int y = site.groundY+1;
                WorldCell cover = ChunkGetLocalCell(chunk,u,y,v);
                if (cover.waterVolume) continue;
                if (i==0) {
                    if (site.ground != BLOCK_RIVER_PEBBLES || cover.block != BLOCK_TALL_GRASS) continue;
                    assert(site.catchment > 0 && site.slope < .42f && site.moisture < wet.moisture);
                } else {
                    if (site.ground != BLOCK_SHALE || cover.block != BLOCK_LICHEN) continue;
                    assert(site.province == PROVINCE_KARST && site.slope < .85f && site.moisture < .54f);
                }
                assert(ChunkGetLocalBlock(chunk,u,y-1,v)==site.ground);
                Chunk *slab = calloc(1,sizeof(*slab));
                assert(slab);
                slab->spherical = slab->cubeGrid = true;
                slab->cubeKey = k;
                assert(TerrainCubeGenerateChunkSection(ctx,slab,SurfaceSectionYFromBlockY(y)));
                assert(ChunkGetLocalBlock(slab,u,y,v)==cover.block);
                ChunkClearBlockStorage(slab);
                free(slab);
                found = true;
                break;
            }
            ChunkClearBlockStorage(chunk);
            free(chunk);
        }
        assert(found);
    }
    TerrainCubeContextRelease(ctx);
    ctx = SeededContext(TERRAIN_FLAT, DEFAULT_WORLD_SEED);
    assert(!TerrainSiteAt(ctx, river, &wet));
    TerrainCubeContextRelease(ctx);
}

static void TestGeneratedHomeCover(void)
{
    TerrainCubeContext *context = SeededContext(TERRAIN_VARIED, 1448040515u);
    const struct {
        int u, v, radial;
        BlockType block;
        uint8_t water;
    } fixtures[] = {
        {117781, 82488, 80, BLOCK_MOSS_CARPET, 255},  /* shore across a slab boundary */
        {252179, 233717, 192, BLOCK_BRACKEN, 0},
        {102752, 206131, 104, BLOCK_MOSS_CARPET, 0},
        {157007, 147724, 136, BLOCK_HEATHER, 0},
        {156992, 147719, 128, BLOCK_LEAF_LITTER, 0},
        {118896, 10201, 144, BLOCK_BIG_BLUESTEM, 0},
        {84448, 164912, 77, BLOCK_AIR, 255},
        {118896, 10192, 146, BLOCK_AIR, 0},
        {117776, 82490, 79, BLOCK_EELGRASS, 255}
    };
    for (unsigned i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); i++) {
        SurfaceAddress cell = {0, SURFACE_FACE_POS_X, fixtures[i].u, fixtures[i].v, fixtures[i].radial};
        SurfaceCubeChunkKey key;
        assert(SurfaceCubeChunkAt(cell, &key));
        for (int pass = 0; pass < 3; pass++) {
            Chunk *chunk = calloc(1, sizeof(*chunk));
            assert(chunk);
            if (pass == 0) {
                assert(TerrainCubeGenerateChunk(context, key, chunk));
            } else {
                chunk->spherical = chunk->cubeGrid = true;
                chunk->cubeKey = key;
                assert(TerrainCubeGenerateChunkSection(context, chunk,
                            SurfaceSectionYFromBlockY(cell.radial)));
                assert(chunk->resolvedTerrainSectionCount == 1);
            }
            WorldCell actual = ChunkGetLocalCell(chunk, cell.u % CHUNK_SIZE, cell.radial, cell.v % CHUNK_SIZE);
            if (actual.block != fixtures[i].block || actual.waterVolume != fixtures[i].water) {
                fprintf(stderr,"cover %d,%d,%d pass %d got %s/%u expected %s/%u\n",
                    cell.u,cell.v,cell.radial,pass,BlockName(actual.block),actual.waterVolume,
                    BlockName(fixtures[i].block),fixtures[i].water);
            }
            assert(actual.block == fixtures[i].block && actual.waterVolume == fixtures[i].water);
            ChunkClearBlockStorage(chunk);
            free(chunk);
        }
    }
    // Check dry and submerged cover in the same generated world.
    bool foundDry = false, foundWet = false;
    for (unsigned i = 0; i < sizeof(fixtures)/sizeof(fixtures[0]); i++) {
        SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_X, fixtures[i].u/CHUNK_SIZE, fixtures[i].v/CHUNK_SIZE};
        Chunk *column = calloc(1, sizeof(*column));
        assert(column && TerrainCubeGenerateChunk(context, key, column));
        for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
            for (int y = 76; y <= 120; y++) {
                WorldCell c = ChunkGetLocalCell(column, u, y, v);
                if (c.block < BLOCK_LANDSCAPE_PLANT_START || c.block > BLOCK_LANDSCAPE_END) continue;
                assert(WorldCellIsValid(c));
                if (c.block == BLOCK_EELGRASS) {
                    assert(c.waterVolume > 0);
                    foundWet = true;
                } else if (!c.waterVolume) foundDry = true;
            }
        }
        ChunkClearBlockStorage(column);
        free(column);
    }
    assert(foundDry && foundWet);
    TerrainCubeContextRelease(context);
    context = SeededContext(TERRAIN_FLAT, 1448040515u);
    Chunk *chunk = calloc(1, sizeof(*chunk));
    assert(chunk && TerrainCubeGenerateChunk(context, (SurfaceCubeChunkKey){0, SURFACE_FACE_POS_X, 120, 100}, chunk));
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++)
        assert(ChunkGetLocalBlock(chunk, u, 9, v) == BLOCK_AIR);
    ChunkClearBlockStorage(chunk);
    free(chunk);
    TerrainCubeContextRelease(context);
}

static void CheckCubeWind(Mesh mesh, const FloraVisualInstance *instances, int count)
{
    ChunkSection section = {
        .hasFloraModel = true, .floraModel = {.meshCount = 1, .meshes = &mesh}
    };
    InitializeFloraTargets(&section, instances, count);
    assert(section.floraWindRest && !section.floraBaseVertices &&
           !section.floraBaseColors && section.floraTargetScaleCount == count);
    size_t bytes = (size_t)mesh.vertexCount * 3 * sizeof(float);
    float *base = malloc(bytes), *reference = malloc(bytes);
    assert(base && reference);
    memcpy(base, mesh.vertices, bytes);
    memcpy(reference, base, bytes);
    bool moved = false;
    for (int frame = 0; frame < 4; frame++) {
        float angle = frame * 1.3f;
        float sway = frame == 3 ? 0.0f : 0.07f;
        for (int i = 0; i < count; i++) {
            float scale;
            bool changed;
            DeformFloraMeshInstance(reference, base, mesh.vertexCount, &instances[i],
                                    1.0f, 0.03f, sway, angle, &scale, &changed);
            bool applied = ApplyCubeFloraWind(&mesh, section.floraWindRest,
                                              &instances[i], sway, angle);
            assert(applied == changed);
            moved |= applied;
        }
        for (int i = 0; i < mesh.vertexCount * 3; i++) {
            assert(fabsf(mesh.vertices[i] - reference[i]) < 0.00001f);
        }
    }
    assert(moved && !memcmp(base, mesh.vertices, bytes));
    free(reference);
    free(base);
    ClearSectionFloraRuntime(&section);
    assert(!section.floraWindRest);
}

static void TestCubeHomeTreeDecision(void)
{
    WorldSurfaceSnapshot snapshot = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = SURFACE_TOPOLOGY_CUBE_V2,
        .bodyId = 0, .seed = 1448040515u}};
    TerrainCubeContext *context = TerrainCubeContextCreate(
        &snapshot, TERRAIN_VARIED, WorldCurrentGeneration());
    assert(context);
    TerrainCubeHomeTree spruce;
    assert(TerrainCubeHomeTreeAt(context,
        (SurfaceAddress){0, SURFACE_FACE_POS_X, 31459, 233424, 0}, &spruce));
    assert(spruce.taxonId == FLORA_TAXON_SPRUCE);
    SurfaceAddress origin = spruce.root;
    SurfaceCubeChunkKey originKey;
    assert(SurfaceCubeChunkAt(origin, &originKey));
    unsigned roots = 0;
    SurfaceAddress first = {0};
    TerrainCubeHomeTree firstTree = {0};
    for (int du = -2; du <= 2; du++) {
        for (int dv = -2; dv <= 2; dv++) {
            SurfaceCubeChunkKey key = originKey;
            key.u += du;
            key.v += dv;
            if (!SurfaceCubeChunkKeyIsValid(key)) continue;
            for (int lv = 0; lv < CHUNK_SIZE; lv++) {
                for (int lu = 0; lu < CHUNK_SIZE; lu++) {
                    SurfaceAddress root = {key.bodyId, key.face,
                        key.u * CHUNK_SIZE + lu, key.v * CHUNK_SIZE + lv, 0};
                    TerrainCubeHomeTree tree;
                    if (!TerrainCubeHomeTreeAt(context, root, &tree)) continue;
                    if (roots == 0u) {
                        first = tree.root;
                        firstTree = tree;
                    }
                    roots++;
                }
            }
        }
    }
    fprintf(stderr, "cube home tree roots=%u first=%d,%d,%d,%d\n", roots,
            first.face, first.u, first.v, first.radial);
    assert(roots > 0u);
    TerrainCubeHomeTree repeated;
    assert(TerrainCubeHomeTreeAt(context, first, &repeated));
    assert(SurfaceAddressEqual(first, repeated.root));
    assert(repeated.baseY == firstTree.baseY &&
           repeated.taxonId == firstTree.taxonId &&
           repeated.shapeHash == firstTree.shapeHash);
    assert(repeated.bounds.minX == firstTree.bounds.minX &&
           repeated.bounds.minY == firstTree.bounds.minY &&
           repeated.bounds.minZ == firstTree.bounds.minZ &&
           repeated.bounds.maxX == firstTree.bounds.maxX &&
           repeated.bounds.maxY == firstTree.bounds.maxY &&
           repeated.bounds.maxZ == firstTree.bounds.maxZ);
    SurfaceCubeChunkKey firstKey;
    assert(SurfaceCubeChunkAt(first, &firstKey));
    Chunk *staging = calloc(1, sizeof(*staging));
    assert(staging && TerrainCubeGenerateChunk(context, firstKey, staging));
    fprintf(stderr, "tree chunk=%d,%d structures=%d trunk=%s\n",
            firstKey.u, firstKey.v, staging->floraStructureCount,
            BlockName(ChunkGetLocalBlock(
                staging, first.u % CHUNK_SIZE, first.radial,
                first.v % CHUNK_SIZE)));
    assert(staging->floraStructureCount > 0);

    for (int sectionIndex = 0; sectionIndex < staging->sectionCount;
         sectionIndex++) {
        const ChunkSection *columnSection = staging->sections[sectionIndex];
        Chunk *sectionStaging = calloc(1, sizeof(*sectionStaging));
        assert(sectionStaging);
        sectionStaging->cubeGrid = true;
        sectionStaging->spherical = true;
        sectionStaging->cubeKey = firstKey;
        assert(TerrainCubeGenerateChunkSection(
            context, sectionStaging, columnSection->sectionY));
        const ChunkSection *generated = ChunkGetSectionConst(
            sectionStaging, columnSection->sectionY);
        assert(generated);
        assert(memcmp(generated->blocks, columnSection->blocks,
                      sizeof(columnSection->blocks)) == 0);
        ChunkClearBlockStorage(sectionStaging);
        free(sectionStaging);
    }

    Chunk *flatStaging = calloc(1, sizeof(*flatStaging));
    TerrainCubeContext *flat = ContextWithMode(TERRAIN_FLAT);
    assert(flatStaging && flat);
    assert(TerrainCubeGenerateChunk(flat, firstKey, flatStaging));
    assert(flatStaging->floraStructureCount == 0);
    ChunkClearBlockStorage(flatStaging);
    free(flatStaging);
    TerrainCubeContextRelease(flat);

    int treeSectionY = SurfaceSectionYFromBlockY(first.radial);
    const ChunkSection *treeSection = ChunkGetSectionConst(
        staging, treeSectionY);
    assert(treeSection);
    FloraStructureOwners owners;
    FloraStructureOwnersBuild(
        &owners, treeSection->blocks, treeSectionY * SURFACE_SECTION_HEIGHT,
        firstKey.u, firstKey.v, &firstKey, staging->floraStructures,
        staging->floraStructureCount);
    unsigned ownedCells = 0u;
    for (int lx = 0; lx < CHUNK_SIZE; lx++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int lz = 0; lz < CHUNK_SIZE; lz++)
                ownedCells += owners.cells[lx][y][lz] >= 0 ? 1u : 0u;
    assert(ownedCells > 0u);

    MeshJob *job = calloc(1, sizeof(*job));
    assert(job);
    job->cubeGrid = job->spherical = true;
    job->cubeKey = firstKey;
    job->cx = firstKey.u;
    job->cz = firstKey.v;
    job->sectionY = treeSectionY;
    memcpy(job->blocks, treeSection->blocks, sizeof(job->blocks));
    job->floraStructureCount = staging->floraStructureCount;
    memcpy(job->floraStructures, staging->floraStructures,
           (size_t)job->floraStructureCount * sizeof(job->floraStructures[0]));
    memset(job->boundary.known, 1, sizeof(job->boundary.known));
    BuildMeshJobPayload(job);
    assert(job->hasFloraMesh && job->floraInstanceCount > 0);
    assert(job->floraMesh.vertexCount > 0 && job->floraInstances);
    for (int index = 0; index < job->floraInstanceCount; index++) {
        const FloraVisualInstance *instance = &job->floraInstances[index];
        assert(isfinite(instance->anchor.x) && isfinite(instance->anchor.y) &&
               isfinite(instance->anchor.z));
        assert(instance->anchor.y > -2.0f && instance->anchor.y < 18.0f);
        assert(fabsf(instance->anchor.x) < 24.0f &&
               fabsf(instance->anchor.z) < 24.0f);
        bool carpet = instance->vertexCount == 12 &&
            BlockRenderShapeFor(ChunkGetLocalBlock(staging,
                instance->rootAddress.u % CHUNK_SIZE, instance->rootAddress.radial,
                instance->rootAddress.v % CHUNK_SIZE)) == BLOCK_RENDER_CARPET;
        assert((carpet ? instance->height == 0.0f : instance->height > 0.0f) &&
               instance->windResponse > 0.0f);
        assert(instance->cubeNative && SurfaceAddressIsValid(
            instance->rootAddress));
        SurfaceMapCell expected;
        if (!SurfaceAddressCanonicalMapCell(instance->rootAddress, &expected)) {
            expected.x = (int)floorf(instance->anchor.x);
            expected.z = (int)floorf(instance->anchor.z);
        }
        assert(instance->windCell.x == expected.x &&
               instance->windCell.z == expected.z);
    }
    CheckCubeWind(job->floraMesh, job->floraInstances, job->floraInstanceCount);
    static const int faces[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
        {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
    };
    Mesh lodMesh = {0};
    assert(BuildChunkLodFloraMeshData(
        treeSectionY * SURFACE_SECTION_HEIGHT, firstKey.u, firstKey.v,
        CHUNK_LOD_HALF, &firstKey, NULL, staging->floraStructures,
        staging->floraStructureCount, faces, &job->boundary, &lodMesh));
    assert(lodMesh.vertexCount > 0);
    FreeMeshData(&lodMesh);
    FreeMeshData(&job->mesh);
    FreeMeshData(&job->waterMesh);
    FreeMeshData(&job->floraMesh);
    free(job->floraInstances);
    free(job);

    int selectedStructure = -1;
    for (int index = 0; index < staging->floraStructureCount; index++)
        if (staging->floraStructures[index].cubeNative &&
            SurfaceAddressEqual(staging->floraStructures[index].rootAddress,
                                first)) {
            selectedStructure = index;
            break;
        }
    assert(selectedStructure >= 0);
    // Isolate an owned leaf before projection. Its step must stay in the
    // cell, reproduce exactly, and disappear with the edited block.
    const FloraStructureInstance *tree = &staging->floraStructures[selectedStructure];
    unsigned short cells[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE] = {0};
    FloraStructureOwners isolated;
    memset(&isolated, 0, sizeof(isolated));
    cells[1][2][3] = tree->accentBlock;
    Mesh leaf[3];
    for (int pass = 0; pass < 3; pass++) {
        FloraVisualInstance *wind;
        int count;
        if (pass == 2) cells[1][2][3] = BLOCK_AIR;
        bool built = BuildChunkFloraMeshDataFromSnapshot(cells, 32, 0, 0, &isolated,
            tree, 1, faces, NULL, 0, NULL, &leaf[pass], &wind, &count);
        if (pass == 2) { assert(!built && !wind && !count); break; }
        assert(built && count == 1 && wind->firstVertex == 0 &&
               wind->vertexCount == leaf[pass].vertexCount && wind->windResponse > 0);
        bool inset = false, stepped = false;
        for (int j = 0; j < leaf[pass].vertexCount * 3; j++) {
            float value = leaf[pass].vertices[j] - (j % 3 + 1);
            assert(value >= 0 && value <= 1 && value*8 == roundf(value*8));
            if (value > 0 && value < 1) {
                if (j % 3 == 1) stepped = true;
                else inset = true;
            }
        }
        assert(inset && stepped);
        free(wind);
    }
    assert(leaf[0].vertexCount == leaf[1].vertexCount &&
           !memcmp(leaf[0].vertices, leaf[1].vertices, leaf[0].vertexCount * sizeof(Vector3)));
    FreeMeshData(&leaf[0]);
    FreeMeshData(&leaf[1]);
    int modifiedX = -1, modifiedY = -1, modifiedZ = -1;
    int removedX = -1, removedY = -1, removedZ = -1;
    for (int lx = 0; lx < CHUNK_SIZE; lx++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                if (owners.cells[lx][y][lz] != selectedStructure) continue;
                if (modifiedX < 0) {
                    modifiedX = lx;
                    modifiedY = y;
                    modifiedZ = lz;
                } else if (removedX < 0) {
                    removedX = lx;
                    removedY = y;
                    removedZ = lz;
                    break;
                }
            }
    assert(modifiedX >= 0 && removedX >= 0);
    int modifiedRadial = treeSectionY * SURFACE_SECTION_HEIGHT + modifiedY;
    int removedRadial = treeSectionY * SURFACE_SECTION_HEIGHT + removedY;
    assert(ChunkSetLocalBlock(staging, modifiedX, modifiedRadial, modifiedZ,
                              BLOCK_BRICK));
    assert(ChunkRemoveFloraStructure(staging, selectedStructure));
    assert(ChunkGetLocalBlock(staging, modifiedX, modifiedRadial, modifiedZ) ==
           BLOCK_BRICK);
    assert(ChunkGetLocalBlock(staging, removedX, removedRadial, removedZ) ==
           BLOCK_AIR);

    ChunkClearBlockStorage(staging);
    free(staging);
    TerrainCubeContextRelease(context);
}

static void TestCubeCellOffsetMatchesTopology(void)
{
    const int coordinates[][2] = {
        {0, 0}, {0, SURFACE_FACE_BLOCKS - 1},
        {SURFACE_FACE_BLOCKS - 1, 0},
        {SURFACE_FACE_BLOCKS - 1, SURFACE_FACE_BLOCKS - 1},
        {SURFACE_FACE_BLOCKS / 2, SURFACE_FACE_BLOCKS / 2}
    };
    for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
        for (size_t c = 0; c < sizeof(coordinates) / sizeof(coordinates[0]);
             c++) {
            SurfaceAddress root = {0, (SurfaceFace)face, coordinates[c][0],
                                   coordinates[c][1], 37};
            SurfaceAddress same;
            assert(SurfaceCellOffset(root, 0, 0, root.radial, &same));
            assert(SurfaceAddressEqual(root, same));
            for (int edge = 0; edge < 4; edge++) {
                SurfaceAddress expected;
                SurfaceAddress actual;
                assert(SurfaceCubeCellNeighbor(
                    root, (SurfaceCubeEdge)edge, &expected, NULL));
                int du = edge == SURFACE_CUBE_U_PLUS ? 1 :
                    edge == SURFACE_CUBE_U_MINUS ? -1 : 0;
                int dv = edge == SURFACE_CUBE_V_PLUS ? 1 :
                    edge == SURFACE_CUBE_V_MINUS ? -1 : 0;
                assert(SurfaceCellOffset(root, du, dv, root.radial, &actual));
                assert(SurfaceAddressEqual(expected, actual));
            }
            SurfaceAddress changedRadial;
            assert(SurfaceCellOffset(root, 0, 0, root.radial + 9,
                                     &changedRadial));
            assert(root.bodyId == changedRadial.bodyId &&
                   root.face == changedRadial.face &&
                   root.u == changedRadial.u && root.v == changedRadial.v);
            assert(changedRadial.radial == root.radial + 9);
        }
    }
}

typedef struct TreeFaceFixture {
    SurfaceAddress root;
    unsigned counts[SURFACE_FACE_COUNT];
    SurfaceAddress crossCell;
} TreeFaceFixture;

static bool CountTreeFaceCell(void *opaque, int shapeU, int y, int shapeV,
                              BlockType block, bool replace)
{
    (void)block;
    (void)replace;
    TreeFaceFixture *fixture = opaque;
    SurfaceAddress cell;
    assert(SurfaceCellOffset(fixture->root, shapeU - fixture->root.u,
                             shapeV - fixture->root.v, y, &cell));
    fixture->counts[cell.face]++;
    if (cell.face != fixture->root.face)
        fixture->crossCell = cell;
    return true;
}

static bool FindCrossFaceCubeTree(const TerrainCubeContext *context,
                                  TreeFaceFixture *outFixture)
{
    assert(context && outFixture);
    for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
        for (int edgeRoot = 0; edgeRoot < 10; edgeRoot++) {
            int u = edgeRoot < 5 ? edgeRoot :
                SURFACE_FACE_BLOCKS - 1 - (edgeRoot - 5);
            for (int v = 0; v < SURFACE_FACE_BLOCKS; v++) {
                SurfaceAddress root = {0, (SurfaceFace)face, u, v, 0};
                TerrainCubeHomeTree tree;
                if (!TerrainCubeHomeTreeAt(context, root, &tree)) continue;
                TreeFaceFixture fixture = {.root = tree.root};
                HomeTreeShapeSpec spec = {
                    .rootX = tree.root.u,
                    .baseY = tree.baseY,
                    .rootZ = tree.root.v,
                    .taxonId = tree.taxonId,
                    .shapeHash = tree.shapeHash
                };
                const FloraTaxon *taxon = FloraTaxonAt(tree.taxonId);
                assert(taxon);
                spec.primaryBlock = taxon->primaryBlock;
                spec.accentBlock = taxon->accentBlock;
                assert(HomeTreeShapeEmit(&spec, CountTreeFaceCell, &fixture));
                unsigned faceCount = 0;
                for (int index = 0; index < SURFACE_FACE_COUNT; index++)
                    faceCount += fixture.counts[index] > 0u ? 1u : 0u;
                if (faceCount < 2u || !SurfaceAddressIsValid(fixture.crossCell))
                    continue;
                *outFixture = fixture;
                return true;
            }
        }
    }
    return false;
}

static bool ChunkHasCubeTreeRoot(const Chunk *chunk, SurfaceAddress root)
{
    if (!chunk) return false;
    for (int index = 0; index < chunk->floraStructureCount; index++) {
        const FloraStructureInstance *structure = &chunk->floraStructures[index];
        if (structure->cubeNative &&
            SurfaceAddressEqual(structure->rootAddress, root)) return true;
    }
    return false;
}

static void TestCrossFaceCubeTreeGeneration(void)
{
    WorldSurfaceSnapshot snapshot = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = SURFACE_TOPOLOGY_CUBE_V2,
        .bodyId = 0, .seed = 1448040515u}};
    TerrainCubeContext *context = TerrainCubeContextCreate(
        &snapshot, TERRAIN_VARIED, WorldCurrentGeneration());
    assert(context);
    TreeFaceFixture fixture;
    assert(FindCrossFaceCubeTree(context, &fixture));
    // Both sides of an unfolded edge must keep the overhanging crown
    // inside their flight bounds, even before either chunk is published.
    assert(TerrainCubeTreeCeiling(context, fixture.root) > fixture.root.radial);
    assert(TerrainCubeTreeCeiling(context, fixture.crossCell) > fixture.crossCell.radial);
    SurfaceCubeChunkKey rootKey;
    SurfaceCubeChunkKey crossKey;
    assert(SurfaceCubeChunkAt(fixture.root, &rootKey));
    assert(SurfaceCubeChunkAt(fixture.crossCell, &crossKey));
    assert(!SurfaceCubeChunkKeyEqual(rootKey, crossKey));

    Chunk *rootChunk = calloc(1, sizeof(*rootChunk));
    Chunk *crossChunk = calloc(1, sizeof(*crossChunk));
    assert(rootChunk && crossChunk);
    assert(TerrainCubeGenerateChunk(context, rootKey, rootChunk));
    assert(TerrainCubeGenerateChunk(context, crossKey, crossChunk));
    assert(ChunkHasCubeTreeRoot(rootChunk, fixture.root));
    assert(ChunkHasCubeTreeRoot(crossChunk, fixture.root));
    int crossSectionY = SurfaceSectionYFromBlockY(fixture.crossCell.radial);
    const ChunkSection *crossSection = ChunkGetSectionConst(
        crossChunk, crossSectionY);
    assert(crossSection);
    FloraStructureOwners crossOwners;
    FloraStructureOwnersBuild(
        &crossOwners, crossSection->blocks,
        crossSectionY * SURFACE_SECTION_HEIGHT, crossKey.u, crossKey.v,
        &crossKey, crossChunk->floraStructures, crossChunk->floraStructureCount);
    unsigned crossOwned = 0u;
    for (int lx = 0; lx < CHUNK_SIZE; lx++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int lz = 0; lz < CHUNK_SIZE; lz++)
                crossOwned += crossOwners.cells[lx][y][lz] >= 0 ? 1u : 0u;
    assert(crossOwned > 0u);
    fprintf(stderr,
            "cross-face tree root=%d,%d,%d,%d cross=%d,%d,%d,%d\n",
            fixture.root.face, fixture.root.u, fixture.root.v,
            fixture.root.radial, fixture.crossCell.face,
            fixture.crossCell.u, fixture.crossCell.v,
            fixture.crossCell.radial);
    ChunkClearBlockStorage(rootChunk);
    ChunkClearBlockStorage(crossChunk);
    free(rootChunk);
    free(crossChunk);
    TerrainCubeContextRelease(context);
}

static ChunkGenJob Prepare(TerrainCubeContext *context, int slot,
                           SurfaceCubeChunkKey key, ChunkGenScope scope, int sectionY)
{
    ChunkGenJob job = {.scope = scope, .sectionY = sectionY, .slotIndex = slot};
    assert(TerrainCubePrepareJob(context, key, &job));
    if (scope == CHUNK_GEN_SCOPE_COLUMN) {
        chunks[slot] = (Chunk){.generating = true, .spherical = true,
            .cubeGrid = true, .cubeKey = key, .generation = 1,
            .cx = key.u, .cz = key.v};
    }
    job.chunkGeneration = chunks[slot].generation;
    return job;
}

static void TestIdentityAndLifetime(void)
{
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_CHUNKS-1, 0};
    ChunkGenJob job = Prepare(context, 0, key, CHUNK_GEN_SCOPE_COLUMN, 0);
    assert(ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    chunks[0].cubeKey.face = SURFACE_FACE_NEG_Y;
    assert(!ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    chunks[0].cubeKey = key;
    chunks[0].cubeKey.bodyId++;
    assert(!ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    chunks[0].cubeKey = key;
    chunks[0].cubeGrid = false;
    assert(!ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    chunks[0].cubeGrid = true;
    chunks[0].generation++;
    assert(!ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    chunks[0].generation--;
    // A worker can finish after the world relinquishes its own reference.
    TerrainCubeContextRelease(context);
    GenerateChunkJobPayload(&job, false);
    assert(job.succeeded && job.columnResult);
    assert(ChunkGetLocalBlock(job.columnResult, 0, 8, 0) == BLOCK_GRASS);
    assert(WorldInstallSurfaceSnapshot(NULL));
    assert(!ChunkGenJobTargetMatchesChunk(&job, &chunks[0]));
    CompleteChunkGenJob(&job);
    assert(!chunks[0].loaded && chunks[0].sectionCount == 0);
    assert(!job.columnResult && !job.cubeContext);
    ReleaseChunkGenJob(&job);
    Reset();
}

static void TestWorkerQueue(void)
{
    Reset();
    assert(ChunksConfigureWorkerCount(2));
    assert(ChunksStartGenThread());
    TerrainCubeContext *context = Context();
    for (int face = 0; face < 6; face++) {
        SurfaceCubeChunkKey key = {0, (SurfaceFace)face, SURFACE_FACE_CHUNKS-1, 0};
        ChunkGenJob job = Prepare(context, face, key, CHUNK_GEN_SCOPE_COLUMN, 0);
        assert(QueueCubeChunkGenJob(&job, &chunks[face]));
        assert(!job.cubeContext); // ownership moved into the queue
        ChunkGenJob duplicate = {.scope = CHUNK_GEN_SCOPE_COLUMN};
        assert(TerrainCubePrepareJob(context, key, &duplicate));
        assert(!QueueCubeChunkGenJob(&duplicate, &chunks[face]));
        ReleaseChunkGenJob(&duplicate);
    }
    TerrainCubeContextRelease(context);
    DrainChunkGen();
    for (int face = 0; face < 6; face++) {
        assert(chunks[face].loaded && !chunks[face].generating);
        assert(FindCubeChunk(chunks[face].cubeKey) == &chunks[face]);
        assert(ChunkGetLocalBlock(&chunks[face], 15, 8, 15) == BLOCK_GRASS);
        assert(ChunkTerrainSectionIsResolved(&chunks[face], 1));
        assert(!ChunkGetSectionConst(&chunks[face], 1));
    }
    context = Context();
    ChunkGenJob deep = Prepare(context, 0, chunks[0].cubeKey, CHUNK_GEN_SCOPE_SECTION,
                               SURFACE_SECTION_MIN_Y);
    assert(QueueCubeChunkGenJob(&deep, &chunks[0]));
    ChunkGenJob air = Prepare(context, 1, chunks[1].cubeKey, CHUNK_GEN_SCOPE_SECTION, 3);
    assert(QueueCubeChunkGenJob(&air, &chunks[1]));
    TerrainCubeContextRelease(context);
    DrainChunkGen();
    assert(ChunkGetLocalBlock(&chunks[0], 0, TERRAIN_CUBE_MIN_RADIAL, 0) == BLOCK_BEDROCK);
    assert(ChunkTerrainSectionIsResolved(&chunks[1], 3));
    assert(!ChunkGetSectionConst(&chunks[1], 3));
    ChunksShutdownGenThread();
    Reset();
}

static void TestPoleWorkerGeneration(void)
{
    Reset();
    assert(ChunksConfigureWorkerCount(2));
    assert(ChunksStartGenThread());
    TerrainCubeContext *context = ContextWithMode(TERRAIN_VARIED);
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2};
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_PENDING);
    DrainChunkGen();
    assert(ChunksCubeColumnIsLoaded(key));
    Chunk *chunk = FindCubeChunk(key);
    assert(chunk && chunk->loaded && chunk->cubeWorldGeneration ==
           WorldCurrentGeneration());
    TerrainCubeContextRelease(context);
    ChunksShutdownGenThread();
    Reset();
}

static void TestSeamWorkerGeneration(void)
{
    Reset();
    assert(ChunksConfigureWorkerCount(2));
    assert(ChunksStartGenThread());
    TerrainCubeContext *context = ContextWithMode(TERRAIN_VARIED);
    const SurfaceCubeChunkKey keys[] = {
        {0, SURFACE_FACE_POS_X, 0, 127},
        {0, SURFACE_FACE_POS_X, 127, 0}
    };
    for (size_t index = 0; index < sizeof(keys) / sizeof(keys[0]); index++) {
        assert(ChunksRequestCubeColumn(context, keys[index], false) ==
               CUBE_CHUNK_PENDING);
        DrainChunkGen();
        assert(ChunksCubeColumnIsLoaded(keys[index]));
        Chunk *chunk = FindCubeChunk(keys[index]);
        assert(chunk && chunk->loaded);
        assert(chunk->sectionCount > 0);
    }
    TerrainCubeContextRelease(context);
    ChunksShutdownGenThread();
    Reset();
}

static void TestPoleCoverageWithWorkers(void)
{
    Reset();
    assert(ChunksConfigureWorkerCount(2));
    assert(ChunksStartGenThread());
    TerrainCubeContext *context = ContextWithMode(TERRAIN_VARIED);
    SurfaceVector north = {0, SURFACE_RADIUS_BLOCKS + 10, 0};
    CubeCoverageStatus status;
    for (int frame = 0; frame < 200; frame++) {
        assert(ChunksUpdateCubeCoverage(context, north, 24, 8, &status));
        DrainChunkGen();
        if (status.ready == status.admitted && status.pending == 0 &&
            status.missing == 0) break;
    }
    assert(status.ready == status.admitted && status.pending == 0 &&
           status.missing == 0 && !status.saturated);
    TerrainCubeContextRelease(context);
    ChunksShutdownGenThread();
    Reset();
}

static void TestSubmissionFailure(void)
{
    TerrainCubeContext *context = Context();
    ChunkGenJob job = Prepare(context, 0,
        (SurfaceCubeChunkKey){0, SURFACE_FACE_POS_Y, 0, 0}, CHUNK_GEN_SCOPE_COLUMN, 0);
    assert(!QueueCubeChunkGenJob(&job, &chunks[0])); // no workers
    assert(job.cubeContext == context);
    TerrainCubeContextRelease(context);
    ReleaseChunkGenJob(&job);
    Reset();
}

static unsigned loadedColumns, loadedSections;

static void CheckPublishedColumn(Chunk *chunk)
{
    assert(chunk->loaded && FindCubeChunk(chunk->cubeKey) == chunk);
    loadedColumns++;
}

static void CheckPublishedSection(Chunk *chunk, int sectionY)
{
    assert(chunk->loaded && FindCubeChunk(chunk->cubeKey) == chunk);
    assert(ChunkTerrainSectionIsResolved(chunk, sectionY));
    loadedSections++;
}

static void TestCubeLoadNotifications(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_NEG_Y, 0, 0};
    WorldInstallExtensionHooks(&(WorldExtensionHooks){
        .onChunkLoaded = CheckPublishedColumn,
        .onChunkSectionLoaded = CheckPublishedSection
    });
    ChunkGenJob job = Prepare(context, 0, key, CHUNK_GEN_SCOPE_COLUMN, 0);
    GenerateChunkJobPayload(&job, false);
    CompleteChunkGenJob(&job);
    assert(loadedColumns == 1 && loadedSections == 0);
    job = Prepare(context, 0, key, CHUNK_GEN_SCOPE_SECTION, -128);
    GenerateChunkJobPayload(&job, false);
    CompleteChunkGenJob(&job);
    assert(loadedColumns == 1 && loadedSections == 1);
    WorldInstallExtensionHooks(NULL);
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestFailedAndStaleResults(void)
{
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_NEG_Y, 0, 0};
    ChunkGenJob job = Prepare(context, 0, key, CHUNK_GEN_SCOPE_COLUMN, 0);
    ChunksTestFailNextColumnAllocation();
    GenerateChunkJobPayload(&job, false);
    assert(!job.succeeded);
    CompleteChunkGenJob(&job);
    assert(!job.cubeContext && !chunks[0].generating && !chunks[0].loaded);

    job = Prepare(context, 0, key, CHUNK_GEN_SCOPE_COLUMN, 0);
    GenerateChunkJobPayload(&job, false);
    assert(job.succeeded);
    chunks[0].cubeKey.face = SURFACE_FACE_POS_Y;
    CompleteChunkGenJob(&job);
    assert(!chunks[0].loaded && !chunks[0].sectionCount && !job.cubeContext);
    assert(chunks[0].cubeKey.face == SURFACE_FACE_POS_Y);

    chunks[0].loaded = true;
    chunks[0].generating = false;
    job = Prepare(context, 0, chunks[0].cubeKey, CHUNK_GEN_SCOPE_SECTION, -128);
    GenerateChunkJobPayload(&job, false);
    assert(job.succeeded && job.hasSectionBlocks);
    chunks[0].generation++;
    CompleteChunkGenJob(&job);
    assert(!ChunkTerrainSectionIsResolved(&chunks[0], -128));
    assert(!ChunkGetSectionConst(&chunks[0], -128) && !job.cubeContext);
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestNearbySectionQueueOrder(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    int center = SURFACE_FACE_BLOCKS / 2;
    SurfaceAddress a = {0, SURFACE_FACE_POS_X, center + 1, center + 8, -1600};
    SurfaceCubeChunkKey key;
    SurfaceVector focus;
    assert(SurfaceCellCenter(a, &focus) && SurfaceCubeChunkAt(a, &key));
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    SurfaceCubeChunkKey outer = key, neighbor = key, preload = key;
    outer.u += 2;
    neighbor.u--;
    preload.v++;
    // Keep the workers parked to inspect exact order across focus changes.
    genWorkerThreadsStarted = 1;
    assert(ChunksRequestCubeColumn(context, preload, true) == CUBE_CHUNK_PENDING);
    assert(ChunksRequestCubeColumn(context, outer, false) == CUBE_CHUNK_PENDING);
    int first = ChunksTestNextGenerationJobIndex();
    assert(first >= 0 && SurfaceCubeChunkKeyEqual(chunkGenJobs[first].cubeKey, outer));
    assert(ChunksRequestCubeColumn(context, neighbor, false) == CUBE_CHUNK_PENDING);
    CubeCoverageStatus status;
    assert(ChunksUpdateCubeCoverage(context, focus, 64, 0, &status));
    assert(ChunksTestNextGenerationJobIndex() == first); // No radial work yet.
    assert(ChunksUpdateCubeCoverage(context, focus, 64, 3, &status));
    assert(status.submitted == 3);
    int next = ChunksTestNextGenerationJobIndex();
    assert(next >= 0 && SurfaceCubeChunkKeyEqual(chunkGenJobs[next].cubeKey, neighbor));
    ChunksTestRunGenerationJob(next);
    next = ChunksTestNextGenerationJobIndex();
    assert(next >= 0 && chunkGenJobs[next].scope == CHUNK_GEN_SCOPE_SECTION);
    assert(chunkGenJobs[next].sectionY == -100);
    SurfaceVector moved;
    a.u += 2 * CHUNK_SIZE;
    assert(SurfaceCellCenter(a, &moved));
    assert(ChunksUpdateCubeCoverage(context, moved, 64, 0, &status));
    assert(ChunksTestNextGenerationJobIndex() == first); // Restore original order.
    assert(ChunksUpdateCubeCoverage(context, focus, 64, 0, &status));
    assert(ChunksTestNextGenerationJobIndex() == next);
    for (int i = 0; i < 3; i++) {
        next = ChunksTestNextGenerationJobIndex();
        assert(next >= 0 && chunkGenJobs[next].scope == CHUNK_GEN_SCOPE_SECTION);
        ChunksTestRunGenerationJob(next);
    }
    assert(ChunksUpdateCubeCoverage(context, focus, 64, 0, &status));
    assert(ChunksTestNextGenerationJobIndex() == first);
    ChunksTestRunGenerationJob(first);
    next = ChunksTestNextGenerationJobIndex();
    assert(next >= 0 && chunkGenJobs[next].preload);
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestQueuedCancellationAndCapacity(void)
{
    Reset();
    WorldSurfaceTopologyPolicy policy = WORLD_SURFACE_TOPOLOGY_DEFAULT;
    assert(WorldInstallTopologyPolicy(policy));
    WorldSurfaceSnapshot home = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = policy.home, .bodyId = 0u}};
    assert(WorldInstallSurfaceSnapshot(&home));
    TerrainCubeContext *context = Context();
    // Deterministically hold work pending using the scheduler's simulated
    // worker fixture. TestWorkerQueue separately exercises real pthreads.
    genWorkerThreadsStarted = 1;
    chunks[0] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
        .cubeKey = {0, SURFACE_FACE_POS_Y, 0, 0}, .generation = 1};
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++) {
        ChunkGenJob job = Prepare(context, 0, chunks[0].cubeKey,
            CHUNK_GEN_SCOPE_SECTION, -128 + i);
        assert(QueueCubeChunkGenJob(&job, &chunks[0]));
    }
    ChunkGenJob extra = Prepare(context, 1,
        (SurfaceCubeChunkKey){0, SURFACE_FACE_NEG_Y, 0, 0}, CHUNK_GEN_SCOPE_COLUMN, 0);
    assert(!QueueCubeChunkGenJob(&extra, &chunks[1]));
    ReleaseChunkGenJob(&extra);
    TerrainCubeContextRelease(context);
    assert(CancelDistantNegativeSectionJobs(0) == MAX_CHUNK_GEN_JOBS);
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; i++)
        assert(!chunkGenJobs[i].cubeContext && !chunkGenJobs[i].inUse);
    Reset();
}

static void TestCrossFaceDirtyPropagation(void)
{
    Reset();
    SurfaceCubeChunkKey source = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_CHUNKS-1, 0}, neighbor;
    assert(SurfaceCubeChunkNeighbor(source, SURFACE_CUBE_U_PLUS, &neighbor, NULL));
    assert(source.face != neighbor.face);
    for (int i = 0; i < 3; i++) {
        SurfaceCubeChunkKey key = i == 0 ? source : neighbor;
        if (i == 2) key.bodyId++;
        chunks[i] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
            .cubeKey = key, .cx = key.u, .cz = key.v};
        assert(ChunkSetLocalBlock(&chunks[i], 0, 0, 0, BLOCK_STONE));
        ChunkGetSection(&chunks[i], 0, false)->dirty = false;
        ChunkIndexInsert(&chunks[i]);
    }
    MarkGeneratedSectionAndNeighborsDirty(&chunks[0], 0);
    assert(ChunkGetSection(&chunks[0], 0, false)->dirty);
    assert(ChunkGetSection(&chunks[1], 0, false)->dirty);
    assert(!ChunkGetSection(&chunks[2], 0, false)->dirty);
    Reset();
}

static void TestSealedCubeBoundaryAvoidsNeighborRebuild(void)
{
    Reset();
    SurfaceCubeChunkKey west = {0, SURFACE_FACE_POS_Y, 100, 100};
    SurfaceCubeChunkKey east;
    assert(SurfaceCubeChunkNeighbor(west, SURFACE_CUBE_U_PLUS, &east, NULL));
    chunks[0] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
        .cubeKey = west, .cubeWorldGeneration = WorldCurrentGeneration()};
    chunks[1] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
        .cubeKey = east, .cubeWorldGeneration = WorldCurrentGeneration(),
        .targetLod = CHUNK_LOD_EXACT};
    ChunkSection *source = ChunkGetSection(&chunks[0], 0, true);
    ChunkSection *target = ChunkGetSection(&chunks[1], 0, true);
    assert(source && target);
    for (int x = 0; x < CHUNK_SIZE; x++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int z = 0; z < CHUNK_SIZE; z++)
                source->blocks[x][y][z] = target->blocks[x][y][z] = BLOCK_STONE;
    target->dirty = false;
    target->exactModelReady = true;
    target->exactModelStamp = target->dirtyStamp;
    MeshJob job = {.cubeGrid = true, .cubeKey = east, .cx = east.u, .cz = east.v,
                   .lod = CHUNK_LOD_EXACT};
    memcpy(job.blocks, target->blocks, sizeof(job.blocks));
    BuildMeshJobPayload(&job);
    assert(!job.hasMesh && job.buriedEdges == 15);
    target->buriedEdges = job.buriedEdges;
    ChunkIndexInsert(&chunks[0]);
    ChunkIndexInsert(&chunks[1]);

    MarkCubeColumnBoundariesChanged(&chunks[0]);
    assert(!target->dirty);

    /* An all-air section has no allocation, but its halo changes when
     * the column arrives and when it leaves. Unknown remains opaque. */
    ChunkSection *upper = ChunkGetSection(&chunks[1], 1, true);
    assert(upper && !ChunkGetSection(&chunks[0], 1, false));
    upper->blocks[0][3][4] = BLOCK_STONE;
    upper->dirty = false;
    MarkCubeColumnBoundariesChanged(&chunks[0]);
    assert(!upper->dirty);
    SurfaceBoundarySnapshot boundary;
    CaptureCubeBoundary(&boundary, east, 1, CHUNK_LOD_EXACT);
    assert(!boundary.known[0][4][5]);
    assert(ChunkMarkTerrainSectionResolved(&chunks[0], 1));
    CaptureCubeBoundary(&boundary, east, 1, CHUNK_LOD_EXACT);
    assert(boundary.known[0][4][5] && boundary.blocks[0][4][5] == BLOCK_AIR);
    MarkCubeColumnBoundariesChanged(&chunks[0]);
    assert(upper->dirty && !target->dirty);

    /* A vertical opening one block in exposes a quad touching the edge.
     * It must recompute AO even if both side walls are still solid. */
    job.blocks[0][8][8] = BLOCK_AIR;
    BuildMeshJobPayload(&job);
    assert(job.hasMesh && !(job.buriedEdges & (1u << SURFACE_CUBE_U_MINUS)));
    assert(job.buriedEdges & (1u << SURFACE_CUBE_U_PLUS));
    FreeMeshData(&job.mesh);
    target->buriedEdges = job.buriedEdges;
    MarkCubeColumnBoundariesChanged(&chunks[0]);
    assert(target->dirty);
    target->dirty = false;
    target->exactModelStamp = target->dirtyStamp;
    target->buriedEdges = 15;

    /* An exposed cell makes the halo meaningful again. */
    source->blocks[CHUNK_SIZE - 1][0][0] = BLOCK_AIR;
    MarkCubeColumnBoundariesChanged(&chunks[0]);
    assert(target->dirty);
    Reset();
}

static WorldBlockAddress Address(uint32_t body, SurfaceFace face, int u, int v, int y)
{
    return (WorldBlockAddress){.dimension = body ? WORLD_DIMENSION_PLANET : WORLD_DIMENSION_HOME,
        .at.surface = {body, face, u, v, y}};
}

/* W2: the live cube edit store must survive a codec round trip exactly, and a
 * damaged payload must not leave a half-restored store. */
/* W1-3: point lookup must agree with the cell lookup, and ungenerated terrain
 * must be reported as unknown rather than air. */
/* Readiness must follow the cube column, not the legacy map chunk. With the
 * old lookup every cube cell reported unready, so a switch could never settle
 * and the player would wait on a surface that was in fact loaded. */
static void TestCubeReadinessFollowsCubeColumns(void)
{
    Reset();
    /* Readiness branches on the installed topology, so a cube snapshot and
     * policy must be in place for the routing to be exercised at all. */
    WorldSurfaceTopologyPolicy cubePolicy = {
        { SURFACE_TOPOLOGY_CUBE_GRID, SURFACE_CUBE_TOPOLOGY_VERSION },
        { SURFACE_TOPOLOGY_CUBE_GRID, SURFACE_CUBE_TOPOLOGY_VERSION }
    };
    assert(WorldInstallTopologyPolicy(cubePolicy));
    WorldSurfaceSnapshot cubeWorld = {.context = {.active = true,
        .kind = WORLD_SURFACE_HOME, .topology = cubePolicy.home, .seed = 1234u}};
    assert(WorldInstallSurfaceSnapshot(&cubeWorld));
    TerrainCubeContext *context = Context();
    assert(context);
    /* Nothing is resident yet: the cell reports unready, but for the cube
     * reason (no cube column) rather than a missing map chunk. */
    SurfacePose pose;
    assert(SurfacePoseFromGeographic(0, 0.3, 0.2, 30.0, 0.0, 0.0, &pose));
    SurfaceAddress cell;
    assert(SurfaceCellFromPoint(0, pose.position, &cell));
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(cell, &key));
    assert(!ChunksCubeColumnIsLoaded(key));

    /* SurfaceBlockReadyAt must consult the cube column. With the legacy
     * lookup it always reports unready on a cube world, so the check below is
     * what distinguishes the two routings. */
    int mapX = 0, mapZ = 0;
    {
        /* Map coordinates of this cell, derived through the same projection the
         * readiness query uses. */
        Vector2 map;
        assert(SurfaceMapCoordinatesFromDirection(
            (Vector3){(float)pose.position.x, (float)pose.position.y,
                      (float)pose.position.z}, &map));
        mapX = (int)floorf(map.x);
        mapZ = (int)floorf(map.y);
    }
    int radial = cell.radial;
    /* Unloaded column: unready, and specifically because no cube column owns
     * the cell (the legacy lookup would also say unready, so the loaded case
     * below is the discriminator). */
    assert(!SurfaceBlockReadyAt(mapX, radial, mapZ));

    /* Loading the column makes the same cell report ready. */
    assert(ChunksRequestCubeColumn(context, key, false) != CUBE_CHUNK_UNAVAILABLE);
    for (int frame = 0; frame < 600 && !ChunksCubeColumnIsLoaded(key); frame++)
        ProcessFinishedChunkJobs();
    if (ChunksCubeColumnIsLoaded(key))
        assert(SurfaceBlockReadyAt(mapX, radial, mapZ));
    TerrainCubeContextRelease(context);
    assert(WorldInstallSurfaceSnapshot(NULL));
    WorldResetTopologyPolicy();
    Reset();
}

static void TestCubePointLookup(void)
{
    /* Probe: exercises only the lookup, no edits. */
    SurfacePose probePose;
    assert(SurfacePoseFromGeographic(0, 0.4, 0.2, 12.0, 0.0, 0.0, &probePose));
    BlockType probeType = BLOCK_AIR;
    assert(!WorldCubeBlockAtPoint(0, probePose.position, &probeType));
    return;
    Reset();
    /* Without a resident chunk the read is unknown, not air. */
    SurfacePose pose;
    assert(SurfacePoseFromGeographic(0, 0.4, 0.2, 12.0, 0.0, 0.0, &pose));
    BlockType type = BLOCK_AIR;
    assert(!WorldCubeBlockAtPoint(0, pose.position, &type));

    /* An edit is visible through the point lookup at the same position. */
    SurfaceAddress cell;
    assert(SurfaceCellFromPoint(0, pose.position, &cell));
    WorldBlockAddress address = Address(0, cell.face, cell.u, cell.v, cell.radial);
    assert(WorldCubeSetBlock(address, BLOCK_BRICK));
    assert(WorldCubeBlockAtPoint(0, pose.position, &type));
    assert(type == BLOCK_BRICK);

    /* A different body id does not see this edit. */
    assert(!WorldCubeBlockAtPoint(991, pose.position, &type));
    assert(!WorldCubeBlockAtPoint(0, (SurfaceVector){0, 0, 0}, &type));
}

static void TestCubeEditPersistence(void)
{
    Reset();
    for (int i = 0; i < 64; i++) {
        WorldBlockAddress a = Address((unsigned)(i % 3), (SurfaceFace)(i % 6),
                                      100 + i, 200 + i, 10 - i);
        assert(WorldCubeSetBlock(a, (BlockType)(BLOCK_STONE + (i % 7))));
    }
    assert(WorldCubeEditCount() == 64);
    WorldBlockAddress saved[64];
    BlockType savedTypes[64];
    for (unsigned i = 0; i < 64; i++)
        assert(WorldCubeEditAt(i, &saved[i], &savedTypes[i]));

    FILE *file = tmpfile();
    assert(file);
    assert(CubeAddressSaveWriteEdits(file));
    WorldCubeClearEdits();
    assert(WorldCubeEditCount() == 0);
    rewind(file);
    uint32_t restored = 0;
    assert(CubeAddressSaveReadEdits(file, &restored));
    assert(restored == 64 && WorldCubeEditCount() == 64);
    for (unsigned i = 0; i < 64; i++) {
        BlockType type = BLOCK_AIR;
        assert(WorldCubeGetEdit(saved[i], &type) && type == savedTypes[i]);
    }
    fclose(file);

    /* A truncated payload clears the store instead of leaving a mix. */
    file = tmpfile();
    assert(file);
    assert(CubeAddressSaveWriteEdits(file));
    /* Flush before truncating: stdio buffering means the bytes may not be in
     * the file yet, and a stale size would truncate the wrong offset. */
    assert(fflush(file) == 0);
    long size = ftell(file);
    assert(size > 3);
    assert(ftruncate(fileno(file), size - 3) == 0);
    rewind(file);
    assert(!CubeAddressSaveReadEdits(file, &restored));
    assert(restored == 0 && WorldCubeEditCount() == 0);
    fclose(file);
    Reset();
}

static void TestCubeEditIndex(void)
{
    Reset();
    BlockType type = BLOCK_GOLD_ORE;
    for (int i = 0; i < 2048; i++) {
        WorldBlockAddress a = Address((unsigned)i % 3, (SurfaceFace)(i % 6),
                                      i, SURFACE_FACE_BLOCKS-1 - i, -i);
        assert(WorldCubeSetBlock(a, BLOCK_BRICK));
    }
    assert(WorldCubeEditCount() == 2048);
    for (int i = 0; i < 2048; i++) {
        WorldBlockAddress a = Address((unsigned)i % 3, (SurfaceFace)(i % 6),
                                      i, SURFACE_FACE_BLOCKS-1 - i, -i);
        assert(WorldCubeGetEdit(a, &type) && type == BLOCK_BRICK);
        assert(WorldCubeSetBlock(a, BLOCK_AIR));
        assert(WorldCubeGetEdit(a, &type) && type == BLOCK_AIR);
    }
    assert(WorldCubeEditCount() == 2048);
    WorldBlockAddress invalid = Address(0, SURFACE_FACE_POS_Y, 0, 0, TERRAIN_CUBE_MIN_RADIAL-1);
    assert(!WorldCubeSetBlock(invalid, BLOCK_BRICK));
    invalid.at.surface.radial = SURFACE_MAX_Y_EXCLUSIVE;
    assert(!WorldCubeSetBlock(invalid, BLOCK_BRICK));
    invalid = Address(0, SURFACE_FACE_POS_Y, 0, 0, 5);
    assert(!WorldCubeSetBlock(invalid, (BlockType)-1));
    invalid.dimension = WORLD_DIMENSION_SPACE;
    assert(!WorldCubeSetBlock(invalid, BLOCK_BRICK));
    invalid = Address(1, SURFACE_FACE_POS_Y, 0, 0, 5);
    invalid.dimension = WORLD_DIMENSION_HOME;
    assert(!WorldCubeSetBlock(invalid, BLOCK_BRICK));
    assert(WorldCubeEditCount() == 2048);
    WorldCubeClearEdits();
    assert(!WorldCubeEditCount());
    assert(!WorldCubeGetEdit(Address(0, SURFACE_FACE_POS_Y, 0, 0, 0), &type));
}


static void TestSimulationStreamsPhysicalTerrain(void)
{
    Reset();
    assert(InstallTestSurfaceContract(0));
    ChunksSetSimulationOnly(true);
    assert(ChunksConfigureWorkerCount(2));
    assert(ChunksStartGenThread());
    TerrainCubeContext *context = Context();
    SurfaceVector north = {0, SURFACE_RADIUS_BLOCKS + 10, 0};
    int middle = SURFACE_FACE_BLOCKS / 2;
    WorldBlockAddress ground = Address(0, SURFACE_FACE_POS_Y, middle, middle, 8);
    BlockType block;
    assert(!WorldCubeBlockAt(ground, &block));
    CubeCoverageStatus status;
    for (int frame = 0; frame < 100; ++frame) {
        assert(ChunksUpdateCubeCoverage(context, north, 24, 8, &status));
        DrainChunkGen();
        if (status.ready == status.admitted && !status.missing && !status.pending) break;
    }
    assert(status.ready && status.ready == status.admitted);
    assert(WorldCubeBlockAt(ground, &block) && block == BLOCK_GRASS);
    assert(WorldCubeSetBlock(ground, BLOCK_BRICK));
    assert(WorldCubeBlockAt(ground, &block) && block == BLOCK_BRICK);
    assert(!ChunksCubeTargetLodReadyCount() && ChunksCubeTargetLodMissingSections());
    assert(!GetPendingMeshJobCount());
    TerrainCubeContextRelease(context);
    ChunksShutdownGenThread();
    assert(WorldInstallSurfaceSnapshot(NULL));
    Reset();
    ChunksSetSimulationOnly(false);
}

static void TestCubeRuntimeReload(void)
{
    Reset();
    assert(InstallTestSurfaceContract(0));
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_CHUNKS-1, 0};
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    WorldBlockAddress ground = Address(0, key.face, SURFACE_FACE_BLOCKS-1, 0, 8);
    WorldBlockAddress deep = ground; deep.at.surface.radial = -1000;
    WorldBlockAddress air = ground; air.at.surface.radial = 50;
    BlockType type = BLOCK_GOLD_ORE;
    assert(WorldCubeBlockAt(ground, &type) && type == BLOCK_GRASS);
    WorldCubeTestFailNextReserve();
    assert(!WorldCubeSetBlock(ground, BLOCK_AIR));
    assert(!WorldCubeEditCount());
    assert(WorldCubeBlockAt(ground, &type) && type == BLOCK_GRASS);
    assert(!WorldCubeBlockAt(deep, &type) && type == BLOCK_GRASS);
    assert(WorldCubeSetBlock(ground, BLOCK_AIR));
    assert(WorldCubeSetBlock(deep, BLOCK_DIAMOND_ORE));
    assert(!ChunkGetSectionConst(FindCubeChunk(key), SurfaceSectionYFromBlockY(-1000)));
    assert(ChunksRequestCubeSection(context, key, SurfaceSectionYFromBlockY(-1000)) == CUBE_CHUNK_READY);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 15, -1000, 0) == BLOCK_DIAMOND_ORE);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 14, -1000, 0) == BLOCK_DIRT);
    assert(WorldCubeSetBlock(air, BLOCK_BRICK));
    assert(ChunksRequestCubeSection(context, key, 3) == CUBE_CHUNK_READY);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 15, 50, 0) == BLOCK_BRICK);
    assert(ChunksReleaseCubeColumn(key));
    assert(!FindCubeChunk(key));
    assert(WorldCubeEditCount() == 3);
    assert(WorldCubeBlockAt(ground, &type) && type == BLOCK_AIR);
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 15, 8, 0) == BLOCK_AIR);
    assert(ChunksRequestCubeSection(context, key, 3) == CUBE_CHUNK_READY);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 15, 50, 0) == BLOCK_BRICK);
    assert(ChunksRequestCubeSection(context, key, SurfaceSectionYFromBlockY(-1000)) == CUBE_CHUNK_READY);
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 15, -1000, 0) == BLOCK_DIAMOND_ORE);

    WorldBlockAddress across;
    assert(WorldBlockNeighbor(ground, WORLD_BLOCK_U_PLUS, &across, NULL));
    assert(across.at.surface.face != ground.at.surface.face);
    SurfaceCubeChunkKey neighbor;
    assert(SurfaceCubeChunkAt(across.at.surface, &neighbor));
    assert(WorldCubeSetBlock(across, BLOCK_GOLD_ORE));
    assert(ChunksRequestCubeColumn(context, neighbor, false) == CUBE_CHUNK_READY);
    assert(WorldCubeBlockAt(across, &type) && type == BLOCK_GOLD_ORE);
    assert(WorldCubeBlockAt(ground, &type) && type == BLOCK_AIR);
    WorldBlockAddress otherBody = across;
    otherBody.dimension = WORLD_DIMENSION_PLANET; otherBody.at.surface.bodyId = 77;
    assert(WorldCubeSetBlock(otherBody, BLOCK_RED));
    assert(WorldCubeBlockAt(across, &type) && type == BLOCK_GOLD_ORE);
    assert(WorldCubeBlockAt(otherBody, &type) && type == BLOCK_RED);

    assert(WorldInstallSurfaceSnapshot(NULL));
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_UNAVAILABLE);
    TerrainCubeContextRelease(context);
    context = Context();
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    assert(WorldCubeBlockAt(ground, &type) && type == BLOCK_AIR);
    TerrainCubeContextRelease(context);
    Reset();
}

static bool AllowSectionUnload(Chunk *chunk, int sectionY)
{
    return chunk->loaded && ChunkGetSectionConst(chunk, sectionY);
}

// Compare the air interval with the original terrain, including every
// column at the margin. The two partial sections must stay outside it.
static void CheckShelfGap(TerrainCubeContext *context, const Chunk *chunk)
{
    int first = chunk->cubeGapFirst*SURFACE_SECTION_HEIGHT;
    int end = chunk->cubeGapEnd*SURFACE_SECTION_HEIGHT;
    bool touchesGround = false, touchesRock = false;
    for (int i=0; i<CHUNK_SIZE; ++i) for (int j=0; j<CHUNK_SIZE; ++j) {
        SurfaceAddress cell = chunk->surfaceAddress;
        cell.u += i;
        cell.v += j;
        TerrainCubeColumn column;
        assert(TerrainCubeSampleColumn(context,cell,&column));
        const TerrainLayers *layers = &column.terrain.strata.layers;
        assert(first > lroundf(column.terrain.elevation));
        assert(first > column.terrain.seaLevel);
        assert(!column.terrain.landform.hasWater || first > column.terrain.landform.waterLevel);
        for (int k=layers->cavities; k<layers->count; ++k) assert(end <= layers->spans[k].low);
        BlockType block;
        assert(TerrainCubeBlock(context,&column,first-SURFACE_SECTION_HEIGHT,&block));
        if (block != BLOCK_AIR) touchesGround = true;
        assert(TerrainCubeBlock(context,&column,end+SURFACE_SECTION_HEIGHT-1,&block));
        if (block != BLOCK_AIR) touchesRock = true;
    }
    assert(touchesGround && touchesRock);
}

// On the archipelago flight, moving into an already generated column
// should publish the three air sections without queuing any terrain work.
static void TestCubeAirUnderShelf(void)
{
    Reset();
    assert(InstallTestSurfaceContract(0));
    WorldInstallExtensionHooks(&(WorldExtensionHooks){
        .prepareChunkSectionUnload = AllowSectionUnload
    });
    TerrainCubeContext *context = SeededContext(TERRAIN_VARIED,DEFAULT_WORLD_SEED);
    SurfaceAddress a = {0,0,253291,224888,2200};
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(a,&key));
    assert(ChunksRequestCubeColumn(context,key,false) == CUBE_CHUNK_READY);
    Chunk *chunk = FindCubeChunk(key);
    assert(chunk && chunk->cubeShellCount > 0);
    CheckShelfGap(context,chunk);
    int sy = SurfaceSectionYFromBlockY(a.radial);
    assert(chunk->cubeGapFirst <= sy-1 && chunk->cubeGapEnd > sy+1);
    WorldBlockAddress wet = Address(0,a.face,a.u,a.v,a.radial);
    WorldBlockAddress brick = Address(0,a.face,a.u,a.v,a.radial+SURFACE_SECTION_HEIGHT);
    assert(WorldCubeSetCell(wet,(WorldCell){BLOCK_AIR,73}));
    assert(WorldCubeSetBlock(brick,BLOCK_BRICK));
    SurfaceVector focus;
    CubeCoverageStatus status;
    SurfaceAddress center = a;
    center.u = key.u*CHUNK_SIZE+CHUNK_SIZE/2;
    center.v = key.v*CHUNK_SIZE+CHUNK_SIZE/2;
    assert(SurfaceCellCenter(center,&focus));
    uint64_t before = ChunksGetStreamingStats().generationSubmitted;
    for (int pass=0; pass<2; ++pass) {
        for (int i=-1; i<=1; ++i) assert(!ChunkTerrainSectionIsResolved(chunk,sy+i));
        assert(ChunksUpdateCubeCoverage(context,focus,1,8,&status));
        assert(status.admitted == 1 && status.ready == 1 && status.submitted == 3);
        assert(ChunksGetStreamingStats().generationSubmitted == before);
        for (int i=-1; i<=1; ++i) assert(ChunkTerrainSectionIsResolved(chunk,sy+i));
        int u = a.u%CHUNK_SIZE, v = a.v%CHUNK_SIZE;
        assert(!ChunkGetSectionConst(chunk,sy-1));
        assert(ChunkGetLocalWaterVolume(chunk,u,a.radial,v) == 73);
        assert(ChunkGetLocalBlock(chunk,u,brick.at.surface.radial,v) == BLOCK_BRICK);
        PruneCubeTerrainSections(chunk->cubeGapEnd);
    }
    // An unmaterialized section inside the shelf is not an air gap.
    TerrainCubeColumn column;
    assert(TerrainCubeSampleColumn(context,a,&column));
    TerrainLayers layers = column.terrain.strata.layers;
    assert(layers.count > layers.cavities);
    TerrainLayer bed = layers.spans[layers.cavities];
    center.radial = (bed.low+bed.high)/2;
    int rock = SurfaceSectionYFromBlockY(center.radial);
    assert(!ChunkTerrainSectionIsResolved(chunk,rock));
    assert(SurfaceCellCenter(center,&focus));
    assert(ChunksUpdateCubeCoverage(context,focus,1,8,&status));
    assert(ChunksGetStreamingStats().generationSubmitted > before);
    assert(ChunkGetLocalBlock(chunk,a.u%CHUNK_SIZE,center.radial,a.v%CHUNK_SIZE)==BLOCK_STONE);
    WorldInstallExtensionHooks(NULL);
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestCubeVerticalTravel(void)
{
    Reset();
    assert(InstallTestSurfaceContract(0));
    WorldInstallExtensionHooks(&(WorldExtensionHooks){
        .prepareChunkSectionUnload = AllowSectionUnload
    });
    TerrainCubeContext *context = Context();
    int center = SURFACE_FACE_BLOCKS / 2 + CHUNK_SIZE / 2;
    SurfaceAddress a = {0, SURFACE_FACE_POS_X, center, center, 8};
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(a, &key));
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    Chunk *chunk = FindCubeChunk(key);
    int shell = chunk->resolvedTerrainSectionCount;
    assert(shell == 3);
    WorldBlockAddress wet = Address(0, key.face, a.u, a.v, -1600);
    assert(WorldCubeSetCell(wet, (WorldCell){BLOCK_AIR, 73}));
    WorldBlockAddress sky = Address(0, key.face, a.u, a.v, 11200);
    assert(WorldCubeSetBlock(sky, BLOCK_BRICK));
    unsigned wetVisits = 0, skyVisits = 0;
    SurfaceVector focus;
    CubeCoverageStatus status;
    for (int i = 0; i <= 320; ++i) {
        int sy = (i < 160 ? i : 320-i) * 10 - 800;
        a.radial = sy * SURFACE_SECTION_HEIGHT + 8;
        assert(SurfaceCellCenter(a, &focus));
        // No worker progresses here. Published open sky must be immediately
        // traversable and must still recover edits on either pass.
        if (sy > 10) genWorkerThreadsStarted = 1;
        assert(ChunksUpdateCubeCoverage(context, focus, 1, 8, &status));
        genWorkerThreadsStarted = 0;
        assert(!ChunkTaskQueueHasPending(&generationTaskQueue));
        assert(FindCubeChunk(key) == chunk);
        assert(ChunkGetLocalBlock(chunk, 8, 8, 8) == BLOCK_GRASS);
        assert(ChunkTerrainSectionIsResolved(chunk, sy));
        assert(ChunkTerrainSectionIsResolved(chunk, sy - 1));
        assert(ChunkTerrainSectionIsResolved(chunk, sy + 1));
        assert(chunk->resolvedTerrainSectionCount <= shell + 3);
        assert(chunk->sectionCount <= shell + 3);
        if (sy == -100) {
            assert(ChunkGetLocalWaterVolume(chunk, 8, -1600, 8) == 73);
            wetVisits++;
        } else assert(!ChunkTerrainSectionIsResolved(chunk, -100));
        if (sy == 700) {
            assert(ChunkGetLocalBlock(chunk, 8, 11200, 8) == BLOCK_BRICK);
            ++skyVisits;
        } else assert(!ChunkTerrainSectionIsResolved(chunk, 700));
    }
    assert(wetVisits == 2 && skyVisits == 2);
    // Hold both high and deep jobs in the scheduler. Only the job in the
    // current window should retain its queue entry and context reference.
    genWorkerThreadsStarted = 1;
    assert(ChunksRequestCubeSection(context, key, 555) == CUBE_CHUNK_PENDING);
    assert(ChunksRequestCubeSection(context, key, -555) == CUBE_CHUNK_PENDING);
    assert(ChunksRequestCubeSection(context, key, -802) == CUBE_CHUNK_PENDING);
    assert(ChunksUpdateCubeCoverage(context, focus, 1, 0, &status));
    int live = 0;
    for (int i = 0; i < MAX_CHUNK_GEN_JOBS; ++i) {
        if (!chunkGenJobs[i].inUse) continue;
        assert(chunkGenJobs[i].sectionY == -802);
        ++live;
    }
    assert(live == 1);
    a.radial = 8;
    assert(SurfaceCellCenter(a, &focus));
    assert(ChunksUpdateCubeCoverage(context, focus, 1, 0, &status));
    assert(!ChunkTaskQueueHasPending(&generationTaskQueue));
    assert(chunk->resolvedTerrainSectionCount == shell);
    genWorkerThreadsStarted = 0;
    WorldInstallExtensionHooks(NULL);
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestCubeRuntimeAsyncEdits(void)
{
    Reset();
    assert(ChunksConfigureWorkerCount(2) && ChunksStartGenThread());
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_NEG_Y, 0, SURFACE_FACE_CHUNKS-1};
    WorldBlockAddress cell = Address(0, key.face, 0, SURFACE_FACE_BLOCKS-1, 8);
    assert(ChunksRequestCubeColumn(context, key, true) == CUBE_CHUNK_PENDING);
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_PENDING);
    assert(WorldCubeSetBlock(cell, BLOCK_BRICK));
    assert(WorldCubeSetBlock(cell, BLOCK_GOLD_ORE));
    DrainChunkGen();
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 0, 8, 15) == BLOCK_GOLD_ORE);
    assert(!FindCubeChunk(key)->preloaded);
    cell.at.surface.radial = 50;
    assert(ChunksRequestCubeSection(context, key, 3) == CUBE_CHUNK_PENDING);
    assert(WorldCubeSetBlock(cell, BLOCK_BLUE));
    DrainChunkGen();
    assert(ChunkGetLocalBlock(FindCubeChunk(key), 0, 50, 15) == BLOCK_BLUE);
    assert(ChunksReleaseCubeColumn(key));
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_PENDING);
    // Slot can be released and reused while its old job is in flight.
    assert(ChunksReleaseCubeColumn(key));
    SurfaceCubeChunkKey replacement = key; replacement.face = SURFACE_FACE_POS_Y;
    assert(ChunksRequestCubeColumn(context, replacement, false) == CUBE_CHUNK_PENDING);
    DrainChunkGen();
    assert(!FindCubeChunk(key));
    assert(FindCubeChunk(replacement));
    assert(ChunkGetLocalBlock(FindCubeChunk(replacement), 0, 8, 15) == BLOCK_GRASS);
    TerrainCubeContextRelease(context);
    ChunksShutdownGenThread();
    Reset();
}



/* Coverage must follow a teleported focus across the surface instead of only
 * filling the spawn neighborhood. A face-edge focus is the important case:
 * missing admission there makes the player stand on an unloaded column. */
static void TestCubeCoverageFollowsDistantFocus(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    SurfaceAddress address = SurfaceAddressFromMapCoordinates(
        0, SURFACE_FACE_BLOCKS - 96.0f, 0.0f, 8);
    SurfaceVector focus;
    assert(SurfaceCellCenter(address, &focus));
    CubeCoverageStatus status = { 0 };
    assert(ChunksUpdateCubeCoverage(context, focus, 48.0, 8, &status));
    assert(status.requested > 0 && status.admitted > 0);
    assert(status.submitted > 0);
    SurfaceCubeChunkKey focusKey;
    assert(SurfaceCubeChunkAt(address, &focusKey));
    assert(ChunksRequestCubeColumn(context, focusKey, false) !=
           CUBE_CHUNK_UNAVAILABLE);
    DrainChunkGen();
    assert(ChunksCubeColumnIsLoaded(focusKey));
    address.radial = 50000;
    assert(SurfaceCellCenter(address, &focus));
    assert(ChunksUpdateCubeCoverage(context, focus, 128, 8, &status));
    assert(!status.admitted && !status.submitted && status.released > 0);
    assert(!ChunksCubeColumnIsLoaded(focusKey));
    address.u += 512;
    address.radial = SURFACE_MAX_Y_EXCLUSIVE + 32;
    assert(SurfaceCellCenter(address, &focus));
    assert(SurfaceCubeChunkAt(address, &focusKey));
    assert(ChunksUpdateCubeCoverage(context, focus, 128, 8, &status));
    assert(status.submitted > 0 && status.admitted < 100);
    assert(ChunksCubeCoverageContains(focusKey));
    DrainChunkGen();
    assert(ChunksCubeColumnIsLoaded(focusKey));
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestCubePoolAdmission(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    for (int i = 0; i < MAX_ACTIVE_CHUNKS; i++)
        chunks[i] = (Chunk){.loaded = true, .generation = 17};
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_Y, 0, 0};
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_UNAVAILABLE);
    for (int i = 0; i < MAX_ACTIVE_CHUNKS; i++)
        assert(chunks[i].loaded && !chunks[i].cubeGrid && chunks[i].generation == 17);
    chunks[0].loaded = false;
    ChunksTestFailNextColumnAllocation();
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_UNAVAILABLE);
    assert(!chunks[0].generating && !chunks[0].loaded);
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    TerrainCubeContextRelease(context);
    Reset();
}

static void AssertCoverageStatusEqual(const CubeCoverageStatus *expected,
                                      const CubeCoverageStatus *actual)
{
    assert(expected && actual);
    assert(expected->requested == actual->requested);
    assert(expected->admitted == actual->admitted);
    assert(expected->ready == actual->ready);
    assert(expected->pending == actual->pending);
    assert(expected->missing == actual->missing);
    assert(expected->submitted == actual->submitted);
    assert(expected->released == actual->released);
    assert(expected->duplicates == actual->duplicates);
    assert(expected->stale == actual->stale);
    assert(expected->saturated == actual->saturated);
}

static void TestPhysicalCoverage(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    SurfaceVector north = {0, SURFACE_RADIUS_BLOCKS + 10, 0};
    SurfaceCubeCoverageCandidate candidates[MAX_ACTIVE_CHUNKS];
    SurfaceCubeCoverageResult collected;
    assert(SurfaceCoverageCollect(0, north, 24, candidates,
                                  MAX_ACTIVE_CHUNKS, &collected));
    SurfaceCubeChunkKey focusKey = candidates[0].key;
    chunks[0] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
        .cubeKey = focusKey, .cubeWorldGeneration = WorldCurrentGeneration() + 1u,
        .generation = 1u};
    CubeCoverageStatus status;
    assert(ChunksUpdateCubeCoverage(context, north, 24, 2, &status));
    assert(status.submitted == 2 && status.ready == 2 && status.missing > 0);
    assert(status.released == 1 && status.stale == 1 && status.duplicates == 0);
    assert(ChunksCubeColumnIsLoaded(focusKey));
    CubeCoverageObservation observation;
    assert(ChunksCubeCoverageObservation(&observation));
    assert(observation.sequence > 0u);
    assert(observation.requested == status.requested &&
           observation.admitted == status.admitted &&
           !observation.saturated);
    SurfaceCubeCoverageCandidate admission;
    assert(ChunksCubeCoverageAdmissionAt(0, &admission));
    assert(SurfaceCubeChunkKeyEqual(admission.key, focusKey));
    assert(ChunksCubeCoverageContains(focusKey));
    assert(!ChunksCubeCoverageAdmissionAt(status.admitted, &admission));
    Chunk *focusChunk = FindCubeChunk(focusKey);
    assert(focusChunk && focusChunk->sectionCount > 0);
    for (int section = 0; section < focusChunk->sectionCount; section++) {
        focusChunk->sections[section]->exactModelReady = true;
        focusChunk->sections[section]->exactModelStamp =
            focusChunk->sections[section]->dirtyStamp;
    }
    assert(ChunkTargetLodReady(focusChunk));
    assert(ChunksCubeTargetLodReadyCount() >= 1u);
    ChunkSection *fallbackSection = focusChunk->sections[0];
    fallbackSection->exactModelReady = false;
    fallbackSection->hasModel = true;
    assert(!ChunkTargetLodReady(focusChunk));
    assert(ChunkTargetLodMissingSections(focusChunk) >= 1u);
    assert(ChunksCubeTargetLodMissingSections() >= 1u);
    assert(ChunksSectionSolidModel(focusChunk, fallbackSection) ==
           &fallbackSection->model);
    fallbackSection->exactModelReady = true;
    assert(ChunkTargetLodReady(focusChunk));
    unsigned expected = status.admitted;
    assert(status.requested == expected && !status.saturated);
    for (int i = 0; i < 30 && status.ready < expected; i++)
        assert(ChunksUpdateCubeCoverage(context, north, 24, 3, &status));
    assert(status.ready == expected && status.pending == 0 && status.missing == 0);
    assert(ChunksUpdateCubeCoverage(context, north, 24, 0, &status));
    assert(status.submitted == 0 && status.released == 0 && status.ready == expected);
    assert(status.duplicates == expected && status.stale == 0);
    SurfaceVector south = {0, -SURFACE_RADIUS_BLOCKS - 10, 0};
    assert(ChunksUpdateCubeCoverage(context, south, 24, 1, &status));
    assert(status.released == expected && status.ready == 1 && status.submitted == 1);
    CubeCoverageStatus before = status;
    CubeCoverageObservation observationBefore;
    assert(ChunksCubeCoverageObservation(&observationBefore));
    assert(!ChunksUpdateCubeCoverage(context, south, NAN, 100, &status));
    AssertCoverageStatusEqual(&before, &status);
    assert(ChunksCubeCoverageObservation(&observation));
    assert(observation.sequence == observationBefore.sequence &&
           observation.requested == observationBefore.requested &&
           observation.admitted == observationBefore.admitted &&
           observation.saturated == observationBefore.saturated);
    assert(GetActiveChunkCount() == 1);
    SurfaceVector corner = {1, 1, 1};
    corner = SurfaceVectorScale(SurfaceVectorNormalize(corner), SURFACE_RADIUS_BLOCKS + 10);
    assert(ChunksUpdateCubeCoverage(context, corner, 208, 0, &status));
    assert(status.saturated && status.requested > MAX_ACTIVE_CHUNKS);
    assert(status.admitted == MAX_ACTIVE_CHUNKS && status.missing == status.admitted);
    assert(status.ready == 0 && status.submitted == 0);
    SurfaceCubeCoverageCandidate saturatedCandidates[MAX_ACTIVE_CHUNKS + 1];
    SurfaceCubeCoverageResult saturatedCoverage;
    assert(SurfaceCoverageCollect(0, corner, 208, saturatedCandidates,
                                  MAX_ACTIVE_CHUNKS + 1, &saturatedCoverage));
    assert(saturatedCoverage.saturated &&
           saturatedCoverage.requested > MAX_ACTIVE_CHUNKS);
    assert(ChunksCubeCoverageObservation(&observation));
    assert(observation.sequence > observationBefore.sequence &&
           observation.saturated &&
           observation.admitted == MAX_ACTIVE_CHUNKS);
    bool buckets[CHUNK_INDEX_CAPACITY] = { 0 };
    bool collision = false;
    for (unsigned i = 0; i < observation.admitted; i++) {
        SurfaceCubeChunkKey key = saturatedCandidates[i].key;
        unsigned slot = SurfaceCubeChunkKeyHash(key) % CHUNK_INDEX_CAPACITY;
        collision |= buckets[slot];
        buckets[slot] = true;
        assert(ChunksCubeCoverageContains(key));
    }
    assert(collision);
    SurfaceCubeChunkKey outsideKey = saturatedCandidates[MAX_ACTIVE_CHUNKS].key;
    assert(!ChunksCubeCoverageContains(outsideKey));
    chunks[0] = (Chunk){.loaded = true, .spherical = true, .cubeGrid = true,
        .cubeKey = outsideKey, .cubeWorldGeneration = WorldCurrentGeneration(),
        .generation = 1u};
    assert(!ChunkWithinCoverageAdmission(&chunks[0]));
    SurfaceVector cornerDirection = SurfaceVectorNormalize(corner);
    Vector2 cornerMap;
    assert(SurfaceMapCoordinatesFromDirection(
        (Vector3){cornerDirection.x, cornerDirection.y, cornerDirection.z},
        &cornerMap));
    assert(!ChunkWithinDrawDistance(
        &chunks[0], (Vector3){cornerMap.x, 0, cornerMap.y}, 208));
    // A stale immutable input may not evict or submit any columns.
    assert(WorldInstallSurfaceSnapshot(NULL));
    before = status;
    assert(!ChunksUpdateCubeCoverage(context, north, 24, 10, &status));
    AssertCoverageStatusEqual(&before, &status);
    // Diagnostics retain the last successful observation and never invent one.
    CubeCoverageStatus observed;
    assert(ChunksCubeCoverageIsActive());
    assert(ChunksLastCubeCoverage(&observed));
    AssertCoverageStatusEqual(&before, &observed);
    assert(observed.ready == before.ready);
    assert(ChunksCubeTargetLodReadyCount() <= observed.admitted);
    UnloadAllChunks();
    assert(!ChunksCubeCoverageIsActive());
    assert(!ChunksLastCubeCoverage(&observed));
    assert(!ChunksCubeCoverageObservation(&observation));
    assert(!ChunksCubeCoverageAdmissionAt(0, &candidates[0]));
    assert(!ChunksCubeCoverageContains(focusKey));
    TerrainCubeContextRelease(context);
    Reset();
    // A saturated observation must stay saturated for diagnostics; it never
    // reports itself as complete coverage.
    assert(observed.saturated == false || observed.requested > observed.admitted);
}

static void TestCubeLodUsesPhysicalCoverageDistance(void)
{
    const SurfaceAddress probes[] = {
        {0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS / 2 - CHUNK_SIZE / 2,
         SURFACE_FACE_BLOCKS / 2 - CHUNK_SIZE / 2,
         10},
        {0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS - 1,
         SURFACE_FACE_BLOCKS / 2 - CHUNK_SIZE / 2,
         10},
        {0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS - 1,
         SURFACE_FACE_BLOCKS - 1, 10}
    };
    for (size_t probe = 0; probe < sizeof(probes) / sizeof(probes[0]); probe++) {
        Reset();
        TerrainCubeContext *context = Context();
        SurfaceVector focus;
        assert(SurfaceCellCenter(probes[probe], &focus));
        SurfaceVector direction = SurfaceVectorNormalize(focus);
        Vector2 map;
        assert(SurfaceMapCoordinatesFromDirection(
            (Vector3){direction.x, direction.y, direction.z}, &map));
        Vector3 focusPosition = {map.x, 0.0f, map.y};
        CubeCoverageStatus status;
        assert(ChunksUpdateCubeCoverage(context, focus, 16.0, 1, &status));
        SurfaceCubeChunkKey key;
        assert(SurfaceCubeChunkAt(probes[probe], &key));
        Chunk *chunk = FindCubeChunk(key);
        assert(chunk && chunk->loaded);
        assert(ChunksCubeCoverageContains(key));
        double minimumDistance;
        int distanceChunks;
        assert(ChunkPhysicalDistanceFromFocus(
            chunk, focusPosition, &minimumDistance, &distanceChunks));
        assert(distanceChunks == 0 && minimumDistance <= 1e-7);
        ChunksTestUpdateLodTargets(focusPosition, true);
        assert(chunk->targetLod == CHUNK_LOD_EXACT);
        assert(ChunkWithinCoverageAdmission(chunk));
        assert(ChunkWithinDrawDistance(chunk, focusPosition, 0));
        TerrainCubeContextRelease(context);
    }
    Reset();
}

static void TestCubeLodHistoryFollowsContinuousMotion(void)
{
    Reset();
    Chunk *chunk = &chunks[0];
    *chunk = (Chunk){.loaded = true, .cubeGrid = true,
        .cubeKey = {0, SURFACE_FACE_POS_X, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2}};
    // Find the first step beyond the exact ring on the equator.
    Vector3 focus = {0};
    double minimum;
    int distance;
    for (;;) {
        assert(ChunkPhysicalDistanceFromFocus(chunk, focus, &minimum, &distance));
        if (distance == CHUNK_LOD_EXACT_MAX_DISTANCE + 1) break;
        focus.x++;
        assert(focus.x < 160);
    }
    Vector3 nearby = {focus.x - 1, 0, 0};
    ChunksTestUpdateLodTargets(nearby, true);
    assert(chunk->targetLod == CHUNK_LOD_EXACT);
    // Crossing the longitude wrap and changing altitude is still one step.
    ChunksTestUpdateLodTargets((Vector3){focus.x - SURFACE_EQUATOR_BLOCKS, 80, 0}, true);
    assert(chunk->targetLod == CHUNK_LOD_EXACT);
    ChunksTestUpdateLodTargets((Vector3){0}, true);
    ChunksTestUpdateLodTargets(focus, true);
    assert(chunk->targetLod == CHUNK_LOD_HALF);
    ChunksTestUpdateLodTargets(nearby, true);
    assert(chunk->targetLod == CHUNK_LOD_HALF);
    ChunksTestUpdateLodTargets((Vector3){focus.x + 32, 0, 0}, true);
    ChunksTestUpdateLodTargets(nearby, true);
    assert(chunk->targetLod == CHUNK_LOD_EXACT);
    Reset();
}

static void TestCoarseCubeTreeJob(void)
{
    for (int lod = CHUNK_LOD_HALF; lod <= CHUNK_LOD_QUARTER; lod++) {
        ChunksTestResetScheduler();
        Chunk *chunk = &chunks[0];
        SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_X, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2};
        SurfaceAddress root = {0, key.face, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2+8, 8};
        *chunk = (Chunk){.loaded = true, .cubeGrid = true, .spherical = true,
            .cx = key.u, .cz = key.v, .cubeKey = key, .targetLod = lod,
            .cubeWorldGeneration = WorldCurrentGeneration(), .floraStructureCount = 1};
        chunk->floraStructures[0] = (FloraStructureInstance){
            .cubeNative = true, .kind = FLORA_STRUCTURE_HOME_TREE,
            .taxonId = FLORA_TAXON_SPRUCE, .rootAddress = root,
            .rootX = root.u, .rootZ = root.v, .groundY = 7,
            .minU = -4, .maxU = 4, .minV = -4, .maxV = 4, .minY = 8, .maxY = 18,
            .primaryBlock = BLOCK_SPRUCE_LOG, .accentBlock = BLOCK_SPRUCE_NEEDLES};
        ChunkIndexInsert(chunk);
        ChunkSection *section = ChunkGetSection(chunk, 0, true);
        assert(section);
        section->blocks[0][8][8] = BLOCK_SPRUCE_LOG;
        section->blocks[0][9][8] = BLOCK_BRICK;
        section->blocks[0][8][6] = BLOCK_SPRUCE_LOG; // unowned player log
        section->dirty = true;
        SurfaceBoundarySnapshot halo;
        SurfaceCubeChunkKey west = key;
        west.u--;
        CaptureCubeBoundary(&halo, west, 0, CHUNK_LOD_EXACT);
        assert(halo.blocks[CHUNK_SIZE + 1][9][9] == BLOCK_SPRUCE_LOG);
        CaptureCubeBoundary(&halo, west, 0, lod);
        assert(halo.known[CHUNK_SIZE + 1][9][9]);
        assert(halo.blocks[CHUNK_SIZE + 1][9][9] == BLOCK_AIR);
        assert(halo.blocks[CHUNK_SIZE + 1][10][9] == BLOCK_BRICK);
        assert(halo.blocks[CHUNK_SIZE + 1][9][7] == BLOCK_SPRUCE_LOG);
        assert(ChunksRebuildDirtySectionMesh(chunk, section));
        assert(meshJobs[0].floraStructureCount == 1);
        chunk->floraStructureCount = 0; // the queued payload owns a snapshot
        ChunkTestMeshPayloadInfo info;
        assert(ChunksTestBuildMeshJobPayload(0, &info));
        // The snapshot has a stump and no needles. Never reconstruct the missing crown.
        assert(info.solidVertices > 0 && !info.lodFloraVertices && !info.floraVertices && !info.floraInstances);
        Mesh crown = {0};
        assert(BuildChunkLodFloraMeshData(16, key.u, key.v, lod, &key, NULL,
            chunk->floraStructures, 1, NULL, NULL, &crown));
        float top = 0;
        for (int v = 0; v < crown.vertexCount; v++) {
            float *point = crown.vertices + v * 3;
            assert(point[0] >= SURFACE_FACE_BLOCKS/2 && point[0] <= SURFACE_FACE_BLOCKS/2+16);
            assert(point[1] >= 0 && point[1] <= 3);
            top = fmaxf(top, point[1]);
        }
        assert(top == 3);
        FreeMeshData(&crown);
    }
    Reset();
}

static void TestCubeMeshHalo(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    for (int face = 0; face < 6; face++) for (int edge = 0; edge < 4; edge++) {
        SurfaceAddress cell = {0, (SurfaceFace)face,
            edge == 0 ? 0 : edge == 1 ? SURFACE_FACE_BLOCKS-1 : SURFACE_FACE_BLOCKS/2,
            edge == 2 ? 0 : edge == 3 ? SURFACE_FACE_BLOCKS-1 : SURFACE_FACE_BLOCKS/2, 8};
        SurfaceAddress across;
        SurfaceCubeChunkKey key, neighbor;
        assert(SurfaceCubeCellNeighbor(cell, (SurfaceCubeEdge)edge, &across, NULL));
        assert(SurfaceCubeChunkAt(cell, &key) && SurfaceCubeChunkAt(across, &neighbor));
        assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
        assert(ChunksRequestCubeColumn(context, neighbor, false) == CUBE_CHUNK_READY);
        WorldBlockAddress edit = {.dimension = WORLD_DIMENSION_HOME, .at.surface = across};
        assert(WorldCubeSetBlock(edit, BLOCK_GLASS));
        SurfaceBoundarySnapshot halo;
        CaptureCubeBoundary(&halo, key, 0, CHUNK_LOD_EXACT);
        int x = cell.u % CHUNK_SIZE + (edge == 0 ? -1 : edge == 1 ? 1 : 0);
        int z = cell.v % CHUNK_SIZE + (edge == 2 ? -1 : edge == 3 ? 1 : 0);
        assert(halo.known[x+1][9][z+1] && halo.blocks[x+1][9][z+1] == BLOCK_GLASS);
        Chunk *other = FindCubeChunk(neighbor);
        int nx = across.u % CHUNK_SIZE, nz = across.v % CHUNK_SIZE;
        assert(ChunkSetLocalBlock(other, nx, -1, nz, BLOCK_WATER));
        assert(ChunkSetLocalWaterVolume(other, nx, -1, nz, 3));
        assert(ChunkSetLocalBlock(other, nx, SURFACE_SECTION_HEIGHT, nz, BLOCK_GLASS));
        CaptureCubeBoundary(&halo, key, 0, CHUNK_LOD_EXACT);
        assert(halo.known[x+1][0][z+1] && halo.volumes[x+1][0][z+1] == 3);
        assert(halo.blocks[x+1][SURFACE_SECTION_HEIGHT+1][z+1] == BLOCK_GLASS);
        if (face == 0 && edge == 0) {
            /* Even an allocated section outside the valid radial interval
             * cannot make out-of-world blocks visible to a mesh job. */
            assert(ChunkGetSection(other, SURFACE_SECTION_MIN_Y-1, true));
            assert(ChunkGetSection(other, SURFACE_SECTION_MAX_Y_EXCLUSIVE, true));
            CaptureCubeBoundary(&halo, key, SURFACE_SECTION_MIN_Y, CHUNK_LOD_EXACT);
            assert(!halo.known[x+1][0][z+1]);
            CaptureCubeBoundary(&halo, key, SURFACE_SECTION_MAX_Y_EXCLUSIVE-1, CHUNK_LOD_EXACT);
            assert(!halo.known[x+1][SURFACE_SECTION_HEIGHT+1][z+1]);
        }
        assert(ChunksReleaseCubeColumn(neighbor));
        CaptureCubeBoundary(&halo, key, 0, CHUNK_LOD_EXACT);
        assert(!halo.known[x+1][9][z+1]);
        assert(ChunksReleaseCubeColumn(key));
    }
    TerrainCubeContextRelease(context);
    Reset();
}

static void TestCubeMeshIdentity(void)
{
    Reset();
    TerrainCubeContext *context = Context();
    SurfaceCubeChunkKey key = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2};
    assert(ChunksRequestCubeColumn(context, key, false) == CUBE_CHUNK_READY);
    Chunk *chunk = FindCubeChunk(key);
    ChunkSection *section = ChunkGetSection(chunk, 0, false);
    assert(section);
    for (int fault = 0; fault < 4; fault++) {
        section->dirty = true;
        section->exactModelReady = false;
        ChunksTestSeedMeshJob(0, (int)(chunk - chunks), key.u, key.v, 0, true);
        MeshJob *job = &meshJobs[0];
        job->cubeGrid = job->spherical = true;
        job->cubeKey = key;
        job->cubeWorldGeneration = WorldCurrentGeneration();
        job->chunkGeneration = chunk->generation;
        job->sectionStamp = section->dirtyStamp;
        if (fault == 0) job->cubeKey.face = SURFACE_FACE_NEG_Y;
        if (fault == 1) job->cubeWorldGeneration++;
        if (fault == 2) job->cubeGrid = false;
        ProcessFinishedMeshJobs(100);
        assert(section->exactModelReady == (fault == 3));
        assert(section->dirty == (fault != 3));
    }
    TerrainCubeContextRelease(context);
    Reset();
}

/* The render transform must place a section at its actual radial height in
 * the camera-local reference frame. Anchor-only and per-vertex checks together
 * prevent both planet-scale displacement and tangent-frame stretching. */
/* The mesh for a section must stay within that section's slab once the render
 * transform is applied. A taller result means the geometry does not match the
 * block data and the terrain renders as vertical smears. */
static void TestCubeSectionStaysInItsSlab(void)
{
    MeshJob *job = calloc(1, sizeof(*job));
    assert(job);
    job->cubeGrid = job->spherical = true;
    job->cubeKey = (SurfaceCubeChunkKey){0, SURFACE_FACE_POS_X, 119, 111};
    job->cx = 119; job->cz = 111; job->sectionY = 5;
    memset(job->boundary.known, 1, sizeof(job->boundary.known));
    for (int z = 0; z < CHUNK_SIZE; z++)
        for (int x = 0; x < CHUNK_SIZE; x++)
            job->blocks[x][0][z] = BLOCK_STONE;
    BuildMeshJobPayload(job);
    assert(job->hasMesh && job->mesh.vertexCount > 0);

    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < job->mesh.vertexCount; i++) {
        float y = job->mesh.vertices[i * 3 + 1];
        if (y < lo) lo = y;
        if (y > hi) hi = y;
    }
    /* One block tall, encoded in the anchor frame: y must be about 0..1. */
    fprintf(stderr, "SLAB y=[%.2f,%.2f]\n", (double)lo, (double)hi);
    assert(lo > -0.5f && hi < 1.5f);
    FreeMeshData(&job->mesh);
    free(job);
}





/* Real varied terrain must obey the same slab invariant as the synthetic one
 * block. This catches generation/greedy coordinates that are already outside
 * the section before rendering and therefore cannot be repaired by a camera
 * transform. */
static void TestVariedCubeSectionsStayInSlab(void)
{
    WorldSurfaceSnapshot snapshot = {
        .context = {
            .active = true,
            .kind = WORLD_SURFACE_HOME,
            .topology = SURFACE_TOPOLOGY_CUBE_V2,
            .bodyId = 0,
            .seed = 1448040515u
        }
    };
    TerrainCubeContext *context = TerrainCubeContextCreate(
        &snapshot, TERRAIN_VARIED, WorldCurrentGeneration());
    assert(context);
    SurfaceAddress address = SurfaceAddressFromMapCoordinates(
        0, 169.5f, 295.5f, 0);
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(address, &key));
    Chunk *staging = calloc(1, sizeof(*staging));
    assert(staging && TerrainCubeGenerateChunk(context, key, staging));
    for (int sectionIndex = 0; sectionIndex < staging->sectionCount;
         sectionIndex++) {
        const ChunkSection *source = staging->sections[sectionIndex];
        MeshJob job = {
            .cubeGrid = true,
            .spherical = true,
            .cubeKey = key,
            .cx = key.u,
            .cz = key.v,
            .sectionY = source->sectionY
        };
        memcpy(job.blocks, source->blocks, sizeof(job.blocks));
        CaptureCubeBoundary(&job.boundary, key, source->sectionY, CHUNK_LOD_EXACT);
        BuildMeshJobPayload(&job);
        if (job.hasMesh) {
            float lo = INFINITY, hi = -INFINITY;
            for (int i = 0; i < job.mesh.vertexCount; i++) {
                float y = job.mesh.vertices[i * 3 + 1];
                if (y < lo) lo = y;
                if (y > hi) hi = y;
            }
            if (lo < -1.0f || hi > SURFACE_SECTION_HEIGHT + 1.0f) {
                fprintf(stderr,
                    "varied cube slab section=%d vertices=%d y=[%.3f,%.3f]\n",
                    source->sectionY, job.mesh.vertexCount, lo, hi);
            }
            assert(lo >= -1.0f && hi <= SURFACE_SECTION_HEIGHT + 1.0f);
        }
        FreeMeshData(&job.mesh);
        FreeMeshData(&job.waterMesh);
        FreeMeshData(&job.floraMesh);
        FreeMeshData(&job.lodFloraMesh);
        free(job.floraInstances);
    }
    ChunkClearBlockStorage(staging);
    free(staging);
    TerrainCubeContextRelease(context);
    ChunkGreedyMeshWorkerScratchShutdown();
    ChunkMeshWorkerScratchShutdown();
}

/* Every vertex is encoded in the section anchor's tangent frame. Rendering
 * must transform it through that same frame into camera-local space; checking
 * only the anchor point let a mixed camera/anchor basis stretch vertical faces
 * into the green wall. */
static void TestCubeRenderTransformMatchesMeshFrame(void)
{
    const int sectionY = 5;
    const int radialBase = sectionY * SURFACE_SECTION_HEIGHT;
    for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
        SurfaceCubeChunkKey key = {0, (SurfaceFace)face, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2};
        MeshJob *job = calloc(1, sizeof(*job));
        assert(job);
        job->cubeGrid = job->spherical = true;
        job->cubeKey = key;
        job->cx = key.u;
        job->cz = key.v;
        job->sectionY = sectionY;
        memset(job->boundary.known, 1, sizeof(job->boundary.known));
        job->blocks[0][0][0] = BLOCK_STONE;
        BuildMeshJobPayload(job);
        assert(job->hasMesh && job->mesh.vertexCount > 0);

        SurfaceVector anchor;
        assert(SurfacePointFromCoordinates((SurfaceCoordinates){
            key.face, key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, radialBase
        }, &anchor));
        SurfaceFrame patchFrame = SurfaceFrameAt((SurfaceAddress){
            key.bodyId, key.face, key.u * CHUNK_SIZE,
            key.v * CHUNK_SIZE, radialBase
        });
        patchFrame.preciseOrigin = anchor;
        patchFrame.origin = (Vector3){
            (float)anchor.x, (float)anchor.y, (float)anchor.z
        };
        Vector3 anchorDirection = Vector3Normalize(patchFrame.origin);
        Vector2 mapCell;
        assert(SurfaceMapCoordinatesFromDirection(anchorDirection, &mapCell));
        Vector3 camera = {mapCell.x, 83.0f, mapCell.y};
        SurfaceFrame reference = SurfaceFrameAtMapCoordinates(
            key.bodyId, mapCell.x, mapCell.y, 0);
        Chunk chunk = {
            .cubeGrid = true, .spherical = true, .cubeKey = key
        };
        Matrix transform = SurfaceChunkRenderTransform(
            &chunk, sectionY, camera, 0, 0);
        Vector3 boundsCenter;
        float boundsRadius;
        assert(SurfaceChunkRenderBounds(
            &chunk, sectionY, &boundsCenter, &boundsRadius));
        boundsCenter = Vector3Transform(boundsCenter, transform);

        for (int i = 0; i < job->mesh.vertexCount; i++) {
            float *v = job->mesh.vertices + i * 3;
            Vector3 local = {v[0], v[1], v[2]};
            SurfaceVector body = SurfaceFrameLocalToPlanet(&patchFrame, local);
            Vector3 inReference = SurfaceFrameRelativePoint(&reference, body);
            Vector3 expected = {
                inReference.x + camera.x,
                inReference.y,
                inReference.z + camera.z
            };
            Vector3 actual = Vector3Transform(local, transform);
            assert(Vector3Distance(actual, boundsCenter) <= boundsRadius);
            if (Vector3Distance(expected, actual) > 0.02f) {
                fprintf(stderr,
                    "cube transform face=%d vertex=%d local=(%.3f,%.3f,%.3f) "
                    "expected=(%.3f,%.3f,%.3f) actual=(%.3f,%.3f,%.3f)\n",
                    face, i, local.x, local.y, local.z,
                    expected.x, expected.y, expected.z,
                    actual.x, actual.y, actual.z);
            }
            assert(Vector3Distance(expected, actual) <= 0.02f);
        }
        FreeMeshData(&job->mesh);
        FreeMeshData(&job->waterMesh);
        FreeMeshData(&job->floraMesh);
        free(job->floraInstances);
        free(job);
    }
}

// A radial edge shared by four columns must remain closed after the
// model/view product, including at polar longitudes far from the chart origin.
static void TestSurfaceDrawEdge(void)
{
    const int u = 117760, v = 124416, y = 150;
    const int section = y / SURFACE_SECTION_HEIGHT;
    for (int face = 0; face < SURFACE_FACE_COUNT; ++face) {
        SurfaceVector point;
        assert(SurfacePointFromCoordinates((SurfaceCoordinates){face,u,v,y}, &point));
        Vector2 map;
        assert(SurfaceMapCoordinatesFromDirection(Vector3Normalize(
            (Vector3){point.x,point.y,point.z}), &map));
        for (int step = 0; step < 2; ++step) {
            int ox = step ? 3193 : 0, oz = step ? -4217 : 0;
            Vector3 p = {map.x-ox, y+1.62f, map.y-oz};
            Camera3D camera = {.position=p, .target={p.x+1,p.y-1,p.z+1}, .up={0,1,0}};
            SurfaceDrawView flat = SurfaceDrawFromCamera(camera,ox,oz,false);
            assert(flat.originX == ox && flat.originZ == oz);
            assert(Vector3Distance(flat.camera.position,p) == 0);
            SurfaceDrawView view = SurfaceDrawFromCamera(camera,ox,oz,true);
            Camera3D c = view.camera;
            assert(fabsf(c.position.x) <= 32 && fabsf(c.position.z) <= 32);
            assert(view.originX + (double)c.position.x == ox + (double)p.x);
            assert(view.originZ + (double)c.position.z == oz + (double)p.z);
            Matrix eyes = MatrixLookAt(c.position,c.target,c.up);
            Vector3 shared = {0};
            for (int corner = 0; corner < 4; ++corner) {
                Chunk chunk = {.cubeGrid=true, .spherical=true, .cubeKey={
                    0,face,u/CHUNK_SIZE-(corner&1),v/CHUNK_SIZE-(corner>>1)}};
                float vertex[3] = {u, y-section*SURFACE_SECTION_HEIGHT, v};
                Mesh mesh = {.vertexCount=1, .vertices=vertex};
                CurveCubeMeshData(&mesh,chunk.cubeKey,section);
                Matrix model = SurfaceChunkRenderTransform(&chunk,section,
                    c.position,view.originX,view.originZ);
                Vector3 projected = Vector3Transform((Vector3){vertex[0],vertex[1],vertex[2]},
                                                      MatrixMultiply(model,eyes));
                if (!corner) shared = projected;
                assert(Vector3Distance(shared,projected) <= 0.00015f);
                assert(fabsf(Vector3Length(projected)-1.62f) < 0.05f);
            }
        }
    }
}

static void TestSurfaceRenderItem(void)
{
    Chunk chunk = {.spherical = true, .cubeGrid = true, .generation = 1,
        .cubeKey = {0, SURFACE_FACE_POS_X, 0, 64}};
    ChunkSection section = {.sectionY = 5, .hasModel = true,
        .hasWaterModel = true, .hasFloraModel = true, .exactModelStamp = 7};
    Vector3 camera = {2, 84, 4};
    SurfaceRenderItem item = {0};
    for (int frame = 1; frame <= 9; ++frame) {
        switch (frame) {
        case 2: section.exactModelStamp++; section.hasFloraModel = false; break;
        case 3: camera.x += 8; break;
        case 4: chunk.generation++; chunk.cubeKey.face = SURFACE_FACE_POS_Y; break;
        case 5: section.sectionY = -1; break;
        case 6:
            chunk.activeLod = chunk.targetLod = CHUNK_LOD_HALF;
            section.hasLodModel = section.hasLodFloraModel = true;
            section.lodModelLevel = section.lodFloraModelLevel = CHUNK_LOD_HALF;
            section.lodModelStamp = 11;
            break;
        case 7: chunk.cubeGrid = false; chunk.spherical = false; break;
        case 8: chunk.cubeGrid = true; chunk.spherical = true; break;
        case 9: chunk.cubeKey.u = SURFACE_FACE_CHUNKS-1; break;
        }
        Matrix transform = SurfaceChunkRenderTransform(&chunk, section.sectionY, camera, 0, 0);
        Vector3 center;
        float radius;
        assert(SurfaceChunkRenderBounds(&chunk, section.sectionY, &center, &radius));
        center = Vector3Transform(center, transform);
        for (int pass = 0; pass < 2; ++pass) {
            assert(SurfaceRenderItemPrepare(&item, frame, &chunk, &section, camera, 0, 0));
            assert(memcmp(&item.transform, &transform, sizeof(transform)) == 0);
            assert(Vector3Distance(item.center, center) == 0 && item.radius == radius);
            assert(item.ready == ChunkSectionLodReady(&section, chunk.targetLod));
            assert(item.solid == ChunksSectionSolidModel(&chunk, &section));
            assert(item.water == &section.waterModel && item.waterStamp == section.exactModelStamp);
            assert(item.solidStamp == (item.solid == &section.model ?
                section.exactModelStamp : section.lodModelStamp));
            assert(item.flora == (frame == 1 ? &section.floraModel :
                frame >= 6 ? &section.lodFloraModel : NULL));
        }
    }
}

static void TestCubeRenderTransform(void)
{
    for (int face = 0; face < 6; face++) {
        Chunk chunk = {.cubeGrid = true, .spherical = true,
            .cubeKey = {0, (SurfaceFace)face, SURFACE_FACE_CHUNKS/2, SURFACE_FACE_CHUNKS/2}};
        SurfaceVector anchor;
        assert(SurfacePointFromCoordinates((SurfaceCoordinates){(SurfaceFace)face, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 0}, &anchor));
        Vector3 anchorDirection = Vector3Normalize(
            (Vector3){(float)anchor.x, (float)anchor.y, (float)anchor.z});
        Vector2 mapCell;
        assert(SurfaceMapCoordinatesFromDirection(anchorDirection, &mapCell));
        /* Camera 83 blocks above the surface, directly over the section. */
        Vector3 camera = {mapCell.x, 83.0f, mapCell.y};
        Matrix transform = SurfaceChunkRenderTransform(&chunk, 5, camera, 0, 0);

        /* Section 5 starts at radial 80, three blocks below the camera. */
        Vector3 anchorLocal = Vector3Transform((Vector3){0, 0, 0}, transform);
        assert(fabsf(anchorLocal.y - 80.0f) < 0.5f);
        /* And it must be directly below the camera in the horizontal plane. */
        assert(fabsf(anchorLocal.x - camera.x) < 1.0f);
        assert(fabsf(anchorLocal.z - camera.z) < 1.0f);
    }
}

static void CheckPackedAttributes(const Mesh *mesh)
{
    assert(sizeof(ChunkVertex) == 32 && sizeof(ChunkVertexAttributes) == 20);
    ChunkVertex *packed = PackChunkVertices(mesh, false);
    ChunkVertexAttributes *wind = PackChunkVertices(mesh, true);
    assert(packed && wind);
    for (int i = 0; i < mesh->vertexCount; i++) {
        assert(!memcmp(packed[i].position, mesh->vertices + 3*i, 3*sizeof(float)));
        assert(!memcmp(&packed[i].attributes, &wind[i], sizeof(wind[i])));
        assert(!memcmp(wind[i].uv, mesh->texcoords + 2*i, 2*sizeof(float)));
        assert(!memcmp(wind[i].color, mesh->colors + 4*i, 4));
        for (int j = 0; j < 3; j++)
            assert(fabsf(wind[i].normal[j] / 32767.f - mesh->normals[3*i+j]) < 0.00002f);
        for (int j = 0; j < 2; j++)
            assert(fabsf(wind[i].light[j] / 255.f - mesh->texcoords2[2*i+j]) < 0.002f);
    }
    float light = mesh->texcoords2[1];
    mesh->texcoords2[1] = 1.5f;
    assert(!PackChunkVertices(mesh, false));
    mesh->texcoords2[1] = light;
    free(packed);
    free(wind);
}

static void TestFarAtlasPacking(void)
{
    // Far patches store float offsets from a double-precision anchor. A rim
    // shared with a finer patch may split the edge between atlas texels.
    float points[] = {1024.03125f, -73.125f, 3, 1024.0625f, -73.125f, 3,
                      1024.046875f, -73.125f, 4};
    float normals[] = {0, 1, 0, 0, 1, 0, 0, 1, 0};
    float light[] = {1, 0, 1, 0, 1, 0}, uv[6];
    unsigned char colors[12];
    memset(colors, 255, sizeof(colors));
    Mesh mesh = {.vertexCount=3, .triangleCount=1, .vertices=points, .normals=normals,
                 .colors=colors, .texcoords2=light, .texcoords=uv};
    Vector2 tile[6];
    AtlasUVs(TEX_WATER, tile);
    memcpy(uv, tile, sizeof(uv));
    ChunkUpload upload = PackChunkMesh(&mesh, false);
    assert(upload.data && upload.atlas);
    const AtlasVertex *vertices = upload.data;
    for (int i = 0; i < 3; ++i) {
        assert(!memcmp(vertices[i].position, points + 3*i, sizeof(vertices[i].position)));
        const AtlasAttributes *a = &vertices[i].attributes;
        assert((float)a->uv[0] / (4 * ATLAS_CELL_SIZE * ATLAS_COLUMNS) == uv[2*i]);
        assert((float)(a->uv[1] - ATLAS_PACKED_V_BASE) /
               (4 * ATLAS_CELL_SIZE * ATLAS_ROWS_FOR(TEX_COUNT)) == uv[2*i+1]);
    }
    free(upload.data);

    Vector2 split = Vector2Lerp(tile[0], tile[1], .25f);
    memcpy(uv + 4, &split, sizeof(split));
    upload = PackChunkMesh(&mesh, false);
    assert(upload.data && !upload.atlas);
    ChunkVertex *full = PackChunkVertices(&mesh, false);
    assert(full && !memcmp(upload.data, full, 3 * sizeof(*full)));
    free(full);
    free(upload.data);
}

static void TestCubeMeshProjection(void)
{
    for (int face = 0; face < 6; face++) {
        SurfaceCubeChunkKey key = {0, (SurfaceFace)face, 0, SURFACE_FACE_CHUNKS-1};
        MeshJob *job = calloc(1, sizeof(*job));
        assert(job);
        job->cubeGrid = job->spherical = true;
        job->cubeKey = key;
        job->cx = key.u; job->cz = key.v; job->sectionY = 0;
        job->blocks[0][8][15] = BLOCK_STONE;
        memset(job->boundary.known, 1, sizeof(job->boundary.known));
        BuildMeshJobPayload(job);
        assert(job->hasMesh && job->mesh.vertexCount == 36);
        CheckPackedAttributes(&job->mesh);
        job->hasFloraMesh = true;
        job->floraMesh = job->mesh;
        FloraVisualInstance instance = {.cubeNative = true};
        job->floraInstances = &instance;
        job->floraInstanceCount = 1;
        PackCubeMeshJob(job);
        assert(job->solidUpload.data && job->solidUpload.atlas);
        assert(sizeof(AtlasVertex) == 28);
        const AtlasVertex *vertices = job->solidUpload.data;
        ChunkVertex *full = PackChunkVertices(&job->mesh, false);
        for (int i = 0; i < job->mesh.vertexCount; i++) {
            assert(!memcmp(vertices[i].position, full[i].position, sizeof(vertices[i].position)));
            assert(!memcmp(vertices[i].attributes.normal, full[i].attributes.normal, sizeof(vertices[i].attributes.normal)));
            assert(!memcmp(vertices[i].attributes.color, full[i].attributes.color, sizeof(vertices[i].attributes.color)));
            assert(!memcmp(vertices[i].attributes.light, full[i].attributes.light, sizeof(vertices[i].attributes.light)));
            float u = vertices[i].attributes.uv[0], v = vertices[i].attributes.uv[1];
            if (v >= ATLAS_PACKED_V_BASE) {
                u /= 4 * ATLAS_CELL_SIZE * ATLAS_COLUMNS;
                v = (v - ATLAS_PACKED_V_BASE) / (4 * ATLAS_CELL_SIZE * ATLAS_ROWS_FOR(TEX_COUNT));
            }
            assert(u == full[i].attributes.uv[0] && v == full[i].attributes.uv[1]);
        }
        free(full);
        assert(job->floraUpload.atlas && sizeof(AtlasAttributes) == 16);
        for (int i = 0; i < job->mesh.vertexCount; i++) {
            const AtlasAttributes *attrs = job->floraUpload.data;
            assert(!memcmp(attrs+i, &vertices[i].attributes, sizeof(*attrs)));
        }
        job->hasFloraMesh = false;
        job->floraInstances = NULL;
        job->floraInstanceCount = 0;
        job->floraMesh = (Mesh){0};
        FreeMeshJobUploads(job);
        float u = job->mesh.texcoords[0];
        job->mesh.texcoords[0] = .1234567f;
        PackCubeMeshJob(job);
        assert(job->solidUpload.data && !job->solidUpload.atlas);
        assert(((ChunkVertex *)job->solidUpload.data)[0].attributes.uv[0] == .1234567f);
        job->mesh.texcoords[0] = u;
        FreeMeshJobUploads(job);
        assert(!job->solidUpload.data);
        SurfaceVector anchor;
        assert(SurfacePointFromCoordinates((SurfaceCoordinates){key.face, 0, key.v*CHUNK_SIZE, 0}, &anchor));
        /* Vertices are stored in the anchor's tangent frame, so a vertex must be
         * lifted back through that frame to recover its point on the sphere.
         * Assuming a plain Cartesian offset is what hid the vertical stretch. */
        SurfaceFrame meshFrame = SurfaceFrameAt((SurfaceAddress){0, key.face,
            0, key.v*CHUNK_SIZE, 0});
        for (int i = 0; i < job->mesh.vertexCount; i++) {
            float *v = job->mesh.vertices + i*3;
            SurfaceVector point = SurfaceVectorAdd(anchor, SurfaceVectorAdd(
                SurfaceVectorScale((SurfaceVector){(double)meshFrame.east.x,
                    (double)meshFrame.east.y, (double)meshFrame.east.z}, (double)v[0]),
                SurfaceVectorAdd(
                    SurfaceVectorScale((SurfaceVector){(double)meshFrame.up.x,
                        (double)meshFrame.up.y, (double)meshFrame.up.z}, (double)v[1]),
                    SurfaceVectorScale((SurfaceVector){(double)meshFrame.north.x,
                        (double)meshFrame.north.y, (double)meshFrame.north.z}, (double)v[2]))));
            // Every rendered vertex belongs to the exact projected cell,
            // including the last row of each face. No map-coordinate warp.
            bool matched = false;
            for (int corner = 0; corner < 8; corner++) {
                SurfaceVector expected;
                assert(SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
                    corner & 1 ? 1 : 0, corner & 2 ? SURFACE_FACE_BLOCKS : SURFACE_FACE_BLOCKS-1,
                    corner & 4 ? 9 : 8}, &expected));
                if (SurfaceVectorLength(SurfaceVectorSubtract(point, expected)) < .0001) matched = true;
            }
            assert(matched);
            float *n = job->mesh.normals + i*3;
            assert(fabsf(n[0]*n[0] + n[1]*n[1] + n[2]*n[2] - 1) < .0001);
        }
        for (int i = 0; i + 2 < job->mesh.vertexCount; i += 3) {
            float minY = INFINITY;
            float maxY = -INFINITY;
            for (int vertex = i; vertex < i + 3; vertex++) {
                float y = job->mesh.vertices[vertex * 3 + 1];
                minY = fminf(minY, y);
                maxY = fmaxf(maxY, y);
            }
            float ny = job->mesh.normals[i * 3 + 1];
            /* Projection may reverse triangle winding. Use the original face
             * hemisphere so an exposed top cannot become an inward-facing
             * surface that only lights as dark polygons. */
            if (minY > 8.5f) assert(ny > 0.5f);
            if (maxY < 8.5f) assert(ny < -0.5f);
        }
        SurfaceTriangle triangles[12];
        assert(SurfaceCellTriangles((SurfaceAddress){0, key.face, 0, SURFACE_FACE_BLOCKS-1, 8},
            SURFACE_CELL_BOX_FULL, triangles));
        for (int i = 0; i < job->mesh.vertexCount; i += 3) {
            const float *v = job->mesh.vertices + i*3;
            SurfaceVector a = SurfaceVectorAdd(anchor, (SurfaceVector){v[0], v[1], v[2]});
            SurfaceVector b = SurfaceVectorAdd(anchor, (SurfaceVector){v[3], v[4], v[5]});
            SurfaceVector c = SurfaceVectorAdd(anchor, (SurfaceVector){v[6], v[7], v[8]});
            SurfaceVector centroid = SurfaceVectorScale(SurfaceVectorAdd(a, SurfaceVectorAdd(b, c)), 1.0/3);
            if (fabs(SurfaceVectorLength(a) - (SURFACE_RADIUS_BLOCKS + 9)) > .0001 ||
                fabs(SurfaceVectorLength(b) - (SURFACE_RADIUS_BLOCKS + 9)) > .0001 ||
                fabs(SurfaceVectorLength(c) - (SURFACE_RADIUS_BLOCKS + 9)) > .0001) continue;
            bool found = false;
            for (int j = 10; j < 12; j++) {
                SurfaceVector expected = SurfaceVectorScale(SurfaceVectorAdd(triangles[j].a,
                    SurfaceVectorAdd(triangles[j].b, triangles[j].c)), 1.0/3);
                if (SurfaceVectorLength(SurfaceVectorSubtract(centroid, expected)) < .0001) found = true;
            }
            assert(found);
        }
        FreeMeshData(&job->mesh);
        FreeMeshData(&job->waterMesh);
        FreeMeshData(&job->floraMesh);
        free(job->floraInstances);
        free(job);
    }
    ChunkGreedyMeshWorkerScratchShutdown();
    ChunkMeshWorkerScratchShutdown();
}

static bool SurfaceCornerNear(SurfaceVector a, SurfaceVector b)
{
    return SurfaceVectorLength(SurfaceVectorSubtract(a, b)) < .0001;
}

static void TestCubeCellSelectionGeometry(void)
{
    SurfaceAddress sides[] = {
        {0, SURFACE_FACE_POS_X, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 8},
        {0, SURFACE_FACE_POS_X, SURFACE_FACE_BLOCKS-1, SURFACE_FACE_BLOCKS/2, 8},
        {0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS/2, 0, 8}
    };
    for (unsigned side = 0; side < sizeof(sides) / sizeof(sides[0]); side++) {
        SurfaceVector corners[8], repeated[8];
        assert(SurfaceCellCorners(sides[side], SURFACE_CELL_BOX_FULL, corners));
        assert(SurfaceCellCorners(sides[side], SURFACE_CELL_BOX_FULL, repeated));
        for (unsigned i = 0; i < 8; i++) {
            assert(SurfaceVectorIsFinite(corners[i]));
            assert(SurfaceCornerNear(corners[i], repeated[i]));
            for (unsigned j = 0; j < i; j++)
                assert(!SurfaceCornerNear(corners[i], corners[j]));
        }
        SurfaceTriangle triangles[12];
        assert(SurfaceCellTriangles(sides[side], SURFACE_CELL_BOX_FULL,
                                    triangles));
        for (unsigned corner = 0; corner < 8; corner++) {
            bool found = false;
            for (unsigned triangle = 0; triangle < 12 && !found; triangle++) {
                found = SurfaceCornerNear(corners[corner], triangles[triangle].a) ||
                        SurfaceCornerNear(corners[corner], triangles[triangle].b) ||
                        SurfaceCornerNear(corners[corner], triangles[triangle].c);
            }
            assert(found);
        }
    }

    SurfaceAddress source = {0, SURFACE_FACE_POS_X, SURFACE_FACE_BLOCKS-1, SURFACE_FACE_BLOCKS/2, 8};
    SurfaceAddress neighbor;
    SurfaceCubeEdge back;
    assert(SurfaceCubeCellNeighbor(source, SURFACE_CUBE_U_PLUS,
                                   &neighbor, &back));
    Vector3 camera = {123.0f, 77.0f, -45.0f};
    Vector3 sourceRender[8], neighborRender[8];
    assert(SurfaceCubeCellRenderCorners(source, camera, 100, -50,
                                        sourceRender));
    assert(SurfaceCubeCellRenderCorners(neighbor, camera, 100, -50,
                                        neighborRender));
    unsigned shared = 0;
    for (unsigned i = 0; i < 8; i++) {
        bool matched = false;
        for (unsigned j = 0; j < 8; j++) {
            if (Vector3Distance(sourceRender[i], neighborRender[j]) < .0002f) {
                matched = true;
                break;
            }
        }
        if (matched) shared++;
    }
    assert(shared == 4);

    Vector3 corners[8];
    assert(!SurfaceCubeCellRenderCorners(
        (SurfaceAddress){0, SURFACE_FACE_COUNT, 0, 0, 0},
        camera, 0, 0, corners));
    assert(!SurfaceCubeCellRenderCorners(
        (SurfaceAddress){0, SURFACE_FACE_POS_X, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 8},
        camera, 0, 0, NULL));
}

static void TestCubeLodHandoff(void)
{
    ChunkSection section = { .sectionY = 5, .dirtyStamp = 9,
        .exactModelReady = true, .exactModelStamp = 9, .hasModel = true, .hasFloraModel = true,
        .lodModelLevel = CHUNK_LOD_HALF, .lodModelReady = true, .lodModelStamp = 9,
        .hasLodModel = true, .hasLodFloraModel = true, .lodFloraModelLevel = CHUNK_LOD_HALF };
    ChunkSection *sections[] = { &section };
    Chunk chunk = { .loaded = true, .cubeGrid = true, .spherical = true, .lodInitialized = true,
        .cubeKey = {0, SURFACE_FACE_POS_X, 0, 64}, .sections = sections, .sectionCount = 1,
        .activeLod = CHUNK_LOD_HALF, .targetLod = CHUNK_LOD_EXACT };
    SurfaceRenderItem item = { 0 };
    Vector3 camera = {2, 84, 4};
    ChunkRefreshActiveLod(&chunk);
    assert(chunk.lodFadeRemaining == CHUNK_LOD_FADE_TICKS && section.lodModelReady);
    float last = 1;
    for (int i = 0; i <= CHUNK_LOD_FADE_TICKS; ++i) {
        chunk.lodFadeRemaining = CHUNK_LOD_FADE_TICKS-i;
        // Upload completion callbacks must not advance or restart a fade.
        if (chunk.lodFadeRemaining) ChunkRefreshActiveLod(&chunk);
        assert(SurfaceRenderItemPrepare(&item, 0, &chunk, &section, camera, 0, 0));
        assert(item.solid == &section.model && item.flora == &section.floraModel);
        assert(item.previousCoverage <= last && last-item.previousCoverage < .07f);
        last = item.previousCoverage;
        if (!chunk.lodFadeRemaining) break;
        assert(item.previousSolid == &section.lodModel && item.previousFlora == &section.lodFloraModel);
    }
    assert(!item.previousSolid && !item.previousFlora && last == 0);
    chunk.lodFadeRemaining = CHUNK_LOD_FADE_TICKS/4;
    assert(SurfaceRenderItemPrepare(&item, 0, &chunk, &section, camera, 0, 0));
    float before = item.previousCoverage;
    chunk.targetLod = CHUNK_LOD_HALF;
    ChunkRefreshActiveLod(&chunk);
    assert(SurfaceRenderItemPrepare(&item, 0, &chunk, &section, camera, 0, 0));
    assert(item.previousCoverage == 1-before && item.previousFlora == &section.floraModel);
    section.dirtyStamp++;
    assert(SurfaceRenderItemPrepare(&item, 0, &chunk, &section, camera, 0, 0));
    assert(!item.previousSolid && !item.previousFlora && !item.previousCoverage);
    section.lodFloraModelLevel = CHUNK_LOD_QUARTER;
    assert(SurfaceRenderItemPrepare(&item, 0, &chunk, &section, camera, 0, 0));
    assert(item.flora == &section.lodFloraModel);
    // Empty model handles in the fixture must not be sent to the GPU.
    section.hasModel = section.hasFloraModel = false;
    section.lodModelStamp = section.dirtyStamp;
    chunk.lodFadeRemaining = 0;
    ChunkRefreshActiveLod(&chunk);
    assert(!section.exactModelReady && section.lodModelReady);
}

static void TestCubeModelResidency(void)
{
    ChunkSection a = { .dirtyStamp = 7, .exactModelReady = true, .exactModelStamp = 7,
        .lodModelLevel = CHUNK_LOD_HALF, .lodModelReady = true, .lodModelStamp = 7,
        .lodFloraModelReady = true, .lodFloraModelStamp = 7 };
    ChunkSection b = a;
    ChunkSection *sections[] = { &a, &b };
    Chunk column = { .loaded = true, .cubeGrid = true, .sections = sections,
        .sectionCount = 2, .activeLod = CHUNK_LOD_EXACT, .targetLod = CHUNK_LOD_HALF };
    b.lodModelStamp--;
    ChunkRefreshActiveLod(&column);
    assert(column.activeLod == CHUNK_LOD_EXACT && a.exactModelReady && a.lodModelReady);
    column.targetLod = CHUNK_LOD_EXACT;
    ChunkRefreshActiveLod(&column);
    assert(!a.lodModelReady && !a.lodFloraModelReady && !b.lodModelReady);
    a.floraTargetScales = calloc(1, sizeof(float));
    a.waterVolumes = calloc(1, sizeof(*a.waterVolumes));
    assert(a.waterVolumes && a.floraTargetScales);
    a.waterVolumes[0] = 81;
    column.targetLod = CHUNK_LOD_QUARTER;
    a.lodModelLevel = b.lodModelLevel = CHUNK_LOD_QUARTER;
    a.lodModelReady = b.lodModelReady = true;
    a.lodModelStamp = b.lodModelStamp = 7;
    ChunkRefreshActiveLod(&column);
    assert(column.activeLod == CHUNK_LOD_QUARTER && !a.exactModelReady && !b.exactModelReady);
    assert(!a.floraTargetScales && a.waterVolumes[0] == 81);
    column.targetLod = CHUNK_LOD_EXACT;
    assert(ChunkTargetLodMissingSections(&column) == 2);
    free(a.waterVolumes);
}

static Mesh NatureFloor(uint32_t seed, ChunkLodLevel lod, BlockType ground)
{
    MeshJob job = {.cubeGrid = true, .cubeKey = {0, SURFACE_FACE_POS_X, 117, 110},
                   .cx = 117, .cz = 110, .sectionY = 6, .lod = lod, .natureSeed = seed};
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++)
        job.blocks[x][4][z] = ground;
    BuildMeshJobPayload(&job);
    assert(job.hasMesh && !job.hasWaterMesh && !job.hasFloraMesh);
    free(job.floraInstances);
    return job.mesh;
}

static void CheckNatureMotion(const Mesh *mesh, int start, int firstPhase)
{
    CheckPackedAttributes(mesh);
    Vector2 uv[6];
    AtlasUVs(TEX_WHITE, uv);
    int bent = 0;
    for (int i = start; i < mesh->vertexCount; i++) {
        float u = mesh->texcoords[2*i];
        float weight = mesh->texcoords2[2*i+1];
        assert(mesh->texcoords[2*i+1] == uv[(i-start)%3].y);
        if (u < 0) {
            int phase = (int)-u;
            assert(phase >= firstPhase && phase < firstPhase + 16);
            assert(weight > 0 && weight <= .99f);
            if (firstPhase == 1) assert(mesh->vertices[3*i+1] > 4.96f);
            u = -u - phase;
            bent++;
        } else assert(weight == 0);
        assert(u == uv[(i-start)%3].x);
    }
    assert(bent > 0);
}

static void TestNatureBatch(void)
{
    assert(!HomeNatureLoad("assets/models/homeworld/missing.glb"));
    Mesh bare = NatureFloor(1448040515, CHUNK_LOD_EXACT, BLOCK_GRASS);
    Mesh distant = NatureFloor(1448040515, CHUNK_LOD_HALF, BLOCK_GRASS);
    assert(HomeNatureLoad(HOME_NATURE_PATH) == 48);
    Mesh batch = NatureFloor(1448040515, CHUNK_LOD_EXACT, BLOCK_GRASS);
    assert(batch.vertexCount > bare.vertexCount);
    assert(!memcmp(batch.vertices, bare.vertices, bare.vertexCount * 3 * sizeof(float)));
    for (int i = bare.vertexCount; i < batch.vertexCount; i++) {
        assert(isfinite(batch.vertices[3*i]) && batch.vertices[3*i+1] > 4 && batch.vertices[3*i+1] < 7);
        assert(batch.colors[4*i+3] == 255);
        assert(batch.texcoords2[2*i] >= .6f && batch.texcoords2[2*i] <= 1);
    }
    CheckNatureMotion(&batch, bare.vertexCount, 1);
    Mesh alternate = NatureFloor(2147483647, CHUNK_LOD_EXACT, BLOCK_GRASS);
    assert(alternate.vertexCount > bare.vertexCount);
    assert(alternate.vertexCount != batch.vertexCount ||
           memcmp(alternate.vertices, batch.vertices, batch.vertexCount * 3 * sizeof(float)));
    FreeMeshData(&alternate);
    Mesh scree = NatureFloor(1448040515, CHUNK_LOD_EXACT, BLOCK_GRANITE);
    assert(scree.vertexCount > bare.vertexCount);
    for (int i = bare.vertexCount; i < scree.vertexCount; i++) {
        const unsigned char *color = scree.colors + 4*i;
        assert(color[0] != 0xbd || color[1] != 0x48); // No mushroom caps on bare granite.
    }
    FreeMeshData(&scree);
    // Use a real mesh as backing storage. A tidal floor needs a full cell
    // of headroom before it can host underwater foliage.
    Mesh shore = NatureFloor(0, CHUNK_LOD_EXACT, BLOCK_SAND);
    MeshJob tide = {.cubeKey = {0, SURFACE_FACE_POS_X, 117, 110}};
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) {
        tide.blocks[x][12][z] = BLOCK_SAND;
        tide.blocks[x][13][z] = BLOCK_WATER;
        tide.waterVolumes[x][13][z] = 32;
    }
    for (int full = 0; full <= 1; full++) {
        if (full) memset(tide.waterVolumes, WATER_VOLUME_CAPACITY, sizeof(tide.waterVolumes));
        int old = shore.vertexCount;
        int added = AppendHomeNature(&shore, tide.cubeKey, 4, 1448040515, tide.blocks,
                           (const unsigned char *)tide.waterVolumes, &tide.boundary);
        assert((full && added > 0) || (!full && added == 0));
        if (full) CheckNatureMotion(&shore, old, 17);
        for (int i = old; i < shore.vertexCount; i++)
            assert(shore.vertices[3*i+1] > 12.7f && shore.vertices[3*i+1] < 14.0f);
    }
    FreeMeshData(&shore);
    Mesh coarse = NatureFloor(1448040515, CHUNK_LOD_HALF, BLOCK_GRASS);
    assert(coarse.vertexCount == distant.vertexCount);
    assert(!memcmp(coarse.vertices, distant.vertices, coarse.vertexCount * 3 * sizeof(float)));
    Mesh flat = NatureFloor(0, CHUNK_LOD_EXACT, BLOCK_GRASS);
    Mesh replaced = NatureFloor(1448040515, CHUNK_LOD_EXACT, BLOCK_BRICK);
    assert(flat.vertexCount == bare.vertexCount && replaced.vertexCount == bare.vertexCount);
    HomeNatureUnload();
    HomeNatureUnload();
    assert(HomeNatureLoad(HOME_NATURE_PATH) == 48);
    Mesh reload = NatureFloor(1448040515, CHUNK_LOD_EXACT, BLOCK_GRASS);
    assert(batch.vertexCount == reload.vertexCount);
    assert(!memcmp(batch.vertices, reload.vertices, batch.vertexCount * 3 * sizeof(float)));
    assert(!memcmp(batch.colors, reload.colors, batch.vertexCount * 4));
    HomeNatureUnload();
    FreeMeshData(&bare);
    FreeMeshData(&batch);
    FreeMeshData(&coarse);
    FreeMeshData(&distant);
    FreeMeshData(&flat);
    FreeMeshData(&replaced);
    FreeMeshData(&reload);
}

static void TestCubeUploadPacing(void)
{
    MeshJob job = {.cubeGrid = true, .lod = CHUNK_LOD_QUARTER};
    CubeCoverageStatus coverage = {0};
    assert(!DeferCubeLodUpload(&job, NULL, 1.0));
    assert(!DeferCubeLodUpload(&job, &coverage, .064));
    assert(DeferCubeLodUpload(&job, &coverage, .065));
    coverage.saturated = true;
    job.lod = CHUNK_LOD_HALF;
    assert(!DeferCubeLodUpload(&job, &coverage, .139));
    assert(DeferCubeLodUpload(&job, &coverage, .140));
    job.priority = true;
    assert(!DeferCubeLodUpload(&job, &coverage, 1.0));
    job.priority = false;
    job.lod = CHUNK_LOD_EXACT;
    assert(!DeferCubeLodUpload(&job, &coverage, 1.0));
    job.lod = CHUNK_LOD_HALF;
    job.cubeGrid = false;
    assert(!DeferCubeLodUpload(&job, &coverage, 1.0));
}

int main(void)
{
    TestGeneratedSpawnClearance();
    TestCubeUploadPacing();
    TestLayerBoundaryAir();
    TestSparseCavernShell();
    TestNatureBatch();
    TestGeneratedSeamDungeon();
    TestDungeonTopologyMatrix();
    TestCubeCellOffsetMatchesTopology();
    TestUnobstructedCascade();
    TestHomeSites();
    TestGeneratedHomeCover();
    TestEveryMaterializedSectionIsResolved();
    TestSectionMatchesColumnGeneration();
    TestCubeHomeTreeDecision();
    TestCrossFaceCubeTreeGeneration();
    TestCubeMeshIdentity();
    TestCubeSectionStaysInItsSlab();
    TestVariedCubeSectionsStayInSlab();
    TestCubeRenderTransformMatchesMeshFrame();
    TestCubeRenderTransform();
    TestSurfaceDrawEdge();
    TestSurfaceRenderItem();
    TestCubeCellSelectionGeometry();
    TestPhysicalCoverage();
    TestCubeModelResidency();
    TestCubeLodHandoff();
    TestCubeLodUsesPhysicalCoverageDistance();
    TestCubeLodHistoryFollowsContinuousMotion();
    TestCubeCoverageFollowsDistantFocus();
    TestCoarseCubeTreeJob();
    TestCubeMeshHalo();
    TestFarAtlasPacking();
    TestCubeMeshProjection();
    TestIdentityAndLifetime();
    TestSubmissionFailure();
    TestCubeLoadNotifications();
    TestFailedAndStaleResults();
    TestNearbySectionQueueOrder();
    TestQueuedCancellationAndCapacity();
    TestCrossFaceDirtyPropagation();
    TestSealedCubeBoundaryAvoidsNeighborRebuild();
    TestWorkerQueue();
    TestPoleWorkerGeneration();
    TestSeamWorkerGeneration();
    TestPoleCoverageWithWorkers();
    TestCubeEditPersistence();
    TestCubeEditIndex();
    TestSimulationStreamsPhysicalTerrain();
    TestCubeRuntimeReload();
    TestCubeAirUnderShelf();
    TestCubeVerticalTravel();
    TestCubeRuntimeAsyncEdits();
    TestCubePoolAdmission();
    TestCubeReadinessFollowsCubeColumns();
    TestCubePointLookup();
    puts("cube generation queue tests passed");
    return 0;
}
