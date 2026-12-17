#ifndef VOXELCRAFT_SHIP_H
#define VOXELCRAFT_SHIP_H

#include "world/block_type.h"
#include "world/actor_body.h"
#include "gameplay/ship_locator.h"

#include <stdio.h>

#define SHIP_MAX_FUEL 100.0f
#define SHIP_FOOTPRINT_SIZE 4
#define SHIP_FOOTPRINT_HEIGHT 2

typedef enum ShipDirection {
    SHIP_DIRECTION_NORTH = 0,
    SHIP_DIRECTION_EAST,
    SHIP_DIRECTION_SOUTH,
    SHIP_DIRECTION_WEST
} ShipDirection;

typedef enum ShipDriveMode {
    SHIP_DRIVE_MANEUVER = 0,
    SHIP_DRIVE_ORBIT,
    SHIP_DRIVE_MANUAL_CRUISE,
    SHIP_DRIVE_APPROACH,
    SHIP_DRIVE_SUPERCRUISE,
    SHIP_DRIVE_INTERSTELLAR_WARP
} ShipDriveMode;

typedef struct ShipControlInput {
    float forward;
    float strafe;
    float vertical;
} ShipControlInput;

typedef struct ShipFrameCommands {
    Vector2 lookDelta;
    bool toggleCruise;
    bool brake;
    bool refuel;
    bool toggleAssist;
    bool lockTarget;
    bool toggleNavigation;
    bool toggleLanding;
} ShipFrameCommands;

typedef struct ParkedShip {
    int coreX;
    int coreY;
    int coreZ;
    ShipDirection direction;
    bool legacy;
} ParkedShip;

bool ShipTryEnter(int x, int y, int z, ActorBody *player);
bool ShipBeginDebugFlight(ActorBody *player);
// Test a payload on the existing hull while stationary on Homeworld.
bool ShipSetDebugLoadout(const ActorBody *pilot, bool laden);
const char *ShipLoadoutName(void);
const struct ShipSurfaceDrive *ShipCurrentSurfaceDrive(void);
ShipDirection ShipDirectionFromYaw(float yaw);
BlockType ShipCoreBlockForDirection(ShipDirection direction);
bool ShipBlockIsParkedCore(BlockType type);
bool ShipBlockIsOccupied(BlockType type);
bool ShipResolveParkedAt(int x, int y, int z, ParkedShip *out);
bool ShipCanPlaceParked(int coreX, int coreY, int coreZ,
                        ShipDirection direction, const ActorBody *player);
bool ShipPlaceParked(int coreX, int coreY, int coreZ,
                     ShipDirection direction, bool recordUndo);
bool ShipRemoveParkedAt(int x, int y, int z, bool recordUndo);
bool ShipIsDriving(void);
bool ShipIsCruising(void);
bool ShipIsOrbiting(void);
bool ShipIsApproaching(void);
bool ShipIsSupercruising(void);
bool ShipIsInterstellarWarping(void);
bool ShipIsHighSpeedTransit(void);
ShipDriveMode ShipGetDriveMode(void);
const char *ShipDriveModeName(void);
bool ShipFlightAssistEnabled(void);
bool ShipHasGravityPrimary(void);
const char *ShipGravityPrimaryName(void);
float ShipGravityPrimaryDistance(void);
float ShipGravitySphereOfInfluence(void);
bool ShipHasNavigationTarget(void);
bool ShipNavigationTargetIsSystem(void);
const char *ShipNavigationTargetName(void);
float ShipRelativeSpeed(void);
float ShipTargetSpeed(void);
float ShipTargetClosingSpeed(void);
float ShipTargetBrakingDistance(void);
float ShipTargetEtaSeconds(void);
float ShipInterstellarWarpVisualIntensity(void);
float ShipDriveTunnelIntensity(void);
bool ShipBeginSystemWarp(ActorBody *player, int systemAnchorX, int systemAnchorZ);
void ShipToggleNavigation(ActorBody *player);
void ShipReset(void);
float ShipGetFuel(void);
/* Consume fuel atomically; invalid or insufficient amounts return false. */
bool ShipConsumeFuel(float amount);
bool ShipRefuel(void);
bool ShipSaveState(FILE *file);
bool ShipLoadState(FILE *file);
void ShipTrackParkedAt(int x, int y, int z);
void ShipForgetParkedAt(int x, int y, int z);
bool ShipLocatorTargetAt(Vector3 observer, ShipLocatorTarget *out);
void ShipToggleCruise(void);
bool ShipSetSurfaceCruise(float metresPerSecond);
bool ShipBrake(void);
// Follow the selected Homeworld map pin. Disengaging here requests a full stop.
bool ShipSetAutopilot(const ActorBody *pilot, bool enabled);
bool ShipAutopilotActive(void);
const char *ShipAutopilotPhase(void);
float ShipAutopilotAltitude(void);
// Vertical descent over a verified pad. The pilot stays aboard after contact.
bool ShipSetLandingAssist(const ActorBody *pilot, bool enabled);
bool ShipLandingAssistActive(void);
const char *ShipLandingAssistPhase(void);
bool ShipAutomaticFlight(void);
bool ShipSurfaceBraking(void);
bool ShipWaitingForTerrain(void);
bool ShipHullContact(void);
float ShipSurfaceDistance(void);
unsigned ShipSurfaceContacts(void);
unsigned ShipSurfaceWaits(void);
void ShipChangeFlightFrame(void);
// Apply edges and steering once per rendered frame, even without a physics step.
void ShipApplyFrameCommands(ActorBody *player, const ShipFrameCommands *commands);
// Fixed steps read only held thrust axes, or take their scripted equivalents.
void ShipUpdate(ActorBody *player, float dt);
void ShipUpdateWithInput(ActorBody *player, float dt,
                         const ShipControlInput *input);
bool ShipExit(ActorBody *player);
bool ShipForceExit(ActorBody *player);
void ShipLoadModel(void);
void ShipCleanup(void);
void ShipDraw(const ActorBody *player);
void ShipResetVisualEffects(void);
float ShipVisualExhaustIntensity(void);
bool ShipSetDebugExhaust(const ActorBody *player, float demand);
void ShipUpdateLandingEffects(const ActorBody *player, float dt,
                              float descentProgress);
void ShipEmitTouchdownDust(const ActorBody *player);

#endif
