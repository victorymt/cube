#ifndef VOXELCRAFT_TERRAIN_PROVINCE_INTERNAL_H
#define VOXELCRAFT_TERRAIN_PROVINCE_INTERNAL_H

#include "world/terrain.h"

// Regional relief participates in drainage. The returned layer belongs to
// this column only and describes the uncut geological surface.
float TerrainProvinceAt(uint32_t seed, Vector3 direction, float elevation,
                        float continentalness, float detail, TerrainStrata *out);

// Exposed rifts and inland headlands share tilted beds. Return the lower
// edge of the current bed when a mesh needs to descend by whole layers.
enum { CLIFF_ROCK_DEPTH = 320 };

static inline int TerrainCliffShift(const SurfaceTerrainSample *s)
{
    return (int)(s->erosion*18);
}

static inline BlockType TerrainCliffRock(int radial, int shift, int *low)
{
    int bed = (radial + shift) % 121;
    if (low) *low = radial + shift < 17 ? SURFACE_MIN_Y
                  : radial - bed + (bed < 17 ? 0 : bed < 94 ? 17 : 94);
    return bed < 17 ? BLOCK_SHALE : bed < 94 ? BLOCK_LIMESTONE : BLOCK_GRANITE;
}

#endif
