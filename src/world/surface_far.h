#ifndef VOXELCRAFT_SURFACE_FAR_H
#define VOXELCRAFT_SURFACE_FAR_H

#include "world/surface_topology.h"
#include "world/block_type.h"

// Heights describe the outer boundary of a cell. A dry bed has water == bed.
typedef struct FarCell {
    int16_t bed, water;
    BlockType block;
    // Bit zero denotes the first block below the bed's top solid block.
    uint32_t air, flooded;
} FarCell;

enum { FAR_DEPTH = 32, FAR_MAX_WALLS = 2 * FAR_DEPTH + 4 };
typedef struct FarWall {
    int low, high;
    BlockType block;
} FarWall;
struct TerrainCubeContext;
bool FarSampleCell(const struct TerrainCubeContext *terrain, SurfaceAddress address, FarCell *cell);
BlockType FarMaterial(FarCell cell, int y);
int FarWalls(FarCell cell, FarCell neighbor, FarWall walls[FAR_MAX_WALLS]);

typedef struct FarPatch {
    SurfaceAddress origin;
    int size, step;
    FarCell cells[16 * 16];
    Vector3 center, waterCenter;
    float radius, waterRadius;
    bool solid, wet, cached, sampled;
    Model terrain, water;
} FarPatch;

// Only the renderer owns GPU models. A ticket carries private samples,
// neighbor resolutions and a retained terrain snapshot across the worker boundary.
typedef struct FarJob FarJob;
// The containing dyadic square, including empty space outside the cut.
// step is one for live voxels, zero outside, or the remote sampling stride.
typedef struct FarNeighbor { int size, step; } FarNeighbor;
typedef FarNeighbor (*FarLookup)(SurfaceAddress address);
typedef enum FarStatus { FAR_PENDING, FAR_READY, FAR_FAILED } FarStatus;
FarStatus FarQueuePatch(const FarPatch *patch, FarLookup lookup, FarJob **ticket);
FarStatus FarPublishPatch(FarPatch *patch, FarJob **ticket, bool borderChanged);
void FarCancelPatch(FarJob **ticket);
void FarStopWorkers(void);
void FarReleasePatch(FarPatch *patch);
SurfaceAddress FarAcross(SurfaceAddress cell, int side);
Vector3 FarPoint(SurfaceFace face, float u, float v, float height);
#endif
