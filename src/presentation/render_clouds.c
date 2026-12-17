#include "presentation/world_depth.h"
#include "presentation/render.h"
#include "presentation/world_lighting.h"
#include "presentation/render_dependencies.h"
#include "presentation/render_internal.h"
#include "presentation/weather_optics.h"
#include "presentation/cloud_field.h"
#define AIR_COLUMN_ONLY
#include "presentation/aerial_perspective.h"
#include "world/surface_topology.h"
#include "world/world_surface_snapshot.h"

_Static_assert(WORLD_CLOUD_LAYER_LIMIT == WEATHER_VISUAL_CLOUD_RENDER_LAYER_CAPACITY,
               "Atmospheric transition capacity mismatch");
typedef struct PlanetCloudMotion {
    uint64_t generation;
    uint32_t seed;
    WorldSurfaceKind kind;
    WeatherVisualState weather;
    WeatherCloudMotionState wind;
    WeatherCloudTransitionState layers;
} PlanetCloudMotion;
static PlanetCloudMotion planetClouds;

typedef struct CloudRenderResources {
    Shader shader;
    Shader sphere;
    Texture2D noiseTexture;
    int cameraPositionLoc;
    int depthProjectionLoc;
    int boxMinLoc;
    int boxMaxLoc;
    int windOffsetLoc;
    int coverageLoc;
    int opacityLoc;
    int stormLoc;
    int daylightLoc;
    int drawDistanceLoc;
    int sunDirectionLoc;
    int lightColorLoc;
    int lightStrengthLoc;
    int rayStepsLoc;
    int lightStepsLoc;
    int noiseScaleLoc;
    int stretchLoc;
    int cellularityLoc;
    int verticalDevelopmentLoc;
    int anvilLoc;
    int layerPhaseLoc;
    int windDirectionLoc;
    bool ready;
} CloudRenderResources;

static CloudRenderResources cloudResources = { 0 };
static WeatherCloudMotionState cloudMotion = { 0 };
static WeatherCloudTransitionState cloudTransitions = { 0 };
typedef struct CloudWeatherVisualMotion {
    bool initialized;
    float daylight;
    float storm;
    float snow;
    float cloudOpacity;
} CloudWeatherVisualMotion;
static CloudWeatherVisualMotion cloudWeatherMotion = { 0 };

static void AdvanceCloudWeatherVisualMotion(
    CloudWeatherVisualMotion *state, float visualDt,
    const WeatherVisualState *weather)
{
    if (!state || !weather) return;
    float targetDaylight = Clamp(weather->daylight, 0.0f, 1.0f);
    float targetStorm = Clamp(weather->stormDarkening, 0.0f, 1.0f);
    float targetSnow = Clamp(weather->snowFraction, 0.0f, 1.0f);
    float targetCloudOpacity = Clamp(weather->cloudOpacity, 0.0f, 1.0f);
    if (!state->initialized) {
        state->initialized = true;
        state->daylight = targetDaylight;
        state->storm = targetStorm;
        state->snow = targetSnow;
        state->cloudOpacity = targetCloudOpacity;
        return;
    }
    float elapsed = isfinite(visualDt) && visualDt > 0.0f ?
        fminf(visualDt, 0.25f) : 1.0f / 60.0f;
    float blend = 1.0f - expf(-0.35f * elapsed);
    state->daylight += (targetDaylight - state->daylight) * blend;
    state->storm += (targetStorm - state->storm) * blend;
    state->snow += (targetSnow - state->snow) * blend;
    state->cloudOpacity +=
        (targetCloudOpacity - state->cloudOpacity) * blend;
}

void SetCloudModel(Model model)
{
    cloudModel = model;
}

static const char *cloudVertexShader =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "uniform mat4 matModel;\n"
    "out vec3 fragPosition;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec4 world = matModel*vec4(vertexPosition, 1.0);\n"
    "    fragPosition = world.xyz;\n"
    "    fragColor = vertexColor;\n"
    "    gl_Position = mvp*vec4(vertexPosition, 1.0);\n"
    WORLD_DEPTH_VERTEX_GLSL
    "}\n";

static const char *planetCloudShader =
    "#version 330\n"
    "uniform int raySteps;\n"
    "uniform float storm;\n"
    "uniform vec2 depthProjection;\n"
    "uniform sampler2D texture1;\n"
    "in vec3 fragPosition;\n"
    "uniform vec3 cameraPosition;\n"
    "uniform vec3 sunDirection;\n"
    "out vec4 finalColor;\n"
    WORLD_DEPTH_DECODE_GLSL
    AIR_COLUMN_GLSL
    CLOUD_FIELD_GLSL
    "// One closed sphere gives a chord. Remove the hollow interior, leaving\n"
    "// at most two intervals per layer, even for grazing orbital rays.\n"
    "vec2 chord(float height, float b, float r) {\n"
    "    float c = (airShell.y-height)*(r+airShell.x+height);\n"
    "    float delta = b*b-c;\n"
    "    if (delta <= 0.0) return vec2(0);\n"
    "    float root = sqrt(delta);\n"
    "    return vec2(-b-root,-b+root);\n"
    "}\n"
    "float densityAt(int i, vec3 p, float h, float detail, out float crown) {\n"
    "    vec4 shape = deckShape[i];\n"
    "    vec3 q = cloudDomain(i,p);\n"
    "    float rise = shape.y;\n"
    "    float anvil = smoothstep(.68,.91,h)*shape.z;\n"
    "    q += normalize(q)*anvil*210.0;\n"
    "    vec2 profile = cloudProfile(i,p,q);\n"
    "    float billows = cellNoise(q*.0023);\n"
    "    float curl = (billows-.5)*.15;\n"
    "    if (detail > .01) curl += (cellNoise(q*.007)-.5)*.072*detail;\n"
    "    float bottom = smoothstep(0.0,.10,h+curl*.36);\n"
    "    crown = clamp(profile.y + curl*rise + .08*anvil,.46,1.0);\n"
    "    float field = profile.x+curl-(h-.39)*(h-.39)*(.16+.46*rise)+.066*anvil;\n"
    "    return bottom*(1.0-smoothstep(crown-.17,crown,h))*smoothstep(.375,.63,field);\n"
    "}\n"
    "vec3 shade(int i, vec3 p, float h, float density, float visibility, vec3 ray) {\n"
    "    float mu = dot(normalize(p),sunDirection);\n"
    "    float day = smoothstep(-.14,.43,mu);\n"
    "    float dusk = 1.0-smoothstep(.02,.36,abs(mu));\n"
    "    float slope = max(.06,mu);\n"
    "    float attenuation = (1.0-h)*(.38+.62*density)/(slope+.22);\n"
    "    float sun = exp(-attenuation*2.35);\n"
    "    vec3 toSun = p + sunDirection*(.18*deckGeometry[i].y);\n"
    "    float hh = (length(toSun)-airShell.x-deckGeometry[i].x)/deckGeometry[i].y;\n"
    "    if (hh < 1.0 && hh > 0.0 && visibility > .07) {\n"
    "        float cap;\n"
    "        sun *= exp(-1.85*densityAt(i,toSun,hh,0.0,cap));\n"
    "    }\n"
    "    vec3 shadow = mix(vec3(.052,.077,.137),vec3(.435,.55,.71),day);\n"
    "    vec3 top = mix(vec3(.13,.16,.25),vec3(1.05,1.03,.995),day);\n"
    "    top += vec3(1,.48,.175)*.82*dusk;\n"
    "    float contrast = .18+.47*h+.46*sun-.16*density;\n"
    "    vec3 color = mix(shadow,top,clamp(contrast,0.0,1.0));\n"
    "    color *= 1.0-storm*(.62-.45*h);\n"
    "    float forward = pow(max(dot(ray,sunDirection),0.0),14.0);\n"
    "    return color+forward*(day+dusk)*(.06+.28*sun)*vec3(1,.87,.68);\n"
    "}\n"
    "void main() {\n"
    "    vec3 offset = fragPosition-cameraPosition;\n"
    "    vec3 ray = normalize(offset);\n"
    "    float z = texelFetch(texture1,ivec2(gl_FragCoord.xy),0).r;\n"
    "    float limit = viewDepth(z,depthProjection)*gl_FragCoord.w*length(offset);\n"
    "    float r = airShell.x+airShell.y;\n"
    "    float b = ray.y*r;\n"
    "    vec2 ground = chord(0.0,b,r);\n"
    "    if (ground.x > 0.0) limit = min(limit,ground.x);\n"
    "    vec3 eye = vec3(0,r,0);\n"
    "    vec3 intervals[12];\n"
    "    int n = 0;\n"
    "    for (int i=0; i<deckCount; ++i) {\n"
    "        vec4 deck = deckGeometry[i];\n"
    "        vec2 outer = chord(deck.x+deck.y,b,r);\n"
    "        vec2 inner = chord(deck.x,b,r);\n"
    "        // Keep both halves as a ray grazes the base. At a miss, split at\n"
    "        // closest approach so the near sample grid stays continuous.\n"
    "        if (inner.x == inner.y) inner = vec2(-b);\n"
    "        outer = clamp(outer,0.0,limit);\n"
    "        inner = clamp(inner,outer.x,outer.y);\n"
    "        if (inner.x > outer.x) intervals[n++] = vec3(outer.x,inner.x,float(i));\n"
    "        if (outer.y > inner.y) intervals[n++] = vec3(inner.y,outer.y,float(i));\n"
    "    }\n"
    "    if (n == 0) discard;\n"
    "    for (int i=1; i<n; ++i) {\n"
    "        vec3 a = intervals[i];\n"
    "        int j=i;\n"
    "        while (j>0 && intervals[j-1].x>a.x) {\n"
    "            intervals[j]=intervals[j-1];\n"
    "            --j;\n"
    "        }\n"
    "        intervals[j]=a;\n"
    "    }\n"
    "    float jitter = fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));\n"
    "    float transmittance = 1.0;\n"
    "    vec3 radiance = vec3(0);\n"
    "    for (int k=0; k<n && transmittance>.012; ++k) {\n"
    "        vec3 range = intervals[k];\n"
    "        int i = int(range.z);\n"
    "        vec4 deck = deckGeometry[i];\n"
    "        float span = range.y-range.x;\n"
    "        // Keep spacing continuous across grazing rays. Only shorten the final\n"
    "        // interval when the covered length is a fractional sample count.\n"
    "        float scale = mix(.62,1.52,smoothstep(1800.0,9400.0,span));\n"
    "        float steps = clamp(float(raySteps)*scale,6.0,36.0);\n"
    "        if (airShell.y > 24000.0) steps = min(steps,10.0);\n"
    "        float bias = smoothstep(1500.0,7400.0,span)*.82;\n"
    "        float start = range.x;\n"
    "        vec3 layer = vec3(0);\n"
    "        float before = transmittance;\n"
    "        float weightedDepth = 0.0;\n"
    "        for (int j=0; float(j)<steps && transmittance>.012; ++j) {\n"
    "            float fraction = min(1.0,float(j+1)/steps);\n"
    "            float end = range.x + span*mix(fraction,fraction*fraction,bias);\n"
    "            float dt = end-start;\n"
    "            float t = start+dt*(.13+.74*jitter);\n"
    "            start = end;\n"
    "            vec3 p = eye+t*ray;\n"
    "            float h = (length(p)-airShell.x-deck.x)/deck.y;\n"
    "            float crown;\n"
    "            float density = densityAt(i,p,h,1.0-smoothstep(9200.0,38000.0,t),crown);\n"
    "            if (density < .002) continue;\n"
    "            float alpha = 1.0-exp(-density*deck.w*dt*.0080);\n"
    "            float contribution = alpha*transmittance;\n"
    "            layer += contribution*shade(i,p,h/crown,density,transmittance,ray);\n"
    "            weightedDepth += contribution*t;\n"
    "            transmittance *= 1.0-alpha;\n"
    "        }\n"
    "        float weight = before-transmittance;\n"
    "        if (weight > .0001) {\n"
    "            float dist = weightedDepth/weight;\n"
    "            vec2 column = airColumns(ray,dist);\n"
    "            float air = 1.0-exp(-dot(column,vec2(.000016,.000024))-airShell.z*dist);\n"
    "            vec3 rim = scatterColor(ray,column,solarHeight(ray,dist));\n"
    "            radiance += mix(layer,rim*weight,air);\n"
    "        }\n"
    "    }\n"
    "    float alpha = 1.0-transmittance;\n"
    "    if (alpha<.002) discard;\n"
    "    finalColor = vec4(radiance/alpha,alpha);\n"
    "}\n";

static const char *cloudFragmentShader =
    "#version 330\n"
    "in vec3 fragPosition;\n"
    "in vec4 fragColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform sampler2D texture1;\n"
    WORLD_DEPTH_DECODE_GLSL
    "uniform vec2 depthProjection;\n"
    "uniform vec4 colDiffuse;\n"
    "uniform vec3 cameraPosition;\n"
    "uniform vec3 cloudBoxMin;\n"
    "uniform vec3 cloudBoxMax;\n"
    "uniform vec2 windOffset;\n"
    "uniform float cloudCoverage;\n"
    "uniform float cloudOpacity;\n"
    "uniform float stormAmount;\n"
    "uniform float daylight;\n"
    "uniform float drawDistance;\n"
    "uniform vec3 sunDirection;\n"
    "uniform vec3 lightColor;\n"
    "uniform float lightStrength;\n"
    "uniform int raySteps;\n"
    "uniform int lightSteps;\n"
    "uniform float cloudNoiseScale;\n"
    "uniform float cloudStretch;\n"
    "uniform float cloudCellularity;\n"
    "uniform float cloudVerticalDevelopment;\n"
    "uniform float cloudAnvil;\n"
    "uniform float cloudLayerPhase;\n"
    "uniform vec2 windDirection;\n"
    "out vec4 finalColor;\n"
    "vec3 safeDirection(vec3 value) {\n"
    "    return vec3(value.x < 0.0 ? min(value.x, -0.0001) : max(value.x, 0.0001),\n"
    "                value.y < 0.0 ? min(value.y, -0.0001) : max(value.y, 0.0001),\n"
    "                value.z < 0.0 ? min(value.z, -0.0001) : max(value.z, 0.0001));\n"
    "}\n"
    "vec2 boxInterval(vec3 origin, vec3 direction) {\n"
    "    vec3 inverseDirection = 1.0/safeDirection(direction);\n"
    "    vec3 first = (cloudBoxMin - origin)*inverseDirection;\n"
    "    vec3 second = (cloudBoxMax - origin)*inverseDirection;\n"
    "    vec3 nearValues = min(first, second);\n"
    "    vec3 farValues = max(first, second);\n"
    "    return vec2(max(max(nearValues.x, nearValues.y), nearValues.z),\n"
    "                min(min(farValues.x, farValues.y), farValues.z));\n"
    "}\n"
    "float cloudHash3D(vec3 point) {\n"
    "    point = fract(point*0.1031);\n"
    "    point += dot(point, point.yzx + 33.33);\n"
    "    return fract((point.x + point.y)*point.z);\n"
    "}\n"
    "float cloudValueNoise3D(vec3 point) {\n"
    "    vec3 cell = floor(point);\n"
    "    vec3 blend = fract(point);\n"
    "    blend = blend*blend*(3.0 - 2.0*blend);\n"
    "    float z0 = mix(mix(cloudHash3D(cell + vec3(0.0, 0.0, 0.0)),\n"
    "                       cloudHash3D(cell + vec3(1.0, 0.0, 0.0)), blend.x),\n"
    "                   mix(cloudHash3D(cell + vec3(0.0, 1.0, 0.0)),\n"
    "                       cloudHash3D(cell + vec3(1.0, 1.0, 0.0)), blend.x),\n"
    "                   blend.y);\n"
    "    float z1 = mix(mix(cloudHash3D(cell + vec3(0.0, 0.0, 1.0)),\n"
    "                       cloudHash3D(cell + vec3(1.0, 0.0, 1.0)), blend.x),\n"
    "                   mix(cloudHash3D(cell + vec3(0.0, 1.0, 1.0)),\n"
    "                       cloudHash3D(cell + vec3(1.0, 1.0, 1.0)), blend.x),\n"
    "                   blend.y);\n"
    "    return mix(z0, z1, blend.z);\n"
    "}\n"
    "vec2 cloudCoordinates(vec3 point) {\n"
    "    vec2 warped = point.xz;\n"
    "    vec2 direction = normalize(windDirection + vec2(0.0001));\n"
    "    vec2 perpendicular = vec2(-direction.y, direction.x);\n"
    "    float along = dot(warped, direction)*mix(1.0, 0.20, cloudStretch);\n"
    "    float across = dot(warped, perpendicular)*mix(1.0, 2.35, cloudStretch);\n"
    "    vec2 shaped = direction*along + perpendicular*across;\n"
    "    vec2 phase = vec2(cloudLayerPhase*17.3, cloudLayerPhase*-11.7);\n"
    "    return shaped - windOffset + phase;\n"
    "}\n"
    "float cloudColumnShape(vec3 point) {\n"
    "    vec2 drifted = cloudCoordinates(point);\n"
    "    float scale = max(cloudNoiseScale, 0.10);\n"
    "    vec4 broad = texture(texture0, drifted*(0.0038*scale));\n"
    "    vec4 billow = texture(texture0,\n"
    "        drifted*(0.0105*scale) + vec2(0.17, 0.43));\n"
    "    return broad.r*0.50 + billow.g*0.35 + billow.a*0.15;\n"
    "}\n"
    "vec4 cloudNoiseLayers(vec3 point) {\n"
    "    vec2 drifted = cloudCoordinates(point);\n"
    "    vec2 direction = normalize(windDirection + vec2(0.0001));\n"
    "    vec2 perpendicular = vec2(-direction.y, direction.x);\n"
    "    float scale = max(cloudNoiseScale, 0.10);\n"
    "    vec4 broad = texture(texture0, drifted*(0.0038*scale));\n"
    "    vec4 billow = texture(texture0,\n"
    "        drifted*(0.0105*scale) + vec2(0.17, 0.43));\n"
    "    vec2 finePoint = drifted + vec2(point.y*0.37, point.y*0.21);\n"
    "    vec4 fine = texture(texture0,\n"
    "        finePoint*(0.0290*scale) + vec2(0.61, 0.09));\n"
    "    vec2 worldSide = point.xz - windOffset;\n"
    "    float sideAlong = dot(worldSide, direction);\n"
    "    float sideAcross = dot(worldSide, perpendicular);\n"
    "    vec2 sidePoint = vec2(sideAcross*0.70 + sideAlong*0.20 +\n"
    "                              point.y*0.41,\n"
    "                              sideAlong*0.65 - sideAcross*0.18 -\n"
    "                              point.y*0.33);\n"
    "    vec4 side = texture(texture0,\n"
    "        sidePoint*(0.0135*scale) + vec2(0.29, 0.71));\n"
    "    vec3 volumePoint = vec3(drifted.x*(0.020*scale),\n"
    "                            point.y*(0.043*scale) +\n"
    "                            cloudLayerPhase*5.7,\n"
    "                            drifted.y*(0.020*scale));\n"
    "    float volumeShape = cloudValueNoise3D(volumePoint);\n"
    "    float macroShape = broad.r*0.42 + volumeShape*0.58;\n"
    "    float roundedBillow = billow.g*0.56 + side.g*0.44;\n"
    "    float edgeDetail = fine.b*0.58 + side.b*0.42;\n"
    "    float cells = billow.a*0.56 + side.a*0.44;\n"
    "    return vec4(macroShape, roundedBillow, edgeDetail, cells);\n"
    "}\n"
    "float cloudDensitySample(vec3 point, out vec4 noiseLayers) {\n"
    "    float layerDepth = max(cloudBoxMax.y - cloudBoxMin.y, 0.001);\n"
    "    float height = clamp((point.y - cloudBoxMin.y)/\n"
    "                         layerDepth, 0.0, 1.0);\n"
    "    float bottom = smoothstep(0.0, 0.10, height);\n"
    "    float top = 1.0 - smoothstep(0.70, 0.98, height);\n"
    "    float sheetShape = bottom*top;\n"
    "    vec3 columnPoint = vec3(point.x, cloudBoxMin.y + layerDepth*0.22,\n"
    "                            point.z);\n"
    "    float column = cloudColumnShape(columnPoint);\n"
    "    // Give each cloud a separate footprint and a rounded, varying crown.\n"
    "    float strength = smoothstep(0.35, 0.62, column);\n"
    "    float base = 0.03 + 0.16*(1.0 - strength);\n"
    "    float crown = 0.30 + 0.69*strength;\n"
    "    float tower = smoothstep(base, base + 0.14, height)*\n"
    "                  (1.0 - smoothstep(crown - 0.24, crown, height));\n"
    "    float verticalShape = mix(sheetShape, tower, cloudVerticalDevelopment);\n"
    "    float anvilBand = smoothstep(0.60, 0.75, height)*\n"
    "                      (1.0 - smoothstep(0.91, 1.0, height));\n"
    "    float anvilShape = 0.0;\n"
    "    if (cloudAnvil > 0.01) {\n"
    "        vec3 anvilPoint = vec3(point.x*0.62, point.y, point.z*0.62);\n"
    "        float anvilNoise = cloudColumnShape(anvilPoint);\n"
    "        anvilShape = anvilBand*smoothstep(0.38, 0.59, anvilNoise);\n"
    "    }\n"
    "    verticalShape = max(verticalShape, anvilShape*cloudAnvil*0.88);\n"
    "    noiseLayers = cloudNoiseLayers(point);\n"
    "    float cellular = mix(noiseLayers.y, noiseLayers.w,\n"
    "                         cloudCellularity);\n"
    "    float noiseValue = noiseLayers.x*0.55 + noiseLayers.y*0.31 +\n"
    "                       cellular*0.14;\n"
    "    float threshold = mix(0.70, 0.43, clamp(cloudCoverage, 0.0, 1.0));\n"
    "    threshold -= stormAmount*0.06;\n"
    "    threshold += cloudVerticalDevelopment*(0.12 - strength*0.18 + height*0.08);\n"
    "    threshold -= cloudAnvil*anvilBand*0.12;\n"
    "    float coarse = smoothstep(threshold - 0.080, threshold + 0.105,\n"
    "                              noiseValue);\n"
    "    float erosion = mix(noiseLayers.z, noiseLayers.w,\n"
    "                        0.20 + cloudCellularity*0.42);\n"
    "    float density = clamp(coarse - (1.0 - erosion)*\n"
    "                          (1.0 - coarse)*0.58, 0.0, 1.0);\n"
    "    density = smoothstep(0.035, 0.72, density);\n"
    "    float upperBillow = mix(1.0, smoothstep(0.20, 0.66,\n"
    "        noiseLayers.y*0.68 + noiseLayers.w*0.32),\n"
    "        cloudVerticalDevelopment*height*0.68);\n"
    "    float baseWeight = mix(0.82, 1.12, 1.0 - height);\n"
    "    density *= upperBillow;\n"
    "    return clamp(density*verticalShape*baseWeight, 0.0, 1.0);\n"
    "}\n"
    "float cloudDensity(vec3 point) {\n"
    "    vec4 noiseLayers;\n"
    "    return cloudDensitySample(point, noiseLayers);\n"
    "}\n"
    "float cloudLight(vec3 point) {\n"
    "    float obstruction = 0.0;\n"
    "    vec3 direction = normalize(sunDirection);\n"
    "    for (int index = 0; index < 4; index++) {\n"
    "        if (index >= lightSteps) break;\n"
    "        float distanceAlongLight = 2.8 + float(index)*4.6;\n"
    "        obstruction += cloudDensity(point + direction*distanceAlongLight)*\n"
    "                       mix(1.0, 0.72, float(index)/3.0);\n"
    "    }\n"
    "    return exp(-obstruction*0.74);\n"
    "}\n"
    "float cloudPhase(float cosineAngle) {\n"
    "    float forwardG = 0.56;\n"
    "    float backG = -0.20;\n"
    "    float forward = (1.0 - forwardG*forwardG)/\n"
    "        pow(1.0 + forwardG*forwardG - 2.0*forwardG*cosineAngle, 1.5);\n"
    "    float backward = (1.0 - backG*backG)/\n"
    "        pow(1.0 + backG*backG - 2.0*backG*cosineAngle, 1.5);\n"
    "    return clamp((forward*0.72 + backward*0.28)*0.18, 0.08, 1.35);\n"
    "}\n"
    "float cloudRayJitter(vec2 pixel) {\n"
    "    return fract(52.9829189*fract(dot(pixel,\n"
    "        vec2(0.06711056, 0.00583715)) + cloudLayerPhase*0.173));\n"
    "}\n"
    "void main() {\n"
    "    vec3 rayDirection = normalize(fragPosition - cameraPosition);\n"
    "    vec2 interval = boxInterval(cameraPosition, rayDirection);\n"
    "    float nearDistance = max(interval.x, 0.0);\n"
    "    float farDistance = interval.y;\n"
    "    if (farDistance <= nearDistance) discard;\n"
    "    float horizontalRange = nearDistance*length(rayDirection.xz);\n"
    "    if (horizontalRange >= drawDistance) discard;\n"
    "    bool cameraInside = all(greaterThanEqual(cameraPosition, cloudBoxMin)) &&\n"
    "                        all(lessThanEqual(cameraPosition, cloudBoxMax));\n"
    "    // A grazing ray can travel hundreds of blocks within a thin layer.\n"
    "    // March only the part within the circular footprint, once per pixel.\n"
    "    float surfaceDistance = length(fragPosition - cameraPosition);\n"
    "    if (!cameraInside && surfaceDistance > (nearDistance + farDistance)*0.5) discard;\n"
    "    // Preserve nearby terrain in a dense layer without thinning the sky.\n"
    "    float terrainFade = 1.0;\n"
    "    if (depthProjection.y < 0.0) {\n"
    "        float z = texelFetch(texture1, ivec2(gl_FragCoord.xy), 0).r;\n"
    "        float depth = viewDepth(z, depthProjection);\n"
    "        float terrainDistance = depth*gl_FragCoord.w*surfaceDistance;\n"
    "        farDistance = min(farDistance, terrainDistance);\n"
    "        if (farDistance <= nearDistance) discard;\n"
    "        terrainFade = smoothstep(0.0, 128.0, terrainDistance);\n"
    "    }\n"
    "    farDistance = min(farDistance, drawDistance/max(length(rayDirection.xz), 0.001));\n"
    "    float segmentLength = farDistance - nearDistance;\n"
    "    // Concentrate samples near the eye on long paths through the cloud.\n"
    "    // Short vertical paths still use an even spacing.\n"
    "    float bias = 0.92*smoothstep(40.0, 240.0, segmentLength);\n"
    "    float jitter = cloudRayJitter(floor(gl_FragCoord.xy));\n"
    "    float start = nearDistance;\n"
    "    float accumulatedAlpha = 0.0;\n"
    "    vec3 accumulatedColor = vec3(0.0);\n"
    "    float extinction = mix(0.045, 0.096, cloudOpacity) + cloudVerticalDevelopment*0.025;\n"
    "    float viewSun = dot(rayDirection, normalize(sunDirection));\n"
    "    float phase = cloudPhase(viewSun);\n"
    "    for (int index = 0; index < 24; index++) {\n"
    "        if (index >= raySteps || accumulatedAlpha > 0.985) break;\n"
    "        float t = float(index + 1)/float(raySteps);\n"
    "        float end = nearDistance + segmentLength*mix(t, t*t, bias);\n"
    "        float stepLength = end - start;\n"
    "        float travel = start + 0.5*jitter*stepLength;\n"
    "        vec3 point = cameraPosition + rayDirection*travel;\n"
    "        vec3 farPoint = cameraPosition + rayDirection*(travel + stepLength*0.5);\n"
    "        start = end;\n"
    "        float edgeFade = 1.0 - smoothstep(drawDistance*0.72, drawDistance,\n"
    "                                           length(point.xz - cameraPosition.xz));\n"
    "        vec4 nearNoise;\n"
    "        vec4 farNoise;\n"
    "        float nearDensity = cloudDensitySample(point, nearNoise);\n"
    "        float farDensity = cloudDensitySample(farPoint, farNoise);\n"
    "        float density = (nearDensity + farDensity)*0.5*edgeFade;\n"
    "        vec4 localNoise = (nearNoise + farNoise)*0.5;\n"
    "        if (density > 0.015) {\n"
    "            float transmission = cloudLight((point + farPoint)*0.5);\n"
    "            float sampleAlpha = 1.0 - exp(-density*stepLength*extinction);\n"
    "            float layerHeight = clamp((point.y - cloudBoxMin.y)/\n"
    "                max(cloudBoxMax.y - cloudBoxMin.y, 0.001), 0.0, 1.0);\n"
    "            float powder = 1.0 - exp(-density*2.8);\n"
    "            vec3 shadowColor = mix(vec3(0.40, 0.47, 0.58),\n"
    "                                   colDiffuse.rgb, 0.42);\n"
    "            float ambient = 0.50 + daylight*0.14 + layerHeight*0.12;\n"
    "            vec3 sampleColor = shadowColor*ambient;\n"
    "            float multipleScatter = 0.07 + powder*0.09 +\n"
    "                                    daylight*0.05;\n"
    "            sampleColor += colDiffuse.rgb*multipleScatter;\n"
    "            float lobeExposure = smoothstep(0.24, 0.76,\n"
    "                localNoise.y*0.68 + localNoise.z*0.32);\n"
    "            sampleColor *= mix(0.76, 1.12, lobeExposure);\n"
    "            vec3 directColor = colDiffuse.rgb*lightColor;\n"
    "            float direct = transmission*(0.32 + powder*0.48)*\n"
    "                           (0.52 + phase*0.68)*\n"
    "                           (0.58 + lightStrength*0.30);\n"
    "            sampleColor += directColor*direct;\n"
    "            float silverLining = transmission*(1.0 - powder)*phase*0.42;\n"
    "            sampleColor += lightColor*silverLining;\n"
    "            float remaining = 1.0 - accumulatedAlpha;\n"
    "            accumulatedColor += remaining*sampleColor*sampleAlpha;\n"
    "            accumulatedAlpha += remaining*sampleAlpha;\n"
    "        }\n"
    "    }\n"
    "    float rawAlpha = accumulatedAlpha;\n"
    "    // Fade even optically thick rain clouds into the distant sky.\n"
    "    float haze = smoothstep(drawDistance*0.35, drawDistance, horizontalRange);\n"
    "    accumulatedAlpha *= colDiffuse.a*fragColor.a*(1.0 - haze)*terrainFade;\n"
    "    // Fading layers must reach zero even along optically thick sightlines.\n"
    "    accumulatedAlpha *= smoothstep(0.0, 0.16, cloudOpacity);\n"
    "    if (accumulatedAlpha < 0.008) discard;\n"
    "    vec3 color = accumulatedColor/max(rawAlpha, 0.001);\n"
    "    color = mix(color, color*vec3(0.72, 0.76, 0.84), stormAmount*0.34);\n"
    "    color *= 0.78 + daylight*0.22;\n"
    "    finalColor = vec4(color, clamp(accumulatedAlpha, 0.0, 0.96));\n"
    "}\n";

static uint32_t CloudNoiseHash(int x, int y)
{
    uint32_t hash = (uint32_t)x*0x8da6b343u ^ (uint32_t)y*0xd8163841u;
    hash ^= hash >> 13;
    hash *= 0x85ebca6bu;
    hash ^= hash >> 16;
    return hash;
}

static float CloudNoiseLattice(int x, int y, int period)
{
    x %= period;
    y %= period;
    if (x < 0) x += period;
    if (y < 0) y += period;
    return (float)(CloudNoiseHash(x, y) & 0x00ffffffu)/16777215.0f;
}

static float CloudValueNoise(float x, float y, int period)
{
    int x0 = (int)floorf(x);
    int y0 = (int)floorf(y);
    float tx = x - (float)x0;
    float ty = y - (float)y0;
    tx = tx*tx*(3.0f - 2.0f*tx);
    ty = ty*ty*(3.0f - 2.0f*ty);
    float a = Lerp(CloudNoiseLattice(x0, y0, period),
                   CloudNoiseLattice(x0 + 1, y0, period), tx);
    float b = Lerp(CloudNoiseLattice(x0, y0 + 1, period),
                   CloudNoiseLattice(x0 + 1, y0 + 1, period), tx);
    return Lerp(a, b, ty);
}

static float CloudCellularNoise(float x, float y, int period)
{
    int baseX = (int)floorf(x);
    int baseY = (int)floorf(y);
    float nearestSquared = 4.0f;
    for (int offsetY = -1; offsetY <= 1; offsetY++) {
        for (int offsetX = -1; offsetX <= 1; offsetX++) {
            int cellX = baseX + offsetX;
            int cellY = baseY + offsetY;
            int wrappedX = cellX % period;
            int wrappedY = cellY % period;
            if (wrappedX < 0) wrappedX += period;
            if (wrappedY < 0) wrappedY += period;
            float featureX = (float)cellX + 0.14f +
                CloudNoiseLattice(wrappedX, wrappedY, period)*0.72f;
            float featureY = (float)cellY + 0.14f +
                CloudNoiseLattice(wrappedX + 37, wrappedY - 19, period)*0.72f;
            float dx = x - featureX;
            float dy = y - featureY;
            nearestSquared = fminf(nearestSquared, dx*dx + dy*dy);
        }
    }
    return 1.0f - Clamp(sqrtf(nearestSquared)/0.92f, 0.0f, 1.0f);
}

static Texture2D MakeCloudNoiseTexture(void)
{
    enum { CLOUD_NOISE_SIZE = 128 };
    Color *pixels = malloc(sizeof(*pixels)*CLOUD_NOISE_SIZE*CLOUD_NOISE_SIZE);
    if (!pixels) return (Texture2D){ 0 };

    /* RGBA stores macro shape, billows, erosion detail, and cellular lobes. */
    for (int y = 0; y < CLOUD_NOISE_SIZE; y++) {
        for (int x = 0; x < CLOUD_NOISE_SIZE; x++) {
            float nx = (float)x/(float)CLOUD_NOISE_SIZE;
            float ny = (float)y/(float)CLOUD_NOISE_SIZE;
            float macro = CloudValueNoise(nx*4.0f, ny*4.0f, 4)*0.68f +
                          CloudValueNoise(nx*8.0f, ny*8.0f, 8)*0.32f;
            float billow = CloudValueNoise(nx*8.0f, ny*8.0f, 8)*0.56f +
                           CloudValueNoise(nx*16.0f, ny*16.0f, 16)*0.29f +
                           CloudValueNoise(nx*32.0f, ny*32.0f, 32)*0.15f;
            float detail = CloudValueNoise(nx*16.0f, ny*16.0f, 16)*0.50f +
                           CloudValueNoise(nx*32.0f, ny*32.0f, 32)*0.31f +
                           CloudValueNoise(nx*64.0f, ny*64.0f, 64)*0.19f;
            float cellular = CloudCellularNoise(nx*12.0f, ny*12.0f, 12);
            pixels[y*CLOUD_NOISE_SIZE + x] = (Color){
                (unsigned char)Clamp(macro*255.0f, 0.0f, 255.0f),
                (unsigned char)Clamp(billow*255.0f, 0.0f, 255.0f),
                (unsigned char)Clamp(detail*255.0f, 0.0f, 255.0f),
                (unsigned char)Clamp(cellular*255.0f, 0.0f, 255.0f)
            };
        }
    }

    Image image = {
        .data = pixels,
        .width = CLOUD_NOISE_SIZE,
        .height = CLOUD_NOISE_SIZE,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    Texture2D texture = LoadTextureFromImage(image);
    free(pixels);
    if (texture.id != 0) {
        SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);
    }
    return texture;
}

void UnloadCloudRenderResources(void)
{
    if (cloudModel.meshCount > 0) UnloadModel(cloudModel);
    if (cloudResources.noiseTexture.id != 0) {
        UnloadTexture(cloudResources.noiseTexture);
    }
    if (cloudResources.shader.id != 0) UnloadShader(cloudResources.shader);
    if (cloudResources.sphere.id) UnloadShader(cloudResources.sphere);
    planetClouds = (PlanetCloudMotion){0};
    cloudModel = (Model){ 0 };
    cloudResources = (CloudRenderResources){ 0 };
    cloudMotion = (WeatherCloudMotionState){ 0 };
    cloudTransitions = (WeatherCloudTransitionState){ 0 };
    cloudWeatherMotion = (CloudWeatherVisualMotion){ 0 };
}

Model LoadCloudModel(void)
{
    UnloadCloudRenderResources();
    cloudResources.shader = LoadShaderFromMemory(cloudVertexShader,
                                                  cloudFragmentShader);
    if (cloudResources.shader.id == 0) return (Model){ 0 };

#define CLOUD_LOCATION(field, name) \
    cloudResources.field = GetShaderLocation(cloudResources.shader, name)
    CLOUD_LOCATION(cameraPositionLoc, "cameraPosition");
    CLOUD_LOCATION(depthProjectionLoc, "depthProjection");
    CLOUD_LOCATION(boxMinLoc, "cloudBoxMin");
    CLOUD_LOCATION(boxMaxLoc, "cloudBoxMax");
    CLOUD_LOCATION(windOffsetLoc, "windOffset");
    CLOUD_LOCATION(coverageLoc, "cloudCoverage");
    CLOUD_LOCATION(opacityLoc, "cloudOpacity");
    CLOUD_LOCATION(stormLoc, "stormAmount");
    CLOUD_LOCATION(daylightLoc, "daylight");
    CLOUD_LOCATION(drawDistanceLoc, "drawDistance");
    CLOUD_LOCATION(sunDirectionLoc, "sunDirection");
    CLOUD_LOCATION(lightColorLoc, "lightColor");
    CLOUD_LOCATION(lightStrengthLoc, "lightStrength");
    CLOUD_LOCATION(rayStepsLoc, "raySteps");
    CLOUD_LOCATION(lightStepsLoc, "lightSteps");
    CLOUD_LOCATION(noiseScaleLoc, "cloudNoiseScale");
    CLOUD_LOCATION(stretchLoc, "cloudStretch");
    CLOUD_LOCATION(cellularityLoc, "cloudCellularity");
    CLOUD_LOCATION(verticalDevelopmentLoc, "cloudVerticalDevelopment");
    CLOUD_LOCATION(anvilLoc, "cloudAnvil");
    CLOUD_LOCATION(layerPhaseLoc, "cloudLayerPhase");
    CLOUD_LOCATION(windDirectionLoc, "windDirection");
#undef CLOUD_LOCATION
    if (cloudResources.cameraPositionLoc < 0 || cloudResources.boxMinLoc < 0 ||
        cloudResources.boxMaxLoc < 0 || cloudResources.windOffsetLoc < 0 ||
        cloudResources.coverageLoc < 0 || cloudResources.opacityLoc < 0 ||
        cloudResources.stormLoc < 0 || cloudResources.daylightLoc < 0 ||
        cloudResources.drawDistanceLoc < 0 || cloudResources.sunDirectionLoc < 0 ||
        cloudResources.lightColorLoc < 0 || cloudResources.lightStrengthLoc < 0 ||
        cloudResources.rayStepsLoc < 0 || cloudResources.lightStepsLoc < 0 ||
        cloudResources.noiseScaleLoc < 0 || cloudResources.stretchLoc < 0 ||
        cloudResources.cellularityLoc < 0 ||
        cloudResources.verticalDevelopmentLoc < 0 ||
        cloudResources.anvilLoc < 0 || cloudResources.layerPhaseLoc < 0 ||
        cloudResources.windDirectionLoc < 0 || cloudResources.depthProjectionLoc < 0) {
        UnloadCloudRenderResources();
        return (Model){ 0 };
    }

    cloudResources.noiseTexture = MakeCloudNoiseTexture();
    if (cloudResources.noiseTexture.id == 0) {
        UnloadCloudRenderResources();
        return (Model){ 0 };
    }

    Model model = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    if (model.meshCount <= 0 || model.materialCount <= 0) {
        if (model.meshCount > 0) UnloadModel(model);
        UnloadCloudRenderResources();
        return (Model){ 0 };
    }
    model.materials[0].shader = cloudResources.shader;
    SetMaterialTexture(&model.materials[0], MATERIAL_MAP_DIFFUSE,
                       cloudResources.noiseTexture);
    cloudResources.sphere = LoadShaderFromMemory(cloudVertexShader, planetCloudShader);
    cloudResources.ready = true;
    return model;
}

static Color WeatherCloudColor(const WeatherVisualState *visual, Color tint)
{
    float daylight = visual ? visual->daylight : 0.5f;
    float storm = visual ? visual->stormDarkening : 0.0f;
    float snow = visual ? visual->snowFraction : 0.0f;
    Color cloud = ColorLerp((Color){ 142, 156, 181, 255 },
                            (Color){ 244, 247, 250, 255 }, daylight);
    cloud = ColorLerp(cloud, (Color){ 72, 80, 96, 255 }, storm * 0.72f);
    cloud = ColorLerp(cloud, (Color){ 224, 232, 240, 255 }, snow * 0.36f);
    return ColorLerp(cloud, tint, 0.07f);
}

static Color WeatherCloudLayerColor(const WeatherVisualState *visual,
                                    WeatherCloudGenus genus, Color tint)
{
    Color color = WeatherCloudColor(visual, tint);
    if (genus >= WEATHER_CLOUD_GENUS_CIRRUS &&
        genus <= WEATHER_CLOUD_GENUS_CIRROSTRATUS) {
        color = ColorLerp(color, (Color){ 244, 247, 250, 255 }, 0.24f);
    } else if (genus == WEATHER_CLOUD_GENUS_NIMBOSTRATUS ||
               genus == WEATHER_CLOUD_GENUS_CUMULONIMBUS) {
        color = ColorLerp(color, (Color){ 76, 84, 101, 255 },
                          visual ? visual->stormDarkening * 0.34f + 0.10f : 0.10f);
    }
    return color;
}

// Keep the departure cloud field advecting while the simulated observer
// is in vacuum. A different world or a cold load must not inherit it.
static void SyncHomeClouds(void)
{
    uint64_t generation = WorldCurrentGeneration();
    if (planetClouds.generation == generation) return;
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    bool handoff = planetClouds.generation+1 == generation && planetClouds.seed == world.seed &&
        ((world.kind == WORLD_SURFACE_HOME && planetClouds.kind == WORLD_SURFACE_NONE) ||
         (world.kind == WORLD_SURFACE_NONE && planetClouds.kind == WORLD_SURFACE_HOME));
    if (!handoff) planetClouds = (PlanetCloudMotion){0};
    planetClouds.generation = generation;
    planetClouds.seed = world.seed;
    planetClouds.kind = world.kind;
}

WeatherVisualState HomeOrbitWeather(void)
{
    SyncHomeClouds();
    return planetClouds.weather;
}

// Stage one snapshot before any receivers are shaded. The world and cloud
// passes must use the same coverage, transition weights and wind displacement.
void PreparePlanetClouds(const Camera3D *camera, const WeatherVisualState *weather,
                         double simulationTime, float visualDt, WorldLightingState *lighting)
{
    if (!lighting) return;
    lighting->clouds = (WorldCloudField){0};
    if (!camera || !weather || !weather->metricClouds || !weather->active ||
        lighting->seaRadius <= 0 || !cloudResources.sphere.id ||
        cloudResources.sphere.id == rlGetShaderIdDefault()) return;
    SyncHomeClouds();
    planetClouds.weather = *weather;
    WeatherCloudMotionAdvance(&planetClouds.wind, simulationTime, weather->windAngle,
                              4.0f + 26.0f*weather->windDrift);
    WeatherCloudRenderLayers layers;
    WeatherCloudTransitionAdvance(&planetClouds.layers, weather, simulationTime,
                                  visualDt, &layers);
    if (!layers.count) return;
    SurfaceFrame frame = SurfaceFrameAtMapCoordinates(
        0, WorldSurfaceMapOriginX() + (double)camera->position.x,
        WorldSurfaceMapOriginZ() + (double)camera->position.z, 0);
    WorldCloudField *clouds = &lighting->clouds;
    clouds->east = frame.east;
    clouds->up = frame.up;
    clouds->north = frame.north;
    for (unsigned j = 0; j < layers.count; ++j) {
        const WeatherCloudVisualLayer *layer = &layers.layers[j];
        if (layer->opacity < .005f || layer->thickness < 4) continue;
        int i = clouds->count++;
        clouds->geometry[i] = (Vector4){layer->baseHeight,layer->thickness,
                                        layer->coverage,layer->opacity};
        clouds->shape[i] = (Vector4){layer->noiseScale,layer->verticalDevelopment,
                                     layer->anvil,layer->stretch};
        float phase = layer->genus * 2578.0f;
        clouds->drift[i] = (Vector3){
            phase - (float)(planetClouds.wind.offsetX*layer->driftScale),
            phase*1.37f,
            phase*.73f - (float)(planetClouds.wind.offsetZ*layer->driftScale)
        };
    }
}

void DrawPlanetClouds(const Camera3D *camera, const WorldLightingState *lighting,
                      int steps, float storm)
{
    if (!lighting || lighting->clouds.count < 1) return;
    Texture2D depth = WorldRendererResolveCloudDepth();
    if (!depth.id) return;
    Shader shader = cloudResources.sphere;
    Matrix projection = rlGetMatrixProjection();
    Vector2 depthProjection = { projection.m10, projection.m14 };
    const float air[] = {lighting->seaRadius, camera->position.y - HOME_SEA_LEVEL,
                         lighting->weatherExtinction};
    SetShaderValue(shader, GetShaderLocation(shader, "depthProjection"),
                   &depthProjection, SHADER_UNIFORM_VEC2);
    SetShaderValue(shader, GetShaderLocation(shader, "airShell"), air, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "cameraPosition"),
                   &camera->position, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "sunDirection"),
                   &lighting->sunDirection, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "raySteps"), &steps, SHADER_UNIFORM_INT);
    SetShaderValue(shader, GetShaderLocation(shader, "storm"), &storm, SHADER_UNIFORM_FLOAT);
    BindCloudField(shader, lighting);

    // Use the interior faces only to interpolate eye rays. All intersections
    // happen in the shader, clipped against the resolved opaque depth.
    Material *material = &cloudModel.materials[0];
    material->shader = shader;
    SetMaterialTexture(material, MATERIAL_MAP_METALNESS, depth);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableDepthTest();
    rlDisableBackfaceCulling();
    PerfRecordDrawCall(PERF_DRAW_CLOUD);
    // In orbit the near plane is measured in tens of kilometres. Keep the
    // ray interpolation box beyond it while retaining metric depth decoding.
    DrawModel(cloudModel, camera->position, fmaxf(128, -projection.m14*2), WHITE);
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
    rlEnableDepthMask();
    SetMaterialTexture(material, MATERIAL_MAP_METALNESS, (Texture2D){0});
    material->shader = cloudResources.shader;
}

void DrawClouds(const Camera3D *camera, Color tint, double simulationTime,
                float visualDt,
                const WeatherVisualState *weatherVisual,
                const EnvironmentPresentationState *presentation,
                const WorldLightingState *lighting)
{
    if (!camera || !weatherVisual || !weatherVisual->active ||
        !isfinite(simulationTime) ||
        !cloudResources.ready || cloudModel.meshCount <= 0) {
        return;
    }

    if (weatherVisual->metricClouds) {
        DrawPlanetClouds(camera, lighting, presentation ? presentation->cloudRaySteps : 12,
                         weatherVisual->stormDarkening);
        return;
    }
    float driftSpeed = WeatherCloudVisualDriftSpeed(weatherVisual->windDrift);
    WeatherCloudMotionAdvance(&cloudMotion, simulationTime,
                              weatherVisual->windAngle, driftSpeed);
    WeatherCloudRenderLayers renderLayers;
    WeatherCloudTransitionAdvance(&cloudTransitions, weatherVisual,
                                  simulationTime, visualDt, &renderLayers);
    AdvanceCloudWeatherVisualMotion(&cloudWeatherMotion, visualDt,
                                    weatherVisual);
    if (renderLayers.count == 0u) return;
    WeatherVisualState renderWeather = *weatherVisual;
    renderWeather.daylight = cloudWeatherMotion.daylight;
    renderWeather.stormDarkening = cloudWeatherMotion.storm;
    renderWeather.snowFraction = cloudWeatherMotion.snow;
    renderWeather.cloudOpacity = cloudWeatherMotion.cloudOpacity;

    int gridRadius = 2;
    int raySteps = 12;
    int lightSteps = 2;
    float presentationOpacity = weatherVisual->cloudOpacity;
    if (presentation) {
        gridRadius = (int)roundf((presentation->cloudDistanceScale - 0.72f) / 0.14f);
        if (gridRadius < 1) gridRadius = 1;
        if (gridRadius > 3) gridRadius = 3;
        raySteps = presentation->cloudRaySteps;
        lightSteps = presentation->cloudLightSteps;
        presentationOpacity = presentation->cloudOpacity;
    }
    raySteps = raySteps < 6 ? 6 : (raySteps > 24 ? 24 : raySteps);
    lightSteps = lightSteps < 1 ? 1 : (lightSteps > 4 ? 4 : lightSteps);
    float baseDistance = 120.0f + (float)gridRadius*60.0f;
    float altitudeReference = weatherVisual->cloudAltitudeReference;
    if (!isfinite(altitudeReference) || !isfinite(camera->position.x) ||
        !isfinite(camera->position.y) || !isfinite(camera->position.z)) return;
    Vector3 sunDirection = lighting ? lighting->sunDirection :
                           (Vector3){ 0.32f, 0.88f, 0.18f };
    Color sun = lighting ? lighting->sunColor : WHITE;
    Vector3 lightColor = {
        (float)sun.r/255.0f,
        (float)sun.g/255.0f,
        (float)sun.b/255.0f
    };
    float lightStrength = lighting ? Clamp(lighting->directStrength, 0.0f, 2.0f) :
                                     renderWeather.daylight;
    float storm = Clamp(renderWeather.stormDarkening, 0.0f, 1.0f);
    float daylight = Clamp(renderWeather.daylight, 0.0f, 1.0f);
    float opacityRatio = renderWeather.cloudOpacity > 0.001f ?
        presentationOpacity / renderWeather.cloudOpacity : 1.0f;
    Vector2 windDirection = {
        cloudMotion.directionX, cloudMotion.directionZ
    };

    Texture2D depth = WorldRendererResolveCloudDepth();
    Matrix projection = rlGetMatrixProjection();
    Vector2 depthProjection = depth.id ? (Vector2){projection.m10, projection.m14} : (Vector2){0};
    SetMaterialTexture(&cloudModel.materials[0], MATERIAL_MAP_METALNESS, depth);
    SetShaderValue(cloudResources.shader, cloudResources.depthProjectionLoc,
                   &depthProjection, SHADER_UNIFORM_VEC2);
    BeginBlendMode(BLEND_ALPHA);
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    for (unsigned reverse = renderLayers.count; reverse > 0u; reverse--) {
        unsigned index = reverse - 1u;
        const WeatherCloudVisualLayer *layer = &renderLayers.layers[index];
        if (!isfinite(layer->coverage) || layer->coverage <= 0.025f ||
            !isfinite(layer->baseHeight) || !isfinite(layer->thickness) ||
            !isfinite(layer->opacity)) {
            continue;
        }
        float cloudBottom = altitudeReference + layer->baseHeight;
        float cloudThickness = fmaxf(layer->thickness, 4.0f);
        // Higher decks need a wider footprint to remain visible near the horizon.
        float drawDistance = baseDistance + 3.0f*layer->baseHeight;
        Vector3 boxMin = {
            camera->position.x - drawDistance,
            cloudBottom,
            camera->position.z - drawDistance
        };
        Vector3 boxMax = {
            camera->position.x + drawDistance,
            cloudBottom + cloudThickness,
            camera->position.z + drawDistance
        };
        Vector3 center = Vector3Scale(Vector3Add(boxMin, boxMax), 0.5f);
        Vector3 scale = Vector3Subtract(boxMax, boxMin);
        float layerDrift = fmaxf(layer->driftScale, 0.1f);
        Vector2 windOffset = {
            (float)(cloudMotion.offsetX * (double)layerDrift),
            (float)(cloudMotion.offsetZ * (double)layerDrift)
        };
        float coverage = Clamp(layer->coverage, 0.0f, 1.0f);
        float opacity = Clamp(layer->opacity * opacityRatio, 0.0f, 1.0f);
        float layerStorm = storm;
        if (layer->genus >= WEATHER_CLOUD_GENUS_CIRRUS &&
            layer->genus <= WEATHER_CLOUD_GENUS_CIRROSTRATUS) {
            layerStorm *= 0.28f;
        }
        int layerRaySteps = (int)roundf((float)raySteps *
            (0.54f + layer->opacity * 0.18f +
             layer->verticalDevelopment * 0.30f));
        if (layer->verticalDevelopment >= 0.55f) layerRaySteps = raySteps;
        if (layerRaySteps < 4) layerRaySteps = 4;
        if (layerRaySteps > raySteps) layerRaySteps = raySteps;
        int layerLightSteps = layer->opacity < 0.42f ? 1 : lightSteps;
        float noiseScale = fmaxf(layer->noiseScale, 0.10f);
        float stretch = Clamp(layer->stretch, 0.0f, 1.0f);
        float cellularity = Clamp(layer->cellularity, 0.0f, 1.0f);
        float verticalDevelopment = Clamp(layer->verticalDevelopment, 0.0f, 1.0f);
        float anvil = Clamp(layer->anvil, 0.0f, 1.0f);
        float layerPhase = (float)layer->genus * 0.137f;

#define SET_CLOUD_UNIFORM(location, value, type) \
        SetShaderValue(cloudResources.shader, location, &(value), type)
        SET_CLOUD_UNIFORM(cloudResources.cameraPositionLoc, camera->position,
                          SHADER_UNIFORM_VEC3);
        SET_CLOUD_UNIFORM(cloudResources.boxMinLoc, boxMin, SHADER_UNIFORM_VEC3);
        SET_CLOUD_UNIFORM(cloudResources.boxMaxLoc, boxMax, SHADER_UNIFORM_VEC3);
        SET_CLOUD_UNIFORM(cloudResources.windOffsetLoc, windOffset,
                          SHADER_UNIFORM_VEC2);
        SET_CLOUD_UNIFORM(cloudResources.coverageLoc, coverage,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.opacityLoc, opacity,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.stormLoc, layerStorm,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.daylightLoc, daylight,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.drawDistanceLoc, drawDistance,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.sunDirectionLoc, sunDirection,
                          SHADER_UNIFORM_VEC3);
        SET_CLOUD_UNIFORM(cloudResources.lightColorLoc, lightColor,
                          SHADER_UNIFORM_VEC3);
        SET_CLOUD_UNIFORM(cloudResources.lightStrengthLoc, lightStrength,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.rayStepsLoc, layerRaySteps,
                          SHADER_UNIFORM_INT);
        SET_CLOUD_UNIFORM(cloudResources.lightStepsLoc, layerLightSteps,
                          SHADER_UNIFORM_INT);
        SET_CLOUD_UNIFORM(cloudResources.noiseScaleLoc, noiseScale,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.stretchLoc, stretch,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.cellularityLoc, cellularity,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.verticalDevelopmentLoc,
                          verticalDevelopment, SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.anvilLoc, anvil, SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.layerPhaseLoc, layerPhase,
                          SHADER_UNIFORM_FLOAT);
        SET_CLOUD_UNIFORM(cloudResources.windDirectionLoc, windDirection,
                          SHADER_UNIFORM_VEC2);
#undef SET_CLOUD_UNIFORM

        Color cloudTint = WeatherCloudLayerColor(
            &renderWeather, layer->genus, tint);
        if (lighting) {
            cloudTint = WorldLightingAtmosphereTint(cloudTint, lighting->exposure);
            cloudTint = ColorLerp(cloudTint, lighting->fogColor,
                0.12f * presentationOpacity);
        }
        cloudTint.a = tint.a;
        PerfRecordDrawCall(PERF_DRAW_CLOUD);
        // Inside the deck only its exit faces rasterize. Testing those faces
        // against the scene would discard the entire visible part of the ray.
        bool inside = depth.id && camera->position.y >= boxMin.y && camera->position.y <= boxMax.y;
        if (inside) rlDisableDepthTest();
        DrawModelEx(cloudModel, center, (Vector3){ 0.0f, 1.0f, 0.0f }, 0.0f,
                    scale, cloudTint);
        if (inside) rlEnableDepthTest();
    }
    SetMaterialTexture(&cloudModel.materials[0], MATERIAL_MAP_METALNESS, (Texture2D){0});
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    EndBlendMode();
}

void DrawEnvironmentPostProcess(
    const EnvironmentPresentationState *presentation)
{
    if (!presentation) return;
    int width = GetScreenWidth();
    int height = GetScreenHeight();
    if (presentation->skyDarkening > 0.01f) {
        DrawRectangle(0, 0, width, height,
                      Fade((Color){ 16, 22, 32, 255 },
                           Clamp(presentation->skyDarkening * 0.10f, 0.0f, 0.12f)));
    }
    if (presentation->warmth > 0.01f) {
        DrawRectangle(0, 0, width, height,
                      Fade((Color){ 255, 112, 42, 255 },
                           Clamp(presentation->warmth * 0.035f, 0.0f, 0.04f)));
    }
    if (presentation->lightningFlash > 0.01f) {
        DrawRectangle(0, 0, width, height,
                      Fade((Color){ 218, 230, 255, 255 },
                           Clamp(presentation->lightningFlash * 0.32f,
                                 0.0f, 0.34f)));
    }
}

static void DrawRainbowArc(const Camera3D *camera, Vector3 sunDirection,
                           float strength, int screenWidth, int screenHeight)
{
    static const Color colors[] = {
        { 224, 66, 64, 255 }, { 234, 146, 54, 255 },
        { 232, 214, 76, 255 }, { 76, 190, 108, 255 },
        { 66, 132, 218, 255 }, { 142, 82, 190, 255 }
    };
    const int segmentCount = 240;
    const float outerRadius = 42.0f * DEG2RAD;
    const float bandSpacing = 0.36f * DEG2RAD;
    float screenMargin = (float)((screenWidth > screenHeight)
                                     ? screenWidth : screenHeight) * 0.08f;
    float maxSegmentLength = (float)((screenWidth > screenHeight)
                                         ? screenWidth : screenHeight) * 0.08f;
    Vector3 forward = Vector3Normalize(
        Vector3Subtract(camera->target, camera->position));

    for (unsigned band = 0; band < sizeof(colors) / sizeof(colors[0]);
         band++) {
        float radius = outerRadius - (float)band * bandSpacing;
        Vector2 previous = { 0 };
        bool havePrevious = false;
        for (int segment = 0; segment <= segmentCount; segment++) {
            float phase = -PI + 2.0f * PI * (float)segment /
                                      (float)segmentCount;
            Vector3 direction = WeatherRainbowDirection(
                sunDirection, radius, phase);
            bool visible = direction.y > 0.0f &&
                           Vector3DotProduct(direction, forward) > 0.01f;
            Vector2 screen = { 0 };
            if (visible) {
                Vector3 point = Vector3Add(
                    camera->position, Vector3Scale(direction, SUN_DISTANCE));
                screen = GetWorldToScreen(point, *camera);
                visible = isfinite(screen.x) && isfinite(screen.y) &&
                          screen.x >= -screenMargin &&
                          screen.x <= (float)screenWidth + screenMargin &&
                          screen.y >= -screenMargin &&
                          screen.y <= (float)screenHeight + screenMargin;
            }
            if (visible && havePrevious &&
                Vector2DistanceSqr(screen, previous) <=
                    maxSegmentLength * maxSegmentLength) {
                DrawLineEx(previous, screen, 3.5f,
                           Fade(colors[band],
                                Clamp(strength * 0.34f, 0.0f, 0.36f)));
            }
            if (visible) {
                previous = screen;
                havePrevious = true;
            } else {
                havePrevious = false;
            }
        }
    }
}

void DrawWeatherOverlay(const Camera3D *camera,
                        const WeatherVisualState *weatherVisual,
                        const WorldLightingState *lighting)
{
    if (!camera || !weatherVisual || !weatherVisual->active) return;
    float fog = weatherVisual->fogDensity;
    float veil = weatherVisual->precipitationVeil;
    float dust = weatherVisual->dustDensity;
    float rainbow = weatherVisual->rainbowStrength;
    float aurora = weatherVisual->auroraStrength;
    if (fog <= 0.005f && veil <= 0.005f && dust <= 0.005f &&
        rainbow <= 0.005f && aurora <= 0.005f) return;

    int screenWidth = GetScreenWidth();
    int screenHeight = GetScreenHeight();
    if (screenWidth <= 0 || screenHeight <= 0) return;

    Vector3 forward = Vector3Normalize(
        Vector3Subtract(camera->target, camera->position));
    Vector3 flatForward = { forward.x, 0.0f, forward.z };
    float horizonY = (float)screenHeight * 0.52f;
    if (Vector3LengthSqr(flatForward) > 0.0001f) {
        flatForward = Vector3Normalize(flatForward);
        Vector3 horizonPoint = Vector3Add(
            camera->position, Vector3Scale(flatForward, SUN_DISTANCE));
        horizonY = GetWorldToScreen(horizonPoint, *camera).y;
    }
    int fogTop = (int)Clamp(horizonY - (float)screenHeight * 0.16f,
                            0.0f, (float)screenHeight);
    Color rainFog = ColorLerp((Color){ 64, 76, 92, 255 },
                              (Color){ 142, 154, 166, 255 },
                              weatherVisual->daylight);
    Color snowFog = ColorLerp((Color){ 112, 126, 148, 255 },
                              (Color){ 216, 226, 235, 255 },
                              weatherVisual->daylight);
    Color fogColor = ColorLerp(rainFog, snowFog,
                               weatherVisual->snowFraction);
    fogColor = ColorLerp(fogColor, (Color){ 154, 126, 86, 255 }, dust * 0.72f);
    float topAlpha = Clamp(fog * 0.12f + veil * 0.04f + dust * 0.08f,
                           0.0f, 0.18f);
    float bottomAlpha = Clamp(fog * 0.34f + veil * 0.10f + dust * 0.28f,
                              0.0f, 0.42f);
    if (fogTop < screenHeight) {
        DrawRectangleGradientV(0, fogTop, screenWidth, screenHeight - fogTop,
                               Fade(fogColor, topAlpha),
                               Fade(fogColor, bottomAlpha));
    }
    if (veil > 0.01f) {
        DrawRectangle(0, 0, screenWidth, screenHeight,
                      Fade(fogColor, Clamp(veil * 0.10f, 0.0f, 0.11f)));
    }
    if (aurora > 0.01f) {
        int auroraHeight = (int)((float)screenHeight * 0.46f);
        DrawRectangleGradientV(
            0, 0, screenWidth, auroraHeight,
            Fade((Color){ 38, 210, 146, 255 }, Clamp(aurora * 0.16f, 0.0f, 0.18f)),
            Fade((Color){ 74, 82, 176, 255 }, 0.0f));
        for (int band = 0; band < 5; band++) {
            float x = ((float)band + 0.5f) * (float)screenWidth / 5.0f;
            float bend = sinf((float)band * 1.7f + weatherVisual->windAngle) *
                         (float)screenWidth * 0.06f;
            DrawLineEx((Vector2){ x, 0.0f },
                       (Vector2){ x + bend, (float)auroraHeight * 0.72f },
                       10.0f + aurora * 18.0f,
                       Fade((Color){ 112, 244, 194, 255 },
                            Clamp(aurora * 0.11f, 0.0f, 0.13f)));
        }
    }
    if (rainbow > 0.01f && lighting) {
        DrawRainbowArc(camera, lighting->sunDirection, rainbow,
                       screenWidth, screenHeight);
    }
}

WorldLightingState WorldLightingForScene(
    const Camera3D *camera, float currentDayTime, float daylight, float sunset,
    const PlanetLightState *planetLight,
    const WeatherVisualState *weatherVisual, Color skyHorizon, bool inNether,
    const EnvironmentPresentationState *presentation)
{
    float theta = (currentDayTime - 0.25f) * (2.0f * PI);
    Vector3 sunDirection = Vector3Normalize(
        (Vector3){ cosf(theta), sinf(theta), 0.18f });
    Color sunColor = ColorLerp((Color){ 255, 150, 94, 255 },
                               (Color){ 255, 236, 208, 255 },
                               Clamp(daylight * 1.35f, 0.0f, 1.0f));
    float sourceStrength = daylight;
    if (PlanetWorldIsActive() && planetLight &&
        planetLight->sourceCount > 0) {
        sunDirection = planetLight->sourceDirections[0];
        sunColor = planetLight->sourceColors[0];
        float intensity = planetLight->sourceIntensities[0];
        sourceStrength = Clamp((1.0f - expf(-fmaxf(intensity, 0.0f))) *
                                   planetLight->sourceVisibility[0],
                               0.0f, 1.6f);
    }
    float night = 1.0f - Clamp(daylight, 0.0f, 1.0f);
    WorldLightingState state = {
        .sunDirection = sunDirection,
        .sunColor = sunColor,
        .ambientColor = ColorLerp((Color){ 76, 94, 146, 255 },
                                  (Color){ 194, 214, 232, 255 }, daylight),
        .fogColor = skyHorizon,
        .cameraPosition = camera ? camera->position : Vector3Zero(),
        .directStrength = sourceStrength * 2.1f,
        .ambientStrength = 0.20f + daylight * 0.42f +
                           night * 0.08f,
        .shadowStrength = 0.42f + daylight * 0.34f,
        .fogDensity = 0.0f,
        .fogStart = 38.0f,
        .wetness = 0.0f,
        .exposure = 1.0f,
        .saturation = 1.0f,
        .warmth = 0.0f,
        .waveStrength = 0.18f,
        .time = (float)fmod(SpaceElapsedSimulationTime(), 1000000.0),
        .shadowsEnabled = daylight > 0.05f
    };
    // One shared simulation phase for colour and shadow, including pause.
    // Harmonics repeat after 32 seconds, preserving precision in long sessions.
    state.naturePhase = (float)(fmod(SpaceElapsedSimulationTime(), 32.0) * (2.0 * PI / 32.0));
    if (weatherVisual && weatherVisual->active && !inNether) {
        float wind = sqrtf(Clamp(weatherVisual->windDrift, 0, 1));
        state.natureWind = (Vector2){wind * cosf(weatherVisual->windAngle),
                                     wind * sinf(weatherVisual->windAngle)};
    }
    state.ambientColor = ColorLerp(state.ambientColor,
                                   (Color){ 255, 146, 94, 255 },
                                   sunset * 0.18f);
    if (inNether) {
        state.sunDirection = (Vector3){ 0.25f, 0.88f, 0.18f };
        state.sunColor = (Color){ 192, 62, 34, 255 };
        state.ambientColor = (Color){ 128, 34, 28, 255 };
        state.fogColor = (Color){ 40, 10, 8, 255 };
        state.directStrength = 1.0f;
        state.ambientStrength = 1.0f;
    }
    EnvironmentPresentationState fallback;
    if (!presentation) {
        fallback = WorldLightingFallbackPresentation(
            daylight, sunset, weatherVisual, inNether);
        presentation = &fallback;
    }
    return WorldLightingCompose(state, presentation);
}
