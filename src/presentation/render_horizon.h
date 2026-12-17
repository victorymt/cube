#ifndef VOXELCRAFT_RENDER_HORIZON_H
#define VOXELCRAFT_RENDER_HORIZON_H

#include "presentation/render_lod_live.h"
#include "presentation/surface_draw_view.h"

void PrepareSurfaceHorizon(const SurfaceDrawView *view, LiveLodColumn *live, int count,
                           float clearance, ChunkRenderCoverageStats *stats);
void DrawSurfaceHorizon(bool water, Color tint, ChunkRenderCoverageStats *stats);
void DrawSurfaceHorizonShadows(ChunkRenderCoverageStats *stats);
Matrix SurfaceHorizonFrame(void);
int SurfaceHorizonRangeAt(float altitude);
bool SurfaceHorizonVisible(const Camera3D *camera, Vector3 center, float radius);
void ConfigureSurfaceHorizon(int distance, int detail);
void ResetSurfaceHorizon(void);
#endif
