#include "world/home_nature.h"
#include "app/game_internal.h"
#include "app/game_debug.h"
#include "app/game_debug_trace.h"
#include "app/game_plugins.h"
#include "core/debug_control.h"
#include "raylib.h"

#include "rlgl.h"
#define GLFW_INCLUDE_NONE
#include "external/glfw/include/GLFW/glfw3.h"

#include <stdio.h>
#include <stdlib.h>

bool GameWindowIsolated(void)
{
    GLFWwindow *window = glfwGetCurrentContext();
    return window && IsWindowHidden() && !glfwGetWindowAttrib(window, GLFW_VISIBLE) &&
           !glfwGetWindowAttrib(window, GLFW_FOCUSED) &&
           glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_NORMAL &&
           !IsAudioDeviceReady();
}

static bool VerifyHiddenWindow(void)
{
    if (!GameWindowIsolated()) {
        fprintf(stderr, "Hidden window isolation failed. Refusing visible fallback.\n");
        return false;
    }
    typedef const unsigned char *(*GetStringProc)(unsigned int);
    GetStringProc getString = (GetStringProc)rlGetProcAddress("glGetString");
    const unsigned char *renderer = getString ? getString(0x1F01u /* GL_RENDERER */) : NULL;
    if (!renderer) {
        fprintf(stderr, "Hidden window has no OpenGL renderer.\n");
        return false;
    }
    fprintf(stderr, "GAME_WINDOW mode=hidden backend=%s framebuffer=%dx%d renderer=%s\n",
            glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? "wayland" : "x11",
            GetRenderWidth(), GetRenderHeight(), renderer);
    return true;
}

// GamePluginsStart owns rollback of a partially activated plugin host.
bool GameOpenSession(GameRuntime *game, int screenWidth, int screenHeight)
{
    if (game->debugControlEnabled || game->debugTraceEnabled) {
        SetTraceLogLevel(LOG_WARNING);
    }
    bool hidden = game->windowMode == GAME_WINDOW_HIDDEN;
    if (hidden && getenv("WAYLAND_DISPLAY"))
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
    SetConfigFlags(GameWindowFlags(game->windowMode, game->perfMode));
    InitWindow(screenWidth, screenHeight, "Voxelcraft - raylib");
    if (!IsWindowReady()) {
        fprintf(stderr, "Failed to create a %sraylib window. "
                        "Run from a graphical desktop session.\n", hidden ? "hidden " : "");
        return false;
    }
    if ((hidden && !VerifyHiddenWindow()) || !GamePluginsStart(game)) {
        CloseWindow();
        return false;
    }
    if (!GameDebugTraceStart(game)) {
        GameDebugTraceStop(game);
        GamePluginsShutdown(game);
        CloseWindow();
        return false;
    }

    int prototypes = HomeNatureLoad(HOME_NATURE_PATH);
    if (!prototypes || game->debugControlEnabled || game->perfMode)
        fprintf(stderr, "HOME_NATURE models=%d path=%s\n", prototypes, HOME_NATURE_PATH);
    SetExitKey(KEY_NULL);
    // Normal play follows the compositor clock. DSL runs retain their fixed
    // 60 Hz frame schedule, while performance runs remain uncapped.
    SetTargetFPS(!game->perfMode && game->debugControlEnabled ? 60 : 0);
    GameWindowCaptureCursor(game->windowMode, false);
    return true;
}

void GameCloseDebugInput(GameRuntime *game)
{
    GameDebugScriptStop(game);
    DebugDslEnvironmentDestroy(game->debugDslEnvironment);
    game->debugDslEnvironment = NULL;
}
