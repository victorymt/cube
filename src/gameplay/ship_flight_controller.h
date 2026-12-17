#ifndef VOXELCRAFT_SHIP_FLIGHT_CONTROLLER_H
#define VOXELCRAFT_SHIP_FLIGHT_CONTROLLER_H

#include "raylib.h"

#include <stdbool.h>

// Surface drive tuning in SI units. This describes propulsion only. A new
// rideable ship also needs a matching swept hull and docking geometry.
typedef struct ShipSurfaceDrive {
    float massKg;
    float maneuverN;
    float cruiseN;
    float boostNPerMps;    // additional cruise thrust per m/s of local speed limit
    float reverseN;        // available at rest
    float brakeNPerMps;    // dynamic braking above the constant thrust regime
    float dragNPerMps;     // at unit atmospheric density
    float vectoring;       // fraction of thrust available across the flight path
} ShipSurfaceDrive;

extern const ShipSurfaceDrive ShipExplorerDrive;
extern const ShipSurfaceDrive ShipLadenDrive;

typedef enum ShipSurfaceMode {
    SHIP_SURFACE_MANEUVER, // command is the requested thrust vector, length <= 1
    SHIP_SURFACE_CRUISE,   // command is the desired velocity in m/s
    SHIP_SURFACE_BRAKE     // full braking, ignores command
} ShipSurfaceMode;

typedef struct ShipSurfaceInput {
    ShipSurfaceMode mode;
    Vector3 velocity, command;
    float speedLimit, density, dt;
} ShipSurfaceInput;

// Optional error carry for continuous braking on an uninterrupted trajectory.
// Start at zero and clear it if another system changes the speed (e.g. contact).
typedef struct ShipBrakeCarry {
    double remainderMps;
} ShipBrakeCarry;

// One velocity update before terrain collision. Failure leaves outputs unchanged.
bool ShipFlightSurfaceStep(const ShipSurfaceDrive *drive, const ShipSurfaceInput *input,
                           ShipBrakeCarry *carry, Vector3 *out);
// Continuous full-brake estimate in metres. Returns zero for invalid input.
float ShipFlightStopDistance(const ShipSurfaceDrive *drive, float speed);

typedef struct ShipFlightGuidanceInput {
    Vector3 position;
    Vector3 velocity;
    Vector3 targetPosition;
    Vector3 targetVelocity;
    float safeDistance;
    float arrivalTolerance;
    float maxSpeed;
    float acceleration;
    float deceleration;
    float dt;
} ShipFlightGuidanceInput;

typedef struct ShipFlightGuidance {
    Vector3 velocity;
    Vector3 direction;
    float distance;
    float gap;
    float relativeSpeed;
    float closingSpeed;
    float desiredSpeed;
    float brakingDistance;
    float etaSeconds;
    bool arrived;
} ShipFlightGuidance;

typedef struct ShipCircularOrbitInput {
    Vector3 center;
    Vector3 centerVelocity;
    Vector3 position;
    Vector3 normal;
    float gravitationalParameter;
    float radius;
    float dt;
} ShipCircularOrbitInput;

typedef struct ShipCircularOrbitState {
    Vector3 position;
    Vector3 velocity;
    Vector3 radial;
    Vector3 tangent;
    float speed;
} ShipCircularOrbitState;

Vector3 ShipFlightApproachVelocity(Vector3 velocity, Vector3 desiredVelocity,
                                   float acceleration, float deceleration,
                                   float dt);
Vector3 ShipFlightClampRelativeVelocity(Vector3 velocity,
                                        Vector3 referenceVelocity,
                                        float maxSpeed);
bool ShipFlightGuideToTarget(const ShipFlightGuidanceInput *input,
                             ShipFlightGuidance *out);
bool ShipFlightStepCircularOrbit(const ShipCircularOrbitInput *input,
                                 ShipCircularOrbitState *out);

#endif
