#ifndef VOXELCRAFT_SCREENSHOT_H
#define VOXELCRAFT_SCREENSHOT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "core/diagnostics.h"
#include "presentation/windmill.h"
#include "presentation/coastal_landmark.h"
#include "world/chunks.h"
#include "world/surface_coverage.h"

#include "raylib.h"

#define SCREENSHOT_DIRECTORY "screenshots"
#define SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY 3

typedef enum ScreenshotResult {
    SCREENSHOT_RESULT_OK = 0,
    SCREENSHOT_RESULT_INVALID_ARGUMENT,
    SCREENSHOT_RESULT_DIRECTORY_FAILED,
    SCREENSHOT_RESULT_NAME_EXHAUSTED,
    SCREENSHOT_RESULT_WRITE_FAILED,
    SCREENSHOT_RESULT_REPORT_WRITE_FAILED
} ScreenshotResult;

typedef struct ScreenshotVector3 {
    float x;
    float y;
    float z;
} ScreenshotVector3;

typedef struct ScreenshotWorldDebugInfo {
    uint32_t seed;
    uint32_t surfaceId;
    const char *dimension;
    float dayTime;
    float daylight;
    bool dayCycleEnabled;
} ScreenshotWorldDebugInfo;

typedef struct ScreenshotPlayerDebugInfo {
    ScreenshotVector3 position;
    ScreenshotVector3 velocity;
    float yaw;
    float pitch;
    bool onGround;
    bool floating;
    bool driving;
    float flightSpeed, targetSpeed, stoppingDistance, travelled, fuel;
    bool braking, hullContact, waiting;
    unsigned contacts, waits;
} ScreenshotPlayerDebugInfo;

typedef struct ScreenshotCameraDebugInfo {
    ScreenshotVector3 position;
    ScreenshotVector3 target;
    float fovY;
    bool photo;
    float light, fog, exposure;
    bool thirdPerson;
    bool insideSolid;
} ScreenshotCameraDebugInfo;

typedef struct ScreenshotWeatherDebugInfo {
    const char *name;
    const char *climate;
    const char *phenomenon;
    const char *cloudGenus;
    double simulationTime;
    bool active;
    float atmosphereDensity;
    float cloudCover;
    float cloudBaseHeight;
    float cloudAltitudeReference;
    float cloudThickness;
    float cloudOpacity;
    uint16_t cloudGenera;
    unsigned cloudLayerCount;
    const char *cloudLayerNames[SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY];
    float cloudLayerCoverage[SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY];
    float cloudLayerBaseHeight[SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY];
    float cloudLayerThickness[SCREENSHOT_WEATHER_CLOUD_LAYER_CAPACITY];
    float fogDensity;
    float visibility;
    float precipitationVeil;
    float stormDarkening;
    float windDrift;
    float windAngle;
    float snowFraction;
    float temperatureK;
    float temperatureAnomalyK;
    float pressureAtm;
    float relativeHumidity;
    float dewPointK;
    float wetBulbK;
    float precipitation;
    float drizzle;
    float rain;
    float snow;
    float sleet;
    float freezingRain;
    float hail;
    float lightning;
    float frost;
    float dust;
    float wind;
    float gust;
    float rainbow;
    float aurora;
    unsigned forcedFrames;
    unsigned forcedCloudFrames;
    uint32_t surfaceCount;
    uint32_t activeFires;
    uint32_t blockDamageEvents;
    bool firePresent;
    const char *firePhase;
    ScreenshotVector3 firePosition;
    float fireDistance;
    float fireIntensity;
    float fireFuel;
    float fireMoisture;
    float fireHeatOutput;
    float fireSmokeOutput;
    float fireLocalHeat;
    float fireLocalSmoke;
    float firePlumeWindAngle;
    float firePlumeWindDrift;
    float fireHaze;
    unsigned fireSnapshotCount;
    unsigned fireRenderMaxFires;
    unsigned fireRenderFlameTongues;
    unsigned fireRenderSmokePuffs;
    uint32_t fireIgnitions;
    uint32_t fireSpreadIgnitions;
    uint32_t fireExtinctions;
    uint32_t fireSuppressions;
    uint32_t fireBurnedBlocks;
    uint32_t fireBurnSiteCount;
    uint32_t fireRecoveredSites;
    uint32_t fireDroppedIgnitions;
    uint32_t fireDroppedBurnSites;
    bool damageEnabled;
    const char *tornadoPhase;
    ScreenshotVector3 tornadoCenter;
    bool tornadoActive;
    bool tornadoForced;
    float tornadoDistance;
    float tornadoIntensity;
    float tornadoRadius;
    float tornadoFunnelHeight;
    float tornadoWindMps;
    float tornadoCondensation;
    float tornadoDustLoading;
    unsigned tornadoForcedFrames;
    uint32_t tornadoBlockDamageEvents;
    uint32_t tornadoDebrisEmitted;
    uint32_t tornadoDustEmitted;
    uint32_t tornadoDroppedEffects;
} ScreenshotWeatherDebugInfo;

typedef struct ScreenshotEnvironmentDebugInfo {
    float altitude;
    float atmosphereFade;
    float underwaterDepth;
    float waterSurfaceY;
    int seabedY;
    int waterColumnDepth;
    const char *bathymetryZone;
    const char *seabedMaterial;
    bool underwater;
    bool feetSubmerged;
    bool bodySubmerged;
    bool eyesSubmerged;
    bool sheltered;
    bool forest;
    bool nearWater;
    bool shipInterior;
} ScreenshotEnvironmentDebugInfo;

typedef struct ScreenshotFluidDebugInfo {
    unsigned volume;
    float surfaceY;
    ScreenshotVector3 flowVelocity;
    uint64_t ticks;
    uint64_t loadedVolume;
    unsigned activeCells;
    unsigned lastProcessedCells;
    unsigned editCount;
    unsigned queueOverflows;
} ScreenshotFluidDebugInfo;

typedef struct ScreenshotBlockDebugInfo {
    unsigned catalogCount;
    unsigned naturalCount;
    unsigned stage05Count;
    bool galleryActive;
    ScreenshotVector3 galleryOrigin;
    unsigned galleryPlaced;
    unsigned galleryRows;
    unsigned galleryWidth;
} ScreenshotBlockDebugInfo;

typedef struct ScreenshotFloraDebugInfo {
    unsigned catalogCount;
    bool sampleActive;
    int sampleX;
    int sampleZ;
    const char *sampleTree;
    const char *sampleGround;
    const char *sampleBurnStage;
    const char *sampleBiome;
    const char *sampleSubstrate;
    float sampleTemperatureK;
    float sampleMoisture;
    float sampleUsableLight;
    float sampleElevation;
    float sampleSlope;
    float sampleBurnSeverity;
    float sampleBurnRecovery;
    bool galleryActive;
    ScreenshotVector3 galleryOrigin;
    unsigned galleryPlaced;
    unsigned galleryTrees;
    unsigned galleryGround;
} ScreenshotFloraDebugInfo;

typedef struct ScreenshotInputDebugInfo {
    float forward;
    float strafe;
    float vertical;
    bool sprint;
    unsigned remainingFrames;
} ScreenshotInputDebugInfo;

typedef struct ScreenshotRenderDebugInfo {
    const char *graphicsQuality;
    const char *debugMode;
    int renderDistanceChunks;
    int fps;
    int screenWidth;
    int screenHeight;
    float frameTimeMs;
    bool performanceMode;
} ScreenshotRenderDebugInfo;

typedef struct ScreenshotUiDebugInfo {
    bool paused;
    bool albumOpen;
    bool starMapOpen;
    bool importDialogOpen;
    bool cursorReleased;
    bool helpVisible;
    bool debugHudVisible;
    bool landingTransitionActive;
} ScreenshotUiDebugInfo;

typedef DiagnosticsCaptureIdentity ScreenshotCaptureIdentity;

typedef struct ScreenshotStreamingDebugInfo {
    int activeChunks;
    int activeSpaceChunks;
    int activeNetherChunks;
    int activeEntities;
    int pendingGenerationJobs;
    int pendingMeshJobs;
    int surfaceChunkX;
    int surfaceChunkZ;
    int surfaceSectionY;
    bool surfaceChunkLoaded;
    bool surfaceReady;
    int playerMissingSurfaceChunks;
    unsigned int waterNeighborLoadedMask;
    int waterTriangleCount;
    int waterSectionTriangleCount;
    bool waterDebugEnabled;
    bool waterDebugThrough;
    int waterVisibleSectionCount;
    int waterDrawItemCount;
    int waterDrawTriangleCount;
    bool waterHasNearest;
    int waterNearestChunkX;
    int waterNearestChunkZ;
    int waterNearestSectionY;
    uint64_t generationSubmitted;
    uint64_t generationCompleted;
    uint64_t generationCanceled;
    uint64_t meshSubmitted;
    uint64_t meshCompleted;
    uint64_t meshCanceled;
    uint64_t meshSnapshotBytes;
    uint64_t syncRebuilds;
    uint64_t uploadedMeshes;
    uint64_t uploadBudgetDeferrals;
    uint64_t generationQueuePeak;
    uint64_t meshQueuePeak;
    uint64_t pendingMeshSnapshotBytes;
    uint64_t pendingMeshSnapshotBytesPeak;
    double generationCpuMs;
    double meshCpuMs;
    double uploadCpuMs;
    double maxUploadCpuMs;
} ScreenshotStreamingDebugInfo;

typedef struct ScreenshotEvolutionDebugInfo {
    bool entitySelected;
    bool scanLocked;
    bool atlasOpen;
    bool corpse;
    bool juvenile;
    bool pregnant;
    bool regionAvailable;
    bool bootstrapComplete;
    uint32_t organismId;
    uint32_t lineageId;
    uint32_t speciesId;
    uint32_t genomeId;
    uint32_t generation;
    uint32_t mutationCount;
    uint32_t moduleCount;
    uint32_t motherId;
    uint32_t fatherId;
    uint32_t childCount;
    uint32_t catalogSpeciesCount;
    uint32_t catalogIndividualCount;
    uint32_t regionalLineageCount;
    uint32_t bootstrapGeneration;
    const char *sex;
    const char *locomotion;
    float ageDays;
    float maturityAgeDays;
    float health;
    float energy;
    float diet;
    float mass;
    float speed;
    float herbivoreDensity;
    float omnivoreDensity;
    float carnivoreDensity;
} ScreenshotEvolutionDebugInfo;

typedef struct ScreenshotCoverageDebugInfo {
    bool active;
    bool available;
    SurfaceCoverageEvidence evidence;
    ChunkRenderCoverageStats render;
} ScreenshotCoverageDebugInfo;

typedef struct ScreenshotTiming {
    double prepareMs;
    double renderMs;
    double readbackMs;
    double encodeMs;
    double writeMs;
} ScreenshotTiming;

typedef struct ScreenshotDebugInfo {
    ScreenshotCaptureIdentity identity;
    ScreenshotTiming timing;
    ChunkDiagnostics chunks;
    ScreenshotWorldDebugInfo world;
    ScreenshotPlayerDebugInfo player;
    ScreenshotCameraDebugInfo camera;
    ScreenshotWeatherDebugInfo weather;
    ScreenshotEnvironmentDebugInfo environment;
    ScreenshotFluidDebugInfo fluid;
    ScreenshotBlockDebugInfo block;
    ScreenshotFloraDebugInfo flora;
    ScreenshotInputDebugInfo input;
    ScreenshotRenderDebugInfo render;
    ScreenshotUiDebugInfo ui;
    ScreenshotStreamingDebugInfo streaming;
    ScreenshotEvolutionDebugInfo evolution;
    WindmillView windmill;
    CoastalRockView coastalRock;
    ScreenshotCoverageDebugInfo coverage;
} ScreenshotDebugInfo;

// Owns one framebuffer readback and the fields serialized at the same frame.
typedef struct PendingScreenshot {
    char imagePath[512];
    char reportPath[512];
    Image image;
    char *fields;
    size_t fieldsSize;
} PendingScreenshot;

ScreenshotResult ScreenshotNextPath(
    const char *directory, time_t timestamp, char *path, size_t pathSize);
// CPU-only stage. The caller owns the RGBA8 image and supplies a new path.
ScreenshotResult ScreenshotWritePng(
    const char *path, Image image, ScreenshotTiming *timing);
ScreenshotResult ScreenshotCaptureFrame(
    const char *directory, time_t timestamp, PendingScreenshot *shot,
    ScreenshotDebugInfo *info);
ScreenshotResult ScreenshotDebugReportPath(
    const char *imagePath, char *reportPath, size_t reportPathSize);
// Freeze any borrowed strings before returning from the capture frame.
bool ScreenshotFreezeReport(PendingScreenshot *shot, time_t timestamp,
                            const ScreenshotDebugInfo *info);
// Consumes the pixels and fields on every outcome. Keeps both paths for replies.
ScreenshotResult ScreenshotFinishFrame(PendingScreenshot *shot);
const char *ScreenshotResultMessage(ScreenshotResult result);

#endif
