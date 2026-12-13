#ifndef VOXELCRAFT_GAME_WINDOW_H
#define VOXELCRAFT_GAME_WINDOW_H

#include "raylib.h"

typedef enum GameWindowMode {
    GAME_WINDOW_VISIBLE,
    GAME_WINDOW_HIDDEN,
    GAME_WINDOW_INVALID
} GameWindowMode;

GameWindowMode GameWindowResolve(int argc, char **argv, bool automated);

static inline unsigned GameWindowFlags(GameWindowMode mode, bool perf)
{
    unsigned flags = FLAG_MSAA_4X_HINT;
    if (!perf) flags |= FLAG_VSYNC_HINT;
    if (mode == GAME_WINDOW_HIDDEN)
        flags |= FLAG_WINDOW_HIDDEN | FLAG_WINDOW_UNFOCUSED | FLAG_WINDOW_ALWAYS_RUN;
    return flags;
}

// Both raylib cursor transitions also warp the pointer to the window center.
static inline void GameWindowCaptureCursor(GameWindowMode mode, bool capture)
{
    if (mode != GAME_WINDOW_VISIBLE) return;
    if (capture) DisableCursor();
    else EnableCursor();
}

static inline void GameWindowMovePointer(GameWindowMode mode, Vector2 position)
{
    if (mode == GAME_WINDOW_VISIBLE)
        SetMousePosition((int)position.x, (int)position.y);
}

// Read the native window, rather than echoing the requested configuration.
bool GameWindowIsolated(void);

#endif
