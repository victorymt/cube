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
    bool solid, wet, cached, sampled;
    Model terrain, water;
} FarPatch;

// Only the renderer owns GPU models. A ticket carries private samples,
// neighbor resolutions and a retained terrain snapshot across the worker boundary.
typedef struct FarJob FarJob;
typedef const FarPatch *(*FarLookup)(SurfaceAddress address);
typedef enum FarStatus { FAR_PENDING, FAR_READY, FAR_FAILED } FarStatus;
FarStatus FarQueuePatch(const FarPatch *patch, FarLookup lookup, FarJob **ticket);
FarStatus FarPublishPatch(FarPatch *patch, FarJob **ticket, bool borderChanged);
void FarCancelPatch(FarJob **ticket);
void FarStopWorkers(void);
void FarReleasePatch(FarPatch *patch);
SurfaceAddress FarAcross(SurfaceAddress cell, int side);
Vector3 FarPoint(SurfaceFace face, float u, float v, float height);
#endif
