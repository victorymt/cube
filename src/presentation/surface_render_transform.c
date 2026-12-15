#include "presentation/surface_render_transform.h"
#include "raymath.h"
#include "world/chunks.h"
#include "world/surface_coverage.h"
#include "world/surface_geometry.h"
#include "world/surface_topology.h"
#include <stddef.h>

Matrix SurfaceChunkRenderTransform(const Chunk *chunk, int sectionY,
                                    Vector3 cameraPosition,
                                    int mapOriginX, int mapOriginZ)
{
    int radialBase = sectionY * SURFACE_SECTION_HEIGHT;
    if (!chunk->spherical) {
        return MatrixTranslate((float)(chunk->cx * CHUNK_SIZE), (float)radialBase,
                               (float)(chunk->cz * CHUNK_SIZE));
    }
    if (chunk->cubeGrid) {
        SurfaceVector anchor;
        if (!SurfacePointFromCoordinates((SurfaceCoordinates){chunk->cubeKey.face,
            chunk->cubeKey.u * CHUNK_SIZE, chunk->cubeKey.v * CHUNK_SIZE,
            radialBase}, &anchor)) return MatrixIdentity();
        /* Mesh vertices are in the section anchor's tangent frame. Transform
         * that same frame into the camera-local reference frame used by every
         * other spherical draw; mixing camera axes with an anchor origin makes
         * vertical faces stretch into the visible green wall. */
        SurfaceFrame patch = SurfaceFrameAt((SurfaceAddress){
            chunk->cubeKey.bodyId, chunk->cubeKey.face,
            chunk->cubeKey.u * CHUNK_SIZE,
            chunk->cubeKey.v * CHUNK_SIZE, radialBase
        });
        patch.origin = (Vector3){
            (float)anchor.x, (float)anchor.y, (float)anchor.z
        };
        SurfaceFrame reference = SurfaceFrameAtMapCoordinates(
            chunk->cubeKey.bodyId, mapOriginX + cameraPosition.x,
            mapOriginZ + cameraPosition.z, 0);
        Vector3 east = SurfaceFrameTransformVector(
            &patch, &reference, (Vector3){ 1.0f, 0.0f, 0.0f });
        Vector3 up = SurfaceFrameTransformVector(
            &patch, &reference, (Vector3){ 0.0f, 1.0f, 0.0f });
        Vector3 north = SurfaceFrameTransformVector(
            &patch, &reference, (Vector3){ 0.0f, 0.0f, 1.0f });
        Vector3 origin = SurfaceFramePlanetToLocal(&reference, patch.origin);
        origin.x += cameraPosition.x;
        origin.z += cameraPosition.z;
        return (Matrix){
            .m0 = east.x, .m1 = east.y, .m2 = east.z,
            .m4 = up.x, .m5 = up.y, .m6 = up.z,
            .m8 = north.x, .m9 = north.y, .m10 = north.z,
            .m12 = origin.x, .m13 = origin.y, .m14 = origin.z,
            .m15 = 1.0f
        };
    }
    return SurfacePatchTransformAtMap(chunk->surfaceAddress.bodyId,
        (Vector2){ mapOriginX + cameraPosition.x, mapOriginZ + cameraPosition.z },
        (Vector3){ cameraPosition.x, 0.0f, cameraPosition.z },
        (Vector2){ (float)(mapOriginX + chunk->cx * CHUNK_SIZE),
                   (float)(mapOriginZ + chunk->cz * CHUNK_SIZE) }, radialBase);
}

bool SurfaceChunkRenderBounds(const Chunk *chunk, int sectionY,
                               Vector3 *outCenter, float *outRadius)
{
    if (!chunk || !outCenter || !outRadius) return false;
    if (chunk->cubeGrid) {
        SurfaceVector anchor, center;
        double radius, radial = sectionY * SURFACE_SECTION_HEIGHT;
        if (!SurfacePointFromCoordinates((SurfaceCoordinates){chunk->cubeKey.face,
            chunk->cubeKey.u * CHUNK_SIZE, chunk->cubeKey.v * CHUNK_SIZE, radial}, &anchor) ||
            !SurfaceCubeChunkBounds(chunk->cubeKey, radial, radial + SURFACE_SECTION_HEIGHT,
                                     &center, &radius)) return false;
        /* Bounds are consumed in the same anchor tangent frame as mesh
         * vertices. A raw Cartesian center passes the wrong point to frustum
         * culling, most visibly near poles and face edges. */
        SurfaceFrame patch = SurfaceFrameAt((SurfaceAddress){
            chunk->cubeKey.bodyId, chunk->cubeKey.face,
            chunk->cubeKey.u * CHUNK_SIZE,
            chunk->cubeKey.v * CHUNK_SIZE, radial
        });
        SurfaceVector offset = SurfaceVectorSubtract(center, anchor);
        *outCenter = (Vector3){
            (float)SurfaceVectorDot(offset, (SurfaceVector){
                (double)patch.east.x, (double)patch.east.y,
                (double)patch.east.z }),
            (float)SurfaceVectorDot(offset, (SurfaceVector){
                (double)patch.up.x, (double)patch.up.y,
                (double)patch.up.z }),
            (float)SurfaceVectorDot(offset, (SurfaceVector){
                (double)patch.north.x, (double)patch.north.y,
                (double)patch.north.z })
        };
        *outRadius = (float)radius + .001f;
    } else {
        float half = SURFACE_SECTION_HEIGHT * .5f;
        *outCenter = (Vector3){CHUNK_SIZE * .5f, half, CHUNK_SIZE * .5f};
        *outRadius = sqrtf(half * half * 3);
    }
    return true;
}

bool SurfaceRenderItemPrepare(SurfaceRenderItem *item, uint64_t frame,
                              const Chunk *chunk, const ChunkSection *section,
                              Vector3 camera, int originX, int originZ)
{
    /* No chunk mutation is allowed between shadow and main submission.
     * The caller assigns one slot per column and section index per frame. */
    if (frame && item->frame == frame) return item->valid;
    int y = section->sectionY;
    SurfaceAddress anchor = { chunk->cubeKey.bodyId, chunk->cubeKey.face,
        chunk->cubeKey.u * CHUNK_SIZE, chunk->cubeKey.v * CHUNK_SIZE,
        y * SURFACE_SECTION_HEIGHT };
    bool reuse = item->valid && chunk->cubeGrid && chunk->spherical &&
        item->generation == chunk->generation && item->sectionY == y &&
        item->originX == originX && item->originZ == originZ &&
        item->camera.x == camera.x && item->camera.z == camera.z &&
        SurfaceAddressEqual(item->anchor, anchor);
    item->frame = frame;
    if (!reuse) {
        item->valid = SurfaceChunkRenderBounds(chunk, y, &item->center, &item->radius);
        if (!item->valid) return false;
        item->transform = SurfaceChunkRenderTransform(chunk, y, camera, originX, originZ);
        item->center = Vector3Transform(item->center, item->transform);
        item->camera = camera;
        item->originX = originX;
        item->originZ = originZ;
        item->generation = chunk->generation;
        item->sectionY = y;
        item->anchor = anchor;
        if (!chunk->cubeGrid || !chunk->spherical) item->anchor.face = SURFACE_FACE_COUNT;
    }
    item->solid = ChunksSectionSolidModel(chunk, section);
    item->water = ChunksSectionWaterModel(chunk, section);
    item->ready = ChunkSectionLodReady(section, chunk->targetLod);
    bool exact = chunk->activeLod == CHUNK_LOD_EXACT;
    item->solidStamp = item->solid == &section->model ?
        section->exactModelStamp : section->lodModelStamp;
    item->waterStamp = item->water == &section->waterModel ?
        section->exactModelStamp : section->lodModelStamp;
    item->floraStamp = exact ? section->exactModelStamp : section->lodFloraModelStamp;
    item->flora = exact ? (section->hasFloraModel ? &section->floraModel : NULL) :
        (section->hasLodFloraModel && (chunk->cubeGrid || section->lodFloraModelLevel == chunk->activeLod)
            ? &section->lodFloraModel : NULL);
    item->previousSolid = item->previousFlora = NULL;
    item->previousCoverage = 0;
    if (chunk->cubeGrid && chunk->lodFadeRemaining &&
        ChunkSectionLodReady(section, CHUNK_LOD_EXACT) &&
        ChunkSectionLodReady(section, section->lodModelLevel) && section->lodModelLevel != CHUNK_LOD_EXACT) {
        item->previousSolid = exact ? (section->hasLodModel ? &section->lodModel : NULL)
                                    : (section->hasModel ? &section->model : NULL);
        item->previousFlora = exact ? (section->hasLodFloraModel ? &section->lodFloraModel : NULL)
                                    : (section->hasFloraModel ? &section->floraModel : NULL);
        float t = (float)chunk->lodFadeRemaining / CHUNK_LOD_FADE_TICKS;
        item->previousCoverage = t*t*(3-2*t);
    }
    return true;
}

bool SurfaceCubeCellRenderCorners(SurfaceAddress cell, Vector3 cameraPosition,
                                  int mapOriginX, int mapOriginZ,
                                  Vector3 outCorners[8])
{
    if (!outCorners || !SurfaceAddressIsValid(cell)) return false;
    SurfaceVector corners[8];
    if (!SurfaceCellCorners(cell, SURFACE_CELL_BOX_FULL, corners)) return false;
    SurfaceFrame reference = SurfaceFrameAtMapCoordinates(
        cell.bodyId, (float)mapOriginX + cameraPosition.x,
        (float)mapOriginZ + cameraPosition.z, 0);
    for (unsigned i = 0; i < 8; i++) {
        Vector3 local = SurfaceFramePlanetToLocal(&reference, (Vector3){
            (float)corners[i].x, (float)corners[i].y, (float)corners[i].z });
        local.x += cameraPosition.x;
        local.z += cameraPosition.z;
        outCorners[i] = local;
    }
    return true;
}
