#include "presentation/render_lod_live.h"
#include "world/surface_lod_cache.h"
#include "presentation/render_horizon.h"
#include "world/surface_lod.h"
#include "world/world_environment.h"
#include <math.h>
#include <stddef.h>

static int delay;

void DelayLiveLod(int frames)
{
    delay = frames;
    ChunksDebugDelayUpload(NULL, 0);
}

void ResetLiveLod(void)
{
    SurfaceLodClearWindow();
    delay = 0;
}

const LiveLodColumn *PrepareLiveLod(Vector3 camera, int distance,
                                   ChunkRenderCoverageStats *stats, int *count)
{
    static LiveLodColumn sources[SURFACE_COVERAGE_MAX_CANDIDATES];
    *count = 0;
    // Use clearance rather than sea-level altitude on a high plateau.
    // No column-sized meshes are useful in orbit, except explicit edits.
    float clearance = camera.y > 11500 ? camera.y - 10240 :
        camera.y - fmaxf(HOME_SEA_LEVEL,
            WorldSurfaceHeightAt((int)floorf(camera.x),(int)floorf(camera.z)));
    int radius = SurfaceLiveRadius(clearance);
    const SurfaceLodSources *window = SurfaceLodWindow(camera, radius,
        SurfaceHorizonRangeAt(camera.y), stats);
    if (!window) return NULL;
    for (unsigned i = 0; i < stats->liveRequested; i++) {
        const SurfaceLodSources *tile = &window[i];
        if (!tile->backup) continue; // The horizon still owns this footprint.
        Chunk *local = tile->local;
        bool admitted = local && local->loaded && ChunkWithinCoverageAdmission(local) &&
                        ChunkWithinDrawDistance(local, camera, distance);
        bool ready = admitted && tile->haloReady && SurfaceLodCanPublish(local, tile->backup);
        if (delay && ready && tile->centerDistance > 30 && ChunksDebugDelayUpload(local, delay)) {
            delay = 0;
            ready = false;
        }
        if (!ready && tile->held) stats->liveHeld++;
        if (tile->hadOwner && tile->previousLocal != ready) stats->liveChanges++;
        *tile->usesLocal = ready;
        if (ready) stats->liveLocal++;
        else stats->liveBackup++;
        sources[(*count)++] = (LiveLodColumn){ready ? local : tile->backup,
            admitted ? (int)(local - ChunksView()) : -1, tile->distance,
            tile->distance >= (radius-2)*CHUNK_SIZE && tile->distance <= radius*CHUNK_SIZE};
    }
    return sources;
}
