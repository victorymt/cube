#include "app/game_debug_gate.h"
#include "app/game_internal.h"
#include "app/game_landing.h"
#include "gameplay/ship.h"
#include "gameplay/map_markers.h"
#include "world/world_surface_snapshot.h"
#include "gameplay/ship_docking.h"
#include "gameplay/ship_approach.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/ship_navigation.h"
#include "gameplay/ship_save.h"
#include "world/flight_motion.h"
#include "gameplay/player_types.h"
#include "space/space.h"
#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define TEST_WORLD_SIZE 16
#define TEST_WORLD_OFFSET 8

static BlockType testWorld[TEST_WORLD_SIZE][WORLD_HEIGHT][TEST_WORLD_SIZE];
static int undoBeginCalls;
static int undoEndCalls;
static SolarSystemDef testWarpSystem;
static bool testWarpSolidSurfaces[MAX_SOLAR_PLANETS];
static bool testWorldSpaceActive;
static WorldDimension testWorldDimension = WORLD_DIMENSION_HOME;
static float testLastExhaustDemand;
static float testLastAtmosphereDensity;
static int testGroundEffectCalls;
static int testTouchdownBursts;

static void ResetTestWorld(void)
{
    memset(testWorld, 0, sizeof(testWorld));
    undoBeginCalls = 0;
    undoEndCalls = 0;
    testWorldSpaceActive = false;
    testWorldDimension = WORLD_DIMENSION_HOME;
    testLastExhaustDemand = 0.0f;
    testGroundEffectCalls = 0;
}

bool PlanetWorldIsActive(void) { return false; }
bool HomeWorldSurfaceIsActive(void) { return true; }
static ChunkRenderCoverageStats coverage = { .frameSequence = 1, .farPublished = 12 };
TerrainMode WorldTerrainMode(void) { return TERRAIN_VARIED; }
ChunkRenderCoverageStats ChunksGetRenderCoverageStats(void) { return coverage; }
static bool surfaceFlight;
static LandedHull savedDock;
const LandedHull *WorldStoredHull(void) { return savedDock.size.radius ? &savedDock : NULL; }
const LandedHull *WorldLandedHull(void) { return surfaceFlight ? WorldStoredHull() : NULL; }
void WorldInstallLandedHull(const LandedHull *hull) { savedDock=hull ? *hull : (LandedHull){0}; }
bool ShipDockedTarget(Vector3 observer, ShipLocatorTarget *out)
{ (void)observer; (void)out; return false; }
bool ShipTakeDocked(ActorBody *pilot) { (void)pilot; assert(false); return false; }
static FlightContact simulatedContact=FLIGHT_CLEAR;
static float padTop;
static float touchdownSpeed;
static FlightPad padState;
ShipApproach ShipScanApproach(const ActorBody *pilot)
{
    float gap = pilot->position.y - padTop;
    return (ShipApproach){
        .active=surfaceFlight, .clearance=gap,
        .pad=padState, .below=gap > SHIP_SCAN_METRES ? FLIGHT_CLEAR : FLIGHT_SOLID,
        .drift=hypotf(pilot->velocity.x, pilot->velocity.z), .descent=-pilot->velocity.y,
        .landing=gap <= SHIP_DOCK_DROP ? SHIP_LANDING_READY : SHIP_LANDING_OUT_OF_RANGE
    };
}
static SurfaceContractSample testTerrain;
static int courseSamples;
static bool testSphericalTravel;
static Vector2 mouseDelta;
WorldSurfaceContext WorldCurrentSurfaceContext(void)
{
    return (WorldSurfaceContext){.active=surfaceFlight, .kind=WORLD_SURFACE_HOME};
}
const SurfaceContract *WorldCurrentSurfaceContract(void) { return NULL; }
bool SurfaceContractSampleAt(const SurfaceContract *contract, SurfaceAddress cell,
                             SurfaceContractSample *out)
{
    (void)contract;
    assert(SurfaceAddressIsValid(cell));
    ++courseSamples;
    *out = testTerrain;
    return testTerrain.openSkyRadial != 0;
}

// Exercise pole and seam crossing with the world's actual pose integrator.
static void TravelOnSphere(ActorBody *body, Vector3 delta)
{
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(
        (double)body->position.x + body->surfaceRemainder.x,
        (double)body->position.z + body->surfaceRemainder.z);
    SurfacePose pose;
    double height = (double)body->position.y + body->surfaceRemainder.y;
    assert(SurfacePoseFromGeographic(0, from.longitude, from.latitude, height, 0, 0, &pose));
    assert(SurfacePoseDisplace(&pose, delta.x, delta.z, delta.y, &pose));
    assert(SurfacePoseToMap(&pose, 0, 0, &body->position, &body->surfaceRemainder));
    SurfaceMapProjection to = SurfaceProjectMapCoordinates(
        (double)body->position.x + body->surfaceRemainder.x,
        (double)body->position.z + body->surfaceRemainder.z);
    SurfacePose north;
    SurfaceBasis axes;
    assert(SurfacePoseFromGeographic(0, to.longitude, to.latitude, height, 0, 0, &north));
    assert(SurfacePoseBasis(&north, &axes));
    double angle = atan2(SurfaceVectorDot(pose.heading, axes.right),
                         SurfaceVectorDot(pose.heading, axes.forward));
    body->yaw += angle;
    body->velocity = Vector3RotateByAxisAngle(body->velocity, (Vector3){0,1,0}, angle);
}
bool WorldIsSurfaceActive(void) { return surfaceFlight; }
bool WorldFlightActive(void) { return surfaceFlight; }
FlightContact WorldFlightTravel(ActorBody *body, const ActorCollider *hull, Vector3 delta,
                                double *travelled)
{
    assert(surfaceFlight && hull->radius>=2 && hull->height>=1.75f);
    if (simulatedContact==FLIGHT_CLEAR) {
        if (padTop && delta.y < 0 && body->position.y + delta.y <= padTop) {
            *travelled = body->position.y - padTop;
            touchdownSpeed = -body->velocity.y;
            body->position.y = padTop;
            return FLIGHT_SOLID;
        }
        if (testSphericalTravel) TravelOnSphere(body, delta);
        else body->position=Vector3Add(body->position,delta);
        *travelled=Vector3Length(delta);
    } else *travelled=0;
    return simulatedContact;
}
WorldDimension WorldCurrentDimension(void) { return testWorldDimension; }
bool WorldIsSpaceActive(void) { return testWorldSpaceActive; }
WorldBlockRegion WorldBlockRegionAt(int y)
{
    if (y >= SPACE_LAYER_Y && y < SPACE_LAYER_TOP) return WORLD_BLOCK_REGION_SPACE;
    if (y >= NETHER_LAYER_Y && y < NETHER_LAYER_TOP) return WORLD_BLOCK_REGION_NETHER;
    if (y >= 0 && y < WORLD_HEIGHT) return WORLD_BLOCK_REGION_SURFACE;
    return WORLD_BLOCK_REGION_NONE;
}
uint32_t WorldCurrentSurfaceId(void) { return 0u; }
int SpaceOriginX(void) { return 0; }
int SpaceOriginZ(void) { return 0; }
const char *PlanetWorldName(void) { return "Test Planet"; }

float HomeWorldSpaceFade(Vector3 position)
{
    (void)position;
    return 0.0f;
}

float PlanetWorldAtmosphereFade(Vector3 position)
{
    (void)position;
    return 0.0f;
}

const PlanetProfile *PlanetWorldProfile(void)
{
    return NULL;
}

BlockType GetBlockAt(int x, int y, int z)
{
    x += TEST_WORLD_OFFSET;
    z += TEST_WORLD_OFFSET;
    if (x < 0 || x >= TEST_WORLD_SIZE || y < 0 || y >= WORLD_HEIGHT ||
        z < 0 || z >= TEST_WORLD_SIZE) return BLOCK_AIR;
    return testWorld[x][y][z];
}

bool SetBlock(int x, int y, int z, BlockType type)
{
    x += TEST_WORLD_OFFSET;
    z += TEST_WORLD_OFFSET;
    if (x < 0 || x >= TEST_WORLD_SIZE || y < 0 || y >= WORLD_HEIGHT ||
        z < 0 || z >= TEST_WORLD_SIZE) return false;
    testWorld[x][y][z] = type;
    return true;
}

bool SetBlockNoUndo(int x, int y, int z, BlockType type)
{
    return SetBlock(x, y, z, type);
}

void WorldBeginUndoGroup(void) { undoBeginCalls++; }
void WorldEndUndoGroup(void) { undoEndCalls++; }
bool SpaceBlockReadyAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return true;
}

void GameNoticePost(const char *message)
{
    (void)message;
}

static int heldKey, pressedKey;
bool IsKeyDown(int key) { return key != KEY_NULL && key == heldKey; }
bool IsKeyPressed(int key) { return key != KEY_NULL && key == pressedKey; }
Vector2 GetMousePosition(void) { return (Vector2){0}; }
bool IsMouseButtonDown(int button) { (void)button; return false; }
float GetMouseWheelMove(void) { return 0; }
int GetCharPressed(void) { return 0; }
bool IsFileDropped(void) { return false; }
FilePathList LoadDroppedFiles(void) { return (FilePathList){0}; }
void UnloadDroppedFiles(FilePathList files) { (void)files; }
bool HomeWorldMapIsOpen(void) { return false; }
bool StarMapIsOpen(void) { return false; }
void EnableCursor(void) {}
void DisableCursor(void) {}
bool ShipDockSurface(ActorBody *pilot) { (void)pilot; return true; }
bool DebugControlReply(DebugControl *control, const char *format, ...)
{
    (void)control;
    (void)format;
    return true;
}
bool LandingTransitionBegin(LandingTransition *transition, Player *player)
{
    (void)transition;
    (void)player;
    return false;
}

Vector2 GetMouseDelta(void)
{
    return mouseDelta;
}

Vector3 ForwardFromAngles(float yaw, float pitch)
{
    return (Vector3){ sinf(yaw) * cosf(pitch), sinf(pitch),
                      cosf(yaw) * cosf(pitch) };
}

Vector3 RightFromYaw(float yaw)
{
    return (Vector3){ cosf(yaw), 0.0f, -sinf(yaw) };
}

void MovePlayer(Player *player, Vector3 delta)
{
    if (player) player->position = Vector3Add(player->position, delta);
}

bool PlanetSurfaceAt(Vector3 position, Vector3 *gravityDirection,
                     float *surfaceDistance, float *gravityScale)
{
    (void)position;
    if (gravityDirection) *gravityDirection = (Vector3){ 0 };
    if (surfaceDistance) *surfaceDistance = 0.0f;
    if (gravityScale) *gravityScale = 0.0f;
    return false;
}

bool SpaceGravityAt(Vector3 position, SpaceGravitySample *out)
{
    (void)position;
    if (out) *out = (SpaceGravitySample){ 0 };
    return false;
}

bool SpacePlanetNavigationPick(Vector3 origin, Vector3 direction,
                               SpaceBodyInfo *out)
{
    (void)origin;
    (void)direction;
    (void)out;
    return false;
}

bool FindNearestSystem(Vector3 position, float maxDistance,
                       SolarSystemDef *out, float *outDistance)
{
    (void)position;
    (void)maxDistance;
    (void)out;
    (void)outDistance;
    return false;
}

Vector3 SpacePhysicsBrakeVelocity(Vector3 velocity, float deceleration,
                                  float dt)
{
    (void)deceleration;
    (void)dt;
    return velocity;
}

void ShipResetVisualEffects(void) {}
float ShipVisualExhaustIntensity(void) { return 0.0f; }
void ShipVisualSetDebugExhaust(const ActorBody *player, float demand,
                               float atmosphereDensity)
{
    (void)player;
    (void)demand;
    (void)atmosphereDensity;
}
void ShipVisualUpdateMainExhaust(const ActorBody *player, float dt,
                                 ShipDriveMode mode, float demand,
                                 float atmosphereDensity)
{
    (void)player;
    (void)dt;
    (void)mode;
    testLastAtmosphereDensity = atmosphereDensity;
    testLastExhaustDemand = demand;
}
void ShipGroundEffectsReset(void) {}
void ShipGroundEffectsEmit(const ActorBody *player, float dt,
                           float intensity, bool touchdown)
{
    (void)player;
    (void)dt;
    (void)intensity;
    if (touchdown) ++testTouchdownBursts;
    testGroundEffectCalls++;
}

const char *TextFormat(const char *text, ...)
{
    static char buffer[256];
    va_list args;
    va_start(args, text);
    vsnprintf(buffer, sizeof(buffer), text, args);
    va_end(args);
    return buffer;
}

bool StarSystemAt(int ax, int az, SolarSystemDef *out)
{
    if (!out || ax != testWarpSystem.anchorX ||
        az != testWarpSystem.anchorZ) return false;
    *out = testWarpSystem;
    return true;
}

PlanetProfile SolarPlanetProfile(const SolarSystemDef *system, int index)
{
    if (!system || index < 0 || index >= system->planetCount) {
        return (PlanetProfile){ 0 };
    }
    return (PlanetProfile){
        .physicalRadiusKm = system->planets[index].physicalRadiusKm,
        .massKg = 1.0,
        .hasSolidSurface = testWarpSolidSurfaces[index]
    };
}

double SpaceSimulationTime(void) { return 0.0; }
double SpaceUnitsGravitationalParameterGame(double massKg)
{
    return massKg > 0.0 ? 4.0 : 0.0;
}
double SpaceUnitsKilometersToGameDistance(double kilometers)
{
    return kilometers;
}

int SpaceSatellitesNear(Vector3 position, float maxDistance,
                        SpaceSatelliteInfo *out, int maxCount)
{
    (void)position;
    (void)maxDistance;
    (void)out;
    (void)maxCount;
    return 0;
}

bool SolarSystemPlanetStateAtTime(const SolarSystemDef *system, int index,
                                  double simulationTime,
                                  SolarPlanetOrbitalState *out)
{
    (void)simulationTime;
    if (!system || !out || index < 0 || index >= system->planetCount) {
        return false;
    }
    *out = (SolarPlanetOrbitalState){
        .center = { 100.0f + index * 100.0f, 0.0f, 0.0f },
        .velocity = { 0.0f, 0.0f, 0.0f }
    };
    return true;
}

float SolarSystemParkingRadiusGame(const SolarSystemDef *system)
{
    (void)system;
    return 10.0f;
}

float SolarSystemPlanetEncounterRadiusGame(const SolarSystemDef *system,
                                           int index)
{
    (void)system;
    (void)index;
    return 16.0f;
}

float SolarSystemPlanetSupercruiseExitRadiusGame(
    const SolarSystemDef *system, int index)
{
    (void)system;
    (void)index;
    return 6.0f;
}

float SolarSystemPlanetParkingRadiusGame(const SolarSystemDef *system,
                                         int index)
{
    (void)system;
    (void)index;
    return 2.0f;
}

static FILE *FuelStateFile(float value)
{
    FILE *file = tmpfile();
    assert(file);
    assert(fwrite(&value, sizeof(value), 1, file) == 1);
    assert(fwrite("FLIGHT01",8,1,file)==1);
    unsigned char idle[21]={0};
    assert(fwrite(idle,sizeof(idle),1,file)==1);
    rewind(file);
    return file;
}

static void TestFuelConsumptionContract(void)
{
    ShipReset();
    assert(ShipGetFuel() == SHIP_MAX_FUEL);
    assert(ShipConsumeFuel(25.0f));
    assert(ShipGetFuel() == 75.0f);

    assert(!ShipConsumeFuel(NAN));
    assert(!ShipConsumeFuel(INFINITY));
    assert(!ShipConsumeFuel(-1.0f));
    assert(ShipGetFuel() == 75.0f);
    assert(ShipConsumeFuel(0.0f));
    assert(ShipGetFuel() == 75.0f);

    assert(!ShipConsumeFuel(80.0f));
    assert(ShipGetFuel() == 0.0f);
    assert(!ShipConsumeFuel(0.01f));
    assert(ShipRefuel());
    assert(ShipGetFuel() == SHIP_MAX_FUEL);
}

static void TestScriptedFlightUpdateContract(void)
{
    ResetTestWorld();
    SetBlock(0, 4, 0, BLOCK_SPACESHIP);
    ActorBody player = { 0 };
    ShipReset();
    assert(ShipTryEnter(0, 4, 0, &player));

    ShipControlInput input = { .forward = 2.0f, .strafe = 0.0f,
                               .vertical = 0.0f };
    float beforeFuel = ShipGetFuel();
    Vector3 before = player.position;
    ShipUpdateWithInput(&player, 0.1f, &input);
    assert(player.position.z > before.z);
    assert(player.velocity.z > 0.0f);
    assert(ShipGetFuel() < beforeFuel);
    assert(fabsf(testLastExhaustDemand - 0.65f) < 0.0001f);
    assert(testGroundEffectCalls == 0);

    before = player.position;
    beforeFuel = ShipGetFuel();
    ShipUpdateWithInput(&player, 0.0f, &input);
    assert(player.position.x == before.x && player.position.y == before.y &&
           player.position.z == before.z);
    assert(ShipGetFuel() == beforeFuel);

    assert(!ShipConsumeFuel(SHIP_MAX_FUEL));
    assert(ShipGetFuel() == 0.0f);
    player.velocity = Vector3Zero();
    ShipUpdateWithInput(&player, 0.1f, &input);
    assert(player.velocity.x == 0.0f && player.velocity.y == 0.0f &&
           player.velocity.z == 0.0f);
    assert(testLastExhaustDemand == 0.0f);
    ShipReset();
}

static void TestLoadIsAtomicAndResetsRuntimeState(void)
{
    ActorBody player = { 0 };
    ResetTestWorld();
    SetBlock(1, 2, 3, BLOCK_SPACESHIP);
    ShipReset();
    assert(ShipTryEnter(1, 2, 3, &player));
    ShipToggleCruise();
    assert(ShipIsDriving());
    assert(ShipIsCruising());
    assert(ShipGetDriveMode() == SHIP_DRIVE_MANUAL_CRUISE);
    assert(strcmp(ShipDriveModeName(), "MANUAL CRUISE") == 0);
    assert(ShipInterstellarWarpVisualIntensity() == 0.0f);
    assert(ShipDriveTunnelIntensity() == 0.0f);
    assert(!ShipLocatorHasTarget());
    assert(ShipConsumeFuel(12.0f));
    float beforeInvalidLoad = ShipGetFuel();

    FILE *invalid = FuelStateFile(NAN);
    assert(!ShipLoadState(invalid));
    fclose(invalid);
    assert(ShipGetFuel() == beforeInvalidLoad);
    assert(ShipIsDriving());
    assert(ShipIsCruising());

    FILE *valid = FuelStateFile(31.5f);
    assert(ShipLoadState(valid));
    fclose(valid);
    assert(ShipGetFuel() == 31.5f);
    assert(!ShipIsDriving());
    assert(!ShipIsCruising());
    assert(!ShipIsOrbiting());
    assert(!ShipIsApproaching());
    assert(!ShipIsSupercruising());
    assert(!ShipIsInterstellarWarping());
    assert(!ShipIsHighSpeedTransit());
    assert(ShipGetDriveMode() == SHIP_DRIVE_MANEUVER);
    assert(ShipRelativeSpeed() == 0.0f);
    assert(ShipTargetSpeed() == 0.0f);
    assert(ShipInterstellarWarpVisualIntensity() == 0.0f);
    assert(ShipDriveTunnelIntensity() == 0.0f);
    assert(!ShipFlightAssistEnabled());
    assert(!ShipHasGravityPrimary());
    assert(!ShipHasNavigationTarget());
}

static void TestParkedShipLayoutAndInteraction(void)
{
    ResetTestWorld();
    ActorBody distantPlayer = { .position = { 7.0f, 20.0f, 7.0f } };
    for (int direction = SHIP_DIRECTION_NORTH;
         direction <= SHIP_DIRECTION_WEST; direction++) {
        assert(ShipCanPlaceParked(0, 4, 0, (ShipDirection)direction,
                                  &distantPlayer));
        assert(ShipPlaceParked(0, 4, 0, (ShipDirection)direction, true));
        assert(GetBlockAt(0, 4, 0) ==
               ShipCoreBlockForDirection((ShipDirection)direction));
        assert(undoBeginCalls == direction * 2 + 1);
        assert(undoEndCalls == direction * 2 + 1);

        int occupied = 0;
        for (int y = 4; y < 4 + SHIP_FOOTPRINT_HEIGHT; y++) {
            for (int x = -1; x <= 2; x++) {
                for (int z = -1; z <= 2; z++) {
                    ParkedShip resolved = { 0 };
                    assert(ShipResolveParkedAt(x, y, z, &resolved));
                    assert(resolved.coreX == 0 && resolved.coreY == 4 &&
                           resolved.coreZ == 0 && !resolved.legacy);
                    assert(resolved.direction == (ShipDirection)direction);
                    if (GetBlockAt(x, y, z) == BLOCK_SPACESHIP_OCCUPIED) {
                        occupied++;
                    }
                }
            }
        }
        assert(occupied == SHIP_FOOTPRINT_SIZE * SHIP_FOOTPRINT_SIZE *
                           SHIP_FOOTPRINT_HEIGHT - 1);
        assert(ShipRemoveParkedAt(2, 5, 2, true));
        for (int y = 4; y < 4 + SHIP_FOOTPRINT_HEIGHT; y++) {
            for (int x = -1; x <= 2; x++) {
                for (int z = -1; z <= 2; z++) {
                    assert(GetBlockAt(x, y, z) == BLOCK_AIR);
                }
            }
        }
    }

    SetBlock(2, 5, 2, BLOCK_STONE);
    assert(!ShipCanPlaceParked(0, 4, 0, SHIP_DIRECTION_NORTH, NULL));
    assert(!ShipPlaceParked(0, 4, 0, SHIP_DIRECTION_NORTH, false));
    assert(GetBlockAt(2, 5, 2) == BLOCK_STONE);
    SetBlock(2, 5, 2, BLOCK_AIR);

    ActorBody overlappingPlayer = { .position = { 0.5f, 4.0f, 0.5f } };
    assert(!ShipCanPlaceParked(0, 4, 0, SHIP_DIRECTION_EAST,
                               &overlappingPlayer));
    assert(ShipPlaceParked(0, 4, 0, SHIP_DIRECTION_EAST, false));
    ActorBody pilot = { 0 };
    assert(ShipTryEnter(2, 5, 2, &pilot));
    assert(ShipIsDriving());
    assert(fabsf(pilot.position.x - 1.0f) < 0.001f);
    assert(fabsf(pilot.position.z - 1.0f) < 0.001f);
    assert(fabsf(pilot.yaw - PI * 0.5f) < 0.001f);
    for (int y = 4; y < 4 + SHIP_FOOTPRINT_HEIGHT; y++) {
        for (int x = -1; x <= 2; x++) {
            for (int z = -1; z <= 2; z++) {
                assert(GetBlockAt(x, y, z) == BLOCK_AIR);
            }
        }
    }
    ShipReset();

    SetBlock(4, 4, 4, BLOCK_SPACESHIP);
    ParkedShip legacy = { 0 };
    assert(ShipResolveParkedAt(4, 4, 4, &legacy));
    assert(legacy.legacy && legacy.coreX == 4 && legacy.coreZ == 4);
    assert(ShipRemoveParkedAt(4, 4, 4, false));
    assert(GetBlockAt(4, 4, 4) == BLOCK_AIR);
}

static void TestShipDirectionQuantization(void)
{
    assert(ShipDirectionFromYaw(0.0f) == SHIP_DIRECTION_NORTH);
    assert(ShipDirectionFromYaw(PI * 0.5f) == SHIP_DIRECTION_EAST);
    assert(ShipDirectionFromYaw(PI) == SHIP_DIRECTION_SOUTH);
    assert(ShipDirectionFromYaw(-PI * 0.5f) == SHIP_DIRECTION_WEST);
}

static void TestNavigationRouteSelection(void)
{
    assert(ShipNavigationSelectRoute(NULL) == SHIP_NAVIGATION_APPROACH);
    assert(fabsf(ShipNavigationSupercruiseExitMargin(2.0f, 40.0f) -
                  100.0f) < 0.001f);

    ShipNavigationRouteInput route = {
        .gap = 420.0f,
        .safeDistance = 2.0f,
        .approachSpeed = 40.0f,
        .interstellar = false
    };
    assert(ShipNavigationSelectRoute(&route) == SHIP_NAVIGATION_APPROACH);
    route.gap = 421.0f;
    assert(ShipNavigationSelectRoute(&route) == SHIP_NAVIGATION_SUPERCRUISE);
    route.gap = 1.0f;
    route.interstellar = true;
    assert(ShipNavigationSelectRoute(&route) ==
           SHIP_NAVIGATION_INTERSTELLAR_WARP);
    route.interstellar = false;
    route.gap = NAN;
    assert(ShipNavigationSelectRoute(&route) == SHIP_NAVIGATION_APPROACH);
}

static void TestSystemWarpTargetsPreferredPlanet(void)
{
    ResetTestWorld();
    memset(&testWarpSystem, 0, sizeof(testWarpSystem));
    memset(testWarpSolidSurfaces, 0, sizeof(testWarpSolidSurfaces));
    testWarpSystem.anchorX = 7;
    testWarpSystem.anchorZ = 9;
    testWarpSystem.center = (Vector3){ 500.0f, 0.0f, 0.0f };
    snprintf(testWarpSystem.name, sizeof(testWarpSystem.name), "Test System");
    testWarpSystem.planetCount = 3;
    testWarpSystem.planets[0].physicalRadiusKm = 6000.0;
    testWarpSystem.planets[1].physicalRadiusKm = 70000.0;
    testWarpSystem.planets[2].physicalRadiusKm = 7000.0;
    snprintf(testWarpSystem.planets[0].name,
             sizeof(testWarpSystem.planets[0].name), "Rock");
    snprintf(testWarpSystem.planets[1].name,
             sizeof(testWarpSystem.planets[1].name), "Gas");
    snprintf(testWarpSystem.planets[2].name,
             sizeof(testWarpSystem.planets[2].name), "Terra");
    testWarpSolidSurfaces[0] = true;
    testWarpSolidSurfaces[2] = true;

    ActorBody player = { 0 };
    ShipReset();
    SetBlock(0, 4, 0, BLOCK_SPACESHIP);
    assert(ShipTryEnter(0, 4, 0, &player));
    assert(ShipBeginSystemWarp(&player, 7, 9));
    assert(ShipGetDriveMode() == SHIP_DRIVE_INTERSTELLAR_WARP);
    assert(ShipIsInterstellarWarping());
    assert(ShipIsHighSpeedTransit());
    assert(!ShipNavigationTargetIsSystem());
    assert(strcmp(ShipNavigationTargetName(), "Terra") == 0);
    assert(ShipInterstellarWarpVisualIntensity() > 0.0f);
    assert(ShipDriveTunnelIntensity() > 0.0f);

    ShipToggleNavigation(&player);
    assert(ShipGetDriveMode() == SHIP_DRIVE_MANEUVER);
    assert(!ShipIsInterstellarWarping());
    assert(ShipHasNavigationTarget());
    assert(ShipDriveTunnelIntensity() == 0.0f);
    ShipToggleNavigation(&player);
    assert(ShipGetDriveMode() == SHIP_DRIVE_INTERSTELLAR_WARP);
    assert(ShipIsInterstellarWarping());

    ShipToggleNavigation(&player);
    player.position = (Vector3){ 302.0f, 0.0f, 0.0f };
    ShipToggleNavigation(&player);
    assert(ShipIsOrbiting());
    assert(ShipGetDriveMode() == SHIP_DRIVE_ORBIT);
    assert(strcmp(ShipDriveModeName(), "ORBIT") == 0);
    assert(fabsf(player.position.x - 302.0f) < 0.0001f);
    assert(fabsf(player.position.y) < 0.0001f);
    assert(fabsf(player.position.z) < 0.0001f);
    ShipToggleNavigation(&player);
    assert(ShipGetDriveMode() == SHIP_DRIVE_MANEUVER);
    assert(!ShipIsOrbiting());
    assert(!ShipHasNavigationTarget());

    ShipReset();
    SetBlock(0, 4, 0, BLOCK_SPACESHIP);
    assert(ShipTryEnter(0, 4, 0, &player));
    memset(testWarpSolidSurfaces, 0, sizeof(testWarpSolidSurfaces));
    assert(ShipBeginSystemWarp(&player, 7, 9));
    assert(!ShipNavigationTargetIsSystem());
    assert(strcmp(ShipNavigationTargetName(), "Gas") == 0);

    ShipReset();
    SetBlock(0, 4, 0, BLOCK_SPACESHIP);
    assert(ShipTryEnter(0, 4, 0, &player));
    testWarpSystem.planetCount = 0;
    assert(ShipBeginSystemWarp(&player, 7, 9));
    assert(ShipNavigationTargetIsSystem());
    assert(strcmp(ShipNavigationTargetName(), "Test System") == 0);
    ShipReset();
}

static void TestFlightReadDefersInstallation(void)
{
    ShipReset();
    surfaceFlight = true;
    padTop = 3514;
    padState = FLIGHT_PAD_READY;
    ActorBody pilot = {.position={50,3544,33}};
    assert(ShipBeginDebugFlight(&pilot));
    assert(ShipSetDebugLoadout(&pilot,true));
    assert(ShipSetLandingAssist(&pilot,true));
    ShipUpdateWithInput(&pilot,.1f,&(ShipControlInput){0});
    float speed = ShipRelativeSpeed();
    assert(speed > 0 && pilot.velocity.y < 0);

    // The checkpoint is a normal save, so it requests braking on a real
    // load. Merely parsing it after a late failure must not apply that brake.
    FILE *file = tmpfile();
    assert(file && ShipSaveState(file));
    rewind(file);
    ShipSaveRecord record;
    assert(ShipReadState(file,&record) && fgetc(file) == EOF);
    fclose(file);
    assert(ShipLandingAssistActive() && !ShipSurfaceBraking());
    assert(ShipCurrentSurfaceDrive() == &ShipLadenDrive && ShipRelativeSpeed() == speed);
    ShipUpdateWithInput(&pilot,.1f,&(ShipControlInput){0});
    assert(ShipLandingAssistActive() && ShipRelativeSpeed() > speed);

    ShipInstallState(&record);
    assert(ShipSurfaceBraking() && !ShipAutomaticFlight());
    assert(ShipCurrentSurfaceDrive() == &ShipExplorerDrive);
    ShipReset();
    surfaceFlight = false;
}

static void TestFlightSaveRestoresShip(void)
{
    ShipReset();
    surfaceFlight=true;
    ActorBody pilot={0};
    assert(ShipBeginDebugFlight(&pilot));
    assert(ShipSetSurfaceCruise(125));
    ShipUpdateWithInput(&pilot,1.0f/60,&(ShipControlInput){0});
    float distance=ShipSurfaceDistance();
    FILE *flight=tmpfile();
    assert(flight && ShipSaveState(flight));
    rewind(flight);
    ShipReset();
    assert(ShipLoadState(flight));
    assert(ShipIsDriving() && ShipIsCruising() && ShipTargetSpeed()==125);
    assert(ShipSurfaceDistance()==distance && !ShipSurfaceBraking());
    fclose(flight);
    assert(ShipBrake());
    flight=tmpfile();
    assert(flight && ShipSaveState(flight));
    rewind(flight);
    ShipReset();
    assert(ShipLoadState(flight) && ShipSurfaceBraking() && !ShipIsCruising());
    fclose(flight);
    ShipReset();
    LandedHull dock={.yaw=-2.14f,.size={.radius=2.2f,.height=1.8f}};
    assert(SurfacePoseFromGeographic(0,-2.5,1.4,157.123,0,0,&dock.feet));
    WorldInstallLandedHull(&dock);
    surfaceFlight=false;
    FILE *file=tmpfile();
    assert(file && ShipSaveState(file));
    assert(ftell(file)==85);
    rewind(file);
    ShipReset();
    assert(ShipLoadState(file) && !ShipIsDriving() && !WorldLandedHull());
    surfaceFlight=true;
    const LandedHull *h=WorldLandedHull();
    assert(h && h->yaw==dock.yaw && h->feet.position.z==dock.feet.position.z);
    assert(SurfacePoseIsValid(&h->feet));
    rewind(file);
    unsigned char wire[85];
    assert(fread(wire,1,sizeof(wire),file)==sizeof(wire));
    fclose(file);
    for (size_t i=0; i<=sizeof(wire); ++i) {
        if (i==sizeof(wire)) wire[12]=255;
        file=tmpfile();
        assert(file && fwrite(wire,1,i,file)==i);
        rewind(file);
        assert(!ShipLoadState(file) && WorldLandedHull()->yaw==dock.yaw);
        fclose(file);
    }
    ShipReset();
    surfaceFlight=false;
}

static void TestStateFileValidation(void)
{
    ShipReset();
    assert(!ShipSaveState(NULL));

    FILE *out = tmpfile();
    assert(out);
    assert(ShipSaveState(out));
    assert(ftell(out) == 33);
    fclose(out);

    const float invalidValues[] = { -1.0f, SHIP_MAX_FUEL + 1.0f, INFINITY };
    for (unsigned index = 0; index < sizeof(invalidValues) / sizeof(invalidValues[0]);
         index++) {
        float before = ShipGetFuel();
        FILE *file = FuelStateFile(invalidValues[index]);
        assert(!ShipLoadState(file));
        fclose(file);
        assert(ShipGetFuel() == before);
    }
    assert(!ShipLoadState(NULL));
}

static void TestFlightAtmosphereFollowsAltitude(void)
{
    ResetTestWorld();
    SetBlock(0, 4, 0, BLOCK_SPACESHIP);
    ActorBody player = { 0 };
    ShipReset();
    assert(ShipTryEnter(0, 4, 0, &player));
    ShipControlInput input = { .forward = 1 };
    player.position.y = 20;
    ShipUpdateWithInput(&player, 0.001f, &input);
    float low = testLastAtmosphereDensity;
    player.position.y = 23080;
    ShipUpdateWithInput(&player, 0.001f, &input);
    float high = testLastAtmosphereDensity;
    assert(low > 0.7f && high < low * 0.1f && high > 0);
    player.position.y = 1000080;
    ShipUpdateWithInput(&player, 0.001f, &input);
    assert(testLastAtmosphereDensity == 0);
    ShipReset();
}

static void TestPlanetaryCruise(void)
{
    ResetTestWorld();
    ShipReset();
    surfaceFlight=true;
    ActorBody body={.position={0,1200,0}};
    ShipControlInput neutral={0};
    const float dt=1.0f/60;
    assert(!ShipSetSurfaceCruise(150));
    assert(ShipBeginDebugFlight(&body));
    assert(!ShipSetSurfaceCruise(NAN) && !ShipSetSurfaceCruise(3201));
    ShipUpdateWithInput(&body,dt,&(ShipControlInput){.forward=.1f});
    assert(body.velocity.z>0 && body.velocity.z<.06f);
    ShipToggleCruise();
    for (int i=0; i<500; ++i) ShipUpdateWithInput(&body,dt,&neutral);
    assert(fabs(ShipRelativeSpeed()-150)<.01 && ShipIsCruising());
    assert(ShipSurfaceDistance()>900 && ShipSurfaceDistance()<1100);
    float before=ShipSurfaceDistance(), prediction=ShipTargetBrakingDistance();
    assert(ShipBrake() && ShipSurfaceBraking());
    for (int i=0; i<300; ++i) ShipUpdateWithInput(&body,dt,&neutral);
    assert(!ShipSurfaceBraking() && ShipRelativeSpeed()==0 && !ShipIsCruising());
    assert(fabs(ShipSurfaceDistance()-before-prediction)<2);
    assert(ShipSetSurfaceCruise(3000));
    for (int i=0; i<420; ++i) ShipUpdateWithInput(&body,dt,&neutral);
    assert(fabs(ShipRelativeSpeed()-280)<.01);
    simulatedContact=FLIGHT_PENDING;
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(ShipRelativeSpeed()==0 && ShipWaitingForTerrain() && ShipIsCruising());
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(ShipSurfaceWaits()==1);
    simulatedContact=FLIGHT_CLEAR;
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(ShipRelativeSpeed()>0 && !ShipWaitingForTerrain());
    simulatedContact=FLIGHT_SOLID;
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(ShipRelativeSpeed()==0 && !ShipIsCruising() && ShipHullContact());
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(ShipHullContact() && ShipSurfaceContacts()==1);
    simulatedContact=FLIGHT_CLEAR;
    assert(ShipSetSurfaceCruise(0));
    Vector3 origin=body.position;
    for (int i=0; i<9600; ++i)
        ShipUpdateWithInput(&body,dt,&(ShipControlInput){.vertical=1});
    assert(body.position.z==origin.z && body.position.x==origin.x);
    assert(body.position.y>180000 && body.velocity.y>3000);
    prediction=ShipTargetBrakingDistance();
    before=ShipSurfaceDistance();
    assert(ShipBrake());
    for (int i=0; i<900; ++i) ShipUpdateWithInput(&body,dt,&neutral);
    assert(!ShipSurfaceBraking() && ShipRelativeSpeed()==0);
    assert(fabs(ShipSurfaceDistance()-before-prediction)<60);
    assert(!ShipHullContact() && ShipSurfaceContacts()==1 && ShipSurfaceWaits()==1);
    assert(ShipSetSurfaceCruise(0));
    for (int i=0; i<15000 && body.position.y>10000; ++i)
        ShipUpdateWithInput(&body,dt,&(ShipControlInput){.vertical=-1});
    assert(body.position.y<10000 && fabs(body.velocity.y+280)<.01);
    float fuel=ShipGetFuel();
    assert(fuel>0);
    ShipChangeFlightFrame();
    assert(ShipIsDriving() && !ShipIsCruising() && !ShipSurfaceBraking());
    assert(ShipTargetSpeed()==0 && ShipRelativeSpeed()==0 && ShipGetFuel()==fuel);
    assert(ShipSetSurfaceCruise(150));
    ShipConsumeFuel(SHIP_MAX_FUEL);
    ShipUpdateWithInput(&body,dt,&(ShipControlInput){.vertical=1});
    assert(body.velocity.y>-280 && ShipSurfaceBraking());
    for (int i=0; i<600; ++i) ShipUpdateWithInput(&body,dt,&neutral);
    ShipUpdateWithInput(&body,dt,&neutral);
    assert(!ShipIsCruising() && ShipRelativeSpeed()==0);
    surfaceFlight=false;
    ShipReset();
}

static void SelectWaypoint(float x, float z)
{
    uint32_t id;
    assert(MapMarkersCreate((MapMarkerSurface){WORLD_DIMENSION_HOME,0}, x, z,
                            "Gate", MAP_MARKER_AMBER, &id));
    assert(MapMarkersSetTarget(id));
}

// The window exposes the same key edges and mouse delta for the whole frame.
// Only the physics clock decides whether it contains zero, one or more steps.
static void FlightFrame(GameRuntime *game, int key, Vector2 look, int steps)
{
    pressedKey = heldKey == key ? KEY_NULL : key;
    heldKey = key;
    mouseDelta = look;
    InputSourceCaptureFrame(&game->inputSource, ++game->debugFrame);
    InputEventStateReset(&game->inputEvents);
    GameUpdateFlightInput(game, false);
    for (int i = 0; i < steps; ++i) {
        ActorBody pilot = PlayerActorBody(&game->player);
        ShipUpdate(&pilot, 1.f/60);
        PlayerApplyActorBody(&game->player, &pilot);
    }
}

static void TestFlightInputFrames(void)
{
    ResetTestWorld();
    surfaceFlight = true;
    padTop = 3514;
    padState = FLIGHT_PAD_READY;
    static GameRuntime game;
    const Vector2 still = {0};
    const int steps[] = {2, 0, 1, 3};
    for (size_t i = 0; i < sizeof(steps) / sizeof(*steps); ++i) {
        int count = steps[i];
        ShipReset();
        memset(&game, 0, sizeof(game));
        game.windowMode = GAME_WINDOW_HIDDEN;
        game.player.position = (Vector3){50,3544,33};
        assert(GameBeginDebugShip(&game));
        FlightFrame(&game, KEY_NULL, still, 0);
        FlightFrame(&game, KEY_U, still, 6);
        assert(ShipLandingAssistActive() && game.player.velocity.y < 0);
        FlightFrame(&game, KEY_X, still, count);
        if (count == 0) FlightFrame(&game, KEY_NULL, still, 1);
        assert(!ShipIsCruising() && !ShipAutomaticFlight() && ShipSurfaceBraking());
        FlightFrame(&game, KEY_NULL, still, 6);
        assert(ShipRelativeSpeed() == 0 && !ShipSurfaceBraking());

        bool assisted = ShipFlightAssistEnabled();
        FlightFrame(&game, KEY_F, (Vector2){12,-4}, count);
        FlightFrame(&game, KEY_F, still, 1);
        assert(ShipFlightAssistEnabled() != assisted);
        assert(fabsf(game.player.yaw + 12*MOUSE_SENSITIVITY) < 1e-6f);
        assert(fabsf(game.player.pitch - 4*MOUSE_SENSITIVITY) < 1e-6f);
        FlightFrame(&game, KEY_X, still, count);
        FlightFrame(&game, KEY_NULL, still, 12);
        assert(ShipIsCruising() && ShipTargetSpeed() == 150);
        FlightFrame(&game, KEY_LEFT_SHIFT, still, count);
        FlightFrame(&game, KEY_NULL, still, 1);
        assert(!ShipIsCruising() && ShipSurfaceBraking());
        FlightFrame(&game, KEY_NULL, still, 12);
        assert(ShipRelativeSpeed() == 0 && !ShipSurfaceBraking());
        FlightFrame(&game, KEY_W, still, 3);
        assert(ShipRelativeSpeed() > 1.45f && ShipRelativeSpeed() <= 1.501f);

        MapMarkersReset();
        SelectWaypoint(50, 1800);
        testTerrain.openSkyRadial = 220;
        FlightFrame(&game, KEY_G, still, 3);
        assert(ShipAutopilotActive());
        FlightFrame(&game, KEY_X, still, count);
        FlightFrame(&game, KEY_NULL, still, 1);
        assert(!ShipAutomaticFlight() && !ShipIsCruising());
        FlightFrame(&game, KEY_G, still, 3);
        assert(ShipAutopilotActive());
        float yaw = game.player.yaw;
        FlightFrame(&game, KEY_NULL, (Vector2){5,0}, count);
        FlightFrame(&game, KEY_W, still, 1);
        assert(!ShipAutomaticFlight() && !ShipIsCruising());
        assert(fabsf(game.player.yaw - yaw + 5*MOUSE_SENSITIVITY) < 1e-6f);
    }

    // Neither free cursor motion nor the recapture warp steers the ship.
    float yaw = game.player.yaw;
    FlightFrame(&game, KEY_TAB, still, 0);
    FlightFrame(&game, KEY_E, (Vector2){60,10}, 0);
    assert(game.cursorReleased && ShipIsDriving());
    FlightFrame(&game, KEY_TAB, (Vector2){200,20}, 0);
    assert(!game.cursorReleased && game.player.yaw == yaw);
    game.biologyAtlasOpen = true;
    FlightFrame(&game, KEY_E, still, 0);
    assert(ShipIsDriving());
    game.biologyAtlasOpen = false;
    game.debugControlEnabled = true;
    FlightFrame(&game, KEY_X, (Vector2){10,0}, 0);
    assert(!ShipIsCruising() && game.player.yaw == yaw);
    assert(InputSourceInjectKey(&game.inputSource, INPUT_KEY_X, true));
    assert(InputSourceInjectKey(&game.inputSource, INPUT_KEY_X, false));
    assert(InputSourceInjectPointer(&game.inputSource, (InputPoint){300,300}));
    FlightFrame(&game, KEY_NULL, still, 0);
    assert(ShipIsCruising() && game.player.yaw == yaw);
    heldKey = pressedKey = KEY_NULL;
    mouseDelta = still;
    testTerrain = (SurfaceContractSample){0};
    MapMarkersReset();
    padTop = 0;
    surfaceFlight = false;
    ShipReset();
}

static void TestFlightUiMomentum(void)
{
    static GameRuntime game;
    game.windowMode = GAME_WINDOW_HIDDEN;
    ResetTestWorld();
    surfaceFlight = true;
    ShipReset();
    game.player.position.y = 1800;
    assert(GameBeginDebugShip(&game));
    const Vector2 still = {0};
    FlightFrame(&game, KEY_NULL, still, 0);
    FlightFrame(&game, KEY_W, still, 10);
    Vector3 velocity = game.player.velocity;
    assert(velocity.z > 4);
    coverage = (ChunkRenderCoverageStats){ .frameSequence = 1, .farPending = 12 };
    FlightFrame(&game, KEY_X, (Vector2){20,0}, 0);
    assert(!ShipIsCruising() && game.player.yaw == 0);
    FlightFrame(&game, KEY_E, still, 0);
    assert(ShipIsDriving());
    assert(Vector3Equals(game.player.velocity, velocity));
    coverage.farPublished = 12;
    FlightFrame(&game, KEY_TAB, still, 0);
    assert(game.cursorReleased && Vector3Equals(game.player.velocity, velocity));
    FlightFrame(&game, KEY_NULL, still, 0);
    FlightFrame(&game, KEY_TAB, still, 0);
    assert(!game.cursorReleased && Vector3Equals(game.player.velocity, velocity));
    assert(ShipBrake());
    game.debugControl.pauseEnabled = true;
    GameDebugApplyPauseCommand(&game);
    assert(game.paused && Vector3Equals(game.player.velocity, velocity));
    FlightFrame(&game, KEY_X, (Vector2){20,0}, 0);
    assert(ShipSurfaceBraking() && !ShipIsCruising() && game.player.yaw == 0);
    game.debugControl.pauseEnabled = false;
    GameDebugApplyPauseCommand(&game);
    assert(!game.paused && Vector3Equals(game.player.velocity, velocity));
    FlightFrame(&game, KEY_NULL, still, 1);
    assert(ShipSurfaceBraking() && game.player.velocity.z > 3);

    ShipReset();
    surfaceFlight = false;
    game.debugControl.pauseEnabled = true;
    GameDebugApplyPauseCommand(&game);
    assert(game.paused && Vector3Equals(game.player.velocity, Vector3Zero()));
}

static void TestFlightLoadouts(void)
{
    const float dt = 1.f / 60;
    const ShipControlInput neutral = {0}, forward = {.forward=1};
    float launch[2], sideways[2], drift[2], stop[2];
    ResetTestWorld();
    surfaceFlight = true;
    simulatedContact = FLIGHT_CLEAR;
    for (int laden = 0; laden <= 1; ++laden) {
        ShipReset();
        ActorBody pilot = {.position={0,1800,0}};
        assert(!ShipSetDebugLoadout(&pilot, true));
        assert(ShipBeginDebugFlight(&pilot));
        assert(ShipCurrentSurfaceDrive() == &ShipExplorerDrive);
        assert(ShipSetDebugLoadout(&pilot, laden));
        assert(ShipCurrentSurfaceDrive() == (laden ? &ShipLadenDrive : &ShipExplorerDrive));
        for (int i=0; i<60; ++i) ShipUpdateWithInput(&pilot, dt, &forward);
        launch[laden] = ShipRelativeSpeed();
        assert(!ShipSetDebugLoadout(&pilot, !laden));
        assert(ShipSetSurfaceCruise(150));
        for (int i=0; i<840; ++i) ShipUpdateWithInput(&pilot, dt, &neutral);
        assert(fabsf(ShipRelativeSpeed() - 150) < .001f);
        float start = ShipSurfaceDistance(), forecast = ShipTargetBrakingDistance();
        MapMarkersReset();
        SelectWaypoint(0, pilot.position.z + 500);
        MapFlightGuidance nav = MapMarkersFlightGuidance(WorldCurrentSurfaceContext(), &pilot, forecast);
        assert(nav.hasBearing && nav.brakeNow == laden);
        assert(ShipBrake());
        for (int i=0; i<900 && ShipSurfaceBraking(); ++i)
            ShipUpdateWithInput(&pilot, dt, &neutral);
        assert(ShipRelativeSpeed() == 0 && !ShipSurfaceBraking());
        stop[laden] = ShipSurfaceDistance() - start;
        assert(fabsf(forecast - stop[laden]) < 2);

        assert(ShipSetSurfaceCruise(60));
        assert(!ShipSetDebugLoadout(&pilot, !laden));
        for (int i=0; i<360; ++i) ShipUpdateWithInput(&pilot, dt, &neutral);
        assert(fabsf(ShipRelativeSpeed() - 60) < .001f);
        pilot.yaw = PI / 2;
        for (int i=0; i<60; ++i) ShipUpdateWithInput(&pilot, dt, &neutral);
        sideways[laden] = pilot.velocity.x;
        drift[laden] = pilot.velocity.z;

        FILE *save = tmpfile();
        assert(save && ShipSaveState(save));
        assert(ShipIsCruising() && !ShipSurfaceBraking());
        rewind(save);
        assert(ShipLoadState(save));
        fclose(save);
        assert(ShipCurrentSurfaceDrive() == &ShipExplorerDrive);
        assert(ShipSurfaceBraking() == laden && ShipIsCruising() == !laden);
        if (laden) {
            for (int i=0; i<120; ++i) ShipUpdateWithInput(&pilot, dt, &neutral);
            assert(ShipRelativeSpeed() == 0 && !ShipSurfaceBraking());
            assert(ShipSetDebugLoadout(&pilot, true));
            ShipChangeFlightFrame();
            assert(!strcmp(ShipLoadoutName(), "explorer"));
            surfaceFlight = false;
            assert(!ShipSetDebugLoadout(&pilot, true));
        }
    }
    assert(launch[0] > 3.5f * launch[1] && launch[1] > 7);
    assert(sideways[0] > 30 && sideways[1] > 3 && sideways[1] < 6);
    assert(drift[0] < 30 && drift[1] > 50);
    assert(stop[0] > 232 && stop[0] < 234 && stop[1] > 934 && stop[1] < 936);
    MapMarkersReset();
    ShipReset();
}

static void TestLadenAutopilot(void)
{
    ResetTestWorld();
    ShipReset();
    MapMarkersReset();
    surfaceFlight = testSphericalTravel = true;
    testTerrain = (SurfaceContractSample){.openSkyRadial = 220};
    ActorBody pilot = {.position={0,1800,0}, .yaw=1};
    assert(ShipBeginDebugFlight(&pilot));
    assert(ShipSetDebugLoadout(&pilot, true));
    SelectWaypoint(0, 6200);
    assert(ShipSetAutopilot(&pilot, true));
    courseSamples = 0;
    ShipUpdateWithInput(&pilot, .1f, &(ShipControlInput){0});
    assert(pilot.yaw > .9f && pilot.yaw < .92f);
    assert(courseSamples >= 25 && !ShipSetDebugLoadout(&pilot, false));
    float firstBrake = 0;
    for (int i=0; i<4000 && ShipAutopilotActive(); ++i) {
        ShipUpdateWithInput(&pilot, 1.f / 60, &(ShipControlInput){0});
        if (!firstBrake && !strcmp(ShipAutopilotPhase(), "brake"))
            firstBrake = ShipTargetBrakingDistance();
    }
    assert(firstBrake > 2400 && firstBrake < 2500);
    assert(!ShipAutopilotActive() && ShipRelativeSpeed() == 0);
    assert(MapMarkersFlightGuidance(WorldCurrentSurfaceContext(), &pilot, 0).overhead);
    assert(ShipCurrentSurfaceDrive() == &ShipLadenDrive);
    surfaceFlight = testSphericalTravel = false;
    testTerrain = (SurfaceContractSample){0};
    MapMarkersReset();
    ShipReset();
    assert(ShipCurrentSurfaceDrive() == &ShipExplorerDrive);
}

static void TestLadenDescent(void)
{
    ResetTestWorld();
    ShipReset();
    surfaceFlight = true;
    ActorBody pilot = {.position={0,250000,0}};
    assert(ShipBeginDebugFlight(&pilot) && ShipSetDebugLoadout(&pilot, true));
    assert(ShipSetSurfaceCruise(0));
    float peak = 0;
    for (int i=0; i<6000 && pilot.position.y>10000; ++i) {
        ShipUpdateWithInput(&pilot, .05f, &(ShipControlInput){.vertical=-1});
        peak = fmaxf(peak, ShipRelativeSpeed());
    }
    assert(peak > 1500 && pilot.position.y <= 10000);
    assert(fabsf(pilot.velocity.y + 280) < .01f);
    assert(ShipGetFuel() > 0 && ShipSurfaceContacts() == 0);
    surfaceFlight = false;
    ShipReset();
}

static void FlyToWaypoint(Vector3 from, float x, float z, float dt)
{
    MapMarkersReset();
    ShipReset();
    ActorBody pilot = {.position=from, .yaw=2.4f, .pitch=.65f};
    assert(ShipBeginDebugFlight(&pilot));
    SelectWaypoint(x, z);
    float distance = MapMarkersFlightGuidance(WorldCurrentSurfaceContext(), &pilot, 0).distance;
    assert(ShipSetAutopilot(&pilot,true));
    bool climbed=false, cruised=false, braked=false;
    for (int i=0; i<900/dt && ShipAutopilotActive(); ++i) {
        ShipUpdateWithInput(&pilot,dt,&(ShipControlInput){0});
        if (!strcmp(ShipAutopilotPhase(), "climb")) climbed=true;
        if (!strcmp(ShipAutopilotPhase(), "cruise")) {
            assert(pilot.position.y>=1095);
            cruised=true;
        }
        if (!strcmp(ShipAutopilotPhase(), "brake")) braked=true;
    }
    assert(cruised && braked && (from.y >= 1095 || climbed));
    assert(!ShipAutopilotActive() && !ShipIsCruising() && ShipRelativeSpeed()==0);
    MapFlightGuidance nav = MapMarkersFlightGuidance(WorldCurrentSurfaceContext(), &pilot, 0);
    assert(nav.overhead && nav.distance <= 5);
    assert(ShipSurfaceDistance() >= distance - 5);
    assert(ShipGetFuel()>0 && ShipGetFuel()<SHIP_MAX_FUEL);
}

static void TestAutopilot(void)
{
    ResetTestWorld();
    ShipReset();
    surfaceFlight=true;
    MapMarkersReset();
    ActorBody pilot={.position={0,1800,0}};
    assert(ShipBeginDebugFlight(&pilot));
    assert(!ShipSetAutopilot(&pilot,true));
    SelectWaypoint(0,0);
    assert(!ShipSetAutopilot(&pilot,true));
    SelectWaypoint(SURFACE_EQUATOR_BLOCKS / 2,0);
    assert(!ShipSetAutopilot(&pilot,true));
    SelectWaypoint(0,1800);
    assert(ShipSetAutopilot(&pilot,true));
    const ShipControlInput neutral={0};
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutopilotActive() && ShipRelativeSpeed()==0);
    testTerrain.openSkyRadial=220;
    assert(TerrainLayersAddRock(&testTerrain.layers,800,1000));
    assert(ShipSetAutopilot(&pilot,true));
    ShipUpdate(&pilot,.1f);
    assert(ShipAutopilotActive() && ShipIsCruising() && ShipRelativeSpeed()>0);
    assert(fabsf(ShipGetFuel()-(SHIP_MAX_FUEL-.016f))<1e-5f);
    ShipUpdateWithInput(&pilot,.1f,&(ShipControlInput){.vertical=1});
    assert(!ShipAutopilotActive() && !ShipIsCruising() && pilot.velocity.y>0);
    assert(ShipSetAutopilot(&pilot,true));
    ShipApplyFrameCommands(&pilot, &(ShipFrameCommands){.lookDelta={10,0}});
    ShipUpdate(&pilot,.1f);
    assert(!ShipAutopilotActive() && pilot.yaw!=0);
    assert(ShipSetAutopilot(&pilot,true));
    SelectWaypoint(700,900);
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutopilotActive());
    pilot.velocity=Vector3Zero();
    pilot.yaw=0;
    SelectWaypoint(0,1800);
    assert(ShipSetAutopilot(&pilot,true));
    simulatedContact=FLIGHT_PENDING;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(ShipWaitingForTerrain() && ShipAutopilotActive() && ShipRelativeSpeed()==0);
    simulatedContact=FLIGHT_CLEAR;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipWaitingForTerrain() && ShipRelativeSpeed()>0);
    simulatedContact=FLIGHT_SOLID;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(ShipHullContact() && !ShipAutopilotActive() && ShipRelativeSpeed()==0);
    simulatedContact=FLIGHT_CLEAR;
    assert(ShipSetAutopilot(&pilot,true));
    for (int i=0;i<10;i++) ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(ShipSetAutopilot(&pilot,false));
    assert(ShipSurfaceBraking() && !ShipAutopilotActive());
    assert(ShipSetAutopilot(&pilot,true));
    FILE *saved=tmpfile();
    assert(saved && ShipSaveState(saved));
    rewind(saved);
    assert(ShipLoadState(saved));
    fclose(saved);
    assert(!ShipAutopilotActive() && ShipSurfaceBraking() && !ShipIsCruising());
    assert(ShipSetAutopilot(&pilot,true));
    ShipChangeFlightFrame();
    assert(!ShipAutopilotActive());
    pilot.velocity=Vector3Zero();
    assert(ShipSetAutopilot(&pilot,true));
    assert(ShipConsumeFuel(ShipGetFuel()-.001f));
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutopilotActive() && ShipGetFuel()==0 && !ShipSetAutopilot(&pilot,true));
    testSphericalTravel=true;
    FlyToWaypoint((Vector3){0,150,0},0,1600,1.0f/60);
    float half=SURFACE_EQUATOR_BLOCKS/2, polar=SURFACE_POLE_TO_POLE_BLOCKS/2-100;
    FlyToWaypoint((Vector3){half-500,1400,0},-half+500,0,.25f);
    FlyToWaypoint((Vector3){0,1700,polar},half,polar,.04f);
    FlyToWaypoint((Vector3){0,220,0},390000,56000,.1f);
    testSphericalTravel=false;
    surfaceFlight=false;
    MapMarkersReset();
    ShipReset();
}

static void TestLandingAssist(void)
{
    ResetTestWorld();
    ShipReset();
    surfaceFlight=true;
    padTop=3514;
    padState=FLIGHT_PAD_READY;
    const ShipControlInput neutral={0};
    ActorBody pilot={.position={50,3600,33}};
    assert(!ShipSetLandingAssist(&pilot,true));
    assert(ShipBeginDebugFlight(&pilot));
    assert(!ShipSetLandingAssist(&pilot,true)); // out of range
    pilot.position.y=3544;
    pilot.velocity.x=.1f;
    assert(!ShipSetLandingAssist(&pilot,true));
    pilot.velocity=(Vector3){0,-70,0};
    assert(!ShipSetLandingAssist(&pilot,true));
    pilot.velocity=Vector3Zero();
    for (FlightPad blocked=FLIGHT_PAD_BLOCKED; blocked<=FLIGHT_PAD_PENDING; ++blocked) {
        assert(ShipSetLandingAssist(&pilot,true));
        ShipUpdateWithInput(&pilot,.1f,&neutral);
        assert(pilot.velocity.y<0);
        padState=blocked;
        ShipUpdateWithInput(&pilot,.01f,&neutral);
        assert(!ShipAutomaticFlight() && ShipSurfaceBraking());
        ShipUpdateWithInput(&pilot,.15f,&neutral);
        assert(ShipRelativeSpeed()==0 && !ShipSurfaceBraking());
        assert(!ShipSetLandingAssist(&pilot,true));
        padState=FLIGHT_PAD_READY;
    }
    MapMarkersReset();
    SelectWaypoint(0,2000);
    assert(ShipSetAutopilot(&pilot,true) && !ShipSetLandingAssist(&pilot,true));
    assert(ShipAutopilotActive() && ShipSetAutopilot(&pilot,false));
    assert(ShipSetLandingAssist(&pilot,true) && !ShipSetAutopilot(&pilot,true));
    assert(!ShipAutopilotActive() && ShipLandingAssistActive());
    assert(!strcmp(ShipDriveModeName(),"LANDING") && !strcmp(ShipAutopilotPhase(),"off"));
    assert(ShipSetLandingAssist(&pilot,false) && ShipSurfaceBraking());
    assert(ShipSetLandingAssist(&pilot,true));
    padTop+=1;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutomaticFlight() && ShipRelativeSpeed()==0);
    padTop-=1;
    assert(ShipSetLandingAssist(&pilot,true));
    simulatedContact=FLIGHT_PENDING;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutomaticFlight() && !ShipIsCruising() && ShipWaitingForTerrain());
    simulatedContact=FLIGHT_CLEAR;
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(!ShipAutomaticFlight() && ShipRelativeSpeed()==0);
    assert(ShipSetLandingAssist(&pilot,true));
    simulatedContact=FLIGHT_SOLID; // a new obstacle during the actual sweep
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(ShipHullContact() && !ShipAutomaticFlight() && testTouchdownBursts==0);
    simulatedContact=FLIGHT_CLEAR;
    assert(ShipSetLandingAssist(&pilot,true));
    ShipUpdateWithInput(&pilot,.1f,&(ShipControlInput){.vertical=1});
    assert(!ShipAutomaticFlight() && !ShipIsCruising() && pilot.velocity.y>0);
    assert(!ShipSetLandingAssist(&pilot,true));
    assert(ShipBrake());
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    assert(ShipSetLandingAssist(&pilot,true));
    ShipUpdateWithInput(&pilot,.1f,&neutral);
    ShipApplyFrameCommands(&pilot, &(ShipFrameCommands){.lookDelta={1,0}});
    ShipUpdate(&pilot,.01f);
    assert(!ShipAutomaticFlight() && ShipSurfaceBraking());
    assert(ShipSetLandingAssist(&pilot,true)); // safe incoming descent
    FILE *saved=tmpfile();
    assert(saved && ShipSaveState(saved));
    rewind(saved);
    assert(ShipLoadState(saved) && !ShipAutomaticFlight() && ShipSurfaceBraking());
    fclose(saved);
    assert(ShipSetLandingAssist(&pilot,true));
    assert(ShipConsumeFuel(ShipGetFuel()-.001f));
    ShipUpdateWithInput(&pilot,.01f,&neutral);
    assert(!ShipAutomaticFlight() && ShipSurfaceBraking() && ShipGetFuel()==0);
    assert(!ShipSetLandingAssist(&pilot,true));
    const float ticks[]={1.0f/120,1.0f/60,.1f,.25f};
    for (unsigned i=0;i<2*sizeof(ticks)/sizeof(*ticks);++i) {
        ShipReset();
        pilot=(ActorBody){.position={50,3577,33}, .pitch=.42f, .yaw=.7f};
        assert(ShipBeginDebugFlight(&pilot));
        bool laden=i%2!=0;
        assert(ShipSetDebugLoadout(&pilot,laden));
        assert(ShipSetLandingAssist(&pilot,true));
        assert(!ShipSetDebugLoadout(&pilot,!laden));
        float dt=ticks[i/2];
        bool flare=false;
        touchdownSpeed=0;
        testTouchdownBursts=0;
        for (int j=0; j<12/dt && ShipLandingAssistActive(); ++j) {
            float y=pilot.position.y;
            ShipUpdateWithInput(&pilot,dt,&neutral);
            assert(y>=pilot.position.y && y-pilot.position.y<=12*dt+.001f);
            assert(pilot.position.x==50 && pilot.position.z==33);
            if (!strcmp(ShipLandingAssistPhase(),"flare")) flare=true;
        }
        assert(flare && !ShipAutomaticFlight() && !ShipIsCruising() && ShipIsDriving());
        assert(ShipHullContact() && ShipSurfaceContacts()==1 && ShipRelativeSpeed()==0);
        assert(touchdownSpeed>0 && touchdownSpeed<=.31f && pilot.position.y==padTop);
        assert(testTouchdownBursts==1);
        assert(ShipGetFuel()<SHIP_MAX_FUEL && !ShipSetLandingAssist(&pilot,true));
    }
    padTop=0;
    surfaceFlight=false;
    ShipReset();
    MapMarkersReset();
}

int main(void)
{
    TestFlightInputFrames();
    TestFlightUiMomentum();
    TestLandingAssist();
    TestFlightLoadouts();
    TestLadenAutopilot();
    TestLadenDescent();
    TestAutopilot();
    TestFuelConsumptionContract();
    TestScriptedFlightUpdateContract();
    TestPlanetaryCruise();
    TestFlightAtmosphereFollowsAltitude();
    TestLoadIsAtomicAndResetsRuntimeState();
    TestParkedShipLayoutAndInteraction();
    TestShipDirectionQuantization();
    TestNavigationRouteSelection();
    TestSystemWarpTargetsPreferredPlanet();
    TestStateFileValidation();
    TestFlightReadDefersInstallation();
    TestFlightSaveRestoresShip();
    puts("ship state tests passed");
    return 0;
}
