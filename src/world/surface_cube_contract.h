#ifndef VOXELCRAFT_WORLD_SURFACE_CUBE_CONTRACT_H
#define VOXELCRAFT_WORLD_SURFACE_CUBE_CONTRACT_H

#include "world/surface_contract.h"
#include "world/terrain_types.h"
#include "world/world_surface_snapshot.h"

#include <stdint.h>

SurfaceContract *SurfaceCubeContractCreate(
    const WorldSurfaceSnapshot *snapshot, TerrainMode mode, uint64_t generation);

/* Borrowed only while the contract is installed. */
struct TerrainCubeContext;
const struct TerrainCubeContext *SurfaceCubeContractTerrain(const SurfaceContract *contract);

#endif
