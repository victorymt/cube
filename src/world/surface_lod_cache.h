#ifndef VOXELCRAFT_SURFACE_LOD_CACHE_H
#define VOXELCRAFT_SURFACE_LOD_CACHE_H

#include "world/chunks.h"
#include "world/surface_coverage.h"

// Pointers remain valid through both passes and the water sort.
typedef struct SurfaceLodSources {
    const Chunk *backup;
    Chunk *local;
    bool haloReady, held, hadOwner, previousLocal;
    bool *usesLocal;
    double distance, centerDistance;
} SurfaceLodSources;

const SurfaceLodSources *SurfaceLodWindow(Vector3 camera, int radius, int range,
                                         ChunkRenderCoverageStats *stats);
void SurfaceLodClearWindow(void);
#endif
