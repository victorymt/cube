#ifndef VOXELCRAFT_RENDER_MONUMENT_H
#define VOXELCRAFT_RENDER_MONUMENT_H

#include "world/chunks.h"

void RenderMonuments(const Camera3D *camera, bool shadow, Color tint,
                      ChunkRenderCoverageStats *stats);
void RenderMonumentsShutdown(void);

#endif
