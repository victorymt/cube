#ifndef VOXELCRAFT_GAME_LANDING_H
#define VOXELCRAFT_GAME_LANDING_H

#include "app/game_runtime.h"
#include "space/space_state.h"
#include "world/world_state.h"

/* Only the visible terrain cover depends on the previous draw. The simulation
 * checks collision data separately, including when no renderer is present. */
static inline bool GameTerrainArrivalPending(const GameRuntime *game,
                                              const ChunkRenderCoverageStats *c)
{
    return !c->farPublished && (!c->frameSequence || c->farPending || c->farMissing) &&
        !game->hideHud && !game->perfMode && !game->debugControl.waterDebugEnabled &&
        game->debugControl.renderDebugMode == RENDER_DEBUG_MODE_FINAL &&
        HomeWorldSurfaceIsActive() && WorldTerrainMode() == TERRAIN_VARIED;
}

bool LandingTransitionBegin(LandingTransition *transition, Player *player);
bool LandingTransitionUpdate(LandingTransition *transition, Player *player,
                             float dt, bool skipPressed);
bool DrawTerrainArrival(const GameRuntime *game);
void DrawLandingTransitionOverlay(const LandingTransition *transition);

#endif
