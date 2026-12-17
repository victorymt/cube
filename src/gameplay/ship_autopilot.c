#include "gameplay/ship_internal.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/map_markers.h"
#include "core/game_notice.h"
#include "world/flight_motion.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"

#include <math.h>

bool ShipAutopilotActive(void) { return shipRuntime.autopilot.phase != SHIP_PILOT_OFF; }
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
    if (!ShipAutopilotActive()) return;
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
                         WorldSurfaceContext surface, float bearing, float range)
{
    if (pilot->position.y >= SURFACE_MAX_Y_EXCLUSIVE || shipRuntime.travelled < ap->nextSurvey)
        return true;
    SurfaceMapProjection point = SurfaceProjectMapCoordinates(
        (double)surface.originX + pilot->position.x + pilot->surfaceRemainder.x,
        (double)surface.originZ + pilot->position.z + pilot->surfaceRemainder.z);
    SurfacePose start;
    if (!SurfacePoseFromGeographic(surface.bodyId, point.longitude, point.latitude,
                                   0, bearing, 0, &start)) return false;
    // At the low-altitude limit of 280 m/s a full stop takes 624 m.
    // Resurvey after 64 m, leaving a margin before a newly seen ridge.
    for (int i = 0; i <= 8; ++i) {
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
    float low = 0, high = limit;
    if (ShipFlightStopDistance(&ShipExplorerDrive, limit) + dt * limit <= distance) return limit;
    for (int i = 0; i < 20; ++i) {
        float v = (low + high) * .5f;
        if (ShipFlightStopDistance(&ShipExplorerDrive, v) + dt * v <= distance) low = v;
        else high = v;
    }
    return low;
}

void ShipPrepareAutopilot(ActorBody *pilot, float dt, float speedLimit)
{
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
    float step = 2.2f * dt;
    pilot->yaw -= Clamp(nav.turnRadians, -step, step);
    pilot->pitch -= Clamp(pilot->pitch, -step, step);
    // Settle any incoming drift before sampling the route or lifting off.
    if (ap->phase == SHIP_PILOT_ALIGN && speed > 0) return;
    if (ap->phase != SHIP_PILOT_CLIMB && !SurveyCourse(ap, pilot, surface, bearing, nav.distance)) {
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
