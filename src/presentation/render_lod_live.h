#ifndef VOXELCRAFT_RENDER_LOD_LIVE_H
#define VOXELCRAFT_RENDER_LOD_LIVE_H

#include "world/chunks.h"

enum { LIVE_LOD_RADIUS = 12 };
typedef struct LiveLodColumn {
    const Chunk *source;
    int landmarkSlot;
    double distance;
    bool local, deferred;
} LiveLodColumn;

// Pull the boundary inward gradually as the camera gains clearance.
static inline int SurfaceLiveRadius(float clearance)
{
    if (clearance < 320) return LIVE_LOD_RADIUS;
    if (clearance >= 1280) return 0;
    return LIVE_LOD_RADIUS - (int)((clearance-320)/80);
}

// Valid until the next prepare. Shadow, solid and sorted water share this list.
LiveLodColumn *PrepareLiveLod(Vector3 camera, int distance,
                                   ChunkRenderCoverageStats *stats, int *count);
void ResetLiveLod(void);
void DelayLiveLod(int frames);
#endif
