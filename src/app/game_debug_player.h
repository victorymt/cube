#ifndef GAME_DEBUG_PLAYER_H
#define GAME_DEBUG_PLAYER_H

#include "app/game_runtime.h"
#include "app/game_debug.h"

GameDebugDispatchResult GameDebugUiInput(GameRuntime *game, DebugControlCommand command);

void GameDebugTeleport(GameRuntime *game);
void GameDebugApplyInput(GameRuntime *game);
void GameDebugLook(GameRuntime *game);

#endif
