#ifndef VOXELCRAFT_FLIGHT_MOTION_H
#define VOXELCRAFT_FLIGHT_MOTION_H

#include "world/actor_motion.h"

typedef enum FlightContact {
    FLIGHT_CLEAR,
    FLIGHT_SOLID,
    FLIGHT_PENDING,
    FLIGHT_INVALID
} FlightContact;

// Only active on physical Homeworld surfaces. The body origin is the
// bottom of a level hull. Position, bearing and velocity travel together.
bool WorldFlightActive(void);
FlightContact WorldFlightTravel(ActorBody *body, const ActorCollider *hull, Vector3 delta,
                                double *travelled);
FlightContact WorldFlightMove(ActorBody *body, const ActorCollider *hull, Vector3 delta);
FlightContact WorldFlightClearance(const ActorBody *body, const ActorCollider *hull);

#endif
