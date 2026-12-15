#ifndef VOXELCRAFT_SUBVOXEL_MESH_H
#define VOXELCRAFT_SUBVOXEL_MESH_H

#include "raylib.h"
#include "world/subvoxel.h"

/* The caller owns the CPU arrays. Use UnloadMesh after use or transfer them
 * to a model. The mesh origin is on the sphere at the given physical radius. */
Mesh SubvoxelBuildMesh(const SubvoxelVolume *volume, SubvoxelBox bounds, double radius);

#endif
