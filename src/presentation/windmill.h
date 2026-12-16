#ifndef VOXELCRAFT_WINDMILL_H
#define VOXELCRAFT_WINDMILL_H

#include "presentation/surface_draw_view.h"
#include "world/chunks.h"

typedef struct WindmillView {
    int visible, shadows;
    SurfaceAddress nearest;
    Vector3 hub;
    float angle, speed;
} WindmillView;

void WindmillInit(void);
void WindmillShutdown(void);
void WindmillPrepare(bool home, double seconds);
void WindmillDraw(int slot, const SurfaceDrawView *view, bool shadow, Color tint,
                  ChunkRenderCoverageStats *coverage);
WindmillView WindmillSnapshot(void);

double WindmillSpeed(float wind);
Matrix WindmillRotor(Matrix tower, Vector3 pivot, float angle);

#endif
