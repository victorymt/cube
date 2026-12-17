#include "app/game_internal.h"
#include "app/game_debug_trace.h"
#include "app/game_photo.h"

#include "core/game_effects.h"
#include "core/perf.h"
#include "core/simulation_time.h"
#include "gameplay/interaction_cube.h"
#include "gameplay/player_sensors.h"
#include "gameplay/ship.h"
#include "presentation/audio.h"
#include "presentation/effect_dispatch.h"
#include "presentation/render.h"
#include "presentation/weather_presentation.h"
#include "presentation/world_lighting.h"
#include "space/planet_atmosphere.h"
#include "space/planet_profile.h"
#include "space/space_state.h"
#include "world/chunks.h"
#include "world/fluid.h"
#include "world/terrain.h"
#include "world/world_environment.h"
#include "world/landform_runtime.h"
#include "world/terrain_generation.h"
#include <stdlib.h>
#include "world/weather.h"
#include "world/weather_impact.h"
#include "world/tornado.h"
#include "world/world_state.h"
#include "world/block_types.h"
#include "world/block_edits.h"
#include "world/surface_contract_factory.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"

#include <math.h>

void GameSyncWorldSurfaceSnapshot(uint32_t homeWorldSeed)
{
    WorldSurfaceSnapshot snapshot = { 0 };
    if (PlanetWorldIsActive()) {
        snapshot.context.kind = WORLD_SURFACE_PLANET;
        snapshot.context.bodyId = PlanetWorldSeed();
        snapshot.context.seed = PlanetWorldSeed();
        const PlanetProfile *profile = PlanetWorldProfile();
        if (profile) snapshot.planetProfile = *profile;
    } else if (HomeWorldSurfaceIsActive()) {
        snapshot.context.kind = WORLD_SURFACE_HOME;
        snapshot.context.seed = homeWorldSeed;
    } else {
        snapshot.context.kind = WORLD_SURFACE_NONE;
        snapshot.context.seed = homeWorldSeed;
    }
    snapshot.context.active = snapshot.context.kind != WORLD_SURFACE_NONE;
    snapshot.context.topology = WorldTopologyForSurface(snapshot.context.kind);
    snapshot.context.originX = 0;
    snapshot.context.originZ = 0;
    PlanetLandformStrategy strategy = PlanetLandformStrategyForSurface(
        snapshot.context.kind, snapshot.context.seed,
        snapshot.context.kind == WORLD_SURFACE_PLANET
            ? &snapshot.planetProfile : NULL);
    bool landformEnabled = snapshot.context.kind != WORLD_SURFACE_NONE &&
        (snapshot.context.kind != WORLD_SURFACE_HOME || WorldTerrainMode() != TERRAIN_FLAT) &&
        (strategy.capabilities & LANDFORM_HAS_DRAINAGE) != 0;
    if (!LandformRuntimePrepareSurface(&(LandformRuntimeInput){
            .surfaceKind = snapshot.context.kind,
            .bodyId = snapshot.context.bodyId,
            .seed = snapshot.context.seed,
            .terrainVersion = TerrainGenerationVersion(),
            .enabled = landformEnabled,
            .strategy = strategy })) {
        TraceLog(LOG_ERROR, "Unable to allocate immutable landform atlas");
        abort();
    }
    SurfaceContract *contract = snapshot.context.active
        ? SurfaceContractCreate(&snapshot, WorldTerrainMode(),
                                WorldNextSurfaceGeneration())
        : NULL;
    if (snapshot.context.active && !contract) {
        TraceLog(LOG_ERROR, "Unable to create surface contract backend");
        abort();
    }
    if (!WorldInstallSurfaceSnapshotWithContract(&snapshot, contract)) {
        SurfaceContractRelease(contract);
        TraceLog(LOG_ERROR, "Unable to install unsupported surface topology");
        abort();
    }
    InteractionSetCubeRaycastHook(
        SurfaceContractSupportsPhysicalRaycast(
            WorldCurrentSurfaceContract()) ? InteractionCubeRaycast : NULL);
}

static bool GameWeatherSurfaceLightAt(
    Vector3 surfacePosition, double simulationTime,
    WeatherSurfaceLightSample *outSample, void *userData)
{
    (void)userData;
    if (!outSample) return false;
    *outSample = (WeatherSurfaceLightSample){ 0 };
    PlanetLightState light = { 0 };
    if (!PlanetWorldLightStateAtTime(
            surfacePosition, simulationTime, &light)) {
        if (!HomeWorldSurfaceIsActive()) return false;
        outSample->daylight = GameHomeDaylightAtSimulationTime(simulationTime);
        return true;
    }
    outSample->daylight = light.daylight;
    outSample->eclipse = light.eclipse;
    return true;
}

void GameInstallWeatherSurfaceLightProvider(void)
{
    WeatherSetSurfaceLightProvider(GameWeatherSurfaceLightAt, NULL);
}

bool GameEnvironmentSheltered(Vector3 position)
{
    if (!WorldIsSurfaceActive()) return false;
    int x = (int)floorf(position.x);
    int z = (int)floorf(position.z);
    int startY = (int)floorf(position.y) + 1;
    for (int y = startY; y <= startY + 10; y++) {
        BlockType block = GetBlockAt(x, y, z);
        if (block != BLOCK_AIR && !IsLiquidBlock(block)) return true;
    }
    return false;
}

static bool EnvironmentNearWater(Vector3 position)
{
    if (!WorldIsSurfaceActive()) return false;
    int centerX = (int)floorf(position.x);
    int centerY = (int)floorf(position.y);
    int centerZ = (int)floorf(position.z);
    for (int z = centerZ - 5; z <= centerZ + 5; z += 2) {
        for (int x = centerX - 5; x <= centerX + 5; x += 2) {
            for (int y = centerY - 2; y <= centerY + 1; y++) {
                if (FluidGetVolumeAt(x, y, z) > 0u) return true;
            }
        }
    }
    return false;
}

static float GameSampleFrameAstronomy(GameRuntime *game,
                                      GameFrameView *frame)
{
    float sunset = 0.0f;
    frame->planetLight = (PlanetLightState){ 0 };
    if (!PlanetWorldLightStateAt(game->player.position,
                                 &frame->planetLight)) {
        DayNightFactors(game->dayTime, &frame->daylight, &sunset);
    } else {
        frame->daylight = frame->planetLight.daylight;
        sunset = frame->planetLight.sunset;
    }
    frame->planetObservation =
        PlanetObservationForCamera(&game->camera, &frame->planetLight);
    frame->weatherSimulationTime = SimulationTimePeriodic(
        SpaceElapsedSimulationTime());
    frame->weatherVisual = WeatherVisualStateAtWorld(
        game->camera.position, frame->weatherSimulationTime,
        frame->daylight);
    frame->tornado = TornadoCurrent();
    frame->planetSeasonProgress = -1.0f;
    if (PlanetWorldIsActive()) {
        const PlanetProfile *profile = PlanetWorldProfile();
        float radius = fmaxf(profile->spaceProxyRadius, 24.0f);
        float latitude = game->player.position.z / (radius * 0.82f);
        PlanetSeasonState season = { 0 };
        if (PlanetSeasonEvaluate(
                profile, latitude,
                SimulationTimePeriodic(SpaceElapsedSimulationTime()),
                &season)) {
            frame->planetSeasonProgress = season.seasonAngle / (2.0f * PI);
        }
    }
    return sunset;
}

static void GameUpdateFrameEcologyVisuals(GameRuntime *game,
                                       GameFrameView *frame)
{
    if (!GameWorldSimulationPaused(game)) {
        double floraStarted = game->debugTraceEnabled
            ? GameDebugTraceMainCpuNowMs() : 0.0;
        ChunksUpdateEcologyVisuals(
            frame->dt, frame->daylight, frame->weatherSimulationTime);
        if (game->debugTraceEnabled) {
            frame->debugFloraVisualsMainCpuMs =
                GameDebugTraceMainCpuNowMs() - floraStarted;
        }
    }
    EffectDispatchPending();
}

static void GameDeriveFrameSky(GameRuntime *game, GameFrameView *frame,
                               float sunset)
{
    frame->spaceFade = HomeWorldSpaceFade(game->camera.position);
    SkyColorsForLight(frame->daylight, sunset, &frame->skyTop,
                      &frame->skyHorizon);
    frame->worldTint =
        MixWeather(WorldTintForLight(frame->daylight, sunset),
                   frame->daylight, &frame->weatherVisual);
    frame->skyTop = MixWeather(frame->skyTop, frame->daylight,
                               &frame->weatherVisual);
    frame->skyHorizon = MixWeather(frame->skyHorizon, frame->daylight,
                                   &frame->weatherVisual);
    ApplyPlanetWorldPaletteWithObservation(
        &frame->skyTop, &frame->skyHorizon, &frame->worldTint,
        &frame->planetLight, &frame->planetObservation);
    AtmosphereSample air = { 0 };
    if (PlanetWorldIsActive() || HomeWorldSurfaceIsActive()) {
        air = PlanetAtmosphereAtHeight(
            PlanetWorldIsActive() ? PlanetWorldProfile() : NULL,
            game->camera.position.y);
    }
    frame->skyFade = 1.0f - PlanetAtmosphereSkyVisibility(air);
    if (!game->debugSimulate) UpdatePlanetSceneExposure(&game->camera);
    frame->skyTop = ColorLerp(frame->skyTop, BLACK, frame->skyFade);
    frame->skyHorizon = ColorLerp(
        frame->skyHorizon, BLACK, frame->skyFade);
    frame->worldTint = ColorLerp(
        frame->worldTint, (Color){ 46, 54, 78, 255 }, frame->skyFade);

    frame->cameraDimension =
        WorldCurrentDimensionAt(game->camera.position.y);
    frame->inNether = frame->cameraDimension == WORLD_DIMENSION_NETHER;
    if (frame->inNether) {
        frame->skyTop = (Color){ 24, 6, 6, 255 };
        frame->skyHorizon = (Color){ 40, 10, 8, 255 };
        frame->worldTint = (Color){ 150, 62, 42, 255 };
        frame->spaceFade = 0.0f;
    }
}

static float GameSampleFrameWater(GameRuntime *game, GameFrameView *frame)
{
    frame->playerWater = PlayerWaterStateAt(game->player.position);
    frame->underwater = false;
    if ((frame->playerWater.eyesSubmerged || game->photoActive) && WorldIsSurfaceActive()) {
        /* A third-person camera can be above the water or in a dry cell. */
        FluidSample cameraWater = FluidSampleAt(game->camera.position);
        frame->underwater = cameraWater.volume > 0u &&
                            game->camera.position.y < cameraWater.surfaceY;
        if (game->photoActive && frame->underwater)
            return cameraWater.surfaceY - game->camera.position.y;
    }
    return frame->underwater ? frame->playerWater.eyeDepth : 0.0f;
}

static void GameBuildFrameEnvironmentSample(GameRuntime *game,
                                            GameFrameView *frame,
                                            float sunset,
                                            float underwaterDepth)
{
    EnvironmentScene environmentScene =
        EnvironmentSceneForDimension(frame->cameraDimension);
    Vector3 focus = game->photoActive ? game->camera.position : game->player.position;
    bool forest = false;
    SurfaceContractSample surface;
    if ((environmentScene == ENVIRONMENT_SCENE_HOME ||
         environmentScene == ENVIRONMENT_SCENE_PLANET) &&
        WorldSurfaceSampleAt((int)floorf(focus.x),
                             (int)floorf(focus.z), &surface)) {
        forest = environmentScene == ENVIRONMENT_SCENE_HOME
            ? surface.biome == BIOME_FOREST
            : surface.hasPlanetBiome &&
              surface.planetBiome == PLANET_BIOME_FOREST;
    }
    bool sheltered = GameEnvironmentSheltered(game->camera.position);
    frame->wildfireCount = 0u;
    frame->wildfireExposure = (WeatherImpactExposure){
        .nearestDistance = INFINITY
    };
    if (frame->localWorldActive && !frame->inNether) {
        frame->wildfireCount = WeatherImpactCollectFires(
            game->camera.position, 190.0f, frame->wildfires,
            WILDFIRE_RENDER_MAX_FIRES);
        frame->wildfireExposure = WeatherImpactExposureAt(
            game->camera.position, sheltered ? 1.0f : 0.0f,
            frame->underwater ? 1.0f : 0.0f);
    }
    frame->environmentSample = (EnvironmentRuntimeSample){
        .dimension = frame->cameraDimension,
        .quality = game->settings.graphicsQuality,
        .weather = frame->weatherVisual,
        .simulationTime = frame->weatherSimulationTime,
        .daylight = frame->daylight,
        .sunset = sunset,
        .atmosphereFade = frame->skyFade,
        .altitude = game->camera.position.y -
                    (float)WorldSurfaceHeightAt(
                        (int)floorf(game->camera.position.x),
                        (int)floorf(game->camera.position.z)),
        .viewDistanceChunks = frame->effectiveRenderDistance,
        .distantTerrain = environmentScene == ENVIRONMENT_SCENE_HOME &&
            HomeWorldSurfaceIsActive() && WorldTerrainMode() == TERRAIN_VARIED &&
            frame->spaceFade <= 0.05f && !frame->underwater &&
            RenderDebugModeUsesHorizon(game->debugControl.renderDebugMode),
        .underwaterDepth = underwaterDepth,
        .underwater = frame->underwater,
        .sheltered = sheltered,
        .forest = forest,
        .nearWater = EnvironmentNearWater(game->camera.position),
        .shipInterior = environmentScene == ENVIRONMENT_SCENE_SPACE &&
                        ShipIsDriving(),
        .tornado = frame->tornado,
        .tornadoDistance = TornadoDistanceTo(game->camera.position),
        .tornadoExposure = TornadoForceAt(game->camera.position).exposure,
        .fireHeatExposure = frame->wildfireExposure.heat,
        .fireSmokeExposure = frame->wildfireExposure.smoke,
        .nearestFireDistance = frame->wildfireExposure.nearestDistance
    };
    frame->bathymetry = (BathymetrySample){
        .seaLevel = -1,
        .seabedY = (int)floorf(focus.y),
        .waterDepth = 0,
        .zone = BATHYMETRY_ZONE_LAND,
        .material = BATHYMETRY_MATERIAL_ROCK
    };
    if ((PlanetWorldIsActive() || HomeWorldSurfaceIsActive()) &&
        !WorldSurfaceBathymetryAt((int)floorf(focus.x),
                                  (int)floorf(focus.z),
                                  &frame->bathymetry)) {
        frame->bathymetry = (BathymetrySample){
            .seaLevel = -1,
            .seabedY = (int)floorf(focus.y),
            .waterDepth = 0,
            .zone = BATHYMETRY_ZONE_LAND,
            .material = BATHYMETRY_MATERIAL_ROCK
        };
    }
}

static void GamePresentFrameEnvironment(GameRuntime *game,
                                        GameFrameView *frame, float sunset)
{
    frame->environmentPresentation = EnvironmentPresentationRuntimeUpdate(
        &game->environment, &frame->environmentSample, frame->dt);
    AudioEnvironmentState audioEnvironment =
        AudioEnvironmentFromPresentation(&frame->environmentPresentation);
    if (game->albumOpen || game->importDialog.open ||
        game->screen != SCREEN_PLAYING) {
        audioEnvironment = (AudioEnvironmentState){ 0 };
    }
    AudioSetEnvironment(&audioEnvironment);
    AudioUpdate(frame->dt);
    float photoFog = GamePhotoApplyTuning(game, &frame->environmentPresentation);
    frame->worldLighting = WorldLightingForScene(
        &game->camera, game->dayTime, frame->daylight, sunset,
        &frame->planetLight, &frame->weatherVisual, frame->skyHorizon,
        frame->inNether, &frame->environmentPresentation);
    if (frame->environmentSample.distantTerrain) {
        frame->worldLighting.seaRadius = SURFACE_RADIUS_BLOCKS + HOME_SEA_LEVEL;
        // A thin cloud deck alone should not obscure a mountain range.
        float fog = fmaxf(0, frame->weatherVisual.fogDensity - .025f);
        frame->worldLighting.weatherExtinction = fog*fog*.018f +
            frame->weatherVisual.precipitationVeil*.0035f + photoFog;
    }
    if (frame->environmentPresentation.scene == ENVIRONMENT_SCENE_HOME ||
        frame->environmentPresentation.scene == ENVIRONMENT_SCENE_PLANET) {
        frame->skyHorizon = frame->worldLighting.fogColor;
        frame->skyTop = WorldLightingSkyTop(frame->skyTop, frame->worldLighting);
        frame->worldTint = WorldLightingAtmosphereTint(
            frame->worldTint, frame->worldLighting.exposure);
    }
    PerfSetMetadata(WorldGetSeed(), frame->effectiveRenderDistance);
    PerfMarkUpdateComplete();
}

void GameUpdateFrameEnvironment(GameRuntime *game, GameFrameView *frame)
{
    double stageStarted = game->debugTraceEnabled
        ? GameDebugTraceMainCpuNowMs() : 0.0;
    float sunset = GameSampleFrameAstronomy(game, frame);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugAstronomyMainCpuMs = now - stageStarted;
        stageStarted = now;
    }
    if (!game->debugSimulate) GameUpdateFrameEcologyVisuals(game, frame);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugEntitiesMainCpuMs = game->debugSimulationEntitiesMainCpuMs;
        frame->debugEcologyPrepareMainCpuMs =
            game->debugEcologyPrepareMainCpuMs;
        frame->debugEcologyStepMainCpuMs =
            game->debugEcologyStepMainCpuMs;
        frame->debugEcologyMainCpuMs = now - stageStarted +
            game->debugSimulationEcologyMainCpuMs +
            game->debugSimulationEntitiesMainCpuMs;
        stageStarted = now;
    }
    GameDeriveFrameSky(game, frame, sunset);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugSkyMainCpuMs = now - stageStarted;
        stageStarted = now;
    }
    float underwaterDepth = GameSampleFrameWater(game, frame);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugWaterMainCpuMs = now - stageStarted;
        stageStarted = now;
    }
    GameBuildFrameEnvironmentSample(
        game, frame, sunset, underwaterDepth);
    if (game->debugTraceEnabled) {
        double now = GameDebugTraceMainCpuNowMs();
        frame->debugEnvironmentSampleMainCpuMs = now - stageStarted;
        stageStarted = now;
    }
    if (!game->debugSimulate) {
        GamePresentFrameEnvironment(game, frame, sunset);
        if (game->debugTraceEnabled) {
            frame->debugEnvironmentPresentMainCpuMs =
                GameDebugTraceMainCpuNowMs() - stageStarted;
        }
    }
}
