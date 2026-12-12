#include "app/game_internal.h"
#include "app/game_debug.h"
#include "app/game_debug_trace.h"
#include "app/game_plugins.h"
#include "core/debug_control.h"
#include "raylib.h"

#include <stdio.h>

// GamePluginsStart owns rollback of a partially activated plugin host.
bool GameOpenSession(GameRuntime *game, int screenWidth, int screenHeight)
{
    if (game->debugControlEnabled || game->debugTraceEnabled) {
        SetTraceLogLevel(LOG_WARNING);
    }
    unsigned windowFlags = FLAG_MSAA_4X_HINT;
    if (!game->perfMode) windowFlags |= FLAG_VSYNC_HINT;
    SetConfigFlags(windowFlags);
    InitWindow(screenWidth, screenHeight, "Voxelcraft - raylib");
    if (!IsWindowReady()) {
        fprintf(stderr, "Failed to create a raylib window. "
                        "Run from a graphical desktop session.\n");
        return false;
    }
    if (!GamePluginsStart(game)) {
        CloseWindow();
        return false;
    }
    if (!GameDebugTraceStart(game)) {
        GameDebugTraceStop(game);
        GamePluginsShutdown(game);
        CloseWindow();
        return false;
    }

    SetExitKey(KEY_NULL);
    // Normal play follows the compositor clock. DSL runs retain their fixed
    // 60 Hz frame schedule, while performance runs remain uncapped.
    SetTargetFPS(!game->perfMode && game->debugControlEnabled ? 60 : 0);
    EnableCursor();
    return true;
}

void GameCloseDebugInput(GameRuntime *game)
{
    GameDebugScriptStop(game);
    DebugDslEnvironmentDestroy(game->debugDslEnvironment);
    game->debugDslEnvironment = NULL;
}
