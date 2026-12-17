#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "presentation/render.h"
#include "space/planet_atmosphere.h"
#include "space/space_query.h"
#include "space/space_state.h"
#include "world/world_state.h"

#define PLANET_TEXTURE_WIDTH 8
#define PLANET_TEXTURE_HEIGHT 4

static unsigned int textureResults[64];
static size_t textureResultCount;
static size_t textureResultIndex;
static int textureLoadCalls;
static unsigned int unloadedTextureIds[128];
static size_t unloadedTextureCount;
static uint32_t testWorldSeed;
static int rendererEnsureCalls;
static int rendererShutdownCalls;

// Record the submitted sky geometry without a window or GPU. Keep projection
// independent of object size so scaling the centre a second time is observable.
static int skyHeight;
static bool generatedPlanet;
static struct {
    int count;
    Vector2 center[4];
    float radius[4], glow, rim, phaseWidth;
} sky;

int GetScreenHeight(void) { return skyHeight; }
Vector2 GetWorldToScreen(Vector3 position, Camera camera)
{
    (void)position;
    (void)camera;
    return (Vector2){skyHeight * .75f, skyHeight * .25f};
}
bool HomeWorldSurfaceIsActive(void) { return !generatedPlanet; }
TerrainMode WorldTerrainMode(void) { return TERRAIN_FLAT; }
bool SurfaceHostSystem(SolarSystemDef *out) { (void)out; return false; }
Color SpectrumColor(SpectrumType type) { (void)type; return WHITE; }
bool PlanetWorldIsActive(void) { return generatedPlanet; }
const PlanetProfile *PlanetWorldProfile(void)
{
    static const PlanetProfile bare = {.atmosphereType = PLANET_ATMOSPHERE_NONE};
    return &bare;
}
AtmosphereSample PlanetAtmosphereAtHeight(const PlanetProfile *profile, float height)
{
    (void)profile;
    (void)height;
    return (AtmosphereSample){0};
}
float PlanetAtmosphereSkyVisibility(AtmosphereSample sample) { (void)sample; return 0; }
void DrawCircleV(Vector2 center, float radius, Color color)
{
    (void)color;
    assert(sky.count < 4);
    sky.center[sky.count] = center;
    sky.radius[sky.count++] = radius;
}
void DrawCircle(int x, int y, float radius, Color color)
{
    DrawCircleV((Vector2){x,y}, radius, color);
}
void DrawCircleGradient(Vector2 center, float radius, Color inner, Color outer)
{
    (void)center; (void)inner; (void)outer;
    sky.glow = radius;
}
void DrawEllipseV(Vector2 center, float width, float height, Color color)
{
    (void)center; (void)height; (void)color;
    sky.phaseWidth = width;
}
void DrawCircleLines(int x, int y, float radius, Color color)
{
    (void)x; (void)y; (void)radius; (void)color;
    sky.rim = 1;
}
void DrawRing(Vector2 center, float inner, float outer, float start, float end,
              int segments, Color color)
{
    (void)center; (void)start; (void)end; (void)segments; (void)color;
    sky.rim = outer - inner;
}

static void TestCelestialGeometry(int height)
{
    skyHeight = height;
    float scale = height/720.0f;
    Camera camera = {.target = {0,1,0}, .fovy = 90};
    generatedPlanet = false;
    memset(&sky, 0, sizeof(sky));
    DrawCelestial(&camera, .5f, 1, NULL, NULL, NULL);
    assert(sky.count == 1 && sky.radius[0] == 15*scale && sky.glow == 52*scale);
    assert(sky.center[0].x == height*.75f && sky.center[0].y == height*.25f);
    sky.count = 0;
    camera.fovy = 100;
    DrawCelestial(&camera, 0, 0, NULL, NULL, NULL);
    assert(sky.count == 2 && sky.radius[0] == 12*scale && sky.radius[1] == 10*scale);
    assert(sky.center[0].x - sky.center[1].x == 5*scale);
    assert(sky.center[0].y - sky.center[1].y == 3*scale);

    generatedPlanet = true;
    PlanetLightState light = {
        .sourceCount = 1, .sourceDirections = {{0,1,0}}, .sourceOccultations = {.5f},
        .hasMoon = true, .moonDirection = {0,1,0}, .moonAngularRadius = 1,
        .moonIllumination = .25f
    };
    PlanetObservationState observed = {.valid = true, .moonVisibility = 1, .moonHaloStrength = 1};
    memset(&sky, 0, sizeof(sky));
    DrawCelestial(&camera, 0, 0, &light, &observed, NULL);
    assert(sky.count == 3 && sky.radius[0] == 10*scale && sky.radius[1] == 11*scale);
    assert(sky.radius[2] == 30*scale && sky.phaseWidth == 15*scale && sky.rim == scale);
    assert(fabsf(sky.glow - 81*scale) < .001f);
}

Texture2D LoadTextureFromImage(Image image)
{
    (void)image;
    textureLoadCalls++;
    unsigned int id = textureResultIndex < textureResultCount
                          ? textureResults[textureResultIndex++]
                          : 0;
    return (Texture2D){ .id = id };
}

void SetTextureFilter(Texture2D texture, int filter)
{
    (void)texture;
    (void)filter;
}

void SetTextureWrap(Texture2D texture, int wrap)
{
    (void)texture;
    (void)wrap;
}

void UnloadTexture(Texture2D texture)
{
    if (texture.id != 0 && unloadedTextureCount <
        sizeof(unloadedTextureIds) / sizeof(unloadedTextureIds[0])) {
        unloadedTextureIds[unloadedTextureCount++] = texture.id;
    }
}

PlanetSurfaceSample PlanetSampleGlobalSurface(uint32_t seed, const PlanetProfile *profile,
                                              float longitude, float latitude)
{
    (void)seed;
    (void)profile;
    (void)longitude;
    (void)latitude;
    return (PlanetSurfaceSample){
        .continentalness = 0.52f,
        .regionalness = 0.35f,
        .climate = 0.5f,
        .detail = 0.4f,
        .temperature = 288.0f,
        .meanTemperature = 288.0f,
        .seasonalAmplitude = 0.0f,
        .moisture = 0.4f,
        .biome = PLANET_BIOME_CRATER_HIGHLANDS
    };
}

double SpaceElapsedSimulationTime(void)
{
    return 0.0;
}

uint32_t WorldGetSeed(void)
{
    return testWorldSeed;
}

void PlanetRendererEnsureResources(void)
{
    rendererEnsureCalls++;
}

void PlanetRendererShutdown(void)
{
    rendererShutdownCalls++;
}

static void ResetTextureMocks(void)
{
    RenderPlanetsTestResetState();
    memset(textureResults, 0, sizeof(textureResults));
    textureResultCount = 0;
    textureResultIndex = 0;
    textureLoadCalls = 0;
    memset(unloadedTextureIds, 0, sizeof(unloadedTextureIds));
    unloadedTextureCount = 0;
    testWorldSeed = 1;
    rendererEnsureCalls = 0;
    rendererShutdownCalls = 0;
}

static void QueueTextures(const unsigned int *ids, size_t count)
{
    assert(count <= sizeof(textureResults) / sizeof(textureResults[0]));
    memcpy(textureResults, ids, count * sizeof(*ids));
    textureResultCount = count;
    textureResultIndex = 0;
}

static PlanetProfile TestProfile(bool clouds)
{
    return (PlanetProfile){
        .style = SOLAR_STYLE_CRATER,
        .atmosphereType = clouds ? PLANET_ATMOSPHERE_BREATHABLE : PLANET_ATMOSPHERE_NONE,
        .hasSolidSurface = true,
        .equilibriumTempK = 288.0f,
        .oceanCoverage = 0.2f,
        .cloudCoverage = clouds ? 0.6f : 0.0f,
        .windStrength = 0.2f,
        .yearLength = 0.0f
    };
}

static SpaceBodyInfo TestBody(uint32_t seed, bool clouds)
{
    SpaceBodyInfo body = { 0 };
    body.worldSeed = seed;
    body.style = SOLAR_STYLE_CRATER;
    body.profile = TestProfile(clouds);
    return body;
}

static int ColorDistance(Color left, Color right)
{
    return abs((int)left.r - (int)right.r) +
           abs((int)left.g - (int)right.g) +
           abs((int)left.b - (int)right.b);
}

static Color CanonicalTexturePixel(uint32_t bodyId)
{
    PlanetProfile profile = TestProfile(true);
    profile.canonicalBodyId = bodyId;
    profile.style = bodyId >= 5u ? SOLAR_STYLE_GAS :
                    bodyId == 2u ? SOLAR_STYLE_LAVA :
                    bodyId == 3u ? SOLAR_STYLE_TEMPERATE :
                    bodyId == 4u ? SOLAR_STYLE_DESERT : SOLAR_STYLE_CRATER;
    PlanetSurfaceSample surface = {
        .continentalness = 0.52f,
        .regionalness = 0.35f,
        .detail = 0.40f,
        .temperature = bodyId == 2u ? 737.0f : 288.0f,
        .moisture = 0.4f,
        .biome = bodyId == 3u ? PLANET_BIOME_OCEAN
                              : PLANET_BIOME_CRATER_HIGHLANDS
    };
    return RenderPlanetsTestStyledPixel(&profile, 0.82f, 0.18f, 0.54f,
                                        0.41f, 0.44f, 0x39217u, &surface);
}

static void TestCanonicalTexturesAreDistinct(void)
{
    Color jupiter = CanonicalTexturePixel(5u);
    Color saturn = CanonicalTexturePixel(6u);
    Color uranus = CanonicalTexturePixel(7u);
    Color neptune = CanonicalTexturePixel(8u);
    assert(ColorDistance(jupiter, saturn) > 18);
    assert(ColorDistance(saturn, uranus) > 40);
    assert(ColorDistance(uranus, neptune) > 80);
    assert(jupiter.r > jupiter.b);
    assert(saturn.r > saturn.b);
    assert(uranus.g > uranus.r && uranus.b > uranus.r);
    assert(neptune.b > neptune.r * 2);

    PlanetProfile venus = TestProfile(true);
    venus.canonicalBodyId = 2u;
    venus.style = SOLAR_STYLE_LAVA;
    venus.atmosphereType = PLANET_ATMOSPHERE_CORROSIVE;
    venus.cloudCoverage = 0.98f;
    Color venusCloud = RenderPlanetsTestCloudPixel(&venus, 0.82f, 0.18f,
                                                    0.54f, 17u);
    assert(venusCloud.a > 220);
    assert(venusCloud.r > venusCloud.g && venusCloud.g > venusCloud.b);
}

static void TestCanonicalIdentityIsPartOfTextureCacheKey(void)
{
    ResetTextureMocks();
    SpaceBodyInfo body = TestBody(731u, false);
    body.style = SOLAR_STYLE_GAS;
    body.profile.style = SOLAR_STYLE_GAS;
    body.profile.canonicalBodyId = 5u;
    const unsigned int ids[] = { 701, 702, 703, 704 };
    QueueTextures(ids, 4);
    PlanetTextureSet jupiter = RenderPlanetsTestTextureForBody(&body);
    assert(jupiter.albedo.id == 701 && jupiter.material.id == 702);

    body.profile.canonicalBodyId = 6u;
    PlanetTextureSet saturn = RenderPlanetsTestTextureForBody(&body);
    assert(saturn.albedo.id == 703 && saturn.material.id == 704);
    assert(textureLoadCalls == 4);
}

static void TestPartialSurfaceCreationRollsBack(void)
{
    ResetTextureMocks();
    PlanetProfile profile = TestProfile(false);
    const unsigned int ids[] = { 101, 0 };
    QueueTextures(ids, 2);

    PlanetTextureSet textures = RenderPlanetsTestMakeSurfaceTextures(&profile, 3);
    assert(textures.albedo.id == 0);
    assert(textures.material.id == 0);
    assert(unloadedTextureCount == 1);
    assert(unloadedTextureIds[0] == 101);
}

static void FillSurfaceCache(void)
{
    for (int i = 0; i < RENDER_PLANETS_TEST_SURFACE_CACHE_CAPACITY; i++) {
        RenderPlanetsTestSetSurfaceCacheEntry(i, true, (PlanetTextureSet){
            .albedo = { .id = (unsigned int)(1000 + i) },
            .material = { .id = (unsigned int)(2000 + i) }
        });
    }
}

static void TestSurfaceCacheKeepsOldEntryOnFailure(void)
{
    ResetTextureMocks();
    FillSurfaceCache();
    SpaceBodyInfo body = TestBody(9000, false);
    const unsigned int failed[] = { 0, 0 };
    QueueTextures(failed, 2);

    PlanetTextureSet textures = RenderPlanetsTestTextureForBody(&body);
    assert(textures.albedo.id == 0);
    assert(textures.material.id == 0);
    PlanetTextureSet cached;
    assert(RenderPlanetsTestGetSurfaceCacheEntry(0, &cached));
    assert(cached.albedo.id == 1000);
    assert(unloadedTextureCount == 0);

    const unsigned int created[] = { 301, 302 };
    QueueTextures(created, 2);
    textures = RenderPlanetsTestTextureForBody(&body);
    assert(textures.albedo.id == 301);
    assert(textures.material.id == 302);
    assert(unloadedTextureCount == 2);
    assert(unloadedTextureIds[0] == 1000);
    assert(unloadedTextureIds[1] == 2000);
}

static void FillCloudCache(void)
{
    for (int i = 0; i < RENDER_PLANETS_TEST_CLOUD_CACHE_CAPACITY; i++) {
        RenderPlanetsTestSetCloudCacheEntry(
            i, true, (Texture2D){ .id = (unsigned int)(3000 + i) });
    }
}

static void TestCloudCacheKeepsOldEntryOnFailure(void)
{
    ResetTextureMocks();
    FillCloudCache();
    SpaceBodyInfo body = TestBody(9001, true);
    const unsigned int failed[] = { 0 };
    QueueTextures(failed, 1);

    Texture2D texture = RenderPlanetsTestCloudTextureForBody(&body);
    assert(texture.id == 0);
    Texture2D cached;
    assert(RenderPlanetsTestGetCloudCacheEntry(0, &cached));
    assert(cached.id == 3000);
    assert(unloadedTextureCount == 0);

    const unsigned int created[] = { 401 };
    QueueTextures(created, 1);
    texture = RenderPlanetsTestCloudTextureForBody(&body);
    assert(texture.id == 401);
    assert(unloadedTextureCount == 1);
    assert(unloadedTextureIds[0] == 3000);
}

static void TestHomeResourcesRetryIndependently(void)
{
    ResetTextureMocks();
    testWorldSeed = 7;
    const unsigned int first[] = { 501, 0, 502 };
    QueueTextures(first, 3);
    RenderPlanetsTestEnsureResources();
    PlanetTextureSet home;
    Texture2D homeClouds;
    uint32_t homeCloudSeed;
    RenderPlanetsTestGetHomeResources(&home, &homeClouds, &homeCloudSeed);
    assert(!RenderPlanetsTestInitialized());
    assert(home.albedo.id == 0);
    assert(homeClouds.id == 502);
    assert(homeCloudSeed == 7);
    assert(rendererEnsureCalls == 1);

    const unsigned int second[] = { 503, 504 };
    QueueTextures(second, 2);
    RenderPlanetsTestEnsureResources();
    RenderPlanetsTestGetHomeResources(&home, &homeClouds, &homeCloudSeed);
    assert(RenderPlanetsTestInitialized());
    assert(home.albedo.id == 503);
    assert(home.material.id == 504);
    assert(homeClouds.id == 502);
    assert(textureLoadCalls == 5);

    UnloadPlanetRenderResources();
    assert(rendererShutdownCalls == 1);
    assert(unloadedTextureCount == 4);
    assert(unloadedTextureIds[0] == 501);
    assert(unloadedTextureIds[1] == 503);
    assert(unloadedTextureIds[2] == 504);
    assert(unloadedTextureIds[3] == 502);
    UnloadPlanetRenderResources();
    assert(rendererShutdownCalls == 2);
    assert(unloadedTextureCount == 4);
}

static void TestHomeCloudSeedReplacementIsAtomic(void)
{
    ResetTextureMocks();
    testWorldSeed = 11;
    const unsigned int initial[] = { 601, 602, 603 };
    QueueTextures(initial, 3);
    RenderPlanetsTestEnsureResources();
    PlanetTextureSet home;
    Texture2D homeClouds;
    uint32_t homeCloudSeed;
    RenderPlanetsTestGetHomeResources(&home, &homeClouds, &homeCloudSeed);
    assert(homeClouds.id == 603);

    testWorldSeed = 12;
    const unsigned int failed[] = { 0 };
    QueueTextures(failed, 1);
    RenderPlanetsTestEnsureResources();
    RenderPlanetsTestGetHomeResources(&home, &homeClouds, &homeCloudSeed);
    assert(homeClouds.id == 603);
    assert(homeCloudSeed == 11);
    assert(unloadedTextureCount == 0);

    const unsigned int replacement[] = { 604 };
    QueueTextures(replacement, 1);
    RenderPlanetsTestEnsureResources();
    RenderPlanetsTestGetHomeResources(&home, &homeClouds, &homeCloudSeed);
    assert(homeClouds.id == 604);
    assert(homeCloudSeed == 12);
    assert(unloadedTextureCount == 1);
    assert(unloadedTextureIds[0] == 603);
    UnloadPlanetRenderResources();
}

int main(void)
{
    TestCelestialGeometry(720);
    TestCelestialGeometry(1080);
    TestCelestialGeometry(2160);
    TestCanonicalTexturesAreDistinct();
    TestCanonicalIdentityIsPartOfTextureCacheKey();
    TestPartialSurfaceCreationRollsBack();
    TestSurfaceCacheKeepsOldEntryOnFailure();
    TestCloudCacheKeepsOldEntryOnFailure();
    TestHomeResourcesRetryIndependently();
    TestHomeCloudSeedReplacementIsAtomic();
    puts("planet texture resource tests passed");
    return 0;
}
