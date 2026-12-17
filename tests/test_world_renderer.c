#include "presentation/world_renderer.h"

#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void TestMaterialProfiles(void)
{
    WorldMaterialProfile soil = WorldMaterialForTexture(TEX_DIRT);
    WorldMaterialProfile water = WorldMaterialForTexture(TEX_WATER);
    WorldMaterialProfile metal = WorldMaterialForTexture(TEX_IRON_ORE);
    WorldMaterialProfile copper = WorldMaterialForTexture(TEX_COPPER_ORE);
    WorldMaterialProfile gravel = WorldMaterialForTexture(TEX_GRAVEL);
    WorldMaterialProfile crystal = WorldMaterialForTexture(TEX_CRYSTAL);
    WorldMaterialProfile granite = WorldMaterialForTexture(TEX_GRANITE);
    WorldMaterialProfile peat = WorldMaterialForTexture(TEX_PEAT);
    WorldMaterialProfile sulfur = WorldMaterialForTexture(TEX_SULFUR_ORE);
    WorldMaterialProfile packedIce = WorldMaterialForTexture(TEX_PACKED_ICE);
    WorldMaterialProfile gneiss = WorldMaterialForTexture(TEX_GNEISS);
    WorldMaterialProfile loam = WorldMaterialForTexture(TEX_LOAM);
    WorldMaterialProfile nickel = WorldMaterialForTexture(TEX_NICKEL_ORE);
    WorldMaterialProfile lava = WorldMaterialForTexture(TEX_LAVA);
    WorldMaterialProfile moss = WorldMaterialForTexture(TEX_MOSS_CARPET);
    WorldMaterialProfile microbial = WorldMaterialForTexture(TEX_MICROBIAL_MAT);
    WorldMaterialProfile luminous = WorldMaterialForTexture(TEX_LUMINOUS_POD);
    WorldMaterialProfile bloom = WorldMaterialForTexture(TEX_CRYSTAL_BLOOM);
    WorldMaterialProfile frond = WorldMaterialForTexture(TEX_CANOPY_FROND);
    assert(soil.kind == WORLD_MATERIAL_OPAQUE);
    assert(soil.roughness > 0.9f);
    assert(water.kind == WORLD_MATERIAL_WATER);
    assert(water.specular > 0.8f);
    assert(metal.kind == WORLD_MATERIAL_METAL);
    assert(copper.kind == WORLD_MATERIAL_METAL);
    assert(gravel.kind == WORLD_MATERIAL_OPAQUE);
    assert(gravel.roughness > 0.85f);
    assert(crystal.kind == WORLD_MATERIAL_OPAQUE);
    assert(crystal.specular > 0.6f);
    assert(crystal.emission == 0.0f);
    assert(granite.kind == WORLD_MATERIAL_OPAQUE);
    assert(granite.roughness > 0.85f);
    assert(peat.kind == WORLD_MATERIAL_OPAQUE);
    assert(peat.roughness > 0.9f);
    assert(sulfur.kind == WORLD_MATERIAL_OPAQUE);
    assert(sulfur.roughness > 0.85f);
    assert(packedIce.kind == WORLD_MATERIAL_OPAQUE);
    assert(packedIce.specular > 0.6f);
    assert(gneiss.roughness > 0.85f);
    assert(loam.roughness > 0.9f);
    assert(nickel.kind == WORLD_MATERIAL_METAL);
    assert(metal.roughness < soil.roughness);
    assert(lava.emission == 1.0f);
    assert(moss.roughness > 0.9f && moss.specular < 0.1f);
    assert(microbial.roughness == moss.roughness);
    assert(luminous.emission > 0.7f);
    assert(luminous.emission < lava.emission);
    assert(bloom.specular > 0.6f && bloom.roughness < 0.3f);
    assert(frond.roughness > 0.8f && frond.emission == 0.0f);
    const BlockTexture canopy[] = {
        TEX_LEAVES, TEX_OAK_LEAVES, TEX_BIRCH_LEAVES, TEX_ASPEN_LEAVES,
        TEX_WILLOW_LEAVES, TEX_SPRUCE_NEEDLES, TEX_PINE_NEEDLES
    };
    for (size_t i = 0; i < sizeof(canopy) / sizeof(canopy[0]); i++) {
        WorldMaterialProfile leaf = WorldMaterialForTexture(canopy[i]);
        assert(leaf.kind == WORLD_MATERIAL_OPAQUE && leaf.emission == 0.0f);
        assert(leaf.roughness == frond.roughness && leaf.specular == frond.specular);
    }
}

static void TestEveryTextureHasValidMaterialProfile(void)
{
    for (int texture = 0; texture < TEX_COUNT; texture++) {
        WorldMaterialProfile profile =
            WorldMaterialForTexture((BlockTexture)texture);
        assert(isfinite(profile.roughness));
        assert(isfinite(profile.specular));
        assert(isfinite(profile.emission));
        assert(profile.roughness >= 0.0f && profile.roughness <= 1.0f);
        assert(profile.specular >= 0.0f && profile.specular <= 1.0f);
        assert(profile.emission >= 0.0f && profile.emission <= 1.0f);
        assert(profile.kind >= WORLD_MATERIAL_OPAQUE);
        assert(profile.kind <= WORLD_MATERIAL_METAL);
    }

    WorldMaterialProfile below = WorldMaterialForTexture((BlockTexture)-1);
    WorldMaterialProfile above = WorldMaterialForTexture((BlockTexture)TEX_COUNT);
    assert(below.roughness == 0.82f && below.specular == 0.10f);
    assert(below.emission == 0.0f && below.kind == WORLD_MATERIAL_OPAQUE);
    assert(above.roughness == below.roughness);
    assert(above.specular == below.specular);
    assert(above.emission == below.emission);
    assert(above.kind == below.kind);
}

static void TestLightingSanitization(void)
{
    WorldLightingState invalid = {
        .sunDirection = { NAN, 0.0f, 0.0f },
        .cameraPosition = { INFINITY, 0.0f, 0.0f },
        .directStrength = NAN,
        .ambientStrength = -4.0f,
        .shadowStrength = 12.0f,
        .fogDensity = INFINITY,
        .fogStart = -50.0f,
        .seaRadius = -1,
        .weatherExtinction = NAN,
        .wetness = 3.0f,
        .exposure = NAN,
        .saturation = 8.0f,
        .warmth = -2.0f,
        .natureWind = { NAN, INFINITY },
        .naturePhase = NAN,
        .waveStrength = INFINITY,
        .time = NAN,
        .shadowsEnabled = true
    };
    WorldLightingState state = WorldLightingStateSanitize(invalid);
    assert(fabsf(Vector3Length(state.sunDirection) - 1.0f) < 0.0001f);
    assert(Vector3LengthSqr(state.cameraPosition) == 0.0f);
    assert(state.directStrength == 0.0f);
    assert(state.ambientStrength >= 0.02f);
    assert(state.shadowStrength <= 0.92f);
    assert(state.fogDensity == 0.0f);
    assert(state.fogStart == 0.0f);
    assert(state.seaRadius == 0 && state.weatherExtinction == 0);
    assert(state.natureWind.x == 0 && state.natureWind.y == 0 && state.naturePhase == 0);
    assert(state.wetness == 1.0f);
    assert(state.exposure == 1.0f);
    assert(state.saturation == 1.5f);
    assert(state.warmth == 0.0f);
    assert(state.waveStrength == 0.18f);
    assert(state.time == 0.0f);
    assert(!state.shadowsEnabled);
}

static void TestNoContextFallback(void)
{
    WorldRendererShutdown();
    assert(!WorldRendererIsReady());
    assert(!WorldRendererShadowsReady());
    assert(WorldRendererTextureBytes() == 0);
    WorldShaderSources builtin = WorldRendererBuiltinSources();
    assert(!strncmp(builtin.world, "#version 330\n", 13));
    assert(!strncmp(builtin.water, "#version 330\n", 13));
    assert(strstr(builtin.world, "MONUMENT"));
    assert(strstr(builtin.water, "depthProjection"));
    assert(WorldRendererSetShaderPreview(&builtin));
    assert(WorldRendererSetShaderPreview(NULL));
    assert(!WorldRendererShaderPreviewActive() && WorldRendererShaderRevision() == 0);
    assert(!WorldRendererInit(GRAPHICS_QUALITY_MEDIUM));
    Camera3D camera = { .projection = CAMERA_PERSPECTIVE };
    WorldLightingState orbit = { .seaRadius = 167000 };
    assert(!WorldRendererDrawSky(&camera, &orbit, WHITE));
    assert(WorldRendererBeginLandscapeShadow(&camera,&orbit,1,MatrixIdentity(),false,true)
           == LANDSCAPE_SKIP);
    assert(!WorldRendererLandscapePass());
    assert(!WorldRendererIsReady());
    WorldRendererShutdown();
    WorldRendererShutdown();
}

static void TestPreparedCloudLayers(void)
{
    WorldRendererShutdown();
    assert(WorldRendererCloudLayerCount() == 0);
    WorldLightingState state = { .seaRadius = 167000, .clouds.count = 2 };
    WorldRendererPrepare(&state, Vector3Zero());
    assert(WorldRendererCloudLayerCount() == 2);
    state.clouds.count = WORLD_CLOUD_LAYER_LIMIT + 1;
    WorldRendererPrepare(&state, Vector3Zero());
    assert(WorldRendererCloudLayerCount() == 0);
    state.clouds.count = 1;
    state.seaRadius = 0;
    WorldRendererPrepare(&state, Vector3Zero());
    assert(WorldRendererCloudLayerCount() == 0);
    state.seaRadius = 167000;
    WorldRendererPrepare(&state, Vector3Zero());
    assert(WorldRendererCloudLayerCount() == 1);
    WorldRendererShutdown();
    assert(WorldRendererCloudLayerCount() == 0);
}

static void TestShadowBounds(void)
{
    Vector3 target = { 0.0f, 0.0f, 0.0f };
    Vector3 lightDirection = { 0.0f, -1.0f, 0.0f };
    assert(WorldRendererTestShadowSphereVisible(
        target, lightDirection, (Vector3){ 0.0f, 0.0f, 0.0f }, 8.0f));
    assert(WorldRendererTestShadowSphereVisible(
        target, lightDirection, (Vector3){ 72.0f, 0.0f, 0.0f }, 8.0f));
    assert(!WorldRendererTestShadowSphereVisible(
        target, lightDirection, (Vector3){ 72.1f, 0.0f, 0.0f }, 8.0f));
    assert(WorldRendererTestShadowSphereVisible(
        target, lightDirection, (Vector3){ 0.0f, 0.0f, -72.0f }, 8.0f));
    assert(!WorldRendererTestShadowSphereVisible(
        target, lightDirection, (Vector3){ 0.0f, 0.0f, -72.1f }, 8.0f));
    assert(!WorldRendererTestShadowSphereVisible(
        target, lightDirection, target, -1.0f));
}

static void AssertShadowTargetSnapsInLightSpace(Vector3 cameraPosition,
                                                Vector3 lightDirection,
                                                int shadowMapSize)
{
    lightDirection = Vector3Normalize(lightDirection);
    Vector3 upHint = fabsf(lightDirection.y) > 0.96f ?
                         (Vector3){ 0.0f, 0.0f, 1.0f } :
                         (Vector3){ 0.0f, 1.0f, 0.0f };
    Vector3 forward = Vector3Negate(lightDirection);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, upHint));
    Vector3 up = Vector3Normalize(Vector3CrossProduct(right, forward));
    float texelSize = 128.0f/(float)shadowMapSize;
    Vector3 target = WorldRendererTestLightSpaceShadowTarget(
        cameraPosition, lightDirection, shadowMapSize);
    Vector3 delta = Vector3Subtract(target, cameraPosition);

    assert(fabsf(Vector3DotProduct(delta, forward)) < 0.001f);
    assert(fabsf(Vector3DotProduct(delta, right)) <= texelSize*0.5f + 0.001f);
    assert(fabsf(Vector3DotProduct(delta, up)) <= texelSize*0.5f + 0.001f);
    double targetX = Vector3DotProduct(target, right)/texelSize;
    double targetY = Vector3DotProduct(target, up)/texelSize;
    assert(fabs(targetX - round(targetX)) < 0.02);
    assert(fabs(targetY - round(targetY)) < 0.02);

    Vector3 parallel = Vector3Add(
        cameraPosition, Vector3Scale(lightDirection, 0.37f));
    Vector3 parallelTarget = WorldRendererTestLightSpaceShadowTarget(
        parallel, lightDirection, shadowMapSize);
    Vector3 parallelDelta = Vector3Subtract(parallelTarget, target);
    assert(fabsf(Vector3DotProduct(parallelDelta, right)) < 0.001f);
    assert(fabsf(Vector3DotProduct(parallelDelta, up)) < 0.001f);
    assert(fabsf(Vector3DotProduct(parallelDelta, lightDirection) - 0.37f) <
           0.001f);

    Vector3 moving = Vector3Add(
        cameraPosition, (Vector3){ 0.13f, -0.07f, 0.19f });
    Vector3 movingTarget = WorldRendererTestLightSpaceShadowTarget(
        moving, lightDirection, shadowMapSize);
    double texelDeltaX = Vector3DotProduct(
        Vector3Subtract(movingTarget, target), right)/texelSize;
    double texelDeltaY = Vector3DotProduct(
        Vector3Subtract(movingTarget, target), up)/texelSize;
    assert(fabs(texelDeltaX - round(texelDeltaX)) < 0.02);
    assert(fabs(texelDeltaY - round(texelDeltaY)) < 0.02);
}

static void TestLightSpaceShadowTarget(void)
{
    Vector3 cameraPosition = { 1234.37f, 87.53f, -2048.19f };
    Vector3 lightDirection = Vector3Normalize(
        (Vector3){ 0.37f, -0.82f, 0.44f });
    AssertShadowTargetSnapsInLightSpace(
        cameraPosition, lightDirection, 2048);
    AssertShadowTargetSnapsInLightSpace(
        cameraPosition, lightDirection, 3072);
    AssertShadowTargetSnapsInLightSpace(
        cameraPosition, (Vector3){ 0.03f, -0.999f, 0.02f }, 2048);
    assert(Vector3Distance(
        WorldRendererTestLightSpaceShadowTarget(
            cameraPosition, lightDirection, 0),
        cameraPosition) == 0.0f);
}

static void TestLandscapeShadow(void)
{
    // A new tangent basis, a rebased camera and the original light must
    // still project one physical point to the same shadow texel.
    Matrix cached = MatrixRotateZ(.9f);
    cached.m12 = 100000;
    cached.m13 = 125000;
    Matrix next = MatrixRotateZ(.902f);
    next.m12 = 99750;
    next.m13 = 125200;
    Vector3 point = {3140,7550,1786};
    Vector3 ground = Vector3Transform(point,next);
    Matrix toOld = WorldRendererTestLandscapeFrame(next,cached);
    Vector3 back = Vector3Transform(Vector3Transform(point,toOld),cached);
    assert(Vector3Distance(ground,back) < .03f);

    Vector3 sun = {0,1,0};
    assert(WorldRendererTestLandscapeRefresh(MatrixIdentity(),sun,900,true,false) == LANDSCAPE_SKIP);
    assert(WorldRendererTestLandscapeRefresh(MatrixIdentity(),sun,0,true,true) == LANDSCAPE_DEFER);
    // The sample cache went from busy to empty, even if no tile was built this frame.
    assert(WorldRendererTestLandscapeRefresh(MatrixIdentity(),sun,18,false,false) == LANDSCAPE_DEFER);
    assert(WorldRendererTestLandscapeRefresh(MatrixIdentity(),sun,19,false,false) == LANDSCAPE_DRAW);
    assert(WorldRendererTestLandscapeRefresh(MatrixIdentity(),sun,20,true,true) == LANDSCAPE_DRAW);
    assert(WorldRendererTestLandscapeRefresh(MatrixTranslate(600,0,0),sun,0,true,false) == LANDSCAPE_DEFER);
    assert(WorldRendererTestLandscapeRefresh(MatrixTranslate(5000,0,0),sun,0,true,false) == LANDSCAPE_DRAW);
    assert(WorldRendererTestLandscapeRefresh(MatrixRotateZ(1),sun,0,true,false) == LANDSCAPE_DRAW);
}

static void TestRenderDebugModes(void)
{
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_FINAL), "final") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_ALBEDO), "albedo") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_NORMAL), "normal") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_AO), "ao") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_DIFFUSE), "diffuse") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_SPECULAR), "specular") == 0);
    assert(strcmp(RenderDebugModeName(RENDER_DEBUG_MODE_SHADOW), "shadow") == 0);

    RenderDebugMode parsed = RENDER_DEBUG_MODE_COUNT;
    assert(RenderDebugModeParse("off", &parsed) &&
           parsed == RENDER_DEBUG_MODE_FINAL);
    assert(RenderDebugModeParse("normal", &parsed) &&
           parsed == RENDER_DEBUG_MODE_NORMAL);
    assert(!RenderDebugModeParse("normal extra", &parsed));
    assert(!RenderDebugModeParse("unknown", &parsed));

    WorldRendererSetDebugMode(RENDER_DEBUG_MODE_NORMAL);
    assert(WorldRendererDebugMode() == RENDER_DEBUG_MODE_NORMAL);
    WorldRendererShutdown();
    assert(WorldRendererDebugMode() == RENDER_DEBUG_MODE_NORMAL);
    WorldRendererSetDebugMode(RENDER_DEBUG_MODE_COUNT);
    assert(WorldRendererDebugMode() == RENDER_DEBUG_MODE_FINAL);
}

static void TestSurfaceBatch(void)
{
    MaterialMap diffuse = {.texture.id = 11, .color = WHITE};
    Material material = {.maps = &diffuse};
    Mesh mesh = {.vaoId = 13};
    Model model = {.meshCount = 1, .meshes = &mesh, .materialCount = 1, .materials = &material};
    assert(WorldRendererTestBatchEligible(&model));
    mesh.vaoId = 0;
    assert(!WorldRendererTestBatchEligible(&model));
    mesh.vaoId = 13;
    unsigned short index = 0;
    mesh.indices = &index;
    assert(!WorldRendererTestBatchEligible(&model));
    mesh.indices = NULL;
    diffuse.color = RED;
    assert(!WorldRendererTestBatchEligible(&model));
    diffuse.color = WHITE;
    model.meshCount = 2;
    assert(!WorldRendererTestBatchEligible(&model));
    WorldRendererBeginSurfaceBatch();
    WorldRendererEndSurfaceBatch();
}

int main(void)
{
    TestSurfaceBatch();
    TestMaterialProfiles();
    TestEveryTextureHasValidMaterialProfile();
    TestLightingSanitization();
    TestShadowBounds();
    TestLightSpaceShadowTarget();
    TestLandscapeShadow();
    TestRenderDebugModes();
    TestNoContextFallback();
    TestPreparedCloudLayers();
    puts("world renderer tests passed");
    return 0;
}
