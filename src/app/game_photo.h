#ifndef VOXELCRAFT_GAME_PHOTO_H
#define VOXELCRAFT_GAME_PHOTO_H

#include <stdbool.h>

struct GameRuntime;
struct EnvironmentPresentationState;

// Adjust the frame copy only. Return the extra extinction for spherical air.
float GamePhotoApplyTuning(const struct GameRuntime *game,
                           struct EnvironmentPresentationState *presentation);

bool GameUpdatePhotoControls(struct GameRuntime *game, float dt);
void GameDrawPhotoHelp(const struct GameRuntime *game);
void GameDebugPhoto(struct GameRuntime *game);
bool GamePhotoShowShip(const struct GameRuntime *game);

#endif
