#include "gameplay/ship_internal.h"
#include "gameplay/player_motion.h"
#include "gameplay/ship_flight_controller.h"
#include "world/flight_motion.h"
#include "raymath.h"

#include <math.h>

const ActorCollider ShipHull = { .radius=2.2f, .height=1.8f };

// Metres, seconds, reference-sphere altitude. Accelerate into the
// thin upper atmosphere and leave enough height to brake on descent.
static float SpeedLimit(float height)
{
    float rise=fmaxf(height-11000,0);
    return fminf(3200,sqrtf(280*280+2*55*rise));
}

// Full braking is 48 m/s² at low speed and v/3 in fast flight.
// Integrate v / deceleration(v) for the actual stopping distance.
static float StopDistance(float speed)
{
    return speed<=144 ? speed*speed/96 : 216+3*(speed-144);
}

bool ShipSetSurfaceCruise(float metresPerSecond)
{
    if (!WorldFlightActive() || !shipRuntime.driving || shipRuntime.fuel<=0 ||
        !isfinite(metresPerSecond) || metresPerSecond<0 || metresPerSecond>3200)
        return false;
    shipRuntime.braking=false;
    shipRuntime.driveMode=SHIP_DRIVE_MANUAL_CRUISE;
    shipRuntime.cruiseSetSpeed=metresPerSecond;
    return true;
}

bool ShipBrake(void)
{
    if (!WorldFlightActive() || !shipRuntime.driving) return false;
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
    shipRuntime.driveMode=SHIP_DRIVE_MANEUVER;
    shipRuntime.braking=shipRuntime.hullContact=shipRuntime.awaitingTerrain=false;
    shipRuntime.cruiseSetSpeed=shipRuntime.relativeSpeed=shipRuntime.targetSpeed=0;
    shipRuntime.targetClosingSpeed=shipRuntime.targetBrakingDistance=shipRuntime.targetEtaSeconds=0;
    shipRuntime.gravityPrimary=(SpaceGravitySample){0};
    shipRuntime.orbitState=(ShipOrbitState){0};
}

void ShipAdjustSurfaceCruise(const ActorBody *body, float input, float dt)
{
    float limit=SpeedLimit(body->position.y);
    if (input!=0) {
        float current=fminf(limit,shipRuntime.cruiseSetSpeed);
        shipRuntime.cruiseSetSpeed=Clamp(current+input*fmaxf(32,limit*.22f)*dt,0,limit);
    }
}

void ShipFlySurface(ActorBody *body, float dt, float density, Vector3 forward,
                    Vector3 thrust, float strafe, float lift)
{
    float speed=Vector3Length(body->velocity);
    float brake=fmaxf(48,speed/3);
    float limit=SpeedLimit(body->position.y);
    bool cruise=shipRuntime.driveMode==SHIP_DRIVE_MANUAL_CRUISE;
    bool active=Vector3LengthSqr(thrust)>0;
    bool stop=shipRuntime.braking || (!cruise && !active && shipRuntime.flightAssist);
    float set=cruise ? fminf(shipRuntime.cruiseSetSpeed,limit) : 0;
    Vector3 desired=Vector3Zero();
    if (stop) {
        body->velocity=ShipFlightApproachVelocity(body->velocity,desired,brake,brake,dt);
        if (Vector3LengthSqr(body->velocity)==0) shipRuntime.braking=false;
    } else if (cruise) {
        // Vertical thrust with a zero setpoint is pure radial flight.
        // The pilot can use the same control to rise or descend in transit.
        desired=Vector3Scale(forward,set);
        desired=Vector3Add(desired,Vector3Scale(RightFromYaw(body->yaw),strafe*55));
        desired.y+=lift*limit;
        desired=ShipFlightClampRelativeVelocity(desired,Vector3Zero(),limit);
        float accel=32+limit*.055f;
        body->velocity=ShipFlightApproachVelocity(body->velocity,desired,accel,brake,dt);
    } else {
        float maneuver=52+limit*.025f;
        Vector3 next=Vector3Add(body->velocity,Vector3Scale(thrust,30*dt));
        // Exiting cruise must not discard momentum instantaneously.
        if (speed>maneuver) {
            float cap=fmaxf(maneuver,speed-brake*dt);
            next=ShipFlightClampRelativeVelocity(next,Vector3Zero(),cap);
        } else next=ShipFlightClampRelativeVelocity(next,Vector3Zero(),maneuver);
        body->velocity=Vector3Scale(next,expf(-.065f*density*dt));
    }
    shipRuntime.targetSpeed=set;
    shipRuntime.targetClosingSpeed=0;
    shipRuntime.targetEtaSeconds=0;
    Vector3 delta=Vector3Scale(body->velocity,dt);
    if (Vector3LengthSqr(delta)>0) {
        double distance=0;
        FlightContact contact=WorldFlightTravel(body,&ShipHull,delta,&distance);
        shipRuntime.travelled+=distance;
        if (contact==FLIGHT_SOLID && !shipRuntime.hullContact) ++shipRuntime.contacts;
        if (contact==FLIGHT_PENDING && !shipRuntime.awaitingTerrain) ++shipRuntime.waits;
        shipRuntime.awaitingTerrain=contact==FLIGHT_PENDING;
        shipRuntime.hullContact=contact==FLIGHT_SOLID;
        if (contact!=FLIGHT_CLEAR) {
            body->velocity=Vector3Zero();
            if (!shipRuntime.awaitingTerrain) {
                shipRuntime.cruiseSetSpeed=0;
                shipRuntime.targetSpeed=0;
                shipRuntime.driveMode=SHIP_DRIVE_MANEUVER;
                shipRuntime.braking=false;
            }
        }
    }
    shipRuntime.relativeSpeed=Vector3Length(body->velocity);
    shipRuntime.targetBrakingDistance=StopDistance(shipRuntime.relativeSpeed);
}
