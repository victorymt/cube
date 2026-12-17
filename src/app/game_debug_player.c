#include "app/game_debug_player.h"

#include "app/game_debug_trace.h"
#include "presentation/homeworld_map.h"
#include "presentation/starmap.h"
#include "app/game_runtime.h"
#include "core/config.h"
#include "core/debug_control.h"
#include "gameplay/player.h"
#include "gameplay/player_state.h"
#include "gameplay/player_motion.h"
#include "world/monument.h"
#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"
#include "world/world_state.h"

#include "raylib.h"
#include "raymath.h"

#include <math.h>

void GameDebugTeleport(GameRuntime *game)
{
    if (game->screen != SCREEN_PLAYING) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL teleport error reason=not_playing\n");
        return;
    }
    PlayerPlaceAt(&game->player,
        (Vector3){ game->debugControl.teleport.x,
                   game->debugControl.teleport.y,
                   game->debugControl.teleport.z },
        Vector3Zero(), game->debugControl.teleport.yaw,
        game->debugControl.teleport.pitch, false, game->player.floating);
    PlayerResetRuntimeState(&game->player);
    game->scriptedInputFrames = 0u;
    game->scriptedInputFirstFrame = false;
    DebugControlReply(&game->debugControl,
                      "DEBUG_CONTROL teleport ok position=%.6f,%.6f,%.6f\n",
                      game->player.position.x, game->player.position.y,
                      game->player.position.z);
    GameDebugTraceEvent(game, "teleport");
}

static void LookAtMonument(GameRuntime *game)
{
    DebugControl *c = &game->debugControl;
    const MonumentAtlas *atlas = WorldIsSurfaceActive() ?
        SurfaceContractMonuments(WorldCurrentSurfaceContract()) : NULL;
    const MonumentSite *site = MonumentFind(atlas, c->monumentKind, c->monumentOrdinal);
    SurfacePose observer, view;
    if (!site || !PlayerSurfacePoseFromLocal(game->player.position, &observer)) {
        GameDebugMarkCommandError(game, "look_monument_unavailable_site");
        DebugControlReply(c, "DEBUG_CONTROL look monument error reason=unavailable_site\n");
        return;
    }
    Vector3 from = SurfacePointToLocal(&site->frame, observer.position);
    Vector3 target = {c->lookAtX, c->lookAtY, c->lookAtZ};
    double yaw;
    if (!MonumentView(site, from, target, &view, &yaw)) {
        GameDebugMarkCommandError(game, "look_monument_invalid_direction");
        DebugControlReply(c, "DEBUG_CONTROL look monument error reason=invalid_direction\n");
        return;
    }
    PlayerSetLook(&game->player, (float)yaw, (float)view.pitch);
    DebugControlReply(c, "DEBUG_CONTROL look monument ok key=%u local=%.3f,%.3f,%.3f "
                      "yaw=%.7f pitch=%.7f\n", site->key, from.x, from.y, from.z,
                      game->player.yaw, game->player.pitch);
    GameDebugTraceEvent(game, "look-monument");
}

void GameDebugLook(GameRuntime *game)
{
    if (game->screen != SCREEN_PLAYING) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL look error reason=not_playing\n");
        return;
    }
    if (game->debugControl.lookMonument) {
        LookAtMonument(game);
        return;
    }
    if (game->debugControl.lookAt) {
        float dx = game->debugControl.lookAtX - game->player.position.x;
        float dy = game->debugControl.lookAtY -
            (game->player.position.y + EYE_HEIGHT);
        float dz = game->debugControl.lookAtZ - game->player.position.z;
        float horizontal = sqrtf(dx * dx + dz * dz);
        if (horizontal > 0.0001f) {
            PlayerSetLook(&game->player, atan2f(dx, dz),
                          atan2f(dy, horizontal));
        } else {
            PlayerSetLook(&game->player, game->player.yaw,
                          dy >= 0.0f ? 1.45f : -1.45f);
        }
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL look at ok target=%.3f,%.3f,%.3f "
                          "yaw=%.6f pitch=%.6f\n",
                          game->debugControl.lookAtX, game->debugControl.lookAtY,
                          game->debugControl.lookAtZ, game->player.yaw,
                          game->player.pitch);
        GameDebugTraceEvent(game, "look-at");
        return;
    }
    if (game->debugControl.lookRelative) {
        PlayerSetLook(&game->player,
                      game->player.yaw + game->debugControl.lookYaw,
                      game->player.pitch + game->debugControl.lookPitch);
    } else {
        PlayerSetLook(&game->player, game->debugControl.lookYaw,
                      game->debugControl.lookPitch);
    }
    DebugControlReply(&game->debugControl,
                      "DEBUG_CONTROL look ok yaw=%.6f pitch=%.6f\n",
                      game->player.yaw, game->player.pitch);
    GameDebugTraceEvent(game, "look");
}

void GameDebugApplyInput(GameRuntime *game)
{
    if (game->screen != SCREEN_PLAYING) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL input error reason=not_playing\n");
        return;
    }
    game->scriptedPlayerInput = (PlayerInput){
        .forward = game->debugControl.playerInput.forward,
        .strafe = game->debugControl.playerInput.strafe,
        .vertical = game->debugControl.playerInput.vertical,
        .sprint = game->debugControl.playerInput.sprint
    };
    game->scriptedInputFrames = game->debugControl.playerInput.frames;
    game->scriptedInputFirstFrame = true;
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL input ok forward=%.3f strafe=%.3f "
        "vertical=%.3f sprint=%d frames=%u\n",
        game->scriptedPlayerInput.forward, game->scriptedPlayerInput.strafe,
        game->scriptedPlayerInput.vertical,
        game->scriptedPlayerInput.sprint ? 1 : 0, game->scriptedInputFrames);
}

// Only queue keys routed by the windowless menus, scope, hotbar and flight
// controls. In particular, never open the import dialog or edit audio settings.
static bool SimulationKeyAvailable(const GameRuntime *game, InputKey key)
{
    if (key == INPUT_KEY_ESCAPE) return true;
    if (game->screen == SCREEN_START)
        return key == INPUT_KEY_ENTER || key == INPUT_KEY_TAB ||
               key == INPUT_KEY_BACKSPACE;
    if (game->paused) return key == INPUT_KEY_ENTER;
    if (game->landingTransition.active) return key == INPUT_KEY_E;
    return (key >= INPUT_KEY_0 && key <= INPUT_KEY_9) ||
           key == INPUT_KEY_TAB || key == INPUT_KEY_T || key == INPUT_KEY_H ||
           key == INPUT_KEY_E || key == INPUT_KEY_X || key == INPUT_KEY_LEFT_SHIFT ||
           key == INPUT_KEY_R || key == INPUT_KEY_F || key == INPUT_KEY_Q ||
           key == INPUT_KEY_G || key == INPUT_KEY_U;
}

GameDebugDispatchResult GameDebugUiInput(GameRuntime *game, DebugControlCommand command)
{
    switch (command) {
    case DEBUG_CONTROL_COMMAND_UI_WHEEL:
    case DEBUG_CONTROL_COMMAND_UI_CLICK: {
        if (game->screen != SCREEN_START && game->screen != SCREEN_PLAYING) {
            GameDebugMarkCommandError(game, "invalid_ui_screen");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        InputPoint point = { game->debugControl.uiX, game->debugControl.uiY };
        bool wheel = command == DEBUG_CONTROL_COMMAND_UI_WHEEL;
        bool queued = wheel ? game->inputSource.pendingCount <= INPUT_EVENT_MAX_EVENTS-2 &&
            InputSourceInjectPointer(&game->inputSource, point) &&
            InputSourceInjectWheel(&game->inputSource, game->debugControl.uiWheel) :
            InputSourceInjectClick(&game->inputSource, point, INPUT_BUTTON_LEFT);
        if (!queued) {
            GameDebugMarkCommandError(game, "input_rejected");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL ui %s scheduled x=%.3f y=%.3f\n",
                          wheel ? "wheel" : "click", point.x, point.y);
        return GAME_DEBUG_DISPATCH_HANDLED;
    }
    case DEBUG_CONTROL_COMMAND_UI_KEY: {
        InputKey key = INPUT_KEY_UNKNOWN;
        if (!InputKeyFromName(game->debugControl.uiKey, &key)) {
            GameDebugMarkCommandError(game, "invalid_ui_key");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        if (game->screen != SCREEN_START && game->screen != SCREEN_PLAYING) {
            GameDebugMarkCommandError(game, "invalid_ui_screen");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        if (game->debugSimulate && !SimulationKeyAvailable(game, key)) {
            GameDebugMarkCommandError(game, "simulation_key_unavailable");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        // World hotbar selection normally polls raylib directly. Honour the
        // same 1..9,0 mapping when replaying a key through the UI channel.
        if (!game->photoActive && !game->photoReturning &&
            game->screen == SCREEN_PLAYING && !game->inventoryOpen &&
            !game->paused && !game->cursorReleased && !game->albumOpen &&
            !game->importDialog.open && !HomeWorldMapIsOpen() && !StarMapIsOpen() &&
            key>=INPUT_KEY_0 && key<=INPUT_KEY_9) {
            game->selectedIndex=key==INPUT_KEY_0 ? 9 : (int)key-INPUT_KEY_1;
        }
        if (!InputSourceInjectKey(&game->inputSource, key, true) ||
            !InputSourceInjectKey(&game->inputSource, key, false)) {
            GameDebugMarkCommandError(game, "input_rejected");
            return GAME_DEBUG_DISPATCH_HANDLED;
        }
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL ui key scheduled key=%s\n",
                          InputKeyName(key));
        return GAME_DEBUG_DISPATCH_HANDLED;
    }
    default:
        return GAME_DEBUG_DISPATCH_UNHANDLED;
    }
}
