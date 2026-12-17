#include "app/game_internal.h"

#include "app/game_ecology.h"
#include "app/game_landing.h"
#include "app/game_window.h"
#include "gameplay/player_actor.h"
#include "gameplay/player_state.h"
#include "gameplay/ship.h"
#include "presentation/homeworld_map.h"
#include "presentation/starmap.h"
#include "space/space_state.h"
#include "world/flight_motion.h"

void GameUpdateFlightInput(GameRuntime *game, bool landingSkipPressed)
{
    const InputFrame *frame = InputSourceFrame(&game->inputSource);
    bool flightKeys = !GameWorldSimulationUserPaused(game) && !StarMapIsOpen();
    if (flightKeys && InputFrameKeyPressed(frame, &game->inputEvents, INPUT_KEY_TAB, true)) {
        game->cursorReleased = !game->cursorReleased;
        if (game->cursorReleased) {
            if (!ShipAutomaticFlight()) PlayerHaltMotion(&game->player);
            GameWindowCaptureCursor(game->windowMode, false);
        } else {
            GameWindowCaptureCursor(game->windowMode, true);
        }
    }
    // Read each edge once per input frame, even when physics catches up
    // with several ticks. A free pointer belongs to the UI.
    if (flightKeys && !game->cursorReleased && ShipIsDriving() && WorldFlightActive()) {
        ActorBody pilot = PlayerActorBody(&game->player);
        if (InputFrameKeyPressed(frame, &game->inputEvents, INPUT_KEY_G, true))
            ShipSetAutopilot(&pilot, !ShipAutopilotActive());
        else if (InputFrameKeyPressed(frame, &game->inputEvents, INPUT_KEY_U, true))
            ShipSetLandingAssist(&pilot, !ShipLandingAssistActive());
    }
    if (!game->landingTransition.active && !landingSkipPressed &&
        !HomeWorldMapIsOpen() && !StarMapIsOpen() && !game->paused &&
        !game->albumOpen && !game->importDialog.open && ShipIsDriving() &&
        InputFrameKeyPressed(frame, &game->inputEvents, INPUT_KEY_E, true)) {
        if (!WorldIsSpaceActive() ||
            !LandingTransitionBegin(&game->landingTransition,
                                    &game->player)) {
            ActorBody ship = PlayerActorBody(&game->player);
            ShipExit(&ship);
            PlayerApplyActorBody(&game->player, &ship);
        }
    }
}
