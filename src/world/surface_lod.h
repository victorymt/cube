#ifndef VOXELCRAFT_SURFACE_LOD_H
#define VOXELCRAFT_SURFACE_LOD_H

#include "world/surface_cube.h"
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

struct Chunk;
// Main-thread snapshot of the generated shell plus all edited sections.
bool SurfaceLodSnapshot(SurfaceCubeChunkKey key, struct Chunk *out);
bool SurfaceLodCanPublish(const struct Chunk *local, const struct Chunk *snapshot);
struct TerrainCubeContext;
bool SurfaceLodResolveEdits(const struct TerrainCubeContext *context, struct Chunk *chunk);
typedef struct SurfaceLodJob SurfaceLodJob;
SurfaceLodJob *SurfaceLodGenerate(SurfaceCubeChunkKey key);
SurfaceLodJob *SurfaceLodMesh(struct Chunk *snapshot,
                             const struct Chunk *(*lookup)(SurfaceCubeChunkKey));
// Poll consumes the ticket on completion. A false result with a remaining
// ticket means work is still in flight. Cancel all tickets before stopping.
bool SurfaceLodPoll(SurfaceLodJob **ticket, struct Chunk *snapshot);
void SurfaceLodCancel(SurfaceLodJob *job);
void SurfaceLodStop(void);

// Origin and width must be chunk aligned and wholly inside one face.
// Diagnostic snapshots are dense. Large regions use the streaming hierarchy.
enum { SURFACE_LOD_CAPTURE_MAX_WIDTH = 256 };
SurfaceLodPatch *SurfaceLodCapture(SurfaceAddress origin, int width);
void SurfaceLodRelease(SurfaceLodPatch *patch);
const SurfaceLodRun *SurfaceLodAt(const SurfaceLodPatch *patch,
                                  SurfaceLodColumn column, int radial);
bool SurfaceLodBuildLevels(SurfaceLodPatch *patch);
BlockType SurfaceLodMaterial(const SurfaceLodRun *run);
#endif
