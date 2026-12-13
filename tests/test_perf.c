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

/* One refusal per frame is what a queue that stays full looks like from the
 * collector's side. The counters only move at a rejection branch, so growing
 * them is the honest way to reproduce a sustained queue-full window. */
static void RunQueueFullFrames(RenderResourceSnapshot resources)
{
    for (int frame = 0; frame < 8; frame++) {
        RenderResourceSnapshot frameResources = resources;
        if (frame >= 6) frameResources.workerThreadsActive = 0;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){
                         .generationQueueFullEvents = (uint64_t)(frame + 1),
                         .meshQueueFullEvents = (uint64_t)(frame + 1) },
                     frameResources);
    }
}

/* A single refusal inside the window: transient pressure, not a state. */
static void RunTransientQueueFullFrames(RenderResourceSnapshot resources)
{
    for (int frame = 0; frame < 8; frame++) {
        RenderResourceSnapshot frameResources = resources;
        if (frame >= 6) frameResources.workerThreadsActive = 0;
        uint64_t refusals = frame >= 3 ? 1u : 0u;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){ .generationQueueFullEvents = refusals,
                                           .meshQueueFullEvents = refusals },
                     frameResources);
    }
}

static void RunSyncRebuildFrames(RenderResourceSnapshot resources)
{
    for (int frame = 0; frame < 8; frame++) {
        RenderResourceSnapshot frameResources = resources;
        if (frame >= 6) frameResources.workerThreadsActive = 0;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){ .syncRebuilds = (uint64_t)(frame + 1) },
                     frameResources);
    }
}

/* Refusals and synchronous fallbacks that happen only during warmup must not
 * fail a healthy sampling window: the budgets are window-shaped, exactly like
 * the `sample_*` fields. */
static void RunWarmupOnlyUnhealthyFrames(RenderResourceSnapshot resources)
{
    for (int frame = 0; frame < 8; frame++) {
        RenderResourceSnapshot frameResources = resources;
        if (frame >= 6) frameResources.workerThreadsActive = 0;
        uint64_t settled = frame < 2 ? (uint64_t)(frame + 1) : 2u;
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfEndFrame((ChunkStreamingStats){ .generationQueueFullEvents = settled,
                                           .meshQueueFullEvents = settled,
                                           .syncRebuilds = settled },
                     frameResources);
    }
}

/* V9.0 overlap scene lost GPU frames when more than four queries remained
 * unresolved. Hold all results until report drain and check the exact IDs. */
extern void PerfTestGpuQueries(void (*begin)(unsigned, unsigned), void (*end)(unsigned),
                               void (*poll)(unsigned, unsigned, int *),
                               void (*read)(unsigned, unsigned, unsigned long long *));
static unsigned issued, collected;
static void BeginQuery(unsigned target, unsigned id) { (void)target; assert(id == ++issued); }
static void EndQuery(unsigned target) { (void)target; }
static void PendingQuery(unsigned id, unsigned pname, int *ready)
{
    (void)pname;
    assert(id == 1 && collected == 0);
    *ready = 0;
}
static void ReadQuery(unsigned id, unsigned pname, unsigned long long *ns)
{
    (void)pname;
    assert(PerfRouteComplete() && id == ++collected);
    *ns = id*1000000ULL;
}

static void TestDelayedGpuResults(const char *report)
{
    assert(PerfStartSceneSample(report, 1, 8));
    PerfTestGpuQueries(BeginQuery, EndQuery, PendingQuery, ReadQuery);
    while (!PerfRouteComplete()) {
        PerfBeginFrame();
        PerfMarkUpdateComplete();
        PerfBeginGpuFrame();
        PerfEndGpuFrame();
        PerfEndFrame((ChunkStreamingStats){0}, TestResources(100));
    }
    assert(issued == (unsigned)(PerfWarmupFrames() + PerfSampleFrames()) && collected == issued);
    assert(FileContains(report, "gpu_samples=4\n"));
    assert(FileContains(report, "gpu_frame_mean_ms=4.500"));
    PerfShutdown();
}

int main(void)
{
    const char *report = "/tmp/voxelcraft_test_perf.keyvalue";
    TestDelayedGpuResults(report);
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
    assert(FileContains(report, "window_mode=visible"));
    assert(FileContains(report, "stability_frames=2"));
    assert(FileContains(report, "estimated_mesh_bytes_final=9000"));
    assert(FileContains(report, "worker_threads_started_peak=2"));
    assert(FileContains(report, "process_peak_rss_bytes="));
    assert(FileContains(report, "sample_generation_queue_full_events=0"));
    assert(FileContains(report, "sample_mesh_queue_full_events=0"));
    assert(FileContains(report, "sample_queue_full_longest_streak_frames=0"));
    /* A window without a refused submission passes the queue budget. */
    assert(FileContains(report, "queue_capacity_target=pass"));
    assert(FileContains(report, "sync_rebuilds=0"));
    assert(FileContains(report, "sample_sync_rebuilds=0"));
    assert(FileContains(report, "sync_rebuild_target=pass"));
    assert(FileContains(report, "generation_canceled=0"));
    assert(FileContains(report, "resource_bytes_kind=estimated_public_mesh_buffers"));
    assert(FileContains(report, "baseline_resource_target=pass"));
    assert(!FileContains(report, "slow_draw_frames="));
    PerfShutdown();

    file = fopen(baseline, "a");
    assert(file);
    fputs("window_mode=hidden\n", file);
    assert(fclose(file) == 0);
    PerfConfigure(true, report, baseline);
    RunFrames(TestResources(9000), streaming);
    assert(!PerfReportPassed());
    assert(FileContains(report, "baseline_status=window_mode_mismatch"));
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
    /* No frame marked the update boundary, so every selected tail frame is
     * dropped for a missing start: the report must say so instead of leaving
     * "frames == complete == 0" to be read as "the run was fast". */
    assert(ReportNumber(report, "slow_draw_frames") >= 1.0);
    assert(ReportNumber(report, "slow_draw_dropped_frames") ==
           ReportNumber(report, "slow_draw_frames"));
    assert(ReportNumber(report, "slow_draw_dropped_missing_start") ==
           ReportNumber(report, "slow_draw_dropped_frames"));
    assert(ReportNumber(report, "slow_draw_dropped_incomplete_stage") == 0.0);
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
    double complete = ReportNumber(report, "slow_draw_complete_frames");
    assert(tail >= 1 && tail <= 4 && tail == complete);
    /* The split must account for every dropped frame: a reader proves the
     * instrumentation did not silently break by checking that the two per-reason
     * counters add up to the dropped count, and that the dropped count is what
     * separates the selected frames from the complete ones. */
    assert(ReportNumber(report, "slow_draw_dropped_frames") == tail - complete);
    assert(ReportNumber(report, "slow_draw_dropped_missing_start") +
           ReportNumber(report, "slow_draw_dropped_incomplete_stage") ==
           ReportNumber(report, "slow_draw_dropped_frames"));
    assert(ReportNumber(report, "slow_draw_dropped_frames") == 0.0);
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
    RenderResourceSnapshot excessiveThreads = TestResources(9000);
    excessiveThreads.workerThreadsConfigured =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    excessiveThreads.workerThreadsStarted =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    excessiveThreads.workerThreadsActive =
        MAX_BACKGROUND_WORKER_THREADS + 1;
    RunFrames(excessiveThreads, (ChunkStreamingStats){ 0 });
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "worker_thread_target=fail"));
    PerfShutdown();

    /* The lifetime peaks are bounded by the fixed job arrays, so a peak above
     * capacity is not a state a real run can reach; it must not be what decides
     * the budget either. An impossible peak alone leaves the target passing. */
    PerfConfigure(true, report, NULL);
    RunFrames(TestResources(9000), (ChunkStreamingStats){
                                      .generationQueuePeak = MAX_CHUNK_GEN_JOBS,
                                      .meshQueuePeak = MAX_CHUNK_MESH_JOBS });
    assert(PerfReportWritten());
    assert(FileContains(report, "queue_capacity_target=pass"));
    PerfShutdown();

    /* Sustained refusals across the whole sampling window are the state the
     * budget exists to catch. The 8-frame run settles on frame 7, so the
     * window's delta is last(8) - warmup(2). */
    PerfConfigure(true, report, NULL);
    RunQueueFullFrames(TestResources(9000));
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "sample_generation_queue_full_events=6"));
    assert(FileContains(report, "sample_mesh_queue_full_events=6"));
    assert(FileContains(report, "sample_queue_full_longest_streak_frames=4"));
    assert(FileContains(report, "queue_capacity_target=fail"));
    PerfShutdown();

    /* One refused submission is pressure, not a state: a 600-frame sample with a
     * single refusal must not be reported as a failure. */
    PerfConfigure(true, report, NULL);
    RunTransientQueueFullFrames(TestResources(9000));
    assert(PerfReportWritten());
    assert(PerfReportPassed());
    assert(FileContains(report, "sample_generation_queue_full_events=1"));
    assert(FileContains(report, "sample_queue_full_longest_streak_frames=1"));
    assert(FileContains(report, "queue_capacity_target=pass"));
    PerfShutdown();

    /* Refusals and synchronous rebuilds that belong to warmup are not part of
     * the sample window, and the budgets follow the same window. */
    PerfConfigure(true, report, NULL);
    RunWarmupOnlyUnhealthyFrames(TestResources(9000));
    assert(PerfReportWritten());
    assert(PerfReportPassed());
    assert(FileContains(report, "sample_generation_queue_full_events=0"));
    assert(FileContains(report, "sample_mesh_queue_full_events=0"));
    assert(FileContains(report, "sample_sync_rebuilds=0"));
    assert(FileContains(report, "queue_capacity_target=pass"));
    assert(FileContains(report, "sync_rebuild_target=pass"));
    PerfShutdown();

    PerfConfigure(true, report, NULL);
    RunGrowingResourceFrames();
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "resource_stability_target=fail"));
    PerfShutdown();

    /* Synchronous fallbacks growing inside the window fail the sync budget; the
     * lifetime counter alone no longer decides it. Warmup ends on frame 1 with
     * two rebuilds, the run ends on frame 7 with eight, so the window saw six. */
    PerfConfigure(true, report, NULL);
    RunSyncRebuildFrames(TestResources(9000));
    assert(PerfReportWritten());
    assert(!PerfReportPassed());
    assert(FileContains(report, "sync_rebuild_target=fail"));
    assert(FileContains(report, "sync_rebuilds=8"));
    assert(FileContains(report, "sample_sync_rebuilds=6"));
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
