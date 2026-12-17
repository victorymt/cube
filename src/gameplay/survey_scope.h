#ifndef VOXELCRAFT_SURVEY_SCOPE_H
#define VOXELCRAFT_SURVEY_SCOPE_H

#include "world/monument.h"
#include "world/world_environment.h"

#define SURVEY_MAGNIFICATION 4.0f
#define SURVEY_LOCK_DEGREES 1.5f

typedef struct SurveySignal {
    bool present, locked;
    MonumentKind kind;
    uint32_t key;
    Vector2 map;
    Vector3 direction;  // camera right, up, forward
    float range;        // ground distance to the pin in metres
} SurveySignal;

typedef struct SurveyScope {
    bool active;
    SurveySignal signal;
    bool hint;
} SurveyScope;

float SurveyScopeFov(float normalFov);
SurveySignal SurveyScan(const MonumentAtlas *atlas, WorldSurfaceContext world,
                        const Camera3D *camera);
// Selects an existing pin at the same position, preserving player edits.
uint32_t SurveyMark(const SurveyScope *scope);

#endif
