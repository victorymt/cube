#ifndef VOXELCRAFT_RENDER_MONUMENT_H
#define VOXELCRAFT_RENDER_MONUMENT_H

#include "presentation/surface_draw_view.h"
#include "world/chunks.h"

void RenderMonuments(const SurfaceDrawView *view, bool shadow, Color tint,
                      ChunkRenderCoverageStats *stats);
void RenderMonumentsShutdown(void);

#endif
