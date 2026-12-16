#include "app/game_world_transition.h"
#include "app/game_internal.h"

#include "core/config.h"
#include "core/game_notice.h"
#include "space/space_chunks.h"
#include "space/space_state.h"
#include "space/space_world_transition.h"
#include "world/chunks.h"
#include "world/cube_switch.h"
#include "world/fluid.h"
#include "world/radiation_runtime.h"
#include "world/hydrology_runtime.h"
#include "world/monument.h"
#include "world/terrain.h"
#include "world/surface_cube_contract.h"
#include "world/terrain_cube_flora.h"
#include "world/world_environment.h"
#include "world/world_state.h"
#include "world/block_lighting.h"
#include "world/block_edits.h"
#include "world/world_surface_snapshot.h"
#include "gameplay/player_state.h"

#include "raymath.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static bool NewWorldSpawnCandidate(int x, int z, Vector3 *outPosition)
{
    // Sample at the same point as PlayerPlaceAt, then inspect the actual
    // adjacent columns. A map step can skip or revisit a cube cell.
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    const TerrainCubeContext *terrain = SurfaceCubeContractTerrain(contract);
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    SurfaceAddress a = SurfaceAddressFromMapCoordinates(world.bodyId,
        world.originX + x + .5f, world.originZ + z + .5f, 0);
    int u = a.u % CHUNK_SIZE, v = a.v % CHUNK_SIZE;
    if (terrain && WorldTerrainMode() != TERRAIN_FLAT &&
        (u < 2 || u >= CHUNK_SIZE-2 || v < 2 || v >= CHUNK_SIZE-2)) return false;
    SurfaceContractSample sample;
    if (!SurfaceContractSampleAt(contract, a, &sample) || sample.waterDepth > 0)
        return false;
    int height = (int)lroundf(sample.elevation);
    if (height < SURFACE_MIN_Y || height + 3 >= SURFACE_MAX_Y_EXCLUSIVE)
        return false;
    for (int du = -1; du <= 1; ++du) for (int dv = -1; dv <= 1; ++dv) {
        SurfaceAddress b = SurfaceAddressOffset(a, du, dv, 0);
        SurfaceContractSample next;
        if (!SurfaceContractSampleAt(contract, b, &next) || next.waterDepth > 0 ||
            next.waterSurface > next.elevation || lroundf(next.elevation) != height) return false;
        TerrainCubeHomeTree tree;
        if (terrain && TerrainCubeHomeTreeAt(terrain, b, &tree)) return false;
    }
    a.radial = height;
    if (terrain && WorldTerrainMode() != TERRAIN_FLAT &&
        !TerrainCubeSpawnClear(terrain, a)) return false;
    if (outPosition) {
        *outPosition = (Vector3){ (float)x + 0.5f, (float)height + 1.01f,
                                  (float)z + 0.5f };
    }
    return true;
}

// Test the way out of the clearing in metres in the player's tangent frame.
// A wooded biome can be bare rock. Require real trees beside the path.
static bool WoodedTrail(const TerrainCubeContext *terrain, const SurfaceBasis *basis,
                        float yaw, float ground)
{
    bool hasTrees = false;
    int floorY = (int)lroundf(ground);
    float dx = sinf(yaw), dz = cosf(yaw);
    // The sagitta of the 10 m trail is under 1 mm. Convert its footprint
    // directly through the tangent basis, including at high latitudes.
    for (int d = 0; d <= 10; ++d) {
        for (int k = 0; k <= 16; ++k) {
            int side = (k & 1) ? (k + 1)/2 : -k/2;
            SurfaceVector point = SurfacePointFromLocal(basis,
                (Vector3){ d*dx + side*dz, 0, d*dz - side*dx });
            SurfaceAddress root;
            if (!SurfaceCellFromPoint(0, point, &root)) return false;
            // The player can touch either raised neighbour on a diagonal.
            if (abs(side) <= 1) {
                TerrainCubeColumn col;
                if (!TerrainCubeSampleColumn(terrain, root, &col)) return false;
                int h = (int)lroundf(col.terrain.elevation);
                if (col.terrain.landform.hasWater || h > floorY || (!side && h != floorY))
                    return false;
            }
            // Only filter trunks here. The final check sees real branches.
            TerrainCubeHomeTree tree;
            if (TerrainCubeHomeTreeAt(terrain, root, &tree)) {
                if (abs(side) <= 1) return false;
                hasTrees = true;
            }
        }
    }
    return hasTrees;
}

// Favour an actual valley seen during the survey. Resolve the local
// clearing with the same safety checks as the general spawn search.
static bool FindRingApproach(Vector3 *spawn, float *yaw, float *pitch)
{
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    const MonumentAtlas *atlas = SurfaceContractMonuments(contract);
    const TerrainCubeContext *terrain = SurfaceCubeContractTerrain(contract);
    if (!atlas || !terrain) return false;
    WorldSurfaceContext ctx = WorldCurrentSurfaceContext();
    for (int i = 0; i < atlas->count; ++i) {
        const MonumentSite *site = &atlas->sites[i];
        if (site->kind != MONUMENT_RING || site->approachDistance <= 0) continue;
        SurfaceVector centre;
        SurfaceMapPoint map;
        if (!SurfaceCellCenter(site->approach, &centre) ||
            !SurfaceMapPointFromVector(centre, &map)) continue;
        int cx = (int)floor(map.x) - ctx.originX, cz = (int)floor(map.z) - ctx.originZ;
        SurfaceVector focus = SurfacePointFromLocal(&site->frame,
            (Vector3){0, site->span*.5f, 0});
        for (int j = 0; j < 1024; ++j) {
            double a = j*2.399963229728653;
            int x = cx + (int)round(j*1.3*cos(a)), z = cz + (int)round(j*1.3*sin(a));
            SurfaceContractSample ground;
            if (!WorldSurfaceSampleAt(x, z, &ground) || !ground.woodedStand ||
                ground.riverCorridor || ground.waterDepth > 0) continue;
            SurfaceMapProjection projection = SurfaceProjectMapCoordinates(
                ctx.originX + x + .5, ctx.originZ + z + .5);
            SurfacePose pose;
            SurfaceBasis basis;
            if (!SurfacePoseFromGeographic(ctx.bodyId, projection.longitude, projection.latitude,
                    ground.elevation + 1 + EYE_HEIGHT, 0, 0, &pose) ||
                !SurfacePoseBasis(&pose, &basis)) continue;
            Vector3 local = SurfacePointToLocal(&basis, focus);
            float direction = atan2f(local.x, local.z);
            if (!WoodedTrail(terrain, &basis, direction, ground.elevation) ||
                !NewWorldSpawnCandidate(x, z, spawn) ||
                !TerrainCubeTrailClear(terrain, &basis, direction, (int)spawn->y-1)) continue;
            *yaw = direction;
            *pitch = Clamp(atan2f(local.y, hypotf(local.x, local.z))*.55f, 0, .19f);
            return true;
        }
    }
    return false;
}

Vector3 GameFindNewWorldSpawn(float *yaw, float *pitch)
{
    Vector3 candidate = {0};
    *yaw = PI;
    *pitch = -.25f;
    if (FindRingApproach(&candidate, yaw, pitch)) return candidate;
    bool found = NewWorldSpawnCandidate(0, 0, &candidate);
    if (found && WorldTerrainMode() == TERRAIN_FLAT) return candidate;
    Vector3 best = candidate;
    float bestScore = -1;
    // A new world can open in the middle of an ocean. Search successively
    // wider rings, then resolve a clear patch locally at block spacing.
    for (int r = 8; r <= SURFACE_FACE_BLOCKS/2; r *= 2) {
        int step = r/8;
        for (int side = 0; side < 4; ++side) for (int t = -r; t < r; t += step) {
            int x = side == 0 ? t : side == 1 ? r : side == 2 ? -t : -r;
            int z = side == 0 ? -r : side == 1 ? t : side == 2 ? r : -t;
            SurfaceContractSample surface;
            if (!WorldSurfaceSampleAt(x, z, &surface) || surface.waterDepth > 0 ||
                surface.elevation < surface.seaLevel+2 || surface.elevation > 1700) continue;
            // Prefer a wooded approach to a high divide. Score the skyline
            // along the starting bearing, accounting for planetary curvature.
            if (found && (!surface.woodedStand || surface.riverCorridor)) continue;
            float score = surface.woodedStand ? 1 : 0;
            float horizon = 0;
            for (int d = 64; d <= 16384; d *= 2) {
                SurfaceContractSample ahead;
                if (!WorldSurfaceSampleAt(x, z-d, &ahead)) continue;
                float rise = ahead.elevation - surface.elevation - .5f*d*d/SURFACE_RADIUS_BLOCKS;
                float angle = rise/d;
                if (d >= 2048 && angle > horizon)
                    score += fminf(1, rise/2500) * (angle - horizon);
                horizon = fmaxf(horizon, angle);
            }
            if (score <= bestScore) continue;
            bool clear = false;
            for (int dz = -3; dz <= 3 && !clear; ++dz)
                for (int dx = -3; dx <= 3 && !clear; ++dx)
                    clear = NewWorldSpawnCandidate(x+dx, z+dz, &candidate);
            if (clear) {
                found = true;
                bestScore = score;
                best = candidate;
            }
        }
    }

    if (found) return best;
    SurfaceContractSample sample;
    int seaLevel = WorldSurfaceSampleAt(0, 0, &sample)
        ? (int)lroundf(sample.seaLevel) : -1;
    int platformY = seaLevel >= 0 ? seaLevel + 1
                                 : WorldSurfaceHeightAt(0, 0) + 1;
    for (int z = -1; z <= 1; z++) {
        for (int x = -1; x <= 1; x++) {
            SetBlockNoUndo(x, platformY, z, BLOCK_PLANK);
            SetBlockNoUndo(x, platformY + 1, z, BLOCK_AIR);
            SetBlockNoUndo(x, platformY + 2, z, BLOCK_AIR);
        }
    }
    return (Vector3){ 0.5f, (float)platformY + 1.01f, 0.5f };
}

static void GameWorldTransitionUnloadSurfaceData(void)
{
    DrainChunkGen();
    UnloadAllChunks();
    UnloadAllSpaceChunks();
}

static void GameWorldTransitionFinishSurfaceActivation(void)
{
    /* Fluid edit buckets carry topology-specific chunk handles. Surface
     * transitions drop the old runtime before any new contract can consume it. */
    FluidReset();
    GameSyncWorldSurfaceSnapshot(WorldGetSeed());
    WorldSetNetherActive(false);
    WorldResetSurfaceRebaseEvent();
    RebuildTorchList();
    ClearUndoHistory();
    RadiationRuntimeGlobalReset(NULL);
    HydrologyRuntimeGlobalReset(NULL);
}

static Vector3 GameWorldTransitionHomeLandingPosition(void)
{
    Vector3 returnPosition = HomeWorldSurfaceReturnPosition();
    int landingX = (int)floorf(returnPosition.x);
    int landingZ = (int)floorf(returnPosition.z);
    int groundY = 0;
    if (!FindSafeSurfaceLanding(landingX, landingZ, 128, 2,
                                &landingX, &landingZ, &groundY)) {
        groundY = WorldSurfaceHeightAt(landingX, landingZ);
    }
    return (Vector3){
        (float)landingX + 0.5f,
        (float)groundY + 3.0f,
        (float)landingZ + 0.5f
    };
}

static Vector3 GameWorldTransitionPlanetLandingPosition(void)
{
    int shipX = PlanetWorldOriginX();
    int shipZ = PlanetWorldOriginZ();
    if (!FindSafeSurfaceLanding(shipX, shipZ, 128, 3,
                                &shipX, &shipZ, NULL)) {
        shipX = PlanetWorldOriginX();
        shipZ = PlanetWorldOriginZ();
    }

    int playerX = shipX + 3;
    int playerZ = shipZ;
    int playerGround = 0;
    if (!FindSafeSurfaceLanding(playerX, playerZ, 16, 0,
                                &playerX, &playerZ, &playerGround)) {
        playerGround = WorldSurfaceHeightAt(playerX, playerZ);
    }
    return (Vector3){
        (float)playerX + 0.5f,
        (float)playerGround + 2.0f,
        (float)playerZ + 0.5f
    };
}

bool GameWorldTransitionBeginDescent(Player *player, bool homeWorldTarget,
                                     Vector3 *outLandingPosition)
{
    if (outLandingPosition) *outLandingPosition = Vector3Zero();
    if (!player) return false;

    Vector3 landing = Vector3Zero();
    if (homeWorldTarget) {
        if (!HomeWorldCanEnter(player->position)) return false;
        GameWorldTransitionUnloadSurfaceData();
        if (!HomeWorldEnterSurface()) return false;
        GameWorldTransitionFinishSurfaceActivation();
        landing = GameWorldTransitionHomeLandingPosition();

        Vector3 entryPosition = (Vector3){
            landing.x, SPACE_ENTER_Y - 2.0f, landing.z - 96.0f
        };
        PlayerPlaceAt(player, entryPosition, Vector3Zero(), 0.0f, -0.62f,
                      false, true);
        GameNoticePost("Crossing Homeworld upper atmosphere.");
    } else {
        if (PlanetWorldIsActive() || HomeWorldSurfaceIsActive()) return false;
        SpaceBodyInfo body;
        if (!PlanetWorldLandingTarget(player->position, &body)) return false;
        Vector3 approachPosition = player->position;

        GameWorldTransitionUnloadSurfaceData();
        if (!PlanetWorldEnterSurface(&body, approachPosition)) return false;
        GameWorldTransitionFinishSurfaceActivation();
        landing = GameWorldTransitionPlanetLandingPosition();

        float entryAngle = (float)(PlanetWorldSeed() % 6283u) * 0.001f;
        Vector3 forward = { sinf(entryAngle), 0.0f, cosf(entryAngle) };
        Vector3 entryPosition = Vector3Subtract(
            landing, Vector3Scale(forward, 96.0f));
        entryPosition.y = PlanetWorldAtmosphereEntryHeight();
        PlayerPlaceAt(player, entryPosition, Vector3Zero(),
                      atan2f(forward.x, forward.z), -0.62f, false, true);
        GameNoticePost(TextFormat("Crossing %s upper atmosphere.",
                                    PlanetWorldName()));
    }
    if (outLandingPosition) *outLandingPosition = landing;

    GameRequestWorldStreaming(player->position, player->velocity,
                              MIN_RENDER_DISTANCE_CHUNKS, 8u);
    DrainChunkGen();
    return true;
}

bool GameWorldTransitionTryLaunch(Player *player)
{
    if (!player) return false;
    SpaceTravelPose surfacePose = {
        .position = player->position,
        .velocity = player->velocity,
        .yaw = player->yaw,
        .pitch = player->pitch
    };
    SpaceTravelPose spacePose = { 0 };
    bool fromPlanet = PlanetWorldIsActive();
    char planetName[32] = { 0 };
    bool canLaunch = false;
    if (fromPlanet) {
        snprintf(planetName, sizeof(planetName), "%s", PlanetWorldName());
        canLaunch = PlanetWorldLaunchTarget(&surfacePose, &spacePose);
    } else {
        canLaunch = HomeWorldLaunchTarget(&surfacePose, &spacePose);
    }
    if (!canLaunch) return false;

    DrainChunkGen();
    UnloadAllChunks();
    if (fromPlanet) PlanetWorldLeaveSurface();
    else HomeWorldLeaveSurface(surfacePose.position);
    GameSyncWorldSurfaceSnapshot(WorldGetSeed());
    WorldResetSurfaceRebaseEvent();
    RebuildTorchList();
    ClearUndoHistory();
    RadiationRuntimeGlobalReset(NULL);
    HydrologyRuntimeGlobalReset(NULL);

    PlayerPlaceAt(player, spacePose.position, spacePose.velocity, spacePose.yaw,
                  spacePose.pitch, false, false);
    if (fromPlanet) {
        GameNoticePost(TextFormat("Left %s atmosphere.", planetName));
    } else {
        GameNoticePost(
            "Left Homeworld atmosphere. Spaceflight is now three-dimensional.");
    }
    return true;
}

bool GameWorldTransitionDebugSurface(Player *player, bool homeWorld,
                                     SolarBodyStyle style, uint32_t seed)
{
    if (!player || (!homeWorld &&
        (style == SOLAR_STYLE_SUN || style == SOLAR_STYLE_GAS))) {
        return false;
    }

    CubeSwitchProgress cubeSwitch;
    if (!CubeSwitchBegin(&cubeSwitch)) return false;

    GameWorldTransitionUnloadSurfaceData();
    CubeSwitchAdvance(&cubeSwitch); /* DRAINED */
    if (PlanetWorldIsActive()) PlanetWorldLeaveSurface();
    if (HomeWorldSurfaceIsActive()) HomeWorldLeaveSurface(player->position);
    GameSyncWorldSurfaceSnapshot(WorldGetSeed());

    if (homeWorld) {
        if (!HomeWorldEnterSurface()) return false;
    } else {
        PlanetProfile profile = PlanetProfileGenerateLegacy(seed, style,
                                                             600.0f);
        SpaceBodyInfo body = {
            .center = Vector3Zero(),
            .spaceProxyRadius = profile.spaceProxyRadius,
            .worldSeed = seed,
            .index = 0,
            .style = style,
            .profile = profile
        };
        snprintf(body.name, sizeof(body.name), "Debug %s",
                 style == SOLAR_STYLE_TEMPERATE ? "Temperate" :
                 style == SOLAR_STYLE_DESERT ? "Desert" :
                 style == SOLAR_STYLE_ICE ? "Ice" :
                 style == SOLAR_STYLE_LAVA ? "Lava" : "Crater");
        Vector3 approach = { profile.spaceProxyRadius, 0.0f, 0.0f };
        if (!PlanetWorldEnterSurface(&body, approach)) return false;
    }

    GameWorldTransitionFinishSurfaceActivation();
    CubeSwitchAdvance(&cubeSwitch); /* CONTEXT_READY */
    int landingX = 0;
    int landingZ = 0;
    int groundY = 0;
    /* A cube world's origin can sit in deep ocean, so the search must reach
     * far enough to find a coast. */
    bool cubeWorld = SurfaceContractSupportsPhysicalPose(
        WorldCurrentSurfaceContract());
    int searchRadius = cubeWorld ? 512 : 128;
    if (!FindSafeSurfaceLanding(landingX, landingZ, searchRadius, 2,
                                &landingX, &landingZ, &groundY)) {
        groundY = WorldSurfaceHeightAt(landingX, landingZ);
    }
    CubeSwitchAdvance(&cubeSwitch); /* RESET */
    /* Spawn just above the sampled ground. A large drop wastes the settle time
     * and, on a cube surface, leaves the player falling while coverage fills. */
    Vector3 landingPosition = (Vector3){
        (float)landingX + 0.5f,
        (float)groundY + (cubeWorld ? 1.0f : 3.0f),
        (float)landingZ + 0.5f
    };
    PlayerPlaceAt(player, landingPosition, Vector3Zero(), 0.0f, -0.25f,
                  false, false);
    CubeSwitchAdvance(&cubeSwitch); /* LANDED */
    GameRequestWorldStreaming(player->position, player->velocity,
                              MIN_RENDER_DISTANCE_CHUNKS, 8u);
    DrainChunkGen();
    CubeSwitchAdvance(&cubeSwitch); /* READY */
    while (!CubeSwitchIsTerminal(&cubeSwitch)) {
        bool settled = PlayerMissingSurfaceChunkCount(player->position) == 0 &&
                       WorldIsSurfaceActive();
        if (!CubeSwitchReportCoverage(&cubeSwitch, settled)) return false;
        if (!settled) {
            GameRequestWorldStreaming(player->position, player->velocity,
                                      MIN_RENDER_DISTANCE_CHUNKS, 8u);
            DrainChunkGen();
        }
    }
    return true;
}
