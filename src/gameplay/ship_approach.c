#include "gameplay/ship_approach.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/ship_internal.h"

#include "raymath.h"

#include <math.h>

// Travel includes the same small contact margin as real movement. Only the
// trial body moves. Unpublished cells cannot provide a measured distance.
static FlightContact Scan(const ActorBody *body, Vector3 delta, float *distance)
{
    ActorBody trial = *body;
    double travelled;
    FlightContact hit = WorldFlightTravel(&trial, &ShipHull, delta, &travelled);
    if (hit == FLIGHT_SOLID) *distance = (float)travelled;
    return hit;
}

ShipApproach ShipScanApproach(const ActorBody *pilot)
{
    ShipApproach scan = {.below = FLIGHT_INVALID, .path = FLIGHT_INVALID,
                         .clearance = -1, .impactDistance = -1, .impactSeconds = -1};
    if (!pilot || !ShipIsDriving() || !WorldFlightActive()) return scan;
    Vector3 v = pilot->velocity;
    float speed = Vector3Length(v);
    if (!isfinite(speed)) return scan;
    scan.active = true;
    scan.descent = -v.y;
    scan.drift = hypotf(v.x, v.z);
    scan.below = Scan(pilot, (Vector3){0, -SHIP_SCAN_METRES, 0}, &scan.clearance);
    if (scan.below == FLIGHT_SOLID && scan.clearance <= SHIP_DOCK_DROP) {
        LandedHull parked;
        ActorBody passenger;
        scan.landing = ShipCheckLanding(pilot, &parked, &passenger);
    }
    if (speed == 0) return scan;

    // Allow half a second for pilot reaction, then preview another second
    // beyond that warning. A radial descent can reuse the entire down scan.
    float warning = ShipFlightStopDistance(&ShipExplorerDrive, speed) + .5f * speed;
    if (v.y < 0 && v.x == 0 && v.z == 0) {
        scan.pathRange = SHIP_SCAN_METRES;
        scan.path = scan.below;
        scan.impactDistance = scan.clearance;
    } else {
        scan.pathRange = fminf(SHIP_SCAN_METRES, warning + speed);
        Vector3 delta = Vector3Scale(v, scan.pathRange / speed);
        scan.path = Scan(pilot, delta, &scan.impactDistance);
    }
    if (scan.path == FLIGHT_SOLID) {
        scan.impactSeconds = scan.impactDistance / speed;
        scan.brakeNow = scan.impactDistance <= warning;
    }
    return scan;
}
