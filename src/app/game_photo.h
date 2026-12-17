#ifndef VOXELCRAFT_GAME_PHOTO_H
#define VOXELCRAFT_GAME_PHOTO_H

#include <stdbool.h>

struct GameRuntime;

bool GameUpdatePhotoControls(struct GameRuntime *game, float dt);
void GameDrawPhotoHelp(const struct GameRuntime *game);
void GameDebugPhoto(struct GameRuntime *game);
bool GamePhotoShowShip(const struct GameRuntime *game);

#endif
