#ifndef VOXELCRAFT_SHIP_DOCKING_H
#define VOXELCRAFT_SHIP_DOCKING_H

#include "gameplay/ship.h"
#include "world/landed_hull.h"

bool ShipDockSurface(ActorBody *pilot);
bool ShipDeploySurface(SurfaceAddress cell, const ActorBody *owner, bool commit,
                       Vector3 *preview);
bool ShipDockedTarget(Vector3 observer, ShipLocatorTarget *out);
bool ShipTakeDocked(ActorBody *pilot);
bool ShipStowDocked(void);
void ShipDrawDocked(Vector3 eye);
#endif
