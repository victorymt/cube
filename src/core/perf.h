#ifndef VOXELCRAFT_PERF_H
#define VOXELCRAFT_PERF_H

#include "core/config.h"
#include "core/perf_metrics.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum PerfDrawKind {
    PERF_DRAW_SOLID = 0,
    PERF_DRAW_WATER,
    PERF_DRAW_FLORA,
    PERF_DRAW_SPACE,
    PERF_DRAW_NETHER,
    PERF_DRAW_CLOUD,
    PERF_DRAW_FIRE,
    PERF_DRAW_KIND_COUNT
} PerfDrawKind;

/* Consecutive intervals from the existing update marker to PerfEndFrame. */
typedef enum PerfDrawStage {
    PERF_STAGE_BACKGROUND,
    PERF_STAGE_WORLD_PREPARE,
    PERF_STAGE_SHADOW,
    PERF_STAGE_WORLD_MAIN,
    PERF_STAGE_SCENE_AND_UI,
    PERF_STAGE_END_DRAWING,
    PERF_STAGE_CAPTURE_AND_AUDIT,
    PERF_STAGE_RESOURCE_STATS,
    PERF_STAGE_COUNT
} PerfDrawStage;

typedef struct PerfFrameDiagnostics {
    int frame;
    int gpuFrame;
    double gpuWorldMs;
    bool gpuSupported;
    bool gpuFresh;
    uint64_t candidates;
    uint64_t frustumCulled;
    uint64_t visibleChunks;
    uint64_t drawCalls;
} PerfFrameDiagnostics;

void PerfConfigure(bool enabled, const char *reportPath, const char *baselinePath);
/* Read-only window shape, so external probes time the same frames the collector
 * measures instead of hardcoding the defaults (the test build shrinks them). */
int PerfWarmupFrames(void);
int PerfSampleFrames(void);
/* Counters and nonblocking GPU queries, without enabling the perf route. */
void PerfEnableDiagnostics(void);
PerfFrameDiagnostics PerfGetFrameDiagnostics(void);
bool PerfStartSceneSample(const char *path, uint32_t seed, int effectiveRenderDistance);
void PerfSetMetadata(uint32_t seed, int effectiveRenderDistance);
bool PerfIsEnabled(void);
int PerfFrameIndex(void);
bool PerfRouteComplete(void);
void PerfBeginFrame(void);
void PerfMarkUpdateComplete(void);
void PerfMarkDrawStageComplete(PerfDrawStage stage);
void PerfBeginGpuFrame(void);
void PerfEndGpuFrame(void);
void PerfRecordWorldCandidate(bool distanceVisible, bool frustumVisible);
void PerfRecordDrawCall(PerfDrawKind kind);
void PerfEndFrame(PerfStreamingStats streaming, PerfResourceSnapshot resources);
bool PerfReportWritten(void);
bool PerfReportPassed(void);
void PerfShutdown(void);

#endif
