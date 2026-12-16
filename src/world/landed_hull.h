#ifndef VOXELCRAFT_LANDED_HULL_H
#define VOXELCRAFT_LANDED_HULL_H

#include "world/flight_motion.h"

// A deployed surface vehicle remains in planet coordinates as the local
// map rebases. Its axes match the level envelope used during flight.
typedef struct LandedHull {
    SurfacePose feet;
    ActorCollider size;
    float yaw;
} LandedHull;

// Save the parked craft even after travelling to another world.
const LandedHull *WorldStoredHull(void);
const LandedHull *WorldLandedHull(void);
void WorldInstallLandedHull(const LandedHull *hull);
bool WorldHullToActor(const LandedHull *hull, ActorBody *body);
bool WorldHullFromActor(const ActorBody *body, const ActorCollider *size, LandedHull *hull);
bool WorldHullInView(const LandedHull *hull, Vector3 eye, Vector3 *offset);
bool WorldHullSweep(const SurfacePose *feet, Vector3 half, Vector3 delta, double *fraction);
bool WorldHullRay(SurfaceVector origin, SurfaceVector direction, double range, double *distance);

// Check a short controlled descent and support below the landing gear.
// A non-NULL passenger also requires a reachable, supported way off the deck.
bool WorldFindTouchdown(const ActorBody *body, const ActorCollider *size,
                        const ActorCollider *walker, float drop,
                        LandedHull *hull, ActorBody *passenger);

#endif
