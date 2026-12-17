#include "presentation/render_lod_live.h"
#include "gameplay/ship.h"
#include "world/surface_lod_cache.h"
#include "presentation/render_horizon.h"
#include "world/surface_lod.h"
#include "world/surface_contract.h"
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

LiveLodColumn *PrepareLiveLod(Vector3 camera, int distance,
                              ChunkRenderCoverageStats *stats, int *count, float *clearanceOut)
{
    static LiveLodColumn sources[SURFACE_COVERAGE_MAX_CANDIDATES];
    *count = 0;
    // Use clearance rather than sea-level altitude on a high plateau.
    // No column-sized meshes are useful in orbit, except explicit edits.
    float clearance = camera.y - 10240;
    *clearanceOut = INFINITY;
    if (camera.y <= 11500) {
        SurfaceContractSample sample = {0};
        WorldSurfaceSampleAt((int)floorf(camera.x),(int)floorf(camera.z),&sample);
        clearance = SurfaceLiveClearance(camera.y,roundf(sample.elevation),&sample.layers);
        *clearanceOut = clearance;
    }
    int radius = SurfaceLiveRadius(clearance);
    if (ShipIsDriving()) {
        float speed = ShipRelativeSpeed();
        // Reduce the number of exact rows crossing the edge per second.
        // Collision and edited columns remain independent of this radius.
        int cap = (int)ceilf(fmaxf(4, LIVE_LOD_RADIUS*40 / fmaxf(40,speed)));
        if (radius>cap) radius=cap;
    }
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
        sources[(*count)++] = (LiveLodColumn){ready ? local : tile->backup,
            admitted ? (int)(local - ChunksView()) : -1, tile->distance,
            .local = ready};
    }
    return sources;
}
