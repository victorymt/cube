#ifndef VOXELCRAFT_COASTAL_ROCK_RENDER_H
#define VOXELCRAFT_COASTAL_ROCK_RENDER_H
#include "presentation/surface_draw_view.h"
#include "world/chunks.h"

typedef struct CoastalRockView {
    int visible, shadows, nearCount, previews;
    SurfaceAddress nearest;
    Vector3 center;
} CoastalRockView;

bool CoastalRockInit(void);
void CoastalRockShutdown(void);
void CoastalRockPrepare(bool home);
void CoastalRockDraw(int index, const SurfaceDrawView *view, bool shadow, Color tint,
                     ChunkRenderCoverageStats *coverage);
void MicroRockDraw(const SurfaceDrawView *view, bool shadow, Color tint, ChunkRenderCoverageStats *coverage);
void CoastalRockPreview(Vector3 corner, float size, Vector3 camera, bool *far,
                        bool shadow, Color tint, ChunkRenderCoverageStats *coverage);
CoastalRockView CoastalRockSnapshot(void);
#endif
