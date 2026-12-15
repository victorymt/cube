#ifndef VOXELCRAFT_RENDER_HORIZON_H
#define VOXELCRAFT_RENDER_HORIZON_H

#include "world/world_lighting.h"

// The distant shell has no collision, streaming slots or editable cells.
// Returns the overlap radius in blocks, or zero until the shell is ready.
float DrawSurfaceHorizon(Vector3 camera, int distanceChunks,
                        const WorldLightingState *lighting);
void ResetSurfaceHorizon(void);

#endif
