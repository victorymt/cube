#include "app/game_runtime.h"

#include "core/game_notice.h"
#include "gameplay/player.h"
#include "gameplay/camera.h"
#include "gameplay/camera_world.h"
#include "world/chunks.h"
#include "world/world_surface_snapshot.h"

#include <errno.h>
#include <stdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

#define DEBUG_RESOLUTION_MIN_WIDTH 320
#define DEBUG_RESOLUTION_MIN_HEIGHT 240
#define DEBUG_RESOLUTION_MAX_WIDTH 7680
#define DEBUG_RESOLUTION_MAX_HEIGHT 4320

static bool CommandLineHasFlag(int argc, char **argv, const char *flag) {
  for (int index = 1; index < argc; index++) {
    if (strcmp(argv[index], flag) == 0)
      return true;
  }
  return false;
}

DiagnosticsCaptureIdentity GameRuntimeCaptureDiagnosticsIdentity(
    GameRuntime *runtime)
{
  if (!runtime) return (DiagnosticsCaptureIdentity){ 0 };
  runtime->diagnosticsCaptureSequence++;
  if (runtime->diagnosticsCaptureSequence == 0u) {
    runtime->diagnosticsCaptureSequence = 1u;
  }
  return (DiagnosticsCaptureIdentity){
      .captureId = runtime->diagnosticsCaptureSequence,
      .frameId = runtime->debugFrame,
      .simulationTick = runtime->simulationTick,
      .worldGeneration = WorldCurrentGeneration()
  };
}

static bool ParsePluginDirectoryArgs(int argc, char **argv, char *path,
                                     size_t pathSize, bool *outInvalid) {
  bool enabled = false;
  bool invalid = false;
  bool seen = false;
  path[0] = '\0';
  for (int index = 1; index < argc; index++) {
    const char *value = NULL;
    if (strcmp(argv[index], "--plugin-dir") == 0) {
      if (index + 1 < argc && strncmp(argv[index + 1], "--", 2) != 0)
        value = argv[++index];
      else
        invalid = true;
    } else if (strncmp(argv[index], "--plugin-dir=", 13) == 0) {
      value = argv[index] + 13;
    } else {
      continue;
    }

    enabled = true;
    if (seen || !value || value[0] == '\0' || strlen(value) >= pathSize) {
      invalid = true;
      seen = true;
      continue;
    }
    snprintf(path, pathSize, "%s", value);
    seen = true;
  }
  if (outInvalid) *outInvalid = invalid;
  return enabled;
}

/* One path-valued perf option. Both --perf-report and --perf-baseline take a
 * non-empty path under 512 bytes, may appear once, and accept either the
 * separate (`--opt PATH`) or joined (`--opt=PATH`) form. This mirrors how
 * --debug-trace and --plugin-dir already validate, which these two did not:
 * they silently accepted a repeated flag, an empty value, or a missing one. */
static bool ParsePerfPathOption(char **argv, int argc, int *index,
                                const char *name, char *path,
                                size_t pathSize, bool *seen, bool *invalid) {
  size_t nameLength = strlen(name);
  const char *value = NULL;
  if (strcmp(argv[*index], name) == 0) {
    if (*index + 1 < argc && strncmp(argv[*index + 1], "--", 2) != 0) {
      value = argv[++(*index)];
    }
  } else if (strncmp(argv[*index], name, nameLength) == 0 &&
             argv[*index][nameLength] == '=') {
    value = argv[*index] + nameLength + 1;
  } else {
    return false;
  }
  if (*seen || !value || value[0] == '\0' || strlen(value) >= pathSize) {
    *invalid = true;
  } else {
    snprintf(path, pathSize, "%s", value);
  }
  *seen = true;
  return true;
}

static bool ParsePerfArgs(int argc, char **argv, char *reportPath,
                          size_t reportPathSize, char *baselinePath,
                          size_t baselinePathSize, bool *outInvalid) {
  bool enabled = false;
  bool invalid = false;
  bool reportSeen = false;
  bool baselineSeen = false;
  reportPath[0] = '\0';
  baselinePath[0] = '\0';
  for (int index = 1; index < argc; index++) {
    if (strcmp(argv[index], "--perf") == 0) {
      enabled = true;
    } else if (ParsePerfPathOption(argv, argc, &index, "--perf-report",
                                   reportPath, reportPathSize, &reportSeen,
                                   &invalid)) {
      enabled = true;
    } else if (ParsePerfPathOption(argv, argc, &index, "--perf-baseline",
                                   baselinePath, baselinePathSize,
                                   &baselineSeen, &invalid)) {
      enabled = true;
    }
  }
  if (outInvalid) *outInvalid = invalid;
  return enabled;
}

static bool OptionPresent(const char *arg, const char *name) {
  size_t length = strlen(name);
  return strncmp(arg, name, length) == 0 &&
         (arg[length] == '\0' || arg[length] == '=');
}

/* Reports the first invalid command-line option and returns false. Kept next to
 * the parsers rather than in game.c: the messages describe those parsers, and
 * game.c is under a 1500-line hotspot limit. */
bool GameRuntimeOptionsValid(const GameRuntime *runtime, int argc, char **argv) {
  if (!runtime) return false;
  if (runtime->windowMode == GAME_WINDOW_INVALID) {
    fprintf(stderr, "Choose --debug-hidden or --debug-visible once, without a value.\n");
    return false;
  }
  bool demandSeen = false, simulateSeen = false, idlePngSeen = false;
  for (int i = 1; i < argc; i++) {
    if (OptionPresent(argv[i], "--debug-simulate")) {
      if (simulateSeen || strcmp(argv[i], "--debug-simulate") ||
          !runtime->debugControlEnabled || runtime->perfMode ||
          runtime->pluginDirectory[0] || runtime->pluginDirectoryInvalid ||
          runtime->windowMode != GAME_WINDOW_HIDDEN ||
          CommandLineHasFlag(argc, argv, "--debug-hidden")) {
        fprintf(stderr, "Use --debug-simulate once without a value, with "
                        "--debug-script or --debug-stdin and without "
                        "window, plugin or performance options.\n");
        return false;
      }
      simulateSeen = true;
    }
    if (runtime->debugSimulate && OptionPresent(argv[i], "--debug-resolution")) {
      fprintf(stderr, "--debug-simulate cannot set --debug-resolution.\n");
      return false;
    }
    if (OptionPresent(argv[i], "--debug-idle-png")) {
      if (idlePngSeen || strcmp(argv[i], "--debug-idle-png") ||
          (i + 1 < argc && strncmp(argv[i + 1], "--", 2)) ||
          !runtime->debugOnDemand || runtime->debugSimulate) {
        fprintf(stderr, "Use --debug-idle-png once without a value, with "
                        "--debug-on-demand in hidden mode and without --debug-simulate.\n");
        return false;
      }
      idlePngSeen = true;
    }
    if (!OptionPresent(argv[i], "--debug-on-demand")) continue;
    if (demandSeen || strcmp(argv[i], "--debug-on-demand") != 0 ||
        !runtime->debugStdinEnabled || runtime->windowMode != GAME_WINDOW_HIDDEN ||
        runtime->perfMode) {
      fprintf(stderr, "Use --debug-on-demand once without a value, with "
                      "--debug-stdin in hidden mode and without performance options.\n");
      return false;
    }
    demandSeen = true;
  }
  if (runtime->debugResolutionInvalid) {
    fprintf(stderr,
            "Invalid or repeated --debug-resolution option; expected "
            "WIDTHxHEIGHT within 320x240-7680x4320.\n");
    return false;
  }
  if (runtime->chunkWorkerCountInvalid) {
    fprintf(stderr,
            "Invalid or repeated --chunk-workers option; expected "
            "auto or an integer from 1 to %d.\n",
            MAX_CHUNK_WORKER_THREADS);
    return false;
  }
  if (runtime->debugTracePathInvalid) {
    fprintf(stderr,
            "Invalid --debug-trace option; expected an optional "
            "non-empty path shorter than 512 bytes.\n");
    return false;
  }
  if (runtime->perfPathInvalid) {
    fprintf(stderr,
            "Invalid or repeated --perf-report or --perf-baseline option; "
            "expected a non-empty path shorter than 512 bytes.\n");
    return false;
  }
  const char *unknownOption = NULL;
  if (!CommandLineOptionsValid(argc, argv, &unknownOption)) {
    fprintf(stderr,
            "Unrecognized option '%s'; run with --help for the "
            "accepted options.\n",
            unknownOption ? unknownOption : "");
    return false;
  }
  return true;
}

/* Options the game recognises. Anything else beginning with `--` is a typo or a
 * launcher passing a flag from a newer build; either way the run would silently
 * ignore it, so it is rejected instead. */
static const char *const kKnownOptions[] = {
    "--perf", "--perf-report", "--perf-baseline",
    "--debug-hidden", "--debug-visible",
    "--debug-stdin", "--debug-on-demand", "--debug-idle-png", "--debug-simulate",
    "--debug-script", "--debug-trace",
    "--debug-trace-frames", "--debug-resolution", "--plugin-dir",
    "--chunk-workers"
};

GameWindowMode GameWindowResolve(int argc, char **argv, bool automated) {
  GameWindowMode mode = automated ? GAME_WINDOW_HIDDEN : GAME_WINDOW_VISIBLE;
  bool explicitMode = false;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--debug-hidden") == 0) mode = GAME_WINDOW_HIDDEN;
    else if (strcmp(argv[i], "--debug-visible") == 0) mode = GAME_WINDOW_VISIBLE;
    else if (strncmp(argv[i], "--debug-hidden=", 15) == 0 ||
             strncmp(argv[i], "--debug-visible=", 16) == 0) return GAME_WINDOW_INVALID;
    else continue;
    if (explicitMode) return GAME_WINDOW_INVALID;
    explicitMode = true;
  }
  return mode;
}

void GameRuntimePrintHelp(void) {
  puts("Usage: voxelcraft [options]\nAccepted options:");
  puts("  --help");
  for (size_t i = 0; i < sizeof(kKnownOptions) / sizeof(*kKnownOptions); i++)
    printf("  %s\n", kKnownOptions[i]);
  puts("See docs/debug-dsl.md for arguments and examples.");
}

static bool IsKnownOption(const char *argument) {
  size_t count = sizeof(kKnownOptions) / sizeof(kKnownOptions[0]);
  for (size_t index = 0; index < count; index++) {
    if (OptionPresent(argument, kKnownOptions[index])) return true;
  }
  return false;
}

/* Returns false when an unrecognised `--option` was supplied, storing it in
 * outUnknown so the caller can name it in the error message. */
bool CommandLineOptionsValid(int argc, char **argv, const char **outUnknown) {
  if (outUnknown) *outUnknown = NULL;
  for (int index = 1; index < argc; index++) {
    if (strncmp(argv[index], "--", 2) != 0) continue;
    if (IsKnownOption(argv[index])) continue;
    if (outUnknown) *outUnknown = argv[index];
    return false;
  }
  return true;
}

static bool ParseDebugTraceArgs(int argc, char **argv, char *path,
                                size_t pathSize, bool *outInvalid) {
  bool enabled = false;
  bool invalid = false;
  path[0] = '\0';
  for (int index = 1; index < argc; index++) {
    if (strcmp(argv[index], "--debug-trace") == 0) {
      enabled = true;
      if (index + 1 < argc && strncmp(argv[index + 1], "--", 2) != 0) {
        if (!GameDebugTraceSetPath(path, pathSize, argv[++index])) {
          invalid = true;
        }
      }
    } else if (strncmp(argv[index], "--debug-trace=", 14) == 0) {
      enabled = true;
      if (!GameDebugTraceSetPath(path, pathSize, argv[index] + 14)) {
        invalid = true;
      }
    }
  }
  if (outInvalid) *outInvalid = invalid;
  return enabled;
}

static bool ParseDebugScriptArgs(int argc, char **argv, char *path,
                                 size_t pathSize, bool *outInvalid) {
  bool enabled = false;
  bool invalid = false;
  path[0] = '\0';
  for (int index = 1; index < argc; index++) {
    const char *value = NULL;
    if (strcmp(argv[index], "--debug-script") == 0) {
      if (index + 1 < argc && strncmp(argv[index + 1], "--", 2) != 0)
        value = argv[++index];
      else
        invalid = true;
    } else if (strncmp(argv[index], "--debug-script=", 15) == 0) {
      value = argv[index] + 15;
    } else {
      continue;
    }
    if (enabled || !value || value[0] == '\0' || strlen(value) >= pathSize) {
      invalid = true;
      enabled = true;
      continue;
    }
    snprintf(path, pathSize, "%s", value);
    enabled = true;
  }
  if (outInvalid) *outInvalid = invalid;
  return enabled;
}

static bool ParseDebugResolutionValue(const char *value, int *outWidth,
                                      int *outHeight) {
  if (!value || !outWidth || !outHeight || value[0] == '\0')
    return false;

  errno = 0;
  char *widthEnd = NULL;
  long width = strtol(value, &widthEnd, 10);
  if (errno != 0 || widthEnd == value || *widthEnd != 'x')
    return false;

  const char *heightText = widthEnd + 1;
  errno = 0;
  char *heightEnd = NULL;
  long height = strtol(heightText, &heightEnd, 10);
  if (errno != 0 || heightEnd == heightText || *heightEnd != '\0' ||
      width < DEBUG_RESOLUTION_MIN_WIDTH ||
      width > DEBUG_RESOLUTION_MAX_WIDTH ||
      height < DEBUG_RESOLUTION_MIN_HEIGHT ||
      height > DEBUG_RESOLUTION_MAX_HEIGHT) {
    return false;
  }

  *outWidth = (int)width;
  *outHeight = (int)height;
  return true;
}

static bool ParseDebugResolutionArgs(int argc, char **argv, int *outWidth,
                                     int *outHeight, bool *outInvalid) {
  bool enabled = false;
  bool invalid = false;
  for (int index = 1; index < argc; index++) {
    const char *value = NULL;
    if (strcmp(argv[index], "--debug-resolution") == 0) {
      if (index + 1 < argc && strncmp(argv[index + 1], "--", 2) != 0)
        value = argv[++index];
      else
        invalid = true;
    } else if (strncmp(argv[index], "--debug-resolution=", 19) == 0) {
      value = argv[index] + 19;
    } else {
      continue;
    }

    if (enabled || !ParseDebugResolutionValue(value, outWidth, outHeight))
      invalid = true;
    enabled = true;
  }
  if (outInvalid) *outInvalid = invalid;
  return enabled;
}

static void ParseChunkWorkerArgs(int argc, char **argv, int *outCount,
                                 bool *outInvalid, bool *outOverridden) {
  bool seen = false;
  bool invalid = false;
  int count = 0;
  for (int index = 1; index < argc; index++) {
    const char *value = NULL;
    if (strcmp(argv[index], "--chunk-workers") == 0) {
      if (index + 1 < argc && strncmp(argv[index + 1], "--", 2) != 0)
        value = argv[++index];
      else
        invalid = true;
    } else if (strncmp(argv[index], "--chunk-workers=", 16) == 0) {
      value = argv[index] + 16;
    } else {
      continue;
    }
    if (seen || !value || value[0] == '\0') {
      invalid = true;
      seen = true;
      continue;
    }
    if (strcmp(value, "auto") == 0) {
      count = 0;
    } else {
      errno = 0;
      char *end = NULL;
      long parsed = strtol(value, &end, 10);
      if (errno != 0 || end == value || *end != '\0' || parsed < 1 ||
          parsed > MAX_CHUNK_WORKER_THREADS) {
        invalid = true;
      } else {
        count = (int)parsed;
      }
    }
    seen = true;
  }
  if (outCount) *outCount = count;
  if (outInvalid) *outInvalid = invalid;
  if (outOverridden) *outOverridden = seen;
}

void GameRuntimeInit(GameRuntime *runtime, int argc, char **argv) {
  if (!runtime)
    return;
  *runtime = (GameRuntime){
      .player = {.position = {0.5f, 12.0f, 0.5f},
                 .velocity = {0.0f, 0.0f, 0.0f},
                 .yaw = PI,
                 .pitch = -0.25f},
      .hotbar = {BLOCK_GRASS, BLOCK_DIRT, BLOCK_STONE, BLOCK_WOOD, BLOCK_PLANK,
                 BLOCK_SAND, BLOCK_SNOW, BLOCK_GLASS, BLOCK_WATER,
                 BLOCK_SPACESHIP},
      .importDialog = {.relief = true, .maxBlocks = IMPORT_DEFAULT_BLOCKS},
      .screen = SCREEN_START,
      .selectedTerrain = TERRAIN_VARIED,
      .selectedSeed = DEFAULT_WORLD_SEED,
      .biologyAtlasSlot = -1,
      .screenWidth = 1280,
      .screenHeight = 720,
      .showHelp = true,
      .showOrbitTrajectories = true,
      .entitiesWorldActive = true,
      .autoSaveEnabled = true,
      .dayCycleEnabled = true,
      .autoSaveTimer = AUTO_SAVE_INTERVAL_SECONDS,
      .dayTime = 0.30f,
      .debugDayTimeOverride = -1.0f,
      .debugDayTimeOverrideEnabled = false};
  InventoryBrowserInit(&runtime->inventory);
  InputSourceInit(&runtime->inputSource);
  StartPageUiReset(&runtime->startPageUi, runtime->selectedSeed);
  VoxelcraftPluginHostInit(&runtime->plugins);

  /* Keep the established gameplay time scale while making advancement
   * deterministic and independent of render frame rate. */
  SimulationClockConfig clockConfig = SimulationClockDefaultConfig();
  clockConfig.simulationSecondsPerRealSecond = 1.0;
  clockConfig.fixedStepSeconds = 1.0 / 60.0;
  clockConfig.planetaryDaySeconds = (double)DAY_LENGTH_SECONDS;
  clockConfig.planetaryYearSeconds =
      (double)DAY_LENGTH_SECONDS * 365.25;
  SimulationClockInit(&runtime->simulationClock, &clockConfig);

  runtime->perfMode = ParsePerfArgs(
      argc, argv, runtime->perfReportPath, sizeof(runtime->perfReportPath),
      runtime->perfBaselinePath, sizeof(runtime->perfBaselinePath),
      &runtime->perfPathInvalid);
  runtime->debugStdinEnabled = CommandLineHasFlag(argc, argv, "--debug-stdin");
  runtime->debugOnDemand = CommandLineHasFlag(argc, argv, "--debug-on-demand");
  runtime->debugIdlePng = CommandLineHasFlag(argc, argv, "--debug-idle-png");
  runtime->debugSimulate = CommandLineHasFlag(argc, argv, "--debug-simulate");
  runtime->inputSource.injectedOnly = runtime->debugSimulate;
  runtime->debugScriptEnabled = ParseDebugScriptArgs(
      argc, argv, runtime->debugScriptPath, sizeof(runtime->debugScriptPath),
      &runtime->debugScriptPathInvalid);
  runtime->debugControlEnabled =
      runtime->debugStdinEnabled || runtime->debugScriptEnabled;
  runtime->windowMode = GameWindowResolve(
      argc, argv, runtime->debugControlEnabled || runtime->perfMode);
  if (runtime->debugControlEnabled) signal(SIGPIPE, SIG_IGN);
  runtime->debugTraceEnabled = ParseDebugTraceArgs(
      argc, argv, runtime->debugTracePath, sizeof(runtime->debugTracePath),
      &runtime->debugTracePathInvalid);
  runtime->debugTraceFrames =
      CommandLineHasFlag(argc, argv, "--debug-trace-frames");
  if (runtime->debugTraceFrames) runtime->debugTraceEnabled = true;
  ParsePluginDirectoryArgs(argc, argv, runtime->pluginDirectory,
                           sizeof(runtime->pluginDirectory),
                           &runtime->pluginDirectoryInvalid);
  ParseDebugResolutionArgs(argc, argv, &runtime->screenWidth,
                           &runtime->screenHeight,
                           &runtime->debugResolutionInvalid);
  ParseChunkWorkerArgs(argc, argv, &runtime->chunkWorkerCount,
                       &runtime->chunkWorkerCountInvalid,
                       &runtime->chunkWorkerCountOverridden);
  if (runtime->debugControlEnabled) {
    runtime->autoSaveEnabled = false;
    runtime->showHelp = false;
  }
  GameSettingsLoad(&runtime->settings);
  if (!runtime->chunkWorkerCountOverridden) {
    runtime->chunkWorkerCount = runtime->settings.chunkWorkerCount;
  }
  PlayerResetRuntimeState(&runtime->player);
  CameraManagerInit(&runtime->cameras);
  runtime->cameraWorldOps = CameraWorldOpsDefault();
  WorldRuleSetInit(&runtime->worldRules);
  runtime->playerWorldOps = PlayerWorldOpsWithRules(&runtime->worldRules);
  runtime->camera = runtime->cameras.rigs[0].camera;
  runtime->camera.up = (Vector3){0.0f, 1.0f, 0.0f};
  runtime->camera.fovy =
      CameraFovForHeight(runtime->player.position.y + EYE_HEIGHT);
  runtime->camera.projection = CAMERA_PERSPECTIVE;
  DebugControlInit(&runtime->debugControl, runtime->debugControlEnabled);
  if (!runtime->debugStdinEnabled) runtime->debugControl.inputClosed = true;
}

void GameRuntimeApplyPendingChunkWorkerReconfigure(GameRuntime *runtime) {
  if (!runtime || !runtime->chunkWorkerReconfigurePending || runtime->paused)
    return;
  runtime->chunkWorkerReconfigurePending = false;

  int requested = runtime->settings.chunkWorkerCount;
  int previous = runtime->chunkWorkerCount;
  if (ChunksRestartGenThreads(requested)) {
    runtime->chunkWorkerCount = requested;
    return;
  }

  runtime->settings.chunkWorkerCount = previous;
  runtime->chunkWorkerCount = previous;
  bool restored = ChunksRestartGenThreads(previous);
  GameSettingsSave(&runtime->settings);
  GameNoticePost(restored
                     ? "Chunk worker change failed; previous count restored."
                     : "Chunk worker change failed; using synchronous generation.");
}
