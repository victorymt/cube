#include "gameplay/ship.h"
#include "gameplay/ship_docking.h"
#include "gameplay/ship_navigation.h"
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
static bool surfaceFlight;
static LandedHull savedDock;
const LandedHull *WorldStoredHull(void) { return savedDock.size.radius ? &savedDock : NULL; }
const LandedHull *WorldLandedHull(void) { return surfaceFlight ? WorldStoredHull() : NULL; }
void WorldInstallLandedHull(const LandedHull *hull) { savedDock=hull ? *hull : (LandedHull){0}; }
bool ShipDockedTarget(Vector3 observer, ShipLocatorTarget *out)
{ (void)observer; (void)out; return false; }
bool ShipTakeDocked(ActorBody *pilot) { (void)pilot; assert(false); return false; }
static FlightContact simulatedContact=FLIGHT_CLEAR;
bool WorldIsSurfaceActive(void) { return surfaceFlight; }
bool WorldFlightActive(void) { return surfaceFlight; }
FlightContact WorldFlightTravel(ActorBody *body, const ActorCollider *hull, Vector3 delta,
                                double *travelled)
{
    assert(surfaceFlight && hull->radius>=2 && hull->height>=1.75f);
    if (simulatedContact==FLIGHT_CLEAR) {
        body->position=Vector3Add(body->position,delta);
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

bool IsKeyDown(int key)
{
    (void)key;
    return false;
}

bool IsKeyPressed(int key)
{
    (void)key;
    return false;
}

Vector2 GetMouseDelta(void)
{
    return (Vector2){ 0 };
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
    (void)touchdown;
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

int main(void)
{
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
    TestFlightSaveRestoresShip();
    puts("ship state tests passed");
    return 0;
}
