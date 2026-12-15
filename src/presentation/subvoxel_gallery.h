#ifndef VOXELCRAFT_SUBVOXEL_GALLERY_H
#define VOXELCRAFT_SUBVOXEL_GALLERY_H

#include "world/chunks.h"
#include "world/subvoxel_scene.h"

void SubvoxelGalleryGuide(Vector3 eye, SubvoxelHit hit, const SurfaceAddress *treeRoot);
void SubvoxelGalleryClear(void);
void SubvoxelGalleryDraw(const Camera3D *camera, bool shadow, Color tint,
                         ChunkRenderCoverageStats *coverage);

#endif
