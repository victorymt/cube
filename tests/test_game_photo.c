// Free photography must leave the pilot in place while physical input moves
// the camera. Exercise key mapping, orbit isolation, HUD restoration and the
// terrain gate on return from a remote view. World queries are stubbed here.
// The planet-photo replay checks real streaming and the rendered scene.
#include "app/game_photo.h"
#include "app/game_runtime.h"
#include "app/game_ecology.h"
#include "gameplay/player_motion.h"
#include "presentation/starmap.h"
#include "space/space_state.h"
#include "world/world_environment.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static GameRuntime game;
static bool home = true;
static bool missing;

bool HomeWorldSurfaceIsActive(void) { return home; }
bool StarMapIsOpen(void) { return false; }
bool GameWorldSimulationPaused(const GameRuntime *g) { return g->paused; }
uint32_t WorldCurrentSurfaceId(void) { return 1; }
int WorldSurfaceMapOriginX(void) { return 0; }
int WorldSurfaceMapOriginZ(void) { return 0; }
int PlayerMissingSurfaceChunkCount(Vector3 position)
{
    assert(position.x == game.player.position.x);
    return missing ? 1 : 0;
}

static void Frame(InputKey key)
{
    InputFrame *frame = &game.inputSource.frame;
    InputFrameReset(frame, 1);
    if (key == INPUT_KEY_UNKNOWN) return;
    frame->keysDown[key] = true;
    assert(InputFramePush(frame, &(InputEvent){.type=INPUT_EVENT_KEY_DOWN, .key=key}));
}

int main(void)
{
    game.screen = SCREEN_PLAYING;
    game.camera = (Camera3D){ .position={40, 150, 0}, .target={40, 150, 1024},
        .up={0, 1, 0}, .fovy=70, .projection=CAMERA_PERSPECTIVE };
    game.player.position = (Vector3){40, 148, 0};
    Frame(INPUT_KEY_F2);
    home = false;
    assert(!GameUpdatePhotoControls(&game, .05f));
    home = true;
    game.paused = true;
    assert(!GameUpdatePhotoControls(&game, .05f));
    game.paused = false;
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(game.photoActive && game.hideHud && !GamePhotoShowShip(&game));
    Frame(INPUT_KEY_E);
    InputFrame *frame = &game.inputSource.frame;
    frame->keysDown[INPUT_KEY_D] = true;
    frame->keysDown[INPUT_KEY_LEFT_SHIFT] = true;
    assert(InputFramePush(frame, &(InputEvent){.type=INPUT_EVENT_WHEEL, .wheel=3}));
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(game.camera.fovy == 64 && game.photo.speed == 32);
    assert(fabs(game.camera.position.x - 33.6f) < 0.01f && GamePhotoShowShip(&game));
    assert(game.player.position.x == 40 && game.player.position.y == 148);
    Frame(INPUT_KEY_W);
    frame->pointerDelta = (InputPoint){12, 5};
    game.debugControlEnabled = true;
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(game.camera.position.z == 0 && game.camera.target.y == 150);
    game.manualInputEnabled = true;
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(game.camera.position.z > 1.5f && game.camera.target.y < 150);
    Frame(INPUT_KEY_R);
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(game.camera.position.x == 40 && game.camera.position.z == 0);
    assert(game.camera.fovy == 70 && game.photo.speed == 16);
    Frame(INPUT_KEY_ESCAPE);
    assert(GameUpdatePhotoControls(&game, .05f));
    assert(!game.photoActive && !game.hideHud && game.photoReturning);
    missing = true;
    Frame(INPUT_KEY_UNKNOWN);
    assert(GameUpdatePhotoControls(&game, .05f));
    missing = false;
    assert(!GameUpdatePhotoControls(&game, .05f));
    assert(!game.photoReturning);
    game.hideHud = true;
    Frame(INPUT_KEY_F2);
    assert(GameUpdatePhotoControls(&game, .05f) && game.photoActive);
    Frame(INPUT_KEY_F2);
    assert(GameUpdatePhotoControls(&game, .05f) && !game.photoActive);
    assert(game.hideHud);
    game.player.position.y = 396000;
    missing = true;
    Frame(INPUT_KEY_UNKNOWN);
    assert(!GameUpdatePhotoControls(&game, .05f));
    assert(!game.photoReturning);
    puts("game photo controls passed");
    return 0;
}
