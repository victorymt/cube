#ifndef VOXELCRAFT_SHIP_APPROACH_H
#define VOXELCRAFT_SHIP_APPROACH_H

#include "gameplay/ship_docking.h"

enum { SHIP_SCAN_METRES = 64 };

typedef struct ShipApproach {
    bool active;
    FlightContact below, path;
    float clearance;      // free drop for the whole hull, -1 without a solid return
    float descent;        // radial speed, positive down
    float drift;          // speed in the tangent plane
    float pathRange;      // extent of this scan, zero at rest
    float impactDistance; // distance along the current velocity, -1 without a hit
    float impactSeconds;  // constant velocity estimate, -1 without a hit
    bool brakeNow;
    ShipLanding landing;
    FlightPad pad;        // dry support under the whole hull and a safe exit
} ShipApproach;

// Read-only. Uses the same physical hull and terrain availability as flight.
ShipApproach ShipScanApproach(const ActorBody *pilot);

#endif
