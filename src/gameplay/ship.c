#include "gameplay/ship.h"
#include "gameplay/ship_docking.h"

#include "core/game_notice.h"
#include "gameplay/ship_ground_effects.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/ship_internal.h"
#include "gameplay/ship_navigation.h"
#include "gameplay/ship_visual_internal.h"

#include "raymath.h"
#include "world/block_edits.h"
#include "gameplay/player_motion.h"
#include "gameplay/player_actor.h"
#include "space/space_chunks.h"
#include "space/space_query.h"
#include "space/space_state.h"
#include "space/space_units.h"
#include "space/space_physics.h"
#include "space/planet_atmosphere.h"
#include "world/world_environment.h"
#include "world/flight_motion.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define SHIP_SURFACE_THRUST 30.0f
#define SHIP_SPACE_MANEUVER_THRUST 3.0f
#define SHIP_SPACE_MANEUVER_MAX_SPEED 8.0f
#define SHIP_MANUAL_CRUISE_INITIAL_SPEED 12.0f
#define SHIP_MANUAL_CRUISE_REVERSE_SPEED 10.0f
#define SHIP_CRUISE_MAX_SPEED 40.0f
#define SHIP_CRUISE_SPEED_CHANGE 12.0f
#define SHIP_CRUISE_ACCEL 6.0f
#define SHIP_CRUISE_DECEL 10.0f
#define SHIP_SUPERCRUISE_MAX_SPEED 1200.0f
#define SHIP_SUPERCRUISE_ACCEL 180.0f
#define SHIP_SUPERCRUISE_DECEL 360.0f
#define SHIP_ATMOSPHERE_DRAG 0.65f
#define SHIP_SURFACE_ASSIST_DECEL 18.0f
#define SHIP_SPACE_ASSIST_DECEL 5.0f
#define SHIP_INTERSTELLAR_MAX_SPEED 6000.0f
#define SHIP_INTERSTELLAR_ACCEL 900.0f
#define SHIP_INTERSTELLAR_DECEL 1800.0f
#define SHIP_PLANET_CRUISE_MIN_TOLERANCE 0.05f
#define SHIP_SPACE_COLLISION_CLEARANCE 0.00025f
#define SHIP_THRUST_FUEL_RATE 0.08f
#define SHIP_CRUISE_FUEL_RATE 0.16f
#define SHIP_SUPERCRUISE_FUEL_RATE 0.24f
#define SHIP_INTERSTELLAR_FUEL_RATE 0.45f

static float NavigationArrivalTolerance(float safeDistance)
{
    if (shipRuntime.navigationTarget.type == NAVIGATION_TARGET_SYSTEM) return 1.0f;
    return fmaxf(safeDistance * 0.05f,
                 SHIP_PLANET_CRUISE_MIN_TOLERANCE);
}

static bool ShipDriveIsGuided(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_APPROACH ||
           shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE ||
           shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP;
}

static bool ShipDriveIsWarpTransit(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE ||
           shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP;
}

static void ClearOrbitState(void)
{
    shipRuntime.orbitState = (ShipOrbitState){ 0 };
}

static bool ResolveNavigationTarget(ShipDriveMode mode, Vector3 *center,
                                    Vector3 *velocity, float *safeDistance);

static bool ShipDirectionForCoreBlock(BlockType type, ShipDirection *out)
{
    if (type < BLOCK_SPACESHIP_CORE_NORTH ||
        type > BLOCK_SPACESHIP_CORE_WEST) return false;
    if (out) {
        *out = (ShipDirection)((int)type - (int)BLOCK_SPACESHIP_CORE_NORTH);
    }
    return true;
}

ShipDirection ShipDirectionFromYaw(float yaw)
{
    if (!isfinite(yaw)) return SHIP_DIRECTION_NORTH;
    yaw = fmodf(yaw, 2.0f * PI);
    int quarterTurns = (int)lroundf(yaw / (PI * 0.5f));
    quarterTurns %= 4;
    if (quarterTurns < 0) quarterTurns += 4;
    return (ShipDirection)quarterTurns;
}

BlockType ShipCoreBlockForDirection(ShipDirection direction)
{
    int value = (int)direction;
    if (value < (int)SHIP_DIRECTION_NORTH ||
        value > (int)SHIP_DIRECTION_WEST) value = (int)SHIP_DIRECTION_NORTH;
    return (BlockType)((int)BLOCK_SPACESHIP_CORE_NORTH + value);
}

bool ShipBlockIsParkedCore(BlockType type)
{
    return ShipDirectionForCoreBlock(type, NULL);
}

bool ShipBlockIsOccupied(BlockType type)
{
    return type == BLOCK_SPACESHIP_OCCUPIED;
}

static bool ShipFootprintContains(const ParkedShip *ship, int x, int y, int z)
{
    return ship && x >= ship->coreX - 1 && x <= ship->coreX + 2 &&
           y >= ship->coreY && y < ship->coreY + SHIP_FOOTPRINT_HEIGHT &&
           z >= ship->coreZ - 1 && z <= ship->coreZ + 2;
}

static bool ShipCoreCoordinatesValid(int x, int y, int z)
{
    return x > INT_MIN && x <= INT_MAX - 2 &&
           y <= INT_MAX - SHIP_FOOTPRINT_HEIGHT &&
           z > INT_MIN && z <= INT_MAX - 2;
}

bool ShipResolveParkedAt(int x, int y, int z, ParkedShip *out)
{
    if (out) *out = (ParkedShip){ 0 };
    BlockType hit = GetBlockAt(x, y, z);
    if (hit == BLOCK_SPACESHIP) {
        if (out) {
            *out = (ParkedShip){
                .coreX = x, .coreY = y, .coreZ = z,
                .direction = SHIP_DIRECTION_NORTH, .legacy = true
            };
        }
        return true;
    }

    ShipDirection direction;
    if (ShipDirectionForCoreBlock(hit, &direction)) {
        if (out) {
            *out = (ParkedShip){
                .coreX = x, .coreY = y, .coreZ = z,
                .direction = direction, .legacy = false
            };
        }
        return true;
    }
    if (hit != BLOCK_SPACESHIP_OCCUPIED) return false;

    if (x <= INT_MIN + 2 || x >= INT_MAX - 1 ||
        y <= INT_MIN + SHIP_FOOTPRINT_HEIGHT ||
        z <= INT_MIN + 2 || z >= INT_MAX - 1) return false;
    for (int coreY = y - (SHIP_FOOTPRINT_HEIGHT - 1); coreY <= y; coreY++) {
        for (int coreX = x - 2; coreX <= x + 1; coreX++) {
            for (int coreZ = z - 2; coreZ <= z + 1; coreZ++) {
                BlockType core = GetBlockAt(coreX, coreY, coreZ);
                if (!ShipDirectionForCoreBlock(core, &direction)) continue;
                ParkedShip candidate = {
                    .coreX = coreX, .coreY = coreY, .coreZ = coreZ,
                    .direction = direction, .legacy = false
                };
                if (!ShipFootprintContains(&candidate, x, y, z)) continue;
                if (out) *out = candidate;
                return true;
            }
        }
    }
    return false;
}

static bool ShipCellOverlapsPlayer(int x, int y, int z, const ActorBody *player)
{
    if (!player) return false;
    float playerMinX = player->position.x - PLAYER_RADIUS;
    float playerMaxX = player->position.x + PLAYER_RADIUS;
    float playerMinY = player->position.y;
    float playerMaxY = player->position.y + PLAYER_HEIGHT;
    float playerMinZ = player->position.z - PLAYER_RADIUS;
    float playerMaxZ = player->position.z + PLAYER_RADIUS;
    return playerMaxX > (float)x && playerMinX < (float)x + 1.0f &&
           playerMaxY > (float)y && playerMinY < (float)y + 1.0f &&
           playerMaxZ > (float)z && playerMinZ < (float)z + 1.0f;
}

bool ShipCanPlaceParked(int coreX, int coreY, int coreZ,
                        ShipDirection direction, const ActorBody *player)
{
    if ((int)direction < (int)SHIP_DIRECTION_NORTH ||
        (int)direction > (int)SHIP_DIRECTION_WEST) return false;
    if (!ShipCoreCoordinatesValid(coreX, coreY, coreZ)) return false;
    WorldBlockRegion coreRegion = WorldBlockRegionAt(coreY);
    if (coreRegion == WORLD_BLOCK_REGION_NONE) return false;

    for (int y = coreY; y < coreY + SHIP_FOOTPRINT_HEIGHT; y++) {
        if (WorldBlockRegionAt(y) != coreRegion) return false;
        for (int x = coreX - 1; x <= coreX + 2; x++) {
            for (int z = coreZ - 1; z <= coreZ + 2; z++) {
                if (coreRegion == WORLD_BLOCK_REGION_SPACE &&
                    !SpaceBlockReadyAt(x, y, z)) return false;
                if (GetBlockAt(x, y, z) != BLOCK_AIR ||
                    ShipCellOverlapsPlayer(x, y, z, player)) return false;
            }
        }
    }
    return true;
}

static void ShipSetCell(int x, int y, int z, BlockType type, bool recordUndo)
{
    if (recordUndo) SetBlock(x, y, z, type);
    else SetBlockNoUndo(x, y, z, type);
}

bool ShipPlaceParked(int coreX, int coreY, int coreZ,
                     ShipDirection direction, bool recordUndo)
{
    if (!ShipCanPlaceParked(coreX, coreY, coreZ, direction, NULL)) return false;
    if (recordUndo) WorldBeginUndoGroup();
    ShipSetCell(coreX, coreY, coreZ,
                ShipCoreBlockForDirection(direction), recordUndo);
    for (int y = coreY; y < coreY + SHIP_FOOTPRINT_HEIGHT; y++) {
        for (int x = coreX - 1; x <= coreX + 2; x++) {
            for (int z = coreZ - 1; z <= coreZ + 2; z++) {
                if (x == coreX && y == coreY && z == coreZ) continue;
                ShipSetCell(x, y, z, BLOCK_SPACESHIP_OCCUPIED, recordUndo);
            }
        }
    }
    if (recordUndo) WorldEndUndoGroup();
    ShipTrackParkedAt(coreX, coreY, coreZ);
    return true;
}

bool ShipRemoveParkedAt(int x, int y, int z, bool recordUndo)
{
    ParkedShip ship;
    if (!ShipResolveParkedAt(x, y, z, &ship)) return false;
    if (recordUndo) WorldBeginUndoGroup();
    if (ship.legacy) {
        ShipSetCell(ship.coreX, ship.coreY, ship.coreZ, BLOCK_AIR, recordUndo);
    } else {
        ShipSetCell(ship.coreX, ship.coreY, ship.coreZ, BLOCK_AIR, recordUndo);
        for (int cellY = ship.coreY;
             cellY < ship.coreY + SHIP_FOOTPRINT_HEIGHT; cellY++) {
            for (int cellX = ship.coreX - 1; cellX <= ship.coreX + 2; cellX++) {
                for (int cellZ = ship.coreZ - 1; cellZ <= ship.coreZ + 2; cellZ++) {
                    if (cellX == ship.coreX && cellY == ship.coreY &&
                        cellZ == ship.coreZ) continue;
                    if (GetBlockAt(cellX, cellY, cellZ) == BLOCK_SPACESHIP_OCCUPIED) {
                        ShipSetCell(cellX, cellY, cellZ, BLOCK_AIR, recordUndo);
                    }
                }
            }
        }
    }
    if (recordUndo) WorldEndUndoGroup();
    ShipForgetParkedAt(ship.coreX, ship.coreY, ship.coreZ);
    return true;
}

static ShipLocatorContext ShipLocatorContextAt(float y)
{
    WorldBlockRegion region = WorldBlockRegionAt((int)floorf(y));
    WorldDimension dimension = WORLD_DIMENSION_HOME;
    if (region == WORLD_BLOCK_REGION_SPACE) dimension = WORLD_DIMENSION_SPACE;
    else if (region == WORLD_BLOCK_REGION_NETHER) dimension = WORLD_DIMENSION_NETHER;
    else if (PlanetWorldIsActive()) dimension = WORLD_DIMENSION_PLANET;
    else if (!HomeWorldSurfaceIsActive()) dimension = WORLD_DIMENSION_SPACE;

    return (ShipLocatorContext){
        .dimension = dimension,
        .surfaceId = dimension == WORLD_DIMENSION_PLANET ? WorldCurrentSurfaceId() : 0u,
        .spaceOriginX = SpaceOriginX(),
        .spaceOriginZ = SpaceOriginZ()
    };
}

static const char *ShipLocatorLocationName(WorldDimension dimension)
{
    switch (dimension) {
    case WORLD_DIMENSION_HOME: return "Homeworld";
    case WORLD_DIMENSION_PLANET: return PlanetWorldName();
    case WORLD_DIMENSION_SPACE: return "Deep space";
    case WORLD_DIMENSION_NETHER: return "Nether";
    default: return "Unknown";
    }
}

void ShipTrackParkedAt(int x, int y, int z)
{
    ShipLocatorContext context = ShipLocatorContextAt((float)y + 0.5f);
    ShipLocatorRecordParked(context, x, y, z,
                            ShipLocatorLocationName(context.dimension));
}

void ShipForgetParkedAt(int x, int y, int z)
{
    ShipLocatorRemoveIfMatches(ShipLocatorContextAt((float)y + 0.5f), x, y, z);
}

bool ShipLocatorTargetAt(Vector3 observer, ShipLocatorTarget *out)
{
    if (ShipDockedTarget(observer,out)) return true;
    if (!ShipLocatorResolve(ShipLocatorContextAt(observer.y), observer, out)) {
        return false;
    }
    if (out && out->status == SHIP_LOCATOR_TARGET_LOCAL &&
        ShipBlockIsParkedCore(GetBlockAt(out->blockX, out->blockY, out->blockZ))) {
        out->position.x += 0.5f;
        out->position.y += 0.25f;
        out->position.z += 0.5f;
        out->distance = Vector3Distance(observer, out->position);
    }
    return true;
}

static void ClearNavigationTarget(void)
{
    shipRuntime.navigationTarget = (NavigationTarget){ 0 };
    shipRuntime.navigationIntent = NAVIGATION_INTENT_CONTEXTUAL;
    if (ShipDriveIsGuided() || shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
    }
    ClearOrbitState();
    shipRuntime.targetSpeed = 0.0f;
    shipRuntime.targetClosingSpeed = 0.0f;
    shipRuntime.targetBrakingDistance = 0.0f;
    shipRuntime.targetEtaSeconds = 0.0f;
}

static float NavigationPlanetDistance(const SolarSystemDef *system,
                                      int planetIndex, ShipDriveMode mode)
{
    if (!system || planetIndex < 0 || planetIndex >= system->planetCount) {
        return 0.0f;
    }
    switch (mode) {
    case SHIP_DRIVE_INTERSTELLAR_WARP:
        return SolarSystemPlanetEncounterRadiusGame(system, planetIndex);
    case SHIP_DRIVE_SUPERCRUISE:
        return SolarSystemPlanetSupercruiseExitRadiusGame(system, planetIndex);
    default:
        return SolarSystemPlanetParkingRadiusGame(system, planetIndex);
    }
}

static bool NavigationPositionClearOfSatellites(
    Vector3 position, const SpaceSatelliteInfo *satellites, int count,
    int systemAnchorX, int systemAnchorZ, int planetIndex)
{
    for (int i = 0; i < count; i++) {
        const SpaceSatelliteInfo *satellite = &satellites[i];
        if (satellite->systemAnchorX != systemAnchorX ||
            satellite->systemAnchorZ != systemAnchorZ ||
            satellite->parentPlanetIndex != planetIndex) continue;
        float physicalRadius = (float)SpaceUnitsKilometersToGameDistance(
            satellite->physicalRadiusKm);
        float clearance = fmaxf(satellite->encounterRadiusGame,
                                physicalRadius * 2.20f) + 0.5f;
        if (Vector3Distance(position, satellite->center) < clearance) {
            return false;
        }
    }
    return true;
}

static Vector3 NavigationArrivalPosition(const SolarSystemDef *system,
                                         int planetIndex, Vector3 center,
                                         Vector3 currentPosition,
                                         float parkingRadius)
{
    if (!system || planetIndex < 0 || !(parkingRadius > 0.0f) ||
        !isfinite(parkingRadius)) return currentPosition;

    Vector3 outward = Vector3Subtract(currentPosition, center);
    if (Vector3LengthSqr(outward) < 0.000001f) {
        outward = (Vector3){ 0.0f, 1.0f, 0.0f };
    } else {
        outward = Vector3Normalize(outward);
    }

    float queryRadius = fminf(SOLAR_SYSTEM_QUERY_RADIUS,
                              fmaxf(parkingRadius + 64.0f, 128.0f));
    SpaceSatelliteInfo satellites[48];
    int satelliteCount = SpaceSatellitesNear(center, queryRadius,
                                             satellites, 48);
    Vector3 directions[7] = {
        outward,
        { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }
    };
    for (int i = 0; i < 7; i++) {
        Vector3 direction = Vector3Normalize(directions[i]);
        Vector3 candidate = Vector3Add(
            center, Vector3Scale(direction, parkingRadius));
        if (NavigationPositionClearOfSatellites(
                candidate, satellites, satelliteCount,
                system->anchorX, system->anchorZ, planetIndex)) {
            return candidate;
        }
    }
    return Vector3Add(center, Vector3Scale(outward, parkingRadius));
}

static int NavigationPlanetIndexForSystem(const SolarSystemDef *system)
{
    if (!system || shipRuntime.navigationTarget.type != NAVIGATION_TARGET_PLANET) return -1;
    if (shipRuntime.navigationTarget.bodyId != 0u) {
        for (int i = 0; i < system->planetCount; i++) {
            if (system->planets[i].bodyId == shipRuntime.navigationTarget.bodyId) return i;
        }
        return -1;
    }
    return shipRuntime.navigationTarget.planetIndex >= 0 &&
           shipRuntime.navigationTarget.planetIndex < system->planetCount
        ? shipRuntime.navigationTarget.planetIndex : -1;
}

static bool EstablishNavigationOrbit(ActorBody *player,
                                     const SolarSystemDef *system,
                                     int planetIndex, Vector3 center,
                                     Vector3 centerVelocity,
                                     float parkingRadius,
                                     bool *hasSolidSurface)
{
    if (!player || !system || planetIndex < 0 ||
        planetIndex >= system->planetCount) return false;
    PlanetProfile profile = SolarPlanetProfile(system, planetIndex);
    float mu = (float)SpaceUnitsGravitationalParameterGame(profile.massKg);
    if (!(mu > 0.0f) || !isfinite(mu) || !(parkingRadius > 0.0f)) return false;

    Vector3 arrival = NavigationArrivalPosition(
        system, planetIndex, center, player->position, parkingRadius);
    Vector3 radial = Vector3Subtract(arrival, center);
    float radialLength = Vector3Length(radial);
    if (!(radialLength > 0.000001f) || !isfinite(radialLength)) return false;
    radial = Vector3Scale(radial, 1.0f / radialLength);

    Vector3 tangent = Vector3Subtract(
        centerVelocity,
        Vector3Scale(radial, Vector3DotProduct(centerVelocity, radial)));
    if (Vector3LengthSqr(tangent) < 0.000001f) {
        Vector3 axis = fabsf(radial.y) < 0.90f
            ? (Vector3){ 0.0f, 1.0f, 0.0f }
            : (Vector3){ 1.0f, 0.0f, 0.0f };
        tangent = Vector3CrossProduct(axis, radial);
    }
    tangent = Vector3Normalize(tangent);
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(radial, tangent));

    ShipCircularOrbitState orbit;
    if (!ShipFlightStepCircularOrbit(&(ShipCircularOrbitInput){
            .center = center,
            .centerVelocity = centerVelocity,
            .position = arrival,
            .normal = normal,
            .gravitationalParameter = mu,
            .radius = parkingRadius,
            .dt = 0.0f
        }, &orbit)) {
        return false;
    }

    shipRuntime.orbitState = (ShipOrbitState){
        .active = true,
        .normal = normal,
        .radial = orbit.radial,
        .radius = parkingRadius,
        .gravitationalParameter = mu
    };
    shipRuntime.driveMode = SHIP_DRIVE_ORBIT;
    player->position = orbit.position;
    player->velocity = orbit.velocity;
    player->onGround = false;
    if (hasSolidSurface) *hasSolidSurface = profile.hasSolidSurface;
    return true;
}

static bool UpdateNavigationOrbit(ActorBody *player, float dt)
{
    if (!player || !shipRuntime.orbitState.active ||
        shipRuntime.navigationTarget.type != NAVIGATION_TARGET_PLANET) return false;

    Vector3 center;
    Vector3 centerVelocity;
    if (!ResolveNavigationTarget(SHIP_DRIVE_ORBIT, &center, &centerVelocity,
                                 NULL)) {
        return false;
    }
    ShipCircularOrbitState orbit;
    if (!ShipFlightStepCircularOrbit(&(ShipCircularOrbitInput){
            .center = center,
            .centerVelocity = centerVelocity,
            .position = Vector3Add(
                center, Vector3Scale(shipRuntime.orbitState.radial, shipRuntime.orbitState.radius)),
            .normal = shipRuntime.orbitState.normal,
            .gravitationalParameter = shipRuntime.orbitState.gravitationalParameter,
            .radius = shipRuntime.orbitState.radius,
            .dt = dt
        }, &orbit)) {
        return false;
    }
    shipRuntime.orbitState.radial = orbit.radial;
    player->position = orbit.position;
    player->velocity = orbit.velocity;
    player->onGround = false;
    return true;
}

static bool ResolveNavigationTarget(ShipDriveMode mode, Vector3 *center,
                                    Vector3 *velocity, float *safeDistance)
{
    if (!shipRuntime.navigationTarget.locked) return false;

    SolarSystemDef system;
    if (!StarSystemAt(shipRuntime.navigationTarget.systemAnchorX,
                      shipRuntime.navigationTarget.systemAnchorZ, &system)) {
        return false;
    }

    if (shipRuntime.navigationTarget.type == NAVIGATION_TARGET_SYSTEM) {
        if (center) *center = system.center;
        if (velocity) *velocity = Vector3Zero();
        if (safeDistance) {
            *safeDistance = SolarSystemParkingRadiusGame(&system);
        }
        return true;
    }

    if (shipRuntime.navigationTarget.type != NAVIGATION_TARGET_PLANET) return false;
    int planetIndex = NavigationPlanetIndexForSystem(&system);
    if (planetIndex < 0 || planetIndex >= system.planetCount) return false;

    SolarPlanetOrbitalState state;
    if (!SolarSystemPlanetStateAtTime(
            &system, planetIndex, SpaceSimulationTime(), &state)) {
        return false;
    }
    if (center) *center = state.center;
    if (velocity) *velocity = state.velocity;
    if (safeDistance) {
        *safeDistance = NavigationPlanetDistance(&system, planetIndex, mode);
    }
    return true;
}

static int PreferredSystemArrivalPlanet(const SolarSystemDef *system)
{
    if (!system) return -1;

    int largestPlanet = -1;
    int largestSolidPlanet = -1;
    double largestRadiusKm = 0.0;
    double largestSolidRadiusKm = 0.0;
    for (int i = 0; i < system->planetCount; i++) {
        double radiusKm = system->planets[i].physicalRadiusKm;
        if (!(radiusKm > 0.0) || !isfinite(radiusKm)) continue;
        if (radiusKm > largestRadiusKm) {
            largestRadiusKm = radiusKm;
            largestPlanet = i;
        }

        PlanetProfile profile = SolarPlanetProfile(system, i);
        if (profile.hasSolidSurface && radiusKm > largestSolidRadiusKm) {
            largestSolidRadiusKm = radiusKm;
            largestSolidPlanet = i;
        }
    }
    return largestSolidPlanet >= 0 ? largestSolidPlanet : largestPlanet;
}

static bool LockNavigationTarget(const ActorBody *player, Vector3 forward)
{
    if (WorldIsSurfaceActive()) {
        GameNoticePost("Launch into space before locking a navigation target.");
        return false;
    }

    SpaceBodyInfo body;
    if (!SpacePlanetNavigationPick(player->position, forward, &body)) {
        GameNoticePost("Move a planet marker near the crosshair to lock it.");
        return false;
    }

    SolarSystemDef currentSystem;
    bool inTargetSystem = FindNearestSystem(
        player->position, SOLAR_SYSTEM_QUERY_RADIUS, &currentSystem, NULL) &&
        currentSystem.anchorX == body.systemAnchorX &&
        currentSystem.anchorZ == body.systemAnchorZ;

    if (shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        ClearOrbitState();
    }
    shipRuntime.navigationTarget.locked = true;
    shipRuntime.navigationTarget.type = NAVIGATION_TARGET_PLANET;
    shipRuntime.navigationIntent = inTargetSystem ? NAVIGATION_INTENT_CONTEXTUAL :
                                        NAVIGATION_INTENT_INTERSTELLAR;
    shipRuntime.navigationTarget.systemAnchorX = body.systemAnchorX;
    shipRuntime.navigationTarget.systemAnchorZ = body.systemAnchorZ;
    shipRuntime.navigationTarget.bodyId = body.bodyId;
    shipRuntime.navigationTarget.planetIndex = body.index - 1;
    snprintf(shipRuntime.navigationTarget.name, sizeof(shipRuntime.navigationTarget.name), "%s",
             body.name);
    if (shipRuntime.driveMode == SHIP_DRIVE_APPROACH) shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
    GameNoticePost(TextFormat(
        "Locked %s. Press G to engage navigation.", shipRuntime.navigationTarget.name));
    return true;
}

bool ShipBeginSystemWarp(ActorBody *player, int systemAnchorX, int systemAnchorZ)
{
    if (!shipRuntime.driving) {
        GameNoticePost("Board your ship before initiating a system warp.");
        return false;
    }
    if (WorldIsSurfaceActive()) {
        GameNoticePost("Launch into space before initiating a system warp.");
        return false;
    }
    if (shipRuntime.fuel <= 0.0f) {
        GameNoticePost("System warp unavailable: ship is out of fuel.");
        return false;
    }

    SolarSystemDef system;
    if (!StarSystemAt(systemAnchorX, systemAnchorZ, &system)) {
        GameNoticePost("Selected star system is unavailable.");
        return false;
    }

    int planetIndex = PreferredSystemArrivalPlanet(&system);
    Vector3 targetCenter = system.center;
    float safeDistance = SolarSystemParkingRadiusGame(&system);
    if (planetIndex >= 0) {
        SolarPlanetOrbitalState state;
        if (!SolarSystemPlanetStateAtTime(
                &system, planetIndex, SpaceSimulationTime(), &state)) {
            planetIndex = -1;
        } else {
            targetCenter = state.center;
            safeDistance = SolarSystemPlanetParkingRadiusGame(
                &system, planetIndex);
        }
    }

    float gap = Vector3Distance(player->position, targetCenter) - safeDistance;
    if (gap <= 1.0f) {
        player->velocity = Vector3Zero();
        GameNoticePost(planetIndex >= 0
            ? TextFormat("Already within %s's approach zone.",
                         system.planets[planetIndex].name)
            : "Already within this star system's approach zone.");
        return false;
    }

    shipRuntime.navigationTarget.locked = true;
    shipRuntime.navigationTarget.type = planetIndex >= 0 ? NAVIGATION_TARGET_PLANET :
                                               NAVIGATION_TARGET_SYSTEM;
    shipRuntime.navigationIntent = NAVIGATION_INTENT_INTERSTELLAR;
    shipRuntime.navigationTarget.systemAnchorX = systemAnchorX;
    shipRuntime.navigationTarget.systemAnchorZ = systemAnchorZ;
    shipRuntime.navigationTarget.bodyId = planetIndex >= 0
        ? system.planets[planetIndex].bodyId : 0u;
    shipRuntime.navigationTarget.planetIndex = planetIndex;
    snprintf(shipRuntime.navigationTarget.name, sizeof(shipRuntime.navigationTarget.name), "%s",
             planetIndex >= 0 && system.planets[planetIndex].name[0]
                 ? system.planets[planetIndex].name : system.name);
    ClearOrbitState();
    shipRuntime.driveMode = SHIP_DRIVE_INTERSTELLAR_WARP;
    shipRuntime.cruiseSetSpeed = 0.0f;
    player->velocity = Vector3Zero();
    GameNoticePost(planetIndex >= 0
        ? TextFormat("Interstellar warp engaged: %s in %s.",
                     shipRuntime.navigationTarget.name, system.name)
        : TextFormat("Interstellar warp engaged: %s.",
                     shipRuntime.navigationTarget.name));
    return true;
}

void ShipToggleNavigation(ActorBody *player)
{
    if (!player) return;
    if (shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        ClearNavigationTarget();
        GameNoticePost("Orbit disengaged. Manual maneuvering active.");
        return;
    }
    if (ShipDriveIsGuided()) {
        bool highSpeed = ShipDriveIsWarpTransit();
        bool interstellar = shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP;
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        if (highSpeed) player->velocity = Vector3Zero();
        GameNoticePost(interstellar ? "Interstellar warp cancelled." :
                         highSpeed ? "Supercruise cancelled." :
                                     "Approach guidance cancelled.");
        return;
    }
    if (!shipRuntime.driving) {
        GameNoticePost("Board your ship before engaging navigation.");
        return;
    }
    if (WorldIsSurfaceActive()) {
        GameNoticePost("Launch into space before engaging navigation.");
        return;
    }
    if (shipRuntime.fuel <= 0.0f) {
        GameNoticePost("Navigation unavailable: ship is out of fuel.");
        return;
    }

    Vector3 targetCenter;
    Vector3 targetVelocity;
    float safeDistance = 0.0f;
    if (!ResolveNavigationTarget(shipRuntime.driveMode, &targetCenter, &targetVelocity,
                                 &safeDistance)) {
        ClearNavigationTarget();
        GameNoticePost("Navigation target is no longer available.");
        return;
    }

    float gap = Vector3Distance(player->position, targetCenter) - safeDistance;
    if (gap <= NavigationArrivalTolerance(safeDistance)) {
        if (shipRuntime.navigationTarget.type == NAVIGATION_TARGET_PLANET) {
            SolarSystemDef system;
            if (StarSystemAt(shipRuntime.navigationTarget.systemAnchorX,
                             shipRuntime.navigationTarget.systemAnchorZ, &system)) {
                int planetIndex = NavigationPlanetIndexForSystem(&system);
                bool hasSolidSurface = false;
                if (EstablishNavigationOrbit(
                        player, &system, planetIndex, targetCenter,
                        targetVelocity, safeDistance, &hasSolidSurface)) {
                    GameNoticePost(hasSolidSurface
                        ? TextFormat(
                            "Orbit established around %s. Press E to land.",
                            shipRuntime.navigationTarget.name)
                        : TextFormat(
                            "Orbit established around %s. No solid surface available.",
                            shipRuntime.navigationTarget.name));
                    return;
                }
            }
        }
        player->velocity = Vector3Zero();
        GameNoticePost("Already at the target approach distance.");
        return;
    }

    shipRuntime.cruiseSetSpeed = 0.0f;
    ClearOrbitState();
    ShipNavigationRoute route = ShipNavigationSelectRoute(
        &(ShipNavigationRouteInput){
            .gap = gap,
            .safeDistance = safeDistance,
            .approachSpeed = SHIP_CRUISE_MAX_SPEED,
            .interstellar = shipRuntime.navigationIntent == NAVIGATION_INTENT_INTERSTELLAR
        });
    switch (route) {
    case SHIP_NAVIGATION_INTERSTELLAR_WARP:
        shipRuntime.driveMode = SHIP_DRIVE_INTERSTELLAR_WARP;
        GameNoticePost(TextFormat("Interstellar warp engaged: %s.",
                                    shipRuntime.navigationTarget.name));
        break;
    case SHIP_NAVIGATION_SUPERCRUISE:
        shipRuntime.driveMode = SHIP_DRIVE_SUPERCRUISE;
        GameNoticePost(TextFormat("Supercruise engaged: %s.",
                                    shipRuntime.navigationTarget.name));
        break;
    default:
        shipRuntime.driveMode = SHIP_DRIVE_APPROACH;
        GameNoticePost(TextFormat("Approach guidance engaged: %s.",
                                    shipRuntime.navigationTarget.name));
        break;
    }
}

static void ShipBeginFlight(ActorBody *player)
{
    player->velocity = Vector3Zero();
    player->floating = true;
    player->onGround = false;
    shipRuntime.driving = true;
    shipRuntime.travelled = 0;
    shipRuntime.waits = shipRuntime.contacts = 0;
    ShipChangeFlightFrame();
    ClearNavigationTarget();
    ShipResetVisualEffects();
    GameNoticePost("Ship: inertial flight. F toggles braking assist; E exits.");
}

bool ShipTryEnter(int x, int y, int z, ActorBody *player)
{
    ParkedShip ship;
    if (shipRuntime.driving || !player) return false;
    ShipLocatorTarget dock;
    if (ShipDockedTarget(player->position,&dock) &&
        dock.blockX==x && dock.blockY==y && dock.blockZ==z) {
        if (!ShipTakeDocked(player)) return false;
        ShipBeginFlight(player);
        return true;
    }
    if (!ShipResolveParkedAt(x, y, z, &ship)) return false;
    if (!ShipRemoveParkedAt(x, y, z, false)) return false;

    player->surfaceRemainder = Vector3Zero();
    if (ship.legacy) {
        player->position = (Vector3){
            (float)ship.coreX + 0.5f, (float)ship.coreY + 0.5f,
            (float)ship.coreZ + 0.5f
        };
    } else {
        player->position = (Vector3){
            (float)ship.coreX + 1.0f, (float)ship.coreY + 0.5f,
            (float)ship.coreZ + 1.0f
        };
        player->yaw = (float)ship.direction * PI * 0.5f;
    }
    ShipBeginFlight(player);
    return true;
}

bool ShipBeginDebugFlight(ActorBody *player)
{
    if (shipRuntime.driving || !player || WorldLandedHull()) return false;
    ShipBeginFlight(player);
    return true;
}

bool ShipIsDriving(void)
{
    return shipRuntime.driving;
}

bool ShipIsCruising(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE ||
           shipRuntime.driveMode == SHIP_DRIVE_APPROACH ||
           shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE;
}

bool ShipIsOrbiting(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_ORBIT;
}

bool ShipIsApproaching(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_APPROACH;
}

bool ShipIsSupercruising(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE;
}

bool ShipIsInterstellarWarping(void)
{
    return shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP;
}

bool ShipIsHighSpeedTransit(void)
{
    return ShipDriveIsWarpTransit();
}

ShipDriveMode ShipGetDriveMode(void)
{
    return shipRuntime.driveMode;
}

const char *ShipDriveModeName(void)
{
    if (ShipLandingAssistActive()) return "LANDING";
    if (ShipAutopilotActive()) return "WAYPOINT";
    switch (shipRuntime.driveMode) {
    case SHIP_DRIVE_ORBIT: return "ORBIT";
    case SHIP_DRIVE_MANUAL_CRUISE: return "MANUAL CRUISE";
    case SHIP_DRIVE_APPROACH: return "APPROACH";
    case SHIP_DRIVE_SUPERCRUISE: return "SUPERCRUISE";
    case SHIP_DRIVE_INTERSTELLAR_WARP: return "INTERSTELLAR WARP";
    default: return shipRuntime.flightAssist ? "MANEUVER ASSIST" : "MANEUVER";
    }
}

bool ShipFlightAssistEnabled(void)
{
    return shipRuntime.flightAssist;
}

bool ShipHasGravityPrimary(void)
{
    return shipRuntime.gravityPrimary.active;
}

const char *ShipGravityPrimaryName(void)
{
    return shipRuntime.gravityPrimary.active ? shipRuntime.gravityPrimary.name : "Interplanetary";
}

float ShipGravityPrimaryDistance(void)
{
    return shipRuntime.gravityPrimary.active ? shipRuntime.gravityPrimary.distance : 0.0f;
}

float ShipGravitySphereOfInfluence(void)
{
    return shipRuntime.gravityPrimary.active
        ? shipRuntime.gravityPrimary.encounterRadiusGame : 0.0f;
}

bool ShipHasNavigationTarget(void)
{
    return shipRuntime.navigationTarget.locked;
}

bool ShipNavigationTargetIsSystem(void)
{
    return shipRuntime.navigationTarget.locked &&
           shipRuntime.navigationTarget.type == NAVIGATION_TARGET_SYSTEM;
}

const char *ShipNavigationTargetName(void)
{
    return shipRuntime.navigationTarget.locked ? shipRuntime.navigationTarget.name : "---";
}

float ShipRelativeSpeed(void)
{
    return shipRuntime.relativeSpeed;
}

float ShipTargetSpeed(void)
{
    return shipRuntime.targetSpeed;
}

float ShipTargetClosingSpeed(void)
{
    return shipRuntime.targetClosingSpeed;
}

float ShipTargetBrakingDistance(void)
{
    return shipRuntime.targetBrakingDistance;
}

float ShipTargetEtaSeconds(void)
{
    return shipRuntime.targetEtaSeconds;
}

float ShipInterstellarWarpVisualIntensity(void)
{
    if (shipRuntime.driveMode != SHIP_DRIVE_INTERSTELLAR_WARP) return 0.0f;
    float speedRatio = Clamp(shipRuntime.relativeSpeed / SHIP_INTERSTELLAR_MAX_SPEED,
                             0.0f, 1.0f);
    return 0.30f + 0.70f * sqrtf(speedRatio);
}

float ShipDriveTunnelIntensity(void)
{
    float warpIntensity = ShipInterstellarWarpVisualIntensity();
    if (warpIntensity > 0.0f) return warpIntensity;
    if (shipRuntime.driveMode != SHIP_DRIVE_SUPERCRUISE) return 0.0f;

    float commandedSpeed = fmaxf(shipRuntime.targetSpeed, shipRuntime.relativeSpeed);
    float speedRatio = Clamp(commandedSpeed / SHIP_SUPERCRUISE_MAX_SPEED,
                             0.0f, 1.0f);
    return 0.16f + 0.52f * sqrtf(speedRatio);
}

void ShipReset(void)
{
    WorldInstallLandedHull(NULL);
    ShipRuntimeReset();
    ShipResetVisualEffects();
}

float ShipGetFuel(void)
{
    return shipRuntime.fuel;
}

bool ShipConsumeFuel(float amount)
{
    if (!isfinite(amount) || amount < 0.0f ||
        !isfinite(shipRuntime.fuel) || shipRuntime.fuel < 0.0f ||
        shipRuntime.fuel > SHIP_MAX_FUEL) {
        return false;
    }
    if (amount == 0.0f) return true;
    if (amount > shipRuntime.fuel) {
        shipRuntime.fuel = 0.0f;
        return false;
    }
    shipRuntime.fuel -= amount;
    if (shipRuntime.fuel < 0.000001f) shipRuntime.fuel = 0.0f;
    return true;
}

bool ShipRefuel(void)
{
    shipRuntime.fuel = SHIP_MAX_FUEL;
    GameNoticePost("Ship fuel restored to maximum.");
    return true;
}

void ShipToggleCruise(void)
{
    if (ShipLandingAssistActive()) {
        ShipBrake();
        GameNoticePost("Landing cancelled. Braking.");
        return;
    }
    if (ShipAutopilotActive()) {
        ShipReleaseAutopilot();
        GameNoticePost("Waypoint control released.");
        return;
    }
    if (shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        ClearOrbitState();
        GameNoticePost("Orbit disengaged. Manual maneuvering active.");
        return;
    }
    if (ShipDriveIsGuided() || !shipRuntime.driving || shipRuntime.fuel <= 0.0f) return;
    if (shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        shipRuntime.cruiseSetSpeed = 0.0f;
        GameNoticePost("Manual cruise off.");
        return;
    }
    ClearOrbitState();
    if (WorldFlightActive()) {
        ShipSetSurfaceCruise(150);
        GameNoticePost("Cruise 150 m/s. W/S set speed. Left Shift brakes.");
        return;
    }
    shipRuntime.driveMode = SHIP_DRIVE_MANUAL_CRUISE;
    shipRuntime.cruiseSetSpeed = fmaxf(shipRuntime.cruiseSetSpeed,
                           SHIP_MANUAL_CRUISE_INITIAL_SPEED);
    GameNoticePost("Manual cruise: W/S set speed, X returns to maneuver.");
}

static float ShipAtmosphereDensityAt(Vector3 position)
{
    if (!isfinite(position.x) || !isfinite(position.y) || !isfinite(position.z) ||
        WorldCurrentDimension() == WORLD_DIMENSION_NETHER) return 0.0f;
    if (!PlanetWorldIsActive() && !HomeWorldSurfaceIsActive()) return 0.0f;
    return PlanetAtmosphereFlightDensity(PlanetAtmosphereAtHeight(
        PlanetWorldIsActive() ? PlanetWorldProfile() : NULL, position.y));
}

bool ShipSetDebugExhaust(const ActorBody *player, float demand)
{
    if (!player || !isfinite(demand) || demand < 0.0f || demand > 1.0f) {
        return false;
    }
    ShipVisualSetDebugExhaust(player, demand,
                              ShipAtmosphereDensityAt(player->position));
    return true;
}

typedef struct ShipFrameControl {
    bool scripted;
    float forward;
    float strafe;
    float vertical;
} ShipFrameControl;

typedef struct ShipFrameEnvironment {
    bool hasGravity;
    SpaceGravitySample gravity;
    Vector3 referenceVelocity;
    Vector3 vertical;
} ShipFrameEnvironment;

typedef struct ShipFrameState {
    ShipFrameControl control;
    ShipFrameEnvironment environment;
    Vector3 forward;
    Vector3 acceleration;
    bool surfaceActive;
    bool automaticDrive;
    bool translationInput;
} ShipFrameState;

static ShipFrameControl ShipReadFrameControl(const ShipControlInput *input)
{
    ShipFrameControl control = { .scripted = input != NULL };
    if (control.scripted) {
        control.forward = isfinite(input->forward)
            ? Clamp(input->forward, -1.0f, 1.0f) : 0.0f;
        control.strafe = isfinite(input->strafe)
            ? Clamp(input->strafe, -1.0f, 1.0f) : 0.0f;
        control.vertical = isfinite(input->vertical)
            ? Clamp(input->vertical, -1.0f, 1.0f) : 0.0f;
        return control;
    }
    control.forward = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) -
                      (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
    control.strafe = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) -
                     (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
    control.vertical = (IsKeyDown(KEY_SPACE) ? 1.0f : 0.0f) -
                       (IsKeyDown(KEY_LEFT_CONTROL) ? 1.0f : 0.0f);
    return control;
}

static Vector3 ShipApplyFrameCommands(ActorBody *player, bool scripted,
                                      bool surfaceActive)
{
    if (!scripted && IsKeyPressed(KEY_X)) {
        if (ShipDriveIsGuided()) {
            GameNoticePost("Navigation active. Press G to cancel it.");
        } else if (surfaceActive && !WorldFlightActive()) {
            GameNoticePost("Launch into space before engaging cruise.");
        } else {
            ShipToggleCruise();
        }
    }
    if (!scripted && IsKeyPressed(KEY_LEFT_SHIFT)) ShipBrake();
    if (!scripted && IsKeyPressed(KEY_R)) ShipRefuel();
    if (!scripted && IsKeyPressed(KEY_F) && !ShipDriveIsGuided()) {
        shipRuntime.flightAssist = !shipRuntime.flightAssist;
        GameNoticePost(shipRuntime.flightAssist ?
                         "Flight assist enabled: releasing thrust brakes the ship." :
                         "Flight assist disabled: inertial flight active.");
    }

    Vector2 mouseDelta = scripted ? Vector2Zero() : GetMouseDelta();
    if (mouseDelta.x || mouseDelta.y) {
        if (ShipLandingAssistActive()) ShipBrake();
        else ShipReleaseAutopilot();
    }
    if (!ShipDriveIsGuided()) {
        player->yaw -= mouseDelta.x * MOUSE_SENSITIVITY;
        player->pitch -= mouseDelta.y * MOUSE_SENSITIVITY;
    }
    player->pitch = Clamp(player->pitch, -1.45f, 1.45f);

    Vector3 forward = ForwardFromAngles(player->yaw, player->pitch);
    if (!scripted && IsKeyPressed(KEY_Q)) {
        if (ShipDriveIsWarpTransit()) {
            GameNoticePost("Cancel high-speed navigation before changing target.");
        } else {
            LockNavigationTarget(player, forward);
        }
    }
    if (!scripted && IsKeyPressed(KEY_G) && !WorldFlightActive()) {
        if (!shipRuntime.navigationTarget.locked && !ShipDriveIsGuided()) {
            GameNoticePost("Lock a navigation target with Q first.");
        } else {
            ShipToggleNavigation(player);
        }
    }
    return forward;
}

static ShipFrameEnvironment ShipFrameEnvironmentAt(const ActorBody *player)
{
    ShipFrameEnvironment environment = {
        .referenceVelocity = Vector3Zero(),
        .vertical = { 0.0f, 1.0f, 0.0f }
    };
    Vector3 planetDirection = Vector3Zero();
    float surfaceDistance = 0.0f;
    bool nearPlanet = WorldIsSpaceActive() &&
        PlanetSurfaceAt(player->position, &planetDirection, &surfaceDistance,
                        NULL);
    environment.hasGravity = WorldIsSpaceActive() &&
        SpaceGravityAt(player->position, &environment.gravity);
    shipRuntime.gravityPrimary = environment.hasGravity ? environment.gravity :
                                               (SpaceGravitySample){ 0 };
    if (environment.hasGravity) {
        environment.referenceVelocity = environment.gravity.primaryVelocity;
    }
    if (nearPlanet) {
        environment.vertical = Vector3Negate(planetDirection);
    } else if (environment.hasGravity &&
               (environment.gravity.kind == SPACE_GRAVITY_PRIMARY_PLANET ||
                environment.gravity.kind == SPACE_GRAVITY_PRIMARY_HOME)) {
        environment.vertical = Vector3Normalize(Vector3Subtract(
            player->position, environment.gravity.center));
    }
    return environment;
}

static bool ShipConsumeFrameFuel(ActorBody *player, float dt,
                                 bool propulsionRequested)
{
    if (!propulsionRequested) return true;
    float fuelRate = SHIP_THRUST_FUEL_RATE;
    if (shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP) {
        fuelRate = SHIP_INTERSTELLAR_FUEL_RATE;
    } else if (shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE) {
        fuelRate = SHIP_SUPERCRUISE_FUEL_RATE;
    } else if (shipRuntime.driveMode == SHIP_DRIVE_APPROACH ||
               shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE) {
        fuelRate = SHIP_CRUISE_FUEL_RATE;
    }
    if (ShipConsumeFuel(fuelRate * dt)) return true;

    bool haltedHighSpeedTransit = ShipDriveIsWarpTransit();
    shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
    shipRuntime.cruiseSetSpeed = 0.0f;
    if (haltedHighSpeedTransit) player->velocity = Vector3Zero();
    GameNoticePost("Propulsion disabled: ship is out of fuel.");
    return false;
}

static void ShipMoveForFrame(ActorBody *player, float dt,
                             bool positionControlledByDrive)
{
    Vector3 delta = Vector3Scale(player->velocity, dt);
    if (positionControlledByDrive) {
        player->onGround = false;
        return;
    }
    if (ShipDriveIsWarpTransit()) {
        Vector3 nextPosition = Vector3Add(player->position, delta);
        if (isfinite(nextPosition.x) && isfinite(nextPosition.y) &&
            isfinite(nextPosition.z)) {
            player->position = nextPosition;
            player->onGround = false;
        } else {
            player->velocity = Vector3Zero();
            shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
            GameNoticePost("Transit halted: navigation solution became invalid.");
        }
        return;
    }

    float total = Vector3Length(delta);
    if (total <= 0.001f) return;
    Vector3 direction = Vector3Scale(delta, 1.0f / total);
    float remaining = total;
    while (remaining > 0.0f) {
        float stepLength = fminf(remaining, 1.0f);
        Vector3 before = player->position;
        Player motionPlayer = PlayerFromActorBody(player);
        MovePlayer(&motionPlayer, Vector3Scale(direction, stepLength));
        *player = PlayerActorBody(&motionPlayer);
        if (Vector3Distance(before, player->position) < stepLength * 0.9f) {
            player->velocity = Vector3Zero();
            break;
        }
        remaining -= stepLength;
    }
}

static void ShipCorrectPlanetCollision(ActorBody *player)
{
    if (!WorldIsSpaceActive() || shipRuntime.driveMode == SHIP_DRIVE_ORBIT) return;

    Vector3 correctionDirection = Vector3Zero();
    float surfaceDistance = 0.0f;
    if (!PlanetSurfaceAt(player->position, &correctionDirection,
                         &surfaceDistance, NULL) ||
        surfaceDistance >= SHIP_SPACE_COLLISION_CLEARANCE) return;
    player->position = Vector3Add(
        player->position,
        Vector3Scale(Vector3Negate(correctionDirection),
                     SHIP_SPACE_COLLISION_CLEARANCE - surfaceDistance));
    float inwardSpeed = Vector3DotProduct(player->velocity,
                                          correctionDirection);
    if (inwardSpeed > 0.0f) {
        player->velocity = Vector3Subtract(
            player->velocity,
            Vector3Scale(correctionDirection, inwardSpeed));
    }
}

static void ShipUpdateFrameEffects(const ActorBody *player, float dt,
                                   bool surfaceActive, bool automaticDrive,
                                   float forwardInput, float verticalInput,
                                   float atmosphereDensity)
{
    bool manualForward = !automaticDrive && forwardInput > 0.001f;
    bool positiveCruise = shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE &&
                          shipRuntime.cruiseSetSpeed > 0.001f;
    bool poweredDrive = shipRuntime.driveMode == SHIP_DRIVE_APPROACH ||
                        shipRuntime.driveMode == SHIP_DRIVE_SUPERCRUISE ||
                        shipRuntime.driveMode == SHIP_DRIVE_INTERSTELLAR_WARP ||
                        positiveCruise;
    float exhaustDemand = 0.0f;
    if (shipRuntime.fuel > 0.0f && (manualForward || poweredDrive)) {
        switch (shipRuntime.driveMode) {
        case SHIP_DRIVE_MANUAL_CRUISE: exhaustDemand = 0.80f; break;
        case SHIP_DRIVE_APPROACH: exhaustDemand = 0.76f; break;
        case SHIP_DRIVE_SUPERCRUISE: exhaustDemand = 0.94f; break;
        case SHIP_DRIVE_INTERSTELLAR_WARP: exhaustDemand = 1.0f; break;
        default: exhaustDemand = 0.65f; break;
        }
    }
    ShipVisualUpdateMainExhaust(player, dt, shipRuntime.driveMode, exhaustDemand,
                                atmosphereDensity);
    if (surfaceActive && shipRuntime.fuel > 0.0f && !automaticDrive &&
        verticalInput > 0.001f) {
        ShipGroundEffectsEmit(player, dt, 1.0f, false);
    }
}

static ShipFrameState ShipPrepareFrameState(
    ActorBody *player, const ShipControlInput *input)
{
    ShipFrameState frame = { 0 };
    frame.control = ShipReadFrameControl(input);
    frame.surfaceActive = WorldIsSurfaceActive();
    frame.forward = ShipApplyFrameCommands(
        player, frame.control.scripted, frame.surfaceActive);
    if (frame.control.forward || frame.control.strafe || frame.control.vertical)
        ShipReleaseAutopilot();
    frame.automaticDrive = ShipDriveIsGuided();
    frame.environment = ShipFrameEnvironmentAt(player);

    if (!frame.automaticDrive &&
        shipRuntime.driveMode != SHIP_DRIVE_MANUAL_CRUISE) {
        frame.acceleration = Vector3Scale(
            frame.forward, frame.control.forward);
    }
    if (!frame.automaticDrive) {
        Vector3 right = RightFromYaw(player->yaw);
        frame.acceleration = Vector3Add(
            frame.acceleration, Vector3Scale(right, frame.control.strafe));
        frame.acceleration = Vector3Add(
            frame.acceleration,
            Vector3Scale(frame.environment.vertical, frame.control.vertical));
    }
    frame.translationInput =
        Vector3LengthSqr(frame.acceleration) > 0.0f;
    if (frame.translationInput && (!WorldFlightActive() ||
        Vector3LengthSqr(frame.acceleration)>1)) {
        frame.acceleration = Vector3Normalize(frame.acceleration);
    }
    if (frame.translationInput && shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        ClearOrbitState();
        GameNoticePost("Orbit disengaged by manual thrust.");
    }
    return frame;
}

static void ShipUpdateManualCruiseSetSpeed(
    const ShipFrameState *frame, float dt)
{
    if (shipRuntime.driveMode != SHIP_DRIVE_MANUAL_CRUISE || dt <= 0.0f) return;
    shipRuntime.cruiseSetSpeed += frame->control.forward *
                      SHIP_CRUISE_SPEED_CHANGE * dt;
    shipRuntime.cruiseSetSpeed = Clamp(shipRuntime.cruiseSetSpeed,
                           -SHIP_MANUAL_CRUISE_REVERSE_SPEED,
                           SHIP_CRUISE_MAX_SPEED);
}

static void ShipApplyFrameGravity(ActorBody *player, float dt,
                                  const ShipFrameState *frame)
{
    if (dt <= 0.0f || ShipDriveIsWarpTransit() ||
        shipRuntime.driveMode == SHIP_DRIVE_ORBIT || !frame->environment.hasGravity) {
        return;
    }
    player->velocity = Vector3Add(
        player->velocity,
        Vector3Scale(frame->environment.gravity.acceleration, dt));
}

static void ShipGuidanceLimits(ShipDriveMode mode, float *maxSpeed,
                               float *acceleration, float *deceleration)
{
    *maxSpeed = SHIP_CRUISE_MAX_SPEED;
    *acceleration = SHIP_CRUISE_ACCEL;
    *deceleration = SHIP_CRUISE_DECEL;
    if (mode == SHIP_DRIVE_SUPERCRUISE) {
        *maxSpeed = SHIP_SUPERCRUISE_MAX_SPEED;
        *acceleration = SHIP_SUPERCRUISE_ACCEL;
        *deceleration = SHIP_SUPERCRUISE_DECEL;
    } else if (mode == SHIP_DRIVE_INTERSTELLAR_WARP) {
        *maxSpeed = SHIP_INTERSTELLAR_MAX_SPEED;
        *acceleration = SHIP_INTERSTELLAR_ACCEL;
        *deceleration = SHIP_INTERSTELLAR_DECEL;
    }
}

static bool ShipCompleteGuidance(
    ActorBody *player, ShipDriveMode guidanceMode, Vector3 targetCenter,
    Vector3 targetVelocity, float safeDistance)
{
    char targetName[sizeof(shipRuntime.navigationTarget.name)];
    snprintf(targetName, sizeof(targetName), "%s", shipRuntime.navigationTarget.name);
    bool targetIsSystem = shipRuntime.navigationTarget.type == NAVIGATION_TARGET_SYSTEM;
    if (guidanceMode == SHIP_DRIVE_SUPERCRUISE) {
        shipRuntime.driveMode = SHIP_DRIVE_APPROACH;
        player->velocity = targetVelocity;
        GameNoticePost(TextFormat(
            "Supercruise complete. Approach guidance engaged: %s.",
            targetName));
        return false;
    }
    if (guidanceMode == SHIP_DRIVE_INTERSTELLAR_WARP) {
        player->velocity = targetVelocity;
        if (targetIsSystem) {
            ClearNavigationTarget();
            GameNoticePost(TextFormat("Arrived in %s.", targetName));
        } else {
            shipRuntime.navigationIntent = NAVIGATION_INTENT_CONTEXTUAL;
            shipRuntime.driveMode = SHIP_DRIVE_SUPERCRUISE;
            GameNoticePost(TextFormat(
                "Warp complete. Supercruise engaged: %s.", targetName));
        }
        return false;
    }

    bool orbitEstablished = false;
    bool hasSolidSurface = false;
    if (!targetIsSystem) {
        SolarSystemDef arrivalSystem;
        if (StarSystemAt(shipRuntime.navigationTarget.systemAnchorX,
                         shipRuntime.navigationTarget.systemAnchorZ, &arrivalSystem)) {
            int planetIndex = NavigationPlanetIndexForSystem(&arrivalSystem);
            orbitEstablished = EstablishNavigationOrbit(
                player, &arrivalSystem, planetIndex, targetCenter,
                targetVelocity, safeDistance, &hasSolidSurface);
        }
    }
    if (!orbitEstablished) {
        shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
        ClearOrbitState();
        player->velocity = targetVelocity;
    }
    shipRuntime.targetSpeed = 0.0f;
    shipRuntime.targetClosingSpeed = 0.0f;
    shipRuntime.targetBrakingDistance = 0.0f;
    shipRuntime.targetEtaSeconds = 0.0f;
    if (orbitEstablished) {
        GameNoticePost(hasSolidSurface
            ? TextFormat("Orbit established around %s. Press E to land.",
                         targetName)
            : TextFormat(
                "Orbit established around %s. No solid surface available.",
                targetName));
    } else {
        GameNoticePost(TextFormat(
            "Matched %s approach velocity.", targetName));
    }
    return orbitEstablished;
}

static bool ShipUpdateGuidedDrive(ActorBody *player, float dt,
                                  Vector3 *forward)
{
    Vector3 targetCenter;
    Vector3 targetVelocity;
    float safeDistance = 0.0f;
    ShipDriveMode guidanceMode = shipRuntime.driveMode;
    bool highSpeedTransit = ShipDriveIsWarpTransit();
    if (!ResolveNavigationTarget(guidanceMode, &targetCenter,
                                 &targetVelocity, &safeDistance)) {
        ClearNavigationTarget();
        if (highSpeedTransit) player->velocity = Vector3Zero();
        GameNoticePost("Navigation target is no longer available.");
        return false;
    }

    float maxSpeed;
    float acceleration;
    float deceleration;
    ShipGuidanceLimits(guidanceMode, &maxSpeed, &acceleration,
                       &deceleration);
    ShipFlightGuidanceInput guidanceInput = {
        .position = player->position,
        .velocity = player->velocity,
        .targetPosition = targetCenter,
        .targetVelocity = targetVelocity,
        .safeDistance = safeDistance,
        .arrivalTolerance = NavigationArrivalTolerance(safeDistance),
        .maxSpeed = maxSpeed,
        .acceleration = acceleration,
        .deceleration = deceleration,
        .dt = dt
    };
    ShipFlightGuidance guidance;
    if (!ShipFlightGuideToTarget(&guidanceInput, &guidance)) {
        ClearNavigationTarget();
        if (highSpeedTransit) player->velocity = Vector3Zero();
        GameNoticePost("Navigation guidance failed.");
        return false;
    }

    shipRuntime.targetSpeed = guidance.desiredSpeed;
    shipRuntime.targetClosingSpeed = guidance.closingSpeed;
    shipRuntime.targetBrakingDistance = guidance.brakingDistance;
    shipRuntime.targetEtaSeconds = guidance.etaSeconds;
    player->velocity = guidance.velocity;
    if (Vector3LengthSqr(guidance.direction) > 0.0f) {
        *forward = guidance.direction;
        player->yaw = atan2f(forward->x, forward->z);
        player->pitch = asinf(Clamp(forward->y, -1.0f, 1.0f));
    }
    return guidance.arrived && ShipCompleteGuidance(
        player, guidanceMode, targetCenter, targetVelocity, safeDistance);
}

static void ShipUpdateManualCruiseDrive(
    ActorBody *player, float dt, const ShipFrameState *frame)
{
    Vector3 relative = Vector3Subtract(
        player->velocity, frame->environment.referenceVelocity);
    Vector3 desired = Vector3Scale(frame->forward, shipRuntime.cruiseSetSpeed);
    if (frame->translationInput) {
        desired = Vector3Add(
            desired, Vector3Scale(frame->acceleration, 4.0f));
    }
    relative = ShipFlightApproachVelocity(
        relative, desired, SHIP_CRUISE_ACCEL, SHIP_CRUISE_DECEL, dt);
    player->velocity = Vector3Add(
        frame->environment.referenceVelocity, relative);
    shipRuntime.targetSpeed = fabsf(shipRuntime.cruiseSetSpeed);
    shipRuntime.targetClosingSpeed = 0.0f;
    shipRuntime.targetBrakingDistance = Vector3LengthSqr(relative) /
                            (2.0f * SHIP_CRUISE_DECEL);
    shipRuntime.targetEtaSeconds = 0.0f;
}

static void ShipUpdateManeuverDrive(ActorBody *player, float dt,
                                    const ShipFrameState *frame)
{
    float thrust = frame->surfaceActive ? SHIP_SURFACE_THRUST :
                                          SHIP_SPACE_MANEUVER_THRUST;
    player->velocity = Vector3Add(
        player->velocity, Vector3Scale(frame->acceleration, thrust * dt));
    if (!frame->surfaceActive) {
        player->velocity = ShipFlightClampRelativeVelocity(
            player->velocity, frame->environment.referenceVelocity,
            SHIP_SPACE_MANEUVER_MAX_SPEED);
    }
    if (shipRuntime.flightAssist && !frame->translationInput) {
        Vector3 relative = Vector3Subtract(
            player->velocity, frame->environment.referenceVelocity);
        relative = SpacePhysicsBrakeVelocity(
            relative, frame->surfaceActive ? SHIP_SURFACE_ASSIST_DECEL :
                                             SHIP_SPACE_ASSIST_DECEL,
            dt);
        player->velocity = Vector3Add(
            frame->environment.referenceVelocity, relative);
    }
    shipRuntime.targetSpeed = 0.0f;
    shipRuntime.targetClosingSpeed = 0.0f;
    shipRuntime.targetBrakingDistance = 0.0f;
    shipRuntime.targetEtaSeconds = 0.0f;
}

static bool ShipUpdateDriveForFrame(ActorBody *player, float dt,
                                    ShipFrameState *frame)
{
    if (dt <= 0.0f) return false;
    if (ShipDriveIsGuided()) {
        return ShipUpdateGuidedDrive(player, dt, &frame->forward);
    }
    if (shipRuntime.driveMode == SHIP_DRIVE_ORBIT) {
        if (UpdateNavigationOrbit(player, dt)) return true;
        ClearNavigationTarget();
        GameNoticePost(
            "Orbit control lost its target. Manual maneuvering active.");
        return false;
    }
    if (shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE) {
        ShipUpdateManualCruiseDrive(player, dt, frame);
        return false;
    }
    ShipUpdateManeuverDrive(player, dt, frame);
    return false;
}

static float ShipApplyFrameAtmosphere(ActorBody *player, float dt,
                                      const ShipFrameState *frame)
{
    float density = ShipAtmosphereDensityAt(player->position);
    if (dt > 0.0f && density > 0.0f && !ShipDriveIsWarpTransit()) {
        float drag = expf(-SHIP_ATMOSPHERE_DRAG * density * dt);
        player->velocity = Vector3Scale(player->velocity, drag);
    }
    shipRuntime.relativeSpeed = Vector3Length(Vector3Subtract(
        player->velocity, frame->environment.referenceVelocity));
    return density;
}


void ShipUpdate(ActorBody *player, float dt)
{
    ShipUpdateWithInput(player, dt, NULL);
}

void ShipUpdateWithInput(ActorBody *player, float dt,
                         const ShipControlInput *input)
{
    if (!player) return;
    if (!isfinite(dt) || dt <= 0.0f) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;

    ShipFrameState frame = ShipPrepareFrameState(player, input);
    bool planetary=WorldFlightActive();
    if (planetary && shipRuntime.driveMode==SHIP_DRIVE_MANUAL_CRUISE) {
        ShipAdjustSurfaceCruise(player,frame.control.forward,dt);
    } else ShipUpdateManualCruiseSetSpeed(&frame, dt);
    bool propulsionRequested = frame.translationInput ||
        (shipRuntime.driveMode == SHIP_DRIVE_MANUAL_CRUISE &&
         fabsf(shipRuntime.cruiseSetSpeed) > 0.001f) ||
        ShipDriveIsGuided();
    if (!ShipConsumeFrameFuel(player, dt, propulsionRequested && !shipRuntime.braking)) {
        if (planetary) ShipBrake();
        frame.translationInput = false;
        frame.acceleration = Vector3Zero();
    }

    if (planetary) {
        float density=ShipAtmosphereDensityAt(player->position);
        ShipFlySurface(player,dt,density,frame.forward,frame.acceleration,
                       frame.control.strafe,frame.control.vertical);
        if (ShipLandingAssistActive()) {
            float progress=1-(player->position.y-shipRuntime.autopilot.padHeight)/5;
            ShipUpdateLandingEffects(player,dt,progress);
        } else {
            ShipUpdateFrameEffects(player,dt,true,false,frame.control.forward,
                                   frame.control.vertical,density);
        }
        return;
    }
    ShipApplyFrameGravity(player, dt, &frame);
    bool positionControlledByDrive =
        ShipUpdateDriveForFrame(player, dt, &frame);
    float atmosphereDensity =
        ShipApplyFrameAtmosphere(player, dt, &frame);
    ShipMoveForFrame(player, dt, positionControlledByDrive);
    ShipCorrectPlanetCollision(player);
    ShipUpdateFrameEffects(
        player, dt, frame.surfaceActive, frame.automaticDrive,
        frame.control.forward, frame.control.vertical, atmosphereDensity);
}

void ShipUpdateLandingEffects(const ActorBody *player, float dt,
                              float descentProgress)
{
    if (!player || !shipRuntime.driving || !isfinite(dt) || dt <= 0.0f) return;
    float progress = Clamp(descentProgress, 0.0f, 1.0f);
    float demand = 0.32f + progress * 0.26f;
    ShipVisualUpdateMainExhaust(player, dt, SHIP_DRIVE_MANEUVER, demand,
                                ShipAtmosphereDensityAt(player->position));
    if (WorldIsSurfaceActive() && progress > 0.55f) {
        ShipGroundEffectsEmit(player, dt,
                              (progress - 0.55f) / 0.45f, false);
    }
}

void ShipEmitTouchdownDust(const ActorBody *player)
{
    if (!player) return;
    ShipGroundEffectsEmit(player, 0.0f, 1.0f, true);
}

static bool FindShipPlacement(int *outX, int *outY, int *outZ,
                              ShipDirection direction, const ActorBody *player)
{
    int centerX = (int)floorf(player->position.x);
    int centerZ = (int)floorf(player->position.z);
    int baseY = (int)floorf(player->position.y);
    WorldBlockRegion region = WorldBlockRegionAt(baseY);

    for (int radius = 0; radius <= 8; radius++) {
        for (int dx = -radius; dx <= radius; dx++) {
            for (int dz = -radius; dz <= radius; dz++) {
                if (radius > 0 && abs(dx) != radius && abs(dz) != radius) continue;
                int coreX = centerX + dx - 1;
                int coreZ = centerZ + dz - 1;
                int minY = region == WORLD_BLOCK_REGION_SURFACE ? baseY - 24 : baseY - 1;
                int maxY = baseY + 3;
                int verticalRange = maxY - minY;
                for (int offset = 0; offset <= verticalRange; offset++) {
                    int candidates[2] = { baseY + offset, baseY - offset };
                    int candidateCount = offset == 0 ? 1 : 2;
                    for (int candidate = 0; candidate < candidateCount; candidate++) {
                        int y = candidates[candidate];
                        if (y < minY || y > maxY ||
                            !ShipCanPlaceParked(coreX, y, coreZ, direction,
                                                player)) continue;
                        *outX = coreX;
                        *outY = y;
                        *outZ = coreZ;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

static bool ShipPlaceAfterExit(ActorBody *player)
{
    int sx = 0;
    int sy = 0;
    int sz = 0;
    if (!player) return false;
    ShipDirection direction = ShipDirectionFromYaw(player->yaw);
    if (WorldFlightActive()) {
        if (!ShipDockSurface(player)) return false;
    } else if (!FindShipPlacement(&sx, &sy, &sz, direction, player) ||
        !ShipPlaceParked(sx, sy, sz, direction, false)) {
        GameNoticePost("Cannot exit: spaceship needs a clear 4x4 area.");
        return false;
    }
    shipRuntime.driving = false;
    ShipChangeFlightFrame();
    player->floating = WorldIsSpaceActive();
    if (!WorldFlightActive()) player->onGround = false;
    ClearNavigationTarget();
    ShipResetVisualEffects();
    return true;
}

bool ShipExit(ActorBody *player)
{
    if (!shipRuntime.driving) return true;
    if (ShipLandingAssistActive()) {
        GameNoticePost("Wait for touchdown or cancel landing with U.");
        return false;
    }
    return ShipPlaceAfterExit(player);
}

bool ShipForceExit(ActorBody *player)
{
    if (!shipRuntime.driving) return true;
    return ShipPlaceAfterExit(player);
}
