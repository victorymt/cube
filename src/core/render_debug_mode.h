#ifndef VOXELCRAFT_RENDER_DEBUG_MODE_H
#define VOXELCRAFT_RENDER_DEBUG_MODE_H

#include <stdbool.h>
#include <string.h>

/* World-surface shader views used by the debug DSL. Keep final first so a
 * zero-initialized control block and renderer start on the normal path. */
typedef enum RenderDebugMode {
    RENDER_DEBUG_MODE_FINAL = 0,
    RENDER_DEBUG_MODE_ALBEDO,
    RENDER_DEBUG_MODE_NORMAL,
    RENDER_DEBUG_MODE_AO,
    RENDER_DEBUG_MODE_DIFFUSE,
    RENDER_DEBUG_MODE_SPECULAR,
    RENDER_DEBUG_MODE_SHADOW,
    RENDER_DEBUG_MODE_CLAY,
    RENDER_DEBUG_MODE_LOD_REFERENCE,
    RENDER_DEBUG_MODE_LOD_DEPTH,
    RENDER_DEBUG_MODE_LOD_MATERIAL,
    RENDER_DEBUG_MODE_LOD_ROOT,
    RENDER_DEBUG_MODE_LOD_OWNER,
    RENDER_DEBUG_MODE_LOD_2,
    RENDER_DEBUG_MODE_LOD_4,
    RENDER_DEBUG_MODE_LOD_8,
    RENDER_DEBUG_MODE_LOD_ADAPTIVE,
    RENDER_DEBUG_MODE_LOD_ADAPTIVE_DEPTH,
    RENDER_DEBUG_MODE_LOD_ADAPTIVE_MATERIAL,
    RENDER_DEBUG_MODE_LOD_ADAPTIVE_ROOT,
    RENDER_DEBUG_MODE_LOD_ADAPTIVE_OWNER,
    RENDER_DEBUG_MODE_LOD_LEVEL,
    RENDER_DEBUG_MODE_COUNT
} RenderDebugMode;

static inline bool RenderDebugModeUsesHorizon(RenderDebugMode mode)
{
    return mode == RENDER_DEBUG_MODE_FINAL || mode == RENDER_DEBUG_MODE_SHADOW ||
           mode == RENDER_DEBUG_MODE_CLAY;
}

static inline const char *RenderDebugModeName(RenderDebugMode mode)
{
    switch (mode) {
    case RENDER_DEBUG_MODE_FINAL: return "final";
    case RENDER_DEBUG_MODE_ALBEDO: return "albedo";
    case RENDER_DEBUG_MODE_NORMAL: return "normal";
    case RENDER_DEBUG_MODE_AO: return "ao";
    case RENDER_DEBUG_MODE_DIFFUSE: return "diffuse";
    case RENDER_DEBUG_MODE_SPECULAR: return "specular";
    case RENDER_DEBUG_MODE_SHADOW: return "shadow";
    case RENDER_DEBUG_MODE_CLAY: return "clay";
    case RENDER_DEBUG_MODE_LOD_REFERENCE: return "lod-reference";
    case RENDER_DEBUG_MODE_LOD_DEPTH: return "lod-depth";
    case RENDER_DEBUG_MODE_LOD_MATERIAL: return "lod-material";
    case RENDER_DEBUG_MODE_LOD_ROOT: return "lod-root";
    case RENDER_DEBUG_MODE_LOD_OWNER: return "lod-owner";
    case RENDER_DEBUG_MODE_LOD_2: return "lod-2";
    case RENDER_DEBUG_MODE_LOD_4: return "lod-4";
    case RENDER_DEBUG_MODE_LOD_8: return "lod-8";
    case RENDER_DEBUG_MODE_LOD_ADAPTIVE: return "lod-adaptive";
    case RENDER_DEBUG_MODE_LOD_ADAPTIVE_DEPTH: return "lod-adaptive-depth";
    case RENDER_DEBUG_MODE_LOD_ADAPTIVE_MATERIAL: return "lod-adaptive-material";
    case RENDER_DEBUG_MODE_LOD_ADAPTIVE_ROOT: return "lod-adaptive-root";
    case RENDER_DEBUG_MODE_LOD_ADAPTIVE_OWNER: return "lod-adaptive-owner";
    case RENDER_DEBUG_MODE_LOD_LEVEL: return "lod-level";
    case RENDER_DEBUG_MODE_COUNT: break;
    }
    return "final";
}

static inline bool RenderDebugModeParse(const char *text, RenderDebugMode *mode)
{
    if (!text || !mode) return false;
    if (strcmp(text, "final") == 0 || strcmp(text, "off") == 0)
        *mode = RENDER_DEBUG_MODE_FINAL;
    else if (strcmp(text, "albedo") == 0)
        *mode = RENDER_DEBUG_MODE_ALBEDO;
    else if (strcmp(text, "normal") == 0)
        *mode = RENDER_DEBUG_MODE_NORMAL;
    else if (strcmp(text, "ao") == 0)
        *mode = RENDER_DEBUG_MODE_AO;
    else if (strcmp(text, "diffuse") == 0)
        *mode = RENDER_DEBUG_MODE_DIFFUSE;
    else if (strcmp(text, "specular") == 0)
        *mode = RENDER_DEBUG_MODE_SPECULAR;
    else if (strcmp(text, "clay") == 0)
        *mode = RENDER_DEBUG_MODE_CLAY;
    else if (strcmp(text, "shadow") == 0)
        *mode = RENDER_DEBUG_MODE_SHADOW;
    else {
        for (int i = RENDER_DEBUG_MODE_LOD_REFERENCE; i < RENDER_DEBUG_MODE_COUNT; i++) {
            if (strcmp(text, RenderDebugModeName((RenderDebugMode)i)) == 0) {
                *mode = (RenderDebugMode)i;
                return true;
            }
        }
        return false;
    }
    return true;
}

#endif
