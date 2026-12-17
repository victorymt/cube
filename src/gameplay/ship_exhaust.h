#ifndef VOXELCRAFT_SHIP_EXHAUST_H
#define VOXELCRAFT_SHIP_EXHAUST_H

#include "gameplay/ship.h"

#include <stdint.h>

typedef struct ShipExhaustProfile {
    float intensity;
    float flameLength;
    float outerRadius;
    float particleRate;
    Color coreColor;
    Color outerColor;
} ShipExhaustProfile;

// Short-lived sparks use the hull frame, in metres. No map coordinates or
// inherited orbital velocity enter their integration.
typedef struct ShipExhaustSpark {
    Vector3 position, velocity;
    float age, lifetime, size;
    Color color;
} ShipExhaustSpark;

// Peak rate is 18 Hz, lifetime at most 0.26 s, four births per tick.
enum { SHIP_EXHAUST_CAPACITY = 10 };
typedef struct ShipExhaustTrail {
    ShipExhaustSpark sparks[SHIP_EXHAUST_CAPACITY];
    int count;
    unsigned nozzle;
    uint32_t random;
    float carry;
} ShipExhaustTrail;

Vector3 ShipExhaustNozzle(int index);
Vector3 ShipExhaustDirection(int index);
void ShipExhaustAdvance(ShipExhaustTrail *trail, float dt,
                        const ShipExhaustProfile *profile, float intensity);

ShipExhaustProfile ShipExhaustProfileFor(ShipDriveMode mode, float demand,
                                         float atmosphereDensity);
int ShipExhaustEmissionCount(float rate, float dt, float *carry,
                             int maximumPerFrame);
float ShipDustIntensity(float groundDistance, bool haveGround);

#endif
