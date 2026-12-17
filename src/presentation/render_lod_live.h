#ifndef VOXELCRAFT_RENDER_LOD_LIVE_H
#define VOXELCRAFT_RENDER_LOD_LIVE_H

#include "world/chunks.h"
#include "world/terrain_layers.h"
#include <math.h>

enum { LIVE_LOD_RADIUS = 12 };
typedef struct LiveLodColumn {
    const Chunk *source;
    int landmarkSlot;
    double distance;
    bool local, deferred;
} LiveLodColumn;

// The ground datum stays independent of every floating bed. A camera
// approaching the underside needs the same detail as a pilot landing above.
static inline float SurfaceLiveClearance(float eye, float ground, const TerrainLayers *layers)
{
    float distance = eye-fmaxf(HOME_SEA_LEVEL,ground);
    for (int i=layers->cavities; i<layers->count; ++i) {
        TerrainLayer rock = layers->spans[i];
        float gap = fmaxf(rock.low-eye, eye-rock.high);
        distance = fminf(distance,fmaxf(0,gap));
    }
    return distance;
}

// Pull the boundary inward gradually as the camera gains clearance.
static inline int SurfaceLiveRadius(float clearance)
{
    if (clearance < 320) return LIVE_LOD_RADIUS;
    if (clearance >= 1280) return 0;
    return LIVE_LOD_RADIUS - (int)((clearance-320)/80);
}

// Valid until the next prepare. Shadow, solid and sorted water share this list.
// Clearance is infinite when orbital views skip the terrain sample.
LiveLodColumn *PrepareLiveLod(Vector3 camera, int distance,
                              ChunkRenderCoverageStats *stats, int *count, float *clearanceOut);
void ResetLiveLod(void);
void DelayLiveLod(int frames);
#endif
