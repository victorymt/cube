#ifndef VOXELCRAFT_GAME_RUNTIME_H
#define VOXELCRAFT_GAME_RUNTIME_H

#include "core/debug_control.h"
#include "core/diagnostics.h"
#include "core/debug_dsl.h"
#include "core/debug_dsl_stdin.h"
#include "core/plugin.h"
#include "core/simulation_clock.h"
#include "gameplay/camera.h"
#include "gameplay/photo_camera.h"
#include "gameplay/camera_world.h"
#include "presentation/environment_runtime.h"
#include "app/game_settings.h"
#include "app/game_window.h"
#include "app/game_stream_audit.h"
#include "app/input_source.h"
#include "app/game_debug_trace.h"
#include "space/planet_profile.h"
#include "gameplay/player_input.h"
#include "gameplay/player_world.h"
#include "gameplay/inventory.h"
#include "gameplay/ship.h"
#include "gameplay/survey_scope.h"
#include "world/block_type.h"
#include "world/terrain_types.h"
#include "world/chunks.h"
#include "world/flora_taxa.h"
#include "app/app_types.h"
#include "gameplay/player_types.h"
#include "gameplay/ui_types.h"
#include "presentation/ui_event.h"
#include "presentation/render.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct LandingTransition {
  bool active;
  bool committed;
  bool landed;
  bool homeWorldTarget;
  float elapsed;
  float duration;
  float summaryRemaining;
  float targetGravity;
  float targetRadius;
  float startDistance;
  float targetDistance;
  float startYaw;
  float startPitch;
  float targetYaw;
  float targetPitch;
  float atmosphereDensity;
  PlanetAtmosphereType atmosphereType;
  int targetSystemAnchorX;
  int targetSystemAnchorZ;
  int targetPlanetIndex;
  Vector3 targetCenter;
  Vector3 targetVelocity;
  Vector3 outward;
  Vector3 atmosphereStart;
  Vector3 landingPosition;
  char targetName[48];
  char landingPoint[64];
  char environment[96];
  char biosphere[96];
} LandingTransition;

typedef struct GameRuntime {
  SimulationClock simulationClock;
  GameSettings settings;
  Player player;
  Camera3D camera;
  CameraManager cameras;
  PhotoCamera photo;
  bool photoActive;
  bool photoReturning;
  bool photoHelp;
  bool photoPreviousHideHud;
  CameraWorldOps cameraWorldOps;
  SurveyScope scope;
  EnvironmentPresentationRuntime environment;
  DebugControl debugControl;
  VoxelcraftPluginHost plugins;
  VoxelcraftPluginGameService pluginGameService;
  VoxelcraftPluginWorldService pluginWorldService;
  VoxelcraftPluginStreamService pluginStreamService;
  VoxelcraftPluginStreamServiceV2 pluginStreamServiceV2;
  VoxelcraftPluginHydrologyService pluginHydrologyService;
  DebugDslScript *debugDslScript;
  DebugDslExecutor *debugDslExecutor;
  DebugDslEnvironment *debugDslEnvironment;
  InputSource inputSource;
  InputEventState inputEvents;
  StartPageUiState startPageUi;
  PauseMenuUiState pauseMenuUi;
  PlayerInput scriptedPlayerInput;
  PlayerInput appliedPlayerInput;
  PlayerInput stagedPlayerInput;
  PlayerWorldOps playerWorldOps;
  /* Runtime-only authoritative rule set; world definitions may populate it,
   * but V32 does not persist it. PlayerWorldOps stores a stable pointer. */
  WorldRuleSet worldRules;
  ShipControlInput scriptedShipInput;
  BlockType hotbar[HOTBAR_SIZE];
  InventoryBrowser inventory;
  ImportDialog importDialog;
  LandingTransition landingTransition;
  GameStreamAuditState streamAudit;
  GameDebugTraceState debugTrace;
  Vector3 blockGalleryOrigin;
  Vector3 floraGalleryOrigin;

  GameScreen screen;
  TerrainMode selectedTerrain;
  uint32_t selectedSeed;
  unsigned scriptedInputFrames;
  unsigned scriptedShipInputFrames;
  uint64_t debugFrame;
  uint64_t simulationTick;
  uint64_t diagnosticsCaptureSequence;
  // Every screenshot in an on-demand stdin block shares its start time.
  // Keep the pending shot's copy even if the executor finishes before drawing.
  double debugBlockStarted;
  double debugCaptureBlockStarted;
  struct PendingScreenshot *pendingScreenshot;
  ChunkDiagnostics debugChunkDiagnostics;
  uint64_t debugChunkDiagnosticsFrame;
  bool debugChunkDiagnosticsValid;
  ChunkDiagnostics debugLodDiagnostics;
  uint64_t debugLodDiagnosticsFrame;
  bool debugLodDiagnosticsValid;
  uint64_t debugLeftPressFrame;
  uint64_t debugLeftHandleFrame;
  uint64_t debugLeftSetBlockFrame;
  uint64_t debugLeftMeshFrame;
  unsigned blockGalleryPlaced;
  unsigned floraGalleryPlaced;
  unsigned floraGalleryTreeCount;
  unsigned floraGalleryGroundCount;
  FloraTaxonId floraSampleTree;
  FloraTaxonId floraSampleGround;
  FloraDisturbanceStage floraSampleBurnStage;
  FloraHabitat floraSampleHabitat;
  Vector3 floraNearbyNearestRoot;
  Vector3 floraNearbyNearestBoundsMin;
  Vector3 floraNearbyNearestBoundsMax;
  BlockType floraNearbyNearestPrimary;
  BlockType floraNearbyNearestAccent;
  FloraStructureKind floraNearbyNearestKind;
  FloraTaxonId floraNearbyNearestTaxon;
  float floraNearbyNearestDistance;
  float floraNearbyNearestWindResponse;
  unsigned floraNearbyCount;
  Vector3 renderPickPosition;
  Vector3 renderPickNormal;
  Vector3 renderPickRayOrigin;
  Vector3 renderPickRayDirection;
  Vector3 renderPickFloraRoot;
  WorldBlockAddress renderPickAddress;
  WorldBlockAddress debugLeftAddress;
  FloraStructureKind renderPickFloraKind;
  FloraTaxonId renderPickFloraTaxon;
  float renderPickDistance;
  BlockType renderPickBlock;
  int renderPickScreenX;
  int renderPickScreenY;
  float scriptedShipInputFrameCarry;
  float playerHeatExposure;
  float playerHeatDamage;
  bool playerHeatContact;
  unsigned playerHeatSources;
  unsigned playerHeatBlockedSources;

  int selectedIndex;
  int biologyAtlasSlot;
  uint32_t evolutionLockedOrganismId;
  int screenWidth;
  int screenHeight;
  int floraSampleX;
  int floraSampleZ;
  int debugLeftTargetX;
  int debugLeftTargetY;
  int debugLeftTargetZ;
  int chunkWorkerCount;

  GameWindowMode windowMode;
  bool perfMode;
  /* A `stream profile` sample is in flight: VSync is off and the perf
   * collector is filling its window. Kept outside GameStreamAuditState
   * because GameStreamAuditStart() replaces that struct as a whole. */
  bool streamProfiling;
  bool debugControlEnabled;
  bool debugSimulate;
  bool simulationTerrainPending;
  bool manualInputEnabled;
  bool debugStdinEnabled;
  bool debugOnDemand;
  bool debugIdlePng;
  bool debugScriptEnabled;
  bool debugScriptPathInvalid;
  bool debugDslBatch;
  bool debugDslFromStdin;
  bool debugDslStartRequested;
  bool debugCommandFailed;
  bool debugStreamWaitFailed;
  bool debugTraceEnabled;
  bool debugTraceFrames;
  bool debugTracePathInvalid;
  bool perfPathInvalid;
  bool pluginDirectoryInvalid;
  bool debugResolutionInvalid;
  bool chunkWorkerCountInvalid;
  bool chunkWorkerCountOverridden;
  bool chunkWorkerReconfigurePending;
  bool blockGalleryActive;
  bool floraGalleryActive;
  bool floraSampleActive;
  bool floraNearbyActive;
  bool renderPickActive;
  bool renderPickHit;
  bool renderPickLiquid;
  bool renderPickFlora;
  bool renderPickHasAddress;
  bool showHelp;
  bool showDebug;
  bool hideHud;
  bool scannerActive;
  bool shipLocatorEnabled;
  bool showOrbitTrajectories;
  bool screenshotPending;
  bool quitRequested;
  bool cursorReleased;
  bool paused;
  bool ecologyCatchupPending;
  bool albumOpen;
  bool albumRainSuspended;
  bool wasInSpace;
  bool entitiesWorldActive;
  uint32_t entitiesWorldDimension;
  bool thirdPerson;
  bool cameraTargetLossNotified;
  bool playerInputEdgesPending;
  bool playerSimulationInputBlocked;
  bool scriptedInputFirstFrame;
  bool debugMouseLeftPressed;
  bool debugMouseRightPressed;
  bool debugLeftMeshPending;
  bool debugLeftHasAddress;
  bool autoSaveEnabled;
  bool dayCycleEnabled;
  bool evolutionScanLocked;
  bool biologyAtlasOpen;
  bool inventoryOpen;
  bool quitSaveDone;

  float autoSaveTimer;
  float dayTime;
  float debugDayTimeOverride;
  bool debugDayTimeOverrideEnabled;
  double debugSimulationEcologyMainCpuMs;
  double debugEcologyPrepareMainCpuMs;
  double debugEcologyStepMainCpuMs;
  double debugSimulationEntitiesMainCpuMs;
  unsigned debugSimulationStepCount;
  int processExitCode;
  bool processExitRequested;
  DebugDslStdinState debugDslStdin;
  char perfReportPath[512];
  char perfBaselinePath[512];
  char pluginDirectory[VOXELCRAFT_PLUGIN_MAX_PATH];
  char debugScriptPath[512];
  char debugCommandFailure[128];
  char debugStreamWaitFailure[128];
  char debugTracePath[512];
} GameRuntime;

void GameRuntimePrintHelp(void);
void GameRuntimeInit(GameRuntime *runtime, int argc, char **argv);

/* Rejects any `--option` this build does not recognise, reporting the offending
 * argument. Unknown options used to be ignored silently, so a typo or a flag
 * from a newer build changed nothing and said nothing. */
bool CommandLineOptionsValid(int argc, char **argv, const char **outUnknown);

/* Prints the reason and returns false when any parsed option was invalid.
 * `GameRun` uses this to exit 2 before touching the window. */
bool GameRuntimeOptionsValid(const GameRuntime *runtime, int argc, char **argv);
void GameRuntimeApplyPendingChunkWorkerReconfigure(GameRuntime *runtime);
DiagnosticsCaptureIdentity GameRuntimeCaptureDiagnosticsIdentity(
    GameRuntime *runtime);

#endif
