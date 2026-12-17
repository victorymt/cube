#include "app/game_internal.h"

#include "app/game_coverage_evidence.h"
#include "app/screenshot.h"
#include "core/debug_control.h"
#include "core/game_notice.h"
#include "ecology/ecology.h"
#include "ecology/entity.h"
#include "ecology/evolution.h"
#include "ecology/evolution_catalog.h"
#include "gameplay/camera_world.h"
#include "gameplay/player_motion.h"
#include "gameplay/ship.h"
#include "presentation/starmap.h"
#include "presentation/render.h"
#include "space/space_chunks.h"
#include "space/space_state.h"
#include "world/chunks.h"
#include "world/fluid.h"
#include "world/nether.h"
#include "world/terrain.h"
#include "world/weather.h"
#include "world/weather_impact.h"
#include "world/tornado.h"
#include "world/world_state.h"
#include "world/block_types.h"
#include "world/world_surface_snapshot.h"

#include "raylib.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

static ScreenshotVector3 ScreenshotVector(Vector3 value)
{
    return (ScreenshotVector3){ value.x, value.y, value.z };
}

static const char *ScreenshotBiomeName(Biome biome)
{
    switch (biome) {
    case BIOME_PLAINS: return "plains";
    case BIOME_FOREST: return "forest";
    case BIOME_DESERT: return "desert";
    case BIOME_SNOW: return "snow";
    case BIOME_MOUNTAIN: return "mountain";
    case BIOME_SWAMP: return "swamp";
    default: return "unavailable";
    }
}

static void GameScreenshotFailed(GameRuntime *game, ScreenshotResult result)
{
    GameNoticePost(ScreenshotResultMessage(result));
    DebugControlReply(&game->debugControl, "DEBUG_CONTROL capture error reason=%s\n",
                      ScreenshotResultMessage(result));
}

void GameFinishPendingScreenshot(GameRuntime *game, bool idle)
{
    PendingScreenshot *shot = game->pendingScreenshot;
    if (!shot) return;
    game->pendingScreenshot = NULL;
    if (idle) {
        DebugControlReply(&game->debugControl, "DEBUG_CONTROL capture cpu png=%s\n",
                          shot->imagePath);
    }
    ScreenshotResult result = ScreenshotFinishFrame(shot);
    if (result == SCREENSHOT_RESULT_OK) {
        GameNoticePost(TextFormat("Debug capture saved: %s (+ .txt)", shot->imagePath));
        DebugControlReply(&game->debugControl, "DEBUG_CONTROL capture ok png=%s report=%s\n",
                          shot->imagePath, shot->reportPath);
    } else if (result == SCREENSHOT_RESULT_REPORT_WRITE_FAILED) {
        GameNoticePost(TextFormat("Screenshot saved; %s", ScreenshotResultMessage(result)));
        DebugControlReply(&game->debugControl, "DEBUG_CONTROL capture partial png=%s error=%s\n",
                          shot->imagePath, ScreenshotResultMessage(result));
    } else {
        GameScreenshotFailed(game, result);
    }
    free(shot);
}

void GameCaptureScreenshot(GameRuntime *game, const GameFrameView *frame)
{
    if (game->screenshotPending) {
        // A script can request another shot before reaching its idle boundary.
        // Finish the previous one under the lease before selecting a new path.
        GameFinishPendingScreenshot(game, false);
        bool defer = game->debugIdlePng && game->debugOnDemand &&
                     game->debugCaptureBlockStarted > 0.0;
        game->debugCaptureBlockStarted = 0.0;
        game->screenshotPending = false;
        time_t screenshotTime = time(NULL);
        DiagnosticsCaptureIdentity identity =
            GameRuntimeCaptureDiagnosticsIdentity(game);
        ChunkDiagnostics chunkDiagnostics = { 0 };
        ChunksCaptureDetailedDiagnosticsAt(&chunkDiagnostics, &identity);
        ChunkWaterRenderDebugInfo screenshotWaterRender = { 0 };
        ChunksGetWaterRenderDebugInfo(game->player.position,
                                      &screenshotWaterRender);
        WorldWaterRenderDebugInfo screenshotWaterPass =
            WorldRenderWaterDebugSnapshot();
        EntityEvolutionDebugInfo screenshotEntity = { 0 };
        int screenshotEntityIndex = game->evolutionScanLocked
            ? EntityEvolutionFindByOrganism(game->evolutionLockedOrganismId)
            : EntityNearestEvolvable(game->player.position, 32.0f);
        bool haveScreenshotEntity = EntityEvolutionInspect(
            screenshotEntityIndex, &screenshotEntity);
        EvolutionCatalogIndividual screenshotIndividual = { 0 };
        bool haveScreenshotIndividual = haveScreenshotEntity &&
            EvolutionCatalogGetIndividual(
                PlanetWorldIsActive() ? PlanetWorldSeed() : WorldGetSeed(),
                EcologyWorldSurfaceId(), screenshotEntity.organismId,
                &screenshotIndividual);
        PlanetEvolutionRegion screenshotRegion = { 0 };
        bool haveScreenshotRegion = PlanetEcologyEvolutionRegionAt(
            (int)floorf(game->player.position.x),
            (int)floorf(game->player.position.z), frame->daylight, &screenshotRegion);
        FluidSample screenshotFluid = FluidSampleAt(game->player.position);
        FluidStats screenshotFluidStats = FluidGetStats();
        WeatherFieldSample screenshotWeather = WeatherCurrentSample();
        LocalClimateState screenshotClimate = { 0 };
        bool haveScreenshotClimate = WeatherLocalClimateAtWorldTime(
            (int)floorf(game->player.position.x),
            (int)floorf(game->player.position.z),
            frame->weatherSimulationTime, &screenshotClimate);
        WeatherImpactStats screenshotWeatherImpacts = WeatherImpactGetStats();
        bool haveScreenshotFire = frame->wildfireCount > 0u;
        WeatherImpactFireSnapshot screenshotFire = haveScreenshotFire ?
            frame->wildfires[0] : (WeatherImpactFireSnapshot){ 0 };
        GraphicsQualityProfile screenshotQuality = GraphicsQualityProfileFor(
            game->settings.graphicsQuality);
        TornadoState screenshotTornado = frame->tornado;
        TornadoStats screenshotTornadoStats = TornadoGetStats();
        int screenshotMissingSurfaceChunks =
            PlayerMissingSurfaceChunkCount(game->player.position);
        GameCoverageEvidence screenshotCoverage = { 0 };
        bool haveScreenshotCoverage = GameCoverageEvidenceCapture(
            game, &screenshotCoverage);
        const CameraRig *renderRig = CameraManagerRenderRig(&game->cameras);
        ScreenshotDebugInfo debugInfo = {
            .identity = identity,
            .timing = {
                .prepareMs = frame->debugCapturePrepareMs,
                .renderMs = frame->debugCaptureRenderMs
            },
            .chunks = chunkDiagnostics,
            .world = {
                .seed = PlanetWorldIsActive() ? PlanetWorldSeed() :
                                                WorldGetSeed(),
                .surfaceId = WorldCurrentSurfaceId(),
                .dimension = WorldDimensionName(frame->cameraDimension),
                .dayTime = game->dayTime,
                .daylight = frame->daylight,
                .dayCycleEnabled = game->dayCycleEnabled
            },
            .player = {
                .position = ScreenshotVector(game->player.position),
                .velocity = ScreenshotVector(game->player.velocity),
                .yaw = game->player.yaw,
                .pitch = game->player.pitch,
                .onGround = game->player.onGround,
                .floating = game->player.floating,
                .driving = ShipIsDriving(),
                .flightSpeed = ShipRelativeSpeed(),
                .targetSpeed = ShipTargetSpeed(),
                .stoppingDistance = ShipTargetBrakingDistance(),
                .travelled = ShipSurfaceDistance(),
                .braking = ShipSurfaceBraking(),
                .hullContact = ShipHullContact(),
                .waiting = ShipWaitingForTerrain(),
                .contacts = ShipSurfaceContacts(),
                .waits = ShipSurfaceWaits(),
                .fuel = ShipGetFuel()
            },
            .camera = {
                .position = ScreenshotVector(game->camera.position),
                .target = ScreenshotVector(game->camera.target),
                .fovY = game->camera.fovy,
                .photo = game->photoActive,
                .light = game->photo.tuning.light,
                .fog = game->photo.tuning.fog,
                .exposure = game->photo.tuning.exposure,
                .thirdPerson = !game->photoActive && (renderRig
                    ? renderRig->config.thirdPerson : game->thirdPerson),
                .insideSolid =
                    PlayerCameraPositionInsideSolid(game->camera.position)
            },
            .weather = {
                .name = WeatherName(),
                .climate = haveScreenshotClimate
                    ? ClimateRegimeName(screenshotClimate.regime)
                    : "unavailable",
                .phenomenon = WeatherPhenomenonName(
                    screenshotWeather.dominantPhenomenon),
                .cloudGenus = WeatherCloudGenusName(
                    screenshotWeather.dominantCloudGenus),
                .simulationTime = frame->weatherSimulationTime,
                .active = frame->weatherVisual.active,
                .atmosphereDensity = frame->weatherVisual.atmosphereDensity,
                .cloudCover = frame->weatherVisual.cloudCover,
                .cloudBaseHeight = frame->weatherVisual.cloudBaseHeight,
                .cloudAltitudeReference = frame->weatherVisual.cloudAltitudeReference,
                .cloudThickness = frame->weatherVisual.cloudThickness,
                .cloudOpacity = frame->weatherVisual.cloudOpacity,
                .cloudGenera = screenshotWeather.cloudGenera,
                .cloudLayerCount = frame->weatherVisual.cloudLayerCount,
                .cloudLayerNames = {
                    WeatherCloudGenusName(frame->weatherVisual.cloudLayers[0].genus),
                    WeatherCloudGenusName(frame->weatherVisual.cloudLayers[1].genus),
                    WeatherCloudGenusName(frame->weatherVisual.cloudLayers[2].genus)
                },
                .cloudLayerCoverage = {
                    frame->weatherVisual.cloudLayers[0].coverage,
                    frame->weatherVisual.cloudLayers[1].coverage,
                    frame->weatherVisual.cloudLayers[2].coverage
                },
                .cloudLayerBaseHeight = {
                    frame->weatherVisual.cloudLayers[0].baseHeight,
                    frame->weatherVisual.cloudLayers[1].baseHeight,
                    frame->weatherVisual.cloudLayers[2].baseHeight
                },
                .cloudLayerThickness = {
                    frame->weatherVisual.cloudLayers[0].thickness,
                    frame->weatherVisual.cloudLayers[1].thickness,
                    frame->weatherVisual.cloudLayers[2].thickness
                },
                .fogDensity = frame->weatherVisual.fogDensity,
                .visibility = frame->weatherVisual.visibility,
                .precipitationVeil = frame->weatherVisual.precipitationVeil,
                .stormDarkening = frame->weatherVisual.stormDarkening,
                .windDrift = frame->weatherVisual.windDrift,
                .windAngle = frame->weatherVisual.windAngle,
                .snowFraction = frame->weatherVisual.snowFraction,
                .temperatureK = screenshotWeather.temperatureK,
                .temperatureAnomalyK = screenshotWeather.temperatureAnomalyK,
                .pressureAtm = screenshotWeather.pressureAtm,
                .relativeHumidity = screenshotWeather.relativeHumidity,
                .dewPointK = screenshotWeather.dewPointK,
                .wetBulbK = screenshotWeather.wetBulbK,
                .precipitation = screenshotWeather.precipitation,
                .drizzle = screenshotWeather.drizzle,
                .rain = screenshotWeather.rain,
                .snow = screenshotWeather.snow,
                .sleet = screenshotWeather.sleet,
                .freezingRain = screenshotWeather.freezingRain,
                .hail = screenshotWeather.hail,
                .lightning = screenshotWeather.lightning,
                .frost = screenshotWeather.frost,
                .dust = screenshotWeather.dust,
                .wind = screenshotWeather.wind,
                .gust = screenshotWeather.gust,
                .rainbow = screenshotWeather.rainbow,
                .aurora = screenshotWeather.aurora,
                .forcedFrames = WeatherForcedFramesRemaining(),
                .forcedCloudFrames = WeatherForcedCloudFramesRemaining(),
                .surfaceCount = screenshotWeatherImpacts.surfaceCount,
                .activeFires = screenshotWeatherImpacts.activeFires,
                .blockDamageEvents =
                    screenshotWeatherImpacts.blockDamageEvents,
                .firePresent = haveScreenshotFire,
                .firePhase = haveScreenshotFire ?
                    WildfirePhaseName(screenshotFire.state.phase) : "inactive",
                .firePosition = {
                    screenshotFire.x, screenshotFire.y, screenshotFire.z
                },
                .fireDistance = haveScreenshotFire &&
                                isfinite(frame->wildfireExposure.nearestDistance)
                    ? frame->wildfireExposure.nearestDistance : -1.0f,
                .fireIntensity = screenshotFire.state.intensity,
                .fireFuel = screenshotFire.state.fuel,
                .fireMoisture = screenshotFire.state.moisture,
                .fireHeatOutput = screenshotFire.state.heatOutput,
                .fireSmokeOutput = screenshotFire.state.smokeOutput,
                .fireLocalHeat = frame->wildfireExposure.heat,
                .fireLocalSmoke = frame->wildfireExposure.smoke,
                .firePlumeWindAngle = frame->weatherVisual.windAngle,
                .firePlumeWindDrift = frame->weatherVisual.windDrift,
                .fireHaze = frame->environmentPresentation.smokeHaze,
                .fireSnapshotCount = frame->wildfireCount,
                .fireRenderMaxFires =
                    (unsigned)screenshotQuality.wildfireMaxFires,
                .fireRenderFlameTongues =
                    (unsigned)screenshotQuality.wildfireFlameTongues,
                .fireRenderSmokePuffs =
                    (unsigned)screenshotQuality.wildfireSmokePuffs,
                .fireIgnitions = screenshotWeatherImpacts.ignitions,
                .fireSpreadIgnitions =
                    screenshotWeatherImpacts.spreadIgnitions,
                .fireExtinctions = screenshotWeatherImpacts.extinctions,
                .fireSuppressions = screenshotWeatherImpacts.suppressions,
                .fireBurnedBlocks = screenshotWeatherImpacts.burnedBlocks,
                .fireBurnSiteCount = screenshotWeatherImpacts.burnSiteCount,
                .fireRecoveredSites =
                    screenshotWeatherImpacts.recoveredBurnSites,
                .fireDroppedIgnitions =
                    screenshotWeatherImpacts.droppedIgnitions,
                .fireDroppedBurnSites =
                    screenshotWeatherImpacts.droppedBurnSites,
                .damageEnabled = WeatherImpactEnabled(),
                .tornadoPhase = TornadoPhaseName(screenshotTornado.phase),
                .tornadoCenter = ScreenshotVector(screenshotTornado.center),
                .tornadoActive = screenshotTornado.active,
                .tornadoForced = screenshotTornado.forced,
                .tornadoDistance = TornadoDistanceTo(game->camera.position),
                .tornadoIntensity = screenshotTornado.intensity,
                .tornadoRadius = screenshotTornado.radius,
                .tornadoFunnelHeight = screenshotTornado.funnelHeight,
                .tornadoWindMps = screenshotTornado.maximumWindMps,
                .tornadoCondensation = screenshotTornado.condensation,
                .tornadoDustLoading = screenshotTornado.dustLoading,
                .tornadoForcedFrames = TornadoForcedFramesRemaining(),
                .tornadoBlockDamageEvents =
                    screenshotTornadoStats.blockDamageEvents,
                .tornadoDebrisEmitted =
                    screenshotTornadoStats.debrisEmitted,
                .tornadoDustEmitted = screenshotTornadoStats.dustEmitted,
                .tornadoDroppedEffects = screenshotTornadoStats.droppedEffects
            },
            .environment = {
                .altitude = frame->environmentSample.altitude,
                .atmosphereFade = frame->skyFade,
                .underwaterDepth = frame->environmentSample.underwaterDepth,
                .waterSurfaceY = frame->playerWater.surfaceY,
                .seabedY = frame->bathymetry.seabedY,
                .waterColumnDepth = frame->bathymetry.waterDepth,
                .bathymetryZone = BathymetryZoneName(frame->bathymetry.zone),
                .seabedMaterial = BathymetryMaterialName(
                    frame->bathymetry.material),
                .underwater = frame->environmentSample.underwater,
                .feetSubmerged = frame->playerWater.feetSubmerged,
                .bodySubmerged = frame->playerWater.bodySubmerged,
                .eyesSubmerged = frame->playerWater.eyesSubmerged,
                .sheltered = frame->environmentSample.sheltered,
                .forest = frame->environmentSample.forest,
                .nearWater = frame->environmentSample.nearWater,
                .shipInterior = frame->environmentSample.shipInterior
            },
            .fluid = {
                .volume = screenshotFluid.volume,
                .surfaceY = screenshotFluid.surfaceY,
                .flowVelocity = ScreenshotVector(
                    screenshotFluid.velocity),
                .ticks = screenshotFluidStats.ticks,
                .loadedVolume = FluidLoadedVolume(),
                .activeCells = screenshotFluidStats.activeCells,
                .lastProcessedCells =
                    screenshotFluidStats.lastProcessedCells,
                .editCount = screenshotFluidStats.editCount,
                .queueOverflows = screenshotFluidStats.queueOverflows
            },
            .block = {
                .catalogCount = BLOCK_BUILTIN_END + 1 + COLOR_BLOCK_COUNT,
                .naturalCount =
                    NATURAL_BLOCK_COUNT,
                .stage05Count =
                    BLOCK_STAGE05_END - BLOCK_STAGE05_START + 1,
                .galleryActive = game->blockGalleryActive,
                .galleryOrigin = ScreenshotVector(game->blockGalleryOrigin),
                .galleryPlaced = game->blockGalleryPlaced,
                .galleryRows = 3u,
                .galleryWidth = 14u
            },
            .flora = {
                .catalogCount = FLORA_TAXON_COUNT,
                .sampleActive = game->floraSampleActive,
                .sampleX = game->floraSampleX,
                .sampleZ = game->floraSampleZ,
                .sampleTree = game->floraSampleActive &&
                              FloraTaxonAt(game->floraSampleTree)
                    ? FloraTaxonAt(game->floraSampleTree)->commonName : "none",
                .sampleGround = game->floraSampleActive &&
                                FloraTaxonAt(game->floraSampleGround)
                    ? FloraTaxonAt(game->floraSampleGround)->commonName : "none",
                .sampleBurnStage = game->floraSampleActive
                    ? FloraDisturbanceStageName(game->floraSampleBurnStage)
                    : "unavailable",
                .sampleBiome = game->floraSampleActive
                    ? ScreenshotBiomeName(game->floraSampleHabitat.biome)
                    : "unavailable",
                .sampleSubstrate = game->floraSampleActive
                    ? BlockName(game->floraSampleHabitat.substrate)
                    : "unavailable",
                .sampleTemperatureK = game->floraSampleHabitat.temperatureK,
                .sampleMoisture = game->floraSampleHabitat.moisture,
                .sampleUsableLight = game->floraSampleHabitat.usableLight,
                .sampleElevation = game->floraSampleHabitat.elevation,
                .sampleSlope = game->floraSampleHabitat.slope,
                .sampleBurnSeverity = game->floraSampleHabitat.burnSeverity,
                .sampleBurnRecovery = game->floraSampleHabitat.burnRecovery,
                .galleryActive = game->floraGalleryActive,
                .galleryOrigin = ScreenshotVector(game->floraGalleryOrigin),
                .galleryPlaced = game->floraGalleryPlaced,
                .galleryTrees = game->floraGalleryTreeCount,
                .galleryGround = game->floraGalleryGroundCount
            },
            .input = {
                .forward = game->appliedPlayerInput.forward,
                .strafe = game->appliedPlayerInput.strafe,
                .vertical = game->appliedPlayerInput.vertical,
                .sprint = game->appliedPlayerInput.sprint,
                .remainingFrames = game->scriptedInputFrames
            },
            .render = {
                .graphicsQuality = GraphicsQualityName(game->settings.graphicsQuality),
                .debugMode = RenderDebugModeName(WorldRendererDebugMode()),
                .renderDistanceChunks = frame->effectiveRenderDistance,
                .fps = GetFPS(),
                .screenWidth = GetScreenWidth(),
                .screenHeight = GetScreenHeight(),
                .frameTimeMs = frame->dt * 1000.0f,
                .performanceMode = game->perfMode
            },
            .ui = {
                .paused = game->paused,
                .albumOpen = game->albumOpen,
                .starMapOpen = StarMapIsOpen(),
                .importDialogOpen = game->importDialog.open,
                .cursorReleased = game->cursorReleased,
                .helpVisible = game->showHelp,
                .debugHudVisible = game->showDebug,
                .landingTransitionActive = game->landingTransition.active
            },
            .streaming = {
                .activeChunks = chunkDiagnostics.activeChunks,
                .activeSpaceChunks = GetActiveSpaceChunkCount(),
                .activeNetherChunks = GetActiveNetherChunkCount(),
                .activeEntities = GetActiveEntityCount(),
                .pendingGenerationJobs = chunkDiagnostics.pendingGenerationJobs,
                .pendingMeshJobs = chunkDiagnostics.pendingMeshJobs,
                .surfaceChunkX = screenshotWaterRender.cx,
                .surfaceChunkZ = screenshotWaterRender.cz,
                .surfaceSectionY = screenshotWaterRender.sectionY,
                .surfaceChunkLoaded = screenshotWaterRender.chunkLoaded,
                .playerMissingSurfaceChunks =
                    screenshotMissingSurfaceChunks,
                .surfaceReady = screenshotMissingSurfaceChunks == 0,
                .waterNeighborLoadedMask =
                    screenshotWaterRender.neighborLoadedMask,
                .waterTriangleCount = screenshotWaterRender.triangleCount,
                .waterSectionTriangleCount =
                    screenshotWaterRender.sectionTriangleCount,
                .waterDebugEnabled = screenshotWaterPass.enabled,
                .waterDebugThrough = screenshotWaterPass.through,
                .waterVisibleSectionCount =
                    screenshotWaterPass.visibleSectionCount,
                .waterDrawItemCount = screenshotWaterPass.drawItemCount,
                .waterDrawTriangleCount = screenshotWaterPass.triangleCount,
                .waterHasNearest = screenshotWaterPass.hasNearest,
                .waterNearestChunkX = screenshotWaterPass.nearestChunkX,
                .waterNearestChunkZ = screenshotWaterPass.nearestChunkZ,
                .waterNearestSectionY = screenshotWaterPass.nearestSectionY,
                .generationSubmitted = chunkDiagnostics.streaming.generationSubmitted,
                .generationCompleted = chunkDiagnostics.streaming.generationCompleted,
                .generationCanceled = chunkDiagnostics.streaming.generationCanceled,
                .meshSubmitted = chunkDiagnostics.streaming.meshSubmitted,
                .meshCompleted = chunkDiagnostics.streaming.meshCompleted,
                .meshCanceled = chunkDiagnostics.streaming.meshCanceled,
                .meshSnapshotBytes = chunkDiagnostics.streaming.meshSnapshotBytes,
                .syncRebuilds = chunkDiagnostics.streaming.syncRebuilds,
                .uploadedMeshes = chunkDiagnostics.streaming.uploadedMeshes,
                .uploadBudgetDeferrals = chunkDiagnostics.streaming.uploadBudgetDeferrals,
                .generationQueuePeak = chunkDiagnostics.streaming.generationQueuePeak,
                .meshQueuePeak = chunkDiagnostics.streaming.meshQueuePeak,
                .pendingMeshSnapshotBytes =
                    chunkDiagnostics.streaming.pendingMeshSnapshotBytes,
                .pendingMeshSnapshotBytesPeak =
                    chunkDiagnostics.streaming.pendingMeshSnapshotBytesPeak,
                .generationCpuMs = chunkDiagnostics.streaming.generationCpuMs,
                .meshCpuMs = chunkDiagnostics.streaming.meshCpuMs,
                .uploadCpuMs = chunkDiagnostics.streaming.uploadCpuMs,
                .maxUploadCpuMs = chunkDiagnostics.streaming.maxUploadCpuMs
            },
            .evolution = {
                .entitySelected = haveScreenshotEntity,
                .scanLocked = game->evolutionScanLocked,
                .atlasOpen = game->biologyAtlasOpen,
                .corpse = screenshotEntity.corpse,
                .juvenile = screenshotEntity.juvenile,
                .pregnant = screenshotEntity.pregnant,
                .regionAvailable = haveScreenshotRegion,
                .bootstrapComplete = screenshotRegion.bootstrapComplete,
                .organismId = screenshotEntity.organismId,
                .lineageId = screenshotEntity.lineageId,
                .speciesId = screenshotEntity.speciesId,
                .genomeId = screenshotEntity.genomeId,
                .generation = screenshotEntity.generation,
                .mutationCount = screenshotEntity.mutationCount,
                .moduleCount = screenshotEntity.moduleCount,
                .motherId = screenshotEntity.motherId,
                .fatherId = screenshotEntity.fatherId,
                .childCount = haveScreenshotIndividual
                    ? screenshotIndividual.childCount : 0u,
                .catalogSpeciesCount =
                    (uint32_t)EvolutionCatalogSpeciesCount(),
                .catalogIndividualCount =
                    (uint32_t)EvolutionCatalogIndividualCount(),
                .regionalLineageCount = screenshotRegion.lineageCount,
                .bootstrapGeneration =
                    screenshotRegion.bootstrapGeneration,
                .sex = !haveScreenshotEntity ? "none" :
                       screenshotEntity.sex == CREATURE_SEX_FEMALE ?
                       "female" : "male",
                .locomotion = haveScreenshotEntity ?
                    EvolutionLocomotionName(screenshotEntity.locomotion) :
                    "none",
                .ageDays = screenshotEntity.ageDays,
                .maturityAgeDays = screenshotEntity.maturityAgeDays,
                .health = screenshotEntity.health,
                .energy = screenshotEntity.energy,
                .diet = screenshotEntity.diet,
                .mass = screenshotEntity.mass,
                .speed = screenshotEntity.speed,
                .herbivoreDensity = screenshotRegion.herbivoreDensity,
                .omnivoreDensity = screenshotRegion.omnivoreDensity,
                .carnivoreDensity = screenshotRegion.carnivoreDensity
            },
            .windmill = WindmillSnapshot(),
            .coastalRock = CoastalRockSnapshot(),
            .coverage = {
                .active = haveScreenshotCoverage && screenshotCoverage.active,
                .available = haveScreenshotCoverage && screenshotCoverage.available,
                .evidence = screenshotCoverage.coverage,
                .render = ChunksGetRenderCoverageStats()
            }
        };
        PendingScreenshot *shot = calloc(1, sizeof(*shot));
        ScreenshotResult result = shot ? ScreenshotCaptureFrame(
            SCREENSHOT_DIRECTORY, screenshotTime, shot, &debugInfo)
            : SCREENSHOT_RESULT_WRITE_FAILED;
        if (result != SCREENSHOT_RESULT_OK) {
            free(shot);
            GameScreenshotFailed(game, result);
            return;
        }
        game->pendingScreenshot = shot;
        if (!defer) GameFinishPendingScreenshot(game, false);
    }
}
