#ifndef VOXELCRAFT_TERRAIN_LITTORAL_INTERNAL_H
#define VOXELCRAFT_TERRAIN_LITTORAL_INTERNAL_H

#include "world/terrain.h"

// Homeworld only. Add a tidal cavity after drainage, before testing its roof.
void TerrainLittoralCave(uint32_t seed, Vector3 direction, int step, SurfaceTerrainSample *sample);
BlockType TerrainHeadlandRock(const SurfaceTerrainSample *sample, int radial);

#endif
