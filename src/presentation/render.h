#ifndef VOXELCRAFT_RENDER_H
#define VOXELCRAFT_RENDER_H

#include "world/block_type.h"
#include "world/terrain_types.h"
#include "gameplay/ui_types.h"
#include "space/space_types.h"
#include "space/planet_observation.h"
#include "gameplay/ship_locator.h"
#include "gameplay/ship_approach.h"
#include "gameplay/map_markers.h"
#include "presentation/weather_visual.h"
#include "presentation/world_renderer.h"
#include "presentation/environment_presentation.h"
#include "presentation/planet_renderer.h"
#include "world/terrain.h"
#include "core/diagnostics.h"
#include "presentation/ui_event.h"
#include "presentation/pause_menu_ui.h"
#include "presentation/import_dialog_ui.h"

#include <stdint.h>

typedef struct HudFrameState {
    float dayTime;
    float shipSpeed;
    BlockType targetedBlock;
    int spaceEditCount;
    bool autoSaveEnabled;
} HudFrameState;

typedef struct StartPageUiState {
    char seedText[11];
    uint32_t displayedSeed;
    bool seedFocused;
} StartPageUiState;

typedef struct StartPageUiLayout {
    int screenWidth;
    int screenHeight;
    Rectangle previewTiles[HOTBAR_SIZE];
    Rectangle varied;
    Rectangle flat;
    Rectangle seed;
    Rectangle random;
    Rectangle start;
    Rectangle quit;
} StartPageUiLayout;

typedef struct WaterRenderDebugInfo {
    bool enabled;
    bool through;
    int visibleSectionCount;
    int drawItemCount;
    int triangleCount;
    bool hasNearest;
    int nearestChunkX;
    int nearestChunkZ;
    int nearestSectionY;
} WaterRenderDebugInfo;

typedef WaterRenderDebugInfo WorldWaterRenderDebugInfo;

typedef struct ShipHudState {
    bool surfaceFlight;
    MapFlightGuidance waypoint;
    ShipApproach approach;
    float climb;
    float speed;
    float targetSpeed;
    float closingSpeed;
    float brakingDistance;
    float etaSeconds;
    float altitude;
    float atmosphere;
    float heading;
    const char *systemName;
    const char *driveMode;
    bool cruising;
    bool approaching;
    bool supercruising;
    bool warping;
    bool nearPlanet;
    bool subsurface;
    bool submerged;
} ShipHudState;

void UiFontInit(void);
void UiFontShutdown(void);
int UiMeasureText(const char *text, int fontSize);
void UiDrawText(const char *text, int x, int y, int fontSize, Color color);
Model LoadCloudModel(void);
void SetCloudModel(Model model);
void UnloadCloudRenderResources(void);

void DayNightFactors(float currentDayTime, float *daylight, float *sunset);
Color WorldTintForLight(float daylight, float sunset);
Color MixWeather(Color color, float daylight,
                 const WeatherVisualState *weatherVisual);
void ApplyPlanetWorldPalette(Color *top, Color *horizon, Color *worldTint);
void ApplyPlanetWorldPaletteWithLight(Color *top, Color *horizon, Color *worldTint,
                                      const PlanetLightState *light);
void ApplyPlanetWorldPaletteWithObservation(
    Color *top, Color *horizon, Color *worldTint,
    const PlanetLightState *light, const PlanetObservationState *observation);
PlanetObservationState PlanetObservationForCamera(
    const Camera3D *camera, const PlanetLightState *light);
void DrawPlanetAtmosphereSky(const Camera3D *camera, const PlanetLightState *light,
                             const PlanetObservationState *observation,
                             const WeatherVisualState *weatherVisual);
void SkyColorsForLight(float daylight, float sunset, Color *top, Color *horizon);
void DrawStars(const Camera3D *camera, float daylight,
               const PlanetObservationState *observation,
               const WeatherVisualState *weatherVisual);
void DrawCelestial(const Camera3D *camera, float currentDayTime, float daylight,
                   const PlanetLightState *planetLight,
                   const PlanetObservationState *observation,
                   const WeatherVisualState *weatherVisual);
void UpdatePlanetSceneExposure(const Camera3D *camera);
void DrawSpaceSky(float spaceFade, float daylight, const Camera3D *camera);
void DrawWarpTunnel(const Camera3D *camera, float intensity,
                    bool supercruise);
void DrawSolarGuide(const Camera3D *camera, float spaceFade);
void DrawSolarOrbitTrajectories(const Camera3D *camera, float spaceFade);
void DrawSolarBodies(const Camera3D *camera, float spaceFade);
void DrawHomePlanet(const Camera3D *camera, float spaceFade);
bool PlanetRenderSurfaceVisual(bool planetSurface,
                               PlanetTextureSet *outTextures,
                               Color *outFallback);
void UnloadPlanetRenderResources(void);

#ifdef RENDER_PLANETS_TESTING
#define RENDER_PLANETS_TEST_SURFACE_CACHE_CAPACITY 24
#define RENDER_PLANETS_TEST_CLOUD_CACHE_CAPACITY 24

void RenderPlanetsTestResetState(void);
bool RenderPlanetsTestInitialized(void);
Color RenderPlanetsTestStyledPixel(const PlanetProfile *profile,
                                   float nx, float ny, float nz,
                                   float u, float v, uint32_t seed,
                                   const PlanetSurfaceSample *surface);
Color RenderPlanetsTestCloudPixel(const PlanetProfile *profile,
                                  float nx, float ny, float nz,
                                  uint32_t seed);
PlanetTextureSet RenderPlanetsTestMakeSurfaceTextures(
    const PlanetProfile *profile, uint32_t seed);
PlanetTextureSet RenderPlanetsTestTextureForBody(const SpaceBodyInfo *body);
Texture2D RenderPlanetsTestCloudTextureForBody(const SpaceBodyInfo *body);
void RenderPlanetsTestEnsureResources(void);
void RenderPlanetsTestGetHomeResources(PlanetTextureSet *home,
                                       Texture2D *clouds,
                                       uint32_t *cloudSeed);
void RenderPlanetsTestSetSurfaceCacheEntry(int index, bool valid,
                                           PlanetTextureSet textures);
bool RenderPlanetsTestGetSurfaceCacheEntry(int index,
                                           PlanetTextureSet *textures);
void RenderPlanetsTestSetCloudCacheEntry(int index, bool valid,
                                         Texture2D texture);
bool RenderPlanetsTestGetCloudCacheEntry(int index, Texture2D *texture);
#endif
void DrawBodyInfoPanel(const SpaceBodyInfo *body);
void PreparePlanetClouds(const Camera3D *camera, const WeatherVisualState *weather,
                         double simulationTime, float visualDt, WorldLightingState *lighting);
void DrawClouds(const Camera3D *camera, Color tint, double simulationTime,
                float visualDt,
                const WeatherVisualState *weatherVisual,
                const EnvironmentPresentationState *presentation,
                const WorldLightingState *lighting);
void DrawWeatherOverlay(const Camera3D *camera,
                        const WeatherVisualState *weatherVisual,
                        const WorldLightingState *lighting);
void DrawEnvironmentPostProcess(
    const EnvironmentPresentationState *presentation);
WorldLightingState WorldLightingForScene(
    const Camera3D *camera, float currentDayTime, float daylight, float sunset,
    const PlanetLightState *planetLight,
    const WeatherVisualState *weatherVisual, Color skyHorizon, bool inNether,
    const EnvironmentPresentationState *presentation);
void WorldRenderFramePrepare(const Camera3D *camera,
                             int effectiveRenderDistance,
                             bool drawSurfaceChunks);
void WorldRenderFrameShutdown(void);
void WorldRenderSetWaterDebug(bool enabled);
void WorldRenderSetWaterDebugThrough(bool enabled);
bool WorldRenderWaterDebugEnabled(void);
WaterRenderDebugInfo WorldRenderWaterDebugSnapshot(void);
struct HomeOrbitView;
void DrawWorld(Color tint, bool drawNetherChunks,
               const WorldLightingState *lighting, const struct HomeOrbitView *orbit);
void DrawWorldShadowMap(bool drawNetherChunks,
                        const WorldLightingState *lighting);

void DrawCrosshair(int screenWidth, int screenHeight);
void DrawCenteredText(const char *text, int y, int fontSize, Color color);
bool DrawMenuButton(Rectangle rect, const char *label, bool primary);
void DrawHotbar(const BlockType *hotbar, int selectedIndex);
int HotbarKeyToIndex(void);
void StartPageUiReset(StartPageUiState *state, uint32_t selectedSeed);
void StartPageUiSync(StartPageUiState *state, uint32_t selectedSeed);
StartPageUiLayout StartPageUiLayoutFor(int screenWidth, int screenHeight);
UiEventResult StartPageUiHandleEvent(StartPageUiState *state,
                                     bool *startGame, bool *quitGame,
                                     TerrainMode *selectedTerrain,
                                     uint32_t *selectedSeed,
                                     const StartPageUiLayout *layout,
                                     const InputFrame *frame,
                                     const InputEvent *event);
void DrawStartPage(const StartPageUiState *state,
                   const StartPageUiLayout *layout,
                   const UiPointerSnapshot *pointer,
                   TerrainMode selectedTerrain, uint32_t selectedSeed);
void DrawHelpPanel(bool floating, bool cursorReleased, int viewDistance);
void DrawCursorReleasedOverlay(void);
void DrawImportStatus(void);
void DrawImportDialog(const ImportDialog *dialog,
                      const ImportDialogUiLayout *layout,
                      const UiPointerSnapshot *pointer);
void DrawPauseMenu(const PauseMenuSettings *settings,
                   const PauseMenuUiLayout *layout,
                   const UiPointerSnapshot *pointer);
void DrawDebugHUD(Vector3 playerPosition, float yaw, float pitch, float daylight,
                  const PlanetLightState *light,
                  const PlanetObservationState *observation,
                  float seasonProgress,
                  const WeatherVisualState *weatherVisual,
                  const BathymetrySample *bathymetry,
                  const HudFrameState *hud,
                  const DiagnosticsCaptureIdentity *diagnosticsIdentity);
void DrawShipHud(const ShipHudState *hud);
void DrawShipLocator(const Camera3D *camera, const ShipLocatorTarget *target);
void DrawMapNavigation(Vector3 playerPosition, float playerYaw);

#endif
