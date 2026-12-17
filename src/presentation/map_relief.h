#ifndef VOXELCRAFT_MAP_RELIEF_H
#define VOXELCRAFT_MAP_RELIEF_H

#include "presentation/homeworld_map_model.h"

// The chart owns these samples. A change of projection never queries a world.
typedef struct MapSurfaceTerrainSample {
    HomeWorldMapTerrainCell cell;
    BathymetrySample bathymetry;
    TerrainLayers layers;
    int waterEnd;
} MapSurfaceTerrainSample;

enum {
    MAP_RELIEF_MAX = 768,
    MAP_RELIEF_CELLS = HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE,
    MAP_RELIEF_CORNERS = (HOMEWORLD_MAP_RASTER_SIZE+1) * (HOMEWORLD_MAP_RASTER_SIZE+1)
};

typedef struct MapReliefCell {
    float top, bottom;
    Color color;
    bool present, contour;
} MapReliefCell;

typedef struct MapReliefSheet {
    MapReliefCell cells[MAP_RELIEF_CELLS];
    Vector2 edges[MAP_RELIEF_CORNERS]; // top and bottom at shared corners
} MapReliefSheet;

typedef struct MapReliefCamera {
    float azimuth, tilt; // clockwise north and camera angle above the horizon, in degrees
    float ca, sa, ct, st;
    float scale, east, vertical, datum;
} MapReliefCamera;

typedef struct MapRelief {
    MapReliefSheet layer, ground;
    HomeWorldMapBounds bounds;
    HomeWorldMapSlice slice;
    MapReliefCamera camera;
    float low, high, base, exaggeration;
    int size, samples, interval, renders;
    bool dirty;
    Color pixels[MAP_RELIEF_MAX * MAP_RELIEF_MAX];
    float depth[MAP_RELIEF_MAX * MAP_RELIEF_MAX];
    unsigned char face[MAP_RELIEF_MAX * MAP_RELIEF_MAX];
} MapRelief;

typedef struct MapReliefHit {
    Vector2 world;
    float elevation;
    bool ground;
} MapReliefHit;

typedef struct MapReliefPoint {
    Vector2 screen;
    bool present, visible;
} MapReliefPoint;

Rectangle MapReliefButton(Rectangle map);
void MapReliefBuild(MapRelief *view, const MapSurfaceTerrainSample *columns,
                    const HomeWorldMapTerrainCell *cells, HomeWorldMapBounds bounds,
                    float eastScale);
void MapReliefOrbit(MapRelief *view, float azimuthDelta, float tiltDelta);
// Returns true only when a new texture needs uploading.
bool MapReliefRender(MapRelief *view, int size, int interval);
// Unit chart coordinates use the existing flat projection including pole aliases.
Vector2 MapReliefHeading(const MapRelief *view, Vector2 direction);
MapReliefPoint MapReliefProject(const MapRelief *view, Rectangle map, Vector2 world);
Vector2 MapReliefBase(const MapRelief *view, Rectangle map, float u, float v);
bool MapReliefPick(const MapRelief *view, Rectangle map, Vector2 screen, MapReliefHit *hit);

#endif
