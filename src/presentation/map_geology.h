#ifndef VOXELCRAFT_MAP_GEOLOGY_H
#define VOXELCRAFT_MAP_GEOLOGY_H

#include "presentation/homeworld_map_layout.h"
#include "world/terrain_site.h"

// One metre per sample. Zero is the top cell of a bed or the cell
// supporting a cave floor. Air and water in the core are real samples.
enum { MAP_CORE_DEPTH = 64 };
typedef struct MapCore {
    int topY, count;
    BlockType blocks[MAP_CORE_DEPTH + 1];
} MapCore;

typedef struct MapGeology {
    bool ready;
    SurfaceAddress address;
    uint32_t seed;
    uint64_t generation;
    TerrainSite site;
    LandformKind landform;
    Biome biome;
    int waterDepth;
    TerrainLayers layers;
    MapCore cores[MAP_SLICE_COUNT];
} MapGeology;

bool MapGeologySupported(const TerrainCubeContext *terrain);
// Returns true only when a new column was sampled. A moving, unpinned
// chart with a new address defers the reading until the zoom settles.
bool MapGeologyRefresh(MapGeology *cache, const TerrainCubeContext *terrain,
                       SurfaceAddress address, bool moving);
Rectangle MapGeologyButton(Rectangle map);
Rectangle MapGeologyPanel(Rectangle sidebar);
Rectangle MapGeologyTrack(Rectangle sidebar);
int MapGeologyDepthAt(Rectangle track, float x);
void MapGeologyDrawButton(Rectangle map, bool open);
void MapGeologyDraw(const MapGeology *cache, Rectangle sidebar, bool pinned,
                    HomeWorldMapSlice slice, int depth);

#endif
