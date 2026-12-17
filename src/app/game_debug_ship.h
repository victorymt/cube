#ifndef VOXELCRAFT_GAME_DEBUG_SHIP_H
#define VOXELCRAFT_GAME_DEBUG_SHIP_H

#include "app/game_runtime.h"
#include "core/debug_dsl.h"

bool GameDebugShipResolve(GameRuntime *game, const char *name, DebugDslValue *outValue);

#endif
