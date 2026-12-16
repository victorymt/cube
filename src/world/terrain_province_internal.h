#ifndef VOXELCRAFT_TERRAIN_PROVINCE_INTERNAL_H
#define VOXELCRAFT_TERRAIN_PROVINCE_INTERNAL_H

#include "world/terrain.h"

// Regional relief participates in drainage. The returned layer belongs to
// this column only and describes the uncut geological surface.
float TerrainProvinceAt(uint32_t seed, Vector3 direction, float elevation,
                        float continentalness, float detail, TerrainStrata *out);

#endif
