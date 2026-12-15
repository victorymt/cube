#ifndef VOXELCRAFT_SURFACE_FAR_H
#define VOXELCRAFT_SURFACE_FAR_H

#include "world/surface_topology.h"
#include "world/block_type.h"

// Heights describe the outer boundary of a cell. A dry bed has water == bed.
typedef struct FarCell {
    int16_t bed, water;
    BlockType block;
} FarCell;

typedef struct FarPatch {
    SurfaceAddress origin;
    int size, step;
    FarCell cells[16 * 16];
    Vector3 center;
    float radius;
    bool solid, wet, cached;
    Model terrain, water;
} FarPatch;

typedef const FarPatch *(*FarLookup)(SurfaceAddress address);
bool FarSamplePatch(FarPatch *patch);
bool FarBuildPatch(FarPatch *patch, FarLookup lookup);
void FarReleasePatch(FarPatch *patch);
SurfaceAddress FarAcross(SurfaceAddress cell, int side);
Vector3 FarPoint(SurfaceFace face, float u, float v, float height);
#endif
