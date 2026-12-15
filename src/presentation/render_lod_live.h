#ifndef VOXELCRAFT_RENDER_LOD_LIVE_H
#define VOXELCRAFT_RENDER_LOD_LIVE_H

#include "world/chunks.h"

enum { LIVE_LOD_RADIUS = 12 };
typedef struct LiveLodColumn {
    const Chunk *source;
    int landmarkSlot;
    double distance;
} LiveLodColumn;

// Valid until the next prepare. Shadow, solid and sorted water share this list.
const LiveLodColumn *PrepareLiveLod(Vector3 camera, int distance,
                                   ChunkRenderCoverageStats *stats, int *count);
void ResetLiveLod(void);
void DelayLiveLod(int frames);
#endif
