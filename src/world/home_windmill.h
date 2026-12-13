#ifndef VOXELCRAFT_HOME_WINDMILL_H
#define VOXELCRAFT_HOME_WINDMILL_H

#include "world/chunk_types.h"

bool HomeWindmillCandidate(const Chunk *chunk, uint32_t seed, uint32_t *hash);
/* Local north (+1), south (-1), or no usable shelf (0). */
int HomeWindmillSite(const Chunk *chunk, SurfaceAddress *address);

#endif
