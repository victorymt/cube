#ifndef VOXELCRAFT_TERRAIN_MOUNTAINS_INTERNAL_H
#define VOXELCRAFT_TERRAIN_MOUNTAINS_INTERNAL_H

#include "raylib.h"
#include <stdint.h>

// Uplift the inland baseline before the drainage atlas cuts channels.
float TerrainMountainElevation(uint32_t seed, Vector3 direction, float base,
                               float continentalness, float detail);

#endif
