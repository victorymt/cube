#ifndef VOXELCRAFT_DEBUG_CONTROL_H
#define VOXELCRAFT_DEBUG_CONTROL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/render_debug_mode.h"
#include "core/rock_experiment.h"

#define DEBUG_CONTROL_BUFFER_SIZE 2048
#define DEBUG_CONTROL_MARKER_COLOR_SIZE 16
#define DEBUG_CONTROL_MARKER_NAME_SIZE 64
#define DEBUG_CONTROL_WEATHER_NAME_SIZE 32
#define DEBUG_CONTROL_BLOCK_QUERY_SIZE 64
#define DEBUG_CONTROL_FLORA_QUERY_SIZE 64
#define DEBUG_CONTROL_FLORA_NEAR_DEFAULT_RADIUS 32u
#define DEBUG_CONTROL_FLORA_NEAR_MAX_RADIUS 256u
#define DEBUG_CONTROL_STREAM_WAIT_DEFAULT_FRAMES 300u
#define DEBUG_CONTROL_STREAM_WAIT_MAX_FRAMES 3600u

typedef enum DebugShaderAction {
    DEBUG_SHADER_EXPORT,
    DEBUG_SHADER_RELOAD,
    DEBUG_SHADER_BUILTIN
} DebugShaderAction;

typedef enum DebugControlCommand {
    DEBUG_CONTROL_COMMAND_NONE = 0,
    DEBUG_CONTROL_COMMAND_START,
    DEBUG_CONTROL_COMMAND_TERRAIN_FLAT,
    DEBUG_CONTROL_COMMAND_TERRAIN_VARIED,
    DEBUG_CONTROL_COMMAND_TERRAIN_HISTORY,
    DEBUG_CONTROL_COMMAND_WORLD_SEED,
    DEBUG_CONTROL_COMMAND_SCREENSHOT,
    DEBUG_CONTROL_COMMAND_STATUS,
    DEBUG_CONTROL_COMMAND_PAUSE,
    DEBUG_CONTROL_COMMAND_HUD_DEBUG_ON,
    DEBUG_CONTROL_COMMAND_HUD_DEBUG_OFF,
    DEBUG_CONTROL_COMMAND_HUD_HIDE,
    DEBUG_CONTROL_COMMAND_HUD_SHOW,
    DEBUG_CONTROL_COMMAND_WORLD_TOPOLOGY,
    DEBUG_CONTROL_COMMAND_WORLD_TIME,
    DEBUG_CONTROL_COMMAND_CGA_INSPECT,
    DEBUG_CONTROL_COMMAND_CGA_VISIBLE,
    DEBUG_CONTROL_COMMAND_WATER_DEBUG,
    DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH,
    DEBUG_CONTROL_COMMAND_STREAM_PROFILE,
    DEBUG_CONTROL_COMMAND_STREAM_AUDIT,
    DEBUG_CONTROL_COMMAND_STREAM_WAIT,
    DEBUG_CONTROL_COMMAND_SAVE,
    DEBUG_CONTROL_COMMAND_LOAD,
    DEBUG_CONTROL_COMMAND_UNDO,
    DEBUG_CONTROL_COMMAND_REDO,
    DEBUG_CONTROL_COMMAND_MAP,
    DEBUG_CONTROL_COMMAND_MAP_ZOOM,
    DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS,
    DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_HOME,
    DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_PLANET,
    DEBUG_CONTROL_COMMAND_SURFACE_POSE,
    DEBUG_CONTROL_COMMAND_SURFACE_ADDRESS,
    DEBUG_CONTROL_COMMAND_SURFACE_MONUMENTS,
    DEBUG_CONTROL_COMMAND_SURFACE_MONUMENT,
    DEBUG_CONTROL_COMMAND_MARKER_ADD,
    DEBUG_CONTROL_COMMAND_MARKER_LIST,
    DEBUG_CONTROL_COMMAND_MARKER_TARGET,
    DEBUG_CONTROL_COMMAND_MARKER_REMOVE,
    DEBUG_CONTROL_COMMAND_FLUID_INSPECT,
    DEBUG_CONTROL_COMMAND_FLUID_SET,
    DEBUG_CONTROL_COMMAND_FLUID_STEP,
    DEBUG_CONTROL_COMMAND_CELL_INSPECT,
    DEBUG_CONTROL_COMMAND_BLOCK_INSPECT,
    DEBUG_CONTROL_COMMAND_BLOCK_SET,
    DEBUG_CONTROL_COMMAND_BLOCK_GALLERY,
    DEBUG_CONTROL_COMMAND_FLORA_INSPECT,
    DEBUG_CONTROL_COMMAND_FLORA_SAMPLE,
    DEBUG_CONTROL_COMMAND_FLORA_GALLERY,
    DEBUG_CONTROL_COMMAND_FLORA_NEAR,
    DEBUG_CONTROL_COMMAND_WEATHER_INSPECT,
    DEBUG_CONTROL_COMMAND_WEATHER_FORCE,
    DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_FORCE,
    DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_CLEAR,
    DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_FORCE,
    DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_CLEAR,
    DEBUG_CONTROL_COMMAND_WEATHER_FIRE_IGNITE,
    DEBUG_CONTROL_COMMAND_WEATHER_FIRE_SUPPRESS,
    DEBUG_CONTROL_COMMAND_WEATHER_FIRE_CLEAR,
    DEBUG_CONTROL_COMMAND_WEATHER_CLEAR,
    DEBUG_CONTROL_COMMAND_WEATHER_DAMAGE,
    DEBUG_CONTROL_COMMAND_WEATHER_STEP,
    DEBUG_CONTROL_COMMAND_GEOLOGY_INSPECT,
    DEBUG_CONTROL_COMMAND_LANDFORM_INSPECT,
    DEBUG_CONTROL_COMMAND_LANDFORM_FIND,
    DEBUG_CONTROL_COMMAND_GEOLOGY_VENTS,
    DEBUG_CONTROL_COMMAND_GEOLOGY_FORCE,
    DEBUG_CONTROL_COMMAND_GEOLOGY_STOP,
    DEBUG_CONTROL_COMMAND_GEOLOGY_STEP,
    DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSIT,
    DEBUG_CONTROL_COMMAND_GEOLOGY_INVENTORY,
    DEBUG_CONTROL_COMMAND_GEOLOGY_ENABLED,
    DEBUG_CONTROL_COMMAND_GEOLOGY_FIND,
    DEBUG_CONTROL_COMMAND_GEOLOGY_LOCATE,
    DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSITION_TEST,
    DEBUG_CONTROL_COMMAND_GEOLOGY_MOUNTAIN,
    DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY,
    DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY_WORLD,
    DEBUG_CONTROL_COMMAND_TELEPORT,
    DEBUG_CONTROL_COMMAND_LOOK,
    DEBUG_CONTROL_COMMAND_INPUT,
    DEBUG_CONTROL_COMMAND_INPUT_MODE,
    DEBUG_CONTROL_COMMAND_FLY,
    DEBUG_CONTROL_COMMAND_MOUSE_LEFT,
    DEBUG_CONTROL_COMMAND_MOUSE_RIGHT,
    DEBUG_CONTROL_COMMAND_UI_CLICK,
    DEBUG_CONTROL_COMMAND_UI_WHEEL,
    DEBUG_CONTROL_COMMAND_UI_KEY,
    DEBUG_CONTROL_COMMAND_SHIP_BEGIN,
    DEBUG_CONTROL_COMMAND_SHIP_ENTER,
    DEBUG_CONTROL_COMMAND_SHIP_EXIT,
    DEBUG_CONTROL_COMMAND_SHIP_INPUT,
    DEBUG_CONTROL_COMMAND_SHIP_CRUISE,
    DEBUG_CONTROL_COMMAND_SHIP_BRAKE,
    DEBUG_CONTROL_COMMAND_SHIP_LOADOUT,
    DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT,
    DEBUG_CONTROL_COMMAND_SHIP_LAND,
    DEBUG_CONTROL_COMMAND_SHIP_EXHAUST,
    DEBUG_CONTROL_COMMAND_SHIP_DUST,
    DEBUG_CONTROL_COMMAND_PHOTO,
    DEBUG_CONTROL_COMMAND_VIEW,
    DEBUG_CONTROL_COMMAND_VIEW_DISTANCE,
    DEBUG_CONTROL_COMMAND_RENDER_PICK,
    DEBUG_CONTROL_COMMAND_RENDER_DEBUG,
    DEBUG_CONTROL_COMMAND_RENDER_SHADER,
    DEBUG_CONTROL_COMMAND_RENDER_FAR,
    DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY,
    DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL,
    DEBUG_CONTROL_COMMAND_RENDER_ROCK,
    DEBUG_CONTROL_COMMAND_EVOLUTION_INSPECT,
    DEBUG_CONTROL_COMMAND_EVOLUTION_FOCUS,
    DEBUG_CONTROL_COMMAND_EVOLUTION_REGION,
    DEBUG_CONTROL_COMMAND_EVOLUTION_ADVANCE,
    DEBUG_CONTROL_COMMAND_EVOLUTION_BOOTSTRAP,
    DEBUG_CONTROL_COMMAND_EVOLUTION_ATLAS,
    DEBUG_CONTROL_COMMAND_EVOLUTION_PREVIEW,
    DEBUG_CONTROL_COMMAND_EVOLUTION_POSE,
    DEBUG_CONTROL_COMMAND_EVOLUTION_SCENARIO,
    DEBUG_CONTROL_COMMAND_EVOLUTION_CATALOG,
    DEBUG_CONTROL_COMMAND_QUIT,
    DEBUG_CONTROL_COMMAND_INVALID
} DebugControlCommand;

typedef enum DebugControlReadResult {
    DEBUG_CONTROL_READ_NONE = 0,
    DEBUG_CONTROL_READ_LINE,
    DEBUG_CONTROL_READ_EOF,
    DEBUG_CONTROL_READ_ERROR
} DebugControlReadResult;

typedef enum DebugControlSurfaceStyle {
    DEBUG_CONTROL_SURFACE_TEMPERATE = 0,
    DEBUG_CONTROL_SURFACE_DESERT,
    DEBUG_CONTROL_SURFACE_ICE,
    DEBUG_CONTROL_SURFACE_LAVA,
    DEBUG_CONTROL_SURFACE_CRATER
} DebugControlSurfaceStyle;

typedef struct DebugControlTeleport {
    float x;
    float y;
    float z;
    float yaw;
    float pitch;
} DebugControlTeleport;

typedef struct DebugControlInput {
    float forward;
    float strafe;
    float vertical;
    bool sprint;
    unsigned frames;
} DebugControlInput;

typedef struct DebugControlMarker {
    float x;
    float z;
    unsigned id;
    char color[DEBUG_CONTROL_MARKER_COLOR_SIZE];
    char name[DEBUG_CONTROL_MARKER_NAME_SIZE];
} DebugControlMarker;

typedef struct DebugControl {
    bool enabled;
    bool inputClosed;
    int inputFd;
    int outputFd;
    char input[DEBUG_CONTROL_BUFFER_SIZE];
    size_t inputLength;
    DebugControlTeleport teleport;
    DebugControlInput playerInput;
    DebugControlInput shipInput;
    float shipCruise;
    bool shipLaden;
    bool shipAutopilot;
    bool shipLand;
    DebugControlMarker marker;
    int previewType;
    unsigned previewSeed;
    int previewLength, previewWidth, previewAppendages, previewSilhouette;
    int previewAction;
    float previewSpeed, previewPhase, previewTurn;
    /* Energy, hydration, fatigue, stress, food, water, shelter, storm. */
    float scenarioValues[8];
    int scenarioDanger;
    float evolutionRadius;
    float evolutionAdvanceDays;
    float shipExhaustDemand;
    int fluidX;
    int fluidY;
    int fluidZ;
    int weatherFireX;
    int weatherFireY;
    int weatherFireZ;
    int blockGalleryX;
    int blockGalleryY;
    int blockGalleryZ;
    int blockSetX;
    int blockSetY;
    int blockSetZ;
    bool cellInspectByAddress;
    int cellInspectFace;
    int cellInspectX;
    int cellInspectY;
    int cellInspectZ;
    int floraSampleX;
    int floraSampleZ;
    int floraGalleryX;
    int floraGalleryY;
    int floraGalleryZ;
    unsigned floraNearbyRadius;
    int renderPickX;
    int renderPickY;
    int farDistance, farDetail;
    int lodDelayFrames;
    RenderDebugMode renderDebugMode;
    DebugShaderAction shaderAction;
    bool subvoxelGallery, subvoxelCarve;
    int subvoxelBox[6];
    RockExperiment rock;
    int streamAuditX;
    int streamAuditY;
    int streamAuditZ;
    unsigned fluidVolume;
    unsigned fluidTicks;
    unsigned weatherFrames;
    unsigned weatherTicks;
    unsigned geologyTicks;
    float geologyIntensity;
    uint64_t geologyId;
    int geologyX, geologyY, geologyZ;
    unsigned geologyUnits, geologyMaterial; /* ash, basalt, silicic, scoria, pumice */
    char landformType[24];
    unsigned landformRadius;
    bool landformFound;
    int landformFoundX, landformFoundY, landformFoundZ;
    unsigned weatherCloudFrames;
    unsigned weatherTornadoFrames;
    int streamAuditRadius;
    unsigned streamWaitFrames;
    float lookYaw;
    float lookPitch;
    float lookAtX;
    float lookAtY;
    float lookAtZ;
    double surfacePoseLongitude;
    double surfacePoseLatitude;
    double surfacePoseRadial;
    double surfacePoseYaw;
    double surfacePosePitch;
    int surfaceAddressFace;
    int surfaceAddressU;
    int surfaceAddressV;
    double surfaceAddressAltitude;
    double surfaceAddressYaw;
    double surfaceAddressPitch;
    char monumentKind[16];
    int monumentOrdinal;
    float monumentView[6];
    float uiX;
    float uiY;
    float uiWheel;
    char uiKey[24];
    bool lookAt;
    bool lookMonument;
    bool lookRelative;
    bool fluidUsePlayerPosition;
    bool streamAuditUsePlayerPosition;
    bool waterDebugEnabled;
    bool waterDebugThrough;
    bool pauseEnabled;
    bool weatherDamageEnabled;
    bool geologyEnabled;
    unsigned depositionCase;
    bool depositionReady;
    bool manualInput;
    bool flyEnabled;
    double depositionSupplied, depositionRetained, depositionLiquid, depositionSolid;
    double depositionVolumeError, depositionEnergyError, depositionOutlet, depositionPool;
    bool geologyTerrainFound;
    bool geologyFindHistorical;
    int geologyFindFace;
    unsigned geologyFindRegion; // 0: unrestricted, 1: mountain crosses face edge, 2: polar cap
    float geologyTerrainEdgeDistance, geologyTerrainAbsLatitude;
    uint32_t geologyTerrainBody, geologyTerrainSeed;
    int geologyTerrainX, geologyTerrainY, geologyTerrainZ;
    float geologyTerrainRadius, geologyTerrainHeight, geologyCraterRadius;
    int geologyTerrainFace, geologyTerrainU, geologyTerrainV;
    unsigned historyCellSize;
    bool historyReady;
    double historySupplied, historyRemaining, historyFlank, historyFoot, historyBoundary;
    double historyVolumeError, historyEnergyError, historyRadius, historyCooling;
    bool historyWorldReady;
    unsigned historyWorldDepth;
    double historyRepresented, historyQuantizationLoss, historyRejected;
    bool thirdPerson;
    enum { DEBUG_PHOTO_ON, DEBUG_PHOTO_OFF, DEBUG_PHOTO_RESET,
           DEBUG_PHOTO_MOVE, DEBUG_PHOTO_LOOK, DEBUG_PHOTO_FOV,
           DEBUG_PHOTO_SPEED, DEBUG_PHOTO_LIGHT, DEBUG_PHOTO_FOG,
           DEBUG_PHOTO_EXPOSURE, DEBUG_PHOTO_NEUTRAL } photoAction;
    double photoArgs[3];
    unsigned viewDistance;
    float worldTime;
    unsigned cgaRadius;
    bool mapLiquidsVisible;
    int mapZoom;
    DebugControlSurfaceStyle surfaceDebugStyle;
    uint32_t surfaceDebugSeed;
    bool terrainHistoryDisabled;
    bool newWorldSeedSelected;
    uint32_t newWorldSeed;
    float weatherIntensity;
    float weatherCloudCoverage;
    float weatherTornadoIntensity;
    float weatherTornadoDistance;
    float weatherFireIntensity;
    float weatherFireRadius;
    float weatherFireSuppression;
    char weatherPhenomenon[DEBUG_CONTROL_WEATHER_NAME_SIZE];
    char weatherCloudGenus[DEBUG_CONTROL_WEATHER_NAME_SIZE];
    char blockQuery[DEBUG_CONTROL_BLOCK_QUERY_SIZE];
    char floraQuery[DEBUG_CONTROL_FLORA_QUERY_SIZE];
} DebugControl;

void DebugControlInit(DebugControl *control, bool enabled);
void DebugControlInitFds(DebugControl *control, bool enabled,
                         int inputFd, int outputFd);
DebugControlCommand DebugControlParseText(DebugControl *control,
                                           const char *text);
DebugControlReadResult DebugControlReadLine(DebugControl *control,
                                             char *line, size_t lineSize);
/* Drain buffered lines first, then sleep until a complete line or disconnect. */
DebugControlReadResult DebugControlAwaitLine(DebugControl *control,
                                             char *line, size_t lineSize);
DebugControlCommand DebugControlPoll(DebugControl *control);
bool DebugControlReply(DebugControl *control, const char *format, ...);

/* The one source of the `commands=` list in the DEBUG_CONTROL ready line. It
 * is derived from the parser itself: a group is advertised only when
 * DebugControlParseText accepts at least one verb with that prefix. Adding a
 * command therefore updates the ready line, and `make docs-probe` compares the
 * line against the fenced example in docs/debug-dsl.md. */
const char *DebugControlCommandGroups(void);
/* The group table behind the ready line. Each entry carries a representative
 * command that must parse to a real command; tests/test_debug_control.c
 * asserts that, and scripts/check-docs-truth.mjs cross-checks the table
 * against the verbs the parser actually accepts. */
size_t DebugControlCommandGroupCount(void);
const char *DebugControlCommandGroupName(size_t index);
const char *DebugControlCommandGroupProbe(size_t index);

#endif
