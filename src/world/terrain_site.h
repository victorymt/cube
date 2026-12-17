#ifndef VOXELCRAFT_TERRAIN_SITE_H
#define VOXELCRAFT_TERRAIN_SITE_H

#include "world/terrain_cube.h"

// Natural Homeworld column before vegetation, edits, or transient weather.
typedef struct TerrainSite {
    TerrainProvinceKind province;
    int groundY;
    BlockType ground, below; // At groundY and eight metres below it, including voids.
    uint32_t watershed;
    float catchment; // Upstream drainage area in square metres.
    float slope;     // Steepest absolute rise/run across the four cell edges.
    float moisture;  // Long-term near-surface moisture in [0,1].
} TerrainSite;

// Ignores address.radial. Requires a varied Homeworld cube context.
bool TerrainSiteAt(const TerrainCubeContext *context, SurfaceAddress address, TerrainSite *out);

#endif
