#ifndef VOXELCRAFT_SURFACE_LOD_H
#define VOXELCRAFT_SURFACE_LOD_H

#include "world/surface_types.h"
#include "world/world_cell.h"

// Frozen main-thread sample. Every run is [bottom, top). Air has a run too.
// Gaps between runs are unresolved, including sections below the sampled shell.
typedef struct SurfaceLodRun {
    int16_t bottom, top;
    uint16_t block;
    uint8_t water;
    uint32_t root; // 1-based index in roots, zero for unowned blocks
} SurfaceLodRun;

typedef struct SurfaceLodColumn {
    unsigned first, count;
} SurfaceLodColumn;

// Forced views use a whole child column, so no radial spans are averaged
// together. Only uniform exposed caps are eligible for adaptive replacement.
typedef struct SurfaceLodNode {
    SurfaceLodColumn column;
    unsigned cap;
    bool uniform;
} SurfaceLodNode;

enum { SURFACE_LOD_LEVELS = 4 };

typedef struct SurfaceLodPatch {
    SurfaceAddress origin;
    int width; // includes the neighbour ring
    SurfaceLodColumn *columns;
    SurfaceLodNode *levels[SURFACE_LOD_LEVELS];
    SurfaceLodRun *runs;
    SurfaceAddress *roots;
    unsigned runCount, rootCount;
} SurfaceLodPatch;

// Origin and width must be chunk aligned and wholly inside one face.
SurfaceLodPatch *SurfaceLodCapture(SurfaceAddress origin, int width);
void SurfaceLodRelease(SurfaceLodPatch *patch);
const SurfaceLodRun *SurfaceLodAt(const SurfaceLodPatch *patch,
                                  SurfaceLodColumn column, int radial);
bool SurfaceLodBuildLevels(SurfaceLodPatch *patch);
BlockType SurfaceLodMaterial(const SurfaceLodRun *run);
#endif
