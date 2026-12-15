#ifndef VOXELCRAFT_SUBVOXEL_INTERNAL_H
#define VOXELCRAFT_SUBVOXEL_INTERNAL_H

#include "world/subvoxel.h"

typedef struct SubvoxelRemoval {
    SubvoxelPos pos;
    SubvoxelValue previous;
} SubvoxelRemoval;
bool SubvoxelReplayRemovals(SubvoxelVolume *volume, const SubvoxelRemoval *cells,
                             size_t count, bool forward);

typedef struct SubvoxelEdit SubvoxelEdit;
bool SubvoxelWrite(SubvoxelEdit *edit, SubvoxelPos p, SubvoxelValue value);
bool SubvoxelRasterize(SubvoxelEdit *edit, SubvoxelBox clip, const SubvoxelShape *shape);

static inline bool SubvoxelBoundsValid(SubvoxelBox b)
{
    return b.min.x <= b.max.x && b.min.y <= b.max.y && b.min.z <= b.max.z;
}

#endif
