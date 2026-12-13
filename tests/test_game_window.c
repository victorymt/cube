/* Verify that unattended scenes leave the desktop pointer alone.
 * Scope covers option precedence, creation flags and mocked cursor calls.
 * Native focus and GPU rendering are covered separately by Wayland E2E.
 * Source requirement is the hidden session contract in docs/debug-dsl.md. */
#include "app/game_window.h"

#include <assert.h>
#include <stdio.h>

static int captures, releases, moves;
void EnableCursor(void) { releases++; }
void DisableCursor(void) { captures++; }
void SetMousePosition(int x, int y)
{
    assert(x == 20 && y == 10);
    moves++;
}

int main(void)
{
    char *normal[] = { "game" };
    char *hidden[] = { "game", "--debug-hidden" };
    char *visible[] = { "game", "--debug-visible" };
    char *both[] = { "game", "--debug-visible", "--debug-hidden" };
    assert(GameWindowResolve(1, normal, false) == GAME_WINDOW_VISIBLE);
    assert(GameWindowResolve(1, normal, true) == GAME_WINDOW_HIDDEN);
    assert(GameWindowResolve(2, hidden, false) == GAME_WINDOW_HIDDEN);
    assert(GameWindowResolve(2, visible, true) == GAME_WINDOW_VISIBLE);
    assert(GameWindowResolve(3, both, true) == GAME_WINDOW_INVALID);
    unsigned normalFlags = FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT;
    unsigned quiet = FLAG_WINDOW_HIDDEN | FLAG_WINDOW_UNFOCUSED | FLAG_WINDOW_ALWAYS_RUN;
    assert(GameWindowFlags(GAME_WINDOW_VISIBLE, false) == normalFlags);
    assert(GameWindowFlags(GAME_WINDOW_VISIBLE, true) == FLAG_MSAA_4X_HINT);
    assert(GameWindowFlags(GAME_WINDOW_HIDDEN, false) == (normalFlags | quiet));
    assert(GameWindowFlags(GAME_WINDOW_HIDDEN, true) == (FLAG_MSAA_4X_HINT | quiet));
    GameWindowCaptureCursor(GAME_WINDOW_HIDDEN, true);
    GameWindowCaptureCursor(GAME_WINDOW_HIDDEN, false);
    GameWindowMovePointer(GAME_WINDOW_HIDDEN, (Vector2){20,10});
    assert(!captures && !releases && !moves);
    GameWindowCaptureCursor(GAME_WINDOW_VISIBLE, true);
    GameWindowCaptureCursor(GAME_WINDOW_VISIBLE, false);
    GameWindowMovePointer(GAME_WINDOW_VISIBLE, (Vector2){20,10});
    assert(captures == 1 && releases == 1 && moves == 1);
    puts("window mode and cursor routing passed");
}
