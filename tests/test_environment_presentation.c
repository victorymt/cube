#include "presentation/environment_presentation.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static EnvironmentPresentationInput StormInput(void)
{
    return (EnvironmentPresentationInput){
        .scene = ENVIRONMENT_SCENE_HOME,
        .quality = GRAPHICS_QUALITY_MEDIUM,
        .weather = {
            .active = true,
            .daylight = 0.55f,
            .cloudOpacity = 0.84f,
            .fogDensity = 0.62f,
            .visibility = 0.44f,
            .precipitationVeil = 0.78f,
            .stormDarkening = 0.72f,
            .windDrift = 0.81f,
            .snowFraction = 0.0f
        },
        .simulationTime = 17.02,
        .daylight = 0.55f,
        .sunset = 0.1f,
        .forest = true,
        .nearWater = true,
        .tornado = {
            .active = true,
            .intensity = 0.88f,
            .influenceRadius = 52.0f
        },
        .tornadoDistance = 24.0f,
        .tornadoExposure = 0.72f,
        .fireHeatExposure = 0.82f,
        .fireSmokeExposure = 0.68f,
        .nearestFireDistance = 3.0f
    };
}

static void TestSceneContracts(void)
{
    EnvironmentPresentationInput input = StormInput();
    EnvironmentPresentationState open = EnvironmentPresentationEvaluate(&input);
    assert(open.precipitation > 0.5f);
    assert(open.wetness > 0.5f);
    assert(open.audioRain > 0.5f);
    assert(open.fogDensity > 0.0f);
    assert(open.lightningFlash > 0.0f);
    assert(open.audioTornado > 0.4f);
    assert(open.audioFire > 0.6f);
    assert(open.smokeHaze > 0.1f && open.smokeHaze <= 0.18f);

    input.sheltered = true;
    EnvironmentPresentationState sheltered = EnvironmentPresentationEvaluate(&input);
    assert(sheltered.precipitation < open.precipitation);
    assert(sheltered.audioRain < open.audioRain);
    assert(sheltered.lightningFlash == 0.0f);
    assert(sheltered.audioCave > 0.0f);
    assert(sheltered.audioTornado < open.audioTornado * 0.25f);
    assert(sheltered.audioFire < open.audioFire);
    assert(sheltered.smokeHaze < open.smokeHaze);

    input.scene = ENVIRONMENT_SCENE_SPACE;
    input.shipInterior = false;
    EnvironmentPresentationState vacuum = EnvironmentPresentationEvaluate(&input);
    assert(vacuum.fogDensity == 0.0f);
    assert(vacuum.audioRain == 0.0f);
    assert(vacuum.audioWind == 0.0f);
    assert(vacuum.audioShip == 0.0f);
    assert(vacuum.audioTornado == 0.0f);
    assert(vacuum.audioFire == 0.0f);
    assert(vacuum.smokeHaze == 0.0f);
    input.shipInterior = true;
    assert(EnvironmentPresentationEvaluate(&input).audioShip > 0.0f);

    input.scene = ENVIRONMENT_SCENE_NETHER;
    EnvironmentPresentationState nether = EnvironmentPresentationEvaluate(&input);
    assert(nether.audioNether > 0.0f);
    assert(nether.audioCave == 0.0f);
    assert(nether.starVisibility == 0.0f);
}

static void TestQualityAndTransitions(void)
{
    EnvironmentPresentationInput input = StormInput();
    input.quality = GRAPHICS_QUALITY_LOW;
    EnvironmentPresentationState lowState = EnvironmentPresentationEvaluate(&input);
    float low = lowState.precipitation;
    input.quality = GRAPHICS_QUALITY_HIGH;
    EnvironmentPresentationState target = EnvironmentPresentationEvaluate(&input);
    assert(target.precipitation > low);
    assert(target.cloudRaySteps > lowState.cloudRaySteps);
    assert(target.cloudLightSteps > lowState.cloudLightSteps);
    GraphicsQualityProfile lowProfile =
        GraphicsQualityProfileFor(GRAPHICS_QUALITY_LOW);
    GraphicsQualityProfile mediumProfile =
        GraphicsQualityProfileFor(GRAPHICS_QUALITY_MEDIUM);
    GraphicsQualityProfile highProfile =
        GraphicsQualityProfileFor(GRAPHICS_QUALITY_HIGH);
    assert(lowProfile.wildfireMaxFires < mediumProfile.wildfireMaxFires);
    assert(mediumProfile.wildfireMaxFires < highProfile.wildfireMaxFires);
    assert(lowProfile.wildfireFlameTongues < highProfile.wildfireFlameTongues);
    assert(lowProfile.wildfireSmokePuffs < highProfile.wildfireSmokePuffs);

    EnvironmentPresentationState current = target;
    current.wetness = 1.0f;
    target.wetness = 0.0f;
    EnvironmentPresentationState drying = EnvironmentPresentationAdvance(
        current, target, 1.0f);
    assert(drying.wetness < 1.0f && drying.wetness > 0.8f);
    assert(isfinite(drying.exposure));
}

static void TestDeepWaterAttenuation(void)
{
    EnvironmentPresentationInput input = StormInput();
    input.underwater = true;
    input.underwaterDepth = 2.0f;
    EnvironmentPresentationState shallow = EnvironmentPresentationEvaluate(&input);
    assert(shallow.cloudOpacity == 0.0f);
    assert(shallow.precipitation == 0.0f);
    assert(shallow.lightningFlash == 0.0f);
    assert(shallow.starVisibility == 0.0f);
    assert(shallow.audioTornado == 0.0f);
    assert(shallow.audioFire == 0.0f);
    assert(shallow.smokeHaze == 0.0f);
    input.underwaterDepth = 64.0f;
    EnvironmentPresentationState deep = EnvironmentPresentationEvaluate(&input);
    input.underwaterDepth = UNDERWATER_DEEP_REFERENCE_DEPTH;
    EnvironmentPresentationState trench = EnvironmentPresentationEvaluate(&input);
    assert(deep.fogDensity > shallow.fogDensity);
    assert(deep.fogStart < shallow.fogStart);
    assert(deep.exposure < shallow.exposure);
    assert(deep.directLightScale < shallow.directLightScale);
    assert(trench.fogDensity >= deep.fogDensity);
    assert(trench.exposure <= deep.exposure);
    assert(trench.causticStrength <= deep.causticStrength);
}

static void TestLocalVisibilityFog(void)
{
    EnvironmentPresentationInput input = {
        .scene = ENVIRONMENT_SCENE_HOME,
        .quality = GRAPHICS_QUALITY_MEDIUM,
        .daylight = 1.0f,
        .viewDistanceChunks = 1
    };
    EnvironmentPresentationState near =
        EnvironmentPresentationEvaluate(&input);
    input.viewDistanceChunks = 4;
    EnvironmentPresentationState far =
        EnvironmentPresentationEvaluate(&input);
    assert(near.fogDensity > 0.0f);
    assert(near.fogStart < far.fogStart);
    assert(near.fogDensity > far.fogDensity);
    input.distantTerrain = true;
    EnvironmentPresentationState ridge = EnvironmentPresentationEvaluate(&input);
    assert(ridge.fogDensity > 0 && ridge.fogDensity < far.fogDensity);
    input.viewDistanceChunks = 1;
    EnvironmentPresentationState shortView = EnvironmentPresentationEvaluate(&input);
    assert(shortView.fogDensity > ridge.fogDensity && shortView.fogStart < ridge.fogStart);
    // The distant coast must retain contrast even at the smallest setting.
    assert(expf(-(512 - shortView.fogStart)*shortView.fogDensity) > 0.18f);
    input.viewDistanceChunks = 12;
    EnvironmentPresentationState horizon = EnvironmentPresentationEvaluate(&input);
    float contrast = expf(-(32768 - horizon.fogStart)*horizon.fogDensity);
    assert(contrast > 0.20f && contrast < 0.40f);
    input.atmosphereFade = 0.8f;
    EnvironmentPresentationState altitude = EnvironmentPresentationEvaluate(&input);
    assert(altitude.fogDensity < horizon.fogDensity*0.1f);
    input.atmosphereFade = 0;
    input.viewDistanceChunks = 4;
    input.weather = (WeatherVisualState){ .active = true, .fogDensity = 0.6f,
                                         .precipitationVeil = 0.7f };
    EnvironmentPresentationState storm = EnvironmentPresentationEvaluate(&input);
    assert(storm.fogDensity > ridge.fogDensity);
    assert(expf(-(512 - storm.fogStart)*storm.fogDensity) < 0.01f);
    input.weather = (WeatherVisualState){ 0 };
    input.scene = ENVIRONMENT_SCENE_PLANET;
    assert(EnvironmentPresentationEvaluate(&input).fogDensity == far.fogDensity);
    input.scene = ENVIRONMENT_SCENE_SPACE;
    EnvironmentPresentationState space =
        EnvironmentPresentationEvaluate(&input);
    assert(space.fogDensity == 0.0f);
}

int main(void)
{
    TestSceneContracts();
    TestQualityAndTransitions();
    TestDeepWaterAttenuation();
    TestLocalVisibilityFog();
    puts("environment presentation tests passed");
    return 0;
}
