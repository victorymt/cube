#include "gameplay/player.h"
#include "core/game_effects.h"
#include "gameplay/camera.h"
#include "gameplay/camera_world.h"
#include "gameplay/player_input.h"
#include "gameplay/player_motion.h"
#include "gameplay/player_sensors.h"

#include "world/block_catalog.h"
#include "world/home_tree_query.h"
#include "world/flight_motion.h"
#include "world/landed_hull.h"
#include "world/monument.h"
#include "world/fluid.h"
#include "gameplay/ship.h"
#include "gameplay/ship_approach.h"
#include "gameplay/ship_internal.h"
#include "world/block_types.h"
#include "world/block_edits.h"
#include "world/environment_query.h"
#include "world/world_environment.h"
#include "world/world_frame.h"
#include "world/tornado.h"
#include "space/space_types.h"
#include "world/surface_contract_internal.h"
#include "world/surface_cube.h"
#include "world/world_surface_snapshot.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "raymath.h"

/* This fixture supplies only ordinary cells and has no resident flora. */
bool HomeTreeOwnsLog(SurfaceAddress cell, BlockType type)
{
    (void)cell; (void)type;
    return false;
}

bool HomeTreeSweep(const SurfacePose *feet, Vector3 half, Vector3 delta, double *fraction)
{
    (void)feet; (void)half; (void)delta; (void)fraction;
    return false;
}

static bool wallEnabled = false;
static BlockType wallMaterial = BLOCK_STONE;
static int cubeWallTop;
static float partialSolidHeight;
static bool ceilingEnabled = false;
static bool stairsEnabled = false;
static bool waterEnabled = false;
static bool groundEnabled = false;
static BlockType ecologyPlant = BLOCK_AIR;
static bool proceduralWaterEnabled = false;
static bool surfaceReady = true;
ShipRuntime shipRuntime;
static TornadoForceSample testTornadoForce;
static Vector3 testTornadoSamplePosition;

TornadoForceSample TornadoForceAt(Vector3 position)
{
    testTornadoSamplePosition = position;
    return testTornadoForce;
}
static float proceduralWaterSurface = 0.0f;
static int waterMinY = 1;
static int waterMaxY = 5;
static uint8_t topWaterVolume = FLUID_CAPACITY;
static Vector3 topWaterFlow;
static int bankHeight;
static bool bankOverhang;

BlockType GetBlockAt(int x, int y, int z)
{
    if (partialSolidHeight > 0.0f && x == 0 && y == 1 && z == 0) return BLOCK_BASALT;
    if (wallEnabled && x == 2 && y >= 0 && y < 4 && z == 0) return wallMaterial;
    if (bankHeight && x >= 2 && y < bankHeight) return BLOCK_STONE;
    if (bankOverhang && y == 7 && x < 2) return BLOCK_STONE;
    if (waterEnabled && x >= -16 && x <= 16 && z >= -16 && z <= 16 &&
        y >= waterMinY && y <= waterMaxY) {
        return BLOCK_WATER;
    }
    if (groundEnabled && y == 0) return BLOCK_STONE;
    if (ceilingEnabled && x == 0 && y == 3 && z == 0) {
        return BLOCK_STONE;
    }
    if (stairsEnabled && x == 2 && y == 1 && z == 0) {
        return BLOCK_STONE_STAIRS;
    }
    if (ecologyPlant != BLOCK_AIR && x == 2 && y == 1 && z == 0) {
        return ecologyPlant;
    }
    return BLOCK_AIR;
}

bool IsLiquidBlock(BlockType type)
{
    return type == BLOCK_WATER || type == BLOCK_LAVA;
}
float BlockLiquidHeightAt(int x, int y, int z)
{
    return IsLiquidBlock(GetBlockAt(x, y, z)) ? 1.0f : 0.0f;
}

bool IsWaterBlock(BlockType type)
{
    return type == BLOCK_WATER;
}

bool WorldIsSpaceActive(void) { return false; }
int SpaceOriginX(void) { return 0; }
int SpaceOriginZ(void) { return 0; }
int SpaceSystemGlobalCoordinate(int anchor)
{
    return anchor * STAR_SYSTEM_SPACING;
}
int SpaceAnchorForLocalCoordinate(float local, int origin)
{
    int64_t global = (int64_t)llroundf(local) + origin;
    int64_t halfSpacing = STAR_SYSTEM_SPACING / 2;
    return (int)(global >= 0 ? (global + halfSpacing) / STAR_SYSTEM_SPACING
                             : (global - halfSpacing) / STAR_SYSTEM_SPACING);
}
float WorldGravityScale(void) { return 1.0f; }
bool PlanetSurfaceAt(Vector3 position, Vector3 *gravityDirection,
                     float *surfaceDistance, float *gravityScale)
{
    (void)position;
    (void)gravityDirection;
    (void)surfaceDistance;
    (void)gravityScale;
    return false;
}
float BlockCollisionHeightAt(int x, int y, int z)
{
    if (partialSolidHeight > 0.0f && x == 0 && y == 1 && z == 0) return partialSolidHeight;
    BlockType block = GetBlockAt(x, y, z);
    return block == BLOCK_AIR || block == BLOCK_WATER ||
           block == BLOCK_TALL_GRASS || block == BLOCK_MOSS_CARPET
        ? 0.0f : 1.0f;
}

float BlockCollisionHeight(BlockType type)
{
    return type == BLOCK_AIR || type == BLOCK_WATER ||
           type == BLOCK_TALL_GRASS || type == BLOCK_MOSS_CARPET
        ? 0.0f : 1.0f;
}

WorldBlockRegion WorldBlockRegionAt(int y)
{
    (void)y;
    return WORLD_BLOCK_REGION_SURFACE;
}

bool WorldIsSurfaceActive(void)
{
    return true;
}

/* Minimal surface context so geometry-driven code can run: a Home world whose
 * map origin is the legacy local origin and whose body id is 0. */
static bool cubeSurface = false;
static int cubeGroundRadial = 0;
static bool cubeTerrainKnown = true;
static bool cubeOverrideEnabled = false;
static bool cubeOverrideMissing;
static uint8_t cubeOverrideWater;
static SurfaceAddress cubeOverrideAddress;
static BlockType cubeOverrideBlock = BLOCK_AIR;
static unsigned cubePointQueries = 0;

WorldDimension WorldCurrentDimension(void)
{
    return cubeSurface ? WORLD_DIMENSION_HOME : WORLD_DIMENSION_PLANET;
}

WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return (WorldSurfaceContext){
        .active = true,
        .kind = cubeSurface ? WORLD_SURFACE_HOME : WORLD_SURFACE_PLANET,
        .topology = cubeSurface
            ? (SurfaceTopologyVersion)SURFACE_TOPOLOGY_CUBE_V2
            : (SurfaceTopologyVersion)SURFACE_TOPOLOGY_MAP_V1,
        .bodyId = cubeSurface ? 0u : 1u,
        .seed = 1234u,
        .originX = 0,
        .originZ = 0
    };
}

/* Cube stub: everything unknown when the fixture says so, otherwise solid at
 * or below the configured ground radial. */
bool WorldCubeBlockAt(WorldBlockAddress address, BlockType *outType)
{
    if (!outType) return false;
    if (address.at.surface.radial >= SURFACE_MAX_Y_EXCLUSIVE) return false;
    if (ceilingEnabled && address.at.surface.radial == 3) {
        *outType = BLOCK_STONE;
        return true;
    }
    if (cubeOverrideEnabled &&
        SurfaceAddressEqual(address.at.surface, cubeOverrideAddress)) {
        if (cubeOverrideMissing) return false;
        *outType = cubeOverrideBlock;
        return true;
    }
    if (!cubeTerrainKnown) return false;
    if (cubeWallTop && address.at.surface.face == SURFACE_FACE_POS_X &&
        address.at.surface.v == SURFACE_FACE_BLOCKS / 2 &&
        address.at.surface.radial >= 1 && address.at.surface.radial <= cubeWallTop) {
        *outType = wallMaterial;
        return true;
    }
    *outType = address.at.surface.radial <= cubeGroundRadial
        ? BLOCK_STONE : BLOCK_AIR;
    return true;
}

bool WorldCubeBlockAtPoint(uint32_t bodyId, SurfaceVector point,
                           BlockType *outType)
{
    cubePointQueries++;
    SurfaceAddress address;
    if (!outType || !SurfaceCellFromPoint(bodyId, point, &address)) return false;
    return WorldCubeBlockAt((WorldBlockAddress){
        .dimension = bodyId == 0 ? WORLD_DIMENSION_HOME
                                 : WORLD_DIMENSION_PLANET,
        .at.surface = address
    }, outType);
}

static bool TestPlayerContractCellRead(const SurfaceContract *contract,
                                       SurfaceAddress address,
                                       WorldCell *outCell)
{
    BlockType block;
    if (!contract || !outCell || address.bodyId != contract->bodyId ||
        !WorldCubeBlockAt((WorldBlockAddress){
            .dimension = WORLD_DIMENSION_HOME, .at.surface = address },
            &block)) return false;
    *outCell = WorldCellFromLegacyBlock(block);
    if (cubeOverrideEnabled && cubeOverrideWater &&
        SurfaceAddressEqual(address, cubeOverrideAddress))
        outCell->waterVolume = cubeOverrideWater;
    return true;
}

static bool TestPlayerContractNeighbor(
    const SurfaceContract *contract, SurfaceAddress address,
    SurfaceDirection direction, SurfaceAddress *outAddress,
    SurfaceDirection *outReturnDirection)
{
    if (!contract || !outAddress || address.bodyId != contract->bodyId) {
        return false;
    }
    SurfaceAddress next = address;
    if (direction <= SURFACE_DIRECTION_V_PLUS) {
        SurfaceCubeEdge back;
        if (!SurfaceCubeCellNeighbor(address, (SurfaceCubeEdge)direction,
                                     &next, &back)) return false;
        if (outReturnDirection) *outReturnDirection = (SurfaceDirection)back;
    } else if (direction == SURFACE_DIRECTION_RADIAL_MINUS) {
        if (address.radial == INT_MIN) return false;
        next.radial--;
        if (outReturnDirection) *outReturnDirection =
            SURFACE_DIRECTION_RADIAL_PLUS;
    } else if (direction == SURFACE_DIRECTION_RADIAL_PLUS) {
        if (address.radial == INT_MAX) return false;
        next.radial++;
        if (outReturnDirection) *outReturnDirection =
            SURFACE_DIRECTION_RADIAL_MINUS;
    } else {
        return false;
    }
    *outAddress = next;
    return true;
}

static void TestPlayerContractRelease(SurfaceContract *contract)
{
    (void)contract;
}

static int flightSky, skyQueries;
static TerrainLayers flightLayers;
static bool TestSkySample(const SurfaceContract *contract, SurfaceAddress address,
                          SurfaceContractSample *sample)
{
    assert(contract && address.bodyId == 0);
    ++skyQueries;
    *sample = (SurfaceContractSample){.openSkyRadial = flightSky, .layers = flightLayers};
    return flightSky != 0;
}

static const SurfaceContractOps playerContractOps = {
    .sample_at = TestSkySample,
    .cell_read = TestPlayerContractCellRead,
    .neighbor = TestPlayerContractNeighbor,
    .supports_physical_pose = true,
    .release = TestPlayerContractRelease
};
static SurfaceContract playerContract;

static void InstallPlayerCubeContract(void)
{
    WorldSurfaceTopologyPolicy policy = {
        SURFACE_TOPOLOGY_CUBE_V2,
        SURFACE_TOPOLOGY_CUBE_V2
    };
    assert(WorldInstallTopologyPolicy(policy));
    WorldSurfaceSnapshot snapshot = {
        .context = {
            .active = true,
            .kind = WORLD_SURFACE_HOME,
            .topology = policy.home,
            .bodyId = 0u,
            .seed = 1234u
        }
    };
    playerContract = (SurfaceContract){
        .ops = &playerContractOps,
        .implementation = &playerContract,
        .topology = policy.home,
        .bodyId = 0u
    };
    assert(WorldInstallSurfaceSnapshotWithContract(&snapshot, &playerContract));
}
int WorldSurfaceMapOriginX(void) { return 0; }
int WorldSurfaceMapOriginZ(void) { return 0; }
uint32_t WorldCurrentSurfaceId(void) { return cubeSurface ? 0u : 1u; }

bool WorldProceduralWaterSurfaceAt(int x, int z, float *outSurfaceY)
{
    (void)x;
    (void)z;
    if (!proceduralWaterEnabled || !outSurfaceY) return false;
    *outSurfaceY = proceduralWaterSurface;
    return true;
}

uint8_t FluidGetVolumeAt(int x, int y, int z)
{
    if (GetBlockAt(x, y, z) != BLOCK_WATER) return 0u;
    return y == waterMaxY ? topWaterVolume : FLUID_CAPACITY;
}

FluidSample FluidSampleAt(Vector3 position)
{
    int x = (int)floorf(position.x);
    int y = (int)floorf(position.y);
    int z = (int)floorf(position.z);
    uint8_t volume = FluidGetVolumeAt(x, y, z);
    return (FluidSample){
        .volume = volume,
        .velocity = y == waterMaxY ? topWaterFlow : Vector3Zero(),
        .surfaceY = (float)y + (float)volume / (float)FLUID_CAPACITY
    };
}

bool SpaceBlockReadyAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return true;
}

bool SurfaceBlockReadyAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return surfaceReady;
}

bool ShipIsDriving(void)
{
    return shipRuntime.driving;
}

static void ResetCollisionWorld(void)
{
    wallEnabled = false;
    ceilingEnabled = false;
    stairsEnabled = false;
    waterEnabled = false;
    groundEnabled = false;
    ecologyPlant = BLOCK_AIR;
    proceduralWaterEnabled = false;
    surfaceReady = true;
    shipRuntime = (ShipRuntime){0};
    proceduralWaterSurface = 0.0f;
    waterMinY = 1;
    waterMaxY = 5;
    topWaterVolume = FLUID_CAPACITY;
    topWaterFlow = Vector3Zero();
    bankHeight = 0;
    bankOverhang = false;
}

static void TestSurfaceStreamingFrontierBlocksWalkingPlayer(void)
{
    ResetCollisionWorld();
    surfaceReady = false;
    Player player = {
        .position = { 0.5f, 10.0f, 0.5f },
        .velocity = { 4.0f, -4.0f, 0.0f },
        .floating = true
    };

    assert(PlayerOverlapsWorld(player.position));
    assert(PlayerMissingSurfaceChunkCount(player.position) == 1);
    MovePlayer(&player, (Vector3){ 2.0f, -2.0f, 0.0f });
    assert(player.position.x == 0.5f);
    assert(player.position.y == 10.0f);
    assert(player.velocity.x == 0.0f);
    assert(player.velocity.y == 0.0f);

    surfaceReady = true;
    assert(PlayerMissingSurfaceChunkCount(player.position) == 0);
    MovePlayer(&player, (Vector3){ 1.0f, -1.0f, 0.0f });
    assert(player.position.x > 0.5f);
    assert(player.position.y < 10.0f);
}

static void TestShipMayCrossSurfaceStreamingFrontier(void)
{
    ResetCollisionWorld();
    surfaceReady = false;
    shipRuntime.driving = true;
    Player player = {
        .position = { 0.5f, 10.0f, 0.5f },
        .floating = true
    };

    assert(!PlayerOverlapsWorld(player.position));
    MovePlayer(&player, (Vector3){ 1.0f, -1.0f, 0.0f });
    assert(player.position.x > 0.5f);
    assert(player.position.y < 10.0f);
}

static void TestHighSpeedHorizontalMovementStopsAtWall(void)
{
    ResetCollisionWorld();
    wallEnabled = true;
    Player player = {
        .position = { 0.5f, 1.0f, 0.5f },
        .velocity = { 8.0f, 0.0f, 0.0f },
        .onGround = false,
        .floating = true
    };

    MovePlayer(&player, (Vector3){ 4.0f, 0.0f, 0.0f });

    assert(isfinite(player.position.x));
    assert(player.position.x + PLAYER_RADIUS <= 2.0001f);
    assert(player.position.x > 1.0f);
    assert(player.velocity.x == 0.0f);
}

static void TestHighSpeedVerticalMovementStopsAtCeiling(void)
{
    ResetCollisionWorld();
    ceilingEnabled = true;
    Player player = {
        .position = { 0.5f, 0.0f, 0.5f },
        .velocity = { 0.0f, 8.0f, 0.0f },
        .onGround = true,
        .floating = true
    };

    MovePlayer(&player, (Vector3){ 0.0f, 5.0f, 0.0f });

    assert(player.position.y + PLAYER_HEIGHT <= 3.0001f);
    assert(player.velocity.y == 0.0f);
}

static void TestHugeMovementIsBounded(void)
{
    ResetCollisionWorld();
    Player player = {
        .position = { 0.5f, 10.0f, 0.5f },
        .velocity = { 0.0f, 0.0f, 0.0f },
        .onGround = false,
        .floating = true
    };

    MovePlayer(&player, (Vector3){ 1000000.0f, 0.0f, 0.0f });

    assert(isfinite(player.position.x));
    assert(player.position.x <= 16.5001f);
}

static void TestSubstepsPreserveStepUp(void)
{
    ResetCollisionWorld();
    stairsEnabled = true;
    Player player = {
        .position = { 0.5f, 1.0f, 0.1f },
        .velocity = { 5.0f, 0.0f, 0.0f },
        .onGround = true,
        .floating = false
    };

    MovePlayer(&player, (Vector3){ 2.5f, 0.0f, 0.0f });

    assert(player.position.x > 2.0f);
    assert(player.position.y > 1.0f);
    assert(player.position.y <= 1.34f);
}

static void TestNonFiniteMovementIsIgnored(void)
{
    ResetCollisionWorld();
    Player player = {
        .position = { 0.5f, 2.0f, 0.5f },
        .velocity = { 1.0f, 2.0f, 3.0f },
        .onGround = true,
        .floating = false
    };
    Player before = player;

    MovePlayer(&player, (Vector3){ NAN, 0.0f, 0.0f });
    assert(memcmp(&player, &before, sizeof(player)) == 0);
    player.position.x = INFINITY;
    before = player;
    MovePlayer(&player, (Vector3){ 1.0f, 0.0f, 0.0f });
    assert(memcmp(&player, &before, sizeof(player)) == 0);
}

static void TestEcologyPlantsDoNotBlockMovement(void)
{
    const BlockType plants[] = { BLOCK_TALL_GRASS, BLOCK_MOSS_CARPET };
    for (size_t index = 0; index < sizeof(plants) / sizeof(plants[0]); index++) {
        ResetCollisionWorld();
        ecologyPlant = plants[index];
        Player player = {
            .position = { 0.5f, 1.0f, 0.5f },
            .velocity = { 5.0f, 0.0f, 0.0f },
            .floating = true
        };
        MovePlayer(&player, (Vector3){ 3.0f, 0.0f, 0.0f });
        assert(player.position.x > 3.0f);
    }
}

static void TestInvalidCollisionPositionsAreBlocked(void)
{
    ResetCollisionWorld();
    assert(PlayerOverlapsWorld((Vector3){ NAN, 2.0f, 0.0f }));
    assert(PlayerOverlapsWorld((Vector3){ 0x1p31f, 2.0f, 0.0f }));
    assert(PlayerOverlapsWorld((Vector3){ 0.0f, 0x1p31f, 0.0f }));
    assert(!PlayerOverlapsWorld(
        (Vector3){ 0.0f, (float)SURFACE_MIN_Y, 0.0f }));
    assert(PlayerOverlapsWorld(
        (Vector3){ 0.0f, (float)SURFACE_MIN_Y - 0.25f, 0.0f }));
    assert(PlayerOverlapsWorld((Vector3){
        0.0f, (float)SURFACE_MAX_Y_EXCLUSIVE - 1.0f, 0.0f
    }));
}

static bool TestCameraPointInsideSolid(void *user, Vector3 position)
{
    (void)user;
    return PlayerCameraPositionInsideSolid(position);
}

static void TestCameraIsPushedOutOfSolidBlocks(void)
{
    ResetCollisionWorld();
    wallEnabled = true;
    Vector3 inside = { 2.5f, 1.5f, 0.5f };
    Vector3 pivot = { 1.5f, 1.5f, 0.5f };
    assert(PlayerCameraPositionInsideSolid(inside));
    const CameraWorldOps ops = { .pointInsideSolid = TestCameraPointInsideSolid };

    Vector3 resolved = CameraResolvePosition(&ops, pivot, inside);
    assert(!PlayerCameraPositionInsideSolid(resolved));
    assert(resolved.x < 2.0f);

    resolved = CameraResolvePosition(&ops, inside, inside);
    assert(!PlayerCameraPositionInsideSolid(resolved));

    waterEnabled = true;
    assert(!PlayerCameraPositionInsideSolid((Vector3){ 0.5f, 2.5f, 0.5f }));
}

static void TestNeutralActorMotionSolver(void)
{
    ResetCollisionWorld();
    ActorBody body = {
        .position = { 0.5f, 2.0f, 0.5f },
        .velocity = { 2.0f, 0.0f, 0.0f },
        .yaw = 0.75f,
        .pitch = -0.2f,
        .onGround = true,
        .floating = false
    };
    const ActorBody before = body;
    const ActorMotionRequest request = {
        .delta = { 1.0f, 0.0f, 0.0f },
        .allowUnready = false,
        .canStepUp = true
    };
    const ActorCollider collider = {
        .radius = PLAYER_RADIUS,
        .height = PLAYER_HEIGHT,
        .stepHeight = 0.5f
    };
    ActorMotionResult result;
    assert(WorldActorResolveMotion(&body, &collider, &request, &result));
    assert(result.moved);
    assert(fabsf(result.body.position.x - 1.5f) < 1e-5f);
    assert(result.body.yaw == before.yaw && result.body.pitch == before.pitch);
    assert(Vector3Distance(body.position, before.position) == 0.0f);
}

static void TestRuntimeStateIsPerPlayer(void)
{
    Player first = { 0 };
    Player second = { 0 };

    first.wasInWater = true;
    first.stepTimer = 1.25f;
    assert(!second.wasInWater);
    assert(second.stepTimer == 0.0f);

    second.wasInWater = true;
    second.stepTimer = 2.5f;
    assert(first.wasInWater);
    assert(first.stepTimer == 1.25f);
}

static void TestRuntimeStateReset(void)
{
    Player player = {
        .wasInWater = true,
        .stepTimer = NAN
    };

    PlayerResetRuntimeState(&player);
    assert(!player.wasInWater);
    assert(player.stepTimer == 0.0f);
    PlayerResetRuntimeState(NULL);
}

static void TestWaterStateUsesActualColumnSurface(void)
{
    ResetCollisionWorld();
    waterEnabled = true;
    PlayerWaterState water = PlayerWaterStateAt(
        (Vector3){ 0.5f, 1.01f, 0.5f });
    assert(water.feetSubmerged);
    assert(water.bodySubmerged);
    assert(water.eyesSubmerged);
    assert(fabsf(water.surfaceY - 6.0f) < 0.0001f);
    assert(fabsf(water.eyeDepth - (6.0f - 1.01f - EYE_HEIGHT)) < 0.0001f);

    proceduralWaterEnabled = true;
    proceduralWaterSurface = 81.0f;
    water = PlayerWaterStateAt((Vector3){ 0.5f, 1.01f, 0.5f });
    assert(fabsf(water.surfaceY - 6.0f) < 0.0001f);

    waterMinY = -2000;
    waterMaxY = 80;
    water = PlayerWaterStateAt((Vector3){ 0.5f, -1000.0f, 0.5f });
    assert(fabsf(water.surfaceY - 81.0f) < 0.0001f);
    assert(fabsf(water.eyeDepth - (81.0f + 1000.0f - EYE_HEIGHT)) <
           0.0001f);
    proceduralWaterEnabled = false;
    waterMinY = 1;
    waterMaxY = 5;

    water = PlayerWaterStateAt((Vector3){ 0.5f, 5.20f, 0.5f });
    assert(water.feetSubmerged);
    assert(!water.bodySubmerged);
    assert(!water.eyesSubmerged);
    assert(water.eyeDepth == 0.0f);
}

static void TestPartialColumnAndCurrent(void)
{
    ResetCollisionWorld();
    waterEnabled = true;
    topWaterFlow = (Vector3){ 1.0f, -0.5f, 0.25f };
    topWaterVolume = 51;  // A shallow top layer above a full cell.
    Vector3 feet = { 0.5f, 3.85f, 0.5f };
    PlayerWaterState sample = PlayerWaterStateAt(feet);
    assert(sample.bodySubmerged && !sample.eyesSubmerged);
    assert(fabsf(sample.surfaceY - 5.2f) < 0.0001f);
    assert(Vector3LengthSqr(sample.flowVelocity) == 0.0f);
    feet.y = 3.55f;
    sample = PlayerWaterStateAt(feet);
    assert(sample.eyesSubmerged && fabsf(sample.eyeDepth - 0.10f) < 1e-5f);
    assert(Vector3Distance(sample.flowVelocity, Vector3Scale(topWaterFlow, 0.25f)) < 1e-5f);
    feet.y = 4.2f;
    sample = PlayerWaterStateAt(feet);
    assert(sample.bodySubmerged && !sample.eyesSubmerged);
    assert(Vector3Distance(sample.flowVelocity, Vector3Scale(topWaterFlow, 2.0f / 3.0f)) < 1e-5f);
    feet.y = 4.4f;
    sample = PlayerWaterStateAt(feet);
    assert(sample.feetSubmerged && !sample.bodySubmerged);
    assert(fabsf(sample.surfaceY - 5.2f) < 0.0001f);
}

static void TestEnvironmentQueryMatchesPlayerAdapters(void)
{
    ResetCollisionWorld();
    waterEnabled = true;
    WorldWaterSample neutral = WorldWaterSampleAt(
        (Vector3){ 0.5f, 1.01f, 0.5f }, EYE_HEIGHT, PLAYER_HEIGHT);
    PlayerWaterState player = PlayerWaterStateAt(
        (Vector3){ 0.5f, 1.01f, 0.5f });
    assert(neutral.feetSubmerged == player.feetSubmerged);
    assert(neutral.bodySubmerged == player.bodySubmerged);
    assert(neutral.eyesSubmerged == player.eyesSubmerged);
    assert(neutral.surfaceY == player.surfaceY);
    assert(neutral.eyeDepth == player.eyeDepth);

    WorldEnvironmentSample environment = WorldEnvironmentSampleAt(
        (Vector3){ 0.5f, 1.01f, 0.5f }, EYE_HEIGHT, PLAYER_HEIGHT, 12.5);
    assert(environment.simulationTime == 12.5);
    assert(environment.water.surfaceY == neutral.surfaceY);
    assert(environment.gravity.gravityScale == 1.0f);
    assert(environment.gravity.acceleration.y == -GRAVITY);
    assert(environment.gravity.ruleCount == 0u);
    assert(!environment.gravity.inSpace);
    assert(!environment.tornado.active);
    assert(environment.tornado.exposure == 0.0f);

    testTornadoForce = (TornadoForceSample){
        .acceleration = { 1.0f, 2.0f, 3.0f },
        .exposure = 0.75f,
        .localWindMps = 18.0f,
        .horizontalDistance = 4.0f
    };
    environment = WorldEnvironmentSampleAt(
        (Vector3){ 0.5f, 1.01f, 0.5f }, EYE_HEIGHT, PLAYER_HEIGHT, 12.5);
    assert(environment.tornado.active);
    assert(environment.tornado.acceleration.x == 1.0f);
    assert(environment.tornado.acceleration.y == 2.0f);
    assert(environment.tornado.acceleration.z == 3.0f);
    assert(environment.tornado.exposure == 0.75f);
    assert(environment.tornado.localWindMps == 18.0f);
    assert(environment.tornado.horizontalDistance == 4.0f);
    assert(fabsf(testTornadoSamplePosition.y -
                 (1.01f + EYE_HEIGHT * 0.52f)) < 1e-6f);
    testTornadoForce = (TornadoForceSample){ 0 };
    assert(!WorldTornadoSampleAt((Vector3){ NAN, 0.0f, 0.0f }).active);

    WorldRuleSet rules;
    WorldRuleSetInit(&rules);
    assert(WorldRuleSetAdd(&rules, &(WorldRule){
        .stage = WORLD_RULE_STAGE_GRAVITY,
        .priority = 0,
        .scope = { WORLD_RULE_SCOPE_BODY, 7u, 0u },
        .operation = WORLD_RULE_ADD,
        .value = { 0.0f, 0.0f, 0.25f }
    }) > 0);
    assert(WorldRuleSetAdd(&rules, &(WorldRule){
        .stage = WORLD_RULE_STAGE_WATER,
        .priority = 0,
        .scope = { WORLD_RULE_SCOPE_BODY, 7u, 0u },
        .operation = WORLD_RULE_ADD,
        .value = { 0.5f, 0.0f, 0.0f }
    }) > 0);
    environment = WorldEnvironmentSampleAtWithRules(
        (Vector3){ 0.5f, 1.01f, 0.5f }, EYE_HEIGHT, PLAYER_HEIGHT, 12.5,
        7u, 0u, &rules);
    assert(environment.gravity.ruleCount == 1u);
    assert(fabsf(environment.gravity.acceleration.z - 0.25f) < 1e-6f);
    assert(environment.waterRuleCount == 1u);
    assert(fabsf(environment.water.flowVelocity.x - 0.5f) < 1e-6f);
    environment = WorldEnvironmentSampleAtWithRules(
        (Vector3){ 0.5f, 1.01f, 0.5f }, EYE_HEIGHT, PLAYER_HEIGHT, 12.5,
        8u, 0u, &rules);
    assert(environment.gravity.ruleCount == 0u);
    assert(environment.waterRuleCount == 0u);
}

static void TestPlayerWorldOpsConsumeRuntimeRules(void)
{
    ResetCollisionWorld();
    WorldRuleSet rules;
    WorldRuleSetInit(&rules);
    uint32_t bodyId = WorldCurrentSurfaceContext().bodyId;
    assert(WorldRuleSetAdd(&rules, &(WorldRule){
        .stage = WORLD_RULE_STAGE_WATER,
        .priority = 0,
        .scope = { WORLD_RULE_SCOPE_BODY, bodyId, 0u },
        .operation = WORLD_RULE_ADD,
        .value = { 2.0f, 0.0f, 0.0f }
    }) > 0);
    assert(WorldRuleSetAdd(&rules, &(WorldRule){
        .stage = WORLD_RULE_STAGE_GRAVITY,
        .priority = 0,
        .scope = { WORLD_RULE_SCOPE_BODY, bodyId, 0u },
        .operation = WORLD_RULE_ADD,
        .value = { 1.5f, 0.0f, 0.0f }
    }) > 0);

    PlayerWorldOps rulesOps = PlayerWorldOpsWithRules(&rules);
    PlayerInput idle = { 0 };

    waterEnabled = true;
    Player swimming = { .position = { 0.5f, 1.01f, 0.5f } };
    UpdatePlayerWithWorld(&swimming, 1.0f / 60.0f, 20.0,
                          &idle, &rulesOps);
    assert(swimming.velocity.x > 0.0f);

    waterEnabled = false;
    Player falling = { .position = { 0.5f, 10.0f, 0.5f } };
    UpdatePlayerWithWorld(&falling, 1.0f / 60.0f, 20.0,
                          &idle, &rulesOps);
    assert(falling.velocity.x > 0.0f);
    assert(falling.velocity.y < 0.0f);

    WorldRuleSet otherBodyRules;
    WorldRuleSetInit(&otherBodyRules);
    assert(WorldRuleSetAdd(&otherBodyRules, &(WorldRule){
        .stage = WORLD_RULE_STAGE_GRAVITY,
        .priority = 0,
        .scope = { WORLD_RULE_SCOPE_BODY, bodyId + 1u, 0u },
        .operation = WORLD_RULE_ADD,
        .value = { 1.5f, 0.0f, 0.0f }
    }) > 0);
    PlayerWorldOps otherBodyOps = PlayerWorldOpsWithRules(&otherBodyRules);
    Player unaffected = { .position = { 0.5f, 10.0f, 0.5f } };
    UpdatePlayerWithWorld(&unaffected, 1.0f / 60.0f, 20.0,
                          &idle, &otherBodyOps);
    assert(unaffected.velocity.x == 0.0f);
    ResetCollisionWorld();
}

static void TestWorldFrameSurfaceRoundTrip(void)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    WorldFramePoint local = {
        .frame = { WORLD_FRAME_LOCAL, context.bodyId },
        .x = 0.5,
        .y = 12.5,
        .z = 0.5
    };
    WorldFramePoint body;
    assert(WorldFrameTransformPoint(&local, local.frame, 8.0, &body));
    assert(body.frame.kind == WORLD_FRAME_LOCAL &&
           body.x == local.x && body.y == local.y && body.z == local.z);
    assert(WorldFrameTransformPoint(
        &local, (WorldFrameId){ .kind = WORLD_FRAME_BODY_CENTERED,
                                .bodyId = context.bodyId }, 8.0, &body));
    assert(body.frame.kind == WORLD_FRAME_BODY_CENTERED);
    assert(body.frame.bodyId == context.bodyId);
    WorldFramePoint roundTrip;
    assert(WorldFrameTransformPoint(&body, local.frame, 8.1, &roundTrip));
    assert(fabs(roundTrip.x - local.x) < 1e-3);
    assert(fabs(roundTrip.y - local.y) < 1e-3);
    assert(fabs(roundTrip.z - local.z) < 1e-3);
    assert(WorldFrameCanTransform(
        local.frame, (WorldFrameId){ .kind = WORLD_FRAME_SYSTEM,
                                    .bodyId = context.bodyId }));
    local.x = NAN;
    assert(!WorldFrameTransformPoint(
        &local, (WorldFrameId){ .kind = WORLD_FRAME_BODY_CENTERED,
                                .bodyId = context.bodyId }, 8.0, &body));

    local = (WorldFramePoint){
        .frame = { WORLD_FRAME_LOCAL, context.bodyId },
        .x = 0.5,
        .y = 12.5,
        .z = 0.5
    };
    WorldFrameId systemFrame = WorldFrameSystemId(0, 0);
    assert(WorldFrameCanTransform(WorldFrameSaveId(7), systemFrame));
    WorldFramePoint foreign = body;
    foreign.frame.bodyId = context.bodyId + 1;
    assert(!WorldFrameTransformPoint(&foreign, WorldFrameSaveId(foreign.frame.bodyId),
                                     8.0, &roundTrip));
    WorldFramePoint system;
    assert(WorldFrameTransformPoint(&local, systemFrame, 8.0, &system));
    assert(system.frame.kind == WORLD_FRAME_SYSTEM);
    WorldFramePoint systemRoundTrip;
    assert(WorldFrameTransformPoint(&system, local.frame, 8.1,
                                    &systemRoundTrip));
    assert(fabs(systemRoundTrip.x - local.x) < 1e-3);
    assert(fabs(systemRoundTrip.y - local.y) < 1e-3);
    assert(fabs(systemRoundTrip.z - local.z) < 1e-3);
    WorldFramePoint savePoint;
    assert(WorldFrameTransformPoint(
        &system, WorldFrameSaveId(context.bodyId), 8.15, &savePoint));
    assert(savePoint.frame.kind == WORLD_FRAME_LOCAL);
    assert(fabs(savePoint.x - local.x) < 1e-3);
    assert(fabs(savePoint.y - local.y) < 1e-3);
    assert(fabs(savePoint.z - local.z) < 1e-3);

    Vector3 cameraLocal = { 2.0f, 3.0f, 4.0f };
    WorldFramePoint cameraPoint;
    assert(WorldFrameTransformPointToCamera(&local, cameraLocal, 8.2,
                                             &cameraPoint));
    assert(cameraPoint.frame.kind == WORLD_FRAME_RENDER_CAMERA);
    assert(fabs(cameraPoint.x + 1.5) < 1e-6);
    assert(fabs(cameraPoint.y - 9.5) < 1e-6);
    assert(fabs(cameraPoint.z + 3.5) < 1e-6);
    WorldFramePoint cameraRoundTrip;
    assert(WorldFrameTransformPointFromCamera(&cameraPoint, cameraLocal, 8.3,
                                               &cameraRoundTrip));
    assert(fabs(cameraRoundTrip.x - local.x) < 1e-3);
    assert(fabs(cameraRoundTrip.y - local.y) < 1e-3);
    assert(fabs(cameraRoundTrip.z - local.z) < 1e-3);
}

static void TestRightVectorMatchesCameraFrame(void)
{
    const float yaws[] = {0.0f, PI * 0.25f, PI * 0.5f, PI,
                          -PI * 0.5f, 2.0f};
    for (size_t index = 0; index < sizeof(yaws) / sizeof(yaws[0]); index++) {
        Vector3 forward = FlatForward(yaws[index]);
        Vector3 expected = Vector3Normalize(Vector3CrossProduct(
            forward, (Vector3){0.0f, 1.0f, 0.0f}));
        Vector3 right = RightFromYaw(yaws[index]);
        assert(Vector3Distance(right, expected) < 1.0e-6f);
        assert(fabsf(Vector3DotProduct(right, forward)) < 1.0e-6f);
    }
}

static bool TestPlayerWorldMove(const void *user, ActorBody *body,
                                const ActorMotionRequest *request)
{
    (void)user;
    ActorMotionResult result;
    if (!WorldActorResolveMotion(body, PlayerMotionCollider(), request,
                                 &result)) return false;
    *body = result.body;
    return true;
}

static bool TestPlayerWorldOverlaps(const void *user, Vector3 position,
                                    bool allowUnready)
{
    (void)user;
    return PlayerOverlapsWorldWithOptions(position, allowUnready);
}

static bool TestPlayerWorldEnvironment(const void *user, Vector3 position,
                                       double simulationTime,
                                       WorldEnvironmentSample *out)
{
    (void)user;
    (void)simulationTime;
    if (!out) return false;
    *out = (WorldEnvironmentSample){
        .water = PlayerWaterStateAt(position),
        .gravity = {
            .gravityScale = 1.0f,
            .acceleration = { 0.0f, -GRAVITY, 0.0f }
        }
    };
    return true;
}

static const PlayerWorldOps testPlayerWorldOps = {
    .move = TestPlayerWorldMove,
    .overlaps = TestPlayerWorldOverlaps,
    .sampleEnvironment = TestPlayerWorldEnvironment
};

static void TestGroundLocomotionProfileIntegration(void)
{
    ResetCollisionWorld();
    groundEnabled = true;
    Player walking = {
        .position = { 0.5f, 1.0f, 0.5f },
        .onGround = true
    };
    PlayerInput forward = { .forward = 1.0f };
    UpdatePlayerWithWorld(&walking, 1.0f / 60.0f, 30.0,
                          &forward, &testPlayerWorldOps);
    assert(walking.velocity.z > 0 && walking.velocity.z < WALK_SPEED);
    for (int i = 1; i < 120; ++i) {
        UpdatePlayerWithWorld(&walking, 1.0f / 60.0f, 30.0 + i / 60.0,
                              &forward, &testPlayerWorldOps);
    }
    assert(fabsf(walking.velocity.z - WALK_SPEED) < 1e-5f);
    for (int i = 0; i < 8; ++i) {
        UpdatePlayerWithWorld(&walking, 1.0f / 60.0f, 32.0 + i / 60.0,
                              &(PlayerInput){0}, &testPlayerWorldOps);
    }
    assert(walking.velocity.z == 0 && walking.onGround);
    assert(fabsf(walking.position.z - 10.5f) < .0001f);
    assert(fabsf(walking.velocity.x) < 1e-6f);

    Player sprinting = {
        .position = { 0.5f, 1.0f, 0.5f },
        .onGround = true
    };
    PlayerInput sprint = { .forward = 1.0f, .sprint = true };
    UpdatePlayerWithWorld(&sprinting, 1.0f / 60.0f, 30.1,
                          &sprint, &testPlayerWorldOps);
    assert(sprinting.velocity.z > 0 && sprinting.velocity.z < SPRINT_SPEED);
    for (int i = 1; i < 16; ++i) {
        UpdatePlayerWithWorld(&sprinting, 1.0f / 60.0f, 30.1 + i / 60.0,
                              &sprint, &testPlayerWorldOps);
    }
    assert(fabsf(sprinting.velocity.z - SPRINT_SPEED) < 1e-5f);

    Player jumping = {
        .position = { 0.5f, 1.0f, 0.5f },
        .onGround = true
    };
    PlayerInput jump = { .vertical = 1.0f, .jumpPressed = true };
    UpdatePlayerWithWorld(&jumping, 1.0f / 60.0f, 30.2,
                          &jump, &testPlayerWorldOps);
    assert(jumping.velocity.y > 0.0f);
    assert(!jumping.onGround);
    float jumpVelocity = jumping.velocity.y;
    PlayerInput afterJump = { 0 };
    UpdatePlayerWithWorld(&jumping, 1.0f / 60.0f, 30.3,
                          &afterJump, &testPlayerWorldOps);
    assert(jumping.velocity.y < jumpVelocity);
    ResetCollisionWorld();
}


static void TestLandingFeedback(void)
{
    ResetCollisionWorld();
    groundEnabled = true;
    Player player = { .position = { .5f, 2.5f, .5f } };
    GameEffectsReset();
    for (int i = 0; i < 90; ++i) {
        UpdatePlayerWithWorld(&player, 1.0f / 60.0f, i / 60.0,
                              &(PlayerInput){0}, &testPlayerWorldOps);
    }
    assert(player.onGround);
    GameEffect effect;
    assert(GameEffectsPoll(&effect));
    assert(effect.type == GAME_EFFECT_AUDIO && effect.data.audio.cue == GAME_AUDIO_STEP);
    assert(!GameEffectsPoll(&effect));
    player = (Player){ .position = { .5f, 1.3f, .5f } };
    for (int i = 0; i < 30; ++i) {
        UpdatePlayerWithWorld(&player, 1.0f / 60.0f, i / 60.0,
                              &(PlayerInput){0}, &testPlayerWorldOps);
    }
    assert(player.onGround && !GameEffectsPoll(&effect));
}

static void SwimTicks(Player *player, PlayerInput input, int frames)
{
    for (int i = 0; i < frames; ++i) {
        UpdatePlayerWithWorld(player, 1.0f / 60.0f, i / 60.0,
                              &input, &testPlayerWorldOps);
        assert(!PlayerOverlapsWorld(player->position));
    }
}

static void TestSwimmingSurfaceAndBank(void)
{
    ResetCollisionWorld();
    waterEnabled = groundEnabled = true;
    Player player = { .position = { 0.5f, 4.7f, 0.5f } };
    PlayerInput rise = { .vertical = 1.0f };
    SwimTicks(&player, rise, 120);
    assert(player.position.y > 4.85f && player.position.y < 5.0f);
    assert(fabsf(player.velocity.y) < 0.01f);
    SwimTicks(&player, (PlayerInput){ .vertical = -1.0f }, 45);
    assert(PlayerWaterStateAt(player.position).eyesSubmerged);
    assert(player.position.y < 3.5f);
    SwimTicks(&player, (PlayerInput){0}, 420);
    assert(fabsf(player.position.y - 4.65f) < 0.01f);
    assert(fabsf(player.velocity.y) < 0.01f);
    assert(!PlayerWaterStateAt(player.position).eyesSubmerged);

    PlayerInput exit = { .strafe = -1.0f, .vertical = 1.0f };
    bankHeight = 7;
    SwimTicks(&player, exit, 90);
    assert(player.position.x < 2.0f && player.position.y < 5.0f);
    bankHeight = 6;
    bankOverhang = true;
    SwimTicks(&player, exit, 60);
    assert(player.position.x < 2.0f && player.position.y < 5.0f);
    bankOverhang = false;
    SwimTicks(&player, exit, 90);
    assert(player.position.x > 3.0f && player.onGround);
    assert(fabsf(player.position.y - 6.0f) < 0.01f);
    assert(!PlayerWaterStateAt(player.position).feetSubmerged);
}

static void TestSwimmingSpeedAndAscent(void)
{
    ResetCollisionWorld();
    waterEnabled = true;
    groundEnabled = true;
    Player player = {
        .position = { 0.5f, 1.01f, 0.5f },
        .yaw = 0.0f,
        .onGround = true
    };
    PlayerInput forward = { .forward = 1.0f };
    for (int frame = 0; frame < 120; frame++) {
        UpdatePlayerWithWorld(&player, 1.0f / 60.0f, (double)frame / 60.0,
                              &forward, &testPlayerWorldOps);
    }
    float distance = player.position.z - 0.5f;
    assert(distance > 5.0f && distance < 6.1f);

    player = (Player){
        .position = { 0.5f, 1.01f, 0.5f },
        .yaw = 0.0f,
        .onGround = true
    };
    PlayerInput ascend = { .vertical = 1.0f, .jumpPressed = true };
    for (int frame = 0; frame < 120; frame++) {
        ascend.jumpPressed = frame == 0;
        UpdatePlayerWithWorld(&player, 1.0f / 60.0f, (double)frame / 60.0,
                              &ascend, &testPlayerWorldOps);
    }
    assert(player.position.y > 3.01f);
}

/* Cube branch: the body box must collide with solid terrain and must treat
 * ungenerated terrain as a wall for a walking player. */
static void TestCubeOverlapBranch(void)
{
    /* Find the ground cell under the origin once, then stand two cells up. */
    SurfacePose probe;
    assert(SurfacePoseFromGeographic(0, 0.0, 0.0, 0.0, 0.0, 0.0, &probe));
    SurfaceAddress cell;
    assert(SurfaceCellFromPoint(0, probe.position, &cell));

    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = cell.radial;

    /* Feet on the ground top: the body sits above the solid cell. */
    assert(!PlayerOverlapsWorld((Vector3){0.5f, (float)cell.radial + 1.0f, 0.5f}));

    /* Body sunk into the ground cell collides. */
    assert(PlayerOverlapsWorld((Vector3){0.5f, (float)cell.radial - 0.5f, 0.5f}));

    /* Ungenerated terrain blocks a walking player. */
    cubeTerrainKnown = false;
    assert(PlayerOverlapsWorld((Vector3){0.5f, (float)cell.radial + 1.0f, 0.5f}));

    cubeTerrainKnown = true;
    cubeSurface = false;
}

static void TestCubeDecorationBlocksArePassable(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = -100000;

    SurfacePose pose;
    assert(SurfacePoseFromGeographic(0, 0.0, 0.0, 40.0, 0.0, 0.0, &pose));
    Vector3 position;
    assert(PlayerLocalFromSurfacePose(&pose, &position));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideEnabled = true;

    const BlockType passable[] = {
        BLOCK_FLOWER, BLOCK_TALL_GRASS, BLOCK_FERN, BLOCK_REED,
        BLOCK_COMMON_REED, BLOCK_MOSS_CARPET, BLOCK_LEAF_LITTER,
        BLOCK_SPHAGNUM, BLOCK_FENCE_GATE_OPEN, BLOCK_LAVA
    };
    for (size_t index = 0; index < sizeof(passable) / sizeof(passable[0]); index++) {
        cubeOverrideBlock = passable[index];
        assert(BlockCatalogGet(cubeOverrideBlock)->collisionHeight <= 0.0f);
        assert(!PlayerOverlapsWorld(position));
    }

    cubeOverrideBlock = BLOCK_STONE;
    assert(PlayerOverlapsWorld(position));

    cubeOverrideEnabled = false;
    cubeSurface = false;
}

static void TestCubeReadinessUsesPhysicalBodyCells(void)
{
    cubeSurface = true;
    cubeTerrainKnown = false;
    surfaceReady = true; /* Stub says the legacy map column is ready. */

    SurfacePose pose;
    assert(SurfacePoseFromGeographic(0, 0.0, 0.0, 40.0, 0.0, 0.0, &pose));
    Vector3 position;
    assert(PlayerLocalFromSurfacePose(&pose, &position));

    /* The cube body has unknown cells, so readiness must agree with collision
     * even though the legacy SurfaceBlockReadyAt stub returns true. */
    assert(PlayerMissingSurfaceChunkCount(position) > 0);
    assert(PlayerOverlapsWorld(position));

    cubeTerrainKnown = true;
    cubeGroundRadial = -100000;
    assert(PlayerMissingSurfaceChunkCount(position) == 0);
    assert(!PlayerOverlapsWorld(position));
    cubeOverrideEnabled = false;
    cubeSurface = false;
}

/* Cube movement must be physical: the same input travels the same distance in
 * blocks regardless of latitude. Stepping in map cells would make it shrink
 * with latitude, which is exactly the defect this path replaces. */
static double CubeTravel(Vector3 from, Vector3 to)
{
    Vector3 a = SurfaceDirectionFromMapCoordinates(from.x, from.z);
    Vector3 b = SurfaceDirectionFromMapCoordinates(to.x, to.z);
    // At planetary radius the dot product alone rounds to 1 for short walks.
    return atan2(Vector3Length(Vector3CrossProduct(a,b)), Vector3DotProduct(a,b)) *
           (SURFACE_MAP_RADIUS + from.y);
}

/* The two conversions must agree with PlayerOverlapsCubeWorld's own convention:
 * legacy Y is height above the mean sphere, so a standing player's Y survives a
 * move unchanged when the move is purely horizontal. A radial offset of one
 * sphere radius would move the body by thousands of blocks. */
static void TestCubeHeightSurvivesMovement(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = -100000;

    Player player = {0};
    const float startY = 70.0f;
    player.position = (Vector3){0.5f, startY, 0.5f};
    for (int i = 0; i < 4; i++)
        MovePlayer(&player, (Vector3){0.5f, 0.0f, 0.0f});
    /* Height must be preserved to within float noise, not shifted by R. */
    assert(fabsf(player.position.y - startY) < 1.0f);
    cubeSurface = false;
}

/* A grounded player must still be able to walk. Gravity contributes a small
 * negative delta.y every frame; if the whole displacement is tested at once,
 * that term pushes the endpoint into the floor and vetoes horizontal motion. */
static void TestCubeGroundedPlayerWalks(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    /* Solid at or below radial 40, air above. */
    cubeGroundRadial = 40;

    Player player = {0};
    /* Feet rest on top of the solid cell: solid covers radial <= 40, so the
     * body starts at 41 and the first small fall reaches the contact height. */
    player.position = (Vector3){0.5f, 41.0f, 0.5f};
    player.onGround = false;

    /* Fall until the ground stops the player; the blocked downward move is
     * what marks it grounded. */
    for (int i = 0; i < 40 && !player.onGround; i++)
        MovePlayer(&player, (Vector3){0.0f, -0.05f, 0.0f});
    assert(player.onGround);

    /* Now walk. The horizontal component must survive the blocked gravity. */
    float startZ = player.position.z;
    for (int i = 0; i < 20; i++)
        MovePlayer(&player, (Vector3){0.0f, -0.01f, 0.15f});
    assert(fabsf(player.position.z - startZ) > 0.5f);
    cubeSurface = false;
}

static void TestClimbWall(void)
{
    ResetCollisionWorld();
    const PlayerWorldOps world = PlayerWorldOpsDefault();
    const PlayerInput up = {.forward = 1, .vertical = 1};
    const PlayerInput down = {.forward = 1, .vertical = -1};
    const PlayerInput walk = {.forward = 1};
    const float dt = 1.0f / 60;
    groundEnabled = wallEnabled = true;
    Player start = {.position = {1.71f, 1, .5f}, .yaw = PI/2, .onGround = true};
    Player actor = start;
    for (int i = 0; i < 6; ++i)
        UpdatePlayerWithWorld(&actor, dt, 0, &walk, &world);
    assert(actor.position.y == 1 && actor.onGround && actor.position.x < 1.73f);
    for (int i = 0; i < 40; ++i)
        UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.position.y > 2 && !actor.onGround && !PlayerOverlapsWorld(actor.position));
    float rockSpeed = actor.velocity.y;
    float height = actor.position.y;
    for (int i = 0; i < 12; ++i)
        UpdatePlayerWithWorld(&actor, dt, 0, &down, &world);
    assert(actor.position.y < height && actor.velocity.y < 0 && actor.velocity.y > -2);
    UpdatePlayerWithWorld(&actor, dt, 0, &walk, &world);
    assert(actor.velocity.y < -1.6f);
    wallMaterial = BLOCK_WOOD_LATTICE;
    actor = start;
    UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.velocity.y > rockSpeed);
    actor = start;
    actor.yaw = -PI/2;
    UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.onGround && actor.position.y == 1);
    const PlayerInput jump = {.forward = 1, .vertical = 1, .jumpPressed = true};
    UpdatePlayerWithWorld(&actor, dt, 0, &jump, &world);
    assert(!actor.onGround && actor.velocity.y > 6);
    actor = start;
    UpdatePlayerWithWorld(&actor, dt, 0, &jump, &world);
    assert(!actor.onGround && actor.velocity.y > rockSpeed && actor.velocity.y < 4);
    const PlayerInput shimmy = {.forward = 1, .vertical = 1, .strafe = 1};
    for (int i = 0; i < 10; ++i)
        UpdatePlayerWithWorld(&actor, dt, 0, &shimmy, &world);
    assert(actor.position.z > start.position.z + .15f && actor.position.y > 1.4f);
    const BlockType slippery[] = {BLOCK_ICE, BLOCK_MARBLE, BLOCK_GLASS, BLOCK_STONE_STAIRS};
    for (unsigned i = 0; i < sizeof slippery / sizeof slippery[0]; ++i) {
        wallMaterial = slippery[i];
        actor = start;
        UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
        assert(actor.velocity.y <= 0);
    }
    wallMaterial = BLOCK_STONE;
    waterEnabled = true;
    waterMaxY = 1;
    actor = start;
    actor.position.y = 1.2f;
    actor.onGround = false;
    assert(PlayerWaterStateAt(actor.position).feetSubmerged);
    assert(!PlayerWaterStateAt(actor.position).bodySubmerged);
    UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.velocity.y < 0);

    // W + Space is shared. A flooded ladder leaves the player swimming.
    // Draining the water restores normal grip without another key press.
    wallMaterial = BLOCK_WOOD_LATTICE;
    waterMaxY = 2;
    actor = start;
    actor.position.y = 1.65f;
    actor.onGround = false;
    for (int i = 0; i < 80; ++i) UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(PlayerWaterStateAt(actor.position).bodySubmerged);
    assert(actor.position.y < 2 && fabsf(actor.velocity.y) < .1f);
    waterEnabled = false;
    UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.velocity.y > 3 && actor.position.y > 1.8f);
    wallMaterial = BLOCK_STONE;
    ResetCollisionWorld();
}

static void TestCubeClimbWall(void)
{
    const PlayerWorldOps world = PlayerWorldOpsDefault();
    const PlayerInput up = {.forward = 1, .vertical = 1};
    const float dt = 1.0f / 60;
    cubeSurface = cubeTerrainKnown = true;
    cubeGroundRadial = 0;
    cubeWallTop = 4;
    Player start = {.position = {-.6f, 1, .30f}, .yaw = PI, .onGround = true};
    Player actor = start;
    ceilingEnabled = true;
    for (int i = 0; i < 32; ++i)
        UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
    assert(actor.position.y > 1.15f && actor.position.y <= 1.251f && actor.velocity.y == 0);
    ceilingEnabled = false;
    cubeTerrainKnown = false;
    ActorBody body = {.position = start.position, .yaw = PI};
    assert(WorldActorWallGrip(&body, PlayerMotionCollider()) == ACTOR_GRIP_NONE);
    cubeTerrainKnown = true;
    for (int i = 0; i < 2; ++i) {
        wallMaterial = i == 0 ? BLOCK_BASALT : BLOCK_WOOD_LATTICE;
        actor = start;
        for (int j = 0; j < 200; ++j) {
            UpdatePlayerWithWorld(&actor, dt, 0, &up, &world);
            assert(!PlayerOverlapsWorld(actor.position));
            if (actor.position.z < -.08f) break;
        }
        assert(actor.position.z < -.08f && actor.position.y > 4.99f);
    }
    wallMaterial = BLOCK_STONE;
    cubeWallTop = 0;
    cubeSurface = false;
}

/* At the equator the +X face's V coordinate grows toward local -Z. */
static void TestCubeSteps(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = 0;
    cubeOverrideEnabled = true;
    cubeOverrideAddress = (SurfaceAddress){0, SURFACE_FACE_POS_X,
        SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 1};
    cubeOverrideBlock = BLOCK_SLAB;
    assert(PlayerOverlapsWorld((Vector3){-.6f, 1.47f, -.6f}));
    assert(!PlayerOverlapsWorld((Vector3){-.6f, 1.51f, -.6f}));
    Player start = { .position = {-.6f, 1, .4f}, .onGround = true };
    Player walker = start;
    for (int i=0; i<10; ++i) MovePlayer(&walker, (Vector3){0,-.006f,-.1f});
    assert(walker.position.z < -.55f && walker.onGround);
    assert(fabsf(walker.position.y - 1.5f) < .003f);
    for (int i=0; i<10; ++i) {
        MovePlayer(&walker, (Vector3){0,-.006f,.1f});
        if (walker.position.z > PLAYER_RADIUS + .003f)
            assert(walker.onGround && fabsf(walker.position.y - 1) < .003f);
    }
    assert(walker.position.z > .35f && walker.onGround);
    assert(fabsf(walker.position.y - 1) < .003f);

    // A half-metre step with only 25 cm of headroom must stay impassable.
    ceilingEnabled = true;
    walker = start;
    for (int i=0; i<10; ++i) MovePlayer(&walker, (Vector3){0,-.006f,-.1f});
    assert(walker.position.z > .26f && walker.position.y < 1.01f);
    ceilingEnabled = false;
    walker = start;
    walker.velocity.z = -WALK_SPEED;
    PlayerInput backward = {.forward = -1};
    for (int i=0; i<2; ++i) {
        UpdatePlayerWithWorld(&walker, 1.0f / 60, i / 60.0,
                              &backward, &testPlayerWorldOps);
    }
    assert(walker.onGround && fabsf(walker.position.y - 1.5f) < .003f);
    assert(walker.velocity.z < 0 && walker.velocity.z > -WALK_SPEED);

    cubeOverrideBlock = BLOCK_STONE_STAIRS;
    walker = start;
    bool tread[3] = {false};
    for (int i=0; i<17; ++i) {
        MovePlayer(&walker, (Vector3){0,-.006f,-.08f});
        assert(walker.onGround);
        for (int j=0; j<3; ++j) {
            if (fabsf(walker.position.y - (1 + (j + 1) / 3.0f)) < .003f)
                tread[j] = true;
        }
    }
    assert(tread[0] && tread[1] && tread[2]);
    for (int i=0; i<17; ++i) {
        MovePlayer(&walker, (Vector3){0,-.006f,.08f});
        assert(walker.onGround);
    }
    assert(walker.position.z > .35f && fabsf(walker.position.y - 1) < .003f);
    cubeOverrideBlock = BLOCK_STONE;
    walker = start;
    for (int i=0; i<10; ++i) MovePlayer(&walker, (Vector3){0,-.006f,-.1f});
    assert(walker.position.z > .26f && walker.position.y < 1.01f);
    // A full block is too tall for step-down. Step off and fall freely.
    walker = (Player){ .position = {-.6f, 2, .2f}, .onGround = true };
    for (int i=0; i<3; ++i) MovePlayer(&walker, (Vector3){0,-.006f,.1f});
    assert(!walker.onGround && walker.position.y > 1.95f && walker.position.y < 2);
    // A hard landing must end on the floor, not one old substep above it.
    walker = (Player){ .position = {-.6f, 2.19f, -.6f}, .velocity = {0,-25,0} };
    MovePlayer(&walker, (Vector3){0,-.22f,0});
    assert(walker.onGround && walker.velocity.y == 0);
    assert(fabsf(walker.position.y - 2) < .003f);
    cubeOverrideEnabled = false;
    cubeSurface = false;
}

/* Replay the forest walk away from the map origin. The same held duration
 * plus braking must preserve the final 10 metre displacement. */
static void TestCubeWalkingDistance(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = 155;
    Player walker = {.position = {310332.5f, 156.00444f, 166402.5f},
                     .onGround = true, .yaw = .725232f};
    PlayerInput walk = {.forward = 1};
    SurfacePose start, stop;
    assert(PlayerSurfacePoseFromLocal(walker.position, &start));
    for (int i = 0; i < 128; ++i) {
        if (i == 120) walk.forward = 0;
        UpdatePlayerWithWorld(&walker, 1.0f / 60, i / 60.0,
                              &walk, &testPlayerWorldOps);
    }
    assert(walker.onGround && walker.velocity.x == 0 && walker.velocity.z == 0);
    assert(PlayerSurfacePoseFromLocal(walker.position, &stop));
    double distance = SurfaceVectorLength(SurfaceVectorSubtract(stop.position, start.position));
    assert(fabs(distance - 10) < .025);
    assert(fabsf(walker.position.x - 310344.71875f) < .04f);
    assert(fabsf(walker.position.z - 166409.96875f) < .04f);
    cubeSurface = false;
}

/* A level deck in the building frame slopes relative to local gravity.
 * Cross an inlaid stripe uphill, stop at a pier, then walk back downhill. */
static void TestWalkingOnMonument(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = 0;
    MonumentAtlas atlas = {.count=1};
    MonumentSite *s = &atlas.sites[0];
    s->kind = MONUMENT_RING;
    s->datum = 1340;
    s->span = 9984;
    SurfacePose origin;
    assert(SurfacePoseFromGeographic(0,0,0,s->datum,0,0,&origin));
    assert(SurfacePoseBasis(&origin,&s->frame));
    playerContract.monuments = &atlas;
    Player player = {0};
    SurfaceVector p = SurfacePointFromLocal(&s->frame,(Vector3){-3120,1,-741});
    assert(SurfacePoseFromGeographic(0,atan2(p.z,p.x),atan2(p.y,hypot(p.x,p.z)),
                                     SurfaceVectorLength(p)-SURFACE_RADIUS_BLOCKS,0,0,&origin));
    assert(SurfacePoseToMap(&origin,0,0,&player.position,&player.surfaceRemainder));
    for (int i=0; i<15; ++i) MovePlayer(&player,(Vector3){0,-.1f,0});
    assert(player.onGround);
    for (int i=0; i<270; ++i) MovePlayer(&player,(Vector3){-.16f,-.01f,0});
    assert(WorldActorPoseFromLocal(player.position,&origin));
    Vector3 local = SurfacePointToLocal(&s->frame,origin.position);
    assert(local.x < -3152 && local.x > -3153.5f);
    assert(local.y > -.002f && local.y < .025f && player.onGround);
    for (int i=0; i<205; ++i) MovePlayer(&player,(Vector3){.16f,-.01f,0});
    assert(WorldActorPoseFromLocal(player.position,&origin));
    local = SurfacePointToLocal(&s->frame,origin.position);
    assert(fabsf(local.x+3120) < .9f && fabsf(local.y) < .025f);
    playerContract.monuments = NULL;
    cubeSurface = false;
}

static void TestCubeMoveIsPhysical(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = -100000; /* no ground: nothing collides */

    const float step = 0.5f;
    const int steps = 4;
    double travelled[3] = {0};
    /* Three latitudes, all at the same physical height. */
    const float mapZ[3] = {0.5f, SURFACE_FACE_BLOCKS*.4f, SURFACE_FACE_BLOCKS*.9f};
    for (int pass = 0; pass < 3; pass++) {
        Player player = {0};
        /* Legacy Y is height above the mean sphere, so 40 is 40 blocks up. */
        player.position = (Vector3){0.5f, 40.0f, mapZ[pass]};
        Vector3 before = player.position;
        for (int i = 0; i < steps; i++)
            MovePlayer(&player, (Vector3){step, 0.0f, 0.0f});
        travelled[pass] = CubeTravel(before, player.position);
    }
    /* Each pass should travel steps*step blocks. Allow a small tolerance for
     * the float32 projection, but reject latitude-dependent shrinking. */
    for (int pass = 0; pass < 3; pass++) {
        double expected = steps * step;
        if (!(fabs(travelled[pass] - expected) < .03)) {
            fprintf(stderr, "pass=%d travelled=%.4f expected~%.1f\n",
                    pass, travelled[pass], expected);
            assert(0 && "cube movement is not physical");
        }
    }
    cubeSurface = false;
}

static void TestSubpixelMotionAtMapSeam(void)
{
    cubeSurface = cubeTerrainKnown = true;
    cubeGroundRadial = -100000;
    const double half = SURFACE_EQUATOR_BLOCKS*.5;
    Player player = {.position = {half-.125, 40, 0}};
    // At planetary scale a single step is smaller than one float ULP.
    // Travel through the wrap, then return to the same physical point.
    for (int pass = 0; pass < 2; pass++) {
        float delta = pass ? -.001f : .001f;
        for (int i = 0; i < 256; i++) MovePlayer(&player,(Vector3){delta,0,0});
        double x = (double)player.position.x + player.surfaceRemainder.x;
        double arc = remainder(x - (half-.125), 2*half) *
            (SURFACE_RADIUS_BLOCKS+40.0)/SURFACE_MAP_RADIUS;
        assert(fabs(arc - (pass ? 0 : .256)) < 1e-6);
        assert(fabs((double)player.position.y + player.surfaceRemainder.y - 40) < 1e-6);
    }
    cubeSurface = false;
}

static void TestEditableCeilingIsOpenSky(void)
{
    const float top = SURFACE_MAX_Y_EXCLUSIVE;
    cubeSurface = cubeTerrainKnown = true;
    cubeGroundRadial = 10;
    Player pilot = {.position = {0.5f, top - 3, 0.5f}};
    MovePlayer(&pilot, (Vector3){0, 6, 0});
    assert(fabsf(pilot.position.y - (top + 3)) < .01f);
    MovePlayer(&pilot, (Vector3){0, -6, 0});
    assert(fabsf(pilot.position.y - (top - 3)) < .01f);

    cubeGroundRadial = SURFACE_MAX_Y_EXCLUSIVE - 1;
    assert(PlayerOverlapsWorld((Vector3){0, top - .1f, 0}));
    assert(!PlayerOverlapsWorld((Vector3){0, top, 0}));
    assert(PlayerCameraPositionInsideSolid((Vector3){0, top - .5f, 0}));
    assert(!PlayerCameraPositionInsideSolid((Vector3){0, top, 0}));
    assert(PlayerCameraPositionInsideSolid((Vector3){0, top - 1, 0}));
    cubeTerrainKnown = false;
    assert(PlayerMissingSurfaceChunkCount((Vector3){0, top - .25f, 0}) > 0);
    assert(PlayerOverlapsWorld((Vector3){0, top - .25f, 0}));
    pilot = (Player){.position = {0, 50000, 0}};
    assert(!PlayerOverlapsWorld(pilot.position));
    assert(!PlayerCameraPositionInsideSolid(pilot.position));
    assert(PlayerMissingSurfaceChunkCount(pilot.position) == 0);
    MovePlayer(&pilot, (Vector3){4, 4, 0});
    assert(pilot.position.y > 50003 && pilot.position.x > 2);
    cubeTerrainKnown = true;
    cubeSurface = false;
}

/* Fast hull motion must stop on the first occupied or unresolved volume.
 * The obstacle sits off the centreline. The return trip clears it by
 * height, and the seam and pole trials check the transported heading. */
static void TestPlanetaryFlight(void)
{
    cubeSurface=cubeTerrainKnown=true;
    cubeGroundRadial=10;
    const ActorCollider hull={.radius=2.2f,.height=1.8f};
    ActorBody pilot={.position={0,40,0},.velocity={300,0,0}};
    SurfacePose pose;
    assert(WorldActorPoseFromLocal(pilot.position,&pose));
    assert(SurfacePoseDisplace(&pose,55,1.9,.5,&pose));
    assert(SurfaceCellFromPoint(0,pose.position,&cubeOverrideAddress));
    cubeOverrideBlock=BLOCK_STONE;
    cubeOverrideEnabled=true;
    assert(WorldFlightMove(&pilot,&hull,(Vector3){120,0,0})==FLIGHT_SOLID);
    assert(pilot.position.x>50 && pilot.position.x<54 && pilot.velocity.x==0);
    assert(WorldFlightClearance(&pilot,&hull)==FLIGHT_CLEAR);
    assert(WorldFlightMove(&pilot,&hull,(Vector3){-70,0,0})==FLIGHT_CLEAR);
    pilot.position=(Vector3){0,40,0};
    pilot.surfaceRemainder=Vector3Zero();
    assert(WorldFlightMove(&pilot,&hull,(Vector3){120,6,0})==FLIGHT_CLEAR);
    assert(pilot.position.x>119);
    assert(WorldFlightMove(&pilot,&hull,(Vector3){-120,-6,0})==FLIGHT_CLEAR);
    cubeOverrideEnabled=false;
    assert(WorldFlightMove(&pilot,&hull,(Vector3){1,-90,0})==FLIGHT_SOLID);
    assert(fabs(pilot.position.y-11)<.008 && pilot.onGround);
    assert(WorldFlightMove(&pilot,&hull,(Vector3){0,10,0})==FLIGHT_CLEAR);

    cubeTerrainKnown=false;
    Vector3 before=pilot.position;
    assert(WorldFlightMove(&pilot,&hull,(Vector3){100,0,0})==FLIGHT_PENDING);
    assert(Vector3Distance(before,pilot.position)==0);
    pilot=(ActorBody){.position={0,SURFACE_MAX_Y_EXCLUSIVE+70,0}};
    assert(WorldFlightMove(&pilot,&hull,(Vector3){0,-120,0})==FLIGHT_PENDING);
    assert(fabs(pilot.position.y-SURFACE_MAX_Y_EXCLUSIVE)<.01);
    ActorBody aerial = {.position={0,6400,0}};
    flightSky = 6000;
    // Unpublished slabs still have empty air beneath and between them.
    assert(TerrainLayersAddRock(&flightLayers,6410,6440));
    assert(TerrainLayersAddRock(&flightLayers,6470,6500));
    assert(!PlayerCameraPositionInsideSolid((Vector3){0,6409.5f,0}));
    assert(PlayerCameraPositionInsideSolid((Vector3){0,6410.5f,0}));
    assert(!PlayerCameraPositionInsideSolid((Vector3){0,6440.5f,0}));
    assert(PlayerCameraPositionInsideSolid((Vector3){0,6499.5f,0}));
    assert(!PlayerCameraPositionInsideSolid((Vector3){0,6500.5f,0}));
    ActorBody crossing = {.position={0,6400,0}};
    assert(WorldFlightMove(&crossing,&hull,(Vector3){120,0,0})==FLIGHT_CLEAR);
    assert(WorldFlightMove(&crossing,&hull,(Vector3){0,120,0})==FLIGHT_PENDING);
    assert(fabsf(crossing.position.y+1.8f-6410)<.01f);
    crossing = (ActorBody){.position={0,6450,0}};
    assert(WorldFlightMove(&crossing,&hull,(Vector3){120,0,0})==FLIGHT_CLEAR);
    assert(WorldFlightMove(&crossing,&hull,(Vector3){0,-90,0})==FLIGHT_PENDING);
    assert(fabsf(crossing.position.y-6440)<.01f);
    crossing = (ActorBody){.position={0,6510,0}};
    assert(WorldFlightMove(&crossing,&hull,(Vector3){0,-120,0})==FLIGHT_PENDING);
    assert(fabsf(crossing.position.y-6500)<.01f);
    // Camera clearance must agree with the hull while workers lag, yet
    // unresolved cells below the bound and real edits still occlude it.
    Vector3 eye = {0, 6401.5f, 0};
    assert(!PlayerCameraPositionInsideSolid(eye));
    assert(PlayerCameraPositionInsideSolid((Vector3){0, 5999.5f, 0}));
    assert(WorldActorPoseFromLocal(eye, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideBlock = BLOCK_STONE;
    cubeOverrideEnabled = true;
    assert(PlayerCameraPositionInsideSolid(eye));
    cubeOverrideEnabled = false;
    skyQueries = 0;
    assert(WorldFlightMove(&aerial,&hull,(Vector3){120,-50,0}) == FLIGHT_CLEAR);
    assert(skyQueries > 0 && fabsf(aerial.position.y-6350)<.01f);
    // A known edit in an otherwise unpublished column must still stop the wing.
    assert(WorldActorPoseFromLocal(aerial.position,&pose));
    assert(SurfacePoseDisplace(&pose,24,1.9,.8,&pose));
    assert(SurfaceCellFromPoint(0,pose.position,&cubeOverrideAddress));
    cubeOverrideBlock = BLOCK_BRICK;
    cubeOverrideEnabled = true;
    assert(WorldFlightMove(&aerial,&hull,(Vector3){80,0,0}) == FLIGHT_SOLID);
    cubeOverrideEnabled = false;
    assert(WorldFlightMove(&aerial,&hull,(Vector3){0,-440,0}) == FLIGHT_PENDING);
    assert(fabsf(aerial.position.y-6000)<.01f);
    flightSky = 0;
    flightLayers = (TerrainLayers){0};
    assert(PlayerCameraPositionInsideSolid(eye));
    assert(WorldFlightMove(&aerial,&hull,(Vector3){10,0,0}) == FLIGHT_PENDING);

    cubeTerrainKnown=true;
    cubeGroundRadial=SURFACE_MAX_Y_EXCLUSIVE-1;
    assert(WorldFlightMove(&pilot,&hull,(Vector3){0,-120,0})==FLIGHT_SOLID);
    assert(fabs(pilot.position.y-SURFACE_MAX_Y_EXCLUSIVE)<.01);
    cubeGroundRadial=0;

    pilot=(ActorBody){.position={SURFACE_EQUATOR_BLOCKS*.5f-1,600,13000},
                      .velocity={300,0,0},.yaw=PI*.5f};
    assert(WorldFlightMove(&pilot,&hull,(Vector3){24,0,0})==FLIGHT_CLEAR);
    assert(pilot.position.x<0 && pilot.velocity.x>299);
    pilot=(ActorBody){.position={0,600,SURFACE_POLE_TO_POLE_BLOCKS*.5f-1},
                      .velocity={0,0,300}};
    assert(WorldFlightMove(&pilot,&hull,(Vector3){0,0,24})==FLIGHT_CLEAR);
    assert(fabsf(pilot.yaw)>3.14f && pilot.velocity.z<-299);
    assert(pilot.position.z<SURFACE_POLE_TO_POLE_BLOCKS*.5f-22);
    assert(WorldFlightMove(&pilot,&hull,(Vector3){0,0,-24})==FLIGHT_CLEAR);
    assert(pilot.position.z<SURFACE_POLE_TO_POLE_BLOCKS*.5f-46);
    cubeSurface=false;
}

static void TestShipApproach(void)
{
    cubeSurface = cubeTerrainKnown = true;
    cubeGroundRadial = 10;
    ActorBody pilot = {.position={0,40,0}, .velocity={0,-12,0}, .surfaceRemainder={0,.01f,0}};
    assert(!ShipScanApproach(&pilot).active);
    shipRuntime.driving = true;
    unsigned char original[sizeof(pilot)];
    memcpy(original, &pilot, sizeof(pilot));
    ShipApproach scan = ShipScanApproach(&pilot);
    assert(scan.active && scan.below == FLIGHT_SOLID && scan.path == FLIGHT_SOLID);
    assert(fabsf(scan.clearance - 29.01f) < .005f && !scan.brakeNow);
    assert(scan.descent == 12 && scan.drift == 0 && fabsf(scan.impactSeconds - 2.417f) < .002f);
    assert(memcmp(&pilot, original, sizeof(pilot)) == 0 && !WorldLandedHull());
    // Same 29 m gap, same descent, only the 48 t load needs to brake now.
    pilot.velocity.y = -24;
    assert(!ShipScanApproach(&pilot).brakeNow);
    pilot.velocity.y = 0;
    assert(ShipSetDebugLoadout(&pilot, true));
    pilot.velocity.y = -24;
    assert(ShipScanApproach(&pilot).brakeNow);
    pilot.velocity.y = 0;
    assert(ShipSetDebugLoadout(&pilot, false));
    pilot.velocity.y = -40;
    assert(ShipScanApproach(&pilot).brakeNow);

    // A high wing clips a wall away from the centerline. A down-only ray
    // or a scan along the nose would miss this sideways collision.
    pilot = (ActorBody){.position={0,104,0}, .velocity={30,0,0}};
    SurfacePose pose;
    assert(WorldActorPoseFromLocal(pilot.position, &pose));
    assert(SurfacePoseDisplace(&pose, 16, 1.9, .8, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideBlock = BLOCK_BRICK;
    cubeOverrideEnabled = true;
    scan = ShipScanApproach(&pilot);
    assert(scan.below == FLIGHT_CLEAR && scan.clearance == -1);
    assert(scan.path == FLIGHT_SOLID && scan.impactDistance > 12 && scan.impactDistance < 15);
    assert(scan.brakeNow && scan.drift == 30 && scan.descent == 0);
    pilot.velocity.x = -30;
    scan = ShipScanApproach(&pilot);
    assert(scan.path == FLIGHT_CLEAR && scan.impactSeconds == -1 && !scan.brakeNow);
    cubeOverrideEnabled = false;
    cubeTerrainKnown = false;
    scan = ShipScanApproach(&pilot);
    assert(scan.below == FLIGHT_PENDING && scan.path == FLIGHT_PENDING);
    assert(scan.clearance == -1 && scan.impactDistance == -1 && !scan.brakeNow);
    // Open air confirmed by the column profile remains flyable even before
    // publication, but a known edit under the wing still takes precedence.
    flightSky = 80;
    assert(WorldActorPoseFromLocal(pilot.position, &pose));
    assert(SurfacePoseDisplace(&pose, 0, 1.9, -10.5, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideEnabled = true;
    scan = ShipScanApproach(&pilot);
    assert(scan.below == FLIGHT_SOLID && fabsf(scan.clearance - 10) < .005f);
    cubeOverrideEnabled = false;
    scan = ShipScanApproach(&pilot);
    assert(scan.below == FLIGHT_PENDING && scan.clearance == -1);
    flightSky = 0;

    cubeTerrainKnown = true;
    pilot = (ActorBody){.position={0,11.8f,0}, .velocity={1,0,0}};
    assert(ShipScanApproach(&pilot).landing == SHIP_LANDING_SLOW_DOWN);
    pilot.velocity.x = 0;
    scan = ShipScanApproach(&pilot);
    assert(scan.landing == SHIP_LANDING_READY && scan.pathRange == 0 && !WorldLandedHull());
    // A single floating block below the ship gives a real range but leaves
    // the landing gear unsupported. Removing it must update the next scan.
    pilot.position.y = 25.8f;
    assert(WorldActorPoseFromLocal(pilot.position, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideAddress.radial = 24;
    cubeOverrideEnabled = true;
    scan = ShipScanApproach(&pilot);
    assert(fabsf(scan.clearance - .8f) < .005f && scan.landing == SHIP_LANDING_BLOCKED);
    cubeOverrideEnabled = false;
    scan = ShipScanApproach(&pilot);
    assert(fabsf(scan.clearance - 14.8f) < .005f && scan.landing == SHIP_LANDING_OUT_OF_RANGE);
    assert(!WorldLandedHull());
    shipRuntime.driving = cubeSurface = false;
}

static void TestPhysicalLanding(void)
{
    cubeSurface=cubeTerrainKnown=true;
    cubeGroundRadial=10;
    const ActorCollider hull={.radius=2.2f,.height=1.8f};
    const ActorCollider person={.radius=.28f,.height=1.75f};
    for (int zone=0; zone<3; ++zone) {
        ActorBody ship={.position={zone==2 ? SURFACE_EQUATOR_BLOCKS*.5f-1:-446850.46875f,
                                    11.8f, zone==0 ? 243288.859375f : 0},
                        .yaw=zone==1 ? .76f : 0, .surfaceRemainder={.008f,0,-.002f}};
        ActorBody walker={0};
        LandedHull landing;
        assert(!WorldFindTouchdown(&ship,&hull,&person,.4f,&landing,&walker));
        assert(WorldFindTouchdown(&ship,&hull,&person,1,&landing,&walker));
        assert(walker.onGround && !walker.floating && fabs(walker.position.y-11)<.01);
        assert(fabs(SurfacePoseAltitude(&landing.feet)-11)<.01);
        assert(!WorldLandedHull());
        WorldInstallLandedHull(&landing);
        assert(WorldFlightClearance(&walker,&person)==FLIGHT_CLEAR);
        Vector3 offset;
        assert(WorldHullInView(WorldLandedHull(),walker.position,&offset));
        assert(Vector3Length(offset)>3 && Vector3Length(offset)<4.45f);
        if (zone==2) assert(walker.position.x<0);
        SurfacePose eye;
        assert(WorldActorPoseFromLocal(Vector3Add(walker.position,(Vector3){0,1.55f,0}),&eye));
        SurfaceVector aim=SurfaceVectorSubtract(landing.feet.position,eye.position);
        double distance;
        assert(WorldHullRay(eye.position,aim,6,&distance) && distance>.5 && distance<2);
        assert(!WorldHullRay(eye.position,aim,.4,&distance));
        assert(WorldFlightMove(&walker,&person,offset)==FLIGHT_SOLID);
        assert(WorldFlightClearance(&walker,&person)==FLIGHT_CLEAR);
        ActorBody restored;
        assert(WorldHullToActor(WorldLandedHull(),&restored));
        assert(fabs((double)restored.position.x+restored.surfaceRemainder.x-
                    ship.position.x-ship.surfaceRemainder.x)<1e-5);
        assert(fabs(restored.yaw-ship.yaw)<1e-5);
        WorldInstallLandedHull(NULL);
        assert(WorldFlightClearance(&restored,&hull)==FLIGHT_CLEAR);
    }
    ActorBody ship={.position={0,11.8f,0}}, walker={.position={42,42,42}};
    LandedHull landing;
    cubeTerrainKnown=false;
    assert(!WorldFindTouchdown(&ship,&hull,&person,1,&landing,&walker));
    cubeTerrainKnown=true;
    cubeGroundRadial=0;
    SurfacePose foot;
    assert(WorldActorPoseFromLocal((Vector3){0,10.5f,0},&foot));
    assert(SurfaceCellFromPoint(0,foot.position,&cubeOverrideAddress));
    cubeOverrideEnabled=true;
    cubeOverrideBlock=BLOCK_STONE;
    assert(!WorldFindTouchdown(&ship,&hull,&person,1,&landing,&walker));
    assert(walker.position.x==42 && !WorldLandedHull());
    cubeOverrideEnabled=false;
    cubeSurface=false;
}

static void TestAssistedLandingSurvey(void)
{
    shipRuntime.driving = cubeSurface = cubeTerrainKnown = true;
    cubeGroundRadial = 10;
    ActorBody pilot = {.position={0,40,0}};
    ShipApproach scan = ShipScanApproach(&pilot);
    assert(scan.pad == FLIGHT_PAD_READY && scan.landing == SHIP_LANDING_OUT_OF_RANGE);
    assert(!WorldLandedHull() && pilot.position.y == 40);
    // A hole at the centre misses all four feet. The pilot could dock
    // manually, but assistance requires continuous support under the hull.
    SurfacePose pose;
    assert(WorldActorPoseFromLocal(pilot.position, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideAddress.radial = 10;
    cubeOverrideEnabled = true;
    cubeOverrideBlock = BLOCK_AIR;
    pilot.position.y = 11.6f;
    scan = ShipScanApproach(&pilot);
    assert(scan.landing == SHIP_LANDING_READY && scan.pad == FLIGHT_PAD_BLOCKED);
    // No single neighbouring known cell may hide an unpublished floor tile.
    cubeOverrideMissing = true;
    scan = ShipScanApproach(&pilot);
    assert(scan.pad != FLIGHT_PAD_READY && scan.below != FLIGHT_CLEAR);
    cubeOverrideMissing = false;
    cubeOverrideBlock = BLOCK_LEAVES;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_BLOCKED);
    // A wet passenger exit outside the hull must fail even if the hull is dry.
    cubeOverrideEnabled = false;
    LandedHull parked;
    ActorBody passenger;
    assert(ShipCheckLanding(&pilot, &parked, &passenger) == SHIP_LANDING_READY);
    SurfacePose exit;
    assert(WorldActorPoseFromLocal(passenger.position, &exit));
    assert(SurfaceCellFromPoint(0, exit.position, &cubeOverrideAddress));
    cubeOverrideAddress.radial = 11;
    cubeOverrideEnabled = true;
    cubeOverrideBlock = BLOCK_AIR;
    cubeOverrideWater = 1;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_WET);
    cubeOverrideWater = 0;
    pilot.position.y = 40;
    assert(SurfacePoseDisplace(&pose, 1.9, 1.9, -15, &pose));
    assert(SurfaceCellFromPoint(0, pose.position, &cubeOverrideAddress));
    cubeOverrideAddress.radial = 11;
    cubeOverrideBlock = BLOCK_WATER;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_WET);
    cubeOverrideAddress.radial = 25;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_WET);
    cubeOverrideBlock = BLOCK_LAVA;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_WET);
    cubeOverrideBlock = BLOCK_STONE;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_BLOCKED);
    cubeOverrideEnabled = cubeTerrainKnown = false;
    scan = ShipScanApproach(&pilot);
    assert(scan.below == FLIGHT_PENDING && scan.pad != FLIGHT_PAD_READY);
    cubeTerrainKnown = true;
    pilot.position.x = SURFACE_EQUATOR_BLOCKS * .5f - 1;
    assert(ShipScanApproach(&pilot).pad == FLIGHT_PAD_READY);
    shipRuntime.driving = cubeSurface = false;
}

static void TestCameraCubePointUsesPhysicalCell(void)
{
    cubeSurface = true;
    cubeTerrainKnown = true;
    cubeGroundRadial = 40;
    cubePointQueries = 0;

    assert(PlayerCameraPositionInsideSolid((Vector3){ 0.5f, 40.5f, 0.5f }));
    assert(!PlayerCameraPositionInsideSolid((Vector3){ 0.5f, 41.5f, 0.5f }));
    assert(cubePointQueries >= 2u);

    /* The pole is a topology seam: the point query must canonicalize through
     * the physical cube cell instead of relying on the legacy map grid. */
    float poleZ = (float)SURFACE_POLE_TO_POLE_BLOCKS * 0.5f - 0.25f;
    assert(PlayerCameraPositionInsideSolid(
        (Vector3){ 0.5f, 40.5f, poleZ }));
    assert(cubePointQueries >= 3u);
    cubeSurface = false;
}

int main(void)
{
    ResetCollisionWorld();
    TestRightVectorMatchesCameraFrame();
    partialSolidHeight = 0.25f;
    assert(PlayerOverlapsWorld((Vector3){ 0.5f, 1.1f, 0.5f }));
    assert(!PlayerOverlapsWorld((Vector3){ 0.5f, 1.26f, 0.5f }));
    assert(PlayerCameraPositionInsideSolid((Vector3){ 0.5f, 1.1f, 0.5f }));
    assert(!PlayerCameraPositionInsideSolid((Vector3){ 0.5f, 1.5f, 0.5f }));
    Player partial = { .position = { 0.5f, 2.0f, 0.5f }, .floating = false };
    MovePlayer(&partial, (Vector3){ 0.0f, -2.0f, 0.0f });
    assert(partial.position.y >= 1.25f && partial.position.y < 1.26f);
    partialSolidHeight = 0.0f;
    TestHighSpeedHorizontalMovementStopsAtWall();
    TestHighSpeedVerticalMovementStopsAtCeiling();
    TestSurfaceStreamingFrontierBlocksWalkingPlayer();
    TestShipMayCrossSurfaceStreamingFrontier();
    TestHugeMovementIsBounded();
    TestSubstepsPreserveStepUp();
    TestNonFiniteMovementIsIgnored();
    TestEcologyPlantsDoNotBlockMovement();
    TestInvalidCollisionPositionsAreBlocked();
    TestCameraIsPushedOutOfSolidBlocks();
    TestNeutralActorMotionSolver();
    TestRuntimeStateIsPerPlayer();
    TestRuntimeStateReset();
    TestWaterStateUsesActualColumnSurface();
    TestPartialColumnAndCurrent();
    TestEnvironmentQueryMatchesPlayerAdapters();
    TestPlayerWorldOpsConsumeRuntimeRules();
    TestWorldFrameSurfaceRoundTrip();
    InstallPlayerCubeContract();
    TestCubeOverlapBranch();
    TestCubeDecorationBlocksArePassable();
    TestCubeReadinessUsesPhysicalBodyCells();
    TestCubeGroundedPlayerWalks();
    TestCubeClimbWall();
    TestCubeSteps();
    TestCubeWalkingDistance();
    TestWalkingOnMonument();
    TestCubeHeightSurvivesMovement();
    TestCubeMoveIsPhysical();
    TestSubpixelMotionAtMapSeam();
    TestEditableCeilingIsOpenSky();
    TestPlanetaryFlight();
    TestShipApproach();
    TestAssistedLandingSurvey();
    TestPhysicalLanding();
    TestCameraCubePointUsesPhysicalCell();
    assert(WorldInstallSurfaceSnapshot(NULL));
    WorldResetTopologyPolicy();
    TestClimbWall();
    TestGroundLocomotionProfileIntegration();
    TestLandingFeedback();
    TestSwimmingSpeedAndAscent();
    TestSwimmingSurfaceAndBank();
    puts("player collision tests passed");
    return 0;
}
