#include "app/screenshot.h"

#include "raylib.h"

#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static size_t ReadFile(const char *path, char *buffer, size_t bufferSize)
{
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t length = fread(buffer, 1, bufferSize - 1, file);
    assert(!ferror(file));
    buffer[length] = '\0';
    fclose(file);
    return length;
}

static void TestInvalidArguments(void)
{
    char path[256];
    assert(ScreenshotNextPath(NULL, time(NULL), path, sizeof(path)) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(ScreenshotNextPath("/tmp", time(NULL), NULL, 0) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    char tiny[8];
    assert(ScreenshotNextPath("/tmp", time(NULL), tiny, sizeof(tiny)) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(ScreenshotCaptureFrame("/tmp", time(NULL), NULL, NULL) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);

    char reportPath[256];
    assert(ScreenshotDebugReportPath(NULL, reportPath, sizeof(reportPath)) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(ScreenshotDebugReportPath("capture.jpg", reportPath,
                                     sizeof(reportPath)) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(ScreenshotDebugReportPath("capture.png", tiny, sizeof(tiny)) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(!ScreenshotFreezeReport(NULL, time(NULL), NULL));
}

static void TestPngWrite(void)
{
    char path[160];
    snprintf(path, sizeof(path),
             "/tmp/voxelcraft_screenshot_png_%ld.png", (long)getpid());
    unsigned char pixels[] = {
        0, 1, 2, 255, 63, 64, 65, 255,
        90, 91, 92, 255, 251, 252, 253, 255
    };
    Image image = { pixels, 2, 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    ScreenshotTiming timing = { .readbackMs = 4.0, .encodeMs = -1, .writeMs = -1 };
    assert(ScreenshotWritePng(path, (Image){ 0 }, &timing) ==
           SCREENSHOT_RESULT_INVALID_ARGUMENT);
    assert(!FileExists(path));
    assert(ScreenshotWritePng(path, image, &timing) == SCREENSHOT_RESULT_OK);
    assert(timing.readbackMs == 4.0);
    assert(timing.encodeMs >= 0.0 && timing.writeMs >= 0.0);

    // A different capture may have won the filename between selection and write.
    assert(ScreenshotWritePng(path, image, &timing) == SCREENSHOT_RESULT_WRITE_FAILED);
    Image decoded = LoadImage(path);
    assert(IsImageValid(decoded));
    assert(decoded.width == 2 && decoded.height == 2 && decoded.format == image.format);
    assert(memcmp(decoded.data, pixels, sizeof(pixels)) == 0);
    UnloadImage(decoded);
    assert(unlink(path) == 0);

    // Force a partial file even on a writable filesystem with free space.
    struct rlimit original;
    assert(getrlimit(RLIMIT_FSIZE, &original) == 0);
    struct rlimit limit = original;
    limit.rlim_cur = 8;
    void (*handler)(int) = signal(SIGXFSZ, SIG_IGN);
    assert(handler != SIG_ERR);
    assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    ScreenshotResult result = ScreenshotWritePng(path, image, &timing);
    assert(setrlimit(RLIMIT_FSIZE, &original) == 0);
    assert(signal(SIGXFSZ, handler) != SIG_ERR);
    assert(result == SCREENSHOT_RESULT_WRITE_FAILED);
    assert(!FileExists(path));
}

static void TestDirectoryCreationAndCollisionAvoidance(void)
{
    char directory[160];
    snprintf(directory, sizeof(directory),
             "/tmp/voxelcraft_screenshot_test_%ld", (long)getpid());
    if (DirectoryExists(directory)) rmdir(directory);

    time_t timestamp = time(NULL);
    char first[512];
    assert(ScreenshotNextPath(directory, timestamp, first, sizeof(first)) ==
           SCREENSHOT_RESULT_OK);
    assert(DirectoryExists(directory));
    assert(strncmp(first, directory, strlen(directory)) == 0);
    assert(strstr(first, "/voxelcraft_") != NULL);
    assert(strstr(first, "_000.png") != NULL);

    char orphanReport[512];
    assert(ScreenshotDebugReportPath(first, orphanReport,
                                     sizeof(orphanReport)) ==
           SCREENSHOT_RESULT_OK);
    FILE *file = fopen(orphanReport, "wb");
    assert(file);
    fclose(file);

    char second[512];
    assert(ScreenshotNextPath(directory, timestamp, second, sizeof(second)) ==
           SCREENSHOT_RESULT_OK);
    assert(strcmp(first, second) != 0);
    assert(strstr(second, "_001.png") != NULL);

    file = fopen(second, "wb");
    assert(file);
    fclose(file);
    char third[512];
    assert(ScreenshotNextPath(directory, timestamp, third, sizeof(third)) ==
           SCREENSHOT_RESULT_OK);
    assert(strstr(third, "_002.png") != NULL);

    unlink(orphanReport);
    unlink(second);
    rmdir(directory);
}

static void TestDebugReport(void)
{
    char directory[160];
    snprintf(directory, sizeof(directory),
             "/tmp/voxelcraft_screenshot_report_%ld", (long)getpid());
    if (!DirectoryExists(directory)) assert(MakeDirectory(directory) == 0);

    PendingScreenshot shot = { .image = GenImageColor(2, 2, RED) };
    snprintf(shot.imagePath, sizeof(shot.imagePath), "%s/capture.png", directory);
    char dimension[] = "planet";
    ScreenshotDebugInfo info = {
        .identity = {
            .captureId = 11u,
            .frameId = 77u,
            .simulationTick = 123u,
            .worldGeneration = 5u
        },
        .timing = {
            .prepareMs = 100.25,
            .renderMs = 15.5,
            .readbackMs = 4.75,
            .encodeMs = -1.0,
            .writeMs = -1.0
        },
        .chunks = {
            .status = CHUNK_DIAGNOSTICS_VALID,
            .identity = {
                .captureId = 11u,
                .frameId = 77u,
                .simulationTick = 123u,
                .worldGeneration = 5u
            },
            .captureSequence = 9u,
            .blockedReasonSequence = 4u,
            .lastEvent = {
                .sequence = 4u, .timeMs = 12.5, .reason = "generation_queue_full",
                .hasLocation = true, .hasSection = true,
                .chunkX = -3, .sectionY = -1, .chunkZ = 5
            },
            .lodConsistency = CHUNK_DIAGNOSTICS_LOD_CONSISTENT,
            .activeChunks = 81,
            .pendingGenerationJobs = 2,
            .pendingMeshJobs = 3,
            .renderDistance = 8,
            .focusChunkX = -181,
            .focusChunkZ = 1,
            .focusChunkLoaded = true,
            .blockedReason = "mesh_pending",
            .streaming = {
                .meshCompleted = 456u
            }
        },
        .world = {
            .seed = 424242u,
            .surfaceId = 17u,
            .dimension = dimension,
            .dayTime = 0.625f,
            .daylight = 0.75f,
            .dayCycleEnabled = true
        },
        .player = {
            .position = { 1.25f, 42.5f, -8.75f },
            .velocity = { 0.5f, -1.0f, 2.0f },
            .yaw = 1.5f,
            .pitch = -0.25f,
            .onGround = false,
            .floating = true,
            .driving = false
        },
        .camera = {
            .position = { 2.0f, 43.0f, -7.0f },
            .target = { 3.0f, 43.5f, -6.0f },
            .fovY = 70.0f,
            .photo = true, .light = .5f, .fog = .125f, .exposure = -.75f,
            .thirdPerson = true,
            .insideSolid = false
        },
        .weather = {
            .name = "Rain",
            .climate = "Oceanic",
            .phenomenon = "Heavy rain",
            .cloudGenus = "Nimbostratus",
            .simulationTime = 1234.5,
            .active = true,
            .atmosphereDensity = 0.9f,
            .cloudCover = 0.8125f,
            .cloudBaseHeight = 24.0f,
            .cloudAltitudeReference = 80.0f,
            .cloudThickness = 18.0f,
            .cloudOpacity = 0.7f,
            .cloudGenera = 0x60u,
            .cloudLayerCount = 2u,
            .cloudLayerNames = { "Nimbostratus", "Cirrostratus", "None" },
            .cloudLayerCoverage = { 0.78f, 0.32f, 0.0f },
            .cloudLayerBaseHeight = { 27.5f, 81.0f, 0.0f },
            .cloudLayerThickness = { 34.0f, 17.0f, 0.0f },
            .fogDensity = 0.1f,
            .visibility = 0.65f,
            .precipitationVeil = 0.5f,
            .stormDarkening = 0.3f,
            .windDrift = 5.0f,
            .windAngle = 2.25f,
            .snowFraction = 0.0f,
            .temperatureK = 286.25f,
            .temperatureAnomalyK = -1.5f,
            .pressureAtm = 0.992f,
            .relativeHumidity = 0.91f,
            .dewPointK = 284.0f,
            .wetBulbK = 285.0f,
            .precipitation = 0.84f,
            .rain = 0.82f,
            .lightning = 0.35f,
            .wind = 0.58f,
            .gust = 0.81f,
            .forcedFrames = 117u,
            .forcedCloudFrames = 91u,
            .surfaceCount = 23u,
            .activeFires = 2u,
            .blockDamageEvents = 5u,
            .firePresent = true,
            .firePhase = "flaming",
            .firePosition = { 6.0f, 41.0f, -5.0f },
            .fireDistance = 7.25f,
            .fireIntensity = 0.78f,
            .fireFuel = 1.35f,
            .fireMoisture = 0.14f,
            .fireHeatOutput = 0.72f,
            .fireSmokeOutput = 0.61f,
            .fireLocalHeat = 0.44f,
            .fireLocalSmoke = 0.53f,
            .firePlumeWindAngle = 2.25f,
            .firePlumeWindDrift = 0.58f,
            .fireHaze = 0.11f,
            .fireSnapshotCount = 2u,
            .fireRenderMaxFires = 24u,
            .fireRenderFlameTongues = 3u,
            .fireRenderSmokePuffs = 5u,
            .fireIgnitions = 9u,
            .fireSpreadIgnitions = 4u,
            .fireExtinctions = 3u,
            .fireSuppressions = 2u,
            .fireBurnedBlocks = 5u,
            .fireBurnSiteCount = 5u,
            .fireRecoveredSites = 1u,
            .fireDroppedIgnitions = 2u,
            .fireDroppedBurnSites = 1u,
            .damageEnabled = true,
            .tornadoPhase = "mature",
            .tornadoCenter = { 18.0f, 41.0f, -22.0f },
            .tornadoActive = true,
            .tornadoForced = true,
            .tornadoDistance = 48.5f,
            .tornadoIntensity = 0.88f,
            .tornadoRadius = 11.5f,
            .tornadoFunnelHeight = 71.0f,
            .tornadoWindMps = 79.6f,
            .tornadoCondensation = 0.92f,
            .tornadoDustLoading = 0.61f,
            .tornadoForcedFrames = 600u,
            .tornadoBlockDamageEvents = 7u,
            .tornadoDebrisEmitted = 6u,
            .tornadoDustEmitted = 42u,
            .tornadoDroppedEffects = 1u
        },
        .environment = {
            .altitude = 31.0f,
            .atmosphereFade = 0.0f,
            .seabedY = 18,
            .waterColumnDepth = 62,
            .bathymetryZone = "trench",
            .seabedMaterial = "rock",
            .sheltered = true
        },
        .fluid = {
            .volume = 127u,
            .surfaceY = 42.498039f,
            .flowVelocity = { 1.0f, -0.5f, 0.25f },
            .ticks = 88u,
            .loadedVolume = 123456u,
            .activeCells = 12u,
            .lastProcessedCells = 7u,
            .editCount = 9u,
            .queueOverflows = 2u
        },
        .block = {
            .catalogCount = 412u,
            .naturalCount = 92u,
            .stage05Count = 26u,
            .galleryActive = true,
            .galleryOrigin = { -8.0f, 81.0f, 14.0f },
            .galleryPlaced = 26u,
            .galleryRows = 3u,
            .galleryWidth = 14u
        },
        .flora = {
            .catalogCount = 13u,
            .sampleActive = true,
            .sampleX = -12,
            .sampleZ = 44,
            .sampleTree = "Silver Birch",
            .sampleGround = "Fireweed",
            .sampleBurnStage = "herb_pioneer",
            .sampleBiome = "forest",
            .sampleSubstrate = "Fire Ash",
            .sampleTemperatureK = 282.5f,
            .sampleMoisture = 0.68f,
            .sampleUsableLight = 0.74f,
            .sampleElevation = 145.0f,
            .sampleSlope = 0.18f,
            .sampleBurnSeverity = 0.9f,
            .sampleBurnRecovery = 0.2f,
            .galleryActive = true,
            .galleryOrigin = { -20.0f, 96.0f, -30.0f },
            .galleryPlaced = 241u,
            .galleryTrees = 6u,
            .galleryGround = 7u
        },
        .render = {
            .graphicsQuality = "high",
            .debugMode = "normal",
            .renderDistanceChunks = 12,
            .fps = 59,
            .screenWidth = 1280,
            .screenHeight = 720,
            .frameTimeMs = 16.667f,
            .performanceMode = true
        },
        .ui = {
            .debugHudVisible = true
        },
        .streaming = {
            .activeChunks = 81,
            .activeEntities = 7,
            .surfaceChunkX = -181,
            .surfaceChunkZ = 1,
            .surfaceSectionY = 4,
            .surfaceChunkLoaded = true,
            .waterNeighborLoadedMask = 0xFu,
            .waterTriangleCount = 972,
            .waterSectionTriangleCount = 144,
            .waterDebugEnabled = true,
            .waterDebugThrough = true,
            .waterVisibleSectionCount = 12,
            .waterDrawItemCount = 12,
            .waterDrawTriangleCount = 3456,
            .waterHasNearest = true,
            .waterNearestChunkX = -181,
            .waterNearestChunkZ = 1,
            .waterNearestSectionY = 4,
            .generationSubmitted = 123u,
            .meshCompleted = 456u,
            .meshCpuMs = 78.25
        },
        .evolution = {
            .entitySelected = true,
            .scanLocked = true,
            .atlasOpen = true,
            .organismId = 71u,
            .lineageId = 72u,
            .speciesId = 73u,
            .genomeId = 74u,
            .generation = 4u,
            .mutationCount = 3u,
            .moduleCount = 12u,
            .motherId = 69u,
            .fatherId = 70u,
            .childCount = 2u,
            .catalogSpeciesCount = 5u,
            .catalogIndividualCount = 9u,
            .regionalLineageCount = 3u,
            .bootstrapGeneration = 24u,
            .bootstrapComplete = true,
            .regionAvailable = true,
            .sex = "female",
            .locomotion = "flight",
            .ageDays = 22.0f,
            .maturityAgeDays = 18.0f,
            .health = 0.9f,
            .energy = 0.8f,
            .diet = 0.6f,
            .mass = 2.4f,
            .speed = 1.7f,
            .herbivoreDensity = 0.2f,
            .omnivoreDensity = 0.1f,
            .carnivoreDensity = 0.05f
        },
        .coverage = {
            .active = true,
            .available = true,
            .evidence = {
                .observationSequence = 1234u,
                .requested = 800u,
                .admitted = 625u,
                .ready = 625u,
                .targetLodReady = 625u,
                .saturated = false,
                .localTerrainReady = true,
                .visualReady = true
            },
            .render = {
                .frameSequence = 88u,
                .farUploadLimit = 64,
                .farUploadBudgetUs = 2000,
                .farUploadBytes = 7296,
                .farCpuTileBytes = 57344,
                .farGpuVertexBytes = 4294967297ull,
                .landscapePending = 1,
                .observationSequence = 1234u,
                .requested = 800u,
                .admitted = 625u,
                .mainVisibleSections = 6u,
                .mainDrawnSections = 5u,
                .mainSolidDraws = 4u,
                .mainWaterDraws = 1u,
                .mainFloraDraws = 2u,
                .mainSolidTriangles = 400u,
                .mainWaterTriangles = 20u,
                .mainFloraTriangles = 10u,
                .shadowVisibleSections = 4u,
                .shadowDrawnSections = 3u,
                .shadowSolidDraws = 3u,
                .shadowFloraDraws = 1u,
                .shadowSolidTriangles = 300u,
                .shadowFloraTriangles = 8u
            }
        }
    };

    time_t timestamp = (time_t)1700000000;
    assert(ScreenshotFreezeReport(&shot, timestamp, &info));
    assert(strstr(shot.reportPath, "/capture.txt") != NULL);
    assert(!FileExists(shot.reportPath) && !FileExists(shot.imagePath));
    assert(!strstr(shot.fields, "capture.encode_ms="));
    assert(!strstr(shot.fields, "capture.write_ms="));
    dimension[0] = 'x';
    info.identity.frameId++;
    assert(!ScreenshotFreezeReport(&shot, timestamp, &info));
    assert(ScreenshotFinishFrame(&shot) == SCREENSHOT_RESULT_OK);
    assert(!shot.image.data && !shot.fields && !shot.fieldsSize);

    char contents[65536];
    assert(ReadFile(shot.reportPath, contents, sizeof(contents)) > 0);
    assert(strstr(contents, "format.version=20\n"));
    assert(strstr(contents, "ship.travelled=0.000000\n"));
    assert(strstr(contents, "ship.contact=false\n"));
    assert(strstr(contents, "ship.waiting=false\n"));
    assert(strstr(contents, "ship.contacts=0\n"));
    assert(strstr(contents, "ship.waits=0\n"));
    assert(strstr(contents, "render.coverage.landscape_shadows=0\n"));
    assert(strstr(contents, "render.coverage.landscape_pending=1\n"));
    assert(strstr(contents, "render.coverage.landscape_triangles=0\n"));
    assert(strstr(contents, "render.coverage.landscape_monuments=0\n"));
    assert(strstr(contents, "render.coverage.live_pending=0\n"));
    assert(strstr(contents, "render.coverage.far_pending=0\n"));
    assert(strstr(contents, "render.coverage.far_published=0\n"));
    assert(strstr(contents, "render.coverage.far_upload_limit=64\n"));
    assert(strstr(contents, "render.coverage.far_upload_budget_us=2000\n"));
    assert(strstr(contents, "render.coverage.far_upload_bytes=7296\n"));
    assert(strstr(contents, "render.coverage.far_cpu_tile_bytes=57344\n"));
    assert(strstr(contents, "render.coverage.far_gpu_vertex_bytes=4294967297\n"));
    assert(strstr(contents, "render.coastal_rock.visible=0\n"));
    assert(strstr(contents, "render.coastal_rock.site=0,0,0,0\n"));
    assert(strstr(contents, "render.debug_mode=normal\n"));
    assert(strstr(contents, "capture.unix_time=1700000000\n"));
    assert(strstr(contents, "capture.id=11\n"));
    assert(strstr(contents, "capture.frame_id=77\n"));
    assert(strstr(contents, "capture.simulation_tick=123\n"));
    assert(strstr(contents, "capture.world_generation=5\n"));
    assert(strstr(contents, "capture.prepare_ms=100.250000\n"));
    assert(strstr(contents, "capture.render_ms=15.500000\n"));
    assert(strstr(contents, "capture.readback_ms=4.750000\n"));
    const char *encode = strstr(contents, "capture.encode_ms=");
    const char *write = strstr(contents, "capture.write_ms=");
    double encodeMs, writeMs;
    assert(encode && sscanf(encode, "capture.encode_ms=%lf", &encodeMs) == 1 && encodeMs >= 0);
    assert(write && sscanf(write, "capture.write_ms=%lf", &writeMs) == 1 && writeMs >= 0);
    assert(!strstr(encode + 1, "capture.encode_ms="));
    assert(!strstr(write + 1, "capture.write_ms="));
    assert(strstr(contents, "chunks.status=valid\n"));
    assert(strstr(contents, "chunks.capture_sequence=9\n"));
    assert(strstr(contents, "chunks.capture_id=11\n"));
    assert(strstr(contents, "chunks.frame_id=77\n"));
    assert(strstr(contents, "chunks.simulation_tick=123\n"));
    assert(strstr(contents, "chunks.world_generation=5\n"));
    assert(strstr(contents, "chunks.blocked_reason=mesh_pending\n"));
    assert(strstr(contents, "chunks.blocked_reason_sequence=4\n"));
    assert(strstr(contents, "chunks.last_event_reason=generation_queue_full\n"));
    assert(strstr(contents, "chunks.last_event_sequence=4\n"));
    assert(strstr(contents, "chunks.last_event_time_ms=12.500\n"));
    assert(strstr(contents, "chunks.last_event_has_location=1\n"));
    assert(strstr(contents, "chunks.last_event_has_section=1\n"));
    assert(strstr(contents, "chunks.last_event_location=-3,-1,5\n"));
    assert(strstr(contents, "chunks.lod_consistency=consistent\n"));
    assert(strstr(contents, "chunks.pending_mesh_jobs=3\n"));
    assert(strstr(contents, "chunks.mesh_completed=456\n"));
    assert(strstr(contents, "world.seed=424242\n"));
    assert(strstr(contents, "world.dimension=planet\n"));
    assert(strstr(contents, "player.position=1.250000,42.500000,-8.750000\n"));
    assert(strstr(contents, "streaming.surface_ready=false\n"));
    assert(strstr(contents,
                  "streaming.player_missing_surface_chunks=0\n"));
    assert(strstr(contents, "camera.inside_solid=false\n"));
    assert(strstr(contents, "camera.photo=true\n"));
    assert(strstr(contents, "camera.light=0.5\n"));
    assert(strstr(contents, "camera.fog=0.125\n"));
    assert(strstr(contents, "camera.exposure=-0.75\n"));
    assert(strstr(contents, "weather.cloud_cover=0.812500\n"));
    assert(strstr(contents, "weather.cloud_reference_y=80.000000\n"));
    assert(strstr(contents, "weather.cloud_thickness=18.000000\n"));
    assert(strstr(contents, "weather.climate=Oceanic\n"));
    assert(strstr(contents, "weather.phenomenon=Heavy rain\n"));
    assert(strstr(contents, "weather.cloud_genus=Nimbostratus\n"));
    assert(strstr(contents, "weather.cloud_genera=0x60\n"));
    assert(strstr(contents, "weather.cloud_layer_count=2\n"));
    assert(strstr(contents,
                  "weather.cloud_layer_0_name=Nimbostratus\n"));
    assert(strstr(contents,
                  "weather.cloud_layer_0_coverage=0.780000\n"));
    assert(strstr(contents,
                  "weather.cloud_layer_1_base_height=81.000000\n"));
    assert(strstr(contents, "weather.forced_cloud_frames=91\n"));
    assert(strstr(contents, "weather.temperature_k=286.250000\n"));
    assert(strstr(contents, "weather.gust=0.810000\n"));
    assert(strstr(contents, "weather.damage_enabled=true\n"));
    assert(strstr(contents, "weather.surface_count=23\n"));
    assert(strstr(contents, "weather.fire_present=true\n"));
    assert(strstr(contents, "weather.fire_phase=flaming\n"));
    assert(strstr(contents,
                  "weather.fire_position=6.000000,41.000000,-5.000000\n"));
    assert(strstr(contents, "weather.fire_distance=7.250000\n"));
    assert(strstr(contents, "weather.fire_local_smoke=0.530000\n"));
    assert(strstr(contents,
                  "weather.fire_plume_wind_angle_radians=2.250000\n"));
    assert(strstr(contents, "weather.fire_render_max_fires=24\n"));
    assert(strstr(contents, "weather.fire_render_flame_tongues=3\n"));
    assert(strstr(contents, "weather.fire_render_smoke_puffs=5\n"));
    assert(strstr(contents, "weather.fire_spread_ignitions=4\n"));
    assert(strstr(contents, "weather.fire_burned_blocks=5\n"));
    assert(strstr(contents, "weather.fire_dropped_burn_sites=1\n"));
    assert(strstr(contents, "block.catalog_count=412\n"));
    assert(strstr(contents, "block.natural_count=92\n"));
    assert(strstr(contents, "block.stage05_count=26\n"));
    assert(strstr(contents, "block.gallery_active=true\n"));
    assert(strstr(contents,
                  "block.gallery_origin=-8.000000,81.000000,14.000000\n"));
    assert(strstr(contents, "block.gallery_placed=26\n"));
    assert(strstr(contents, "flora.catalog_count=13\n"));
    assert(strstr(contents, "flora.sample_active=true\n"));
    assert(strstr(contents, "flora.sample_position=-12,44\n"));
    assert(strstr(contents, "flora.sample_tree=Silver Birch\n"));
    assert(strstr(contents, "flora.sample_ground=Fireweed\n"));
    assert(strstr(contents, "flora.sample_burn_stage=herb_pioneer\n"));
    assert(strstr(contents, "flora.sample_substrate=Fire Ash\n"));
    assert(strstr(contents, "flora.sample_temperature_k=282.500000\n"));
    assert(strstr(contents, "flora.sample_burn_recovery=0.200000\n"));
    assert(strstr(contents, "flora.gallery_active=true\n"));
    assert(strstr(contents,
                  "flora.gallery_origin=-20.000000,96.000000,-30.000000\n"));
    assert(strstr(contents, "flora.gallery_placed=241\n"));
    assert(strstr(contents, "flora.gallery_trees=6\n"));
    assert(strstr(contents, "flora.gallery_ground=7\n"));
    assert(strstr(contents, "weather.tornado_active=true\n"));
    assert(strstr(contents, "weather.tornado_phase=mature\n"));
    assert(strstr(contents, "weather.tornado_intensity=0.880000\n"));
    assert(strstr(contents,
                  "weather.tornado_block_damage_events=7\n"));
    assert(strstr(contents, "environment.seabed_y=18\n"));
    assert(strstr(contents, "environment.water_column_depth=62\n"));
    assert(strstr(contents, "environment.bathymetry_zone=trench\n"));
    assert(strstr(contents, "environment.seabed_material=rock\n"));
    assert(strstr(contents, "fluid.local_volume=127\n"));
    assert(strstr(contents, "fluid.local_flow=1.000000,-0.500000,0.250000\n"));
    assert(strstr(contents, "fluid.loaded_volume=123456\n"));
    assert(strstr(contents, "fluid.queue_overflows=2\n"));
    assert(strstr(contents, "render.screen=1280,720\n"));
    assert(strstr(contents, "render.performance_mode=true\n"));
    assert(strstr(contents, "ui.debug_hud_visible=true\n"));
    assert(strstr(contents, "streaming.active_chunks=81\n"));
    assert(strstr(contents, "streaming.surface_chunk=-181,1\n"));
    assert(strstr(contents, "streaming.water_neighbor_loaded_mask=0xF\n"));
    assert(strstr(contents, "streaming.water_triangle_count=972\n"));
    assert(strstr(contents, "streaming.water_section_triangle_count=144\n"));
    assert(strstr(contents, "streaming.water_debug_enabled=true\n"));
    assert(strstr(contents, "streaming.water_debug_through=true\n"));
    assert(strstr(contents, "streaming.water_visible_section_count=12\n"));
    assert(strstr(contents, "streaming.water_draw_item_count=12\n"));
    assert(strstr(contents, "streaming.water_draw_triangle_count=3456\n"));
    assert(strstr(contents, "streaming.water_has_nearest=true\n"));
    assert(strstr(contents, "streaming.water_nearest_chunk=-181,1\n"));
    assert(strstr(contents, "streaming.water_nearest_section_y=4\n"));
    assert(strstr(contents, "streaming.mesh_completed=456\n"));
    assert(strstr(contents, "coverage.cube.observation_sequence=1234\n"));
    assert(strstr(contents, "coverage.cube.admitted=625\n"));
    assert(strstr(contents, "coverage.cube.target_lod_ready=625\n"));
    assert(strstr(contents, "render.coverage.observation_sequence=1234\n"));
    assert(strstr(contents, "render.coverage.main_visible_sections=6\n"));
    assert(strstr(contents, "render.coverage.main_drawn_sections=5\n"));
    assert(strstr(contents, "render.coverage.main_solid_triangles=400\n"));
    assert(strstr(contents, "render.coverage.shadow_solid_triangles=300\n"));
    assert(strstr(contents, "evolution.organism_id=71\n"));
    assert(strstr(contents, "evolution.scan_locked=true\n"));
    assert(strstr(contents, "evolution.atlas_open=true\n"));
    assert(strstr(contents, "evolution.child_count=2\n"));
    assert(strstr(contents, "evolution.catalog_species_count=5\n"));
    assert(strstr(contents, "evolution.locomotion=flight\n"));
    assert(strstr(contents, "evolution.bootstrap_complete=true\n"));

    assert(unlink(shot.reportPath) == 0 && unlink(shot.imagePath) == 0);
    info.timing.prepareMs = 0.0;
    shot.image = GenImageColor(2, 2, BLUE);
    assert(ScreenshotFreezeReport(&shot, timestamp, &info));
    assert(ScreenshotFinishFrame(&shot) == SCREENSHOT_RESULT_OK);
    assert(ReadFile(shot.reportPath, contents, sizeof(contents)) > 0);
    assert(!strstr(contents, "capture.prepare_ms="));
    assert(strstr(contents, "capture.render_ms=15.500000\n"));

    assert(unlink(shot.reportPath) == 0 && unlink(shot.imagePath) == 0);
    rmdir(directory);
}

static void TestDebugReportFailure(void)
{
    PendingScreenshot shot = { .image = GenImageColor(2, 2, WHITE) };
    snprintf(shot.imagePath, sizeof(shot.imagePath),
             "/tmp/voxelcraft_screenshot_report_file_%ld.png", (long)getpid());
    ScreenshotDebugInfo info = { 0 };
    assert(ScreenshotFreezeReport(&shot, time(NULL), &info));
    FILE *file = fopen(shot.reportPath, "wbx");
    assert(file);
    fputs("original", file);
    fclose(file);
    assert(ScreenshotFinishFrame(&shot) == SCREENSHOT_RESULT_REPORT_WRITE_FAILED);
    assert(!shot.image.data && !shot.fields && !shot.fieldsSize);
    char original[16];
    assert(ReadFile(shot.reportPath, original, sizeof(original)) == 8);
    assert(strcmp(original, "original") == 0);
    assert(unlink(shot.reportPath) == 0);
    shot.image = GenImageColor(2, 2, BLACK);
    assert(ScreenshotFreezeReport(&shot, time(NULL), &info));
    assert(ScreenshotFinishFrame(&shot) == SCREENSHOT_RESULT_WRITE_FAILED);
    assert(!shot.image.data && !shot.fields && !shot.fieldsSize);
    assert(!FileExists(shot.reportPath));
    assert(unlink(shot.imagePath) == 0);
}

static void TestDirectoryFailure(void)
{
    char filePath[160];
    snprintf(filePath, sizeof(filePath),
             "/tmp/voxelcraft_screenshot_file_%ld", (long)getpid());
    FILE *file = fopen(filePath, "wb");
    assert(file);
    fclose(file);

    char path[512];
    assert(ScreenshotNextPath(filePath, time(NULL), path, sizeof(path)) ==
           SCREENSHOT_RESULT_DIRECTORY_FAILED);
    unlink(filePath);
}

static void TestResultMessages(void)
{
    assert(strstr(ScreenshotResultMessage(SCREENSHOT_RESULT_OK), "saved"));
    assert(strstr(ScreenshotResultMessage(SCREENSHOT_RESULT_DIRECTORY_FAILED),
                  "directory"));
    assert(strstr(ScreenshotResultMessage(SCREENSHOT_RESULT_WRITE_FAILED),
                  "written"));
    assert(strstr(ScreenshotResultMessage(
                      SCREENSHOT_RESULT_REPORT_WRITE_FAILED),
                  "report"));
}

int main(void)
{
    TestInvalidArguments();
    TestPngWrite();
    TestDirectoryCreationAndCollisionAvoidance();
    TestDirectoryFailure();
    TestDebugReport();
    TestDebugReportFailure();
    TestResultMessages();
    puts("screenshot tests passed");
    return 0;
}
