#ifndef VOXELCRAFT_HOMEWORLD_MAP_H
#define VOXELCRAFT_HOMEWORLD_MAP_H

#include "core/input_event.h"
#include "raylib.h"
#include "world/surface_types.h"
#include "world/terrain_layers.h"

typedef struct HomeWorldMapSelection {
    const char *slice;
    SurfaceAddress address;
    TerrainLayer span;
    bool present;
    bool shaft;
    Vector3 view; // center X, center Z, north-south span in map units
    bool zooming, relief;
    float azimuth, tilt;
    int rasters, projections;
    Vector3 focus, target; // screen XY and sampled visibility
    int contours;
    int interval;
    bool geology, sampled;
    int depth, sampleY;
    BlockType sample;
    float moisture;
} HomeWorldMapSelection;

HomeWorldMapSelection HomeWorldMapSelectedPoint(void);
void HomeWorldMapOpen(Vector3 playerPosition, float daylight);
void HomeWorldMapClose(void);
bool HomeWorldMapIsOpen(void);
// Jump to a preset immediately, keeping the center and survey pin.
bool HomeWorldMapSetZoom(int level);
void HomeWorldMapSetSubsurfaceLiquidsVisible(bool visible);
bool HomeWorldMapSubsurfaceLiquidsVisible(void);
void HomeWorldMapUpdate(Vector3 playerPosition, float playerYaw,
                        float daylight, float dt, const InputFrame *input);
void HomeWorldMapDraw(void);
void HomeWorldMapUnload(void);

#endif
