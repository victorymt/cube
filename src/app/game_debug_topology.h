#ifndef VOXELCRAFT_GAME_DEBUG_TOPOLOGY_H
#define VOXELCRAFT_GAME_DEBUG_TOPOLOGY_H

#include "core/debug_dsl.h"
#include "space/planet_profile.h"

#include <stdbool.h>

struct GameRuntime;

void GameDebugTopologyReply(struct GameRuntime *game);
/* Direct travel uses the installed surface policy. */
bool GameDebugTransitionSurface(struct GameRuntime *game, bool homeWorld,
                                SolarBodyStyle style, uint32_t seed);
bool GameDebugSetSurfacePose(struct GameRuntime *game);
bool GameDebugSetSurfaceAddress(struct GameRuntime *game);
bool GameDebugSurfaceMonument(struct GameRuntime *game, bool list);
bool GameDebugTopologyDslResolve(const struct GameRuntime *game,
                                 const char *name,
                                 DebugDslValue *outValue);

#endif
