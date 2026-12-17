#ifndef VOXELCRAFT_SHIP_INTERNAL_H
#define VOXELCRAFT_SHIP_INTERNAL_H

#include "gameplay/ship.h"
#include "gameplay/ship_flight_controller.h"
#include "world/actor_motion.h"
#include "space/space_types.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum NavigationTargetType {
    NAVIGATION_TARGET_NONE = 0,
    NAVIGATION_TARGET_PLANET,
    NAVIGATION_TARGET_SYSTEM
} NavigationTargetType;

typedef enum NavigationIntent {
    NAVIGATION_INTENT_CONTEXTUAL = 0,
    NAVIGATION_INTENT_INTERSTELLAR
} NavigationIntent;

typedef struct NavigationTarget {
    bool locked;
    NavigationTargetType type;
    int systemAnchorX;
    int systemAnchorZ;
    uint32_t bodyId;
    int planetIndex;
    char name[48];
} NavigationTarget;

typedef struct ShipOrbitState {
    bool active;
    Vector3 normal;
    Vector3 radial;
    float radius;
    float gravitationalParameter;
} ShipOrbitState;

typedef enum ShipPilotPhase {
    SHIP_PILOT_OFF, SHIP_PILOT_ALIGN, SHIP_PILOT_CLIMB,
    SHIP_PILOT_CRUISE, SHIP_PILOT_BRAKE,
    SHIP_PILOT_DESCEND, SHIP_PILOT_FLARE
} ShipPilotPhase;

typedef struct ShipAutopilot {
    ShipPilotPhase phase;
    uint32_t marker, body;
    float x, z, altitude;
    int padHeight;
    double nextSurvey;
    Vector3 command;
} ShipAutopilot;

typedef struct ShipRuntime {
    ShipAutopilot autopilot;
    ShipBrakeCarry brakeCarry;
    bool laden;
    bool driving;
    ShipDriveMode driveMode;
    bool flightAssist;
    bool braking, hullContact, awaitingTerrain;
    unsigned contacts, waits;
    double travelled;
    float fuel;
    NavigationTarget navigationTarget;
    ShipOrbitState orbitState;
    NavigationIntent navigationIntent;
    SpaceGravitySample gravityPrimary;
    float cruiseSetSpeed;
    float relativeSpeed;
    float targetSpeed;
    float targetClosingSpeed;
    float targetBrakingDistance;
    float targetEtaSeconds;
} ShipRuntime;

extern ShipRuntime shipRuntime;

void ShipRuntimeReset(void);
void ShipReleaseAutopilot(void);
void ShipPrepareAutopilot(ActorBody *pilot, float dt, float speedLimit);
void ShipLandingContact(const ActorBody *pilot, float speed);
extern const ActorCollider ShipHull;
void ShipAdjustSurfaceCruise(ActorBody *body, float input, float dt);
void ShipFlySurface(ActorBody *body, float dt, float density, Vector3 forward,
                    Vector3 thrust, float strafe, float lift);

#endif
