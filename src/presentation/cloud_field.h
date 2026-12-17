#ifndef VOXELCRAFT_CLOUD_FIELD_H
#define VOXELCRAFT_CLOUD_FIELD_H

#include "world/world_lighting.h"

static inline int CloudFieldLayerCount(const WorldLightingState *state)
{
    int count = state->seaRadius > 0 ? state->clouds.count : 0;
    return count >= 0 && count <= WORLD_CLOUD_LAYER_LIMIT ? count : 0;
}

static inline void BindCloudField(Shader shader, const WorldLightingState *state)
{
    int count = CloudFieldLayerCount(state);
    SetShaderValue(shader, GetShaderLocation(shader, "deckCount"), &count, SHADER_UNIFORM_INT);
    if (!count) return;
    const WorldCloudField *clouds = &state->clouds;
    SetShaderValue(shader, GetShaderLocation(shader, "cloudEast"), &clouds->east, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "cloudUp"), &clouds->up, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "cloudNorth"), &clouds->north, SHADER_UNIFORM_VEC3);
    SetShaderValueV(shader, GetShaderLocation(shader, "deckGeometry[0]"),
                    clouds->geometry, SHADER_UNIFORM_VEC4, count);
    SetShaderValueV(shader, GetShaderLocation(shader, "deckShape[0]"),
                    clouds->shape, SHADER_UNIFORM_VEC4, count);
    SetShaderValueV(shader, GetShaderLocation(shader, "deckDrift[0]"),
                    clouds->drift, SHADER_UNIFORM_VEC3, count);
}

#define CLOUD_FIELD_GLSL \
    "// Input vectors are in the observer's tangent frame. Rotate the sampling\n" \
    "// point back onto the body so the noise field survives a change of origin.\n" \
    "uniform vec3 cloudEast, cloudUp, cloudNorth;\n" \
    "uniform vec4 deckGeometry[6];  // height, depth, coverage, optical weight\n" \
    "uniform vec4 deckShape[6];     // scale, development, anvil, stretch\n" \
    "uniform vec3 deckDrift[6];     // planet-fixed offset in metres\n" \
    "uniform int deckCount;\n" \
    "vec3 cloudPoint(vec3 p) {\n" \
    "    return cloudEast*p.x + cloudUp*p.y + cloudNorth*p.z;\n" \
    "}\n" \
    "float cellHash(vec3 v) {\n" \
    "    vec3 p = fract(v*vec3(.1031,.1030,.0973));\n" \
    "    p += dot(p, p.yxz+33.33);\n" \
    "    return fract((p.x + p.y)*p.z);\n" \
    "}\n" \
    "float cellNoise(vec3 p) {\n" \
    "    vec3 cell = floor(p);\n" \
    "    vec3 t = fract(p);\n" \
    "    t = t*t*(3.0-2.0*t);\n" \
    "    const vec3 x = vec3(1,0,0), y = vec3(0,1,0), z = vec3(0,0,1);\n" \
    "    return mix(mix(mix(cellHash(cell),cellHash(cell+x),t.x),\n" \
    "                   mix(cellHash(cell+y),cellHash(cell+x+y),t.x),t.y),\n" \
    "               mix(mix(cellHash(cell+z),cellHash(cell+x+z),t.x),\n" \
    "                   mix(cellHash(cell+y+z),cellHash(cell+x+y+z),t.x),t.y), t.z);\n" \
    "}\n" \
    "vec3 cloudDomain(int i, vec3 radial) {\n" \
    "    vec3 q = cloudPoint(radial) + deckDrift[i];\n" \
    "    q.z *= 1.0-.73*deckShape[i].w;\n" \
    "    q.y *= 1.0+.56*deckShape[i].w;\n" \
    "    return q*deckShape[i].x;\n" \
    "}\n" \
    "// Project the billow footprint onto a fixed radius. Its crown travels with\n" \
    "// the wind, stays put during a climb and never exceeds the weather envelope.\n" \
    "// The volume and its ground shadow share the same mass and local ceiling.\n" \
    "vec2 cloudProfile(int i, vec3 p, vec3 q) {\n" \
    "    vec4 deck = deckGeometry[i];\n" \
    "    float radius = airShell.x + deck.x + .42*deck.y;\n" \
    "    vec3 column = cloudDomain(i, normalize(p)*radius);\n" \
    "    float front = cellNoise(q/16900.0);\n" \
    "    float body = cellNoise(q/3100.0);\n" \
    "    float lobe = cellNoise(column/1120.0);\n" \
    "    float field = .5 + .66*(front-.5) + .49*(body-.5) + .26*(lobe-.5);\n" \
    "    float rise = deckShape[i].y;\n" \
    "    float crown = mix(.98, .48+.52*smoothstep(.12,.88,lobe),rise);\n" \
    "    return vec2(field + .52*(deck.z-.70)-.039, crown);\n" \
    "}\n"

#define CLOUD_SHADOW_GLSL \
    "float cloudTransmission(vec3 point) {\n" \
    "    if (deckCount == 0) return 1.0;\n" \
    "    float r = length(point);\n" \
    "    float b = dot(point,sunDirection);\n" \
    "    if (b < 0.0) return 1.0;\n" \
    "    float optical = 0.0;\n" \
    "    for (int i = 0; i < deckCount; ++i) {\n" \
    "        vec4 deck = deckGeometry[i];\n" \
    "        float base = airShell.x + deck.x;\n" \
    "        if (r >= base + deck.y) continue;\n" \
    "        float mid = max(base + deck.y*.42,r);\n" \
    "        float along = sqrt(b*b+(mid-r)*(mid+r))-b;\n" \
    "        vec3 samplePoint = point+along*sunDirection;\n" \
    "        vec2 profile = cloudProfile(i,samplePoint,cloudDomain(i,samplePoint));\n" \
    "        float depth = profile.y*(1.0-smoothstep(base,base+deck.y*profile.y,r));\n" \
    "        optical += smoothstep(.392,.61,profile.x)*depth*deck.w;\n" \
    "    }\n" \
    "    return exp(-optical*3.1);\n" \
    "}\n"

#endif
