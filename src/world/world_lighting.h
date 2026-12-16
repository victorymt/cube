#ifndef VOXELCRAFT_WORLD_LIGHTING_H
#define VOXELCRAFT_WORLD_LIGHTING_H

#include "raylib.h"

#include <stdbool.h>

// Up to three meteorological layers can each cross-fade into a new genus.
#define WORLD_CLOUD_LAYER_LIMIT 6
typedef struct WorldCloudField {
    Vector3 east, up, north;
    Vector4 geometry[WORLD_CLOUD_LAYER_LIMIT];
    Vector4 shape[WORLD_CLOUD_LAYER_LIMIT];
    Vector3 drift[WORLD_CLOUD_LAYER_LIMIT];
    int count;
} WorldCloudField;

/* Physical lighting values cross from simulation into presentation by value. */
typedef struct WorldLightingState {
    Vector3 sunDirection;
    Color sunColor;
    Color ambientColor;
    Color fogColor;
    Vector3 cameraPosition;
    float directStrength;
    float ambientStrength;
    float shadowStrength;
    float fogDensity;
    float fogStart;
    // Nonzero only for the spherical Homeworld atmosphere. Weather and
    // molecular attenuation are kept separate on orbital sight lines.
    float seaRadius;
    float weatherExtinction;
    WorldCloudField clouds;
    float underwaterAmount;
    float underwaterDepth;
    float causticStrength;
    float wetness;
    float exposure;
    float saturation;
    float warmth;
    float waveStrength;
    float time;
    Vector2 natureWind;
    float naturePhase;
    bool shadowsEnabled;
} WorldLightingState;

#endif
