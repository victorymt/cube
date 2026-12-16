#ifndef VOXELCRAFT_SUBVOXEL_GALLERY_H
#define VOXELCRAFT_SUBVOXEL_GALLERY_H

#include "presentation/surface_draw_view.h"
#include "world/chunks.h"
#include "world/subvoxel_scene.h"

void SubvoxelGalleryGuide(Vector3 eye, SubvoxelHit hit, const SurfaceAddress *treeRoot);
void SubvoxelGalleryClear(void);
void SubvoxelGalleryDraw(const SurfaceDrawView *view, bool shadow, Color tint,
                         ChunkRenderCoverageStats *coverage);

#endif
