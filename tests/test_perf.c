#include "core/perf.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool FileContains(const char *path, const char *needle)
{
    FILE *file = fopen(path, "r");
    if (!file) return false;
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), file)) {
        if (strstr(line, needle)) {
            found = true;
            break;
        }
    }
    fclose(file);
    return found;
}

static RenderResourceSnapshot TestResources(uint64_t bytes)
{
    return (RenderResourceSnapshot){
        .solidModels = 2,
        .floraModels = 1,
        .transparentModels = 1,
        .meshVertices = 120,
        .meshIndices = 36,
        .estimatedMeshBytes = bytes,
        .pendingMeshSnapshotBytes = 0,
        .workerThreadsConfigured = 2,
        .workerThreadsStarted = 2,
        .workerThreadsActive = 1
    };
}

static double ReportNumber(const char *path, const char *key)
{
    FILE *file = fopen(path, "r");
    assert(file);
    char line[256];
    double value = NAN;
    while (fgets(line, sizeof(line), file)) {
        size_t length = strlen(key);
        if (strncmp(line, key, length) == 0 && line[length] == '=') {
            assert(sscanf(line + length + 1, "%lf", &value) == 1);
            break;
        }
    }
    fclose(file);
    assert(isfinite(value));
    return value;
}

static void RunFrames(RenderResourceSnapshot resources, ChunkStreamingStats streaming)
{
    for (int frame = 0; frame < 8; frame++) {
        streaming.uploadCpuMs = (double)frame * 0.25;
        RenderResourceSnapshot frameResources = resources;
        if (frame >= 6) frameResources.workerThreadsActive = 0;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfRecordWorldCandidate(true, true);
        PerfRecordWorldCandidate(false, false);
        PerfRecordDrawCall(PERF_DRAW_SOLID);
        PerfRecordDrawCall(PERF_DRAW_WATER);
        PerfEndFrame(streaming, frameResources);
    }
}

static void RunGrowingResourceFrames(void)
{
    for (int frame = 0; frame < 8; frame++) {
        RenderResourceSnapshot resources = TestResources(
            frame < 6 ? 1000u : (uint64_t)(1000 + (frame - 5) * 500));
        if (frame >= 6) resources.workerThreadsActive = 0;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){ 0 }, resources);
    }
}

int main(void)
{
    const char *report = "/tmp/voxelcraft_test_perf.keyvalue";
    const char *baseline = "/tmp/voxelcraft_test_perf_baseline.keyvalue";
    FILE *file = fopen(baseline, "w");
    assert(file != NULL);
    fputs("perf_version=3\n", file);
    fputs("cpu_frame_p95_ms=1000\n", file);
    fputs("gpu_frame_p95_ms=0\n", file);
    fputs("upload_p95_ms=1000\n", file);
    fputs("sync_rebuilds=0\n", file);
    fputs("estimated_mesh_bytes_final=10000\n", file);
    assert(fclose(file) == 0);

    PerfConfigure(true, report, baseline);
    PerfSetMetadata(12345u, 7);
    ChunkStreamingStats streaming = { .meshSnapshotBytes = 4096,
                                      .meshQueuePeak = 3,
                                      .pendingMeshSnapshotBytesPeak = 8192 };
    RunFrames(TestResources(9000), streaming);

    assert(PerfReportWritten());
    assert(PerfReportPassed());
    assert(FileContains(report, "seed=12345"));
    assert(FileContains(report, "route_frames=6"));
    assert(FileContains(report, "sample_frames=4"));
    assert(FileContains(report, "report_status=pass"));
    assert(FileContains(report, "instrumented_draw_calls=8"));
    assert(FileContains(report, "world_candidates=8"));
    assert(FileContains(report, "baseline_cpu_target=pass"));
    assert(FileContains(report, "mesh_queue_peak=3"));
    assert(FileContains(report, "perf_version=3"));
    assert(FileContains(report, "stability_frames=2"));
    assert(FileContains(report, "estimated_mesh_bytes_final=9000"));
    assert(FileContains(report, "worker_threads_started_peak=2"));
    assert(FileContains(report, "process_peak_rss_bytes="));
    assert(FileContains(report, "sample_generation_queue_full_events=0"));
    assert(FileContains(report, "generation_canceled=0"));
    assert(FileContains(report, "resource_bytes_kind=estimated_public_mesh_buffers"));
    assert(FileContains(report, "baseline_resource_target=pass"));
    assert(!FileContains(report, "slow_draw_frames="));
    PerfShutdown();

    assert(PerfStartSceneSample(report, 678u, 12));
    assert(!PerfStartSceneSample(report, 678u, 12));
    for (int frame = 0; frame < 6; frame++) {
        PerfBeginFrame();
        PerfEndFrame((ChunkStreamingStats){.generationQueueFullEvents = (uint64_t)frame,
                                          .generationSubmitted = 1}, TestResources(100));
    }
    assert(PerfReportWritten());
    assert(FileContains(report, "first_settled_frame=-1"));
    assert(FileContains(report, "sample_generation_queue_full_events=4"));
    assert(FileContains(report, "sample_queue_full_longest_streak_frames=4"));
    assert(FileContains(report, "slow_draw_complete_frames=0\n"));
    assert(!FileContains(report, "slow_draw_wall_mean_ms="));
    PerfShutdown();

    assert(PerfStartSceneSample(report, 678u, 12));
    for (int frame = 0; frame < 6; frame++) {
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        for (int stage = 0; stage < PERF_STAGE_RESOURCE_STATS; stage++)
            PerfMarkDrawStageComplete((PerfDrawStage)stage);
        PerfEndFrame((ChunkStreamingStats){ 0 }, TestResources(100));
    }
    const char *stages[] = { "background", "world_prepare", "shadow", "world_main",
                             "scene_and_ui", "end_drawing", "capture_and_audit", "resource_stats" };
    double sum = 0.0;
    for (size_t i = 0; i < sizeof(stages) / sizeof(stages[0]); i++) {
        char key[96];
        snprintf(key, sizeof(key), "slow_draw_%s_wall_mean_ms", stages[i]);
        sum += ReportNumber(report, key);
        snprintf(key, sizeof(key), "slow_draw_%s_main_cpu_mean_ms", stages[i]);
        assert(ReportNumber(report, key) >= 0.0);
    }
    double tail = ReportNumber(report, "slow_draw_frames");
    assert(tail >= 1 && tail <= 4 && tail == ReportNumber(report, "slow_draw_complete_frames"));
    /* With four samples the nearest-rank p95 is the maximum, including ties. */
    double slowMean = ReportNumber(report, "slow_draw_wall_mean_ms");
    assert(slowMean == ReportNumber(report, "cpu_draw_p95_ms"));
    assert(fabs(sum - slowMean) < 0.005);
    PerfShutdown();

    file = fopen(baseline, "w");
    assert(file != NULL);
    fputs("perf_version=2\n", file);
    fputs("cpu_frame_p95_ms=1000\n", file);
    fputs("upload_p95_ms=1000\n", file);
    fputs("estimated_mesh_bytes_final=10000\n", file);
    assert(fclose(file) == 0);
    PerfConfigure(true, report, baseline);
    RunFrames(TestResources(9000), (ChunkStreamingStats){ 0 });
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "report_status=baseline_schema_mismatch"));
    assert(FileContains(report, "baseline_status=schema_mismatch"));
    PerfShutdown();

    PerfConfigure(true, report, NULL);
    streaming = (ChunkStreamingStats){
        .generationQueuePeak = MAX_CHUNK_GEN_JOBS + 1,
        .meshQueuePeak = MAX_CHUNK_MESH_JOBS + 1
    };
    RenderResourceSnapshot excessiveThreads = TestResources(9000);
    excessiveThreads.workerThreadsConfigured =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    excessiveThreads.workerThreadsStarted =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    excessiveThreads.workerThreadsActive =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    RunFrames(excessiveThreads, streaming);
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "queue_capacity_target=fail"));
    assert(FileContains(report, "worker_thread_target=fail"));
    PerfShutdown();

    PerfConfigure(true, report, NULL);
    RunGrowingResourceFrames();
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "resource_stability_target=fail"));
    PerfShutdown();

    PerfConfigure(true, report, NULL);
    RunFrames(TestResources(9000),
              (ChunkStreamingStats){ .syncRebuilds = 1 });
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "sync_rebuild_target=fail"));
    PerfShutdown();

    PerfConfigure(true, "/tmp/voxelcraft_missing/report.keyvalue", NULL);
    for (int frame = 0; frame < 8; frame++) {
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){ 0 }, (RenderResourceSnapshot){ 0 });
    }
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    PerfShutdown();

    remove(report);
    remove(baseline);
    puts("perf collector tests passed");
    return 0;
}
