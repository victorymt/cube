#include "gameplay/ship_internal.h"
#include "gameplay/player_motion.h"
#include "gameplay/ship_flight_controller.h"
#include "world/flight_motion.h"
#include "raymath.h"

#include <math.h>

const ActorCollider ShipHull = { .radius=2.2f, .height=1.8f };

const ShipSurfaceDrive *ShipCurrentSurfaceDrive(void)
{
    return shipRuntime.laden ? &ShipLadenDrive : &ShipExplorerDrive;
}

const char *ShipLoadoutName(void) { return shipRuntime.laden ? "laden" : "explorer"; }

bool ShipSetDebugLoadout(const ActorBody *pilot, bool laden)
{
    if (!pilot || !WorldFlightActive() || !shipRuntime.driving ||
        shipRuntime.driveMode != SHIP_DRIVE_MANEUVER || shipRuntime.braking ||
        pilot->velocity.x != 0 || pilot->velocity.y != 0 || pilot->velocity.z != 0)
        return false;
    shipRuntime.laden = laden;
    shipRuntime.brakeCarry = (ShipBrakeCarry){0};
    return true;
}

// Metres, seconds, reference-sphere altitude. Accelerate into the
// thin upper atmosphere and leave enough height to brake on descent.
static float SpeedLimit(float height)
{
    float rise=fmaxf(height-11000,0);
    const ShipSurfaceDrive *drive = ShipCurrentSurfaceDrive();
    // Above 280 m/s the available braking force only increases.
    float brake = fmaxf(drive->reverseN, 280 * drive->brakeNPerMps) / drive->massKg;
    return fminf(3200,sqrtf(280*280+2*fminf(55,brake)*rise));
}

bool ShipSetSurfaceCruise(float metresPerSecond)
{
    if (!WorldFlightActive() || !shipRuntime.driving || shipRuntime.fuel<=0 ||
        !isfinite(metresPerSecond) || metresPerSecond<0 || metresPerSecond>3200)
        return false;
    ShipReleaseAutopilot();
    shipRuntime.braking=false;
    shipRuntime.driveMode=SHIP_DRIVE_MANUAL_CRUISE;
    shipRuntime.cruiseSetSpeed=metresPerSecond;
    return true;
}

bool ShipBrake(void)
{
    if (!WorldFlightActive() || !shipRuntime.driving) return false;
    ShipReleaseAutopilot();
    shipRuntime.driveMode=SHIP_DRIVE_MANEUVER;
    shipRuntime.cruiseSetSpeed=0;
    shipRuntime.braking=true;
    return true;
}

bool ShipSurfaceBraking(void) { return shipRuntime.driving && shipRuntime.braking; }
bool ShipWaitingForTerrain(void) { return shipRuntime.driving && shipRuntime.awaitingTerrain; }
bool ShipHullContact(void) { return shipRuntime.driving && shipRuntime.hullContact; }
float ShipSurfaceDistance(void) { return (float)shipRuntime.travelled; }

unsigned ShipSurfaceContacts(void) { return shipRuntime.contacts; }
unsigned ShipSurfaceWaits(void) { return shipRuntime.waits; }

// The solar system and Homeworld use different units and reference bodies.
void ShipChangeFlightFrame(void)
{
    ShipReleaseAutopilot();
    shipRuntime.laden=false;
    shipRuntime.brakeCarry=(ShipBrakeCarry){0};
    shipRuntime.driveMode=SHIP_DRIVE_MANEUVER;
    shipRuntime.braking=shipRuntime.hullContact=shipRuntime.awaitingTerrain=false;
    shipRuntime.cruiseSetSpeed=shipRuntime.relativeSpeed=shipRuntime.targetSpeed=0;
    shipRuntime.targetClosingSpeed=shipRuntime.targetBrakingDistance=shipRuntime.targetEtaSeconds=0;
    shipRuntime.gravityPrimary=(SpaceGravitySample){0};
    shipRuntime.orbitState=(ShipOrbitState){0};
}

void ShipAdjustSurfaceCruise(ActorBody *body, float input, float dt)
{
    float limit=SpeedLimit(body->position.y);
    if (ShipAutomaticFlight()) {
        ShipPrepareAutopilot(body,dt,limit);
        return;
    }
    if (input!=0) {
        float current=fminf(limit,shipRuntime.cruiseSetSpeed);
        shipRuntime.cruiseSetSpeed=Clamp(current+input*fmaxf(32,limit*.22f)*dt,0,limit);
    }
}

void ShipFlySurface(ActorBody *body, float dt, float density, Vector3 forward,
                    Vector3 thrust, float strafe, float lift)
{
    float limit=SpeedLimit(body->position.y);
    bool cruise=shipRuntime.driveMode==SHIP_DRIVE_MANUAL_CRUISE;
    bool active=Vector3LengthSqr(thrust)>0;
    bool stop=shipRuntime.braking || (!cruise && !active && shipRuntime.flightAssist);
    float set=cruise ? fminf(shipRuntime.cruiseSetSpeed,limit) : 0;
    ShipSurfaceInput input = {
        .mode = stop ? SHIP_SURFACE_BRAKE : cruise ? SHIP_SURFACE_CRUISE : SHIP_SURFACE_MANEUVER,
        .velocity = body->velocity, .command = thrust,
        .speedLimit = limit, .density = density, .dt = dt
    };
    if (ShipAutomaticFlight()) {
        input.command = shipRuntime.autopilot.command;
    } else if (cruise && !stop) {
        // Vertical thrust with a zero setpoint is pure radial flight.
        input.command = Vector3Add(Vector3Scale(forward,set),
                                   Vector3Scale(RightFromYaw(body->yaw),strafe*55));
        input.command.y += lift*limit;
    }
    const ShipSurfaceDrive *drive = ShipCurrentSurfaceDrive();
    // Keep the explorer's native per-tick rounding for recorded flights.
    ShipBrakeCarry *carry = shipRuntime.laden ? &shipRuntime.brakeCarry : NULL;
    if (!ShipFlightSurfaceStep(drive, &input, carry, &body->velocity)) return;
    if (stop && Vector3LengthSqr(body->velocity)==0) shipRuntime.braking=false;
    shipRuntime.targetSpeed=set;
    shipRuntime.targetClosingSpeed=0;
    shipRuntime.targetEtaSeconds=0;
    Vector3 delta=Vector3Scale(body->velocity,dt);
    if (Vector3LengthSqr(delta)>0) {
        double distance=0;
        float descent=-body->velocity.y;
        FlightContact contact=WorldFlightTravel(body,&ShipHull,delta,&distance);
        shipRuntime.travelled+=distance;
        if (contact==FLIGHT_SOLID && !shipRuntime.hullContact) ++shipRuntime.contacts;
        if (contact==FLIGHT_PENDING && !shipRuntime.awaitingTerrain) ++shipRuntime.waits;
        shipRuntime.awaitingTerrain=contact==FLIGHT_PENDING;
        shipRuntime.hullContact=contact==FLIGHT_SOLID;
        if (contact!=FLIGHT_CLEAR) {
            body->velocity=Vector3Zero();
            shipRuntime.brakeCarry=(ShipBrakeCarry){0};
            if (ShipLandingAssistActive()) ShipLandingContact(body,descent);
            if (!shipRuntime.awaitingTerrain) {
                ShipReleaseAutopilot();
                shipRuntime.cruiseSetSpeed=0;
                shipRuntime.targetSpeed=0;
                shipRuntime.driveMode=SHIP_DRIVE_MANEUVER;
                shipRuntime.braking=false;
            }
        }
    }
    shipRuntime.relativeSpeed=Vector3Length(body->velocity);
    shipRuntime.targetBrakingDistance=ShipFlightStopDistance(drive,shipRuntime.relativeSpeed);
}
