#ifndef VOXELCRAFT_WORLD_RENDERER_H
#define VOXELCRAFT_WORLD_RENDERER_H

#include "core/render_debug_mode.h"
#include "world/world_lighting.h"
#include "world/block_texture.h"
#include "presentation/render_quality.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum WorldMaterialKind {
    WORLD_MATERIAL_OPAQUE = 0,
    WORLD_MATERIAL_WATER,
    WORLD_MATERIAL_GLASS,
    WORLD_MATERIAL_METAL
} WorldMaterialKind;

typedef struct WorldMaterialProfile {
    float roughness;
    float specular;
    float emission;
    WorldMaterialKind kind;
} WorldMaterialProfile;

WorldMaterialProfile WorldMaterialForTexture(BlockTexture texture);
WorldLightingState WorldLightingStateSanitize(WorldLightingState state);

bool WorldRendererInit(GraphicsQuality quality);
bool WorldRendererSetQuality(GraphicsQuality quality);
GraphicsQuality WorldRendererQuality(void);
void WorldRendererSetDebugMode(RenderDebugMode mode);
RenderDebugMode WorldRendererDebugMode(void);
typedef struct WorldShaderSources {
    const char *world, *water;
} WorldShaderSources;
WorldShaderSources WorldRendererBuiltinSources(void);
// Main thread, between frames. NULL restores the builtins. Returns NULL on success.
const char *WorldRendererSetShaderPreview(const WorldShaderSources *preview);
bool WorldRendererShaderPreviewActive(void);
unsigned WorldRendererShaderRevision(void);
// Cloud layers in the last prepared local lighting, including fading layers.
int WorldRendererCloudLayerCount(void);
int WorldRendererShadowChunkRadius(void);
void WorldRendererShutdown(void);
bool WorldRendererIsReady(void);
bool WorldRendererShadowsReady(void);
uint64_t WorldRendererTextureBytes(void);

void WorldRendererPrepare(const WorldLightingState *state, Vector3 mapOffset);
bool WorldRendererDrawSky(const Camera3D *camera, const WorldLightingState *state,
                          Color zenith);
/* Only contiguous surface draws may occur between these calls. */
void WorldRendererBeginSurfaceBatch(void);
void WorldRendererEndSurfaceBatch(void);
// Positive selects exact fragments, negative selects coarse, zero resets.
void WorldRendererSetLodCoverage(bool shadow, float exactFraction, int pass);
void WorldRendererBeginPlanetDepth(void);
void WorldRendererBeginWaterPass(void);
void WorldRendererEndWaterPass(void);
// Resolve depth after opaque actors and borrow the attachment for cloud drawing.
Texture2D WorldRendererResolveCloudDepth(void);
void WorldRendererDrawModel(const Model *model, Vector3 translation, Color fallbackTint,
                            bool transparent);
void WorldRendererDrawOcean(const Model *model, Matrix transform, Color tint);
void WorldRendererDrawMonument(const Model *model, Matrix transform, Color tint);
void WorldRendererDrawModelTransformed(const Model *model, Matrix transform,
                                       Color fallbackTint, bool transparent);
void WorldRendererDrawModelTransformedTwoSided(
    const Model *model, Matrix transform, Color fallbackTint);

typedef enum LandscapeAction {
    LANDSCAPE_SKIP,  // Disabled or already current.
    LANDSCAPE_DEFER, // Reusing the map until its next refresh interval.
    LANDSCAPE_DRAW   // The caller must draw casters and end the shadow pass.
} LandscapeAction;

// frame maps camera-ground-relative coordinates to the planet frame.
// Generation zero invalidates the cached landscape on leaving Homeworld.
LandscapeAction WorldRendererBeginLandscapeShadow(const Camera3D *camera,
                                      const WorldLightingState *state,
                                      uint64_t generation, Matrix frame,
                                      bool pending, bool built);
bool WorldRendererLandscapePass(void);
bool WorldRendererBeginShadow(const Camera3D *camera,
                              const WorldLightingState *state);
bool WorldRendererShadowSphereVisible(Vector3 center, float radius);
void WorldRendererDrawShadowModel(const Model *model, Vector3 translation);
void WorldRendererDrawShadowModelTransformed(const Model *model,
                                             Matrix transform);
void WorldRendererDrawShadowModelTransformedTwoSided(const Model *model,
                                                     Matrix transform);
void WorldRendererEndShadow(void);

#ifdef WORLD_RENDERER_TESTING
Matrix WorldRendererTestLandscapeFrame(Matrix current, Matrix cached);
LandscapeAction WorldRendererTestLandscapeRefresh(Matrix current, Vector3 light, unsigned age,
                                      bool pending, bool built);
bool WorldRendererTestBatchEligible(const Model *model);
bool WorldRendererTestShadowSphereVisible(Vector3 target,
                                          Vector3 lightDirection,
                                          Vector3 center, float radius);
Vector3 WorldRendererTestLightSpaceShadowTarget(Vector3 cameraPosition,
                                                Vector3 lightDirection,
                                                int shadowMapSize);
#endif

#endif
