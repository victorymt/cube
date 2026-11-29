/* Verify that cube fluid uses the surface contract for section lookup and
 * cross-face neighbours. The test installs a real cube contract, two loaded
 * chunks and a bounded floor, then checks that water crossing a face edge keeps
 * its total volume. It intentionally does not claim visual or save integration;
 * those are covered by the surface-cube and V30 tests. */
#include "world/chunks.h"
#include "world/chunks_internal.h"
#include "world/fluid.h"
#include "world/terrain.h"
#include "world/block_edits.h"
#include "world/surface_contract_factory.h"
#include "world/surface_topology.h"
#include "world/world_cube.h"
#include "world/world_surface_snapshot.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

static WorldSurfaceSnapshot Snapshot(void)
{
    return (WorldSurfaceSnapshot){
        .context = {
            .active = true,
            .kind = WORLD_SURFACE_HOME,
            .topology = { SURFACE_TOPOLOGY_CUBE_GRID, 1u },
            .bodyId = 0u,
            .seed = 0x24681357u
        },
        .planetProfile = {
            .seed = 0x24681357u,
            .style = SOLAR_STYLE_TEMPERATE,
            .hasSolidSurface = true,
            .surfaceGravity = 1.0f
        }
    };
}

static Chunk *InstallCubeChunk(SurfaceCubeChunkKey key, int slot)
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
    chunk->surfaceAddress = (SurfaceAddress){
        key.bodyId, key.face, key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, 0
    };
    ChunkIndexInsert(chunk);

    ChunkSection *section = ChunkGetSection(chunk, 0, true);
    assert(section);
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int z = 0; z < CHUNK_SIZE; z++) {
            section->blocks[x][0][z] = BLOCK_STONE;
        }
    }
    assert(ChunkMarkTerrainSectionResolved(chunk, 0));
    return chunk;
}

static void ResetWorld(void)
{
    FluidReset();
    assert(WorldInstallSurfaceSnapshot(NULL));
    UnloadAllChunks();
    ChunkIndexReset();
    WorldCubeClearEdits();
    WorldResetTopologyPolicy();
    WorldSetCubeRuntimeEnabled(false);
}

static void TestCrossFaceWaterFlow(void)
{
    ResetWorld();
    WorldSetCubeRuntimeEnabled(true);
    WorldSurfaceTopologyPolicy policy = {
        { SURFACE_TOPOLOGY_CUBE_GRID, 1u }, SURFACE_TOPOLOGY_MAP_V1
    };
    assert(WorldInstallTopologyPolicy(policy));
    WorldSurfaceSnapshot snapshot = Snapshot();
    SurfaceContract *contract = SurfaceContractCreate(
        &snapshot, TERRAIN_FLAT, WorldNextSurfaceGeneration());
    assert(contract && WorldInstallSurfaceSnapshotWithContract(&snapshot, contract));

    SurfaceAddress source = {0, SURFACE_FACE_POS_Y, 4095, 1024, 1};
    SurfaceAddress target;
    SurfaceDirection back = SURFACE_DIRECTION_RADIAL_MINUS;
    assert(SurfaceContractNeighbor(contract, source,
                                   SURFACE_DIRECTION_U_PLUS,
                                   &target, &back));
    assert(target.face != source.face);
    SurfaceCubeChunkKey sourceKey;
    SurfaceCubeChunkKey targetKey;
    assert(SurfaceCubeChunkAt(source, &sourceKey));
    assert(SurfaceCubeChunkAt(target, &targetKey));
    assert(!SurfaceCubeChunkKeyEqual(sourceKey, targetKey));
    InstallCubeChunk(sourceKey, 0);
    InstallCubeChunk(targetKey, 1);
    assert(SurfaceContractCellIsKnown(contract, source));
    assert(SurfaceContractCellIsKnown(contract, target));

    SurfaceMapCell sourceMap;
    SurfaceMapCell targetMap;
    assert(SurfaceAddressCanonicalMapCell(source, &sourceMap));
    assert(SurfaceAddressCanonicalMapCell(target, &targetMap));
    assert(FluidSetVolumeAt(sourceMap.x, 1, sourceMap.z, FLUID_CAPACITY));
    assert(FluidGetVolumeAt(sourceMap.x, 1, sourceMap.z) == FLUID_CAPACITY);

    FluidStepTicks(40u);
    uint8_t sourceVolume = FluidGetVolumeAt(sourceMap.x, 1, sourceMap.z);
    uint8_t targetVolume = FluidGetVolumeAt(targetMap.x, 1, targetMap.z);
    assert(targetVolume > 0u);
    assert(FluidLoadedVolume() == FLUID_CAPACITY);
    assert(sourceVolume > 0u || targetVolume > 0u);
}

/* Only the surface dimension is installed in this fixture. */
bool SpaceSetBlock(int x, int y, int z, BlockType type)
{
    (void)x; (void)y; (void)z; (void)type;
    return false;
}
bool NetherSetBlock(int x, int y, int z, BlockType type)
{
    return SpaceSetBlock(x, y, z, type);
}

static int committed;
static bool rejectReplay;
static FluidBlockDisplacement captured;

static void CountCommit(int x, int y, int z, BlockType before, BlockType after)
{
    (void)x; (void)y; (void)z; (void)before; (void)after;
    committed++;
}

static bool Replay(const FluidBlockDisplacement *changes, bool after)
{
    captured = *changes;
    return !rejectReplay && FluidReplayBlockDisplacement(changes, after);
}

static Chunk *InstallLegacyPlanet(void)
{
    ResetWorld();
    ClearUndoHistory();
    WorldSurfaceSnapshot snapshot = Snapshot();
    snapshot.context.kind = WORLD_SURFACE_PLANET;
    snapshot.context.bodyId = 7u;
    snapshot.context.topology = (SurfaceTopologyVersion)SURFACE_TOPOLOGY_MAP_V1;
    SurfaceContract *contract = SurfaceContractCreate(
        &snapshot, TERRAIN_FLAT, WorldNextSurfaceGeneration());
    assert(contract && WorldInstallSurfaceSnapshotWithContract(&snapshot, contract));
    Chunk *chunk = &chunks[0];
    memset(chunk, 0, sizeof(*chunk));
    chunk->loaded = chunk->spherical = true;
    chunk->cx = chunk->cz = 0;
    chunk->surfaceKey = ChunkSurfaceKeyAt(0, 0);
    chunk->surfaceAddress = ChunkSurfaceAddressAt(0, 0);
    ChunkIndexInsert(chunk);
    const WorldExtensionHooks hooks = {
        .tryDisplaceBlock = FluidTryDisplaceForBlockTracked,
        .replayBlockDisplacement = Replay,
        .onBlockChanged = FluidOnBlockChanged,
        .onBlockCommitted = CountCommit
    };
    WorldInstallExtensionHooks(&hooks);
    return chunk;
}

static void TestRejectedReplayPreservesWorld(void)
{
    Chunk *chunk = InstallLegacyPlanet();
    assert(ChunkSetLocalCell(chunk, 4, 5, 4, (WorldCell){ BLOCK_REED, 0u }));
    assert(FluidSetVolumeAt(4, 5, 4, 83u));
    assert(SetBlock(4, 5, 4, BLOCK_STONE));
    assert(FluidLoadedVolume() == 83u && committed == 1);
    uint64_t revision = WorldGetEditRevision();
    rejectReplay = true;
    assert(!UndoBlockEdit());
    assert(captured.count == 2 && committed == 1);
    assert(WorldGetEditRevision() == revision);
    assert(GetBlockAt(4, 5, 4) == BLOCK_STONE);
    assert(ChunkGetLocalBlock(chunk, 4, 5, 4) == BLOCK_STONE);
    const FluidVolumeChange neighbor = captured.cells[1];
    assert(FluidGetVolumeAt(neighbor.x, neighbor.y, neighbor.z) == 83u);
    assert(!RedoBlockEdit());

    rejectReplay = false;
    assert(UndoBlockEdit() && committed == 2);
    assert(ChunkGetLocalBlock(chunk, 4, 5, 4) == BLOCK_REED);
    assert(FluidGetVolumeAt(4, 5, 4) == 83u && FluidLoadedVolume() == 83u);
    /* A solid placed over the destination rejects redo in the real solver,
       after it validated the source but before changing either volume. */
    assert(ChunkSetLocalBlock(chunk, neighbor.x, neighbor.y, neighbor.z, BLOCK_BRICK));
    revision = WorldGetEditRevision();
    assert(!RedoBlockEdit() && committed == 2);
    assert(WorldGetEditRevision() == revision);
    assert(GetBlockAt(4, 5, 4) == BLOCK_REED && FluidGetVolumeAt(4, 5, 4) == 83u);
    assert(ChunkSetLocalBlock(chunk, neighbor.x, neighbor.y, neighbor.z, BLOCK_AIR));
    assert(RedoBlockEdit() && committed == 3);
    assert(GetBlockAt(4, 5, 4) == BLOCK_STONE && FluidLoadedVolume() == 83u);

    /* A one-cell undo uses precisely the same failure boundary. */
    assert(SetBlock(7, 5, 7, BLOCK_GLASS));
    revision = WorldGetEditRevision();
    rejectReplay = true;
    assert(!UndoBlockEdit() && captured.count == 1);
    assert(GetBlockAt(7, 5, 7) == BLOCK_GLASS && committed == 4);
    assert(WorldGetEditRevision() == revision);
    rejectReplay = false;
    assert(UndoBlockEdit() && committed == 5);
    assert(ChunkGetLocalBlock(chunk, 7, 5, 7) == BLOCK_AIR);
    WorldInstallExtensionHooks(NULL);
    ClearUndoHistory();
    ResetWorld();
}

static void TestWaterAfterUndoSurvivesReload(void)
{
    Chunk *chunk = InstallLegacyPlanet();
    const int x = 5, y = 112, z = 5;
    const int sy = SurfaceSectionYFromBlockY(y);
    assert(ChunkGetSection(chunk, sy, true));
    assert(SetBlock(x, y, z, BLOCK_WATER));
    assert(UndoBlockEdit() && FluidGetVolumeAt(x, y, z) == 0u);
    assert(RedoBlockEdit() && FluidGetVolumeAt(x, y, z) == FLUID_CAPACITY);
    assert(UndoBlockEdit() && FluidGetVolumeAt(x, y, z) == 0u);
    assert(FluidTryDepositUnit(x, y, z));
    assert(FluidGetVolumeAt(x, y, z) == FLUID_CAPACITY);
    FILE *save = tmpfile();
    assert(save && FluidSaveState(save));
    rewind(save);
    ChunkClearBlockStorage(chunk);
    FluidReset();
    assert(FluidLoadState(save));
    fclose(save);
    assert(ChunkGetSection(chunk, sy, true));
    ApplyEditsToChunkSection(chunk, sy);
    FluidApplyEditsToChunkSection(chunk, sy);
    assert(FluidGetVolumeAt(x, y, z) == FLUID_CAPACITY);
    WorldInstallExtensionHooks(NULL);
}

void FluidTestLimitEdits(uint32_t limit);

static void TestDryUndoWithFullFluidEditTable(void)
{
    Chunk *chunk = InstallLegacyPlanet();
    /* Keep a real wet edit at the cap; a second wet edit must fail. */
    assert(ChunkGetSection(chunk, SurfaceSectionYFromBlockY(32), true));
    assert(FluidSetVolumeAt(0, 32, 0, 1u));
    uint32_t limit = FluidGetStats().editCount;
    FluidTestLimitEdits(limit);
    const int x = 6, y = 112, z = 6;
    assert(ChunkGetSection(chunk, SurfaceSectionYFromBlockY(y), true));
    assert(!FluidSetVolumeAt(x, y, z, 1u));
    assert(SetBlock(x, y, z, BLOCK_STONE));
    assert(UndoBlockEdit() && GetBlockAt(x, y, z) == BLOCK_AIR);
    assert(RedoBlockEdit() && GetBlockAt(x, y, z) == BLOCK_STONE);
    assert(FluidGetStats().editCount == limit);
    FluidTestLimitEdits(UINT32_MAX);
    WorldInstallExtensionHooks(NULL);
}

int main(void)
{
    TestCrossFaceWaterFlow();
    TestRejectedReplayPreservesWorld();
    TestWaterAfterUndoSurvivesReload();
    TestDryUndoWithFullFluidEditTable();
    ResetWorld();
    puts("cube fluid cross-face tests passed");
    return 0;
}
