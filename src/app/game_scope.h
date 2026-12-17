#ifndef VOXELCRAFT_GAME_SCOPE_H
#define VOXELCRAFT_GAME_SCOPE_H

#include "app/game_runtime.h"
#include "core/debug_dsl.h"

void GameUpdateScope(GameRuntime *game, bool blocked);
bool GameScopeResolve(GameRuntime *game, const char *name, DebugDslValue *out);

#endif
