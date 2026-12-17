#ifndef VOXELCRAFT_MAP_RELIEF_UI_H
#define VOXELCRAFT_MAP_RELIEF_UI_H

#include "presentation/homeworld_map.h"
#include "presentation/homeworld_map_layout.h"
#include "presentation/map_relief.h"

typedef struct MapReliefChart {
    MapRelief view;
    Texture2D texture;
    bool active, rebuild;
    int rasters;
    Vector2 anchor;
} MapReliefChart;

void MapReliefDrawButton(Rectangle map, bool active);
void MapReliefDraw(MapReliefChart *chart, Rectangle map, Rectangle frame, int interval);
void MapReliefDrawControls(const MapRelief *view, Rectangle controls,
                           HomeWorldMapSelection point, bool pinned, HomeWorldMapTerrainCell cell);
void MapReliefDrawAnchor(MapReliefPoint point, float radius);

#endif
