#include "gameplay/ship_internal.h"
#include "gameplay/ship_approach.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/map_markers.h"
#include "core/game_notice.h"
#include "world/flight_motion.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"

#include <math.h>

bool ShipAutomaticFlight(void) { return shipRuntime.autopilot.phase != SHIP_PILOT_OFF; }
bool ShipLandingAssistActive(void)
{
    ShipPilotPhase phase = shipRuntime.autopilot.phase;
    return phase == SHIP_PILOT_DESCEND || phase == SHIP_PILOT_FLARE;
}
const char *ShipLandingAssistPhase(void)
{
    if (!ShipLandingAssistActive()) return "off";
    return shipRuntime.autopilot.phase == SHIP_PILOT_FLARE ? "flare" : "descend";
}
bool ShipAutopilotActive(void) { return ShipAutomaticFlight() && !ShipLandingAssistActive(); }
float ShipAutopilotAltitude(void) { return shipRuntime.autopilot.altitude; }

const char *ShipAutopilotPhase(void)
{
    switch (shipRuntime.autopilot.phase) {
    case SHIP_PILOT_ALIGN: return "align";
    case SHIP_PILOT_CLIMB: return "climb";
    case SHIP_PILOT_CRUISE: return "cruise";
    case SHIP_PILOT_BRAKE: return "brake";
    default: return "off";
    }
}

void ShipReleaseAutopilot(void)
{
    if (!ShipAutomaticFlight()) return;
    shipRuntime.autopilot = (ShipAutopilot){0};
    shipRuntime.driveMode = SHIP_DRIVE_MANEUVER;
    shipRuntime.cruiseSetSpeed = shipRuntime.targetSpeed = 0;
}

bool ShipSetAutopilot(const ActorBody *pilot, bool enabled)
{
    if (!pilot || !WorldFlightActive() || !shipRuntime.driving) return false;
    if (!enabled) {
        if (!ShipAutopilotActive()) return true;
        GameNoticePost("Waypoint cancelled. Braking.");
        return ShipBrake();
    }
    if (ShipAutopilotActive()) return true;
    if (ShipLandingAssistActive()) {
        GameNoticePost("Cancel landing with U before waypoint flight.");
        return false;
    }
    WorldSurfaceContext surface = WorldCurrentSurfaceContext();
    MapFlightGuidance nav = MapMarkersFlightGuidance(surface, pilot, 0);
    if (!nav.hasBearing) {
        GameNoticePost(!nav.target.id ? "Select a waypoint on the Homeworld map first." :
                       nav.overhead ? "Already over this waypoint." :
                       "No unique course. Select an intermediate waypoint.");
        return false;
    }
    if (!ShipSetSurfaceCruise(0)) {
        GameNoticePost("Refuel before starting waypoint flight.");
        return false;
    }
    // Long routes need the higher atmospheric speed envelope. For a local
    // flight retain the pilot's height unless the route requires a climb.
    float altitude = nav.distance > 80000 ? 50000 : nav.distance > 12000 ? 2400 : 400;
    shipRuntime.autopilot = (ShipAutopilot){
        .phase = SHIP_PILOT_ALIGN, .marker = nav.target.id, .body = surface.bodyId,
        .x = nav.target.x, .z = nav.target.z, .altitude = fmaxf(altitude, pilot->position.y)
    };
    GameNoticePost("Waypoint engaged. G brakes. Steer to take over.");
    return true;
}

// Look ahead on the reference sphere. A missing profile is not open sky.
// This plans the climb. Actual edits, fine colliders and pending cells still
// go through the ordinary hull sweep on every frame, including ascent.
static bool SurveyCourse(ShipAutopilot *ap, const ActorBody *pilot,
                         WorldSurfaceContext surface, float bearing, float range,
                         float speedLimit)
{
    if (pilot->position.y >= SURFACE_MAX_Y_EXCLUSIVE || shipRuntime.travelled < ap->nextSurvey)
        return true;
    SurfaceMapProjection point = SurfaceProjectMapCoordinates(
        (double)surface.originX + pilot->position.x + pilot->surfaceRemainder.x,
        (double)surface.originZ + pilot->position.z + pilot->surfaceRemainder.z);
    SurfacePose start;
    if (!SurfacePoseFromGeographic(surface.bodyId, point.longitude, point.latitude,
                                   0, bearing, 0, &start)) return false;
    // Preserve the 112 m spacing and the explorer's minimum lookahead.
    // Reserve a resurvey interval and one maximum tick before braking.
    float stop = ShipFlightStopDistance(ShipCurrentSurfaceDrive(), speedLimit);
    int samples = (int)ceilf(fmaxf(896, stop + 64 + .25f * speedLimit) / 112);
    for (int i = 0; i <= samples; ++i) {
        float ahead = fminf(range, i * 112.0f);
        SurfacePose sample;
        SurfaceAddress cell;
        SurfaceContractSample terrain;
        if (!SurfacePoseDisplace(&start, 0, ahead, 0, &sample) ||
            !SurfaceCellFromPoint(surface.bodyId, sample.position, &cell)) return false;
        // Query above local roofs to include the refined tree canopy bound.
        cell.radial = 2200;
        if (!SurfaceContractSampleAt(WorldCurrentSurfaceContract(), cell, &terrain) ||
            terrain.openSkyRadial <= 0) return false;
        int sky = terrain.openSkyRadial;
        for (int j = terrain.layers.cavities; j < terrain.layers.count; ++j) {
            if (terrain.layers.spans[j].high > sky) sky = terrain.layers.spans[j].high;
        }
        ap->altitude = fmaxf(ap->altitude, sky + 96.0f);
        if (ahead >= range) break;
    }
    ap->nextSurvey = shipRuntime.travelled + 64;
    return true;
}

// Invert the actual drive's two-part stopping curve, retaining one tick
// of distance for the new velocity before the next command is available.
static float ApproachSpeed(float distance, float limit, float dt)
{
    if (distance <= 0) return 0;
    const ShipSurfaceDrive *drive = ShipCurrentSurfaceDrive();
    float low = 0, high = limit;
    if (ShipFlightStopDistance(drive, limit) + dt * limit <= distance) return limit;
    for (int i = 0; i < 20; ++i) {
        float v = (low + high) * .5f;
        if (ShipFlightStopDistance(drive, v) + dt * v <= distance) low = v;
        else high = v;
    }
    return low;
}

// Leave a quarter metre for final settlement. Vertical speed below the
// docking limit is intentional at contact, including on the longest tick.
static const float settleSpeed = .30f;
static const float settleHeight = .25f;

static const char *LandingObstacle(const ShipApproach *scan)
{
    if (!scan->active || scan->below == FLIGHT_PENDING || scan->pad == FLIGHT_PAD_PENDING)
        return "Landing terrain unavailable.";
    if (scan->below != FLIGHT_SOLID) return "Move within 64 m of a landing site.";
    if (scan->drift != 0 || scan->descent < 0) return "Brake to a hover before landing.";
    if (scan->descent > settleSpeed &&
        ShipFlightStopDistance(ShipCurrentSurfaceDrive(), scan->descent) + .15f > scan->clearance)
        return "Descent too fast. Brake now.";
    if (scan->pad == FLIGHT_PAD_WET) return "Landing path contains liquid.";
    if (scan->pad != FLIGHT_PAD_READY) return "Need level ground and a safe exit.";
    return NULL;
}

static int PadHeight(const ActorBody *pilot, float clearance)
{
    return (int)round((double)pilot->position.y + pilot->surfaceRemainder.y - clearance);
}

bool ShipSetLandingAssist(const ActorBody *pilot, bool enabled)
{
    if (!pilot || !WorldFlightActive() || !shipRuntime.driving) return false;
    if (enabled == ShipLandingAssistActive()) return true;
    if (!enabled) {
        GameNoticePost("Landing cancelled. Braking.");
        return ShipBrake();
    }
    if (ShipAutopilotActive()) {
        GameNoticePost("Cancel waypoint flight with G before landing.");
        return false;
    }
    ShipApproach scan = ShipScanApproach(pilot);
    const char *reason = LandingObstacle(&scan);
    if (reason || scan.clearance <= 0) {
        GameNoticePost(reason ? reason : "Already on the ground.");
        return false;
    }
    if (!ShipSetSurfaceCruise(0)) {
        GameNoticePost("Refuel before landing.");
        return false;
    }
    shipRuntime.autopilot = (ShipAutopilot){
        .phase = SHIP_PILOT_DESCEND, .padHeight = PadHeight(pilot, scan.clearance)
    };
    GameNoticePost("Landing engaged. U brakes. Steer to take over.");
    return true;
}

static void PrepareLanding(const ActorBody *pilot, float dt)
{
    ShipAutopilot *ap = &shipRuntime.autopilot;
    ShipApproach scan = ShipScanApproach(pilot);
    const char *reason = LandingObstacle(&scan);
    if (reason || PadHeight(pilot, scan.clearance) != ap->padHeight) {
        ShipBrake();
        GameNoticePost(reason ? reason : "Landing surface changed. Braking.");
        return;
    }
    float gap = scan.clearance;
    ap->phase = gap <= 2 ? SHIP_PILOT_FLARE : SHIP_PILOT_DESCEND;
    float speed = ApproachSpeed(gap - settleHeight, fminf(12, 1.5f * gap), dt);
    shipRuntime.cruiseSetSpeed = fmaxf(settleSpeed, speed);
    ap->command = (Vector3){0, -shipRuntime.cruiseSetSpeed, 0};
}

void ShipLandingContact(const ActorBody *pilot, float speed)
{
    // An unexpected obstruction or a streaming boundary is never a landing.
    bool landed = false;
    if (ShipHullContact() && speed >= 0 && speed <= settleSpeed &&
        PadHeight(pilot, 0) == shipRuntime.autopilot.padHeight) {
        ShipApproach scan = ShipScanApproach(pilot);
        landed = scan.landing == SHIP_LANDING_READY && scan.pad == FLIGHT_PAD_READY &&
                 scan.clearance >= 0 && scan.clearance < .01f;
    }
    ShipReleaseAutopilot();
    if (landed) ShipEmitTouchdownDust(pilot);
    GameNoticePost(landed ? "Touchdown. E to disembark." : "Landing interrupted. Check terrain.");
}

void ShipPrepareAutopilot(ActorBody *pilot, float dt, float speedLimit)
{
    if (ShipLandingAssistActive()) {
        PrepareLanding(pilot, dt);
        return;
    }
    ShipAutopilot *ap = &shipRuntime.autopilot;
    WorldSurfaceContext surface = WorldCurrentSurfaceContext();
    MapFlightGuidance nav = MapMarkersFlightGuidance(surface, pilot, 0);
    if (ap->marker != nav.target.id || ap->body != surface.bodyId ||
        ap->x != nav.target.x || ap->z != nav.target.z || (!nav.hasBearing && !nav.overhead)) {
        ShipBrake();
        GameNoticePost("Waypoint changed. Braking.");
        return;
    }
    ap->command = Vector3Zero();
    shipRuntime.cruiseSetSpeed = 0;
    float speed = Vector3Length(pilot->velocity);
    if (nav.overhead) {
        ap->phase = SHIP_PILOT_BRAKE;
        if (speed == 0) {
            ShipReleaseAutopilot();
            GameNoticePost("Waypoint reached. Holding above target.");
        }
        return;
    }
    float bearing = pilot->yaw - nav.turnRadians;
    float step = 2.2f * ShipCurrentSurfaceDrive()->vectoring * dt;
    pilot->yaw -= Clamp(nav.turnRadians, -step, step);
    pilot->pitch -= Clamp(pilot->pitch, -step, step);
    // Settle any incoming drift before sampling the route or lifting off.
    if (ap->phase == SHIP_PILOT_ALIGN && speed > 0) return;
    if (ap->phase != SHIP_PILOT_CLIMB &&
        !SurveyCourse(ap, pilot, surface, bearing, nav.distance, speedLimit)) {
        ShipBrake();
        GameNoticePost("Route terrain unavailable. Braking.");
        return;
    }
    float rise = ap->altitude - pilot->position.y - pilot->surfaceRemainder.y;
    if (rise > .5f || pilot->velocity.y != 0) {
        ap->phase = SHIP_PILOT_CLIMB;
        // Stop horizontal motion first so that the lift cannot drag the
        // ship into a steep slope. Never descend onto an unknown surface.
        if (pilot->velocity.x != 0 || pilot->velocity.z != 0) return;
        float lift = rise > .5f ? ApproachSpeed(rise, speedLimit, dt) : 0;
        ap->command.y = shipRuntime.cruiseSetSpeed = lift;
        return;
    }
    if (ap->phase == SHIP_PILOT_ALIGN && (fabsf(nav.turnRadians) > .01f || pilot->pitch != 0))
        return;
    double radius = (double)SURFACE_RADIUS_BLOCKS + pilot->position.y + pilot->surfaceRemainder.y;
    float distance = (float)((nav.distance - 2) * radius / SURFACE_MAP_RADIUS);
    float set = ApproachSpeed(distance, speedLimit, dt);
    ap->phase = set < speed ? SHIP_PILOT_BRAKE : SHIP_PILOT_CRUISE;
    shipRuntime.cruiseSetSpeed = set;
    ap->command = (Vector3){sinf(bearing) * set, 0, cosf(bearing) * set};
}
