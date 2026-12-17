#include "app/game_debug_gate.h"

#include "app/game_runtime.h"
#include "app/game_ui_input.h"
#include "gameplay/ship.h"

#include <stddef.h>
#include <string.h>

void GameDebugApplyPauseCommand(GameRuntime *game)
{
    game->paused = game->debugControl.pauseEnabled;
    GameHaltOnFootForUi(game);
    game->cursorReleased = false;
    if (!game->debugSimulate)
        GameWindowCaptureCursor(game->windowMode, !game->paused);
    DebugControlReply(&game->debugControl,
                      "DEBUG_CONTROL pause enabled=%d\n",
                      game->paused ? 1 : 0);
}

bool GameDebugFieldNeedsRenderer(const char *name)
{
    static const char *const prefixes[] = {
        "render.", "ui.", "perf.", "world.map_", "stream.lod_",
        "stream.cube.target_lod_", "interaction.mouse_left_mesh_",
        "evolution.preview_", "evolution.scenario_"
    };
    static const char *const fields[] = {
        "stream.cube.visual_ready", "stream.chunks.lod_consistency",
        "stream.chunks.upload_budget_deferrals",
        "camera.photo", "camera.returning", "camera.speed", "camera.light",
        "camera.fog", "camera.exposure"
    };
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(*prefixes); i++)
        if (!strncmp(name, prefixes[i], strlen(prefixes[i]))) return true;
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++)
        if (!strcmp(name, fields[i])) return true;
    return false;
}

static const char *SimulationCommandBlocked(
    const GameRuntime *game, DebugControlCommand command)
{
    switch (command) {
    case DEBUG_CONTROL_COMMAND_INPUT_MODE:
        return game->debugControl.manualInput ? "physical_input_unavailable" : NULL;
    case DEBUG_CONTROL_COMMAND_SCREENSHOT:
    case DEBUG_CONTROL_COMMAND_CGA_VISIBLE:
    case DEBUG_CONTROL_COMMAND_WATER_DEBUG:
    case DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH:
    case DEBUG_CONTROL_COMMAND_STREAM_PROFILE:
    case DEBUG_CONTROL_COMMAND_STREAM_AUDIT:
    case DEBUG_CONTROL_COMMAND_MAP:
    case DEBUG_CONTROL_COMMAND_MAP_ZOOM:
    case DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS:
    case DEBUG_CONTROL_COMMAND_UI_CLICK:
    case DEBUG_CONTROL_COMMAND_UI_WHEEL:
    case DEBUG_CONTROL_COMMAND_SHIP_EXHAUST:
    case DEBUG_CONTROL_COMMAND_SHIP_DUST:
    case DEBUG_CONTROL_COMMAND_PHOTO:
    case DEBUG_CONTROL_COMMAND_RENDER_PICK:
    case DEBUG_CONTROL_COMMAND_RENDER_DEBUG:
    case DEBUG_CONTROL_COMMAND_RENDER_SHADER:
    case DEBUG_CONTROL_COMMAND_RENDER_FAR:
    case DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY:
    case DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL:
    case DEBUG_CONTROL_COMMAND_RENDER_ROCK:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_ATLAS:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_PREVIEW:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_POSE:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_SCENARIO:
        return "renderer_unavailable";
    default:
        return NULL;
    }
}

const char *GameDebugDslCommandBlocked(
    const GameRuntime *game, DebugControlCommand command)
{
    if (game->debugSimulate) {
        const char *blocked = SimulationCommandBlocked(game, command);
        if (blocked) return blocked;
    }
    if (game->photoActive || game->photoReturning) {
        switch (command) {
        case DEBUG_CONTROL_COMMAND_PHOTO:
        case DEBUG_CONTROL_COMMAND_STATUS:
        case DEBUG_CONTROL_COMMAND_UI_KEY:
        case DEBUG_CONTROL_COMMAND_UI_WHEEL:
        case DEBUG_CONTROL_COMMAND_UI_CLICK:
        case DEBUG_CONTROL_COMMAND_SCREENSHOT:
        case DEBUG_CONTROL_COMMAND_INPUT_MODE:
        case DEBUG_CONTROL_COMMAND_WORLD_TIME:
        case DEBUG_CONTROL_COMMAND_WEATHER_FORCE:
        case DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_FORCE:
        case DEBUG_CONTROL_COMMAND_VIEW_DISTANCE:
        case DEBUG_CONTROL_COMMAND_RENDER_DEBUG:
        case DEBUG_CONTROL_COMMAND_RENDER_SHADER:
        case DEBUG_CONTROL_COMMAND_RENDER_FAR:
        case DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY:
        case DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL:
        case DEBUG_CONTROL_COMMAND_RENDER_ROCK:
        case DEBUG_CONTROL_COMMAND_RENDER_PICK:
        case DEBUG_CONTROL_COMMAND_QUIT:
            break;
        default:
            return "photo_active";
        }
    }
    switch (command) {
    case DEBUG_CONTROL_COMMAND_START:
        return game->screen == SCREEN_START ? NULL : "already_playing";
    case DEBUG_CONTROL_COMMAND_TERRAIN_FLAT:
    case DEBUG_CONTROL_COMMAND_TERRAIN_VARIED:
    case DEBUG_CONTROL_COMMAND_TERRAIN_HISTORY:
    case DEBUG_CONTROL_COMMAND_WORLD_SEED:
        return game->screen == SCREEN_START ? NULL : "already_playing";
    case DEBUG_CONTROL_COMMAND_SCREENSHOT:
    case DEBUG_CONTROL_COMMAND_HUD_HIDE:
    case DEBUG_CONTROL_COMMAND_HUD_SHOW:
    case DEBUG_CONTROL_COMMAND_HUD_DEBUG_ON:
    case DEBUG_CONTROL_COMMAND_HUD_DEBUG_OFF:
    case DEBUG_CONTROL_COMMAND_PAUSE:
    case DEBUG_CONTROL_COMMAND_SAVE:
    case DEBUG_CONTROL_COMMAND_LOAD:
    case DEBUG_CONTROL_COMMAND_TELEPORT:
    case DEBUG_CONTROL_COMMAND_LOOK:
    case DEBUG_CONTROL_COMMAND_INPUT:
    case DEBUG_CONTROL_COMMAND_MOUSE_LEFT:
    case DEBUG_CONTROL_COMMAND_MOUSE_RIGHT:
    case DEBUG_CONTROL_COMMAND_VIEW:
    case DEBUG_CONTROL_COMMAND_PHOTO:
    case DEBUG_CONTROL_COMMAND_RENDER_PICK:
    case DEBUG_CONTROL_COMMAND_RENDER_DEBUG:
    case DEBUG_CONTROL_COMMAND_RENDER_SHADER:
    case DEBUG_CONTROL_COMMAND_RENDER_FAR:
    case DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY:
    case DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL:
    case DEBUG_CONTROL_COMMAND_RENDER_ROCK:
    case DEBUG_CONTROL_COMMAND_SHIP_BEGIN:
    case DEBUG_CONTROL_COMMAND_SHIP_ENTER:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_ADVANCE:
    case DEBUG_CONTROL_COMMAND_EVOLUTION_ATLAS:
    case DEBUG_CONTROL_COMMAND_BLOCK_INSPECT:
    case DEBUG_CONTROL_COMMAND_BLOCK_SET:
    case DEBUG_CONTROL_COMMAND_FLORA_INSPECT:
        return game->screen == SCREEN_PLAYING ? NULL : "not_playing";
    case DEBUG_CONTROL_COMMAND_UI_CLICK:
    case DEBUG_CONTROL_COMMAND_UI_WHEEL:
    case DEBUG_CONTROL_COMMAND_UI_KEY:
        return game->screen == SCREEN_START || game->screen == SCREEN_PLAYING
            ? NULL : "invalid_ui_screen";
    case DEBUG_CONTROL_COMMAND_SHIP_CRUISE:
    case DEBUG_CONTROL_COMMAND_SHIP_BRAKE:
    case DEBUG_CONTROL_COMMAND_SHIP_LOADOUT:
    case DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT:
    case DEBUG_CONTROL_COMMAND_SHIP_LAND:
    case DEBUG_CONTROL_COMMAND_SHIP_EXIT:
    case DEBUG_CONTROL_COMMAND_SHIP_INPUT:
    case DEBUG_CONTROL_COMMAND_SHIP_EXHAUST:
        return game->screen == SCREEN_PLAYING && ShipIsDriving()
            ? NULL : "not_driving";
    case DEBUG_CONTROL_COMMAND_SHIP_DUST:
        return game->screen == SCREEN_PLAYING && ShipIsDriving() &&
                       WorldIsSurfaceActive()
            ? NULL : "no_surface_ship";
    case DEBUG_CONTROL_COMMAND_MAP:
    case DEBUG_CONTROL_COMMAND_MAP_ZOOM:
    case DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS:
    case DEBUG_CONTROL_COMMAND_WORLD_TOPOLOGY:
    case DEBUG_CONTROL_COMMAND_MARKER_ADD:
    case DEBUG_CONTROL_COMMAND_MARKER_LIST:
    case DEBUG_CONTROL_COMMAND_MARKER_TARGET:
    case DEBUG_CONTROL_COMMAND_MARKER_REMOVE:
    case DEBUG_CONTROL_COMMAND_FLUID_SET:
    case DEBUG_CONTROL_COMMAND_FLUID_STEP:
    case DEBUG_CONTROL_COMMAND_WEATHER_INSPECT:
    case DEBUG_CONTROL_COMMAND_WEATHER_FORCE:
    case DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_FORCE:
    case DEBUG_CONTROL_COMMAND_WEATHER_FIRE_IGNITE:
    case DEBUG_CONTROL_COMMAND_WEATHER_FIRE_SUPPRESS:
    case DEBUG_CONTROL_COMMAND_WEATHER_FIRE_CLEAR:
    case DEBUG_CONTROL_COMMAND_WEATHER_STEP:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_INSPECT:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_VENTS:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_FORCE:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_STOP:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_STEP:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_FIND:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_LOCATE:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_MOUNTAIN:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY:
    case DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY_WORLD:
    case DEBUG_CONTROL_COMMAND_BLOCK_GALLERY:
    case DEBUG_CONTROL_COMMAND_FLORA_SAMPLE:
    case DEBUG_CONTROL_COMMAND_FLORA_GALLERY:
    case DEBUG_CONTROL_COMMAND_FLORA_NEAR:
        return WorldIsSurfaceActive() ? NULL : "no_active_surface";
    case DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_HOME:
    case DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_PLANET:
    case DEBUG_CONTROL_COMMAND_SURFACE_POSE:
    case DEBUG_CONTROL_COMMAND_SURFACE_MONUMENTS:
    case DEBUG_CONTROL_COMMAND_SURFACE_MONUMENT:
        return game->screen == SCREEN_PLAYING ? NULL : "not_playing";
    case DEBUG_CONTROL_COMMAND_STREAM_PROFILE:
        if (game->screen != SCREEN_PLAYING ||
            (!WorldIsSurfaceActive() && !WorldIsSpaceActive())) {
            return "not_in_surface_world";
        }
        /* A second profile while the first one is still sampling is a command
         * failure with its own DEBUG_CONTROL reply, not a gate rejection: that
         * reply is the only way a client learns the running sample. Starting one
         * while an audit or wait owns the streaming pipeline stays blocked. */
        if (game->streamAudit.active || game->streamAudit.wait.active) {
            return "stream_operation_in_progress";
        }
        return NULL;
    case DEBUG_CONTROL_COMMAND_STREAM_AUDIT:
    case DEBUG_CONTROL_COMMAND_STREAM_WAIT:
        if (game->screen != SCREEN_PLAYING || !WorldIsSurfaceActive()) {
            return "not_in_surface_world";
        }
        /* `streamProfiling` is deliberately part of this rejection: an audit
         * started mid-sample used to overwrite the profiling flag (when the flag
         * lived in GameStreamAuditState) and the VSync restore never ran. */
        if (game->streamAudit.active || game->streamAudit.wait.active ||
            game->streamProfiling) {
            return "stream_operation_in_progress";
        }
        return NULL;
    default:
        return NULL;
    }
}
