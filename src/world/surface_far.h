#ifndef VOXELCRAFT_SURFACE_FAR_H
#define VOXELCRAFT_SURFACE_FAR_H

#include "world/surface_topology.h"
#include "world/block_type.h"
#include "world/terrain_layers.h"

// Sampling every coarse square at its centre can turn a river network
// into an ocean when the stride coincides with the drainage lattice.
// Use a fixed point inside the central half of each footprint. A patch
// and any neighbour querying its edge must address exactly the same cell.
static inline SurfaceAddress FarSampleAddress(SurfaceAddress a, int step)
{
    a.u = a.u/step*step;
    a.v = a.v/step*step;
    if (step < 128) {
        a.u += step/2;
        a.v += step/2;
    } else {
        uint32_t h = (uint32_t)(a.u/step)*0x9e3779b9u ^
                     (uint32_t)(a.v/step)*0x85ebca6bu ^ (uint32_t)a.face*0x27d4eb2fu;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        a.u += step/4 + (int)((h & 65535u) * (unsigned)(step/2) >> 16);
        a.v += step/4 + (int)((h >> 16) * (unsigned)(step/2) >> 16);
    }
    return a;
}

// Heights describe the outer boundary of a cell. A dry bed has water == bed.
typedef struct FarCell {
    int16_t bed, water;
    uint16_t block, iceDepth;
    // One plus the radial shift of the exposed beds, zero elsewhere.
    uint8_t cliffShift;
    TerrainLayers layers;
    // Bit zero denotes the first block below the bed's top solid block.
    uint32_t air, flooded;
} FarCell;

// Per column the two masks share 32 positions, plus the surface, ice,
// water and three boundaries (floor, waterline, roof) for each override.
// The exposed side can also cross three cycles of three cliff beds.
enum { FAR_DEPTH = 32, FAR_MAX_WALLS = 2 * (FAR_DEPTH + 5 + 3 * TERRAIN_LAYER_LIMIT) + 10 };
typedef struct FarWall {
    int low, high;
    BlockType block;
} FarWall;
struct TerrainCubeContext;
struct SurfaceContract;
// Main-thread view for far geometry, including a cold start in orbit.
const struct SurfaceContract *FarSurfaceContract(void);
// Any address in the dyadic square, including a point across an edge.
// Sampling chooses both the representative and its filter from the same step.
bool FarSampleCell(const struct TerrainCubeContext *terrain, SurfaceAddress address,
                   int step, FarCell *cell);
BlockType FarMaterial(FarCell cell, int y);
int FarWalls(FarCell cell, FarCell neighbor, FarWall walls[FAR_MAX_WALLS]);

typedef struct FarPatch {
    SurfaceAddress origin;
    int size, step;
    FarCell cells[16 * 16];
    // Planet-centred anchor. All mesh positions and bounds are offsets from it.
    SurfaceVector anchor;
    Vector3 center, waterCenter;
    float radius, waterRadius;
    bool solid, wet, cached, sampled;
    Model terrain, water;
    // Static land and water vertex payloads owned by these models.
    uint64_t gpuVertexBytes, cpuVertexBytes;
} FarPatch;

// Only the renderer owns GPU models. A ticket carries private samples,
// neighbor resolutions and a retained terrain snapshot across the worker boundary.
typedef struct FarJob FarJob;
// The containing dyadic square, including empty space outside the cut.
// step is one for live voxels, zero outside, or the remote sampling stride.
typedef struct FarNeighbor { int size, step; } FarNeighbor;
typedef FarNeighbor (*FarLookup)(SurfaceAddress address);
typedef enum FarStatus { FAR_PENDING, FAR_READY, FAR_FAILED } FarStatus;
FarStatus FarQueuePatch(const FarPatch *patch, FarLookup lookup, bool atlas, FarJob **ticket);
FarStatus FarPublishPatch(FarPatch *patch, FarJob **ticket, bool borderChanged);
void FarCancelPatch(FarJob **ticket);
void FarStopWorkers(void);
void FarReleasePatch(FarPatch *patch);
SurfaceAddress FarAcross(SurfaceAddress cell, int side);
Vector3 FarPoint(SurfaceFace face, float u, float v, float height);
#endif
