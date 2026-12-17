#include "presentation/home_orbit.h"
#include "presentation/render.h"
#include "presentation/render_internal.h"
#include "presentation/render_horizon.h"
#include "presentation/render_monument.h"
#include "space/space_state.h"
#include "space/space_units.h"
#include "space/space_world_transition.h"
#include "world/world_environment.h"
#include "world/world_state.h"
#include "rlgl.h"

HomeOrbitView HomeOrbitForCamera(const Camera3D *camera, float dayTime, float spaceFade,
                                 double simulationTime, float dt)
{
    HomeOrbitView orbit = {0};
    if (spaceFade <= .05f || !WorldIsSpaceActive() || WorldTerrainMode() != TERRAIN_VARIED ||
        camera->projection != CAMERA_PERSPECTIVE || !RenderDebugModeUsesHorizon(WorldRendererDebugMode()))
        return orbit;
    Vector3 centre = HomeWorldCenter();
    float radius = (float)SpaceUnitsKilometersToGameDistance(SPACE_UNITS_EARTH_RADIUS_KM);
    float pixels = CelestialRadiusPixels(camera, centre, radius);
    if (pixels < .75f) return orbit;
    // Fade out the space backdrop tint while the physical atmosphere fills
    // the orbital view. Near the subpixel cutoff the normal space sky wins.
    orbit.skyVisibility = Clamp((pixels-.75f)/32, 0, 1);

    float daylight, sunset;
    DayNightFactors(dayTime, &daylight, &sunset);
    WeatherVisualState weather = HomeOrbitWeather();
    EnvironmentPresentationState presentation = EnvironmentPresentationEvaluate(
        &(EnvironmentPresentationInput){.scene = ENVIRONMENT_SCENE_HOME,
            .quality = WorldRendererQuality(), .daylight = daylight, .sunset = sunset,
            .weather = weather, .atmosphereFade = 1, .distantTerrain = true});
    orbit.lighting = WorldLightingForScene(camera, dayTime, daylight, sunset, NULL,
                                           &weather, BLACK, false, &presentation);
    if (!HomeOrbitProject(&orbit, *camera, centre, radius, HomeWorldSurfaceReturnPosition()))
        return orbit;
    orbit.metresPerUnit /= CelestialRenderScale(camera, centre, radius);
    orbit.lighting.seaRadius = SURFACE_RADIUS_BLOCKS + HOME_SEA_LEVEL;
    orbit.lighting.shadowsEnabled = false;
    Camera3D local = orbit.view.camera;
    local.position = orbit.lighting.cameraPosition;
    PreparePlanetClouds(&local, &weather, simulationTime, dt, &orbit.lighting);
    orbit.cloudSteps = presentation.cloudRaySteps;
    orbit.storm = weather.stormDarkening;
    orbit.active = true;
    return orbit;
}

void DrawHomeOrbit(const HomeOrbitView *orbit, Color tint, ChunkRenderCoverageStats *stats)
{
    PrepareSurfaceHorizon(&orbit->view, NULL, 0, INFINITY, stats);
    rlDrawRenderBatchActive();
    Matrix view = rlGetMatrixModelview(), projection = rlGetMatrixProjection();
    // Keep local geometry and optical path lengths in metres. Express just
    // the perspective depth offset in those units to share the space Z buffer.
    Matrix metric = projection;
    metric.m14 *= orbit->metresPerUnit;
    rlSetMatrixProjection(metric);
    rlSetMatrixModelview(GetCameraMatrix(orbit->view.camera));
    WorldRendererPrepare(&orbit->lighting, orbit->view.offset);
    WorldRendererBeginSurfaceBatch();
    DrawSurfaceHorizon(false, tint, stats);
    RenderMonuments(&orbit->view, false, tint, stats);
    WorldRendererEndSurfaceBatch();
    BeginBlendMode(BLEND_ALPHA);
    WorldRendererBeginWaterPass();
    WorldRendererBeginSurfaceBatch();
    DrawSurfaceHorizon(true, tint, stats);
    WorldRendererEndSurfaceBatch();
    WorldRendererEndWaterPass();
    EndBlendMode();
    if (WorldRendererDebugMode() != RENDER_DEBUG_MODE_CLAY)
        DrawPlanetClouds(&orbit->view.camera, &orbit->lighting, orbit->cloudSteps, orbit->storm);
    rlDrawRenderBatchActive();
    rlSetMatrixModelview(view);
    rlSetMatrixProjection(projection);
}
