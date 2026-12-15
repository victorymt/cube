#ifndef VOXELCRAFT_SURFACE_RENDER_TRANSFORM_H
#define VOXELCRAFT_SURFACE_RENDER_TRANSFORM_H
#include "world/chunk_types.h"

/* Geometry survives a stationary frame. Model pointers are borrowed only
 * between Prepare and the end of the main pass. */
typedef struct SurfaceRenderItem {
    Matrix transform;
    Vector3 center;
    float radius;
    const Model *solid, *water, *flora;
    const Model *previousSolid, *previousFlora;
    float previousCoverage;
    uint32_t solidStamp, waterStamp, floraStamp;
    bool ready;
    bool valid;
    int sectionY;
    SurfaceAddress anchor;
    Vector3 camera;
    int originX, originZ;
    uint32_t generation;
    uint64_t frame;
} SurfaceRenderItem;

bool SurfaceRenderItemPrepare(SurfaceRenderItem *item, uint64_t frame,
                              const Chunk *chunk, const ChunkSection *section,
                              Vector3 camera, int originX, int originZ);

/* Shared by terrain, shadows and overlays positioned in section-local space. */
Matrix SurfaceChunkRenderTransform(const Chunk *chunk, int sectionY,
                                    Vector3 cameraPosition,
                                    int mapOriginX, int mapOriginZ);
bool SurfaceChunkRenderBounds(const Chunk *chunk, int sectionY,
                               Vector3 *outCenter, float *outRadius);
// Exact cube-cell corners in the same camera-local reference frame as
// SurfaceChunkRenderTransform. Corner order matches SurfaceCellCorners().
bool SurfaceCubeCellRenderCorners(SurfaceAddress cell, Vector3 cameraPosition,
                                  int mapOriginX, int mapOriginZ,
                                  Vector3 outCorners[8]);
#endif
