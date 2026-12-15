#ifndef VOXELCRAFT_HOME_TREE_QUERY_H
#define VOXELCRAFT_HOME_TREE_QUERY_H
#include "world/subvoxel_scene.h"
#include "world/surface_geometry.h"

bool HomeTreeOwnsLog(SurfaceAddress cell, BlockType type);
bool HomeTreeSweep(const SurfacePose *feet, Vector3 half, Vector3 delta, double *fraction);
bool HomeTreeRay(SurfaceVector origin, SurfaceVector direction, double limit, SurfaceAddress *log,
                 SurfaceAddress *root, SubvoxelHit *hit, SurfaceGeometryHit *geometry);
#endif
