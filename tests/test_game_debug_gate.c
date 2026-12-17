/* Debug DSL screen gate contract: UI click and key commands are valid on both
 * the start and playing screens, while gameplay-only commands remain gated.
 * This covers gate decisions only; parsing and event routing belong to
 * test_debug_control, UI event tests, and end-to-end DSL probes. It prevents
 * the start-button probe from being rejected by an inconsistent gate.
 * Source: docs/debug-dsl.md and the start-screen UI click bug. */
#include "app/game_debug_gate.h"
#include "app/game_runtime.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool inSpace;
bool WorldIsSurfaceActive(void) { return false; }
bool WorldIsSpaceActive(void) { return inSpace; }

static bool driving;
bool ShipIsDriving(void) { return driving; }

static void AssertUiCommandsAllowed(GameRuntime *game)
{
    assert(GameDebugDslCommandBlocked(
               game, DEBUG_CONTROL_COMMAND_UI_CLICK) == NULL);
    assert(GameDebugDslCommandBlocked(
               game, DEBUG_CONTROL_COMMAND_UI_WHEEL) == NULL);
    assert(GameDebugDslCommandBlocked(
               game, DEBUG_CONTROL_COMMAND_UI_KEY) == NULL);
}

int main(void)
{
    GameRuntime game = { .screen = SCREEN_START };
    AssertUiCommandsAllowed(&game);
    assert(strcmp(GameDebugDslCommandBlocked(
                      &game, DEBUG_CONTROL_COMMAND_PAUSE),
                  "not_playing") == 0);

    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_PHOTO));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_RENDER_SHADER));
    game.screen = SCREEN_PLAYING;
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_PHOTO));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_RENDER_SHADER));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LAND));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LOADOUT));
    driving = true;
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LAND));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LOADOUT));
    game.photoActive = true;
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LAND));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SHIP_LOADOUT));
    driving = false;
    AssertUiCommandsAllowed(&game);
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_SCREENSHOT));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_PHOTO));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_RENDER_DEBUG));
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_RENDER_SHADER));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_LOOK));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_MOUSE_LEFT));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_HUD_SHOW));
    game.photoActive = false;
    game.photoReturning = true;
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_TELEPORT));
    game.photoReturning = false;
    AssertUiCommandsAllowed(&game);
    assert(GameDebugDslCommandBlocked(
               &game, DEBUG_CONTROL_COMMAND_PAUSE) == NULL);
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_PROFILE));
    inSpace = true;
    assert(!GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_PROFILE));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_WAIT));
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_AUDIT));
    game.streamAudit.active = true;
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_PROFILE));
    game.streamAudit.active = false;
    game.screen = SCREEN_START;
    assert(GameDebugDslCommandBlocked(&game, DEBUG_CONTROL_COMMAND_STREAM_PROFILE));

    puts("game debug gate tests passed");
    return 0;
}
