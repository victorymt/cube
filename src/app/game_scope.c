#include "app/game_scope.h"

#include "app/game_debug_value.h"
#include "core/game_notice.h"
#include "gameplay/map_markers.h"
#include "world/world_surface_snapshot.h"

#include <string.h>

void GameUpdateScope(GameRuntime *game, bool blocked)
{
    SurveyScope *scope = &game->scope;
    const CameraRig *rig = CameraManagerRenderRig(&game->cameras);
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    if (blocked || !world.active || world.kind != WORLD_SURFACE_HOME ||
        !rig || !rig->targetValid || rig->target.kind != CAMERA_TARGET_PLAYER) {
        *scope = (SurveyScope){0};
        return;
    }
    const InputFrame *input = InputSourceFrame(&game->inputSource);
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_T, false)) scope->active = !scope->active;
    SurveySignal signal = SurveyScan(SurfaceContractMonuments(WorldCurrentSurfaceContract()),
                                     world, &game->camera);
    // Keep the unaided cue anonymous until the player uses the instrument.
    scope->hint = !scope->active && signal.present && signal.direction.z > .95f;
    scope->signal = scope->active ? signal : (SurveySignal){0};
    if (!scope->active) return;
    // The manager owns the unmodified, height-dependent FOV. Magnify only
    // the fresh render copy, so the next update cannot compound the zoom.
    game->camera.fovy = SurveyScopeFov(game->camera.fovy);
    // Keep aiming guidance in the live readout. A timed notice could remain
    // on screen after the player has already centred the radio signal.
    if (scope->signal.locked && InputFrameKeyPressed(input, NULL, INPUT_KEY_H, false)) {
        if (!SurveyMark(scope)) GameNoticePost("Map full. Remove a pin to mark this site.");
        else GameNoticePost("Radio signal marked. Open the map with M.");
    }
}

bool GameScopeResolve(GameRuntime *game, const char *name, DebugDslValue *out)
{
    if (strncmp(name, "scope.", 6)) return false;
    const char *key = name + 6;
    const SurveySignal *s = &game->scope.signal;
    if (!strcmp(key, "active")) return GameDebugDslBool(out, game->scope.active);
    if (!strcmp(key, "hint")) return GameDebugDslBool(out, game->scope.hint);
    if (!strcmp(key, "fov")) return GameDebugDslNumber(out, game->camera.fovy);
    if (!strcmp(key, "signal")) return GameDebugDslBool(out, s->present);
    if (!strcmp(key, "locked")) return GameDebugDslBool(out, s->locked);
    if (!strcmp(key, "kind")) return GameDebugDslString(out, s->present ? MonumentName(s->kind) : "none");
    if (!strcmp(key, "key")) return GameDebugDslNumber(out, s->key);
    if (!strcmp(key, "range")) return GameDebugDslNumber(out, s->range);
    if (!strcmp(key, "target")) return GameDebugDslNumber(out, MapMarkersTargetId());
    if (!strcmp(key, "pins")) return GameDebugDslNumber(out,
        MapMarkersCount((MapMarkerSurface){WORLD_DIMENSION_HOME, 0}));
    return false;
}
