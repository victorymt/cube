#ifndef VOXELCRAFT_MONUMENT_TRAFFIC_H
#define VOXELCRAFT_MONUMENT_TRAFFIC_H

#include "world/monument_shape.h"

enum { MONUMENT_CONVOY = 3 };
struct TerrainCubeContext;
bool MonumentFlightClear(const struct TerrainCubeContext *ctx, const MonumentSite *site);
int MonumentConvoy(const MonumentSite *site, double seconds, Matrix *transforms);
void MonumentCourier(MonumentShape *shape);

#endif
