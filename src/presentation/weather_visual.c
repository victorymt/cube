#include "presentation/weather_visual.h"

#include <math.h>

#define WEATHER_CLOUD_TRANSITION_RATE 0.35f

static float WeatherVisualClamp(float value)
{
    if (!isfinite(value) || value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

static float WeatherVisualSmoothStep(float edge0, float edge1, float value)
{
    float t = WeatherVisualClamp((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

float WeatherCloudVerticalDensity(float normalizedHeight)
{
    if (!isfinite(normalizedHeight) || normalizedHeight <= 0.0f ||
        normalizedHeight >= 1.0f) {
        return 0.0f;
    }
    float bottom = WeatherVisualSmoothStep(0.0f, 0.10f, normalizedHeight);
    float top = 1.0f - WeatherVisualSmoothStep(0.70f, 0.98f,
                                               normalizedHeight);
    float baseWeight = 0.82f + (1.0f - normalizedHeight) * 0.30f;
    return WeatherVisualClamp(bottom * top * baseWeight);
}

void WeatherCloudMotionAdvance(WeatherCloudMotionState *state,
                               double simulationTime, float windAngle,
                               float driftSpeed)
{
    if (!state || !isfinite(simulationTime) || !isfinite(windAngle) ||
        !isfinite(driftSpeed) || driftSpeed < 0.0f) {
        return;
    }
    float targetX = cosf(windAngle);
    float targetZ = sinf(windAngle);
    if (!state->initialized) {
        state->initialized = true;
        state->lastSimulationTime = simulationTime;
        state->directionX = targetX;
        state->directionZ = targetZ;
        return;
    }

    double elapsed = simulationTime - state->lastSimulationTime;
    state->lastSimulationTime = simulationTime;
    if (!(elapsed > 0.0) || elapsed > 1.0) return;

    float blend = 1.0f - expf(-6.0f * (float)elapsed);
    float directionX = state->directionX +
                       (targetX - state->directionX) * blend;
    float directionZ = state->directionZ +
                       (targetZ - state->directionZ) * blend;
    float length = sqrtf(directionX * directionX + directionZ * directionZ);
    if (length > 0.0001f) {
        state->directionX = directionX / length;
        state->directionZ = directionZ / length;
    }
    state->offsetX += (double)state->directionX *
                      (double)driftSpeed * elapsed;
    state->offsetZ += (double)state->directionZ *
                      (double)driftSpeed * elapsed;
}

float WeatherCloudVisualDriftSpeed(float windDrift)
{
    /* Horizontal advection follows the compressed render-height scale. */
    return 0.04f + WeatherVisualClamp(windDrift) * 0.18f;
}

static int WeatherCloudTransitionBand(WeatherCloudGenus genus)
{
    if (genus >= WEATHER_CLOUD_GENUS_CIRRUS &&
        genus <= WEATHER_CLOUD_GENUS_CIRROSTRATUS) {
        return 0;
    }
    if (genus >= WEATHER_CLOUD_GENUS_ALTOCUMULUS &&
        genus <= WEATHER_CLOUD_GENUS_ALTOSTRATUS) {
        return 1;
    }
    return 2;
}

static void WeatherCloudTransitionFade(WeatherCloudTransitionSlot *slot,
                                       float elapsed)
{
    if (!slot || elapsed <= 0.0f) return;
    float fade = expf(-WEATHER_CLOUD_TRANSITION_RATE * elapsed);
    if (slot->primaryActive) {
        slot->primaryWeight = 1.0f - (1.0f - slot->primaryWeight) * fade;
    }
    if (slot->fadingActive) {
        slot->fadingWeight *= fade;
        if (slot->fadingWeight < 0.003f) {
            slot->fadingActive = false;
            slot->fadingWeight = 0.0f;
        }
    }
}

static void WeatherCloudTransitionFadePrimary(
    WeatherCloudTransitionSlot *slot)
{
    if (!slot || !slot->primaryActive) return;
    if (!slot->fadingActive || slot->primaryWeight >= slot->fadingWeight) {
        slot->fadingActive = true;
        slot->fading = slot->primary;
        slot->fadingWeight = slot->primaryWeight;
    }
    slot->primaryActive = false;
    slot->primaryWeight = 0.0f;
}

static float WeatherCloudLayerApproach(float current, float target,
                                       float blend)
{
    return current + (target - current) * blend;
}

static WeatherCloudVisualLayer WeatherCloudLayerBlend(
    WeatherCloudVisualLayer current, WeatherCloudVisualLayer target,
    float blend)
{
    target.coverage = WeatherCloudLayerApproach(
        current.coverage, target.coverage, blend);
    target.baseHeight = WeatherCloudLayerApproach(
        current.baseHeight, target.baseHeight, blend);
    target.thickness = WeatherCloudLayerApproach(
        current.thickness, target.thickness, blend);
    target.opacity = WeatherCloudLayerApproach(
        current.opacity, target.opacity, blend);
    target.noiseScale = WeatherCloudLayerApproach(
        current.noiseScale, target.noiseScale, blend);
    target.stretch = WeatherCloudLayerApproach(
        current.stretch, target.stretch, blend);
    target.cellularity = WeatherCloudLayerApproach(
        current.cellularity, target.cellularity, blend);
    target.verticalDevelopment = WeatherCloudLayerApproach(
        current.verticalDevelopment, target.verticalDevelopment, blend);
    target.anvil = WeatherCloudLayerApproach(
        current.anvil, target.anvil, blend);
    target.driftScale = WeatherCloudLayerApproach(
        current.driftScale, target.driftScale, blend);
    return target;
}

static void WeatherCloudTransitionSetTarget(
    WeatherCloudTransitionSlot *slot, const WeatherCloudVisualLayer *target,
    bool immediate, float blend)
{
    if (!slot) return;
    if (!target) {
        WeatherCloudTransitionFadePrimary(slot);
        return;
    }
    if (slot->primaryActive && slot->primary.genus == target->genus) {
        slot->primary = immediate ? *target :
            WeatherCloudLayerBlend(slot->primary, *target, blend);
        return;
    }
    if (slot->fadingActive && slot->fading.genus == target->genus) {
        WeatherCloudTransitionSlot previous = *slot;
        slot->primaryActive = true;
        slot->primary = *target;
        slot->primaryWeight = previous.fadingWeight;
        slot->fadingActive = previous.primaryActive;
        slot->fading = previous.primary;
        slot->fadingWeight = previous.primaryWeight;
        return;
    }
    WeatherCloudTransitionFadePrimary(slot);
    slot->primaryActive = true;
    slot->primary = *target;
    slot->primaryWeight = immediate ? 1.0f : 0.0f;
}

static void WeatherCloudRenderLayersAdd(WeatherCloudRenderLayers *layers,
                                        WeatherCloudVisualLayer layer,
                                        float weight)
{
    if (!layers || layers->count >= WEATHER_VISUAL_CLOUD_RENDER_LAYER_CAPACITY ||
        weight < 0.003f) {
        return;
    }
    layer.opacity *= WeatherVisualClamp(weight);
    if (layer.opacity <= 0.001f) return;
    unsigned insert = layers->count;
    while (insert > 0u &&
           layers->layers[insert - 1u].baseHeight > layer.baseHeight) {
        layers->layers[insert] = layers->layers[insert - 1u];
        insert--;
    }
    layers->layers[insert] = layer;
    layers->count++;
}

void WeatherCloudTransitionAdvance(WeatherCloudTransitionState *state,
                                   const WeatherVisualState *target,
                                   double simulationTime, float visualDt,
                                   WeatherCloudRenderLayers *outLayers)
{
    if (!outLayers) return;
    *outLayers = (WeatherCloudRenderLayers){ 0 };
    if (!state || !target || !target->active ||
        !isfinite(simulationTime)) {
        return;
    }

    const WeatherCloudVisualLayer *targets[
        WEATHER_VISUAL_CLOUD_TRANSITION_SLOT_COUNT] = { 0 };
    unsigned count = target->cloudLayerCount;
    if (count > WEATHER_VISUAL_CLOUD_LAYER_CAPACITY) {
        count = WEATHER_VISUAL_CLOUD_LAYER_CAPACITY;
    }
    for (unsigned index = 0u; index < count; index++) {
        const WeatherCloudVisualLayer *layer = &target->cloudLayers[index];
        if (layer->genus <= WEATHER_CLOUD_GENUS_NONE ||
            layer->genus >= WEATHER_CLOUD_GENUS_COUNT ||
            !isfinite(layer->coverage) || layer->coverage < 0.025f ||
            !isfinite(layer->opacity) || layer->opacity <= 0.001f) {
            continue;
        }
        int band = WeatherCloudTransitionBand(layer->genus);
        if (!targets[band] || layer->coverage > targets[band]->coverage) {
            targets[band] = layer;
        }
    }

    bool immediate = !state->initialized ||
        simulationTime < state->lastSimulationTime;
    float elapsed = isfinite(visualDt) && visualDt > 0.0f ?
        fminf(visualDt, 0.25f) : 1.0f / 60.0f;
    if (immediate) {
        *state = (WeatherCloudTransitionState){
            .initialized = true,
            .lastSimulationTime = simulationTime
        };
    }
    for (int band = 0; band < WEATHER_VISUAL_CLOUD_TRANSITION_SLOT_COUNT;
         band++) {
        WeatherCloudTransitionSlot *slot = &state->slots[band];
        float layerBlend = immediate ? 1.0f :
            1.0f - expf(-WEATHER_CLOUD_TRANSITION_RATE * elapsed);
        WeatherCloudTransitionSetTarget(slot, targets[band], immediate,
                                        layerBlend);
        WeatherCloudTransitionFade(slot, elapsed);
    }
    state->lastSimulationTime = simulationTime;

    for (int band = 0; band < WEATHER_VISUAL_CLOUD_TRANSITION_SLOT_COUNT;
         band++) {
        const WeatherCloudTransitionSlot *slot = &state->slots[band];
        if (slot->primaryActive) {
            WeatherCloudRenderLayersAdd(outLayers, slot->primary,
                                        slot->primaryWeight);
        }
        if (slot->fadingActive) {
            WeatherCloudRenderLayersAdd(outLayers, slot->fading,
                                        slot->fadingWeight);
        }
    }
}

float WeatherCloudAltitudeReference(float seaLevel)
{
    return isfinite(seaLevel) && seaLevel >= 0.0f ? seaLevel : 12.0f;
}

static bool WeatherVisualSampleIsFinite(WeatherFieldSample sample)
{
    if (!isfinite(sample.cloudCover) || !isfinite(sample.precipitation) ||
        !isfinite(sample.rain) || !isfinite(sample.snow) ||
        !isfinite(sample.sleet) || !isfinite(sample.freezingRain) ||
        !isfinite(sample.hail) || !isfinite(sample.storm) ||
        !isfinite(sample.lightning) || !isfinite(sample.fog) ||
        !isfinite(sample.frost) || !isfinite(sample.dust) ||
        !isfinite(sample.wind) || !isfinite(sample.gust) ||
        !isfinite(sample.visibility) || !isfinite(sample.rainbow) ||
        !isfinite(sample.aurora) ||
        !isfinite(sample.temperatureAnomalyK)) {
        return false;
    }
    for (int genus = WEATHER_CLOUD_GENUS_NONE;
         genus < WEATHER_CLOUD_GENUS_COUNT; genus++) {
        if (!isfinite(sample.cloudGenusCoverage[genus]) ||
            !isfinite(sample.cloudGenusBaseHeight[genus]) ||
            !isfinite(sample.cloudGenusThickness[genus])) {
            return false;
        }
    }
    return true;
}

// Leave room for the coastal ridges above the fixed sea-level datum.
// Compress the upper atmosphere more strongly than the low cloud band.
static float WeatherCloudRenderHeight(float meters)
{
    meters = fmaxf(meters, 0.0f);
    if (meters <= 2000.0f) return 72.0f + meters * (32.0f / 2000.0f);
    if (meters <= 6000.0f) {
        return 104.0f + (meters - 2000.0f) * (40.0f / 4000.0f);
    }
    return fminf(144.0f + (meters - 6000.0f) * (36.0f / 5000.0f),
                 180.0f);
}

static float WeatherCloudRenderThickness(float meters)
{
    return 4.0f + WeatherVisualClamp(meters / 12000.0f) * 86.0f;
}

static WeatherCloudVisualLayer WeatherCloudLayerProfile(
    WeatherCloudGenus genus, float coverage, float physicalBase,
    float physicalThickness, float aggregateOpacity, bool metric)
{
    WeatherCloudVisualLayer layer = {
        .genus = genus,
        .coverage = WeatherVisualClamp(coverage),
        .baseHeight = metric ? fmaxf(physicalBase, 0) : WeatherCloudRenderHeight(physicalBase),
        .thickness = metric ? fmaxf(physicalThickness, 4) : WeatherCloudRenderThickness(physicalThickness),
        .opacity = aggregateOpacity,
        .noiseScale = 1.0f,
        .stretch = 0.0f,
        .cellularity = 0.0f,
        .verticalDevelopment = 0.12f,
        .anvil = 0.0f,
        .driftScale = 1.0f
    };
    float opacityScale = 0.72f;
    switch (genus) {
    case WEATHER_CLOUD_GENUS_CIRRUS:
        layer.noiseScale = 0.76f; layer.stretch = 0.92f;
        layer.verticalDevelopment = 0.03f; layer.driftScale = 1.42f;
        opacityScale = 0.34f;
        break;
    case WEATHER_CLOUD_GENUS_CIRROCUMULUS:
        layer.noiseScale = 1.85f; layer.stretch = 0.28f;
        layer.cellularity = 0.92f; layer.verticalDevelopment = 0.08f;
        layer.driftScale = 1.34f; opacityScale = 0.46f;
        break;
    case WEATHER_CLOUD_GENUS_CIRROSTRATUS:
        layer.noiseScale = 0.46f; layer.stretch = 0.48f;
        layer.verticalDevelopment = 0.02f; layer.driftScale = 1.28f;
        opacityScale = 0.38f;
        break;
    case WEATHER_CLOUD_GENUS_ALTOCUMULUS:
        layer.noiseScale = 1.38f; layer.stretch = 0.18f;
        layer.cellularity = 0.78f; layer.verticalDevelopment = 0.26f;
        layer.driftScale = 1.16f; opacityScale = 0.66f;
        break;
    case WEATHER_CLOUD_GENUS_ALTOSTRATUS:
        layer.noiseScale = 0.58f; layer.stretch = 0.30f;
        layer.verticalDevelopment = 0.05f; layer.driftScale = 1.08f;
        opacityScale = 0.68f;
        break;
    case WEATHER_CLOUD_GENUS_NIMBOSTRATUS:
        layer.noiseScale = 0.48f; layer.stretch = 0.20f;
        layer.verticalDevelopment = 0.18f; layer.driftScale = 0.92f;
        opacityScale = 1.0f;
        break;
    case WEATHER_CLOUD_GENUS_STRATOCUMULUS:
        layer.noiseScale = 0.92f; layer.stretch = 0.10f;
        layer.cellularity = 0.58f; layer.verticalDevelopment = 0.32f;
        layer.driftScale = 0.86f; opacityScale = 0.78f;
        break;
    case WEATHER_CLOUD_GENUS_STRATUS:
        layer.noiseScale = 0.38f; layer.stretch = 0.24f;
        layer.verticalDevelopment = 0.01f; layer.driftScale = 0.72f;
        opacityScale = 0.74f;
        break;
    case WEATHER_CLOUD_GENUS_CUMULUS:
        // Preserve vertical relief in fair-weather cumulus after compressing
        // the atmosphere. Keep the base fixed while the crown grows.
        if (!metric) layer.thickness = fminf(layer.thickness * 1.75f, 48.0f);
        layer.noiseScale = 0.78f; layer.cellularity = 0.40f;
        layer.verticalDevelopment = 0.74f; layer.driftScale = 0.82f;
        opacityScale = 0.86f;
        break;
    case WEATHER_CLOUD_GENUS_CUMULONIMBUS:
        layer.noiseScale = 0.62f; layer.cellularity = 0.30f;
        layer.verticalDevelopment = 1.0f; layer.anvil = 1.0f;
        layer.driftScale = 0.76f; opacityScale = 1.0f;
        break;
    case WEATHER_CLOUD_GENUS_NONE:
    case WEATHER_CLOUD_GENUS_COUNT:
        break;
    }
    layer.opacity = WeatherVisualClamp(
        aggregateOpacity * opacityScale * (0.52f + layer.coverage * 0.68f));
    return layer;
}

static WeatherCloudGenus WeatherCloudBestInRange(
    const WeatherFieldSample *sample, WeatherCloudGenus first,
    WeatherCloudGenus last)
{
    WeatherCloudGenus best = WEATHER_CLOUD_GENUS_NONE;
    float bestCoverage = 0.069f;
    for (int index = (int)first; index <= (int)last; index++) {
        float coverage = sample->cloudGenusCoverage[index];
        if (coverage > bestCoverage) {
            bestCoverage = coverage;
            best = (WeatherCloudGenus)index;
        }
    }
    return best;
}

static void WeatherCloudAddLayer(WeatherVisualState *state,
                                 const WeatherFieldSample *sample,
                                 WeatherCloudGenus genus)
{
    if (genus <= WEATHER_CLOUD_GENUS_NONE ||
        genus >= WEATHER_CLOUD_GENUS_COUNT ||
        state->cloudLayerCount >= WEATHER_VISUAL_CLOUD_LAYER_CAPACITY) {
        return;
    }
    float coverage = sample->cloudGenusCoverage[genus];
    if (coverage < 0.07f) return;
    WeatherCloudVisualLayer layer = WeatherCloudLayerProfile(
        genus, coverage, sample->cloudGenusBaseHeight[genus],
        sample->cloudGenusThickness[genus], state->cloudOpacity, state->metricClouds);
    unsigned insert = state->cloudLayerCount;
    while (insert > 0u &&
           state->cloudLayers[insert - 1u].baseHeight > layer.baseHeight) {
        state->cloudLayers[insert] = state->cloudLayers[insert - 1u];
        insert--;
    }
    state->cloudLayers[insert] = layer;
    state->cloudLayerCount++;
}

static void WeatherCloudBuildLayers(WeatherVisualState *state,
                                    const WeatherFieldSample *sample)
{
    state->dominantCloudGenus = sample->dominantCloudGenus;
    WeatherCloudGenus high = WeatherCloudBestInRange(
        sample, WEATHER_CLOUD_GENUS_CIRRUS,
        WEATHER_CLOUD_GENUS_CIRROSTRATUS);
    WeatherCloudGenus middle = WeatherCloudBestInRange(
        sample, WEATHER_CLOUD_GENUS_ALTOCUMULUS,
        WEATHER_CLOUD_GENUS_ALTOSTRATUS);
    WeatherCloudGenus low = WeatherCloudBestInRange(
        sample, WEATHER_CLOUD_GENUS_NIMBOSTRATUS,
        WEATHER_CLOUD_GENUS_CUMULONIMBUS);
    if (low == WEATHER_CLOUD_GENUS_CUMULONIMBUS) {
        float coverage = sample->cloudGenusCoverage[low];
        WeatherCloudVisualLayer cumulonimbus = WeatherCloudLayerProfile(
            low, coverage, sample->cloudGenusBaseHeight[low],
            sample->cloudGenusThickness[low], state->cloudOpacity, state->metricClouds);
        if (cumulonimbus.opacity >= 0.72f) {
            WeatherCloudAddLayer(state, sample, low);
            return;
        }
    }
    WeatherCloudAddLayer(state, sample, high);
    WeatherCloudAddLayer(state, sample, middle);
    WeatherCloudAddLayer(state, sample, low);

    if (state->cloudLayerCount == 0u && state->cloudCover >= (state->metricClouds ? 0.07f : 0.03f)) {
        WeatherCloudGenus fallback = sample->storm >= 0.30f ?
            WEATHER_CLOUD_GENUS_CUMULONIMBUS :
            (sample->precipitation >= 0.30f ?
                 WEATHER_CLOUD_GENUS_NIMBOSTRATUS :
                 WEATHER_CLOUD_GENUS_STRATOCUMULUS);
        float physicalBase = sample->cloudBaseHeight > 0.0f ?
            sample->cloudBaseHeight : 1200.0f;
        if (state->metricClouds) physicalBase = fmaxf(350.0f, physicalBase);
        float physicalThickness = fallback == WEATHER_CLOUD_GENUS_CUMULONIMBUS ?
            9000.0f : (fallback == WEATHER_CLOUD_GENUS_NIMBOSTRATUS ?
                           4300.0f : 1250.0f);
        state->dominantCloudGenus = fallback;
        state->cloudLayers[0] = WeatherCloudLayerProfile(
            fallback, state->cloudCover, physicalBase, physicalThickness,
            state->cloudOpacity, state->metricClouds);
        state->cloudLayerCount = 1u;
    }
}

WeatherVisualState WeatherVisualStateEvaluate(const WeatherVisualInput *input)
{
    WeatherVisualState state = { .visibility = 1.0f };
    if (!input || !input->atmosphereActive ||
        !WeatherVisualSampleIsFinite(input->weather) ||
        !isfinite(input->atmosphereDensity) || !isfinite(input->daylight) ||
        !isfinite(input->windAngle)) {
        return state;
    }

    float density = WeatherVisualClamp(input->atmosphereDensity);
    if (density <= 0.01f) return state;

    float cloud = WeatherVisualClamp(input->weather.cloudCover);
    float precipitation = WeatherVisualClamp(input->weather.precipitation);
    float storm = WeatherVisualClamp(input->weather.storm);
    float wind = WeatherVisualClamp(input->weather.wind);
    float daylight = WeatherVisualClamp(input->daylight);
    float snow = WeatherVisualClamp(input->weather.snow);
    float sleet = WeatherVisualClamp(input->weather.sleet);
    float freezingRain = WeatherVisualClamp(input->weather.freezingRain);
    float hail = WeatherVisualClamp(input->weather.hail);

    state.active = true;
    state.metricClouds = input->metricClouds;
    state.atmosphereDensity = density;
    state.daylight = daylight;
    state.cloudCover = WeatherVisualClamp(
        cloud * (0.44f + density * 0.56f) + precipitation * 0.12f);
    state.cloudOpacity = WeatherVisualClamp(
        state.cloudCover * (0.42f + density * 0.42f) + precipitation * 0.18f);
    WeatherCloudBuildLayers(&state, &input->weather);
    if (state.cloudLayerCount) {
        // A metric cloud already has its condensation level from the atmosphere.
        // Only the stylized profiles apply an additional offset for rain.
        WeatherCloudVisualLayer *lowest = &state.cloudLayers[0];
        if (!state.metricClouds && lowest->genus >= WEATHER_CLOUD_GENUS_NIMBOSTRATUS) {
            lowest->baseHeight -= precipitation * 16.0f + storm * 4.0f;
        }
        state.cloudBaseHeight = lowest->baseHeight;
        state.cloudThickness = lowest->thickness;
    }
    state.precipitationVeil = WeatherVisualClamp(
        precipitation * (0.42f + storm * 0.36f) * density);
    state.dustDensity = WeatherVisualClamp(input->weather.dust * density);
    state.fogDensity = WeatherVisualClamp(
        (input->weather.fog * 0.68f + state.cloudCover * 0.07f +
         precipitation * 0.24f + storm * 0.16f) *
        density * (0.80f + (1.0f - daylight) * 0.20f));
    state.stormDarkening = WeatherVisualClamp(
        state.cloudCover * 0.20f + precipitation * 0.34f + storm * 0.42f);
    state.visibility = fminf(WeatherVisualClamp(input->weather.visibility),
        WeatherVisualClamp(1.0f - state.fogDensity * 0.76f -
                           state.precipitationVeil * 0.28f -
                           state.dustDensity * 0.70f));
    state.windDrift = WeatherVisualClamp(wind * (0.42f + storm * 0.58f));
    state.windAngle = input->windAngle;
    state.snowFraction = precipitation > 0.001f ?
                             WeatherVisualClamp(snow / precipitation) : 0.0f;
    state.sleetFraction = precipitation > 0.001f ?
        WeatherVisualClamp(sleet / precipitation) : 0.0f;
    state.freezingRainFraction = precipitation > 0.001f ?
        WeatherVisualClamp(freezingRain / precipitation) : 0.0f;
    state.hailFraction = precipitation > 0.001f ?
        WeatherVisualClamp(hail / precipitation) : 0.0f;
    state.frost = WeatherVisualClamp(input->weather.frost);
    state.lightningIntensity = WeatherVisualClamp(input->weather.lightning);
    state.rainbowStrength = WeatherVisualClamp(
        input->weather.rainbow * daylight * density);
    state.auroraStrength = WeatherVisualClamp(
        input->weather.aurora * (1.0f - daylight) * density);
    state.temperatureAnomalyK = input->weather.temperatureAnomalyK;
    return state;
}
