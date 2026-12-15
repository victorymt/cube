#ifndef VOXELCRAFT_SUBVOXEL_H
#define VOXELCRAFT_SUBVOXEL_H

#include "world/world_cell.h"
#include <stddef.h>

#define SUBVOXEL_SIDE 8
#define SUBVOXEL_COUNT (SUBVOXEL_SIDE * SUBVOXEL_SIDE * SUBVOXEL_SIDE)

/* Local axes x/y/z follow u/radial/v. All geometry uses fine-cell units,
 * including radii. Integer points index cells, whose centres are at i + 0.5.
 * Bounds and clips are half-open. Only 'parent' uses whole block units. */
typedef struct SubvoxelPos {
    int x, y, z;
} SubvoxelPos;
typedef struct SubvoxelPoint {
    double x, y, z;
} SubvoxelPoint;
typedef struct SubvoxelBox {
    SubvoxelPos min, max;
} SubvoxelBox;
typedef struct SubvoxelValue {
    uint16_t material;
    uint32_t owner; /* zero for unowned terrain and air */
} SubvoxelValue;

typedef struct SubvoxelShape {
    enum { SUBVOXEL_BOX, SUBVOXEL_ELLIPSOID, SUBVOXEL_SEGMENT } kind;
    SubvoxelValue value; /* BLOCK_AIR carves */
    union {
        SubvoxelBox box;
        struct {
            SubvoxelPoint center, radii;
        } ellipsoid;
        struct {
            SubvoxelPoint a, b;
            double radiusA, radiusB;
        } segment;
    } geometry;
} SubvoxelShape;

typedef struct SubvoxelVolume SubvoxelVolume;
/* Supply a stable snapshot of ordinary full blocks and air. Return false for
 * unknown parents. NULL selects an empty background. Water is never editable. */
typedef bool (*SubvoxelBase)(void *context, SubvoxelPos parent, WorldCell *out);
SubvoxelVolume *SubvoxelCreate(SubvoxelBase base, void *context);
void SubvoxelDestroy(SubvoxelVolume *volume);
uint64_t SubvoxelRevision(const SubvoxelVolume *volume);
size_t SubvoxelParentCount(const SubvoxelVolume *volume);
/* Returns the local index in (y,z,x) order, x fastest. */
int SubvoxelSplit(SubvoxelPos pos, SubvoxelPos *parent);
bool SubvoxelRead(const SubvoxelVolume *volume, SubvoxelPos pos, SubvoxelValue *out);

/* Apply in array order as one edit. On failure or no intersection, retain
 * the previous undo and revision. Undo goes back one edit and advances revision. */
bool SubvoxelApply(SubvoxelVolume *volume, SubvoxelBox clip, const SubvoxelShape *shapes, size_t count);
bool SubvoxelSet(SubvoxelVolume *volume, SubvoxelPos pos, SubvoxelValue value);
bool SubvoxelUndo(SubvoxelVolume *volume);

/* Only the solid side must lie inside bounds. Neighbours are sampled across
 * the boundary, including ordinary parents. Discard partial output on false
 * (unknown neighbour or visitor cancellation). Visitors must not mutate volume. */
typedef bool (*SubvoxelFaceVisitor)(void *context, SubvoxelPos pos, SubvoxelPos normal,
                                    SubvoxelValue value);
bool SubvoxelVisitFaces(const SubvoxelVolume *volume, SubvoxelBox bounds, SubvoxelFaceVisitor visit,
                        void *context);

/* Visit exposed material rectangles of explicitly stored tiles. The first
 * cell is the low corner. Width runs along Z for X faces, otherwise X.
 * Height runs along Z for Y faces, otherwise Y. Ownership is ignored. */
typedef bool (*SubvoxelQuadVisitor)(void *ctx, SubvoxelPos p, SubvoxelPos normal,
                                     uint16_t material, int width, int height);
bool SubvoxelVisitTileQuads(const SubvoxelVolume *volume, SubvoxelQuadVisitor visit, void *ctx);

#endif
