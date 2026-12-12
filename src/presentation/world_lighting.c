#include "presentation/world_lighting.h"

#include "presentation/world_renderer.h"
#include "raymath.h"

Color WorldLightingUnderwaterFogColor(float underwaterDepth)
{
    float deep = Clamp(underwaterDepth / UNDERWATER_DEEP_REFERENCE_DEPTH,
                       0.0f, 1.0f);
    Color shallow = { 43, 132, 151, 255 };
    Color depthColor = { 8, 38, 61, 255 };
    return (Color){
        (unsigned char)Lerp((float)shallow.r, (float)depthColor.r, deep),
        (unsigned char)Lerp((float)shallow.g, (float)depthColor.g, deep),
        (unsigned char)Lerp((float)shallow.b, (float)depthColor.b, deep),
        255
    };
}

EnvironmentPresentationState WorldLightingFallbackPresentation(
    float daylight, float sunset, const WeatherVisualState *weatherVisual,
    bool inNether)
{
    EnvironmentPresentationInput input = {
        .scene = inNether ? ENVIRONMENT_SCENE_NETHER : ENVIRONMENT_SCENE_HOME,
        .quality = GRAPHICS_QUALITY_MEDIUM,
        .daylight = daylight,
        .sunset = sunset
    };
    if (weatherVisual) input.weather = *weatherVisual;
    return EnvironmentPresentationEvaluate(&input);
}

// Sky and clouds are already display-space colors. Apply the same exposure
// as the scene in display space, keeping the alpha used by cloud layers.
Color WorldLightingAtmosphereTint(Color color, float exposure)
{
    if (!isfinite(exposure) || exposure <= 0.0f) return color;
    float scale = powf(Clamp(exposure, 0.25f, 2.0f), 1.0f / 2.2f);
    return (Color){ (unsigned char)fminf(color.r * scale + 0.5f, 255.0f),
                    (unsigned char)fminf(color.g * scale + 0.5f, 255.0f),
                    (unsigned char)fminf(color.b * scale + 0.5f, 255.0f), color.a };
}

Color WorldLightingSkyTop(Color sky, WorldLightingState lighting)
{
    float depth = Clamp(lighting.underwaterDepth / UNDERWATER_DEEP_REFERENCE_DEPTH, 0, 1);
    Color water = ColorLerp(WorldLightingUnderwaterFogColor(lighting.underwaterDepth),
                            (Color){ 3, 18, 30, 255 }, 0.28f + depth * 0.42f);
    return WorldLightingAtmosphereTint(ColorLerp(sky, water, lighting.underwaterAmount),
                                       lighting.exposure);
}

WorldLightingState WorldLightingCompose(
    WorldLightingState physical,
    const EnvironmentPresentationState *presentation)
{
    if (!presentation) return WorldLightingStateSanitize(physical);

    physical.directStrength *= presentation->directLightScale;
    physical.ambientStrength *= presentation->ambientLightScale;
    physical.shadowStrength *= presentation->directLightScale;
    physical.fogDensity = presentation->fogDensity;
    physical.fogStart = presentation->fogStart;
    physical.underwaterAmount = presentation->underwaterAmount;
    physical.underwaterDepth = presentation->underwaterDepth;
    physical.causticStrength = presentation->causticStrength;
    physical.wetness = presentation->wetness;
    physical.exposure = presentation->exposure;
    physical.saturation = presentation->saturation;
    physical.warmth = presentation->warmth;
    physical.waveStrength = presentation->waveStrength;
    if (presentation->scene == ENVIRONMENT_SCENE_NETHER) {
        physical.shadowStrength = 0.0f;
        physical.shadowsEnabled = false;
    }
    physical = WorldLightingStateSanitize(physical);
    if (presentation->scene == ENVIRONMENT_SCENE_HOME ||
        presentation->scene == ENVIRONMENT_SCENE_PLANET) {
        Color water = WorldLightingUnderwaterFogColor(physical.underwaterDepth);
        Color horizon = ColorLerp(physical.fogColor, water, physical.underwaterAmount);
        physical.fogColor = WorldLightingAtmosphereTint(horizon, physical.exposure);
    }
    return physical;
}
