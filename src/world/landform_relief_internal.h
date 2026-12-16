#ifndef VOXELCRAFT_LANDFORM_RELIEF_INTERNAL_H
#define VOXELCRAFT_LANDFORM_RELIEF_INTERNAL_H

#include "world/landform_model.h"

bool LandformTraceValleys(LandformAtlas *atlas, const LandformBuildInput *input);
LandformSample LandformValleyAt(const LandformAtlas *atlas, SurfaceAddress anchor,
                                Vector3 direction, LandformSample terrain);

#endif
