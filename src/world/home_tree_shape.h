#ifndef VOXELCRAFT_HOME_TREE_SHAPE_H
#define VOXELCRAFT_HOME_TREE_SHAPE_H

#include "world/flora_taxa.h"

#include <stdbool.h>
#include <stdint.h>

typedef bool (*HomeTreeBranchEmitter)(void *context, int x, int y, int z,
                                      int nextX, int nextY, int nextZ, int step);

typedef struct HomeTreeShapeSpec {
    int rootX;
    int baseY;
    int rootZ;
    int taxonId;
    uint32_t shapeHash;
    BlockType primaryBlock;
    BlockType accentBlock;
    /* Optional wood pass. Follow the same joints without expanding foliage. */
    HomeTreeBranchEmitter branch;
    /* Cube jobs retain the generation seed even while the installed world changes. */
    uint32_t seed;
} HomeTreeShapeSpec;

typedef struct HomeTreeShapeBounds {
    int minX;
    int minY;
    int minZ;
    int maxX;
    int maxY;
    int maxZ;
} HomeTreeShapeBounds;

typedef bool (*HomeTreeShapeEmitter)(void *context, int x, int y, int z,
                                     BlockType block, bool replace);

int HomeTreeTrunkHeight(int taxon, uint32_t hash);

// Emits the final deterministic tree recipe in placement order. replace is
// true for trunk/branch blocks and false for foliage that only fills air.
bool HomeTreeShapeEmit(const HomeTreeShapeSpec *spec,
                       HomeTreeShapeEmitter emitter, void *context);
bool HomeTreeShapeBoundsAt(const HomeTreeShapeSpec *spec,
                           HomeTreeShapeBounds *outBounds);
bool HomeTreeShapeBlockAt(const HomeTreeShapeSpec *spec,
                          int worldX, int y, int worldZ,
                          BlockType *outBlock);

#endif
