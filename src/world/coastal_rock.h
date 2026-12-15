#ifndef VOXELCRAFT_COASTAL_ROCK_H
#define VOXELCRAFT_COASTAL_ROCK_H
#include "world/chunk_types.h"

/* A shelf and the axis of its opening, entirely inside one cube column. */
typedef struct CoastalRockSite {
    SurfaceAddress base;
    bool alongU;
} CoastalRockSite;

bool CoastalRockCandidate(const Chunk *chunk, uint32_t seed, uint32_t *hash);
bool CoastalRockFind(const Chunk *chunk, const ChunkSection *s, uint32_t hash,
                     CoastalRockSite *site);
#endif
