/* Verify the bounded V7 terrain sampling and planet-relative projection.
 * Scope includes cache reuse, generation changes and crossing a cube seam.
 * The mock draw sink checks geometry, leaving shading to the Pine Bay E2E.
 * Source: todo/12-natural-landscapes.md, V7.1. */
#include "presentation/render_horizon.h"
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
static bool drawing, twoSided;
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
    *out = (SurfaceContractSample){ .elevation = 90, .biome = BIOME_FOREST };
    return true;
}
void PerfRecordDrawCall(PerfDrawKind kind) { assert(kind == PERF_DRAW_SOLID); draws++; }
void rlDrawRenderBatchActive(void) { assert(!drawing); }
void rlDisableBackfaceCulling(void) { twoSided = true; }
void rlEnableBackfaceCulling(void) { twoSided = false; }
void rlBegin(int mode) { assert(!drawing && mode == RL_TRIANGLES); drawing = true; }
void rlEnd(void) { assert(drawing); drawing = false; }
void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    assert(r && g && b && a == 255);
}
void rlVertex3f(float x, float y, float z)
{
    assert(drawing && twoSided && isfinite(x) && isfinite(y) && isfinite(z));
    assert(y < 91);
    vertices++;
}

int main(void)
{
    WorldLightingState light = { .fogColor = SKYBLUE, .ambientStrength = 0.7f };
    Vector3 camera = { 2047, 112, 0 };
    world.kind = WORLD_SURFACE_PLANET;
    DrawSurfaceHorizon(camera, 8, &light);
    world.kind = WORLD_SURFACE_HOME;
    terrain = TERRAIN_FLAT;
    DrawSurfaceHorizon(camera, 8, &light);
    terrain = TERRAIN_VARIED;
    light.underwaterAmount = 1;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(!samples && !vertices);
    light.underwaterAmount = 0;
    for (int i = 0; i < 60; i++) {
        int before = samples;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(samples - before <= 80 && !drawing && !twoSided);
    }
    assert(samples == 65*65 && (faces & (faces-1)) != 0);
    int oldDraws = draws;
    vertices = 0;
    camera.x += 2;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(samples == 65*65 && draws == oldDraws+1);
    assert(vertices > 20000 && vertices % 6 == 0);
    int allVertices = vertices;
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
    camera.x += 16;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(samples == 65*65 + 65);
    for (int i = 0; i < 620; i++) {
        int before = samples;
        camera.x += 1;
        vertices = 0;
        DrawSurfaceHorizon(camera, 8, &light);
        assert(samples - before <= 80 && vertices > 20000);
    }
    assert(samples >= 2*65*65);
    int beforeReset = samples;
    generation++;
    vertices = 0;
    DrawSurfaceHorizon(camera, 8, &light);
    assert(samples == beforeReset + 80 && vertices < 1000);
    ResetSurfaceHorizon();
    puts("Horizon sampling, seam traversal and generation reset passed");
}
