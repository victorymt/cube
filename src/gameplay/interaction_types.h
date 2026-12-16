#ifndef VOXELCRAFT_INTERACTION_TYPES_H
#define VOXELCRAFT_INTERACTION_TYPES_H

#include "world/world_location.h"
#include "world/subvoxel_scene.h"

#include <stdbool.h>

typedef struct HitResult {
    bool hit;
    int x;
    int y;
    int z;
    int nx;
    int ny;
    int nz;
    float distance;
    bool hasAddress;
    bool landedHull;
    WorldBlockAddress address;
    WorldBlockSide enteringSide;
    SurfaceAddress treeRoot;
    SubvoxelHit fine; /* revision zero on ordinary terrain */
} HitResult;

#endif
