#ifndef VOXELCRAFT_TERRAIN_CUBE_STRUCTURES_H
#define VOXELCRAFT_TERRAIN_CUBE_STRUCTURES_H

#include "world/terrain_cube.h"

typedef bool (*TerrainCubeStructureWriter)(void *data, SurfaceAddress cell,
                                           BlockType block);

bool TerrainCubeVisitStructures(const TerrainCubeContext *context,
                                SurfaceCubeChunkKey target, int minY, int maxY,
                                TerrainCubeStructureWriter write, void *data);

#endif
