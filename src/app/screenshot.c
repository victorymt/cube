#define _POSIX_C_SOURCE 200809L
#include "app/screenshot.h"

#include "raylib.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCREENSHOT_NAMES_PER_SECOND 1000

static ScreenshotResult ScreenshotEnsureDirectory(const char *directory)
{
    if (DirectoryExists(directory)) return SCREENSHOT_RESULT_OK;
    if (MakeDirectory(directory) != 0 || !DirectoryExists(directory)) {
        return SCREENSHOT_RESULT_DIRECTORY_FAILED;
    }
    return SCREENSHOT_RESULT_OK;
}

ScreenshotResult ScreenshotNextPath(
    const char *directory, time_t timestamp, char *path, size_t pathSize)
{
    if (!directory || directory[0] == '\0' || !path || pathSize == 0) {
        return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    }

    struct tm *local = localtime(&timestamp);
    if (!local) return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    struct tm localTime = *local;

    ScreenshotResult directoryResult = ScreenshotEnsureDirectory(directory);
    if (directoryResult != SCREENSHOT_RESULT_OK) return directoryResult;

    for (int sequence = 0; sequence < SCREENSHOT_NAMES_PER_SECOND; sequence++) {
        int length = snprintf(
            path, pathSize,
            "%s/voxelcraft_%04d%02d%02d_%02d%02d%02d_%03d.png",
            directory, localTime.tm_year + 1900, localTime.tm_mon + 1,
            localTime.tm_mday, localTime.tm_hour, localTime.tm_min,
            localTime.tm_sec, sequence);
        if (length < 0 || (size_t)length >= pathSize) {
            path[0] = '\0';
            return SCREENSHOT_RESULT_INVALID_ARGUMENT;
        }
        if (FileExists(path)) continue;

        // An orphaned report must not be overwritten by a later capture.
        memcpy(path + length - 3, "txt", 3);
        bool reportExists = FileExists(path);
        memcpy(path + length - 3, "png", 3);
        if (!reportExists) return SCREENSHOT_RESULT_OK;
    }

    path[0] = '\0';
    return SCREENSHOT_RESULT_NAME_EXHAUSTED;
}

static double ScreenshotNowMs(void)
{
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) return 0.0;
    return (double)value.tv_sec * 1000.0 + (double)value.tv_nsec / 1000000.0;
}

ScreenshotResult ScreenshotWritePng(
    const char *path, Image image, ScreenshotTiming *timing)
{
    if (!path || !*path || !timing || !IsImageValid(image) ||
        image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    }

    int size = 0;
    double started = ScreenshotNowMs();
    unsigned char *png = ExportImageToMemory(image, ".png", &size);
    timing->encodeMs = ScreenshotNowMs() - started;
    if (!png || size <= 0) {
        MemFree(png);
        return SCREENSHOT_RESULT_WRITE_FAILED;
    }

    // A successful close alone cannot rule out a short write. Only remove
    // files created here, even if another process claimed the name first.
    started = ScreenshotNowMs();
    FILE *file = fopen(path, "wbx");
    bool written = false;
    if (file) {
        written = fwrite(png, 1, (size_t)size, file) == (size_t)size;
        if (fflush(file) != 0 || ferror(file)) written = false;
        if (fclose(file) != 0) written = false;
        if (!written) remove(path);
    }
    timing->writeMs = ScreenshotNowMs() - started;
    MemFree(png);
    return written ? SCREENSHOT_RESULT_OK : SCREENSHOT_RESULT_WRITE_FAILED;
}

ScreenshotResult ScreenshotCaptureFrame(
    const char *directory, time_t timestamp, PendingScreenshot *shot,
    ScreenshotDebugInfo *info)
{
    if (!shot || !info || shot->image.data || shot->fields)
        return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    ScreenshotResult result = ScreenshotNextPath(
        directory, timestamp, shot->imagePath, sizeof(shot->imagePath));
    if (result != SCREENSHOT_RESULT_OK) return result;

    // GameWindowFlags leaves high DPI scaling off. The framebuffer dimensions
    // and raylib's vertical flip and opaque alpha match TakeScreenshot.
    double started = ScreenshotNowMs();
    shot->image = LoadImageFromScreen();
    info->timing.readbackMs = ScreenshotNowMs() - started;
    if (!IsImageValid(shot->image)) {
        UnloadImage(shot->image);
        shot->image = (Image){ 0 };
        return SCREENSHOT_RESULT_WRITE_FAILED;
    }
    // Even if the report fails, save the PNG and issue the usual partial reply.
    ScreenshotFreezeReport(shot, timestamp, info);
    return SCREENSHOT_RESULT_OK;
}

ScreenshotResult ScreenshotDebugReportPath(
    const char *imagePath, char *reportPath, size_t reportPathSize)
{
    if (!imagePath || !reportPath || reportPathSize == 0) {
        return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    }

    size_t imagePathLength = strlen(imagePath);
    if (imagePathLength < 5 || strcmp(imagePath + imagePathLength - 4, ".png") != 0 ||
        imagePathLength + 1 > reportPathSize) {
        reportPath[0] = '\0';
        return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    }

    memcpy(reportPath, imagePath, imagePathLength + 1);
    memcpy(reportPath + imagePathLength - 3, "txt", 3);
    return SCREENSHOT_RESULT_OK;
}

static const char *ScreenshotBool(bool value)
{
    return value ? "true" : "false";
}

static const char *ScreenshotText(const char *value)
{
    return value && value[0] != '\0' ? value : "unknown";
}

static const char *ScreenshotChunkDiagnosticsStatusName(
    ChunkDiagnosticsStatus status)
{
    return status == CHUNK_DIAGNOSTICS_VALID ? "valid" : "unavailable";
}

static const char *ScreenshotChunkDiagnosticsLodConsistencyName(
    ChunkDiagnosticsLodConsistency consistency)
{
    switch (consistency) {
    case CHUNK_DIAGNOSTICS_LOD_CONSISTENT: return "consistent";
    case CHUNK_DIAGNOSTICS_LOD_INCONSISTENT: return "inconsistent";
    case CHUNK_DIAGNOSTICS_LOD_NOT_CAPTURED:
    default: return "not_captured";
    }
}

static bool ScreenshotWriteChunkDiagnostics(
    FILE *file, const ChunkDiagnostics *diagnostics)
{
#define CHUNK_REPORT_LINE(...) \
    do { if (fprintf(file, __VA_ARGS__) < 0) return false; } while (0)
    if (!diagnostics) return false;
    CHUNK_REPORT_LINE("chunks.status=%s\n",
                      ScreenshotChunkDiagnosticsStatusName(
                          diagnostics->status));
    CHUNK_REPORT_LINE("chunks.capture_sequence=%" PRIu64 "\n",
                      diagnostics->captureSequence);
    CHUNK_REPORT_LINE("chunks.capture_id=%" PRIu64 "\n",
                      diagnostics->identity.captureId);
    CHUNK_REPORT_LINE("chunks.frame_id=%" PRIu64 "\n",
                      diagnostics->identity.frameId);
    CHUNK_REPORT_LINE("chunks.simulation_tick=%" PRIu64 "\n",
                      diagnostics->identity.simulationTick);
    CHUNK_REPORT_LINE("chunks.world_generation=%" PRIu64 "\n",
                      diagnostics->identity.worldGeneration);
    CHUNK_REPORT_LINE("chunks.blocked_reason=%s\n",
                      ScreenshotText(diagnostics->blockedReason));
    CHUNK_REPORT_LINE("chunks.blocked_reason_sequence=%" PRIu64 "\n",
                      diagnostics->blockedReasonSequence);
    CHUNK_REPORT_LINE("chunks.last_event_reason=%s\n",
                      ScreenshotText(diagnostics->lastEvent.reason));
    CHUNK_REPORT_LINE("chunks.last_event_sequence=%" PRIu64 "\n",
                      diagnostics->lastEvent.sequence);
    CHUNK_REPORT_LINE("chunks.last_event_time_ms=%.3f\n", diagnostics->lastEvent.timeMs);
    CHUNK_REPORT_LINE("chunks.last_event_has_location=%d\n", diagnostics->lastEvent.hasLocation);
    CHUNK_REPORT_LINE("chunks.last_event_has_section=%d\n", diagnostics->lastEvent.hasSection);
    CHUNK_REPORT_LINE("chunks.last_event_location=%d,%d,%d\n",
                      diagnostics->lastEvent.chunkX, diagnostics->lastEvent.sectionY,
                      diagnostics->lastEvent.chunkZ);
    CHUNK_REPORT_LINE("chunks.completed_generation_jobs=%d\n", diagnostics->completedGenerationJobs);
    CHUNK_REPORT_LINE("chunks.completed_mesh_jobs=%d\n", diagnostics->completedMeshJobs);
    CHUNK_REPORT_LINE("chunks.lod_consistency=%s\n",
                      ScreenshotChunkDiagnosticsLodConsistencyName(
                          diagnostics->lodConsistency));
    CHUNK_REPORT_LINE("chunks.active_chunks=%d\n", diagnostics->activeChunks);
    CHUNK_REPORT_LINE("chunks.pending_generation_jobs=%d\n",
                      diagnostics->pendingGenerationJobs);
    CHUNK_REPORT_LINE("chunks.pending_mesh_jobs=%d\n",
                      diagnostics->pendingMeshJobs);
    CHUNK_REPORT_LINE("chunks.render_distance=%d\n",
                      diagnostics->renderDistance);
    CHUNK_REPORT_LINE("chunks.focus_chunk=%d,%d\n",
                      diagnostics->focusChunkX, diagnostics->focusChunkZ);
    CHUNK_REPORT_LINE("chunks.predicted_chunk=%d,%d\n",
                      diagnostics->predictedChunkX,
                      diagnostics->predictedChunkZ);
    CHUNK_REPORT_LINE("chunks.focus_chunk_loaded=%s\n",
                      ScreenshotBool(diagnostics->focusChunkLoaded));
    CHUNK_REPORT_LINE("chunks.worker_threads=%u,%u,%u\n",
                      diagnostics->workerThreadsConfigured,
                      diagnostics->workerThreadsStarted,
                      diagnostics->workerThreadsActive);
    CHUNK_REPORT_LINE("chunks.preload_active=%s\n",
                      ScreenshotBool(diagnostics->preload.active));
    CHUNK_REPORT_LINE("chunks.preload_offset=%d,%d\n",
                      diagnostics->preload.offsetX,
                      diagnostics->preload.offsetZ);
    CHUNK_REPORT_LINE("chunks.preload_target=%d\n",
                      diagnostics->preload.targetChunks);
    CHUNK_REPORT_LINE("chunks.preload_loaded=%d\n",
                      diagnostics->preload.loadedChunks);
    CHUNK_REPORT_LINE("chunks.preload_pending_generation_jobs=%d\n",
                      diagnostics->preload.pendingGenerationJobs);
    CHUNK_REPORT_LINE("chunks.preload_pending_mesh_jobs=%d\n",
                      diagnostics->preload.pendingMeshJobs);
    CHUNK_REPORT_LINE("chunks.lod_target_changes=%" PRIu64 "\n",
                      diagnostics->lod.targetChanges);
    CHUNK_REPORT_LINE("chunks.lod_coarse_allowed=%s\n",
                      ScreenshotBool(diagnostics->lod.coarseAllowed));
    CHUNK_REPORT_LINE("chunks.generation_submitted=%" PRIu64 "\n",
                      diagnostics->streaming.generationSubmitted);
    CHUNK_REPORT_LINE("chunks.generation_completed=%" PRIu64 "\n",
                      diagnostics->streaming.generationCompleted);
    CHUNK_REPORT_LINE("chunks.generation_canceled=%" PRIu64 "\n",
                      diagnostics->streaming.generationCanceled);
    CHUNK_REPORT_LINE("chunks.mesh_submitted=%" PRIu64 "\n",
                      diagnostics->streaming.meshSubmitted);
    CHUNK_REPORT_LINE("chunks.mesh_completed=%" PRIu64 "\n",
                      diagnostics->streaming.meshCompleted);
    CHUNK_REPORT_LINE("chunks.mesh_canceled=%" PRIu64 "\n",
                      diagnostics->streaming.meshCanceled);
    CHUNK_REPORT_LINE("chunks.uploaded_meshes=%" PRIu64 "\n",
                      diagnostics->streaming.uploadedMeshes);
    CHUNK_REPORT_LINE("chunks.upload_budget_deferrals=%" PRIu64 "\n",
                      diagnostics->streaming.uploadBudgetDeferrals);
    CHUNK_REPORT_LINE("chunks.generation_queue_peak=%" PRIu64 "\n",
                      diagnostics->streaming.generationQueuePeak);
    CHUNK_REPORT_LINE("chunks.mesh_queue_peak=%" PRIu64 "\n",
                      diagnostics->streaming.meshQueuePeak);
    CHUNK_REPORT_LINE("chunks.pending_mesh_snapshot_bytes=%" PRIu64 "\n",
                      diagnostics->streaming.pendingMeshSnapshotBytes);
    CHUNK_REPORT_LINE("chunks.pending_mesh_snapshot_bytes_peak=%" PRIu64 "\n",
                      diagnostics->streaming.pendingMeshSnapshotBytesPeak);
    CHUNK_REPORT_LINE("chunks.generation_cpu_ms=%.6f\n",
                      diagnostics->streaming.generationCpuMs);
    CHUNK_REPORT_LINE("chunks.mesh_cpu_ms=%.6f\n",
                      diagnostics->streaming.meshCpuMs);
    CHUNK_REPORT_LINE("chunks.upload_cpu_ms=%.6f\n",
                      diagnostics->streaming.uploadCpuMs);
    CHUNK_REPORT_LINE("chunks.max_upload_cpu_ms=%.6f\n",
                      diagnostics->streaming.maxUploadCpuMs);
#undef CHUNK_REPORT_LINE
    return true;
}

static bool ScreenshotWriteDebugFields(
    FILE *file, const char *imagePath, time_t timestamp,
    const struct tm *localTime, const ScreenshotDebugInfo *info)
{
#define REPORT_LINE(...) do { if (fprintf(file, __VA_ARGS__) < 0) return false; } while (0)
    REPORT_LINE("format=voxelcraft-screenshot-debug\n");
    REPORT_LINE("format.version=20\n");
    REPORT_LINE("image.path=%s\n", imagePath);
    REPORT_LINE("capture.unix_time=%lld\n", (long long)timestamp);
    REPORT_LINE("capture.local_time=%04d-%02d-%02dT%02d:%02d:%02d\n",
                localTime->tm_year + 1900, localTime->tm_mon + 1,
                localTime->tm_mday, localTime->tm_hour, localTime->tm_min,
                localTime->tm_sec);
    REPORT_LINE("capture.id=%" PRIu64 "\n", info->identity.captureId);
    REPORT_LINE("capture.frame_id=%" PRIu64 "\n", info->identity.frameId);
    REPORT_LINE("capture.simulation_tick=%" PRIu64 "\n",
                info->identity.simulationTick);
    REPORT_LINE("capture.world_generation=%" PRIu64 "\n",
                info->identity.worldGeneration);
    if (info->timing.prepareMs > 0.0) {
        REPORT_LINE("capture.prepare_ms=%.6f\n", info->timing.prepareMs);
    }
    REPORT_LINE("capture.render_ms=%.6f\n", info->timing.renderMs);
    REPORT_LINE("capture.readback_ms=%.6f\n", info->timing.readbackMs);

    REPORT_LINE("world.seed=%" PRIu32 "\n", info->world.seed);
    REPORT_LINE("world.surface_id=%" PRIu32 "\n", info->world.surfaceId);
    REPORT_LINE("world.dimension=%s\n", ScreenshotText(info->world.dimension));
    REPORT_LINE("world.day_time=%.6f\n", info->world.dayTime);
    REPORT_LINE("world.daylight=%.6f\n", info->world.daylight);
    REPORT_LINE("world.day_cycle_enabled=%s\n",
                ScreenshotBool(info->world.dayCycleEnabled));

    REPORT_LINE("player.position=%.6f,%.6f,%.6f\n",
                info->player.position.x, info->player.position.y,
                info->player.position.z);
    REPORT_LINE("player.velocity=%.6f,%.6f,%.6f\n",
                info->player.velocity.x, info->player.velocity.y,
                info->player.velocity.z);
    REPORT_LINE("player.yaw_radians=%.6f\n", info->player.yaw);
    REPORT_LINE("player.pitch_radians=%.6f\n", info->player.pitch);
    REPORT_LINE("player.on_ground=%s\n", ScreenshotBool(info->player.onGround));
    REPORT_LINE("player.floating=%s\n", ScreenshotBool(info->player.floating));
    REPORT_LINE("player.driving=%s\n", ScreenshotBool(info->player.driving));
    REPORT_LINE("ship.speed=%.6f\n", info->player.flightSpeed);
    REPORT_LINE("ship.target_speed=%.6f\n", info->player.targetSpeed);
    REPORT_LINE("ship.braking_distance=%.6f\n", info->player.stoppingDistance);
    REPORT_LINE("ship.travelled=%.6f\n", info->player.travelled);
    REPORT_LINE("ship.braking=%s\n", ScreenshotBool(info->player.braking));
    REPORT_LINE("ship.contact=%s\n", ScreenshotBool(info->player.hullContact));
    REPORT_LINE("ship.waiting=%s\n", ScreenshotBool(info->player.waiting));
    REPORT_LINE("ship.contacts=%u\n", info->player.contacts);
    REPORT_LINE("ship.waits=%u\n", info->player.waits);
    REPORT_LINE("ship.fuel=%.6f\n", info->player.fuel);

    REPORT_LINE("camera.position=%.6f,%.6f,%.6f\n",
                info->camera.position.x, info->camera.position.y,
                info->camera.position.z);
    REPORT_LINE("camera.target=%.6f,%.6f,%.6f\n",
                info->camera.target.x, info->camera.target.y,
                info->camera.target.z);
    REPORT_LINE("camera.fov_y_degrees=%.6f\n", info->camera.fovY);
    REPORT_LINE("camera.photo=%s\n", ScreenshotBool(info->camera.photo));
    REPORT_LINE("camera.light=%.9g\n", info->camera.photo ? info->camera.light : 1.0f);
    REPORT_LINE("camera.fog=%.9g\n", info->camera.photo ? info->camera.fog : 0.0f);
    REPORT_LINE("camera.exposure=%.9g\n", info->camera.photo ? info->camera.exposure : 0.0f);
    REPORT_LINE("camera.third_person=%s\n",
                ScreenshotBool(info->camera.thirdPerson));
    REPORT_LINE("camera.inside_solid=%s\n",
                ScreenshotBool(info->camera.insideSolid));

    REPORT_LINE("weather.name=%s\n", ScreenshotText(info->weather.name));
    REPORT_LINE("weather.climate=%s\n",
                ScreenshotText(info->weather.climate));
    REPORT_LINE("weather.phenomenon=%s\n",
                ScreenshotText(info->weather.phenomenon));
    REPORT_LINE("weather.cloud_genus=%s\n",
                ScreenshotText(info->weather.cloudGenus));
    REPORT_LINE("weather.simulation_time=%.6f\n", info->weather.simulationTime);
    REPORT_LINE("weather.active=%s\n", ScreenshotBool(info->weather.active));
    REPORT_LINE("weather.atmosphere_density=%.6f\n",
                info->weather.atmosphereDensity);
    REPORT_LINE("weather.cloud_cover=%.6f\n", info->weather.cloudCover);
    REPORT_LINE("weather.cloud_base_height=%.6f\n", info->weather.cloudBaseHeight);
    REPORT_LINE("weather.cloud_reference_y=%.6f\n", info->weather.cloudAltitudeReference);
    REPORT_LINE("weather.cloud_thickness=%.6f\n", info->weather.cloudThickness);
    REPORT_LINE("weather.cloud_opacity=%.6f\n", info->weather.cloudOpacity);
    REPORT_LINE("weather.cloud_genera=0x%X\n",
                (unsigned)info->weather.cloudGenera);
    REPORT_LINE("weather.cloud_layer_count=%u\n",
                info->weather.cloudLayerCount);
    for (unsigned index = 0u;
         index < SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY; index++) {
        REPORT_LINE("weather.cloud_layer_%u_name=%s\n", index,
                    ScreenshotText(info->weather.cloudLayerNames[index]));
        REPORT_LINE("weather.cloud_layer_%u_coverage=%.6f\n", index,
                    info->weather.cloudLayerCoverage[index]);
        REPORT_LINE("weather.cloud_layer_%u_base_height=%.6f\n", index,
                    info->weather.cloudLayerBaseHeight[index]);
        REPORT_LINE("weather.cloud_layer_%u_thickness=%.6f\n", index,
                    info->weather.cloudLayerThickness[index]);
    }
    REPORT_LINE("weather.fog_density=%.6f\n", info->weather.fogDensity);
    REPORT_LINE("weather.visibility=%.6f\n", info->weather.visibility);
    REPORT_LINE("weather.precipitation_veil=%.6f\n",
                info->weather.precipitationVeil);
    REPORT_LINE("weather.storm_darkening=%.6f\n", info->weather.stormDarkening);
    REPORT_LINE("weather.wind_drift=%.6f\n", info->weather.windDrift);
    REPORT_LINE("weather.wind_angle_radians=%.6f\n", info->weather.windAngle);
    REPORT_LINE("weather.snow_fraction=%.6f\n", info->weather.snowFraction);
    REPORT_LINE("weather.temperature_k=%.6f\n", info->weather.temperatureK);
    REPORT_LINE("weather.temperature_anomaly_k=%.6f\n",
                info->weather.temperatureAnomalyK);
    REPORT_LINE("weather.pressure_atm=%.6f\n", info->weather.pressureAtm);
    REPORT_LINE("weather.relative_humidity=%.6f\n",
                info->weather.relativeHumidity);
    REPORT_LINE("weather.dew_point_k=%.6f\n", info->weather.dewPointK);
    REPORT_LINE("weather.wet_bulb_k=%.6f\n", info->weather.wetBulbK);
    REPORT_LINE("weather.precipitation=%.6f\n", info->weather.precipitation);
    REPORT_LINE("weather.drizzle=%.6f\n", info->weather.drizzle);
    REPORT_LINE("weather.rain=%.6f\n", info->weather.rain);
    REPORT_LINE("weather.snow=%.6f\n", info->weather.snow);
    REPORT_LINE("weather.sleet=%.6f\n", info->weather.sleet);
    REPORT_LINE("weather.freezing_rain=%.6f\n", info->weather.freezingRain);
    REPORT_LINE("weather.hail=%.6f\n", info->weather.hail);
    REPORT_LINE("weather.lightning=%.6f\n", info->weather.lightning);
    REPORT_LINE("weather.frost=%.6f\n", info->weather.frost);
    REPORT_LINE("weather.dust=%.6f\n", info->weather.dust);
    REPORT_LINE("weather.wind=%.6f\n", info->weather.wind);
    REPORT_LINE("weather.gust=%.6f\n", info->weather.gust);
    REPORT_LINE("weather.rainbow=%.6f\n", info->weather.rainbow);
    REPORT_LINE("weather.aurora=%.6f\n", info->weather.aurora);
    REPORT_LINE("weather.forced_frames=%u\n", info->weather.forcedFrames);
    REPORT_LINE("weather.forced_cloud_frames=%u\n",
                info->weather.forcedCloudFrames);
    REPORT_LINE("weather.damage_enabled=%s\n",
                ScreenshotBool(info->weather.damageEnabled));
    REPORT_LINE("weather.surface_count=%" PRIu32 "\n",
                info->weather.surfaceCount);
    REPORT_LINE("weather.active_fires=%" PRIu32 "\n",
                info->weather.activeFires);
    REPORT_LINE("weather.block_damage_events=%" PRIu32 "\n",
                info->weather.blockDamageEvents);
    REPORT_LINE("weather.fire_present=%s\n",
                ScreenshotBool(info->weather.firePresent));
    REPORT_LINE("weather.fire_phase=%s\n",
                ScreenshotText(info->weather.firePhase));
    REPORT_LINE("weather.fire_position=%.6f,%.6f,%.6f\n",
                info->weather.firePosition.x, info->weather.firePosition.y,
                info->weather.firePosition.z);
    REPORT_LINE("weather.fire_distance=%.6f\n",
                info->weather.fireDistance);
    REPORT_LINE("weather.fire_intensity=%.6f\n",
                info->weather.fireIntensity);
    REPORT_LINE("weather.fire_fuel=%.6f\n", info->weather.fireFuel);
    REPORT_LINE("weather.fire_moisture=%.6f\n",
                info->weather.fireMoisture);
    REPORT_LINE("weather.fire_heat_output=%.6f\n",
                info->weather.fireHeatOutput);
    REPORT_LINE("weather.fire_smoke_output=%.6f\n",
                info->weather.fireSmokeOutput);
    REPORT_LINE("weather.fire_local_heat=%.6f\n",
                info->weather.fireLocalHeat);
    REPORT_LINE("weather.fire_local_smoke=%.6f\n",
                info->weather.fireLocalSmoke);
    REPORT_LINE("weather.fire_plume_wind_angle_radians=%.6f\n",
                info->weather.firePlumeWindAngle);
    REPORT_LINE("weather.fire_plume_wind_drift=%.6f\n",
                info->weather.firePlumeWindDrift);
    REPORT_LINE("weather.fire_haze=%.6f\n", info->weather.fireHaze);
    REPORT_LINE("weather.fire_snapshot_count=%u\n",
                info->weather.fireSnapshotCount);
    REPORT_LINE("weather.fire_render_max_fires=%u\n",
                info->weather.fireRenderMaxFires);
    REPORT_LINE("weather.fire_render_flame_tongues=%u\n",
                info->weather.fireRenderFlameTongues);
    REPORT_LINE("weather.fire_render_smoke_puffs=%u\n",
                info->weather.fireRenderSmokePuffs);
    REPORT_LINE("weather.fire_ignitions=%" PRIu32 "\n",
                info->weather.fireIgnitions);
    REPORT_LINE("weather.fire_spread_ignitions=%" PRIu32 "\n",
                info->weather.fireSpreadIgnitions);
    REPORT_LINE("weather.fire_extinctions=%" PRIu32 "\n",
                info->weather.fireExtinctions);
    REPORT_LINE("weather.fire_suppressions=%" PRIu32 "\n",
                info->weather.fireSuppressions);
    REPORT_LINE("weather.fire_burned_blocks=%" PRIu32 "\n",
                info->weather.fireBurnedBlocks);
    REPORT_LINE("weather.fire_burn_site_count=%" PRIu32 "\n",
                info->weather.fireBurnSiteCount);
    REPORT_LINE("weather.fire_recovered_sites=%" PRIu32 "\n",
                info->weather.fireRecoveredSites);
    REPORT_LINE("weather.fire_dropped_ignitions=%" PRIu32 "\n",
                info->weather.fireDroppedIgnitions);
    REPORT_LINE("weather.fire_dropped_burn_sites=%" PRIu32 "\n",
                info->weather.fireDroppedBurnSites);
    REPORT_LINE("weather.tornado_active=%s\n",
                ScreenshotBool(info->weather.tornadoActive));
    REPORT_LINE("weather.tornado_forced=%s\n",
                ScreenshotBool(info->weather.tornadoForced));
    REPORT_LINE("weather.tornado_phase=%s\n",
                ScreenshotText(info->weather.tornadoPhase));
    REPORT_LINE("weather.tornado_center=%.6f,%.6f,%.6f\n",
                info->weather.tornadoCenter.x,
                info->weather.tornadoCenter.y,
                info->weather.tornadoCenter.z);
    REPORT_LINE("weather.tornado_distance=%.6f\n",
                info->weather.tornadoDistance);
    REPORT_LINE("weather.tornado_intensity=%.6f\n",
                info->weather.tornadoIntensity);
    REPORT_LINE("weather.tornado_radius=%.6f\n",
                info->weather.tornadoRadius);
    REPORT_LINE("weather.tornado_funnel_height=%.6f\n",
                info->weather.tornadoFunnelHeight);
    REPORT_LINE("weather.tornado_wind_mps=%.6f\n",
                info->weather.tornadoWindMps);
    REPORT_LINE("weather.tornado_condensation=%.6f\n",
                info->weather.tornadoCondensation);
    REPORT_LINE("weather.tornado_dust_loading=%.6f\n",
                info->weather.tornadoDustLoading);
    REPORT_LINE("weather.tornado_forced_frames=%u\n",
                info->weather.tornadoForcedFrames);
    REPORT_LINE("weather.tornado_block_damage_events=%" PRIu32 "\n",
                info->weather.tornadoBlockDamageEvents);
    REPORT_LINE("weather.tornado_debris_emitted=%" PRIu32 "\n",
                info->weather.tornadoDebrisEmitted);
    REPORT_LINE("weather.tornado_dust_emitted=%" PRIu32 "\n",
                info->weather.tornadoDustEmitted);
    REPORT_LINE("weather.tornado_dropped_effects=%" PRIu32 "\n",
                info->weather.tornadoDroppedEffects);

    REPORT_LINE("environment.altitude=%.6f\n", info->environment.altitude);
    REPORT_LINE("environment.atmosphere_fade=%.6f\n",
                info->environment.atmosphereFade);
    REPORT_LINE("environment.underwater_depth=%.6f\n",
                info->environment.underwaterDepth);
    REPORT_LINE("environment.water_surface_y=%.6f\n",
                info->environment.waterSurfaceY);
    REPORT_LINE("environment.seabed_y=%d\n", info->environment.seabedY);
    REPORT_LINE("environment.water_column_depth=%d\n",
                info->environment.waterColumnDepth);
    REPORT_LINE("environment.bathymetry_zone=%s\n",
                ScreenshotText(info->environment.bathymetryZone));
    REPORT_LINE("environment.seabed_material=%s\n",
                ScreenshotText(info->environment.seabedMaterial));
    REPORT_LINE("environment.underwater=%s\n",
                ScreenshotBool(info->environment.underwater));
    REPORT_LINE("environment.feet_submerged=%s\n",
                ScreenshotBool(info->environment.feetSubmerged));
    REPORT_LINE("environment.body_submerged=%s\n",
                ScreenshotBool(info->environment.bodySubmerged));
    REPORT_LINE("environment.eyes_submerged=%s\n",
                ScreenshotBool(info->environment.eyesSubmerged));
    REPORT_LINE("environment.sheltered=%s\n",
                ScreenshotBool(info->environment.sheltered));
    REPORT_LINE("environment.forest=%s\n",
                ScreenshotBool(info->environment.forest));
    REPORT_LINE("environment.near_water=%s\n",
                ScreenshotBool(info->environment.nearWater));
    REPORT_LINE("environment.ship_interior=%s\n",
                ScreenshotBool(info->environment.shipInterior));

    REPORT_LINE("fluid.local_volume=%u\n", info->fluid.volume);
    REPORT_LINE("fluid.local_surface_y=%.6f\n", info->fluid.surfaceY);
    REPORT_LINE("fluid.local_flow=%.6f,%.6f,%.6f\n",
                info->fluid.flowVelocity.x, info->fluid.flowVelocity.y,
                info->fluid.flowVelocity.z);
    REPORT_LINE("fluid.ticks=%" PRIu64 "\n", info->fluid.ticks);
    REPORT_LINE("fluid.loaded_volume=%" PRIu64 "\n",
                info->fluid.loadedVolume);
    REPORT_LINE("fluid.active_cells=%u\n", info->fluid.activeCells);
    REPORT_LINE("fluid.last_processed_cells=%u\n",
                info->fluid.lastProcessedCells);
    REPORT_LINE("fluid.edit_count=%u\n", info->fluid.editCount);
    REPORT_LINE("fluid.queue_overflows=%u\n", info->fluid.queueOverflows);

    REPORT_LINE("block.catalog_count=%u\n", info->block.catalogCount);
    REPORT_LINE("block.natural_count=%u\n", info->block.naturalCount);
    REPORT_LINE("block.stage05_count=%u\n", info->block.stage05Count);
    REPORT_LINE("block.gallery_active=%s\n",
                ScreenshotBool(info->block.galleryActive));
    REPORT_LINE("block.gallery_origin=%.6f,%.6f,%.6f\n",
                info->block.galleryOrigin.x, info->block.galleryOrigin.y,
                info->block.galleryOrigin.z);
    REPORT_LINE("block.gallery_placed=%u\n", info->block.galleryPlaced);
    REPORT_LINE("block.gallery_rows=%u\n", info->block.galleryRows);
    REPORT_LINE("block.gallery_width=%u\n", info->block.galleryWidth);

    REPORT_LINE("flora.catalog_count=%u\n", info->flora.catalogCount);
    REPORT_LINE("flora.sample_active=%s\n",
                ScreenshotBool(info->flora.sampleActive));
    REPORT_LINE("flora.sample_position=%d,%d\n",
                info->flora.sampleX, info->flora.sampleZ);
    REPORT_LINE("flora.sample_tree=%s\n",
                ScreenshotText(info->flora.sampleTree));
    REPORT_LINE("flora.sample_ground=%s\n",
                ScreenshotText(info->flora.sampleGround));
    REPORT_LINE("flora.sample_burn_stage=%s\n",
                ScreenshotText(info->flora.sampleBurnStage));
    REPORT_LINE("flora.sample_biome=%s\n",
                ScreenshotText(info->flora.sampleBiome));
    REPORT_LINE("flora.sample_substrate=%s\n",
                ScreenshotText(info->flora.sampleSubstrate));
    REPORT_LINE("flora.sample_temperature_k=%.6f\n",
                info->flora.sampleTemperatureK);
    REPORT_LINE("flora.sample_moisture=%.6f\n",
                info->flora.sampleMoisture);
    REPORT_LINE("flora.sample_usable_light=%.6f\n",
                info->flora.sampleUsableLight);
    REPORT_LINE("flora.sample_elevation=%.6f\n",
                info->flora.sampleElevation);
    REPORT_LINE("flora.sample_slope=%.6f\n", info->flora.sampleSlope);
    REPORT_LINE("flora.sample_burn_severity=%.6f\n",
                info->flora.sampleBurnSeverity);
    REPORT_LINE("flora.sample_burn_recovery=%.6f\n",
                info->flora.sampleBurnRecovery);
    REPORT_LINE("flora.gallery_active=%s\n",
                ScreenshotBool(info->flora.galleryActive));
    REPORT_LINE("flora.gallery_origin=%.6f,%.6f,%.6f\n",
                info->flora.galleryOrigin.x, info->flora.galleryOrigin.y,
                info->flora.galleryOrigin.z);
    REPORT_LINE("flora.gallery_placed=%u\n", info->flora.galleryPlaced);
    REPORT_LINE("flora.gallery_trees=%u\n", info->flora.galleryTrees);
    REPORT_LINE("flora.gallery_ground=%u\n", info->flora.galleryGround);

    REPORT_LINE("input.forward=%.6f\n", info->input.forward);
    REPORT_LINE("input.strafe=%.6f\n", info->input.strafe);
    REPORT_LINE("input.vertical=%.6f\n", info->input.vertical);
    REPORT_LINE("input.sprint=%s\n", ScreenshotBool(info->input.sprint));
    REPORT_LINE("input.remaining_frames=%u\n", info->input.remainingFrames);

    REPORT_LINE("render.graphics_quality=%s\n",
                ScreenshotText(info->render.graphicsQuality));
    REPORT_LINE("render.debug_mode=%s\n",
                ScreenshotText(info->render.debugMode));
    REPORT_LINE("render.distance_chunks=%d\n", info->render.renderDistanceChunks);
    REPORT_LINE("render.fps=%d\n", info->render.fps);
    REPORT_LINE("render.screen=%d,%d\n", info->render.screenWidth,
                info->render.screenHeight);
    REPORT_LINE("render.frame_time_ms=%.6f\n", info->render.frameTimeMs);
    REPORT_LINE("render.performance_mode=%s\n",
                ScreenshotBool(info->render.performanceMode));

    REPORT_LINE("ui.paused=%s\n", ScreenshotBool(info->ui.paused));
    REPORT_LINE("ui.album_open=%s\n", ScreenshotBool(info->ui.albumOpen));
    REPORT_LINE("ui.star_map_open=%s\n", ScreenshotBool(info->ui.starMapOpen));
    REPORT_LINE("ui.import_dialog_open=%s\n",
                ScreenshotBool(info->ui.importDialogOpen));
    REPORT_LINE("ui.cursor_released=%s\n",
                ScreenshotBool(info->ui.cursorReleased));
    REPORT_LINE("ui.help_visible=%s\n", ScreenshotBool(info->ui.helpVisible));
    REPORT_LINE("ui.debug_hud_visible=%s\n",
                ScreenshotBool(info->ui.debugHudVisible));
    REPORT_LINE("ui.landing_transition_active=%s\n",
                ScreenshotBool(info->ui.landingTransitionActive));

    REPORT_LINE("evolution.entity_selected=%s\n",
                ScreenshotBool(info->evolution.entitySelected));
    REPORT_LINE("evolution.scan_locked=%s\n",
                ScreenshotBool(info->evolution.scanLocked));
    REPORT_LINE("evolution.atlas_open=%s\n",
                ScreenshotBool(info->evolution.atlasOpen));
    REPORT_LINE("evolution.organism_id=%" PRIu32 "\n",
                info->evolution.organismId);
    REPORT_LINE("evolution.lineage_id=%" PRIu32 "\n",
                info->evolution.lineageId);
    REPORT_LINE("evolution.species_id=%" PRIu32 "\n",
                info->evolution.speciesId);
    REPORT_LINE("evolution.genome_id=%" PRIu32 "\n",
                info->evolution.genomeId);
    REPORT_LINE("evolution.generation=%" PRIu32 "\n",
                info->evolution.generation);
    REPORT_LINE("evolution.mutation_count=%" PRIu32 "\n",
                info->evolution.mutationCount);
    REPORT_LINE("evolution.module_count=%" PRIu32 "\n",
                info->evolution.moduleCount);
    REPORT_LINE("evolution.mother_id=%" PRIu32 "\n",
                info->evolution.motherId);
    REPORT_LINE("evolution.father_id=%" PRIu32 "\n",
                info->evolution.fatherId);
    REPORT_LINE("evolution.child_count=%" PRIu32 "\n",
                info->evolution.childCount);
    REPORT_LINE("evolution.catalog_species_count=%" PRIu32 "\n",
                info->evolution.catalogSpeciesCount);
    REPORT_LINE("evolution.catalog_individual_count=%" PRIu32 "\n",
                info->evolution.catalogIndividualCount);
    REPORT_LINE("evolution.sex=%s\n", ScreenshotText(info->evolution.sex));
    REPORT_LINE("evolution.locomotion=%s\n",
                ScreenshotText(info->evolution.locomotion));
    REPORT_LINE("evolution.corpse=%s\n",
                ScreenshotBool(info->evolution.corpse));
    REPORT_LINE("evolution.juvenile=%s\n",
                ScreenshotBool(info->evolution.juvenile));
    REPORT_LINE("evolution.pregnant=%s\n",
                ScreenshotBool(info->evolution.pregnant));
    REPORT_LINE("evolution.age_days=%.6f\n", info->evolution.ageDays);
    REPORT_LINE("evolution.maturity_age_days=%.6f\n",
                info->evolution.maturityAgeDays);
    REPORT_LINE("evolution.health=%.6f\n", info->evolution.health);
    REPORT_LINE("evolution.energy=%.6f\n", info->evolution.energy);
    REPORT_LINE("evolution.diet=%.6f\n", info->evolution.diet);
    REPORT_LINE("evolution.mass=%.6f\n", info->evolution.mass);
    REPORT_LINE("evolution.speed=%.6f\n", info->evolution.speed);
    REPORT_LINE("evolution.region_available=%s\n",
                ScreenshotBool(info->evolution.regionAvailable));
    REPORT_LINE("evolution.regional_lineage_count=%" PRIu32 "\n",
                info->evolution.regionalLineageCount);
    REPORT_LINE("evolution.bootstrap_generation=%" PRIu32 "\n",
                info->evolution.bootstrapGeneration);
    REPORT_LINE("evolution.bootstrap_complete=%s\n",
                ScreenshotBool(info->evolution.bootstrapComplete));
    REPORT_LINE("evolution.herbivore_density=%.6f\n",
                info->evolution.herbivoreDensity);
    REPORT_LINE("evolution.omnivore_density=%.6f\n",
                info->evolution.omnivoreDensity);
    REPORT_LINE("evolution.carnivore_density=%.6f\n",
                info->evolution.carnivoreDensity);

    if (!ScreenshotWriteChunkDiagnostics(file, &info->chunks)) return false;

    REPORT_LINE("streaming.active_chunks=%d\n", info->streaming.activeChunks);
    REPORT_LINE("streaming.active_space_chunks=%d\n",
                info->streaming.activeSpaceChunks);
    REPORT_LINE("streaming.active_nether_chunks=%d\n",
                info->streaming.activeNetherChunks);
    REPORT_LINE("streaming.active_entities=%d\n", info->streaming.activeEntities);
    REPORT_LINE("streaming.pending_generation_jobs=%d\n",
                info->streaming.pendingGenerationJobs);
    REPORT_LINE("streaming.pending_mesh_jobs=%d\n",
                info->streaming.pendingMeshJobs);
    REPORT_LINE("streaming.surface_chunk=%d,%d\n",
                info->streaming.surfaceChunkX,
                info->streaming.surfaceChunkZ);
    REPORT_LINE("streaming.surface_section_y=%d\n",
                info->streaming.surfaceSectionY);
    REPORT_LINE("streaming.surface_chunk_loaded=%s\n",
                ScreenshotBool(info->streaming.surfaceChunkLoaded));
    REPORT_LINE("streaming.surface_ready=%s\n",
                ScreenshotBool(info->streaming.surfaceReady));
    REPORT_LINE("streaming.player_missing_surface_chunks=%d\n",
                info->streaming.playerMissingSurfaceChunks);
    REPORT_LINE("streaming.water_neighbor_loaded_mask=0x%X\n",
                info->streaming.waterNeighborLoadedMask);
    REPORT_LINE("streaming.water_triangle_count=%d\n",
                info->streaming.waterTriangleCount);
    REPORT_LINE("streaming.water_section_triangle_count=%d\n",
                info->streaming.waterSectionTriangleCount);
    REPORT_LINE("streaming.water_debug_enabled=%s\n",
                ScreenshotBool(info->streaming.waterDebugEnabled));
    REPORT_LINE("streaming.water_debug_through=%s\n",
                ScreenshotBool(info->streaming.waterDebugThrough));
    REPORT_LINE("streaming.water_visible_section_count=%d\n",
                info->streaming.waterVisibleSectionCount);
    REPORT_LINE("streaming.water_draw_item_count=%d\n",
                info->streaming.waterDrawItemCount);
    REPORT_LINE("streaming.water_draw_triangle_count=%d\n",
                info->streaming.waterDrawTriangleCount);
    REPORT_LINE("streaming.water_has_nearest=%s\n",
                ScreenshotBool(info->streaming.waterHasNearest));
    REPORT_LINE("streaming.water_nearest_chunk=%d,%d\n",
                info->streaming.waterNearestChunkX,
                info->streaming.waterNearestChunkZ);
    REPORT_LINE("streaming.water_nearest_section_y=%d\n",
                info->streaming.waterNearestSectionY);
    REPORT_LINE("streaming.generation_submitted=%" PRIu64 "\n",
                info->streaming.generationSubmitted);
    REPORT_LINE("streaming.generation_completed=%" PRIu64 "\n",
                info->streaming.generationCompleted);
    REPORT_LINE("streaming.generation_canceled=%" PRIu64 "\n",
                info->streaming.generationCanceled);
    REPORT_LINE("streaming.mesh_submitted=%" PRIu64 "\n",
                info->streaming.meshSubmitted);
    REPORT_LINE("streaming.mesh_completed=%" PRIu64 "\n",
                info->streaming.meshCompleted);
    REPORT_LINE("streaming.mesh_canceled=%" PRIu64 "\n",
                info->streaming.meshCanceled);
    REPORT_LINE("streaming.mesh_snapshot_bytes=%" PRIu64 "\n",
                info->streaming.meshSnapshotBytes);
    REPORT_LINE("streaming.sync_rebuilds=%" PRIu64 "\n",
                info->streaming.syncRebuilds);
    REPORT_LINE("streaming.uploaded_meshes=%" PRIu64 "\n",
                info->streaming.uploadedMeshes);
    REPORT_LINE("streaming.upload_budget_deferrals=%" PRIu64 "\n",
                info->streaming.uploadBudgetDeferrals);
    REPORT_LINE("streaming.generation_queue_peak=%" PRIu64 "\n",
                info->streaming.generationQueuePeak);
    REPORT_LINE("streaming.mesh_queue_peak=%" PRIu64 "\n",
                info->streaming.meshQueuePeak);
    REPORT_LINE("streaming.pending_mesh_snapshot_bytes=%" PRIu64 "\n",
                info->streaming.pendingMeshSnapshotBytes);
    REPORT_LINE("streaming.pending_mesh_snapshot_bytes_peak=%" PRIu64 "\n",
                info->streaming.pendingMeshSnapshotBytesPeak);
    REPORT_LINE("streaming.generation_cpu_ms=%.6f\n",
                info->streaming.generationCpuMs);
    REPORT_LINE("streaming.mesh_cpu_ms=%.6f\n", info->streaming.meshCpuMs);
    REPORT_LINE("streaming.upload_cpu_ms=%.6f\n", info->streaming.uploadCpuMs);
    REPORT_LINE("streaming.max_upload_cpu_ms=%.6f\n",
                info->streaming.maxUploadCpuMs);
    REPORT_LINE("coverage.cube.active=%s\n",
                ScreenshotBool(info->coverage.active));
    REPORT_LINE("coverage.cube.available=%s\n",
                ScreenshotBool(info->coverage.available));
    REPORT_LINE("coverage.cube.observation_sequence=%" PRIu64 "\n",
                info->coverage.evidence.observationSequence);
    REPORT_LINE("coverage.cube.requested=%u\n",
                info->coverage.evidence.requested);
    REPORT_LINE("coverage.cube.admitted=%u\n",
                info->coverage.evidence.admitted);
    REPORT_LINE("coverage.cube.ready=%u\n", info->coverage.evidence.ready);
    REPORT_LINE("coverage.cube.pending=%u\n", info->coverage.evidence.pending);
    REPORT_LINE("coverage.cube.missing=%u\n", info->coverage.evidence.missing);
    REPORT_LINE("coverage.cube.submitted=%u\n", info->coverage.evidence.submitted);
    REPORT_LINE("coverage.cube.released=%u\n", info->coverage.evidence.released);
    REPORT_LINE("coverage.cube.duplicates=%u\n", info->coverage.evidence.duplicates);
    REPORT_LINE("coverage.cube.stale=%u\n", info->coverage.evidence.stale);
    REPORT_LINE("coverage.cube.target_lod_ready=%u\n",
                info->coverage.evidence.targetLodReady);
    REPORT_LINE("coverage.cube.target_lod_missing_sections=%u\n",
                info->coverage.evidence.targetLodMissingSections);
    REPORT_LINE("coverage.cube.saturated=%s\n",
                ScreenshotBool(info->coverage.evidence.saturated));
    REPORT_LINE("coverage.cube.local_terrain_ready=%s\n",
                ScreenshotBool(info->coverage.evidence.localTerrainReady));
    REPORT_LINE("coverage.cube.visual_ready=%s\n",
                ScreenshotBool(info->coverage.evidence.visualReady));
    REPORT_LINE("render.coverage.frame_sequence=%" PRIu64 "\n",
                info->coverage.render.frameSequence);
    REPORT_LINE("render.coverage.observation_sequence=%" PRIu64 "\n",
                info->coverage.render.observationSequence);
    REPORT_LINE("render.coverage.requested=%u\n",
                info->coverage.render.requested);
    REPORT_LINE("render.coverage.admitted=%u\n",
                info->coverage.render.admitted);
    REPORT_LINE("render.coverage.saturated=%s\n",
                ScreenshotBool(info->coverage.render.saturated));
    REPORT_LINE("render.coverage.target_missing_sections=%" PRIu64 "\n",
                info->coverage.render.lod.targetMissingSections);
    REPORT_LINE("render.coverage.target_exact=%" PRIu64 "\n",
                info->coverage.render.lod.targetChunks[CHUNK_LOD_EXACT]);
    REPORT_LINE("render.coverage.target_half=%" PRIu64 "\n",
                info->coverage.render.lod.targetChunks[CHUNK_LOD_HALF]);
    REPORT_LINE("render.coverage.target_quarter=%" PRIu64 "\n",
                info->coverage.render.lod.targetChunks[CHUNK_LOD_QUARTER]);
    REPORT_LINE("render.coverage.active_exact=%" PRIu64 "\n",
                info->coverage.render.lod.activeChunks[CHUNK_LOD_EXACT]);
    REPORT_LINE("render.coverage.active_half=%" PRIu64 "\n",
                info->coverage.render.lod.activeChunks[CHUNK_LOD_HALF]);
    REPORT_LINE("render.coverage.active_quarter=%" PRIu64 "\n",
                info->coverage.render.lod.activeChunks[CHUNK_LOD_QUARTER]);
    const CoastalRockView *rock = &info->coastalRock;
    REPORT_LINE("render.coastal_rock.visible=%d\n", rock->visible);
    REPORT_LINE("render.coastal_rock.previews=%d\n", rock->previews);
    REPORT_LINE("render.coastal_rock.near=%d\n", rock->nearCount);
    REPORT_LINE("render.coastal_rock.shadows=%d\n", rock->shadows);
    REPORT_LINE("render.coastal_rock.site=%d,%d,%d,%d\n", rock->nearest.face,
                rock->nearest.u, rock->nearest.v, rock->nearest.radial);
    REPORT_LINE("render.coastal_rock.center=%.4f,%.4f,%.4f\n", rock->center.x, rock->center.y, rock->center.z);
    const WindmillView *mill = &info->windmill;
    REPORT_LINE("render.windmill.visible=%d\n", mill->visible);
    REPORT_LINE("render.windmill.shadows=%d\n", mill->shadows);
    REPORT_LINE("render.windmill.site=%d,%d,%d,%d\n", mill->nearest.face,
                mill->nearest.u, mill->nearest.v, mill->nearest.radial);
    REPORT_LINE("render.windmill.hub=%.4f,%.4f,%.4f\n", mill->hub.x, mill->hub.y, mill->hub.z);
    REPORT_LINE("render.windmill.angle=%.7f\n", mill->angle);
    REPORT_LINE("render.windmill.speed=%.7f\n", mill->speed);
    REPORT_LINE("render.coverage.far_range=%" PRIu64 "\n", info->coverage.render.farRange);
    REPORT_LINE("render.coverage.far_quality=%" PRIu64 "\n", info->coverage.render.farQuality);
    REPORT_LINE("render.coverage.far_patches=%" PRIu64 "\n", info->coverage.render.farPatches);
    REPORT_LINE("render.coverage.far_built=%" PRIu64 "\n", info->coverage.render.farBuilt);
    REPORT_LINE("render.coverage.far_upload_limit=%" PRIu64 "\n", info->coverage.render.farUploadLimit);
    REPORT_LINE("render.coverage.far_upload_budget_us=%" PRIu64 "\n", info->coverage.render.farUploadBudgetUs);
    REPORT_LINE("render.coverage.far_upload_bytes=%" PRIu64 "\n", info->coverage.render.farUploadBytes);
    REPORT_LINE("render.coverage.far_tickets=%" PRIu64 "\n", info->coverage.render.farTickets);
    REPORT_LINE("render.coverage.far_resident=%" PRIu64 "\n", info->coverage.render.farResident);
    REPORT_LINE("render.coverage.far_published=%" PRIu64 "\n", info->coverage.render.farPublished);
    REPORT_LINE("render.coverage.far_cpu_tile_bytes=%" PRIu64 "\n", info->coverage.render.farCpuTileBytes);
    REPORT_LINE("render.coverage.far_gpu_vertex_bytes=%" PRIu64 "\n", info->coverage.render.farGpuVertexBytes);
    REPORT_LINE("render.coverage.far_pending=%" PRIu64 "\n", info->coverage.render.farPending);
    REPORT_LINE("render.coverage.far_faces=%" PRIu64 "\n", info->coverage.render.farFaces);
    REPORT_LINE("render.coverage.far_missing=%" PRIu64 "\n", info->coverage.render.farMissing);
    REPORT_LINE("render.coverage.far_draws=%" PRIu64 "\n", info->coverage.render.farDraws);
    REPORT_LINE("render.coverage.landscape_shadows=%" PRIu64 "\n", info->coverage.render.landscapeShadows);
    REPORT_LINE("render.coverage.landscape_pending=%" PRIu64 "\n", info->coverage.render.landscapePending);
    REPORT_LINE("render.coverage.landscape_triangles=%" PRIu64 "\n", info->coverage.render.landscapeTriangles);
    REPORT_LINE("render.coverage.landscape_monuments=%" PRIu64 "\n", info->coverage.render.landscapeMonuments);
    REPORT_LINE("render.coverage.far_water=%" PRIu64 "\n", info->coverage.render.farWater);
    REPORT_LINE("render.coverage.far_edited=%" PRIu64 "\n", info->coverage.render.farEdited);
    REPORT_LINE("render.coverage.far_cached=%" PRIu64 "\n", info->coverage.render.farCached);
    REPORT_LINE("render.coverage.live_pending=%" PRIu64 "\n", info->coverage.render.livePending);
    REPORT_LINE("render.coverage.live_requested=%" PRIu64 "\n", info->coverage.render.liveRequested);
    REPORT_LINE("render.coverage.live_local=%" PRIu64 "\n", info->coverage.render.liveLocal);
    REPORT_LINE("render.coverage.live_backup=%" PRIu64 "\n", info->coverage.render.liveBackup);
    REPORT_LINE("render.coverage.live_held=%" PRIu64 "\n", info->coverage.render.liveHeld);
    REPORT_LINE("render.coverage.live_changes=%" PRIu64 "\n", info->coverage.render.liveChanges);
    REPORT_LINE("render.coverage.live_missing=%" PRIu64 "\n", info->coverage.render.liveMissing);
    REPORT_LINE("render.coverage.live_duplicates=%" PRIu64 "\n", info->coverage.render.liveDuplicates);
    REPORT_LINE("render.coverage.monument_draws=%" PRIu64 "\n", info->coverage.render.monumentDraws);
    REPORT_LINE("render.coverage.monument_parts=%" PRIu64 "\n", info->coverage.render.monumentParts);
    REPORT_LINE("render.coverage.monument_walk=%" PRIu64 "\n", info->coverage.render.monumentWalk);
    REPORT_LINE("render.coverage.monument_shadows=%" PRIu64 "\n", info->coverage.render.monumentShadows);
    REPORT_LINE("render.coverage.monument_missing=%" PRIu64 "\n", info->coverage.render.monumentMissing);
    REPORT_LINE("render.coverage.main_admission_culled_columns=%" PRIu64 "\n",
                info->coverage.render.mainAdmissionCulledColumns);
    REPORT_LINE("render.coverage.main_distance_culled_columns=%" PRIu64 "\n",
                info->coverage.render.mainDistanceCulledColumns);
    REPORT_LINE("render.coverage.main_candidate_sections=%" PRIu64 "\n",
                info->coverage.render.mainCandidateSections);
    REPORT_LINE("render.coverage.main_frustum_culled_sections=%" PRIu64 "\n",
                info->coverage.render.mainFrustumCulledSections);
    REPORT_LINE("render.coverage.main_visible_sections=%" PRIu64 "\n",
                info->coverage.render.mainVisibleSections);
    REPORT_LINE("render.coverage.main_target_lod_missing_sections=%" PRIu64 "\n",
                info->coverage.render.mainTargetLodMissingSections);
    REPORT_LINE("render.coverage.main_drawn_sections=%" PRIu64 "\n",
                info->coverage.render.mainDrawnSections);
    REPORT_LINE("render.coverage.main_solid_draws=%" PRIu64 "\n",
                info->coverage.render.mainSolidDraws);
    REPORT_LINE("render.coverage.main_water_draws=%" PRIu64 "\n",
                info->coverage.render.mainWaterDraws);
    REPORT_LINE("render.coverage.main_flora_draws=%" PRIu64 "\n",
                info->coverage.render.mainFloraDraws);
    REPORT_LINE("render.coverage.main_solid_triangles=%" PRIu64 "\n",
                info->coverage.render.mainSolidTriangles);
    REPORT_LINE("render.coverage.main_water_triangles=%" PRIu64 "\n",
                info->coverage.render.mainWaterTriangles);
    REPORT_LINE("render.coverage.main_flora_triangles=%" PRIu64 "\n",
                info->coverage.render.mainFloraTriangles);
    REPORT_LINE("render.coverage.shadow_admission_culled_columns=%" PRIu64 "\n",
                info->coverage.render.shadowAdmissionCulledColumns);
    REPORT_LINE("render.coverage.shadow_distance_culled_columns=%" PRIu64 "\n",
                info->coverage.render.shadowDistanceCulledColumns);
    REPORT_LINE("render.coverage.shadow_candidate_sections=%" PRIu64 "\n",
                info->coverage.render.shadowCandidateSections);
    REPORT_LINE("render.coverage.shadow_frustum_culled_sections=%" PRIu64 "\n",
                info->coverage.render.shadowFrustumCulledSections);
    REPORT_LINE("render.coverage.shadow_visible_sections=%" PRIu64 "\n",
                info->coverage.render.shadowVisibleSections);
    REPORT_LINE("render.coverage.shadow_target_lod_missing_sections=%" PRIu64 "\n",
                info->coverage.render.shadowTargetLodMissingSections);
    REPORT_LINE("render.coverage.shadow_drawn_sections=%" PRIu64 "\n",
                info->coverage.render.shadowDrawnSections);
    REPORT_LINE("render.coverage.shadow_solid_draws=%" PRIu64 "\n",
                info->coverage.render.shadowSolidDraws);
    REPORT_LINE("render.coverage.shadow_water_draws=%" PRIu64 "\n",
                info->coverage.render.shadowWaterDraws);
    REPORT_LINE("render.coverage.shadow_flora_draws=%" PRIu64 "\n",
                info->coverage.render.shadowFloraDraws);
    REPORT_LINE("render.coverage.shadow_solid_triangles=%" PRIu64 "\n",
                info->coverage.render.shadowSolidTriangles);
    REPORT_LINE("render.coverage.shadow_water_triangles=%" PRIu64 "\n",
                info->coverage.render.shadowWaterTriangles);
    REPORT_LINE("render.coverage.shadow_flora_triangles=%" PRIu64 "\n",
                info->coverage.render.shadowFloraTriangles);
#undef REPORT_LINE
    return true;
}

bool ScreenshotFreezeReport(PendingScreenshot *shot, time_t timestamp,
                            const ScreenshotDebugInfo *info)
{
    if (!shot || shot->fields || !info ||
        ScreenshotDebugReportPath(shot->imagePath, shot->reportPath,
                                  sizeof(shot->reportPath)) != SCREENSHOT_RESULT_OK)
        return false;
    struct tm *local = localtime(&timestamp);
    if (!local) return false;
    struct tm localTime = *local;

    FILE *file = open_memstream(&shot->fields, &shot->fieldsSize);
    if (!file) return false;
    bool written = ScreenshotWriteDebugFields(
        file, shot->imagePath, timestamp, &localTime, info);
    if (fclose(file) != 0) written = false;
    if (!written) {
        free(shot->fields);
        shot->fields = NULL;
        shot->fieldsSize = 0;
    }
    return written;
}

static bool ScreenshotWriteDebugReport(
    const PendingScreenshot *shot, const ScreenshotTiming *timing)
{
    if (!shot->fields) return false;
    FILE *file = fopen(shot->reportPath, "wbx");
    if (!file) return false;
    bool written = fwrite(shot->fields, 1, shot->fieldsSize, file) == shot->fieldsSize &&
        fprintf(file, "capture.encode_ms=%.6f\ncapture.write_ms=%.6f\n",
                timing->encodeMs, timing->writeMs) >= 0;
    if (fflush(file) != 0 || ferror(file)) written = false;
    if (fclose(file) != 0) written = false;
    if (!written) remove(shot->reportPath);
    return written;
}

ScreenshotResult ScreenshotFinishFrame(PendingScreenshot *shot)
{
    if (!shot) return SCREENSHOT_RESULT_INVALID_ARGUMENT;
    ScreenshotTiming timing = { 0 };
    ScreenshotResult result = ScreenshotWritePng(shot->imagePath, shot->image, &timing);
    if (result == SCREENSHOT_RESULT_OK && !ScreenshotWriteDebugReport(shot, &timing))
        result = SCREENSHOT_RESULT_REPORT_WRITE_FAILED;
    UnloadImage(shot->image);
    shot->image = (Image){ 0 };
    free(shot->fields);
    shot->fields = NULL;
    shot->fieldsSize = 0;
    return result;
}

const char *ScreenshotResultMessage(ScreenshotResult result)
{
    switch (result) {
    case SCREENSHOT_RESULT_OK:
        return "Screenshot saved";
    case SCREENSHOT_RESULT_DIRECTORY_FAILED:
        return "Screenshot failed: could not create screenshots directory";
    case SCREENSHOT_RESULT_NAME_EXHAUSTED:
        return "Screenshot failed: no available filename";
    case SCREENSHOT_RESULT_WRITE_FAILED:
        return "Screenshot failed: image could not be written";
    case SCREENSHOT_RESULT_REPORT_WRITE_FAILED:
        return "Screenshot debug report could not be written";
    case SCREENSHOT_RESULT_INVALID_ARGUMENT:
    default:
        return "Screenshot failed: invalid output path";
    }
}
