/* The topology-neutral surface contract must give legacy and cube consumers
 * the same identity, cell, adjacency, sampling, region and coverage semantics.
 * These tests also pin transactional contract installation and ownership. */
#include "world/chunks.h"
#include "world/surface_lod.h"
#include "world/surface_far_internal.h"
#include "world/surface_cube.h"
#include "world/surface_cube_contract.h"
#include "world/terrain_cube.h"
#include "world/terrain_cube_flora.h"
#include "world/surface_pose.h"
#include "world/terrain_cube_internal.h"
#include "world/chunks_internal.h"
#include "world/surface_contract_factory.h"
#include "world/surface_contract_internal.h"
#include "world/surface_topology.h"
#include "world/world_cube.h"
#include "world/world_surface_snapshot.h"
#include "world/hydrology_runtime.h"
#include "world/radiation_runtime.h"
#include "surface_contract_fixture.h"

#include <assert.h>
#include <sched.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Mesh construction links the generic block accessors. Snapshot jobs must
// resolve every cell from their inputs, even in these other dimensions.
BlockType SpaceBlockAt(int x, int y, int z)
{ (void)x; (void)y; (void)z; assert(false); return BLOCK_AIR; }
BlockType NetherBlockAt(int x, int y, int z)
{ (void)x; (void)y; (void)z; assert(false); return BLOCK_AIR; }

uint8_t FluidGetVolumeAt(int x, int y, int z)
{
    int cx, cz, lx, lz;
    WorldToChunkLocal(x, z, &cx, &cz, &lx, &lz);
    Chunk *chunk = FindChunk(cx, cz);
    return chunk ? ChunkGetLocalWaterVolume(chunk, lx, y, lz) : 0u;
}

bool FluidSetVolumeAt(int x, int y, int z, uint8_t volume)
{
    int cx, cz, lx, lz;
    WorldToChunkLocal(x, z, &cx, &cz, &lx, &lz);
    Chunk *chunk = FindChunk(cx, cz);
    return chunk && chunk->loaded &&
        ChunkSetLocalWaterVolume(chunk, lx, y, lz, volume);
}

static WorldSurfaceSnapshot Snapshot(WorldSurfaceKind kind,
                                     SurfaceTopologyVersion topology,
                                     uint32_t bodyId, uint32_t seed,
                                     int originX, int originZ)
{
    return (WorldSurfaceSnapshot){
        .context = {
            .active = true,
            .kind = kind,
            .topology = topology,
            .bodyId = bodyId,
            .seed = seed,
            .originX = originX,
            .originZ = originZ
        },
        .planetProfile = {
            .seed = seed,
            .style = SOLAR_STYLE_TEMPERATE,
            .hasSolidSurface = true,
            .surfaceGravity = 1.0f
        }
    };
}

static void ResetWorldMemory(void)
{
    assert(WorldInstallSurfaceSnapshot(NULL));
    UnloadAllChunks();
    ChunkIndexReset();
    WorldCubeClearEdits();
    WorldResetTopologyPolicy();
}

typedef struct LegacyChunkLayout {
    int primaryCx;
    int primaryCz;
    int twinCx;
    int twinCz;
    int sectionY;
} LegacyChunkLayout;

typedef struct CubeChunkLayout {
    SurfaceCubeChunkKey primary;
    SurfaceCubeChunkKey twin;
    int sectionY;
} CubeChunkLayout;

static Chunk *InstallLegacyChunkAt(int slot, int cx, int cz)
{
    assert(slot >= 0 && slot < MAX_ACTIVE_CHUNKS);
    Chunk *chunk = &chunks[slot];
    memset(chunk, 0, sizeof(*chunk));
    chunk->loaded = true;
    chunk->spherical = true;
    chunk->cx = cx;
    chunk->cz = cz;
    chunk->surfaceKey = ChunkSurfaceKeyAt(cx, cz);
    ChunkIndexInsert(chunk);
    return chunk;
}

static Chunk *InstallCubeChunkAt(int slot, SurfaceCubeChunkKey key)
{
    assert(slot >= 0 && slot < MAX_ACTIVE_CHUNKS);
    Chunk *chunk = &chunks[slot];
    memset(chunk, 0, sizeof(*chunk));
    chunk->loaded = true;
    chunk->spherical = true;
    chunk->cubeGrid = true;
    chunk->cubeKey = key;
    chunk->cubeWorldGeneration = WorldCurrentGeneration();
    chunk->cx = key.u;
    chunk->cz = key.v;
    ChunkIndexInsert(chunk);
    return chunk;
}

static void InstallLegacyFixtureChunks(void *context)
{
    const LegacyChunkLayout *layout = context;
    assert(layout);
    UnloadAllChunks();
    ChunkIndexReset();
    Chunk *primary = InstallLegacyChunkAt(
        0, layout->primaryCx, layout->primaryCz);
    Chunk *twin = InstallLegacyChunkAt(1, layout->twinCx, layout->twinCz);
    assert(ChunkMarkTerrainSectionResolved(primary, layout->sectionY));
    assert(ChunkMarkTerrainSectionResolved(twin, layout->sectionY));
}

static void InstallCubeFixtureChunks(void *context)
{
    const CubeChunkLayout *layout = context;
    assert(layout);
    UnloadAllChunks();
    ChunkIndexReset();
    Chunk *primary = InstallCubeChunkAt(0, layout->primary);
    Chunk *twin = InstallCubeChunkAt(1, layout->twin);
    assert(ChunkMarkTerrainSectionResolved(primary, layout->sectionY));
    assert(ChunkMarkTerrainSectionResolved(twin, layout->sectionY));
}

static void TestAddressIdentity(void)
{
    SurfaceAddress a = {7, SURFACE_FACE_POS_Z, 4, 9, -12};
    SurfaceAddress b = a;
    assert(SurfaceContractAddressIsValid(a));
    assert(SurfaceContractAddressEqual(a, b));
    assert(SurfaceContractAddressHash(a) == SurfaceContractAddressHash(b));
    b.u++;
    assert(!SurfaceContractAddressEqual(a, b));
    assert(SurfaceContractAddressHash(a) != SurfaceContractAddressHash(b));
    assert(!SurfaceContractAddressIsValid((SurfaceAddress){
        .face = SURFACE_FACE_COUNT, .u = 0, .v = 0 }));
    assert(!SurfaceContractAddressIsValid((SurfaceAddress){
        .face = SURFACE_FACE_POS_X, .u = -1, .v = 0 }));
}

static void AssertWorldCellFacade(const SurfaceContract *contract,
                                  SurfaceAddress address,
                                  bool expectedPlanetBiome)
{
    SurfaceMapCell canonical;
    assert(SurfaceAddressCanonicalMapCell(address, &canonical));
    int localX = canonical.x - WorldSurfaceMapOriginX();
    int localZ = canonical.z - WorldSurfaceMapOriginZ();
    WorldCell direct;
    WorldCell wrapper;
    assert(SurfaceContractCellRead(contract, address, &direct));
    assert(WorldSurfaceCellAt(localX, address.radial, localZ, &wrapper));
    assert(WorldCellEqual(direct, wrapper));
    assert(WorldSurfaceCellKnownAt(localX, address.radial, localZ));
    Biome biome = BIOME_PLAINS;
    assert(WorldSurfaceBiomeAt(localX, localZ, &biome));
    SurfaceContractSample directSample;
    SurfaceContractSample worldSample;
    assert(SurfaceContractSampleAt(contract, address, &directSample));
    assert(WorldSurfaceSampleAt(localX, localZ, &worldSample));
    assert(worldSample.elevation == directSample.elevation);
    assert(worldSample.seaLevel == directSample.seaLevel);
    assert(worldSample.waterSurface == directSample.waterSurface);
    assert(worldSample.slope == directSample.slope);
    assert(worldSample.woodedStand == directSample.woodedStand);
    assert(worldSample.riverCorridor == directSample.riverCorridor);
    if (expectedPlanetBiome || directSample.waterDepth) assert(!directSample.woodedStand);
    assert(worldSample.seabedY == directSample.seabedY);
    assert(worldSample.waterDepth == directSample.waterDepth);
    assert(worldSample.bathymetryZone == directSample.bathymetryZone);
    assert(worldSample.bathymetryMaterial == directSample.bathymetryMaterial);
    assert(worldSample.biome == directSample.biome);
    assert(worldSample.planetBiome == directSample.planetBiome);
    assert(worldSample.hasPlanetBiome == directSample.hasPlanetBiome);
    assert(WorldSurfaceHeightAt(localX, localZ) ==
           (int)lroundf(directSample.elevation));
    BathymetrySample bathymetry;
    assert(WorldSurfaceBathymetryAt(localX, localZ, &bathymetry));
    assert(bathymetry.seabedY == directSample.seabedY);
    assert(bathymetry.waterDepth == directSample.waterDepth);
    assert(directSample.hasPlanetBiome == expectedPlanetBiome);
}

static int RuntimeRegionCoordinate(int mapCoordinate)
{
    int64_t value = mapCoordinate;
    if (value >= 0) return (int)(value / HYDROLOGY_RUNTIME_REGION_SIZE);
    return (int)(-((-value + HYDROLOGY_RUNTIME_REGION_SIZE - 1) /
                  HYDROLOGY_RUNTIME_REGION_SIZE));
}

static void AssertRegionRuntimeFacade(const SurfaceContract *contract,
                                      SurfaceAddress address,
                                      SurfaceAddress sameRegion,
                                      SurfaceAddress outsideRegion)
{
    SurfaceRegionHandle region =
        SurfaceContractRegionForAddress(contract, address);
    assert(region.opaque[0] != 0u || region.opaque[1] != 0u);
    assert(SurfaceContractSameRegion(contract, address, sameRegion));
    assert(!SurfaceContractSameRegion(contract, address, outsideRegion));

    HydrologyRuntime hydrology;
    assert(HydrologyRuntimeInit(&hydrology, NULL));
    assert(HydrologyRuntimeBindAddress(&hydrology, address));
    assert(hydrology.location.hasRegion);
    assert(hydrology.location.region.opaque[0] == region.opaque[0] &&
           hydrology.location.region.opaque[1] == region.opaque[1]);

    SurfaceMapCell primaryCell;
    SurfaceMapCell sameRegionCell;
    assert(SurfaceAddressCanonicalMapCell(address, &primaryCell));
    assert(SurfaceAddressCanonicalMapCell(sameRegion, &sameRegionCell));
    int primaryGridX = (primaryCell.x -
        RuntimeRegionCoordinate(primaryCell.x) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    int primaryGridZ = (primaryCell.z -
        RuntimeRegionCoordinate(primaryCell.z) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    int sameGridX = (sameRegionCell.x -
        RuntimeRegionCoordinate(sameRegionCell.x) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    int sameGridZ = (sameRegionCell.z -
        RuntimeRegionCoordinate(sameRegionCell.z) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    assert(primaryGridX != sameGridX || primaryGridZ != sameGridZ);
    assert(HydrologyRuntimeAddPrecipitationCell(
        &hydrology, primaryGridX, primaryGridZ, 1.0f));

    HydrologyRuntimeFeedback feedback;
    assert(HydrologyRuntimeFeedbackAtAddress(
        &hydrology, address, &feedback));
    assert(feedback.surfaceWaterM > 0.0f);
    assert(HydrologyRuntimeFeedbackAtAddress(
        &hydrology, sameRegion, &feedback));
    assert(feedback.surfaceWaterM == 0.0f);
    assert(!HydrologyRuntimeFeedbackAtAddress(
        &hydrology, outsideRegion, &feedback));
    HydrologyRuntimeFree(&hydrology);

    assert(RadiationRuntimeGlobalReset(NULL));
    assert(RadiationRuntimeGlobalBindAddress(address, 288.0));
    PlanetProfile profile = {
        .receivedIrradiance = 1.0f,
        .equilibriumTempK = 288.0f,
        .albedo = 0.30f,
        .greenhouseEffect = 0.40f,
        .orbitalEccentricity = 0.0167f,
        .axialTilt = 23.44f * 3.14159265358979323846f / 180.0f,
        .yearLength = 365.25f,
        .rotationRate = 360.0f
    };
    RadiationRuntimeLocationTime location = {
        .latitudeRad = 0.4,
        .longitudeRad = -0.6,
        .simulationTimeGameTime = 4.0
    };
    unsigned steps = 0u;
    assert(RadiationRuntimeGlobalAdvance(
        &profile, &location, 0.1, &steps));
    assert(steps > 0u);
    double offsetK = 0.0;
    assert(RadiationRuntimeGlobalTemperatureOffsetAtAddress(
        address, &offsetK));
    assert(isfinite(offsetK));
    assert(!RadiationRuntimeGlobalTemperatureOffsetAtAddress(
        outsideRegion, &offsetK));
    assert(offsetK == 0.0);

    RadiationRuntimeSnapshot before = { 0 };
    assert(RadiationRuntimeGlobalSnapshot(&before));
    FILE *file = tmpfile();
    assert(file);
    assert(RadiationRuntimeGlobalSaveState(file));
    rewind(file);
    assert(RadiationRuntimeGlobalReset(NULL));
    assert(RadiationRuntimeGlobalLoadState(file));
    fclose(file);
    RadiationRuntimeSnapshot after = { 0 };
    assert(RadiationRuntimeGlobalSnapshot(&after));
    assert(after.stepCount == before.stepCount);
    assert(RadiationRuntimeGlobalTemperatureOffsetAtAddress(
        address, &offsetK));
    assert(RadiationRuntimeGlobalBindAddress(address, 999.0));
    assert(RadiationRuntimeGlobalSnapshot(&after));
    assert(after.stepCount == before.stepCount);
}

static void AssertHydrologySamplingRegionTransition(
    const SurfaceContract *contract, SurfaceAddress first,
    SurfaceAddress next)
{
    assert(SurfaceContractSameRegion(contract, first, next));
    SurfaceMapCell firstCell;
    SurfaceMapCell nextCell;
    assert(SurfaceAddressCanonicalMapCell(first, &firstCell));
    assert(SurfaceAddressCanonicalMapCell(next, &nextCell));
    assert(RuntimeRegionCoordinate(firstCell.x) !=
           RuntimeRegionCoordinate(nextCell.x));

    HydrologyRuntime hydrology;
    assert(HydrologyRuntimeInit(&hydrology, NULL));
    assert(HydrologyRuntimeBindAddress(&hydrology, first));
    int gridX = (firstCell.x -
        RuntimeRegionCoordinate(firstCell.x) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    int gridZ = (firstCell.z -
        RuntimeRegionCoordinate(firstCell.z) *
            HYDROLOGY_RUNTIME_REGION_SIZE) /
        (HYDROLOGY_RUNTIME_REGION_SIZE / HYDROLOGY_RUNTIME_GRID_SIZE);
    assert(HydrologyRuntimeAddPrecipitationCell(
        &hydrology, gridX, gridZ, 1.0f));

    assert(HydrologyRuntimeBindAddress(&hydrology, next));
    assert(hydrology.location.regionX ==
           RuntimeRegionCoordinate(nextCell.x));
    assert(hydrology.location.regionZ ==
           RuntimeRegionCoordinate(nextCell.z));
    HydrologyCell resetCell;
    assert(HydrologyRuntimeQueryCell(
        &hydrology, gridX, gridZ, &resetCell));
    assert(resetCell.surfaceWaterDepthM == 0.0f);
    HydrologyRuntimeFeedback feedback;
    assert(!HydrologyRuntimeFeedbackAtAddress(
        &hydrology, first, &feedback));
    assert(HydrologyRuntimeFeedbackAtAddress(
        &hydrology, next, &feedback));
    HydrologyRuntimeFree(&hydrology);
}

static void TestLegacyContract(void)
{
    ResetWorldMemory();
    WorldSurfaceTopologyPolicy policy = WORLD_SURFACE_TOPOLOGY_DEFAULT;
    assert(WorldInstallTopologyPolicy(policy));
    WorldSetSeed(0x12345678u);
    WorldSurfaceSnapshot snapshot = Snapshot(
        WORLD_SURFACE_PLANET, (SurfaceTopologyVersion)SURFACE_TOPOLOGY_MAP_V1,
        77u, 0x12345678u, 0, 0);
    SurfaceContract *contract = SurfaceContractCreate(
        &snapshot, TERRAIN_VARIED, WorldNextSurfaceGeneration());
    assert(contract && SurfaceContractIsValid(contract));
    assert(strcmp(SurfaceContractBackendName(contract), "legacy-map") == 0);
    assert(SurfaceContractBodyId(contract) == 77u);
    assert(WorldInstallSurfaceSnapshotWithContract(&snapshot, contract));
    assert(WorldCurrentSurfaceContract() == contract);

    SurfaceAddress address = SurfaceAddressFromMapCoordinates(77u, 100.0f, 100.0f, 0);
    SurfaceAddress sameRegion = SurfaceAddressFromMapCoordinates(
        77u, 127.0f, 127.0f, 0);
    SurfaceAddress twin = SurfaceAddressFromMapCoordinates(77u, 260.0f, 100.0f, 0);
    assert(SurfaceContractAddressIsValid(address));
    assert(SurfaceContractAddressIsValid(twin));
    assert(!SurfaceContractCellIsKnown(contract, address));

    SurfaceMapCell canonical;
    assert(SurfaceAddressCanonicalMapCell(address, &canonical));
    int primaryCx, primaryCz, lx, lz;
    WorldToChunkLocal(canonical.x, canonical.z,
                      &primaryCx, &primaryCz, &lx, &lz);
    (void)lx;
    (void)lz;
    SurfaceMapCell twinCanonical;
    assert(SurfaceAddressCanonicalMapCell(twin, &twinCanonical));
    int twinCx, twinCz;
    WorldToChunkLocal(twinCanonical.x, twinCanonical.z,
                      &twinCx, &twinCz, &lx, &lz);
    assert(primaryCx != twinCx || primaryCz != twinCz);

    LegacyChunkLayout layout = {
        .primaryCx = primaryCx,
        .primaryCz = primaryCz,
        .twinCx = twinCx,
        .twinCz = twinCz,
        .sectionY = SurfaceSectionYFromBlockY(address.radial)
    };
    InstallLegacyFixtureChunks(&layout);
    assert(SurfaceContractCellIsKnown(contract, address));

    SurfaceContractFixture fixture = {
        .contract = contract,
        .primary = address,
        .twin = twin,
        .hasTwin = true,
        .reload = InstallLegacyFixtureChunks,
        .reloadContext = &layout
    };
    SurfaceContractFixtureAssert(&fixture);
    AssertWorldCellFacade(contract, address, true);
    AssertRegionRuntimeFacade(contract, address, sameRegion, twin);
    assert(!SurfaceContractSupportsPhysicalCoverage(contract));
    assert(!SurfaceContractSupportsPhysicalRaycast(contract));
    assert(!SurfaceContractSupportsPhysicalPose(contract));
}

static SurfaceMapCell CheckHydrologySample(SurfaceAddress bound)
{
    SurfaceMapCell sample;
    assert(HydrologyRuntimeGlobalSampleMapCell(&sample));
    SurfaceAddress address = SurfaceAddressFromMapCoordinates(bound.bodyId, sample.x, sample.z, 0);
    assert(address.face == bound.face);
    HydrologyRuntimeFeedback feedback;
    assert(HydrologyRuntimeGlobalFeedbackAtAddress(address, &feedback) && feedback.active);
    return sample;
}

static void TestCubeHydrologySamples(void)
{
    SurfaceAddress seam = SurfaceAddressFromMapCoordinates(0, SURFACE_FACE_BLOCKS/2 - 1, 1, 0);
    SurfaceAddress center = SurfaceAddressFromMapCoordinates(0, SURFACE_FACE_BLOCKS/2 + 64, 64, 0);
    assert(seam.face != center.face);
    assert(HydrologyRuntimeGlobalReset(NULL));
    assert(HydrologyRuntimeGlobalBindAddress(seam));
    CheckHydrologySample(seam);
    uint64_t generation = HydrologyRuntimeGlobalGeneration();
    assert(HydrologyRuntimeGlobalBind(0, SURFACE_FACE_BLOCKS/2 + 64, 64));
    assert(HydrologyRuntimeGlobalGeneration() != generation);
    CheckHydrologySample(center);
    HydrologyRuntimeFeedback feedback;
    assert(!HydrologyRuntimeGlobalFeedbackAtAddress(seam, &feedback));
    generation = HydrologyRuntimeGlobalGeneration();
    assert(HydrologyRuntimeGlobalBind(0, SURFACE_FACE_BLOCKS/2 + 64, 64));
    assert(HydrologyRuntimeGlobalGeneration() == generation);
    assert(HydrologyRuntimeGlobalBindAddress(seam));
    assert(HydrologyRuntimeGlobalGeneration() != generation);
    assert(!HydrologyRuntimeGlobalFeedbackAtAddress(center, &feedback));
    generation = HydrologyRuntimeGlobalGeneration();
    assert(HydrologyRuntimeGlobalBindAddress(seam));
    assert(HydrologyRuntimeGlobalGeneration() == generation);

    /* At the tip of this face the old post-load scan chose a different
       cell near the very end of a 128x128 search. */
    SurfaceAddress tip = SurfaceAddressFromMapCoordinates(0, 127, SURFACE_FACE_BLOCKS/2 - 1, 0);
    assert(HydrologyRuntimeGlobalBindAddress(tip));
    SurfaceMapCell before = CheckHydrologySample(tip);
    FILE *save = tmpfile();
    assert(save && HydrologyRuntimeGlobalSaveState(save));
    assert(HydrologyRuntimeGlobalBindAddress(center));
    rewind(save);
    assert(HydrologyRuntimeGlobalLoadState(save));
    SurfaceMapCell after = CheckHydrologySample(tip);
    assert(before.x == after.x && before.z == after.z);
    fclose(save);
    HydrologyRuntimeGlobalFree();
}

static void TestLodTopology(void)
{
    // Adjacent flat columns can merge all the way to 8. A bridge over a
    // channel, a pillar, a tree or missing height data veto every ancestor.
    for (int fixture = 0; fixture < 6; fixture++) {
        SurfaceLodPatch *patch = calloc(1, sizeof(*patch));
        assert(patch);
        patch->width = 8;
        patch->columns = calloc(64, sizeof(*patch->columns));
        patch->runs = calloc(64*5, sizeof(*patch->runs));
        assert(patch->columns && patch->runs);
        for (int i = 0; i < 64; i++) {
            SurfaceLodRun *r = patch->runs + i*5;
            r[0] = (SurfaceLodRun){0, 6, BLOCK_STONE, 0, 0};
            r[1] = (SurfaceLodRun){6, 16, BLOCK_AIR, 0, 0};
            unsigned n = 2;
            if (i == 0) {
                if (fixture == 1) {
                    r[0].top = 2;
                    r[1] = (SurfaceLodRun){2, 3, BLOCK_AIR, 255, 0};
                    r[2] = (SurfaceLodRun){3, 5, BLOCK_AIR, 0, 0};
                    r[3] = (SurfaceLodRun){5, 6, BLOCK_STONE, 0, 0};
                    r[4] = (SurfaceLodRun){6, 16, BLOCK_AIR, 0, 0};
                    n = 5;
                } else if (fixture == 2) r[0].top = r[1].bottom = 10;
                else if (fixture == 3) r[0].root = 1;
                else if (fixture == 4) r[1].bottom++;
                else if (fixture == 5) r[0] = (SurfaceLodRun){0, 6, BLOCK_AIR, 255, 0};
            }
            patch->columns[i] = (SurfaceLodColumn){i*5,n};
        }
        assert(SurfaceLodBuildLevels(patch));
        for (int i = 1; i < SURFACE_LOD_LEVELS; i++)
            assert(patch->levels[i][0].uniform == (fixture == 0));
        assert(patch->levels[2][1].uniform);
        if (fixture == 1) {
            SurfaceLodColumn bridge = patch->levels[0][0].column;
            assert(SurfaceLodMaterial(SurfaceLodAt(patch, bridge, 2)) == BLOCK_WATER);
            assert(SurfaceLodMaterial(SurfaceLodAt(patch, bridge, 4)) == BLOCK_AIR);
            assert(SurfaceLodMaterial(SurfaceLodAt(patch, bridge, 5)) == BLOCK_STONE);
        }
        SurfaceLodRelease(patch);
    }
}

static void CheckWalls(FarCell cave, FarCell arch)
{
    FarWall walls[FAR_MAX_WALLS];
    int count = FarWalls(cave,arch,walls);
    assert(count <= FAR_MAX_WALLS);
    for (int y=SURFACE_MIN_Y; y<SURFACE_MAX_Y_EXCLUSIVE; ++y) {
        BlockType own = FarMaterial(cave,y), other = FarMaterial(arch,y);
        bool visible = own != BLOCK_AIR && (other == BLOCK_AIR ||
                       (own!=BLOCK_WATER && other==BLOCK_WATER));
        if (own==BLOCK_WATER && y>=cave.bed && y<arch.water) visible=false;
        int hits = 0;
        for (int i=0; i<count; ++i)
            if (y>=walls[i].low && y<walls[i].high) {
                assert(own == walls[i].block);
                hits++;
            }
        assert(hits == (int)visible);
    }
}

// Compare complete profiles, including pool water and both sides of a
// detached rock, to the actual cell generator. No synthetic spans here.
static void TestKarstProfile(const TerrainCubeContext *ctx, SurfaceAddress a, bool shaft)
{
    TerrainCubeColumn column;
    FarCell far;
    assert(TerrainCubeSampleColumn(ctx,a,&column) && FarSampleCell(ctx,a,1,&far));
    const TerrainLayers *t = &column.terrain.strata.layers;
    assert(t->cavities == (shaft ? 1 : 2) && t->count == t->cavities+1);
    assert(t->lowerMask == 1 && t->shaftMask == (shaft ? 1 : 0));
    assert(far.layers.lowerMask == t->lowerMask && far.layers.shaftMask == t->shaftMask);
    assert(TerrainLayersFit(t,far.bed,far.water));
    TerrainLayer lake = t->spans[0], island = t->spans[t->cavities];
    assert(lake.low+40 < lake.waterEnd && lake.waterEnd+150 < lake.high);
    assert(island.low > far.bed+500 && island.high > island.low+200);
    if (!shaft) assert(t->spans[1].low > lake.high && t->spans[1].low == t->spans[1].waterEnd);
    else assert(lake.high-lake.waterEnd > 400);
    for (int y=lake.low-2; y<=island.high+1; ++y) {
        BlockType block;
        assert(TerrainCubeBlock(ctx,&column,y,&block));
        BlockType remote = FarMaterial(far,y);
        assert((block == BLOCK_WATER) == (y>=lake.low && y<lake.waterEnd));
        assert((block == BLOCK_AIR) == (remote == BLOCK_AIR));
        assert((block == BLOCK_WATER) == (remote == BLOCK_WATER));
    }
    for (int step=2; step<=32; step*=2) {
        FarCell coarse;
        assert(FarSampleCell(ctx,a,step,&coarse));
        assert(coarse.layers.count > coarse.layers.cavities && coarse.layers.lowerMask);
        assert(coarse.layers.spans[0].waterEnd == lake.waterEnd);
        assert(FarMaterial(coarse,lake.waterEnd) == BLOCK_AIR);
        assert(FarMaterial(coarse,lake.waterEnd-1) == BLOCK_WATER);
        CheckWalls(far,coarse);
        CheckWalls(coarse,far);
    }
}

// Walk from the open collapse to the lake. Check every radial along the
// flight path and both sides of the wall where the roof starts again.
static void TestKarstShore(const TerrainCubeContext *ctx)
{
    const int lake = -197;
    bool roof = false, wet = false;
    FarCell last = {0};
    int previous = 0;
    for (int u=252439; u<=252548; ++u) {
        SurfaceAddress a = {0,0,u,224599,0};
        TerrainCubeColumn column;
        FarCell far;
        assert(TerrainCubeSampleColumn(ctx,a,&column) && FarSampleCell(ctx,a,1,&far));
        const SurfaceTerrainSample *s = &column.terrain;
        assert(s->strata.kind == PROVINCE_KARST);
        const TerrainLayers *layers = &s->strata.layers;
        int floor, high;
        if (!layers->cavities) {
            assert(!roof && !s->landform.hasWater && !s->bathymetry.waterDepth);
            floor = (int)lroundf(s->elevation)+1;
            high = 375;
            assert(floor > lake && floor <= lake+5 && far.water == floor);
        } else {
            assert(layers->lowerMask == 1 && !layers->shaftMask);
            if (!roof) {
                CheckWalls(far,last);
                CheckWalls(last,far);
                roof = true;
            }
            TerrainLayer passage = layers->spans[0];
            floor = passage.low;
            high = passage.high;
            assert(high > lake+80 && passage.waterEnd == (floor>lake ? floor : lake));
            if (floor<lake) wet = true;
        }
        // A full block up exceeds the half-step supported by walkers.
        if (u<=252500) assert(floor==lake+4);
        if (u>252439) assert(abs(floor-previous)<=1);
        for (int y=floor-1; y<high; ++y) {
            BlockType block;
            assert(TerrainCubeBlock(ctx,&column,y,&block));
            BlockType remote = FarMaterial(far,y);
            bool water = y>=floor && y<lake;
            bool air = y>=floor && y>=lake;
            assert((block==BLOCK_AIR)==air && (remote==BLOCK_AIR)==air);
            assert((block==BLOCK_WATER)==water && (remote==BLOCK_WATER)==water);
        }
        // A coarser neighbour must keep the landing open, the shelf
        // dry under its roof and the same waterline inside the lake.
        if (u==252439 || u==252489 || u==252530) {
            for (int step=2; step<=32; step*=2) {
                FarCell coarse;
                assert(FarSampleCell(ctx,a,step,&coarse));
                assert((coarse.layers.cavities != 0) == roof);
                assert(FarMaterial(coarse,lake+4) == BLOCK_AIR);
                assert((FarMaterial(coarse,lake-1) == BLOCK_WATER) == wet);
                CheckWalls(far,coarse);
                CheckWalls(coarse,far);
            }
        }
        previous = floor;
        last = far;
    }
    assert(roof && wet && previous < lake-8);
}

static void TestLayeredColumn(const TerrainCubeContext *context)
{
    TerrainCubeColumn col;
    assert(TerrainCubeSampleColumn(context,(SurfaceAddress){0,0,255953,227549,0},&col));
    // Deep karst walls should repeat the beds exposed higher in the same column.
    col.terrain = (SurfaceTerrainSample){.elevation=399,.seaLevel=80,
        .strata={.kind=PROVINCE_KARST}};
    assert(TerrainLayersAddCavity(&col.terrain.strata.layers,-340,-250,-290));
    for (int y=-182; y<0; ++y) {
        BlockType deep, shallow;
        assert(TerrainCubeBlock(context,&col,y,&deep));
        assert(TerrainCubeBlock(context,&col,y+182,&shallow));
        assert(deep==shallow);
    }

    TerrainLayers layers = {0};
    assert(!TerrainLayersAddCavity(&layers,SURFACE_MIN_Y,0,-1));
    assert(!TerrainLayersAddCavity(&layers,-40,0,1));
    assert(!TerrainLayersAddCavity(&layers,5,5,5));
    assert(TerrainLayersAddCavity(&layers,-1600,0,-350));
    assert(!TerrainLayersAddCavity(&layers,-1,20,1));
    assert(!TerrainLayersAddCavity(&layers,0,20,1));
    assert(TerrainLayersAddCavity(&layers,110,391,110));
    assert(!TerrainLayersAddRock(&layers,500,SURFACE_MAX_Y_EXCLUSIVE+1));
    assert(TerrainLayersAddRock(&layers,1800,2150));
    assert(!TerrainLayersAddRock(&layers,2900,3000));
    assert(TerrainLayersFit(&layers,400,450));
    assert(!TerrainLayersFit(&layers,391,450));
    assert(!TerrainLayersFit(&layers,400,1800));
    TerrainLayers invalid = layers;
    invalid.count = 255;
    assert(!TerrainLayersFit(&invalid,400,450));
    invalid = layers;
    invalid.spans[0].waterEnd = 1;
    assert(!TerrainLayersFit(&invalid,400,450));
    invalid = layers;
    invalid.lowerMask = 4;
    assert(!TerrainLayersFit(&invalid,400,450));
    invalid.lowerMask = 1;
    invalid.shaftMask = 2;
    assert(!TerrainLayersFit(&invalid,400,450));
    TerrainLayers erosion = layers;
    erosion.lowerMask = erosion.shaftMask = 1;
    assert(TerrainLayersErode(&erosion,394)==394 && erosion.cavities==2);
    assert(TerrainLayersErode(&erosion,393)==109 && erosion.cavities==1);
    assert(TerrainLayersErode(&erosion,2)==-1601 && !erosion.cavities);
    assert(erosion.count==1 && erosion.spans[0].low==1800);
    assert(!erosion.lowerMask && !erosion.shaftMask);
    erosion = layers;
    erosion.spans[1].low = 2;
    assert(TerrainLayersErode(&erosion,391)==-1601 && !erosion.cavities);

    col.terrain = (SurfaceTerrainSample){.elevation=399,.seaLevel=449,
        .strata={.kind=PROVINCE_KARST,.layers=layers}};
    FarCell far = {.bed=400,.water=450,.block=BLOCK_STONE,.layers=layers};
    SurfaceContractSample sample;
    assert(SurfaceContractSampleFromTerrain(&col.terrain,false,PLANET_BIOME_PLAINS,&sample));
    assert(sample.elevation==399 && sample.layers.count==3 && sample.layers.cavities==2);
    for (int y=-1601; y<=2150; ++y) {
        BlockType actual;
        assert(TerrainCubeBlock(context,&col,y,&actual));
        BlockType farBlock = FarMaterial(far,y);
        bool water = (y>=-1600 && y< -350) || (y>=400 && y<450);
        bool air = (y>=-350 && y<0) || (y>=110 && y<391) ||
            (y>=450 && y<1800) || y>=2150;
        assert((actual==BLOCK_AIR)==air && (farBlock==BLOCK_AIR)==air);
        assert((actual==BLOCK_WATER)==water && (farBlock==BLOCK_WATER)==water);
        BlockType ground;
        bool overridden = TerrainLayersBlock(&sample.layers,y,&ground);
        assert(overridden == ((y>=-1600 && y<0) || (y>=110 && y<391) || (y>=1800 && y<2150)));
        if (overridden) assert(ground==actual);
    }
    FarCell other = {.bed=407,.water=430,.block=BLOCK_SNOW,.iceDepth=73,
                     .air=0x55555555u,.flooded=0xaaaaaaaau};
    assert(TerrainLayersAddCavity(&other.layers,-1900,-40,-40));
    assert(TerrainLayersAddCavity(&other.layers,288,393,384));
    assert(TerrainLayersAddRock(&other.layers,1930,2280));
    far.air = 0x92492492u;
    far.flooded = 0x24924924u;
    CheckWalls(far,other);
    CheckWalls(other,far);
    CheckWalls(far,far);
    FarCell coast = {.bed=0,.water=2000,.block=BLOCK_STONE};
    CheckWalls(far,coast);
    CheckWalls(coast,far);
}

// A single-height cliff used to seal every entrance. Compare actual
// sampled voids with generation and check both directions of a cave seam.
static void TestFarCaves(const TerrainCubeContext *context)
{
    unsigned gaps = 0;
    for (int f = 0; f < SURFACE_FACE_COUNT; f++) {
        for (int i = 0; i < 64; i++) {
            SurfaceAddress a = {0,f, (i*313)%SURFACE_FACE_BLOCKS, (i*67)%SURFACE_FACE_BLOCKS,0};
            TerrainCubeColumn column;
            FarCell cell;
            assert(TerrainCubeSampleColumn(context,a,&column) && FarSampleCell(context,a,1,&cell));
            for (int d = 0; d <= FAR_DEPTH; d++) {
                int y = cell.bed-1-d;
                BlockType actual;
                if (y < TERRAIN_CUBE_MIN_RADIAL) continue;
                assert(TerrainCubeBlock(context,&column,y,&actual));
                BlockType far = FarMaterial(cell,y);
                assert((actual == BLOCK_AIR) == (far == BLOCK_AIR));
                assert((actual == BLOCK_WATER) == (far == BLOCK_WATER));
                gaps += actual == BLOCK_AIR;
            }
        }
    }
    assert(gaps);
    FarCell cliff = {.bed=100,.water=100,.block=BLOCK_STONE,.air=0x1cu,.flooded=0x20u};
    FarCell valley = {.bed=90,.water=90,.block=BLOCK_STONE};
    FarWall walls[FAR_MAX_WALLS];
    FarCell snow = {.bed=100,.water=100,.block=BLOCK_SNOW};
    FarCell glacier = {.bed=600,.water=600,.block=BLOCK_SNOW,.iceDepth=362};
    assert(FarWalls(glacier,valley,walls) == 3);
    assert(walls[0].low == 599 && walls[0].block == BLOCK_SNOW);
    assert(walls[1].low == 238 && walls[1].high == 599 && walls[1].block == BLOCK_PACKED_ICE);
    assert(walls[2].low == 90 && walls[2].high == 238 && walls[2].block == BLOCK_STONE);
    FarCell arch = {.bed=1450,.water=1450,.block=BLOCK_STONE};
    assert(TerrainLayersAddCavity(&arch.layers,320,1088,320));
    assert(FarWalls(arch,valley,walls)==2);
    assert(walls[0].low==1088 && walls[0].high==1450);
    assert(walls[1].low==90 && walls[1].high==320);
    FarCell cave = {.bed=1520,.water=1520,.block=BLOCK_STONE};
    assert(TerrainLayersAddCavity(&cave.layers,260,744,260));
    assert(FarWalls(cave,arch,walls)==2);
    assert(walls[0].low==1450 && walls[0].high==1520);
    assert(walls[1].low==744 && walls[1].high==1088);
    assert(FarWalls(arch,cave,walls)==1 && walls[0].low==260 && walls[0].high==320);
    assert(!FarWalls(arch,arch,walls));
    // Compare the interval walker against a dense reference that also
    // includes a surface cave, an ice layer and a shallow pool.
    arch.air = 0x0313;
    cave.iceDepth = 307;
    cave.water += 25;
    CheckWalls(cave,arch);
    CheckWalls(arch,cave);
    assert(FarWalls(snow,valley,walls) == 2);
    assert(walls[0].low == 90 && walls[0].high == 99 && walls[0].block == BLOCK_STONE);
    assert(walls[1].low == 99 && walls[1].high == 100 && walls[1].block == BLOCK_SNOW);
    FarCell ledge = {.bed=99,.water=99,.block=BLOCK_STONE};
    assert(FarWalls(snow,ledge,walls) == 1 && walls[0].block == BLOCK_SNOW);
    int n = FarWalls(cliff,valley,walls);
    assert(n == 3 && walls[0].low == 97 && walls[0].high == 100);
    assert(walls[1].block == BLOCK_WATER && walls[1].low == 93 && walls[1].high == 94);
    assert(walls[2].low == 90 && walls[2].high == 93);
    assert(!FarWalls(valley,cliff,walls) && !FarWalls(cliff,cliff,walls));
    FarCell back = {.bed=100,.water=100,.block=BLOCK_STONE};
    assert(FarWalls(back,cliff,walls) == 1 && walls[0].low == 93 && walls[0].high == 97);
    FarCell high = {.bed=8510, .water=8510, .block=BLOCK_SNOW, .air=1};
    FarCell trench = {.bed=-10730, .water=81, .block=BLOCK_STONE, .air=3};
    assert(FarWalls(high,trench,walls) == 3);
    assert(walls[0].low == 8509 && walls[0].block == BLOCK_SNOW);
    assert(walls[1].low == -10730 && walls[1].high == 8508);
    assert(walls[2].low == -10733 && walls[2].high == -10731);
    // Do not extend a transparent ocean wall down through a neighboring
    // aquifer. The sea already covers these heights on both sides.
    valley.water = cliff.water = 105;
    assert(!FarWalls(valley,cliff,walls));
}

// Check the actual mesh on all six faces, including seams at the cube corners.
// The atlas doubles as a local coordinate reference for each projected corner.
static void CheckFarCap(const Mesh *mesh, SurfaceVector anchor, SurfaceAddress a,
                        int step, int height, BlockType block, bool ceiling, int expected)
{
    Vector2 uv[6];
    AtlasUVs(TextureForBlockFace(block,2),uv);
    double area = 0;
    int count = 0;
    for (int i=0; i<mesh->vertexCount; i+=3) {
        const float *n = mesh->normals + i*3;
        SurfaceVector normal = {n[0],n[1],n[2]};
        double facing = SurfaceVectorDot(normal,SurfaceVectorNormalize(anchor));
        if (fabs(facing) < .5) continue;
        const float *v = mesh->vertices+i*3;
        SurfaceVector corner = SurfaceVectorAdd(anchor,(SurfaceVector){v[0],v[1],v[2]});
        if (lround(SurfaceVectorLength(corner)-SURFACE_RADIUS_BLOCKS) != height) continue;
        assert((ceiling ? -facing : facing) > .9999);
        double u[3], w[3];
        for (int k=0; k<3; ++k) {
            const float *t = mesh->texcoords+(i+k)*2;
            u[k] = (t[0]-uv[0].x)/(uv[2].x-uv[0].x);
            w[k] = (t[1]-uv[0].y)/(uv[2].y-uv[0].y);
            SurfaceCoordinates c = {a.face,a.u+round(2*step*u[k])*.5,
                                     a.v+round(2*step*w[k])*.5,height};
            SurfaceVector expectedPoint;
            assert(SurfacePointFromCoordinates(c,&expectedPoint));
            SurfaceVector point = SurfaceVectorAdd(anchor,(SurfaceVector){v[3*k],v[3*k+1],v[3*k+2]});
            assert(SurfaceVectorLength(SurfaceVectorSubtract(point,expectedPoint)) < .001);
        }
        area += fabs((u[1]-u[0])*(w[2]-w[0])-(u[2]-u[0])*(w[1]-w[0]))*.5;
        ++count;
    }
    assert(count == expected && fabs(area-1) < .0001);
}

static void TestFarCaps(const TerrainCubeContext *ctx)
{
    FarCell cell = {.bed=4320,.water=4321,.block=BLOCK_STONE};
    assert(TerrainLayersAddCavity(&cell.layers,3800,4040,3800));
    for (int f=0; f<SURFACE_FACE_COUNT; ++f) {
        for (int step=1; step<=128; step*=2) {
            SurfaceAddress a = {0,f,SURFACE_FACE_BLOCKS-step,0,0};
            for (int split=-1; split<(step==1 ? 0 : 4); ++split) {
                int edges[4] = {step,step,step,step};
                if (split >= 0) edges[split] = step/2;
                int triangles = split >= 0 ? 5 : step <= 64 ? 2 : 4;
                SurfaceVector anchor;
                Mesh land, water;
                FarTestCell(ctx,a,step,cell,edges,&anchor,&land,&water);
                CheckFarCap(&land,anchor,a,step,4320,BLOCK_STONE,false,triangles);
                CheckFarCap(&land,anchor,a,step,3800,BLOCK_STONE,false,triangles);
                CheckFarCap(&land,anchor,a,step,4040,BLOCK_STONE,true,triangles);
                CheckFarCap(&water,anchor,a,step,4321,BLOCK_WATER,false,triangles);
                FreeMeshData(&land);
                FreeMeshData(&water);
            }
        }
    }
}

// The gorge cuts through a natural chamber that descends out of the
// shallow mask. A solid neighbour must emit the back wall even if both
// beds stand hundreds of metres above the line of sight.
static void TestCliffPassage(const TerrainCubeContext *ctx)
{
    SurfaceAddress mouth = {0,2,102867,195423,1698};
    SurfaceAddress deep = {0,2,102876,195327,1703};
    SurfaceAddress before = {0,2,102878,195299,1705};
    SurfaceAddress wall = {0,2,102878,195298,1705};
    SurfaceAddress cells[] = {mouth,deep,before,wall};
    FarCell cave[4];
    for (int i=0; i<4; ++i) {
        SurfaceAddress a = cells[i];
        TerrainCubeColumn col;
        BlockType block;
        assert(TerrainCubeSampleColumn(ctx,a,&col) && TerrainCubeBlock(ctx,&col,a.radial,&block));
        assert((block == BLOCK_AIR) == (i != 3));
        assert(FarSampleCell(ctx,a,1,&cave[i]));
        assert(cave[i].bed-a.radial > (i ? 250 : 0));
        assert((FarMaterial(cave[i],a.radial) == BLOCK_AIR) == (i != 3));
        assert(TerrainLayersFit(&cave[i].layers,cave[i].bed,cave[i].water));
    }
    // Approach the same gallery at a lower angle. The connected tunnel
    // crosses a chunk edge before it ends at a different rock face.
    SurfaceAddress tunnel = {0,2,102852,195296,1712};
    SurfaceAddress end = {0,2,102852,195295,1712};
    SurfaceAddress pair[] = {tunnel,end};
    for (int i=0; i<2; ++i) {
        SurfaceCubeChunkKey k;
        TerrainCubeColumn col;
        BlockType actual;
        Chunk side = {0};
        SurfaceAddress a = pair[i];
        assert(TerrainCubeSampleColumn(ctx,a,&col) && TerrainCubeBlock(ctx,&col,a.radial,&actual));
        assert((actual == BLOCK_AIR) == !i);
        assert(SurfaceCubeChunkAt(a,&k) && TerrainCubeGenerateChunk(ctx,k,&side));
        assert(ChunkTerrainSectionIsResolved(&side,SurfaceSectionYFromBlockY(a.radial)));
        assert(ChunkGetLocalBlock(&side,a.u%CHUNK_SIZE,a.radial,a.v%CHUNK_SIZE) == actual);
        ChunkClearBlockStorage(&side);
    }
    SurfaceCubeChunkKey key;
    Chunk chunk = {0};
    assert(SurfaceCubeChunkAt(wall,&key));
    assert(TerrainCubeGenerateChunk(ctx,key,&chunk));
    assert(ChunkTerrainSectionIsResolved(&chunk,SurfaceSectionYFromBlockY(wall.radial)));
    assert(ChunkGetLocalBlock(&chunk,before.u%CHUNK_SIZE,before.radial,before.v%CHUNK_SIZE) == BLOCK_AIR);
    assert(ChunkGetLocalBlock(&chunk,wall.u%CHUNK_SIZE,wall.radial,wall.v%CHUNK_SIZE) != BLOCK_AIR);
    ChunkClearBlockStorage(&chunk);
    FarWall walls[FAR_MAX_WALLS];
    int n = FarWalls(cave[3],cave[2],walls), hits = 0;
    for (int i=0; i<n; ++i)
        hits += walls[i].low <= wall.radial && wall.radial < walls[i].high;
    assert(hits == 1);
    CheckWalls(cave[3],cave[2]);
    CheckWalls(cave[2],cave[3]);
    for (int step=2; step<=8; step*=2) {
        FarCell coarse;
        assert(FarSampleCell(ctx,deep,step,&coarse));
        assert(FarMaterial(coarse,deep.radial) == BLOCK_AIR);
        CheckWalls(coarse,cave[1]);
        CheckWalls(cave[1],coarse);
    }
}

static void TestFarCliffBeds(const TerrainCubeContext *ctx)
{
    // In the rift a single four-cell step exposes granite, shale and
    // limestone. The surface sample alone used to colour all forty metres.
    SurfaceAddress cliff = {0,0,76414,129202,0}, foot = cliff;
    foot.v += 4;
    FarCell rock, below;
    assert(FarSampleCell(ctx,cliff,4,&rock) && FarSampleCell(ctx,foot,4,&below));
    assert(rock.bed == 2799 && below.bed == 2759);
    FarWall walls[FAR_MAX_WALLS];
    int count = FarWalls(rock,below,walls);
    assert(count == 3);
    CheckWalls(rock,below);
    for (int step=1; step<=32; step*=2) {
        TerrainCubeColumn col;
        assert(TerrainCubeSampleColumnAtStep(ctx,FarSampleAddress(cliff,step),step,&col));
        assert(FarSampleCell(ctx,cliff,step,&rock));
        assert(col.terrain.strata.kind == PROVINCE_RIFT);
        for (int y=rock.bed-320; y<rock.bed; ++y) {
            BlockType block;
            assert(TerrainCubeBlock(ctx,&col,y,&block));
            assert(FarMaterial(rock,y) == block);
        }
        // Test the full sequence and its transition into deep rock, then
        // interrupt a bed with a neighbour's cave and detached rock.
        FarCell low = {.bed=rock.bed-481,.water=rock.bed-411,.block=BLOCK_STONE};
        CheckWalls(rock,low);
        assert(TerrainLayersAddRock(&low.layers,rock.bed-189,rock.bed-33));
        CheckWalls(rock,low);
        FarCell ridge = {.bed=rock.bed+3,.water=rock.bed+3,.block=BLOCK_STONE};
        assert(TerrainLayersAddCavity(&ridge.layers,rock.bed-210,rock.bed-40,rock.bed-60));
        CheckWalls(rock,ridge);
    }
}

static void TestFarCoast(const TerrainCubeContext *ctx)
{
    FarCell rock, channel, coarse, edge;
    SurfaceAddress stack = {0,0,1697,220243,0};
    assert(FarSampleCell(ctx,stack,1,&rock));
    assert(rock.bed > HOME_SEA_LEVEL + 20 && rock.water == rock.bed);
    assert(FarSampleCell(ctx,(SurfaceAddress){0,0,1676,220243,0},1,&channel));
    assert(channel.bed < channel.water && channel.water == HOME_SEA_LEVEL+1);

    // The surf reaches the cave across this pair of adjacent columns.
    // A false wall at the waterline would seal it at the chunk LOD seam.
    FarCell mouth, outside;
    assert(FarSampleCell(ctx,(SurfaceAddress){0,0,18241,251980,0},1,&outside));
    assert(FarSampleCell(ctx,(SurfaceAddress){0,0,18242,251980,0},1,&mouth));
    assert(outside.bed < HOME_SEA_LEVEL && mouth.layers.cavities == 1);
    assert(mouth.layers.spans[0].waterEnd == outside.water);
    assert(mouth.layers.spans[0].high >= HOME_SEA_LEVEL+18);
    for (int y=HOME_SEA_LEVEL-5; y<=HOME_SEA_LEVEL+12; ++y) {
        BlockType b = y <= HOME_SEA_LEVEL ? BLOCK_WATER : BLOCK_AIR;
        assert(FarMaterial(mouth,y) == b && FarMaterial(outside,y) == b);
    }
    CheckWalls(outside,mouth);
    CheckWalls(mouth,outside);

    // In a 128-cell square the old point sample magnified one narrow
    // stack into an entire island. The neighbour sees the same sea or ice.
    SurfaceAddress sample = {0,2,95024,180516,0};
    assert(SurfaceAddressEqual(sample,FarSampleAddress(sample,128)));
    assert(FarSampleCell(ctx,sample,1,&rock) && rock.bed > HOME_SEA_LEVEL+15);
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(sample,&key) && TerrainCubeColumnsPrime(ctx,key));
    TerrainCubeColumn close, mid, far;
    assert(TerrainCubeSampleColumn(ctx,sample,&close));
    assert(TerrainCubeSampleColumnAtStep(ctx,sample,16,&mid));
    assert(TerrainCubeSampleColumnAtStep(ctx,sample,128,&far));
    assert(close.terrain.elevation > mid.terrain.elevation);
    assert(mid.terrain.elevation > far.terrain.elevation);
    assert(FarSampleCell(ctx,sample,128,&coarse));
    assert(FarSampleCell(ctx,sample,1,&edge) && edge.bed == rock.bed);
    TerrainCubeColumnsDrop();
    assert(coarse.bed <= HOME_SEA_LEVEL+1 && coarse.water == HOME_SEA_LEVEL+1);
    SurfaceAddress corner = sample;
    corner.u &= ~127;
    corner.v |= 127;
    assert(FarSampleCell(ctx,corner,128,&edge));
    assert(edge.bed == coarse.bed && edge.water == coarse.water && edge.block == coarse.block);
    assert(!FarSampleCell(ctx,corner,0,&edge));
    assert(!FarSampleCell(ctx,corner,3,&edge));

    // An offshore caldera is thousands of metres wide and must survive.
    SurfaceAddress rim = {0,5,131056,33641,0};
    assert(FarSampleCell(ctx,rim,128,&coarse));
    assert(FarSampleCell(ctx,FarSampleAddress(rim,128),1,&rock));
    assert(coarse.bed > 1600 && coarse.bed == rock.bed && coarse.block == rock.block);
}

static void TestFlightSky(const WorldSurfaceSnapshot *snapshot)
{
    SurfaceContract *contract = SurfaceContractCreate(snapshot, TERRAIN_VARIED, 1);
    assert(contract);
    // The forest departure with one worker stalled here at 610.7 m.
    // None of these columns have to be generated to prove clearance.
    SurfaceAddress a = SurfaceAddressFromMapCoordinates(0, 310621.9375f, 166577.34375f, 610);
    for (int du = -4; du <= 4; ++du) for (int dv = -4; dv <= 4; ++dv) {
        SurfaceAddress air = a;
        air.u += du;
        air.v += dv;
        SurfaceContractSample sample;
        assert(!SurfaceContractCellIsKnown(contract, air));
        assert(SurfaceContractSampleAt(contract, air, &sample));
        assert(sample.elevation + 64 <= sample.openSkyRadial);
        assert(sample.openSkyRadial <= air.radial);
        assert(!SurfaceContractCellIsKnown(contract, air));
    }
    // Even a crown on an adjacent tile must be below the bound. Compare
    // real tree recipes with the envelope in every tile they overlap.
    const TerrainCubeContext *ctx = SurfaceCubeContractTerrain(contract);
    SurfaceAddress forest = SurfaceAddressFromMapCoordinates(0, 310332.5f, 166402.5f, 0);
    int crossed = 0;
    for (int du = -32; du <= 32; ++du) for (int dv = -32; dv <= 32; ++dv) {
        SurfaceAddress root;
        TerrainCubeHomeTree tree;
        assert(SurfaceCellOffset(forest, du, dv, 0, &root));
        if (!TerrainCubeHomeTreeAt(ctx, root, &tree)) continue;
        for (int u = tree.bounds.minX; u <= tree.bounds.maxX; ++u)
            for (int v = tree.bounds.minZ; v <= tree.bounds.maxZ; ++v) {
                SurfaceAddress canopy;
                assert(SurfaceCellOffset(root, u - root.u, v - root.v, tree.bounds.maxY, &canopy));
                assert(TerrainCubeTreeCeiling(ctx, canopy) > tree.bounds.maxY);
                crossed += u / 8 != root.u / 8 || v / 8 != root.v / 8;
            }
    }
    assert(crossed > 0);
    for (int f = 0; f < SURFACE_FACE_COUNT; ++f) {
        SurfaceAddress corner = {0, f, 0, 0, 0};
        assert(TerrainCubeTreeCeiling(ctx, corner) > 2050);
        SurfaceAddress edge = {0, f, 0, SURFACE_FACE_BLOCKS / 2, 0};
        int ceiling = TerrainCubeTreeCeiling(ctx, edge);
        assert(ceiling >= 0 && ceiling <= 2304);
    }
    SurfaceContractRelease(contract);
}

static void TestLargeLandforms(void)
{
    SurfaceTopologyVersion topology = SURFACE_TOPOLOGY_CUBE_V2;
    WorldSurfaceSnapshot snapshot = Snapshot(WORLD_SURFACE_HOME,topology,0,DEFAULT_WORLD_SEED,0,0);
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&snapshot,TERRAIN_VARIED,1);
    assert(ctx);
    TestLayeredColumn(ctx);
    TestKarstShore(ctx);
    TestKarstProfile(ctx,(SurfaceAddress){0,0,253265,224861,0},false);
    TestKarstProfile(ctx,(SurfaceAddress){0,0,253521,224509,0},true);
    WorldSurfaceSnapshot other = Snapshot(WORLD_SURFACE_HOME,topology,0,1234u,0,0);
    TerrainCubeContext *second = TerrainCubeContextCreate(&other,TERRAIN_VARIED,1);
    assert(second);
    TestKarstProfile(second,(SurfaceAddress){0,0,43601,24157,0},false);
    TerrainCubeContextRelease(second);
    TestFlightSky(&snapshot);
    TestFarCliffBeds(ctx);
    TestFarCoast(ctx);
    TestCliffPassage(ctx);
    TestFarCaps(ctx);
    // A straight flight 560 m above the datum enters, crosses the
    // gallery and emerges on the opposite side. Include both portals.
    int entrances = 0, exits = 0, covered = 0;
    bool under = false;
    for (int dx=-288; dx<=1960; ++dx) {
        SurfaceAddress a = {0,0,255249+dx,227805-(int)lround(dx*.375),0};
        TerrainCubeColumn col;
        FarCell far;
        assert(TerrainCubeSampleColumn(ctx,a,&col));
        assert(FarSampleCell(ctx,a,1,&far));
        BlockType block;
        assert(TerrainCubeBlock(ctx,&col,560,&block) && block==BLOCK_AIR);
        assert(FarMaterial(far,560)==BLOCK_AIR);
        bool inside = far.layers.cavities != 0;
        entrances += inside && !under;
        exits += !inside && under;
        covered += inside;
        under = inside;
        if (!inside) continue;
        assert(far.layers.cavities == 1);
        TerrainLayer span = far.layers.spans[0];
        assert(span.low==col.terrain.strata.layers.spans[0].low);
        assert(span.high==col.terrain.strata.layers.spans[0].high);
        assert(span.high-span.low > 450);
        for (int y=span.low-1; y<=span.high; ++y) {
            assert(TerrainCubeBlock(ctx,&col,y,&block));
            assert((block==BLOCK_AIR)==(y>=span.low && y<span.high));
            assert((block==BLOCK_AIR)==(FarMaterial(far,y)==BLOCK_AIR));
        }
    }
    printf("through arch %d covered samples, %d entrances, %d exits\n",
           covered,entrances,exits);
    assert(covered>1600 && entrances==1 && exits==1);
    // A second gallery straddles the -X / -Z seam. The two sides
    // must be sampled independently in their own integer face grids.
    int worst = 0;
    for (int v=139900; v<=140960; ++v) {
        SurfaceAddress a = {0,SURFACE_FACE_NEG_X,0,v,0}, b;
        assert(SurfaceCubeCellNeighbor(a,SURFACE_CUBE_U_MINUS,&b,NULL));
        assert(b.face==SURFACE_FACE_NEG_Z);
        FarCell left, right;
        assert(FarSampleCell(ctx,a,1,&left) && FarSampleCell(ctx,b,1,&right));
        assert(left.layers.cavities && right.layers.cavities);
        assert(left.layers.spans[0].high-left.layers.spans[0].low > 250);
        assert(right.layers.spans[0].high-right.layers.spans[0].low > 250);
        int floorStep = abs(left.layers.spans[0].low-right.layers.spans[0].low);
        int roofStep = abs(left.layers.spans[0].high-right.layers.spans[0].high);
        if (floorStep>worst) worst=floorStep;
        if (roofStep>worst) worst=roofStep;
    }
    printf("arch seam maximum floor or roof step %d\n",worst);
    assert(worst<=5);
    TerrainCubeContextRelease(ctx);
}

static void TestLodSnapshot(const SurfaceContract *contract)
{
    SurfaceAddress anchor = {0, SURFACE_FACE_POS_X, 1856, 1792, 0};
    WorldBlockAddress tower = {WORLD_DIMENSION_HOME, .at.surface = anchor};
    tower.at.surface.radial = 1000;
    assert(WorldCubeSetBlock(tower, BLOCK_BRICK));
    assert(!SurfaceLodCapture(anchor, CHUNK_SIZE-1));
    assert(!SurfaceLodCapture((SurfaceAddress){0}, SURFACE_LOD_CAPTURE_MAX_WIDTH+CHUNK_SIZE));
    SurfaceLodPatch *patch = SurfaceLodCapture(anchor, CHUNK_SIZE);
    assert(patch);
    assert(SurfaceLodAt(patch, patch->columns[0], 1000)->block == BLOCK_BRICK);
    assert(SurfaceLodAt(patch, patch->columns[0], 1001)->block == BLOCK_AIR);
    assert(!SurfaceLodAt(patch, patch->columns[0], 900));
    SurfaceCubeChunkKey key;
    assert(SurfaceCubeChunkAt(anchor, &key));
    Chunk source = {0};
    assert(TerrainCubeGenerateChunk(SurfaceCubeContractTerrain(contract), key, &source));
    for (int i = 0; i < source.resolvedTerrainSectionCount; i++) {
        int sy = source.resolvedTerrainSectionYs[i];
        const ChunkSection *section = ChunkGetSectionConst(&source, sy);
        FloraStructureOwners owners;
        FloraStructureOwnersBuild(&owners, section ? section->blocks : NULL,
            sy*SURFACE_SECTION_HEIGHT, 0, 0, &key, source.floraStructures,
            source.floraStructureCount);
        for (int u = 0; u < CHUNK_SIZE; u++) {
            for (int v = 0; v < CHUNK_SIZE; v++) {
                SurfaceLodColumn column = patch->columns[v*CHUNK_SIZE + u];
                for (int j = 0; j < SURFACE_SECTION_HEIGHT; j++) {
                    int y = sy*SURFACE_SECTION_HEIGHT + j;
                    WorldCell cell = ChunkGetLocalCell(&source, u, y, v);
                    const SurfaceLodRun *run = SurfaceLodAt(patch, column, y);
                    assert(run && run->block == cell.block && run->water == cell.waterVolume);
                    int owner = owners.cells[u][j][v];
                    if (owner < 0) assert(!run->root);
                    else assert(run->root && SurfaceAddressEqual(patch->roots[run->root-1],
                        source.floraStructures[owner].rootAddress));
                }
            }
        }
    }
    Chunk backup = {0};
    assert(SurfaceLodSnapshot(key, &backup));
    source.loaded = true;
    source.activeLod = source.targetLod = CHUNK_LOD_EXACT;
    for (int i = 0; i < source.sectionCount; i++) {
        source.sections[i]->exactModelReady = true;
        source.sections[i]->exactModelStamp = source.sections[i]->dirtyStamp;
    }
    // A high edit absent from the local shell must keep the backup visible.
    assert(!SurfaceLodCanPublish(&source, &backup));
    assert(SurfaceLodCanPublish(&source, &source));
    source.sections[0]->hasWaterModel = true;
    assert(!SurfaceLodCanPublish(&source, &source));
    source.sections[0]->hasWaterModel = false;
    source.sections[0]->dirtyStamp++;
    assert(!SurfaceLodCanPublish(&source, &source));
    source.sections[0]->dirtyStamp--;
    source.targetLod = CHUNK_LOD_HALF;
    assert(!SurfaceLodCanPublish(&source, &source));
    uint64_t version = WorldCubeColumnRevision(key);
    SurfaceLodJob *ticket = SurfaceLodGenerate(key);
    assert(ticket);
    assert(version && WorldCubeSetBlock(tower, BLOCK_STONE));
    // The worker owns only the base terrain. A later edit must win even
    // when the old terrain was already generated before this poll.
    Chunk async = {0};
    while (!SurfaceLodPoll(&ticket, &async)) {
        assert(ticket);
        sched_yield();
    }
    assert(!ticket && ChunkGetLocalBlock(&async, 0, 1000, 0) == BLOCK_STONE);
    assert(!async.loaded && async.cubeWorldGeneration == WorldCurrentGeneration());
    ChunkClearBlockStorage(&async);
    for (int i = 0; i < 12; i++) SurfaceLodCancel(SurfaceLodGenerate(key));
    SurfaceLodStop();
    assert(WorldCubeColumnRevision(key) > version);
    ChunkClearBlockStorage(&backup);
    ChunkClearBlockStorage(&source);
    SurfaceLodRelease(patch);
    WorldCubeClearEdits();
}

static void TestCubeContract(void)
{
    ResetWorldMemory();
    WorldSurfaceTopologyPolicy policy = {
        SURFACE_TOPOLOGY_CUBE_V2, SURFACE_TOPOLOGY_MAP_V1
    };
    assert(WorldInstallTopologyPolicy(policy));
    WorldSurfaceSnapshot snapshot = Snapshot(
        WORLD_SURFACE_HOME, policy.home, 0, 0x87654321u, 0, 0);
    SurfaceContract *contract = SurfaceContractCreate(
        &snapshot, TERRAIN_VARIED, WorldNextSurfaceGeneration());
    assert(contract && SurfaceContractIsValid(contract));
    assert(strcmp(SurfaceContractBackendName(contract), "cube-grid") == 0);
    assert(WorldInstallSurfaceSnapshotWithContract(&snapshot, contract));

    TestCubeHydrologySamples();
    TestLodSnapshot(contract);
    TestFarCaves(SurfaceCubeContractTerrain(contract));
    TestLargeLandforms();
    TestLodTopology();

    SurfaceAddress address = SurfaceAddressFromMapCoordinates(
        0, 100.0f, 100.0f, 8);
    assert(SurfaceContractAddressIsValid(address));
    SurfaceAddress twin = {0, address.face == SURFACE_FACE_POS_X
        ? SURFACE_FACE_POS_Y : SURFACE_FACE_POS_X, 8, 8, 8};
    twin.u = address.u;
    twin.v = address.v;
    twin.radial = address.radial;
    SurfaceAddress sameRegion = SurfaceAddressFromMapCoordinates(
        0, 127.0f, 127.0f, address.radial);
    assert(!SurfaceContractCellIsKnown(contract, address));
    SurfaceCubeChunkKey primaryKey;
    SurfaceCubeChunkKey twinKey;
    assert(SurfaceCubeChunkAt(address, &primaryKey));
    assert(SurfaceCubeChunkAt(twin, &twinKey));
    assert(primaryKey.face != twinKey.face);
    assert(primaryKey.u == twinKey.u && primaryKey.v == twinKey.v);
    CubeChunkLayout layout = {
        .primary = primaryKey,
        .twin = twinKey,
        .sectionY = SurfaceSectionYFromBlockY(address.radial)
    };
    InstallCubeFixtureChunks(&layout);
    assert(SurfaceContractCellIsKnown(contract, address));

    // An empty layer is known only after a complete column is published.
    // The highest decorated section bounds generation, never player edits.
    SurfaceAddress air = address, buried = address;
    air.radial = 12001;
    buried.radial = -1001;
    WorldCell value;
    assert(!SurfaceContractCellRead(contract, air, &value));
    SurfaceContractSample sky;
    assert(SurfaceContractSampleAt(contract,air,&sky));
    assert(sky.openSkyRadial >= 2304 && sky.openSkyRadial < air.radial);
    assert(sky.openSkyRadial >= sky.elevation+64 && sky.openSkyRadial > sky.waterSurface);
    assert(!SurfaceContractCellIsKnown(contract,air));
    Chunk *published = FindCubeChunk(primaryKey);
    assert(published && !published->cubeShellCount);
    published->cubeShellYs = malloc(2 * sizeof(*published->cubeShellYs));
    assert(published->cubeShellYs);
    published->cubeShellYs[0] = layout.sectionY;
    published->cubeShellYs[1] = layout.sectionY + 10;
    published->cubeShellCount = 2;
    assert(!SurfaceContractCellRead(contract, buried, &value));
    SurfaceAddress gap = address;
    gap.radial += 4 * SURFACE_SECTION_HEIGHT;
    assert(!SurfaceContractCellIsKnown(contract, gap));
    assert(SurfaceContractCellIsKnown(contract, air));
    assert(SurfaceContractCellRead(contract, air, &value));
    assert(value.block == BLOCK_AIR && !value.waterVolume);
    published->cubeWorldGeneration++;
    assert(!SurfaceContractCellRead(contract, air, &value));
    published->cubeWorldGeneration--;
    WorldBlockAddress high = {.dimension = WORLD_DIMENSION_HOME, .at.surface = air};
    assert(WorldCubeSetBlock(high, BLOCK_BRICK));
    assert(SurfaceContractCellRead(contract, air, &value) && value.block == BLOCK_BRICK);
    assert(!ChunkGetSectionConst(published, SurfaceSectionYFromBlockY(air.radial)));

    SurfaceAddress edge = {0, SURFACE_FACE_POS_Y, SURFACE_FACE_BLOCKS-1, 17, 0};
    SurfaceContractFixture fixture = {
        .contract = contract,
        .primary = address,
        .twin = twin,
        .hasTwin = true,
        .crossEdge = edge,
        .crossDirection = SURFACE_DIRECTION_U_PLUS,
        .hasCrossEdge = true,
        .crossEdgeChangesFace = true,
        .reload = InstallCubeFixtureChunks,
        .reloadContext = &layout
    };
    SurfaceContractFixtureAssert(&fixture);
    AssertWorldCellFacade(contract, address, false);
    AssertRegionRuntimeFacade(contract, address, sameRegion, twin);
    AssertHydrologySamplingRegionTransition(
        contract, address,
        SurfaceAddressFromMapCoordinates(0, 300.0f, 100.0f, address.radial));
    assert(SurfaceContractSupportsPhysicalCoverage(contract));
    assert(SurfaceContractSupportsPhysicalRaycast(contract));
    assert(SurfaceContractSupportsPhysicalPose(contract));

    SurfaceCoverageCandidate candidates[32];
    SurfaceCoverageResult coverage;
    assert(SurfaceContractCoverageCollect(contract, address, 24.0,
                                          candidates, 32, &coverage));
    assert(coverage.requested > 0u && coverage.admitted > 0u);
    for (unsigned i = 0; i < coverage.admitted; i++) {
        assert(SurfaceContractChunkIsValid(contract, candidates[i].chunk));
        if (i) assert(candidates[i].centerDistance >=
                      candidates[i - 1].centerDistance);
    }
    SurfaceCoverageStatus status;
    assert(SurfaceContractCoverageUpdate(contract, address, 24.0, 0, &status));
    assert(status.requested == coverage.requested);
    SurfaceCoverageObservation observation;
    assert(SurfaceContractCoverageObservation(contract, &observation));
    assert(observation.sequence > 0u);
    assert(observation.requested == coverage.requested &&
           observation.admitted == coverage.admitted);
    for (unsigned i = 0; i < observation.admitted; i++) {
        SurfaceCoverageAdmission admission;
        assert(SurfaceContractCoverageAdmissionAt(contract, i, &admission));
        assert(admission.sequence == observation.sequence);
        assert(SurfaceContractChunkEqual(contract, admission.candidate.chunk,
                                         candidates[i].chunk));
        assert(admission.candidate.centerDistance ==
               candidates[i].centerDistance);
        assert(admission.candidate.minimumDistance ==
               candidates[i].minimumDistance);
    }
    SurfaceCoverageAdmission outside;
    assert(!SurfaceContractCoverageAdmissionAt(
        contract, observation.admitted, &outside));
    assert(SurfaceContractCoverageAdmissionContains(
        contract, candidates[0].chunk));
}

static void TestMixedPolicyAndTransaction(void)
{
    ResetWorldMemory();
    WorldSurfaceTopologyPolicy mixed = {
        SURFACE_TOPOLOGY_CUBE_V2, SURFACE_TOPOLOGY_MAP_V1
    };
    assert(WorldInstallTopologyPolicy(mixed));
    WorldSurfaceSnapshot home = Snapshot(
        WORLD_SURFACE_HOME, mixed.home, 0, 11u, 0, 0);
    WorldSurfaceSnapshot retired = home;
    retired.context.topology = (SurfaceTopologyVersion)SURFACE_TOPOLOGY_MAP_V1;
    assert(!SurfaceContractCreate(&retired, TERRAIN_VARIED, WorldNextSurfaceGeneration()));
    WorldSurfaceSnapshot planet = Snapshot(
        WORLD_SURFACE_PLANET, mixed.planets, 77u, 12u, 100, -50);
    SurfaceContract *homeContract = SurfaceContractCreate(
        &home, TERRAIN_VARIED, WorldNextSurfaceGeneration());
    SurfaceContract *planetContract = SurfaceContractCreate(
        &planet, TERRAIN_VARIED, WorldNextSurfaceGeneration());
    assert(homeContract && planetContract);
    assert(strcmp(SurfaceContractBackendName(homeContract), "cube-grid") == 0);
    assert(strcmp(SurfaceContractBackendName(planetContract), "legacy-map") == 0);

    uint64_t before = WorldCurrentGeneration();
    assert(WorldNextSurfaceGeneration() == before + 1u);
    assert(WorldCurrentGeneration() == before);
    assert(WorldInstallSurfaceSnapshotWithContract(&home, homeContract));
    const WorldSurfaceSnapshot *installed = WorldCurrentSurfaceSnapshot();
    uint64_t installedGeneration = WorldCurrentGeneration();
    const SurfaceContract *installedContract = WorldCurrentSurfaceContract();

    assert(!WorldInstallSurfaceSnapshotWithContract(installed, planetContract));
    assert(WorldCurrentGeneration() == installedGeneration);
    assert(WorldCurrentSurfaceContract() == installedContract);
    assert(memcmp(WorldCurrentSurfaceSnapshot(), installed, sizeof(*installed)) == 0);
    assert(SurfaceContractIsValid(planetContract));
    SurfaceContractRelease(planetContract);
}

static void TestColdHomeOrbit(void)
{
    // Reuse one real home footprint as a reference for a save reloaded
    // in space. No active surface or generation change is permitted.
    const SurfaceContract *home = WorldCurrentSurfaceContract();
    assert(home && FarSurfaceContract() == home);
    SurfaceAddress address = {0,SURFACE_FACE_POS_X,16000,73000,0};
    FarCell land, orbit;
    assert(FarSampleCell(SurfaceCubeContractTerrain(home), address, 4096, &land));
    WorldSurfaceSnapshot space = {.context.seed=WorldCurrentSurfaceContext().seed};
    for (int pass=0; pass<2; ++pass, ++space.context.seed) {
        assert(WorldInstallSurfaceSnapshot(&space));
        uint64_t generation = WorldCurrentGeneration();
        const SurfaceContract *cold = FarSurfaceContract();
        assert(cold && cold == FarSurfaceContract() && SurfaceContractMonuments(cold));
        const TerrainCubeContext *cube = SurfaceCubeContractTerrain(cold);
        assert(cube && TerrainCubeContextGeneration(cube) == generation);
        assert(TerrainCubeContextSnapshot(cube)->context.seed == space.context.seed);
        assert(FarSampleCell(cube, address, 4096, &orbit));
        if (!pass) assert(orbit.bed == land.bed && orbit.water == land.water && orbit.block == land.block);
        assert(!WorldCurrentSurfaceContract() && !WorldCurrentSurfaceContext().active);
        assert(WorldCurrentGeneration() == generation);
    }
    FarStopWorkers();
}

static void AssertRiverCorridor(void)
{
    SurfaceTerrainSample terrain = { .elevation = 95, .seaLevel = 80 };
    for (int k = LANDFORM_UPLAND; k <= LANDFORM_TERRACE; ++k) {
        terrain.landform.kind = (LandformKind)k;
        SurfaceContractSample sample;
        assert(SurfaceContractSampleFromTerrain(&terrain, false, PLANET_BIOME_PLAINS, &sample));
        assert(sample.riverCorridor == (k == LANDFORM_RIVER || k == LANDFORM_DRY_CHANNEL ||
                                        k == LANDFORM_FLOODPLAIN || k == LANDFORM_TERRACE));
        assert(!sample.waterDepth && !sample.woodedStand);
    }
}

int main(void)
{
    AssertRiverCorridor();
    TestAddressIdentity();
    TestLegacyContract();
    TestCubeContract();
    TestMixedPolicyAndTransaction();
    TestColdHomeOrbit();
    ResetWorldMemory();
    puts("topology-neutral surface contract tests passed");
    return 0;
}
