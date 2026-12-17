#include "app/game_internal.h"

#include "app/game_ecology.h"
#include "app/game_landing.h"
#include "app/game_ui_input.h"
#include "app/game_window.h"
#include "gameplay/player_actor.h"
#include "gameplay/ship.h"
#include "presentation/starmap.h"
#include "space/space_state.h"

void GameUpdateFlightInput(GameRuntime *game, bool landingSkipPressed)
{
    if (game->perfMode || GameWorldSimulationUserPaused(game) || StarMapIsOpen()) return;
    const InputFrame *frame = InputSourceFrame(&game->inputSource);
    const InputEventState *events = &game->inputEvents;
    if (InputFrameKeyPressed(frame, events, INPUT_KEY_TAB, true)) {
        game->cursorReleased = !game->cursorReleased;
        if (game->cursorReleased) {
            GameHaltOnFootForUi(game);
            GameWindowCaptureCursor(game->windowMode, false);
        } else {
            GameWindowCaptureCursor(game->windowMode, true);
        }
        return; // The pointer delta was sampled before the capture change.
    }
    if (game->cursorReleased || !ShipIsDriving()) return;
    bool scripted = game->debugControlEnabled &&
        (!game->manualInputEnabled || game->scriptedShipInputFrames > 0u);
    if (scripted && !frame->injected) return;

    // A frame can have zero or several physics steps. Apply one-shot controls
    // here so their effects survive until the next step without being replayed.
    ActorBody pilot = PlayerActorBody(&game->player);
    ShipFrameCommands commands = {
        .toggleCruise = InputFrameKeyPressed(frame, events, INPUT_KEY_X, true),
        .brake = InputFrameKeyPressed(frame, events, INPUT_KEY_LEFT_SHIFT, true),
        .refuel = InputFrameKeyPressed(frame, events, INPUT_KEY_R, true),
        .toggleAssist = InputFrameKeyPressed(frame, events, INPUT_KEY_F, true),
        .lockTarget = InputFrameKeyPressed(frame, events, INPUT_KEY_Q, true),
        .toggleNavigation = InputFrameKeyPressed(frame, events, INPUT_KEY_G, true),
        .toggleLanding = InputFrameKeyPressed(frame, events, INPUT_KEY_U, true)
    };
    if (!frame->injected)
        commands.lookDelta = (Vector2){frame->pointerDelta.x, frame->pointerDelta.y};
    ShipApplyFrameCommands(&pilot, &commands);
    PlayerApplyActorBody(&game->player, &pilot);

    if (!landingSkipPressed && InputFrameKeyPressed(frame, events, INPUT_KEY_E, true)) {
        if (!WorldIsSpaceActive() ||
            !LandingTransitionBegin(&game->landingTransition,
                                    &game->player)) {
            ActorBody ship = PlayerActorBody(&game->player);
            ShipExit(&ship);
            PlayerApplyActorBody(&game->player, &ship);
        }
    }
}
