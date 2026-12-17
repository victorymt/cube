#ifndef VOXELCRAFT_RENDER_INTERNAL_H
#define VOXELCRAFT_RENDER_INTERNAL_H

#include "space/space_types.h"
#include "presentation/weather_visual.h"
#include "world/world_lighting.h"

typedef struct PlanetAtmosphereVisual {
    Color zenith;
    Color horizon;
    Color haze;
    Color groundLight;
    float opticalDepth;
    float mieStrength;
    float scaleHeight;
} PlanetAtmosphereVisual;

bool FindSystemForGuide(Vector3 pos, SolarSystemDef *sys, float *dist);
Color SolarStyleColor(SolarBodyStyle style);
Color PlanetAtmosphereBaseColor(const PlanetProfile *profile);
PlanetAtmosphereVisual PlanetAtmosphereVisualFor(
    const PlanetProfile *profile);
float CelestialRenderScale(const Camera3D *camera, Vector3 center, float radius);
float CelestialRadiusPixels(const Camera3D *camera, Vector3 center,
                            float radius);
WeatherVisualState HomeOrbitWeather(void);
void DrawPlanetClouds(const Camera3D *camera, const WorldLightingState *lighting,
                      int steps, float storm);
extern float planetSceneExposure;
extern Model cloudModel;

#endif
