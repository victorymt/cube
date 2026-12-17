#include "presentation/map_geology.h"

#include <math.h>

bool MapGeologySupported(const TerrainCubeContext *terrain)
{
    const WorldSurfaceSnapshot *world = TerrainCubeContextSnapshot(terrain);
    return world && world->context.kind == WORLD_SURFACE_HOME &&
           TerrainCubeContextMode(terrain) == TERRAIN_VARIED;
}

bool MapGeologyRefresh(MapGeology *cache, const TerrainCubeContext *terrain,
                       SurfaceAddress address, bool moving)
{
    address.radial = 0;
    if (!MapGeologySupported(terrain)) {
        *cache = (MapGeology){0};
        return false;
    }
    uint64_t generation = TerrainCubeContextGeneration(terrain);
    uint32_t seed = TerrainCubeContextSnapshot(terrain)->context.seed;
    SurfaceAddress a = cache->address;
    if (cache->ready && cache->generation == generation && cache->seed == seed &&
        address.bodyId == a.bodyId && address.face == a.face &&
        address.u == a.u && address.v == a.v) return false;

    *cache = (MapGeology){0};
    TerrainCubeColumn column;
    if (moving || !TerrainSiteAt(terrain, address, &cache->site) ||
        !TerrainCubeSampleColumn(terrain, address, &column)) return false;
    const SurfaceTerrainSample *sample = &column.terrain;
    cache->address = address;
    cache->generation = generation;
    cache->seed = seed;
    cache->landform = sample->landform.kind;
    cache->biome = sample->biome;
    cache->waterDepth = sample->bathymetry.waterDepth;
    if (sample->landform.hasWater)
        cache->waterDepth = (int)fmaxf(cache->waterDepth,
            floorf(sample->landform.waterLevel) - cache->site.groundY);
    cache->layers = sample->strata.layers;
    for (int i = 0; i < MAP_SLICE_COUNT; ++i) {
        HomeWorldMapTerrainCell cell = {0};
        HomeWorldMapSelectSlice(&cell, i, &cache->layers);
        if (cell.missing) continue;
        MapCore *core = &cache->cores[i];
        core->topY = i == MAP_SLICE_SURFACE ? cache->site.groundY :
            i == MAP_SLICE_ISLAND ? cell.span.high - 1 : cell.span.low - 1;
        for (int d = 0; d <= MAP_CORE_DEPTH; ++d) {
            if (core->topY - d < TERRAIN_CUBE_MIN_RADIAL) break;
            if (!TerrainCubeBlock(terrain, &column, core->topY - d, &core->blocks[d])) {
                *cache = (MapGeology){0};
                return false;
            }
            ++core->count;
        }
    }
    cache->ready = true;
    return true;
}

Rectangle MapGeologyButton(Rectangle map)
{
    // Keep the contour key free even on the smallest square chart.
    bool small = map.width < 340;
    float width = small ? 30 : 112;
    return (Rectangle){map.x + map.width - width - 10,
        map.y + map.height - (small ? 68 : 39), width, 30};
}

Rectangle MapGeologyPanel(Rectangle sidebar)
{
    float width = fminf(760, sidebar.width);
    float height = fminf(710, sidebar.height);
    return (Rectangle){sidebar.x + floorf((sidebar.width-width)*.5f),
                       sidebar.y + floorf((sidebar.height-height)*.5f), width, height};
}

Rectangle MapGeologyTrack(Rectangle sidebar)
{
    sidebar = MapGeologyPanel(sidebar);
    bool wide = sidebar.width >= 440 && sidebar.height >= 510;
    bool shortPanel = sidebar.height < 326;
    float margin = wide ? 16 : 6;
    float top = wide ? 220 : shortPanel ? 44 : 132;
    float height = wide ? fminf(190, sidebar.height - 450) :
        shortPanel ? fminf(64, sidebar.height - 122) : fminf(106, sidebar.height - 272);
    return (Rectangle){sidebar.x + margin, sidebar.y + top, sidebar.width - 2 * margin, height};
}

int MapGeologyDepthAt(Rectangle track, float x)
{
    // Match the rounded pixel edges of the strip, even in a two-pixel bed.
    float step = (floorf(x) - floorf(track.x) + .5f) * (MAP_CORE_DEPTH + 1) / floorf(track.width);
    return (int)fminf(MAP_CORE_DEPTH, fmaxf(0, step));
}
