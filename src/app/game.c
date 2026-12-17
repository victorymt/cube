#include "presentation/windmill.h"
#include "app/game_inventory.h"
#include "world/home_nature.h"
#include "presentation/inventory_ui.h"
#include "app/game_player_input.h"
#include "app/game_scope.h"
#include "presentation/survey_scope_ui.h"
#include "raylib.h"
#include "raymath.h"
#include "app/game.h"
#include "app/game_geology.h"
#include "world/volcano_runtime.h"
#include "world/volcano_history_cache.h"
#include "world/lava_runtime.h"
#include "world/ash_runtime.h"
#include "app/game_biology.h"
#include "app/game_debug.h"
#include "app/game_photo.h"
#include "app/game_debug_trace.h"
#include "app/game_interaction.h"
#include "app/game_plugins.h"
#include "app/game_radiation.h"
#include "app/game_hydrology.h"
#include "app/game_internal.h"
#include "app/game_landing.h"
#include "app/game_perf_route.h"
#include "app/game_runtime.h"
#include "app/game_ui_input.h"
#include "app/game_save.h"
#include "app/game_world_transition.h"
#include "core/game_effects.h"
#include "core/game_notice.h"
#include "core/render_resources.h"
#include "core/simulation_time.h"
#include "world/block_type.h"
#include "world/terrain.h"
#include "world/terrain_generation.h"
#include "world/world_state.h"
#include "world/block_types.h"
#include "world/block_edits.h"
#include "world/world_extension.h"
#include "world/block_atlas.h"
#include "world/chunks.h"
#include "gameplay/player.h"
#include "gameplay/player_actor.h"
#include "gameplay/player_state.h"
#include "gameplay/camera.h"
#include "gameplay/camera_distance.h"
#include "gameplay/player_sensors.h"
#include "gameplay/interaction.h"
#include "gameplay/album.h"
#include "gameplay/discovery.h"
#include "gameplay/inventory.h"
#include "gameplay/map_markers.h"
#include "presentation/render.h"
#include "presentation/home_orbit.h"
#include "presentation/render_ui.h"
#include "presentation/album_ui.h"
#include "presentation/scanner_overlay.h"
#include "presentation/biology_ui.h"
#include "presentation/particles.h"
#include "presentation/audio.h"
#include "world/weather.h"
#include "world/weather_impact.h"
#include "world/radiation_runtime.h"
#include "world/hydrology_runtime.h"
#include "space/space_chunks.h"
#include "space/planet_atmosphere.h"
#include "space/space_query.h"
#include "space/space_runtime.h"
#include "space/space_state.h"
#include "space/space_units.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"
#include "gameplay/ship.h"
#include "gameplay/ship_docking.h"
#include "world/nether.h"
#include "ecology/entity.h"
#include "presentation/entity_renderer.h"
#include "world/fluid.h"
#include "ecology/evolution_catalog.h"
#include "presentation/starmap.h"
#include "presentation/homeworld_map.h"
#include "ecology/ecology.h"
#include "core/perf.h"
#include "presentation/world_renderer.h"
#include "presentation/render_lod.h"
#include "world/world_lighting.h"
#include "presentation/environment_presentation.h"
#include "presentation/environment_runtime.h"
#include "presentation/effect_dispatch.h"
#include "presentation/tornado_renderer.h"
#include "app/game_settings.h"
#include "app/screenshot.h"
#include "core/debug_control.h"
#include "world/tornado.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void GameOnWorldBlockCommitted(
    int x, int y, int z, BlockType previous, BlockType next)
{
    WeatherImpactOnBlockChanged(x, y, z);
    bool previousIsShip = previous == BLOCK_SPACESHIP ||
                          ShipBlockIsParkedCore(previous);
    bool nextIsShip = next == BLOCK_SPACESHIP || ShipBlockIsParkedCore(next);
    if (previousIsShip && !nextIsShip) {
        ShipForgetParkedAt(x, y, z);
    } else if (!previousIsShip && nextIsShip) {
        ShipTrackParkedAt(x, y, z);
    }
}

static RenderResourceSnapshot CurrentRenderResourceSnapshot(void)
{
    RenderResourceSnapshot snapshot = ChunksGetRenderResourceSnapshot();
    RenderResourceSnapshotMerge(&snapshot, SpaceGetRenderResourceSnapshot());
    RenderResourceSnapshotMerge(&snapshot, NetherGetRenderResourceSnapshot());
    snapshot.worldLightingTextureBytes = WorldRendererTextureBytes();
    return snapshot;
}
static void GameResetEnvironment(void)
{
    WeatherInit();
    GameInstallWeatherSurfaceLightProvider();
    WeatherSetHydrologyFeedbackProvider(GameHydrologyFeedbackAt, NULL);
    RadiationRuntimeGlobalReset(NULL);
    HydrologyRuntimeGlobalReset(NULL);
}

static void BeginNewWorld(GameRuntime *game, TerrainMode mode, uint32_t seed)
{
    DrainChunkGen();
    UnloadAllChunks();
    SpaceReset();
    NetherReset();
    AlbumReset();
    if (!game->debugSimulate) AlbumUiReset();
    WorldSetTerrainMode(mode);
    WorldReset(seed);
    if (game->debugControl.terrainHistoryDisabled) {
        TerrainGenerationSetVersion(TERRAIN_GENERATION_VOLCANO_HISTORY - 1u);
    }
    VolcanoRuntimeReset();
    LavaRuntimeReset();
    AshRuntimeReset();
    GameSyncWorldSurfaceSnapshot(seed);
    WorldResetSurfaceRebaseEvent();
    MapMarkersReset();
    EvolutionCatalogReset();
    PlanetEcologyResetState();
    InventoryReset();
    InventoryGrantStarterKit();
    ShipReset();
    ShipLocatorReset();
    StarMapClose();
    EntitiesClear();
    ParticlesClear();
    GameEffectsReset();
    GameResetEnvironment();
    SimulationClockReset(&game->simulationClock, 0.0);
    game->simulationTick = 0u;

    if (!game->debugSimulate) GamePluginsReset(game);
    float yaw, pitch;
    Vector3 spawn = GameFindNewWorldSpawn(&yaw, &pitch);
    PlayerPlaceAt(&game->player, spawn, Vector3Zero(), yaw, pitch, false, false);
    PlayerResetRuntimeState(&game->player);

    game->autoSaveTimer = AUTO_SAVE_INTERVAL_SECONDS;
    game->dayTime = 0.30f;
    game->dayCycleEnabled = true;
    PauseMenuUiReset(&game->pauseMenuUi);
    game->ecologyCatchupPending = false;
    GameEcologyResetClock();
    GameEcologyRestoreClock(game);
    GameRequestWorldStreaming(
        game->player.position, game->player.velocity,
        CameraStreamingDistanceForHeight(
            game->player.position.y + EYE_HEIGHT), 8u);
}

static bool GameUpdateStartScreen(GameRuntime *game, float dt,
                                  bool debugStartRequested)
{
    if (game->perfMode || game->screen != SCREEN_START) return false;

    bool startGame = GameUiInputDispatch(game, false, NULL) || debugStartRequested;
    if (!game->debugSimulate) {
        AudioSetEnvironment(NULL);
        AudioUpdate(dt);
        const InputFrame *input = InputSourceFrame(&game->inputSource);
        StartPageUiLayout layout = StartPageUiLayoutFor(GetScreenWidth(),
                                                        GetScreenHeight());
        UiPointerSnapshot pointer = UiPointerSnapshotFromFrame(input);
        BeginDrawing();
        DrawStartPage(&game->startPageUi, &layout, &pointer,
                      game->selectedTerrain, game->selectedSeed);
        EndDrawing();
    }

    if (startGame) {
        BeginNewWorld(game, game->selectedTerrain, game->selectedSeed);
        EnvironmentPresentationRuntimeReset(&game->environment);
        game->importDialog.open = false;
        game->importDialog.relief = true;
        game->importDialog.maxBlocks = IMPORT_DEFAULT_BLOCKS;
        game->importDialog.path[0] = '\0';
        game->albumOpen = false;
        game->albumRainSuspended = false;
        game->wasInSpace = false;
        game->entitiesWorldActive = true;
        game->entitiesWorldDimension = 0u;
        game->thirdPerson = false;
        game->shipLocatorEnabled = false;
        game->landingTransition = (LandingTransition){ 0 };
        game->paused = false;
        game->screen = SCREEN_PLAYING;
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
        GameNoticePost(
            WorldTerrainMode() == TERRAIN_FLAT
                ? TextFormat("Flat world seed %u. Press I to import.",
                             WorldGetSeed())
                : TextFormat("World seed %u.", WorldGetSeed()));
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL start ok seed=%u\n",
                          WorldGetSeed());
    }
    return true;
}

static void GameUpdateAlbum(GameRuntime *game)
{
    if (!game->albumOpen && !game->importDialog.open && !game->paused &&
        !game->ecologyCatchupPending &&
        !HomeWorldMapIsOpen() && !game->landingTransition.active &&
        IsKeyPressed(KEY_P)) {
        if (WeatherGetCurrent() == WEATHER_RAIN) {
            game->albumRainSuspended = true;
            AudioSetRain(false);
        }
        AlbumUiOpen();
        game->albumOpen = true;
        GameHaltOnFootForUi(game);
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, false);
    }

    AlbumUiEvent albumEvent = AlbumUiUpdate();
    switch (albumEvent) {
    case ALBUM_UI_EVENT_IMAGE_ADDED:
        GameNoticePost("Added image to album.");
        break;
    case ALBUM_UI_EVENT_ALBUM_FULL:
        GameNoticePost("Album is full (64 images).");
        break;
    case ALBUM_UI_EVENT_DUPLICATE_IMAGE:
        GameNoticePost("Image already in album.");
        break;
    case ALBUM_UI_EVENT_INVALID_IMAGE:
        GameNoticePost("Unable to add the selected image.");
        break;
    case ALBUM_UI_EVENT_NONE:
    default:
        break;
    }
    if (!game->ecologyCatchupPending && AlbumUiConsumePlaceRequest()) {
        const char *placedPath = AlbumUiSelectedPath();
        AlbumUiClose();
        game->albumOpen = false;
        if (game->albumRainSuspended) {
            game->albumRainSuspended = false;
            AudioSetRain(true);
        }
        if (!game->paused && !game->cursorReleased &&
            !game->importDialog.open) {
            GameWindowCaptureCursor(game->windowMode, true);
        }
        if (placedPath) {
            ImportImageAsBlocks(placedPath, &game->player,
                                IMPORT_DEFAULT_BLOCKS, false);
        }
    }
    if (!AlbumUiIsOpen() && game->albumOpen) {
        game->albumOpen = false;
        if (game->albumRainSuspended) {
            game->albumRainSuspended = false;
            AudioSetRain(true);
        }
        if (!game->paused && !game->cursorReleased &&
            !game->importDialog.open) {
            GameWindowCaptureCursor(game->windowMode, true);
        }
    }
}

static void GameUpdatePauseAndBiologyAtlas(GameRuntime *game)
{
    if (game->inventoryOpen) {
        if (IsKeyPressed(KEY_E) || IsKeyPressed(KEY_ESCAPE)) {
            GameInventorySetOpen(game, false);
        }
        return;
    }
    bool biologyAtlasClosed = false;
    if (game->biologyAtlasOpen && IsKeyPressed(KEY_ESCAPE)) {
        game->biologyAtlasOpen = false;
        biologyAtlasClosed = true;
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
    }
    if (game->biologyAtlasOpen && !biologyAtlasClosed &&
        IsKeyPressed(KEY_B)) {
        game->biologyAtlasOpen = false;
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
    } else if (!game->biologyAtlasOpen && !game->importDialog.open &&
               !game->paused && !game->albumOpen &&
               !game->landingTransition.active && !game->cursorReleased &&
               IsKeyPressed(KEY_B)) {
        game->biologyAtlasOpen = true;
        game->biologyAtlasSlot = EvolutionCatalogFirstSpeciesSlot();
        GameHaltOnFootForUi(game);
        game->cursorReleased = true;
        GameWindowCaptureCursor(game->windowMode, false);
    }
    if (!game->cursorReleased && IsKeyPressed(KEY_E)) {
        GameInventorySetOpen(game, true);
    }
    if (game->biologyAtlasOpen) {
        if (IsKeyPressed(KEY_UP)) {
            game->biologyAtlasSlot =
                BiologyAtlasNextSlot(game->biologyAtlasSlot, -1);
        } else if (IsKeyPressed(KEY_DOWN)) {
            game->biologyAtlasSlot =
                BiologyAtlasNextSlot(game->biologyAtlasSlot, 1);
        }
    }
}

static float GameSurfaceMapDaylight(const GameRuntime *game)
{
    if (WorldCurrentDimension() == WORLD_DIMENSION_PLANET) {
        return PlanetWorldDaylightAt(game->player.position);
    }
    float daylight = 1.0f;
    float sunset = 0.0f;
    DayNightFactors(game->dayTime, &daylight, &sunset);
    return daylight;
}

static void GameUpdateViewModes(GameRuntime *game, bool landingSkipPressed,
                                bool uiHadFocus, float dt)
{
    if (game->inventoryOpen) return;
    GameUpdateAlbum(game);

    // Closing a menu recaptures the pointer after its motion was sampled.
    // That frame still belongs to the menu, including any mouse movement.
    if (!uiHadFocus) GameUpdateFlightInput(game, landingSkipPressed);

    bool openedHomeMap = false;
    bool homeMapWasOpen = HomeWorldMapIsOpen();
    WorldDimension currentDimension = WorldCurrentDimension();
    bool surfaceMapAvailable = currentDimension == WORLD_DIMENSION_HOME ||
        (currentDimension == WORLD_DIMENSION_PLANET && PlanetWorldIsActive());
    if (!game->landingTransition.active && surfaceMapAvailable &&
        IsKeyPressed(KEY_M) && !HomeWorldMapIsOpen() &&
        !StarMapIsOpen() && !game->paused && !game->cursorReleased) {
        HomeWorldMapOpen(game->player.position,
                         GameSurfaceMapDaylight(game));
        GameHaltOnFootForUi(game);
        game->cursorReleased = true;
        GameWindowCaptureCursor(game->windowMode, false);
        openedHomeMap = true;
    }
    if (!openedHomeMap && HomeWorldMapIsOpen()) {
        HomeWorldMapUpdate(game->player.position, game->player.yaw,
                           GameSurfaceMapDaylight(game), dt,
                           InputSourceFrame(&game->inputSource));
        if (!HomeWorldMapIsOpen()) {
            game->cursorReleased = false;
            GameWindowCaptureCursor(game->windowMode, true);
        }
    }
    if (!homeMapWasOpen && !game->landingTransition.active &&
        !HomeWorldMapIsOpen() &&
        WorldCurrentDimension() != WORLD_DIMENSION_PLANET &&
        IsKeyPressed(KEY_M) && !StarMapIsOpen() && !game->paused &&
        !game->cursorReleased) {
        StarMapOpen();
        GameHaltOnFootForUi(game);
        game->cursorReleased = true;
        GameWindowCaptureCursor(game->windowMode, false);
    }
    if (StarMapIsOpen()) {
        SolarSystemDef destination = { 0 };
        StarMapUpdate(game->player.position);
        if (StarMapConsumeTravel(&destination)) {
            ActorBody ship = PlayerActorBody(&game->player);
            ShipBeginSystemWarp(&ship, destination.anchorX,
                                destination.anchorZ);
            PlayerApplyActorBody(&game->player, &ship);
            StarMapClose();
            game->cursorReleased = false;
            GameWindowCaptureCursor(game->windowMode, true);
        }
        if (!StarMapIsOpen()) {
            game->cursorReleased = false;
            GameWindowCaptureCursor(game->windowMode, true);
        }
    }
    if (!game->paused && !game->albumOpen && !game->importDialog.open &&
        !HomeWorldMapIsOpen() &&
        !game->landingTransition.active && IsKeyPressed(KEY_F4)) {
        game->thirdPerson = !game->thirdPerson;
        GameNoticePost(game->thirdPerson ? "Third person view."
                                           : "First person view.");
    }

}

static bool GameInputBlocked(const GameRuntime *game)
{
    return game->perfMode || game->cursorReleased || GameWorldSimulationPaused(game) ||
           ShipIsDriving() || StarMapIsOpen();
}

static void GameUpdateGameplayShortcuts(GameRuntime *game,
                                        bool inputBlocked)
{
    if (!game->inventoryOpen && !game->paused && !game->albumOpen && !game->importDialog.open &&
        !StarMapIsOpen() && !HomeWorldMapIsOpen() &&
        !game->landingTransition.active &&
        IsKeyPressed(KEY_O)) {
        game->showOrbitTrajectories = !game->showOrbitTrajectories;
        GameNoticePost(game->showOrbitTrajectories
                             ? "Orbit trajectories shown."
                             : "Orbit trajectories hidden.");
    }
    if (!inputBlocked && IsKeyPressed(KEY_F1)) {
        game->showHelp = !game->showHelp;
        if (game->showHelp) game->showDebug = false;
    }
    if (!inputBlocked && IsKeyPressed(KEY_F3)) {
        game->showDebug = !game->showDebug;
        if (game->showDebug) game->showHelp = false;
    }
    // Saving while flying is valid; ShipSaveState persists the ship state.
    if (IsKeyPressed(KEY_F5) && !game->paused && !game->cursorReleased &&
        !game->importDialog.open && !game->albumOpen &&
        !game->landingTransition.active && !StarMapIsOpen() &&
        !HomeWorldMapIsOpen()) {
        GameSyncHomeDaylight(game);
        GameSaveMap(&game->player);
    }
    if (inputBlocked) return;

    int hotbarKey = HotbarKeyToIndex();
    if (hotbarKey >= 0 && hotbarKey < HOTBAR_SIZE) {
        game->selectedIndex = hotbarKey;
    }
    float wheel = GetMouseWheelMove();
    if (wheel > 0.0f) {
        game->selectedIndex =
            (game->selectedIndex + HOTBAR_SIZE - 1) % HOTBAR_SIZE;
    } else if (wheel < 0.0f) {
        game->selectedIndex = (game->selectedIndex + 1) % HOTBAR_SIZE;
    }
    if (IsKeyPressed(KEY_K)) {
        BlockType current = game->hotbar[game->selectedIndex];
        BlockType next = current >= BLOCK_BUILDING_START && current < BLOCK_BUILDING_END
            ? (BlockType)(current + 1) : BLOCK_BUILDING_START;
        game->hotbar[game->selectedIndex] = next;
        GameNoticePost(TextFormat("%s (%d)", BlockName(next), InventoryCount(next)));
    }
    if (IsKeyPressed(KEY_LEFT_BRACKET)) AdjustRenderDistance(-1);
    if (IsKeyPressed(KEY_RIGHT_BRACKET)) AdjustRenderDistance(1);
    if (IsKeyPressed(KEY_F9) && GameLoadMap(&game->player)) {
        GameEcologyRestoreClock(game);
        SimulationClockReset(&game->simulationClock,
                             SpaceSimulationTime());
        game->landingTransition = (LandingTransition){ 0 };
        game->wasInSpace = WorldIsSpaceActive();
        game->entitiesWorldActive = WorldIsSurfaceActive();
        game->entitiesWorldDimension = WorldCurrentSurfaceId();
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
        game->autoSaveTimer = AUTO_SAVE_INTERVAL_SECONDS;
        /* Loading can replace a ready surface with one whose regional
         * history is still pending. Gate this frame's remaining edits. */
        if (!GameRefreshEcologyReadiness(game) || GameWorldSimulationPaused(game)) return;
    }
    if (IsKeyPressed(KEY_F6)) {
        game->dayCycleEnabled = !game->dayCycleEnabled;
        GameSyncHomeDaylight(game);
        GameNoticePost(game->dayCycleEnabled ? "Day/night cycle enabled."
                                               : "Day/night cycle paused.");
    }
    if (IsKeyPressed(KEY_F7)) {
        WeatherCycle();
        GameNoticePost(TextFormat("Weather: %s", WeatherName()));
    }
    if (IsKeyPressed(KEY_F8)) {
        game->autoSaveEnabled = !game->autoSaveEnabled;
        game->autoSaveTimer = AUTO_SAVE_INTERVAL_SECONDS;
        GameNoticePost(game->autoSaveEnabled
                             ? "Auto-save enabled (every 60s)."
                             : "Auto-save disabled.");
    }
    if (IsKeyPressed(KEY_L)) {
        game->shipLocatorEnabled = !game->shipLocatorEnabled;
        if (game->shipLocatorEnabled) {
            GameNoticePost(
                ShipLocatorHasTarget()
                    ? "Ship locator online."
                    : "Ship locator online: deploy or board a ship to "
                      "establish a signal.");
        } else {
            GameNoticePost("Ship locator offline.");
        }
    }
    if (PlanetWorldIsActive() && IsKeyPressed(KEY_C)) {
        game->scannerActive = !game->scannerActive;
        if (game->scannerActive) {
            PlanetPoi poi = { 0 };
            if (PlanetPoiNearest(game->player.position, &poi)) {
                GameNoticePost(
                    TextFormat("Scanner online: %s", poi.name));
            } else {
                GameNoticePost("Scanner online: no signal found.");
            }
        } else {
            GameNoticePost("Scanner offline.");
        }
    }
    bool ctrlHeld =
        IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (ctrlHeld && IsKeyPressed(KEY_Z) && !IsKeyDown(KEY_LEFT_SHIFT)) {
        if (UndoBlockEdit()) GameNoticePost("Undo");
    } else if (ctrlHeld &&
               (IsKeyPressed(KEY_Y) ||
                (IsKeyDown(KEY_LEFT_SHIFT) && IsKeyPressed(KEY_Z)))) {
        if (RedoBlockEdit()) GameNoticePost("Redo");
    }
}

static void GameUpdateAutoSave(GameRuntime *game, float dt)
{
    if (!game->perfMode && game->autoSaveEnabled &&
        game->screen == SCREEN_PLAYING && !GameWorldSimulationPaused(game) &&
        !game->landingTransition.active) {
        game->autoSaveTimer -= dt;
        if (game->autoSaveTimer <= 0.0f) {
            game->autoSaveTimer = AUTO_SAVE_INTERVAL_SECONDS;
            GameSyncHomeDaylight(game);
            GameSaveMap(&game->player);
        }
    }
}

static void GameApplyTornadoPlayerForce(
    GameRuntime *game, const WorldEnvironmentSample *environment, float dt)
{
    if (!game || !environment || !WorldIsSurfaceActive() || ShipIsDriving() ||
        GameWorldSimulationPaused(game) || !isfinite(dt) || dt <= 0.0f) {
        return;
    }
    WorldTornadoSample force = environment->tornado;
    if (!force.active || force.exposure <= 0.0f) return;
    float resistance = GameEnvironmentSheltered(game->player.position) ?
        0.16f : 1.0f;
    if (environment->water.bodySubmerged) resistance *= 0.10f;
    if (game->player.onGround) {
        force.acceleration.x *= 0.72f;
        force.acceleration.z *= 0.72f;
        force.acceleration.y *= force.exposure > 0.48f ? 0.58f : 0.08f;
    }
    float step = fminf(dt, 0.25f) * resistance;
    game->player.velocity.x += force.acceleration.x * step;
    game->player.velocity.y += force.acceleration.y * step;
    game->player.velocity.z += force.acceleration.z * step;
    float horizontalSpeed = hypotf(game->player.velocity.x,
                                   game->player.velocity.z);
    if (horizontalSpeed > 24.0f) {
        float scale = 24.0f / horizontalSpeed;
        game->player.velocity.x *= scale;
        game->player.velocity.z *= scale;
    }
    game->player.velocity.y = Clamp(game->player.velocity.y, -35.0f, 18.0f);
}

static void GameStagePlayerInput(GameRuntime *game, bool inputBlocked)
{
    game->playerSimulationInputBlocked = inputBlocked;
    if (inputBlocked) {
        game->stagedPlayerInput = (PlayerInput){ 0 };
        game->playerInputEdgesPending = false;
        return;
    }

    PlayerInput frameInput = GameReadPlayerInput(game);
    if (game->scope.active) frameInput.lookDelta = Vector2Scale(
        frameInput.lookDelta, 1.0f / SURVEY_MAGNIFICATION);
    GamePlayerInputStageFixed(&game->stagedPlayerInput,
                              &game->playerInputEdgesPending, &frameInput);
}

void GameUpdatePlayerMotion(GameRuntime *game, float dt, double simulationTime,
                            bool inputBlocked)
{
    if (!game->perfMode && !GameWorldSimulationUserPaused(game) &&
        !game->landingTransition.active &&
        ShipIsDriving() && !StarMapIsOpen()) {
        if (game->cursorReleased || (game->debugControlEnabled &&
            (!game->manualInputEnabled || game->scriptedShipInputFrames > 0u))) {
            ShipControlInput input = { 0 };
            if (game->scriptedShipInputFrames > 0u) {
                input = game->scriptedShipInput;
                game->scriptedShipInputFrameCarry += dt * 60.0f;
                unsigned consumed = (unsigned)floorf(
                    game->scriptedShipInputFrameCarry);
                if (consumed > game->scriptedShipInputFrames) {
                    consumed = game->scriptedShipInputFrames;
                }
                game->scriptedShipInputFrames -= consumed;
                game->scriptedShipInputFrameCarry -= (float)consumed;
            }
            ActorBody ship = PlayerActorBody(&game->player);
            ShipUpdateWithInput(&ship, dt, &input);
            PlayerApplyActorBody(&game->player, &ship);
        } else {
            ActorBody ship = PlayerActorBody(&game->player);
            ShipUpdate(&ship, dt);
            PlayerApplyActorBody(&game->player, &ship);
        }
        if (GameWorldTransitionTryLaunch(&game->player)) {
            ShipChangeFlightFrame();
            game->scriptedShipInputFrames = 0;
            game->scriptedShipInputFrameCarry = 0;
            game->wasInSpace = true;
        }
    } else if (!game->perfMode && (!inputBlocked || !GameInputBlocked(game))) {
        /* Ecology preparation can finish between staging and this first
         * fixed step. Recheck all blockers before reading the current frame.
         * Staging clears the block for later steps of this same frame. */
        if (inputBlocked) GameStagePlayerInput(game, false);
        PlayerInput tickInput = GamePlayerInputConsumeFixed(
            &game->stagedPlayerInput, &game->playerInputEdgesPending);
        game->appliedPlayerInput = tickInput;
        UpdatePlayerWithWorld(&game->player, dt, simulationTime,
                              &game->appliedPlayerInput, &game->playerWorldOps);
        if (PlanetWorldIsActive()) {
            game->wasInSpace = false;
        } else {
            bool launchedHome = GameWorldTransitionTryLaunch(&game->player);
            bool inSpaceNow = WorldIsSpaceActive();
            if (inSpaceNow && !game->wasInSpace) {
                if (!launchedHome) {
                    GameNoticePost(
                        "Entered space - no gravity; follow the sun to "
                        "the solar system.");
                }
            } else if (!inSpaceNow && game->wasInSpace) {
                GameNoticePost("Back in the atmosphere.");
            }
            game->wasInSpace = inSpaceNow;
        }
    }
    if (!game->landingTransition.active && WorldIsSpaceActive() &&
        !StarMapIsOpen()) {
        ActorBody actor = PlayerActorBody(&game->player);
        if (SpaceRebaseActor(&actor)) {
            PlayerApplyActorBody(&game->player, &actor);
            // Particles are cosmetic local-frame data; discard the old frame.
            ParticlesClear();
        }
    }
    if (WorldCanonicalizeSurfacePose(
            &game->player.position, &game->player.velocity,
            &game->player.yaw)) {
        ParticlesClear();
    }
    if (WorldIsSurfaceActive() && !ShipIsDriving() &&
        !GameWorldSimulationPaused(game) && isfinite(dt) && dt > 0.0f) {
        WorldEnvironmentSample environment = {
            .gravity = { .gravityScale = 1.0f }
        };
        if (game->playerWorldOps.sampleEnvironment(
                game->playerWorldOps.user, game->player.position,
                simulationTime, &environment)) {
            GameApplyTornadoPlayerForce(game, &environment, dt);
        }
    }
}

static void GameUpdateWorldJobs(GameRuntime *game, float dt)
{
    if (!game->debugSimulate) {
        ProcessFinishedMeshJobs(2.0);
        GameUpdateDebugLeftMeshReady(game);
    }
    ProcessFinishedChunkJobs();
    if (game->debugSimulate) {
        // Consume queued particle and sound events without presentation.
        GameEffect discarded;
        while (GameEffectsPoll(&discarded)) {}
        return;
    }
    EffectDispatchPending();
    if (!game->photoActive && !game->photoReturning) ParticlesUpdate(dt);
}

static void GameRenderBackground(GameRuntime *game, const GameFrameView *frame,
                                 const HomeOrbitView *orbit)
{
    if (WorldRendererDebugMode() == RENDER_DEBUG_MODE_CLAY) {
        unsigned char level = (unsigned char)Lerp(232.0f, 32.0f, frame->skyFade);
        ClearBackground((Color){level, level, level, 255});
        return;
    }
    ClearBackground(frame->skyTop);
    if (!WorldRendererDrawSky(orbit->active ? &orbit->view.camera : &game->camera,
                              orbit->active ? &orbit->lighting : &frame->worldLighting,
                              frame->skyTop)) {
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                               frame->skyTop, frame->skyHorizon);
    }
    if (!frame->underwater) {
        DrawPlanetAtmosphereSky(&game->camera, &frame->planetLight,
                                &frame->planetObservation,
                                &frame->weatherVisual);
        DrawStars(&game->camera,
                  frame->inNether
                      ? 1.0f
                      : 1.0f - frame->environmentPresentation.starVisibility,
                  &frame->planetObservation, &frame->weatherVisual);
        DrawSpaceSky(frame->skyFade, frame->daylight, &game->camera);
        if (frame->spaceFade < 0.5f && !frame->inNether) {
            DrawCelestial(&game->camera, game->dayTime, frame->daylight,
                          &frame->planetLight, &frame->planetObservation,
                          &frame->weatherVisual);
        }
    }
}

static void GameRenderWorldPass(GameRuntime *game, GameFrameView *frame,
                                const HomeOrbitView *orbit)
{
    PerfBeginGpuFrame();
    double stageStarted = game->debugTraceEnabled
        ? GameDebugTraceMainCpuNowMs() : 0.0;
    bool drawSurfaceChunks = PlanetWorldIsActive() ||
        (HomeWorldSurfaceIsActive() && !frame->inNether &&
         frame->spaceFade <= 0.05f);
    PreparePlanetClouds(&game->camera, &frame->weatherVisual,
                        frame->weatherSimulationTime, frame->dt, &frame->worldLighting);
    WorldRenderSetWaterDebug(game->debugControl.waterDebugEnabled);
    WorldRenderSetWaterDebugThrough(game->debugControl.waterDebugThrough);
    WorldRenderFramePrepare(&game->camera, frame->effectiveRenderDistance,
                            drawSurfaceChunks);
    PerfMarkDrawStageComplete(PERF_STAGE_WORLD_PREPARE);
    DrawWorldShadowMap(frame->inNether,
                       &frame->worldLighting);
    PerfMarkDrawStageComplete(PERF_STAGE_SHADOW);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugShadowMainCpuMs = now - stageStarted;
        stageStarted = now;
    }
    BeginMode3D(game->camera);
    if (frame->environmentSample.distantTerrain) WorldRendererBeginPlanetDepth();
    DrawWorld(frame->worldTint, frame->inNether, &frame->worldLighting, orbit);
    PerfMarkDrawStageComplete(PERF_STAGE_WORLD_MAIN);
    if (game->debugTraceEnabled) {
        frame->debugWorldSubmitMainCpuMs =
            GameDebugTraceMainCpuNowMs() - stageStarted;
    }
    if (WorldRendererDebugMode() == RENDER_DEBUG_MODE_CLAY) {
        EndMode3D();
        PerfEndGpuFrame();
        return;
    }
    if (frame->localWorldActive) {
        float entityAlpha = GameWorldSimulationPaused(game) ? 1.0f :
            (float)SimulationClockInterpolationAlpha(&game->simulationClock);
        EntityRendererDrawInterpolated(EntitiesView(), MAX_ENTITIES, entityAlpha);
    }
    // The ship model is only useful as an exterior reference.
    if (ShipIsDriving() && GamePhotoShowShip(game)) {
        ActorBody ship = PlayerActorBody(&game->player);
        ShipDraw(&ship);
    } else if (!ShipIsDriving()) {
        ShipDrawDocked(game->camera.position);
    }
    if (!frame->underwater) {
        if (!orbit->active) DrawHomePlanet(&game->camera, frame->spaceFade);
        if (game->showOrbitTrajectories) {
            DrawSolarOrbitTrajectories(&game->camera, frame->spaceFade);
        }
        DrawSolarBodies(&game->camera, frame->spaceFade);
    }
    if ((frame->skyFade < 0.5f || frame->worldLighting.clouds.count > 0) &&
        !frame->inNether && !frame->underwater && frame->weatherVisual.active) {
        DrawClouds(&game->camera,
                   Fade(frame->worldTint, 1.0f - frame->skyFade * 2.0f),
                   frame->weatherSimulationTime, frame->dt, &frame->weatherVisual,
                   &frame->environmentPresentation, &frame->worldLighting);
    }
    if (frame->localWorldActive && !frame->inNether && !frame->underwater) {
        DrawTornadoFunnel(&game->camera, &frame->tornado,
                          game->settings.graphicsQuality, frame->daylight);
        DrawWildfires(&game->camera, frame->wildfires, frame->wildfireCount,
                      game->settings.graphicsQuality,
                      &frame->weatherVisual, frame->weatherSimulationTime,
                      frame->daylight);
    }
    ParticlesDraw();
    if (frame->localWorldActive && !frame->inNether && !frame->underwater) {
        GameGeologyDraw(game, frame);
    }
    if (!game->hideHud && !game->scope.active) GameRenderInteractionGuides(game, frame);
    EndMode3D();
    PerfEndGpuFrame();
}

static void GameRenderEnvironmentOverlays(GameRuntime *game,
                                          const GameFrameView *frame,
                                          const ShipHudState *shipHud,
                                          const HomeOrbitView *orbit)
{
    if (WorldRendererDebugMode() == RENDER_DEBUG_MODE_CLAY) return;
    if (!frame->underwater) {
        if (!frame->inNether && frame->skyFade < 0.5f) {
            DrawWeatherOverlay(&game->camera, &frame->weatherVisual, &frame->worldLighting);
            DrawTornadoOverlay(&game->camera, &frame->tornado);
        }
    }
    if (frame->localWorldActive && !frame->inNether && !frame->underwater) {
        DrawWildfireHaze(frame->environmentPresentation.smokeHaze);
    }
    EnvironmentPresentationState post = frame->environmentPresentation;
    if (orbit->active) post.skyDarkening *= 1-orbit->skyVisibility;
    DrawEnvironmentPostProcess(&post);
    DrawWarpTunnel(&game->camera, ShipDriveTunnelIntensity(),
                   ShipIsSupercruising());
    if (game->hideHud || game->scope.active) return;
    DrawSolarGuide(&game->camera, frame->spaceFade);
    if (game->scannerActive && PlanetWorldIsActive()) {
        DrawPlanetPoiScanner(&game->camera, game->player.position);
    }
    ShipLocatorTarget shipLocatorTarget = { 0 };
    if (game->shipLocatorEnabled && !ShipIsDriving() &&
        ShipLocatorTargetAt(game->player.position, &shipLocatorTarget)) {
        DrawShipLocator(&game->camera, &shipLocatorTarget);
    }
    if (!shipHud->surfaceFlight && !game->paused && !HomeWorldMapIsOpen() && !StarMapIsOpen()) {
        DrawMapNavigation(game->player.position, game->player.yaw);
    }
    if (ShipIsDriving()) DrawShipHud(shipHud);
    if (frame->spaceFade > 0.05f && frame->haveAimBody &&
        !StarMapIsOpen()) {
        DrawBodyInfoPanel(&frame->aimBody);
    }
}

static void GameRenderEvolutionPanel(GameRuntime *game, const GameFrameView *frame)
{
    EntityEvolutionDebugInfo aimedEvolution = { 0 };
    int evolutionDisplayEntity = frame->entityHit;
    if (game->evolutionScanLocked) {
        evolutionDisplayEntity = EntityEvolutionFindByOrganism(
            game->evolutionLockedOrganismId);
        if (evolutionDisplayEntity < 0) {
            game->evolutionScanLocked = false;
            game->evolutionLockedOrganismId = 0u;
        }
    }
    if (EntityEvolutionInspect(evolutionDisplayEntity, &aimedEvolution)) {
        DrawEvolutionScanPanel(&aimedEvolution, game->evolutionScanLocked);
    }
}

static void GameRenderStatusHud(GameRuntime *game)
{
    bool narrowFlight = ShipIsDriving() && HomeWorldSurfaceIsActive() &&
                        (GetScreenWidth() < 1000 || GetScreenHeight() < 430);
    if (!narrowFlight) DrawHotbar(game->hotbar, game->selectedIndex);
    DrawImportStatus();
    if (!narrowFlight || (GetScreenWidth() >= 640 && GetScreenHeight() >= 430))
        DrawStatusHUD(game->player.position, game->player.yaw,
                      game->player.pitch, game->dayTime, game->autoSaveEnabled);
    if (game->cursorReleased && !game->importDialog.open) {
        DrawCursorReleasedOverlay();
    }
}

static void GameRenderHud(GameRuntime *game, const GameFrameView *frame,
                          float shipSpeed)
{
    if (!game->biologyAtlasOpen && !game->inventoryOpen && !HomeWorldMapIsOpen()) {
        DrawSurveyScope(&game->scope, game->camera.fovy);
        if (game->scope.active) { DrawImportStatus(); return; }
        if (!ShipIsDriving() || GetScreenWidth() >= 640)
            DrawCrosshair(GetScreenWidth(), GetScreenHeight());
    }
    if (!game->inventoryOpen && !HomeWorldMapIsOpen()) GameRenderEvolutionPanel(game, frame);
    if (!game->biologyAtlasOpen && !game->inventoryOpen && !HomeWorldMapIsOpen()) {
        GameRenderStatusHud(game);
    }
    if (game->showHelp && !game->inventoryOpen && !game->biologyAtlasOpen &&
        !HomeWorldMapIsOpen()) {
        DrawHelpPanel(game->player.floating, game->cursorReleased,
                      ChunksRenderDistance());
    }
    if (game->showDebug && !game->inventoryOpen && !game->biologyAtlasOpen &&
        !HomeWorldMapIsOpen()) {
        const HudFrameState hud = {
            .dayTime = game->dayTime,
            .shipSpeed = shipSpeed,
            .targetedBlock = frame->hit.fine.revision ? frame->hit.fine.value.material : frame->hit.hit
                ? GetBlockAt(frame->hit.x, frame->hit.y, frame->hit.z)
                : BLOCK_AIR,
            .spaceEditCount = GetSpaceEditCount(),
            .autoSaveEnabled = game->autoSaveEnabled
        };
        DiagnosticsCaptureIdentity diagnosticsIdentity =
            GameRuntimeCaptureDiagnosticsIdentity(game);
        DrawDebugHUD(game->player.position, game->player.yaw,
                     game->player.pitch, frame->daylight,
                     &frame->planetLight, &frame->planetObservation,
                     frame->planetSeasonProgress, &frame->weatherVisual,
                     &frame->bathymetry, &hud, &diagnosticsIdentity);
    }
}

static void GameApplyPauseMenuResult(GameRuntime *game,
                                     const GameUiInputResult *result)
{
    if (!result || !result->pauseMenuSettingsValid) return;
    const PauseMenuActions *actions = &result->pauseMenuActions;
    const PauseMenuSettings *settings = &result->pauseMenuSettings;
    GraphicsQuality previousQuality = game->settings.graphicsQuality;
    if (actions->settingsChanged) {
        game->settings.graphicsQuality = settings->graphicsQuality;
        game->settings.masterVolume = settings->masterVolume;
        game->settings.ambientVolume = settings->ambientVolume;
        game->settings.musicVolume = settings->musicVolume;
        game->settings.musicEnabled = settings->musicEnabled;
        game->settings.weatherDamageEnabled = settings->weatherDamageEnabled;
        game->settings.geologyEnabled = settings->geologyEnabled;
        WeatherImpactSetEnabled(game->settings.weatherDamageEnabled);
        if (actions->qualityChanged &&
            !WorldRendererSetQuality(game->settings.graphicsQuality)) {
            game->settings.graphicsQuality = previousQuality;
            GameNoticePost(
                "Graphics quality change failed; previous quality restored.");
        }
        if (actions->workersChanged &&
            !game->chunkWorkerCountOverridden) {
            game->settings.chunkWorkerCount = settings->chunkWorkerCount;
            game->chunkWorkerReconfigurePending = true;
        }
        WeatherSetParticleScale(
            GraphicsQualityProfileFor(
                game->settings.graphicsQuality).precipitationScale);
        AudioSetVolumes(game->settings.masterVolume,
                        game->settings.ambientVolume,
                        game->settings.musicVolume);
        AudioSetMusicEnabled(game->settings.musicEnabled);
        GameSettingsSave(&game->settings);
    }
    if (actions->resume) {
        game->paused = false;
        GameWindowCaptureCursor(game->windowMode, true);
    }
    if (actions->saveWorld) {
        // Ship state can be saved even when no parking spot is available.
        GameSyncHomeDaylight(game);
        GameSaveMap(&game->player);
    }
    if (actions->returnToMenu) {
        game->paused = false;
        game->cursorReleased = false;
        if (game->albumOpen) {
            game->albumOpen = false;
            AlbumUiClose();
        }
        game->screen = SCREEN_START;
        AudioSetEnvironment(NULL);
        GameWindowCaptureCursor(game->windowMode, false);
    }
    if (actions->saveAndQuit) {
        GameSyncHomeDaylight(game);
        if (GameSaveMap(&game->player)) {
            game->quitSaveDone = true;
            game->quitRequested = true;
        }
    }
}

static void GameApplyImportDialogResult(GameRuntime *game,
                                        const GameUiInputResult *result)
{
    if (!result) return;
    const ImportDialogActions *actions = &result->importDialogActions;
    if (actions->action == IMPORT_DIALOG_ACTION_NONE) return;

    bool dialogWasOpen = game->importDialog.open;
    switch (actions->action) {
    case IMPORT_DIALOG_ACTION_IMPORT:
        ImportImageAsBlocks(actions->path, &game->player,
                            game->importDialog.maxBlocks,
                            game->importDialog.relief);
        break;
    case IMPORT_DIALOG_ACTION_CANCEL:
        GameNoticePost("Image import canceled.");
        break;
    case IMPORT_DIALOG_ACTION_FILE_IMPORT:
        ImportImageAsBlocks(actions->path, &game->player,
                            game->importDialog.maxBlocks,
                            game->importDialog.relief);
        break;
    case IMPORT_DIALOG_ACTION_NONE:
    default:
        return;
    }

    if (dialogWasOpen) {
        game->importDialog.open = false;
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
    }
}

static void GameRenderPauseOverlay(GameRuntime *game)
{
    if (!game->paused) return;
    PauseMenuSettings settings = {
        .graphicsQuality = game->settings.graphicsQuality,
        .chunkWorkerCount = game->chunkWorkerCountOverridden
            ? game->chunkWorkerCount
            : game->settings.chunkWorkerCount,
        .activeChunkWorkerCount = ChunksStartedWorkerCount(),
        .maxChunkWorkerCount = MAX_CHUNK_WORKER_THREADS,
        .chunkWorkerCountLocked = game->chunkWorkerCountOverridden,
        .masterVolume = game->settings.masterVolume,
        .ambientVolume = game->settings.ambientVolume,
        .musicVolume = game->settings.musicVolume,
        .musicEnabled = game->settings.musicEnabled,
        .weatherDamageEnabled = game->settings.weatherDamageEnabled,
        .geologyEnabled = game->settings.geologyEnabled
    };
    PauseMenuUiLayout layout = PauseMenuUiLayoutFor(
        GetScreenWidth(), GetScreenHeight(), game->pauseMenuUi.page);
    UiPointerSnapshot pointer = UiPointerSnapshotFromFrame(
        InputSourceFrame(&game->inputSource));
    DrawPauseMenu(&settings, &layout, &pointer);
}

static void GameRenderBiologyAtlas(GameRuntime *game)
{
    BiologyAtlasUiInput input = {
        .open = game->biologyAtlasOpen,
        .selectedSlot = game->biologyAtlasSlot,
        .evolutionScanLocked = game->evolutionScanLocked,
        .evolutionLockedOrganismId = game->evolutionLockedOrganismId
    };
    BiologyAtlasUiOutput output = { 0 };
    BiologyAtlasDraw(&input, &output);
    if (!game->biologyAtlasOpen) return;
    game->biologyAtlasSlot = output.selectedSlot;
    if (output.closeRequested) {
        game->biologyAtlasOpen = false;
        game->cursorReleased = false;
        GameWindowCaptureCursor(game->windowMode, true);
    }
}

static void GameEndDrawing(GameRuntime *game, GameFrameView *frame)
{
    double endCpuStarted = game->debugTraceEnabled
        ? GameDebugTraceMainCpuNowMs() : 0.0;
    double endWallStarted = game->debugTraceEnabled ? GetTime() : 0.0;
    EndDrawing();
    if (game->debugTraceEnabled) {
        frame->debugEndDrawingWallMs = (GetTime() - endWallStarted) * 1000.0;
        frame->debugEndDrawingMainCpuMs =
            GameDebugTraceMainCpuNowMs() - endCpuStarted;
    }
    PerfMarkDrawStageComplete(PERF_STAGE_END_DRAWING);
}

static void GameRenderPanels(GameRuntime *game)
{
    ImportDialogUiLayout importLayout = ImportDialogUiLayoutFor(
        GetScreenWidth(), GetScreenHeight());
    UiPointerSnapshot pointer = UiPointerSnapshotFromFrame(
        InputSourceFrame(&game->inputSource));
    DrawImportDialog(&game->importDialog, &importLayout, &pointer);
    AlbumUiDraw();
    StarMapDraw();
    GameRenderBiologyAtlas(game);
    HomeWorldMapDraw();
    if (game->inventoryOpen) InventoryUiDraw(&game->inventory, game->hotbar);
    DrawLandingTransitionOverlay(&game->landingTransition);
}

static void GameRenderFrame(GameRuntime *game, GameFrameView *frame)
{
    BeginDrawing();
    if (!DrawLodSample(game->camera, WorldRendererDebugMode())) {
        HomeOrbitView orbit = HomeOrbitForCamera(&game->camera, game->dayTime, frame->spaceFade,
                                                 frame->weatherSimulationTime, frame->dt);
        GameRenderBackground(game, frame, &orbit);
        PerfMarkDrawStageComplete(PERF_STAGE_BACKGROUND);
        GameRenderWorldPass(game, frame, &orbit);
        char shipHudSystem[48] = { 0 };
        ShipHudState shipHud = { 0 };
        float shipSpeed = GameBuildShipHud(game, &shipHud, shipHudSystem, sizeof(shipHudSystem));
        GameRenderEnvironmentOverlays(game, frame, &shipHud, &orbit);
        if (!game->hideHud) {
            if (!DrawTerrainArrival(game)) GameRenderHud(game, frame, shipSpeed);
            GameRenderPanels(game);
            GameRenderPauseOverlay(game);
            GamePluginsRender(game, frame ? frame->dt : 0.0f);
        }
        GameDrawPhotoHelp(game);
        PerfMarkDrawStageComplete(PERF_STAGE_SCENE_AND_UI);
    }
    GameEndDrawing(game, frame);
}
static bool GameUpdateControls(GameRuntime *game, bool landingSkipPressed, float dt)
{
    bool uiHadFocus = GameWorldSimulationUserPaused(game) || StarMapIsOpen();
    GameUiInputResult uiInput = { 0 };
    if (!game->perfMode) {
        GameUiInputDispatch(game, landingSkipPressed, &uiInput);
        GameApplyPauseMenuResult(game, &uiInput);
    }

    /* Landing may have changed surfaces above. Check before opening an edit
     * UI that pauses simulation, or applying shortcuts and dropped images. */
    GameRefreshEcologyReadiness(game);
    if (game->debugSimulate) {
        if (!uiHadFocus) GameUpdateFlightInput(game, landingSkipPressed);
        return GameInputBlocked(game);
    }
    GameApplyImportDialogResult(game, &uiInput);
    GameUpdatePauseAndBiologyAtlas(game);
    if (game->inventoryOpen) {
        InventoryUiUpdate(&game->inventory, game->hotbar, (InventoryUiInput){
            .pointer = GetMousePosition(),
            .pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT),
            .released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT),
            .wheel = GetMouseWheelMove(),
            .hotbarKey = HotbarKeyToIndex()
        });
    }
    GameUpdateViewModes(game, landingSkipPressed, uiHadFocus, dt);
    GameUpdateGameplayShortcuts(game, GameInputBlocked(game));
    return GameInputBlocked(game); // F9 may have replaced the surface.
}

static bool GameUpdateFrame(GameRuntime *game, float dt,
                            bool debugStartRequested)
{
    double debugFrameCpuStarted = game->debugTraceEnabled
        ? GameDebugTraceMainCpuNowMs() : 0.0;
    double debugStageCpuStarted = debugFrameCpuStarted;
    InputSourceCaptureFrame(&game->inputSource, game->debugFrame);
    GameRuntimeApplyPendingChunkWorkerReconfigure(game);
    if (game->perfMode) GameApplyPerfRoute(&game->player, PerfFrameIndex());

    const InputFrame *landingInput = InputSourceFrame(&game->inputSource);
    bool skip = game->landingTransition.active &&
        (InputFrameKeyPressed(landingInput, NULL, INPUT_KEY_E, false) ||
         InputFrameKeyPressed(landingInput, NULL, INPUT_KEY_ESCAPE, false));
    bool landingSkipPressed = LandingTransitionUpdate(
        &game->landingTransition, &game->player, dt, skip);

    if (GameUpdateStartScreen(game, dt, debugStartRequested)) return false;

    // Spawn needs collision data even in a flat world with no far cover.
    // Uncapped simulations can also outrun streaming after a teleport.
    game->simulationTerrainPending = !game->perfMode &&
        (game->simulationTick == 0 || game->debugSimulate) && WorldIsSurfaceActive() &&
        PlayerMissingSurfaceChunkCount(game->player.position) > 0;

    if (!game->debugSimulate && !game->perfMode && IsKeyPressed(KEY_F10))
        game->screenshotPending = true;
    bool photographing = !game->debugSimulate && GameUpdatePhotoControls(game, dt);
    bool inputBlocked = photographing || GameUpdateControls(game, landingSkipPressed, dt);
    if (photographing) {
        game->debugMouseLeftPressed = false;
        game->debugMouseRightPressed = false;
    }
    GameNoticeTick(dt);

    GameUpdateAutoSave(game, dt);
    GameStagePlayerInput(game, inputBlocked);
    GameAdvanceSimulationFrame(game, (double)dt);
    GameUpdateCamera(game, dt);
    GameUpdateScope(game, inputBlocked);
    double debugSimulationMainCpuMs = 0.0;
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        debugSimulationMainCpuMs = now - debugStageCpuStarted;
        debugStageCpuStarted = now;
    }
    bool localWorldActive = false;
    (void)GameUpdateWorldStreaming(game, &localWorldActive);
    int effectiveRenderDistance = game->photoActive
        ? CameraRenderDistanceForHeight(game->camera.position.y)
        : CameraManagerRenderDistance(&game->cameras);
    GameUpdateWorldJobs(game, dt);
    double debugStreamingMainCpuMs = 0.0;
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        debugStreamingMainCpuMs = now - debugStageCpuStarted;
        debugStageCpuStarted = now;
    }

    GameInteractionContext interaction = { 0 };
    if (!photographing && !game->ecologyCatchupPending) {
        effectiveRenderDistance = GameUpdateInteractions(
            game, inputBlocked || game->scope.active, &interaction);
    }
    if (!game->debugSimulate && interaction.meshPriority) {
        if (interaction.meshPriorityHasAddress) {
            RebuildDirtyChunkMeshAtAddress(interaction.meshPriorityAddress);
        } else {
            RebuildDirtyChunkMeshAt(
                interaction.meshPriorityX, interaction.meshPriorityY,
                interaction.meshPriorityZ);
        }
    }
    if (!game->debugSimulate) {
        RebuildDirtyChunkMeshes(game->photoActive ? game->camera.position : game->player.position);
        GameUpdateDebugLeftMeshReady(game);
    }
    double debugInteractionMainCpuMs = 0.0;
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        debugInteractionMainCpuMs = now - debugStageCpuStarted;
        debugStageCpuStarted = now;
    }

    GameFrameView frame = {
        .hit = interaction.hit,
        .hitShip = interaction.hitShip,
        .aimBody = interaction.aimBody,
        .dt = dt,
        .effectiveRenderDistance = effectiveRenderDistance,
        .entityHit = interaction.entityHit,
        .placeX = interaction.placeX,
        .placeY = interaction.placeY,
        .placeZ = interaction.placeZ,
        .hasPlaceAddress = interaction.hasPlaceAddress,
        .placeAddress = interaction.hasPlaceAddress
            ? interaction.placeAddress : (WorldBlockAddress){ 0 },
        .localWorldActive = localWorldActive,
        .hitParkedShip = interaction.hitParkedShip,
        .haveAimBody = interaction.haveAimBody,
        .showHull = interaction.showHull,
        .hullPreview = interaction.hullPreview,
        .canPlace = interaction.canPlace
    };
    frame.debugSimulationMainCpuMs = debugSimulationMainCpuMs;
    frame.debugSimulationStepCount = game->debugSimulationStepCount;
    frame.debugStreamingMainCpuMs = debugStreamingMainCpuMs;
    frame.debugInteractionMainCpuMs = debugInteractionMainCpuMs;
    GameUpdateFrameEnvironment(game, &frame);
    double debugRenderCpuStarted = 0.0;
    if (game->debugTraceEnabled) {
        debugRenderCpuStarted = GameDebugTraceMainCpuNowMs();
        frame.debugUpdateMainCpuMs = debugRenderCpuStarted - debugFrameCpuStarted;
        frame.debugEnvironmentMainCpuMs = debugRenderCpuStarted - debugStageCpuStarted;
    }
    if (!game->debugSimulate) {
        GamePluginsUpdate(game, dt);
        double renderStarted = game->screenshotPending ? GetTime() : 0.0;
        GameRenderFrame(game, &frame);
        if (game->screenshotPending) {
            frame.debugCaptureRenderMs = (GetTime() - renderStarted) * 1000.0;
            if (game->debugCaptureBlockStarted > 0.0)
                frame.debugCapturePrepareMs = (renderStarted - game->debugCaptureBlockStarted) * 1000.0;
            game->debugCaptureBlockStarted = 0.0;
        }
        if (game->debugTraceEnabled) {
            frame.debugRenderMainCpuMs = GameDebugTraceMainCpuNowMs() - debugRenderCpuStarted;
        }
        GameCaptureScreenshot(game, &frame);
    }
    GameDebugTraceFrame(game, &frame);
    GameStreamAuditFrame(game);
    return true;
}

static void GameInstallWorldServices(void)
{
    const WorldExtensionHooks worldExtensionHooks = {
        .overlayBlockAt = GameGeologyBlockAt,
        .overlayCollisionHeightAt = GameGeologyCollisionHeightAt,
        .overlayLiquidHeightAt = GameGeologyLiquidHeightAt,
        .canSetBlock = GameGeologyCanSetBlock,
        .reset = FluidReset,
        .cleanup = FluidCleanup,
        .saveState = FluidSaveState,
        .loadState = FluidLoadState,
        .tryDisplaceBlock = FluidTryDisplaceForBlockTracked,
        .replayBlockDisplacement = FluidReplayBlockDisplacement,
        .onBlockChanged = FluidOnBlockChanged,
        .onBlockCommitted = GameOnWorldBlockCommitted,
        .onChunkLoaded = FluidOnChunkLoaded,
        .onChunkSectionLoaded = FluidOnChunkSectionLoaded,
        .prepareChunkSectionUnload = FluidPrepareChunkSectionUnload
    };
    WorldInstallExtensionHooks(&worldExtensionHooks);
    GameInstallWorldEcologyHooks();
    TerrainInstallPlanetChunkDecorator(PlanetPoiApplyToChunk);
}

static void GameStartWorkers(GameRuntime *game)
{
    PerfConfigure(game->perfMode, game->perfReportPath,
                  game->perfBaselinePath);
    if (game->debugTraceFrames && !game->debugSimulate) PerfEnableDiagnostics();
    EcologyPopulationSetDiagnosticsEnabled(game->debugTraceEnabled);
    if (!EcologyPopulationStartWorker()) {
        fprintf(stderr, "Warning: ecology worker unavailable; using synchronous updates.\n");
    }
    ChunksConfigureWorkerCount(game->chunkWorkerCount);
    GameSyncWorldSurfaceSnapshot(WorldGetSeed());
    if (!ChunksStartGenThread()) {
        fprintf(stderr, "Warning: failed to start chunk worker pool; "
                        "generating synchronously.\n");
    }
}

static void GameStartSimulation(GameRuntime *game)
{
    GameResetEnvironment();
    GameSyncHomeDaylight(game);
    // Performance runs measure a fixed streaming/render route. Persistent
    // weather edits would keep invalidating meshes after that route ends.
    WeatherImpactInit(game->settings.weatherDamageEnabled && !game->perfMode);
    VolcanoRuntimeReset();
    LavaRuntimeReset();
    AshRuntimeReset();
    TornadoInit(game->settings.weatherDamageEnabled && !game->perfMode);
    float precipitation = GraphicsQualityProfileFor(game->settings.graphicsQuality).precipitationScale;
    WeatherSetParticleScale(precipitation);
    TornadoSetParticleScale(precipitation);
    AlbumInit();
    SpaceInit();
    NetherInit();
    EntitiesInit();
    GameEffectsReset();
}

static void GameStartPresentation(GameRuntime *game)
{
    ParticlesInit();
    if (game->windowMode == GAME_WINDOW_VISIBLE) AudioInit();
    AudioSetVolumes(game->settings.masterVolume,
                    game->settings.ambientVolume,
                    game->settings.musicVolume);
    AudioSetMusicEnabled(game->settings.musicEnabled);
    AlbumUiInit();
    ChunksSetBlockAtlas(LoadBlockAtlas());
    WindmillInit();
    WorldRendererInit(game->settings.graphicsQuality);
    SetCloudModel(LoadCloudModel());
    ShipLoadModel();
    UiFontInit();
}

static void GameStartProfileWorld(GameRuntime *game)
{
    ChunksResetStreamingStats();
    BeginNewWorld(game, TERRAIN_VARIED, DEFAULT_WORLD_SEED);
    game->screen = SCREEN_PLAYING;
    game->autoSaveEnabled = false;
    game->showHelp = false;
    GameWindowCaptureCursor(game->windowMode, true);
    PerfSetMetadata(
        WorldGetSeed(), CameraRenderDistanceForHeight(
            game->player.position.y + EYE_HEIGHT));
}

static bool GameStart(GameRuntime *game, int screenWidth, int screenHeight)
{
    GameInstallWorldServices();
    if (!GameOpenSession(game, screenWidth, screenHeight)) return false;
    ChunksSetSimulationOnly(game->debugSimulate);
    GameStartWorkers(game);
    GameStartSimulation(game);
    if (!game->debugSimulate) GameStartPresentation(game);
    if (game->perfMode) GameStartProfileWorld(game);

    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL ready mode=dsl plugins=%zu commands=%s "
        "statements=let,assert,wait,repeat,exit%s\n",
        GamePluginsCount(game), DebugControlCommandGroups(),
        game->debugSimulate ? " simulate=1" : "");
    return true;
}

static void GameStopSimulationAndSave(GameRuntime *game)
{
    EcologyPopulationCancelWorker();
    EcologyPopulationStopWorker();
    if (game->windowMode == GAME_WINDOW_VISIBLE && !game->perfMode &&
        !game->debugControlEnabled && game->screen == SCREEN_PLAYING) {
        if (game->landingTransition.active) {
            game->landingTransition.elapsed = game->landingTransition.duration;
            LandingTransitionUpdate(&game->landingTransition, &game->player,
                                    0.0f, false);
        }
        if (!game->quitSaveDone) {
            GameSyncHomeDaylight(game);
            GameSaveMap(&game->player);
        }
    }
    if (!game->debugControlEnabled && game->windowMode == GAME_WINDOW_VISIBLE)
        GameSettingsSave(&game->settings);
}

static void GameReleaseWorldAndPresentation(GameRuntime *game)
{
    ChunksShutdownGenThread();
    HomeNatureUnload();
    if (!game->debugSimulate) WorldRenderFrameShutdown();
    UnloadAllChunks();
    UnloadAllSpaceChunks();
    SpaceShutdown();
    UnloadAllNetherChunks();
    if (!game->debugSimulate) {
        WorldRendererShutdown();
        UnloadTexture(ChunksBlockAtlas());
        UnloadCloudRenderResources();
        UnloadPlanetRenderResources();
        ShipCleanup();
        HomeWorldMapUnload();
        if (game->windowMode == GAME_WINDOW_VISIBLE) AudioShutdown();
        UiFontShutdown();
        AlbumUiCleanup();
        GamePluginsShutdown(game);
    }
    GameEffectsReset();
    HydrologyRuntimeGlobalFree();
}

int GameRun(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        GameRuntimePrintHelp();
        return 0;
    }
    GameRuntime game;
    GameRuntimeInit(&game, argc, argv);
    if (!GameRuntimeOptionsValid(&game, argc, argv)) return 2;
    if (!GamePluginsArgumentsValid(&game)) return 2;
    if (!GameDebugScriptLoad(&game) ||
        !GameStart(&game, game.screenWidth, game.screenHeight)) {
        GameCloseDebugInput(&game);
        return game.processExitCode != 0 ? game.processExitCode : 1;
    }

    while (!game.quitRequested && (game.debugSimulate || !WindowShouldClose())) {
        if (game.debugOnDemand && !GameDebugAwaitWork(&game)) break;
        game.debugFrame++;
        if (!game.debugSimulate) PerfBeginFrame();
        float dt = (game.perfMode || game.debugControlEnabled) ?
                       (1.0f / 60.0f) : GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        bool debugStartRequested = GameDispatchDebugCommand(&game);

        if (!GameUpdateFrame(&game, dt, debugStartRequested)) {
            GameStreamAuditFrame(&game);
            continue;
        }
        if (game.debugSimulate) continue;
        PerfMarkDrawStageComplete(PERF_STAGE_CAPTURE_AND_AUDIT);
        PerfEndFrame(ChunksGetStreamingStats(), CurrentRenderResourceSnapshot());
        if (game.perfMode && PerfReportWritten() && !game.debugControlEnabled) {
            game.quitRequested = true;
        }
    }

    GameStopSimulationAndSave(&game);
    GameReleaseWorldAndPresentation(&game);
    return GameCloseSession(&game);
}
