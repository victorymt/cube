#ifndef VOXELCRAFT_SUBVOXEL_GALLERY_H
#define VOXELCRAFT_SUBVOXEL_GALLERY_H

#include "world/chunks.h"

bool SubvoxelGalleryPlace(Vector3 position, float yaw);
void SubvoxelGalleryClear(void);
void SubvoxelGalleryDraw(const Camera3D *camera, bool shadow, Color tint,
                         ChunkRenderCoverageStats *coverage);

#endif
