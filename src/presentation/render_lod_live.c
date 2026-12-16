#include "presentation/render_lod_live.h"
#include "world/surface_lod_cache.h"
#include "presentation/render_horizon.h"
#include "world/surface_lod.h"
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
    const SurfaceLodSources *window = SurfaceLodWindow(camera, LIVE_LOD_RADIUS, SurfaceHorizonRange(), stats);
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
            admitted ? (int)(local - ChunksView()) : -1, tile->distance};
    }
    return sources;
}
