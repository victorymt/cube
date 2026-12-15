#ifndef VOXELCRAFT_HOME_LANDMARK_H
#define VOXELCRAFT_HOME_LANDMARK_H
#include "world/chunk_types.h"

/* Independent of streaming order and slot assignment. */
static inline bool HomeLandmarkHash(const Chunk *chunk, uint32_t seed, uint32_t *hash)
{
    SurfaceCubeChunkKey k = chunk->cubeKey;
    if (!chunk->cubeGrid || k.bodyId) return false;
    /* At a face corner the projected footprint can outgrow its owner.
     * Only use patches whose smaller tangent scale fits the full wheel. */
    float s = (k.u+.5f)*2/SURFACE_FACE_CHUNKS-1;
    float t = (k.v+.5f)*2/SURFACE_FACE_CHUNKS-1;
    if (s*s+t*t > .30f) return false;
    uint32_t h = seed ^ (k.face*0x85ebca6bu) ^ (k.u*0x9e3779b9u) ^ (k.v*0x27d4eb2du);
    h = (h ^ (h >> 16))*0x7feb352du;
    *hash = h ^ (h >> 15);
    return true;
}

#endif
