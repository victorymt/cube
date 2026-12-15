#ifndef VOXELCRAFT_RENDER_HORIZON_H
#define VOXELCRAFT_RENDER_HORIZON_H

#include "presentation/render_lod_live.h"

void PrepareSurfaceHorizon(const Camera3D *camera, const LiveLodColumn *live, int count,
                           ChunkRenderCoverageStats *stats);
void DrawSurfaceHorizon(bool water, Color tint, ChunkRenderCoverageStats *stats);
int SurfaceHorizonRange(void);
void ConfigureSurfaceHorizon(int distance, int detail);
void ResetSurfaceHorizon(void);
#endif
