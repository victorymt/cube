#ifndef VOXELCRAFT_RENDER_LOD_H
#define VOXELCRAFT_RENDER_LOD_H

#include "core/render_debug_mode.h"
#include "raylib.h"

// Standalone diagnostic pass. Called inside BeginDrawing, outside BeginMode3D.
bool DrawLodSample(Camera3D camera, RenderDebugMode mode);
void ResetLodSample(void);
#endif
