#ifndef VOXELCRAFT_TERRAIN_GLACIER_INTERNAL_H
#define VOXELCRAFT_TERRAIN_GLACIER_INTERNAL_H

// In the warped province frame x increases down-valley. Return signed
// relief above the inherited surface, including the surviving ice column.
float TerrainGlacierRelief(float x, float z, float rank, float rough, float detail,
                           float base, float fade, float latitudeY, float *ice);

#endif
