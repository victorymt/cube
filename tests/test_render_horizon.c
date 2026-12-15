/* Verify the bounded V7 terrain sampling and planet-relative projection.
 * Scope includes cache reuse, generation changes and crossing a cube seam.
 * The mock draw sink checks geometry, leaving shading to the Pine Bay E2E.
 * Source: todo/12-natural-landscapes.md, V7.1. */
#include "presentation/render_horizon.h"
#include "presentation/world_renderer.h"
#include "core/config.h"
#include "core/perf.h"
#include "world/world_surface_snapshot.h"
#include "world/world_state.h"
#include "rlgl.h"
#include "raymath.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static WorldSurfaceContext world = { .active = true, .kind = WORLD_SURFACE_HOME };
static uint64_t generation = 1;
static int samples, vertices, draws;
static unsigned faces;
static bool shaderActive, expectIncoming;
static float fade;
static int fadePairs;

bool WorldRendererBeginHorizonFade(float fraction, bool incoming)
{
    assert(!shaderActive && incoming == expectIncoming);
    assert(fraction > 0 && fraction < 1);
    if (incoming) {
        assert(fraction == fade);
        fadePairs++;
    }
    fade = fraction;
    expectIncoming = !incoming;
    shaderActive = true;
    return true;
}

void EndShaderMode(void)
{
    assert(shaderActive);
    shaderActive = false;
}

static bool drawing, twoSided, coastline;
static int walls, crowns;
static uint64_t brightness;
static bool trees, river;
static Matrix projection = { .m15 = 1 };
Matrix rlGetMatrixProjection(void) { return projection; }
Matrix rlGetMatrixModelview(void) { return MatrixIdentity(); }
static TerrainMode terrain = TERRAIN_VARIED;
WorldSurfaceContext WorldCurrentSurfaceContext(void) { return world; }
uint64_t WorldCurrentGeneration(void) { return generation; }
TerrainMode WorldTerrainMode(void) { return terrain; }
const SurfaceContract *WorldCurrentSurfaceContract(void)
{
    return (const SurfaceContract *)&generation;
}

bool SurfaceContractSampleAt(const SurfaceContract *contract, SurfaceAddress a,
                             SurfaceContractSample *out)
{
    assert(contract == WorldCurrentSurfaceContract());
    assert(SurfaceAddressIsValid(a) && a.bodyId == world.bodyId);
    faces |= 1u << a.face;
    samples++;
    *out = (SurfaceContractSample){ .elevation = 90, .seaLevel = 80, .biome = trees ? BIOME_PLAINS : BIOME_DESERT,
        .woodedStand = trees, .riverCorridor = river };
    if (coastline && a.face == SURFACE_FACE_POS_X) {
        *out = (SurfaceContractSample){ .elevation = 60, .seaLevel = 80,
            .waterDepth = 20, .waterSurface = 81 };
    }
    return true;
}
void PerfRecordDrawCall(PerfDrawKind kind) { assert(kind == PERF_DRAW_SOLID); draws++; }
void rlDrawRenderBatchActive(void) { assert(!drawing); }
void rlDisableBackfaceCulling(void) { twoSided = true; }
void rlEnableBackfaceCulling(void) { twoSided = false; }
void rlBegin(int mode) { assert(!drawing && mode == RL_QUADS); drawing = true; }
void rlEnd(void) { assert(drawing); drawing = false; }
void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    assert(r && g && b && a == 255);
    brightness += r + g + b;
}
void rlVertex3f(float x, float y, float z)
{
    assert(drawing && twoSided && isfinite(x) && isfinite(y) && isfinite(z));
    assert(y < 104);
    if (y >= 91) crowns++;
    static Vector3 first;
    if (vertices % 4 == 0) first = (Vector3){ x, y, z };
    else if (first.x == x && first.z == z && fabsf(first.y-y) >= 1) walls++;
    vertices++;
}

int main(void)
{
    // Five 33×33 lattices. Each coarser one reuses 17×17 points.
    const int initialSamples = 33*33 + 4*(33*33 - 17*17);
    WorldLightingState light = { .fogColor = SKYBLUE, .ambientStrength = 0.7f };
    Vector3 camera = { 2047, 112, 0 };
    world.kind = WORLD_SURFACE_PLANET;
    DrawSurfaceHorizon(camera, 8, &light);
    world.kind = WORLD_SURFACE_HOME;
    terrain = TERRAIN_FLAT;
    DrawSurfaceHorizon(camera, 8, &light);
    terrain = TERRAIN_VARIED;
    light.underwaterAmount = 1;
    assert(DrawSurfaceHorizon(camera, 8, &light) == 0);
    assert(!samples && !vertices);
    light.underwaterAmount = 0;
    for (int i = 0; i < 60; i++) {
        int before = samples;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(samples - before <= 80 && !drawing && !twoSided);
    }
    assert(samples == initialSamples && (faces & (faces-1)) != 0);
    int oldDraws = draws;
    vertices = 0;
    camera.x += 2;
    assert(DrawSurfaceHorizon(camera, 8, &light) == 8*CHUNK_SIZE);
    assert(samples == initialSamples && draws == oldDraws+1);
    assert(vertices > 20000 && vertices % 4 == 0);
    int allVertices = vertices;
    // Reusing a patch must keep the illumination dynamic.
    brightness = vertices = 0;
    DrawSurfaceHorizon(camera, 8, &light);
    uint64_t day = brightness;
    brightness = vertices = 0;
    light.ambientStrength = .25f;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(vertices == allVertices && brightness < day && samples == initialSamples);
    light.ambientStrength = .7f;
    // Restrict the clip volume to one side of the camera in world space.
    projection = (Matrix){ .m0 = 1.0f/512, .m12 = 1.0f - camera.x/512, .m15 = 1 };
    vertices = 0;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(vertices > allVertices*0.45f && vertices < allVertices*0.55f);
    projection = (Matrix){ .m12 = 2, .m15 = 1 };
    vertices = 0;
    oldDraws = draws;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(!vertices && draws == oldDraws);
    projection = (Matrix){ .m15 = 1 };
    assert(DrawSurfaceHorizon(camera, 3, &light) == 0);
    camera.x += 16;
    DrawSurfaceHorizon(camera, 8, &light);
    // At +18 the two innermost rings both move by two columns.
    assert(samples == initialSamples + 80 && !fadePairs);
    DrawSurfaceHorizon(camera, 8, &light);
    assert(samples == initialSamples + 2*2*33);
    assert(fadePairs == 1 && fade < .1f);
    float start = fade;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(fade > start);
    // The two spare rows retain the previous footprint during reversal.
    camera.x -= 16;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(fade == start && fadePairs == 3);
    oldDraws = draws;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(draws == oldDraws+1 && fadePairs == 3 && !shaderActive);
    camera.x += 16;
    for (int i = 0; i < 19; i++) {
        float previous = fade;
        oldDraws = draws;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(draws == oldDraws+2 && (!i || fade > previous));
    }
    assert(fade > .9f && !expectIncoming);
    oldDraws = draws;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(draws == oldDraws+1 && !shaderActive);
    for (int i = 0; i < 620; i++) {
        int before = samples;
        camera.x += 1;
        vertices = 0;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(samples - before <= 80 && vertices > 20000);
    }
    assert(samples >= 2*initialSamples);
    assert(!walls && !crowns);
    // A stand on the plains extends above the original cap. The same
    // sampled ground in a river corridor must not sprout any crowns.
    trees = true;
    for (int pass = 0; pass < 2; pass++) {
        river = pass != 0;
        ResetSurfaceHorizon();
        for (int i = 0; i < 60; i++) DrawSurfaceHorizon(camera, 8, &light);
        crowns = vertices = 0;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(river ? crowns == 0 : crowns > 100);
        int count = crowns;
        crowns = vertices = 0;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(crowns == count);
    }
    river = trees = false;
    walls = 0;
    // A sea/land boundary must have actual vertical faces. The old smooth
    // horizon drew the entire coast as sloping triangles.
    coastline = true;
    ResetSurfaceHorizon();
    camera.x = 2047;
    for (int i = 0; i < 60; i++) DrawSurfaceHorizon(camera, 8, &light);
    assert(walls > 0);
    camera.x += 10;
    DrawSurfaceHorizon(camera, 8, &light);
    int beforeReset = samples, beforePairs = fadePairs;
    generation++;
    vertices = 0;
    assert(DrawSurfaceHorizon(camera, 8, &light) == 0);
    assert(samples == beforeReset + 80 && vertices < 1000 && fadePairs == beforePairs);
    ResetSurfaceHorizon();
    puts("Horizon sampling, seam traversal and generation reset passed");
}
