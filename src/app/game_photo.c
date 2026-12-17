#include "app/game_photo.h"

#include "app/game_debug.h"
#include "app/game_ecology.h"
#include "app/game_player_input.h"
#include "app/game_runtime.h"
#include "gameplay/player_motion.h"
#include "presentation/render_ui.h"
#include "presentation/environment_presentation.h"
#include "presentation/starmap.h"
#include "space/space_state.h"
#include "world/world_environment.h"

#include <math.h>
#include <stdio.h>

static bool BeginPhoto(GameRuntime *game)
{
    if (game->photoActive) return true;
    if (game->screen != SCREEN_PLAYING || game->perfMode || game->cursorReleased ||
        GameWorldSimulationPaused(game) || StarMapIsOpen() || !HomeWorldSurfaceIsActive() ||
        !PhotoCameraBegin(&game->photo, game->camera, WorldCurrentSurfaceId(),
                          WorldSurfaceMapOriginX(), WorldSurfaceMapOriginZ())) return false;
    game->photoPreviousHideHud = game->hideHud;
    game->hideHud = true;
    game->photoHelp = false;
    game->photoActive = true;
    return true;
}

static void EndPhoto(GameRuntime *game)
{
    if (!game->photoActive) return;
    game->photoActive = false;
    game->photo.tuning = PHOTO_NEUTRAL;
    game->photoReturning = true;
    game->hideHud = game->photoPreviousHideHud;
    game->camera = game->photo.entry;
}

bool GamePhotoShowShip(const GameRuntime *game)
{
    if (!game->photoActive) return game->thirdPerson;
    // Keep first-person cockpits clear until the camera is outside the hull.
    if (game->thirdPerson) return true;
    SurfaceVector delta = SurfaceVectorSubtract(game->photo.pose.position,
                                                 game->photo.entryPosition);
    return SurfaceVectorLength(delta) > 3.0;
}

float GamePhotoApplyTuning(const GameRuntime *game,
                           EnvironmentPresentationState *presentation)
{
    if (!game->photoActive) return 0;
    PhotoTuning t = game->photo.tuning;
    float extinction = t.fog * .001f;
    presentation->directLightScale *= t.light;
    presentation->fogDensity += extinction;
    presentation->exposure *= exp2f(t.exposure);
    return extinction;
}

static float Adjust(const InputFrame *frame, float value, InputKey less,
                    InputKey more, float low, float high)
{
    int step = (int)InputFrameKeyPressed(frame, NULL, more, false) -
               (int)InputFrameKeyPressed(frame, NULL, less, false);
    return fminf(high, fmaxf(low, value + step * .125f));
}

static void TunePhoto(PhotoTuning *t, const InputFrame *frame)
{
    if (InputFrameKeyPressed(frame, NULL, INPUT_KEY_0, false)) {
        *t = PHOTO_NEUTRAL;
        return;
    }
    t->light = Adjust(frame, t->light, INPUT_KEY_1, INPUT_KEY_2, 0, 2);
    t->fog = Adjust(frame, t->fog, INPUT_KEY_3, INPUT_KEY_4, 0, 2);
    t->exposure = Adjust(frame, t->exposure, INPUT_KEY_5, INPUT_KEY_6, -1, 1);
}

static void FlyCamera(PhotoCamera *camera, const InputFrame *frame, float dt)
{
    PlayerInput input = GamePlayerInputFromFrame(frame);
    float wheel = InputFrameWheel(frame, NULL, false);
    int gear = (int)InputFrameKeyPressed(frame, NULL, INPUT_KEY_E, false) -
               (int)InputFrameKeyPressed(frame, NULL, INPUT_KEY_Q, false);
    if (wheel || gear)
        PhotoCameraSetLens(camera, camera->view.fovy - wheel * 2,
                           ldexpf(camera->speed, gear));
    if (input.lookDelta.x || input.lookDelta.y) {
        double scale = MOUSE_SENSITIVITY * camera->view.fovy / CAMERA_MIN_FOV;
        PhotoCameraLook(camera, PhotoCameraYaw(camera) - input.lookDelta.x * scale,
                        camera->pose.pitch - input.lookDelta.y * scale);
    }
    double length = hypot(hypot(input.strafe, input.forward), input.vertical);
    if (length > 0 && isfinite(dt) && dt > 0) {
        double distance = fmin(dt, 0.1) * camera->speed * (input.sprint ? 4 : 1) / length;
        PhotoCameraMove(camera, distance * input.strafe, distance * input.vertical,
                        distance * input.forward);
    }
}

bool GameUpdatePhotoControls(GameRuntime *game, float dt)
{
    const InputFrame *frame = InputSourceFrame(&game->inputSource);
    bool toggle = InputFrameKeyPressed(frame, NULL, INPUT_KEY_F2, false);
    if (game->photoReturning) {
        // The previous camera may have evicted the actor's entire terrain
        // neighbourhood. Keep physics paused until the actor has support.
        if (game->player.position.y >= SURFACE_MAX_Y_EXCLUSIVE ||
            PlayerMissingSurfaceChunkCount(game->player.position) == 0)
            game->photoReturning = false;
        else return true;
    }
    if (!game->photoActive) return toggle && BeginPhoto(game);
    if (toggle || InputFrameKeyPressed(frame, NULL, INPUT_KEY_ESCAPE, false)) {
        EndPhoto(game);
        return true;
    }
    if (InputFrameKeyPressed(frame, NULL, INPUT_KEY_F1, false))
        game->photoHelp = !game->photoHelp;
    TunePhoto(&game->photo.tuning, frame);
    if (InputFrameKeyPressed(frame, NULL, INPUT_KEY_R, false))
        PhotoCameraReset(&game->photo);
    else if (!game->debugControlEnabled || game->manualInputEnabled)
        FlyCamera(&game->photo, frame, dt);
    game->camera = game->photo.view;
    return true;
}

void GameDrawPhotoHelp(const GameRuntime *game)
{
    if (!game->photoActive || !game->photoHelp || game->screenshotPending) return;
    char status[128];
    snprintf(status, sizeof status, "PHOTO     %.2f m/s     FOV %.1f     %.1f m",
             game->photo.speed, game->camera.fovy, game->camera.position.y);
    const char *keys = "WASD  Space/Ctrl  Shift x4  Q/E speed  Wheel zoom";
    const char *actions = "R reset   F1 hide   F10 capture   F2/Esc return";
    PhotoTuning t = game->photo.tuning;
    char tuning[128];
    snprintf(tuning, sizeof tuning, "1/2 Sun %.3fx   3/4 Fog %.3f/km   5/6 EV %+.3f   0 Clear",
             t.light, t.fog, t.exposure);
    int size = GetScreenWidth() < 820 ? 14 : 18;
    int width = UiMeasureText(tuning, size);
    int height = 4 * (size + 7) + 16;
    int y = GetScreenHeight() - height - 18;
    DrawRectangle(18, y, width + 32, height, (Color){10, 22, 29, 206});
    UiDrawText(status, 34, y + 10, size, (Color){172, 230, 248, 255});
    UiDrawText(keys, 34, y + 17 + size, size, WHITE);
    UiDrawText(tuning, 34, y + 24 + 2 * size, size, (Color){255, 222, 160, 255});
    UiDrawText(actions, 34, y + 31 + 3 * size, size, WHITE);
}

void GameDebugPhoto(GameRuntime *game)
{
    DebugControl *control = &game->debugControl;
    const double *arg = control->photoArgs;
    PhotoCamera *camera = &game->photo;
    if (control->photoAction == DEBUG_PHOTO_OFF) {
        EndPhoto(game);
    } else if (control->photoAction == DEBUG_PHOTO_ON) {
        if (!BeginPhoto(game)) {
            GameDebugMarkCommandError(game, "photo_unavailable");
            return;
        }
    } else if (!game->photoActive) {
        GameDebugMarkCommandError(game, "photo_inactive");
        return;
    } else {
        bool ok = true;
        switch (control->photoAction) {
        case DEBUG_PHOTO_RESET: ok = PhotoCameraReset(camera); break;
        case DEBUG_PHOTO_LOOK: ok = PhotoCameraLook(camera, arg[0], arg[1]); break;
        case DEBUG_PHOTO_MOVE: ok = PhotoCameraMove(camera, arg[0], arg[1], arg[2]); break;
        case DEBUG_PHOTO_SPEED: PhotoCameraSetLens(camera, camera->view.fovy, arg[0]); break;
        case DEBUG_PHOTO_FOV: PhotoCameraSetLens(camera, arg[0], camera->speed); break;
        case DEBUG_PHOTO_LIGHT: camera->tuning.light = arg[0]; break;
        case DEBUG_PHOTO_FOG: camera->tuning.fog = arg[0]; break;
        case DEBUG_PHOTO_EXPOSURE: camera->tuning.exposure = arg[0]; break;
        case DEBUG_PHOTO_NEUTRAL: camera->tuning = PHOTO_NEUTRAL; break;
        default: ok = false; break;
        }
        if (!ok) {
            GameDebugMarkCommandError(game, "invalid_photo_pose");
            return;
        }
        game->camera = camera->view;
    }
    DebugControlReply(control, "DEBUG_CONTROL photo active=%d fov=%.3f speed=%.3f "
                      "light=%.6f fog=%.6f exposure=%.6f\n",
                      game->photoActive, game->camera.fovy,
                      game->photoActive ? camera->speed : 0.0f,
                      game->photoActive ? camera->tuning.light : 1.0f,
                      camera->tuning.fog, camera->tuning.exposure);
}
