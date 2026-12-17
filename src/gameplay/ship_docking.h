#ifndef VOXELCRAFT_SHIP_DOCKING_H
#define VOXELCRAFT_SHIP_DOCKING_H

#include "gameplay/ship.h"
#include "world/landed_hull.h"

#define SHIP_DOCK_DROP 1.5f

typedef enum ShipLanding {
    SHIP_LANDING_OUT_OF_RANGE,
    SHIP_LANDING_SLOW_DOWN,
    SHIP_LANDING_BLOCKED,
    SHIP_LANDING_READY
} ShipLanding;

// Test the hull, landing gear and passenger exit without deploying the ship.
ShipLanding ShipCheckLanding(const ActorBody *pilot, LandedHull *parked, ActorBody *passenger);
bool ShipDockSurface(ActorBody *pilot);
bool ShipDeploySurface(SurfaceAddress cell, const ActorBody *owner, bool commit,
                       Vector3 *preview);
bool ShipDockedTarget(Vector3 observer, ShipLocatorTarget *out);
bool ShipTakeDocked(ActorBody *pilot);
bool ShipStowDocked(void);
void ShipDrawDocked(Vector3 eye);
#endif
