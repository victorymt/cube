#ifndef VOXELCRAFT_SURFACE_FAR_INTERNAL_H
#define VOXELCRAFT_SURFACE_FAR_INTERNAL_H

#include "world/surface_far.h"
#include <stddef.h>

// Standalone compiles without a generator fingerprint must bypass disk I/O.
#ifndef FAR_SAMPLE_SHA256
#define FAR_SAMPLE_SHA256 NULL
#endif

bool FarSamplePatch(FarPatch *patch, const struct TerrainCubeContext *terrain,
                    const char *sampler);

#ifdef CHUNKS_TESTING
// Build one projected cell on the CPU with the specified four neighbour strides.
void FarTestCell(const struct TerrainCubeContext *terrain, SurfaceAddress a, int step,
                 FarCell cell, const int edges[4], SurfaceVector *anchor, Mesh *land, Mesh *water);
#endif

#endif
