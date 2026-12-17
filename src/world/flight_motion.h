#ifndef VOXELCRAFT_FLIGHT_MOTION_H
#define VOXELCRAFT_FLIGHT_MOTION_H

#include "world/actor_motion.h"

typedef enum FlightContact {
    FLIGHT_CLEAR,
    FLIGHT_SOLID,
    FLIGHT_PENDING,
    FLIGHT_INVALID
} FlightContact;

typedef enum FlightPad {
    FLIGHT_PAD_OFF,
    FLIGHT_PAD_READY,
    FLIGHT_PAD_BLOCKED,
    FLIGHT_PAD_WET,
    FLIGHT_PAD_PENDING
} FlightPad;

// Check every column under a prospective touchdown and up through the
// vertical approach. Requires full, level support and a dry corridor.
FlightPad WorldFlightPad(const SurfacePose *feet, const ActorCollider *hull, float drop);

// Only active on physical Homeworld surfaces. The body origin is the
// bottom of a level hull. Position, bearing and velocity travel together.
bool WorldFlightActive(void);
FlightContact WorldFlightTravel(ActorBody *body, const ActorCollider *hull, Vector3 delta,
                                double *travelled);
FlightContact WorldFlightMove(ActorBody *body, const ActorCollider *hull, Vector3 delta);
FlightContact WorldFlightClearance(const ActorBody *body, const ActorCollider *hull);

#endif
