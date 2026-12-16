#ifndef VOXELCRAFT_RENDER_HORIZON_H
#define VOXELCRAFT_RENDER_HORIZON_H

#include "presentation/render_lod_live.h"

void PrepareSurfaceHorizon(const Camera3D *camera, const LiveLodColumn *live, int count,
                           ChunkRenderCoverageStats *stats);
void DrawSurfaceHorizon(bool water, Color tint, ChunkRenderCoverageStats *stats);
void DrawSurfaceHorizonShadows(ChunkRenderCoverageStats *stats);
Matrix SurfaceHorizonFrame(void);
int SurfaceHorizonRangeAt(float altitude);
bool SurfaceHorizonVisible(const Camera3D *camera, Vector3 center, float radius);
void ConfigureSurfaceHorizon(int distance, int detail);
void ResetSurfaceHorizon(void);
#endif
