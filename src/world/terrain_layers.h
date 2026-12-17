#ifndef VOXELCRAFT_TERRAIN_LAYERS_H
#define VOXELCRAFT_TERRAIN_LAYERS_H

#include "core/config.h"
#include "world/block_type.h"
#include <stdbool.h>
#include <stdint.h>

// Sparse overrides of the ground column in absolute radial cells. Both
// cavities and detached rock use [low, high). A cavity has water below
// waterEnd and air above it. The prefix contains the cavities, the suffix
// contains solid rock. Keep a gap between independent spans and reserve
// the lowest radial for bedrock. No heap pointers cross the worker boundary.
enum { TERRAIN_LAYER_LIMIT = 3 };
typedef struct TerrainLayer {
    int16_t low, high, waterEnd;
} TerrainLayer;

typedef struct TerrainLayers {
    TerrainLayer spans[TERRAIN_LAYER_LIMIT];
    uint8_t count, cavities;
    // A dry lower gallery still belongs to the aquifer. A shaft is one
    // open interval that can be reached from both cave levels.
    uint8_t lowerMask, shaftMask;
} TerrainLayers;

static inline bool TerrainLayersAppend(TerrainLayers *layers, bool rock,
                                        int low, int high, int waterEnd)
{
    if (layers->count >= TERRAIN_LAYER_LIMIT || low <= SURFACE_MIN_Y ||
        high > SURFACE_MAX_Y_EXCLUSIVE || low >= high ||
        waterEnd < low || waterEnd > high || (rock && waterEnd != low) ||
        (!rock && layers->count != layers->cavities) ||
        (layers->count && layers->spans[layers->count-1].high >= low)) return false;
    layers->spans[layers->count++] = (TerrainLayer){low,high,waterEnd};
    if (!rock) ++layers->cavities;
    return true;
}

static inline bool TerrainLayersAddCavity(TerrainLayers *layers, int low, int high, int waterEnd)
{
    return TerrainLayersAppend(layers,false,low,high,waterEnd);
}

static inline bool TerrainLayersAddRock(TerrainLayers *layers, int low, int high)
{
    return TerrainLayersAppend(layers,true,low,high,low);
}

// Validate serialized counts before indexing. Ground and water are upper
// boundaries, so one solid roof cell and one cell of open sky must remain.
static inline bool TerrainLayersFit(const TerrainLayers *layers, int bed, int water)
{
    if (layers->count > TERRAIN_LAYER_LIMIT || layers->cavities > layers->count) return false;
    if ((layers->lowerMask >> layers->cavities) ||
        (layers->shaftMask & ~layers->lowerMask)) return false;
    TerrainLayers checked = {0};
    for (int i=0; i<layers->count; ++i) {
        TerrainLayer s = layers->spans[i];
        bool rock = i >= layers->cavities;
        if ((rock ? s.low <= water : s.high >= bed) ||
            !TerrainLayersAppend(&checked,rock,s.low,s.high,s.waterEnd)) return false;
    }
    return true;
}

static inline bool TerrainLayersBlock(const TerrainLayers *layers, int y, BlockType *out)
{
    for (int i=0; i<layers->count; ++i) {
        TerrainLayer s = layers->spans[i];
        if (y < s.low) break;
        if (y < s.high) {
            *out = i >= layers->cavities ? BLOCK_STONE : y < s.waterEnd ? BLOCK_WATER : BLOCK_AIR;
            return true;
        }
    }
    return false;
}

// Remove breached roofs from the top down. A deeper passage can itself
// be breached by the new floor. Detached rock has no bearing on erosion.
static inline float TerrainLayersErode(TerrainLayers *layers, float elevation)
{
    while (layers->cavities) {
        TerrainLayer top = layers->spans[layers->cavities-1];
        if (elevation >= top.high + 3) break;
        if (elevation > top.low - 1) elevation = top.low - 1;
        for (int i=layers->cavities; i<layers->count; ++i)
            layers->spans[i-1] = layers->spans[i];
        --layers->cavities;
        layers->lowerMask &= (1u << layers->cavities) - 1u;
        layers->shaftMask &= layers->lowerMask;
        layers->spans[--layers->count] = (TerrainLayer){0};
    }
    return elevation;
}

#endif
