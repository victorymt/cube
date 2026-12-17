#ifndef VOXELCRAFT_HOMEWORLD_MAP_H
#define VOXELCRAFT_HOMEWORLD_MAP_H

#include "core/input_event.h"
#include "raylib.h"


void HomeWorldMapOpen(Vector3 playerPosition, float daylight);
void HomeWorldMapClose(void);
bool HomeWorldMapIsOpen(void);
// Same levels and refresh path as the mouse wheel and Page Up / Down.
bool HomeWorldMapSetZoom(int level);
void HomeWorldMapSetSubsurfaceLiquidsVisible(bool visible);
bool HomeWorldMapSubsurfaceLiquidsVisible(void);
void HomeWorldMapUpdate(Vector3 playerPosition, float playerYaw,
                        float daylight, const InputFrame *input);
void HomeWorldMapDraw(void);
void HomeWorldMapUnload(void);

#endif
