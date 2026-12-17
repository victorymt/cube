#ifndef VOXELCRAFT_HOMEWORLD_MAP_MODEL_H
#define VOXELCRAFT_HOMEWORLD_MAP_MODEL_H

#include "space/planet_surface.h"
#include "world/terrain_types.h"
#include "world/terrain_layers.h"

#define HOMEWORLD_MAP_RASTER_SIZE 64
#define HOMEWORLD_MAP_HEAT_SIZE 16
#define HOMEWORLD_MAP_MAX_LANDMARKS 8
#define HOMEWORLD_MAP_ZOOM_LEVELS 10

typedef struct HomeWorldMapBounds {
    float centerX;
    float centerZ;
    float span;
} HomeWorldMapBounds;

typedef enum HomeWorldMapSlice {
    MAP_SLICE_SURFACE,
    MAP_SLICE_ISLAND,
    MAP_SLICE_UPPER,
    MAP_SLICE_LOWER,
    MAP_SLICE_COUNT
} HomeWorldMapSlice;

typedef struct HomeWorldMapTerrainCell {
    bool planetSurface;
    Biome biome;
    PlanetBiome planetBiome;
    float elevation;
    float seaLevel;
    float slope;
    int waterDepth;
    float faunaActivity;
    HomeWorldMapSlice slice;
    TerrainLayer span;
    bool missing;
    bool shaft;
} HomeWorldMapTerrainCell;

typedef enum HomeWorldMapLandmarkKind {
    HOMEWORLD_MAP_LANDMARK_PEAK = 0,
    HOMEWORLD_MAP_LANDMARK_SHORE,
    HOMEWORLD_MAP_LANDMARK_FOREST,
    HOMEWORLD_MAP_LANDMARK_FAUNA
} HomeWorldMapLandmarkKind;

typedef struct HomeWorldMapLandmark {
    HomeWorldMapLandmarkKind kind;
    int x;
    int z;
    int elevation;
    float score;
} HomeWorldMapLandmark;

float HomeWorldMapSpanForLevel(int level);
Vector2 HomeWorldMapHeading(float yaw, double latitude);
Vector2 HomeWorldMapWorldToScreen(HomeWorldMapBounds bounds, Rectangle map,
                                  float worldX, float worldZ);
Vector2 HomeWorldMapScreenToWorld(HomeWorldMapBounds bounds, Rectangle map,
                                  Vector2 screen);
bool HomeWorldMapWorldVisible(HomeWorldMapBounds bounds, float worldX,
                              float worldZ);
// Preserve the independent ground elevation on the surface. Each other
// slice uses a physical boundary from the generated radial intervals.
void HomeWorldMapSelectSlice(HomeWorldMapTerrainCell *cell, HomeWorldMapSlice slice,
                             const TerrainLayers *layers);
Color HomeWorldMapTerrainColor(HomeWorldMapTerrainCell cell);
// Northwest hillshade from the existing raster, without new terrain queries.
Color HomeWorldMapReliefColor(const HomeWorldMapTerrainCell *cells, int x, int z,
                              float stepX, float stepZ);
const char *HomeWorldMapBiomeName(Biome biome, bool water);
float HomeWorldMapHeatSample(const float *heat, float u, float v);
int HomeWorldMapSelectLandmarks(
    const HomeWorldMapTerrainCell *cells, HomeWorldMapBounds bounds,
    HomeWorldMapLandmark *out, int capacity);

#endif
