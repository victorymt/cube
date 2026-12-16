#include "presentation/windmill.h"
#include "presentation/world_renderer.h"
#include "core/perf.h"
#include "world/block_atlas.h"
#include "world/home_nature.h"
#include "world/surface_topology.h"
#include "world/home_windmill.h"
#include "world/weather.h"
#include "world/world_state.h"
#include "world/world_environment.h"
#include "raymath.h"
#include <stdlib.h>
#include <string.h>

typedef struct MillSlot {
    uint64_t frame, revision;
    SurfaceAddress site;
    int facing;
    Matrix tower, rotor;
    Vector3 hub;
    float angle;
} MillSlot;

static struct {
    Model tower, rotor;
    Vector3 pivot;
    MillSlot slots[MAX_ACTIVE_CHUNKS];
    uint64_t frame;
    uint32_t seed;
    bool active;
    double angle, seconds;
    float distance;
    WindmillView view;
} mills;

static Model UploadPart(const NaturePart *part)
{
    Mesh mesh = {.vertexCount = part->count*3, .triangleCount = part->count};
    int n = mesh.vertexCount;
    mesh.vertices = MemAlloc(n*3*sizeof(float));
    mesh.normals = MemAlloc(n*3*sizeof(float));
    mesh.texcoords = MemAlloc(n*2*sizeof(float));
    mesh.texcoords2 = MemAlloc(n*2*sizeof(float));
    mesh.colors = MemAlloc(n*4);
    if (!mesh.vertices || !mesh.normals || !mesh.texcoords || !mesh.texcoords2 || !mesh.colors) {
        UnloadMesh(mesh);
        return (Model){0};
    }
    Vector2 uv[6];
    AtlasUVs(TEX_WHITE, uv);
    for (int i = 0; i < n; i++) {
        const NatureTriangle *t = &part->triangles[i/3];
        memcpy(mesh.vertices+3*i, &t->p[i%3], sizeof(Vector3));
        memcpy(mesh.normals+3*i, &t->normal, sizeof(Vector3));
        memcpy(mesh.colors+4*i, &t->color, 4);
        memcpy(mesh.texcoords+2*i, &uv[i%3], sizeof(Vector2));
        mesh.texcoords2[2*i] = 1;
        mesh.texcoords2[2*i+1] = 0;
    }
    UploadMesh(&mesh, false);
    Model model = LoadModelFromMesh(mesh);
    SetMaterialTexture(model.materials, MATERIAL_MAP_DIFFUSE, ChunksBlockAtlas());
    return model;
}

void WindmillShutdown(void)
{
    if (mills.tower.meshCount) UnloadModel(mills.tower);
    if (mills.rotor.meshCount) UnloadModel(mills.rotor);
    memset(&mills, 0, sizeof(mills));
}

void WindmillInit(void)
{
    NaturePart tower, rotor;
    if (HomeWindmillRead(HOME_WINDMILL_PATH, &tower, &rotor)) {
        mills.tower = UploadPart(&tower);
        mills.rotor = UploadPart(&rotor);
        mills.pivot = rotor.pivot;
        free(tower.triangles);
        free(rotor.triangles);
        if (mills.tower.meshCount && mills.rotor.meshCount) return;
    }
    WindmillShutdown();
    TraceLog(LOG_WARNING, "Cannot load " HOME_WINDMILL_PATH);
}

double WindmillSpeed(float wind)
{
    /* Cut out in a gale and hold the current orientation. */
    return wind > .05f && wind < .9f ? .22 + 1.45*wind : 0;
}

Matrix WindmillRotor(Matrix tower, Vector3 pivot, float angle)
{
    Matrix local = MatrixMultiply(MatrixRotateZ(angle), MatrixTranslate(pivot.x, pivot.y, pivot.z));
    return MatrixMultiply(local, tower);
}

void WindmillPrepare(bool home, double seconds)
{
    mills.frame++;
    mills.view = (WindmillView){0};
    mills.distance = INFINITY;
    uint32_t seed = WorldGetSeed();
    double dt = seconds - mills.seconds;
    if (seed != mills.seed || dt < 0) {
        mills.angle = 0;
        dt = 0;
    }
    mills.seconds = seconds;
    mills.seed = seed;
    mills.active = home && WorldTerrainMode() == TERRAIN_VARIED && mills.tower.meshCount;
    if (!mills.active) return;
    mills.view.speed = WindmillSpeed(WeatherWindIntensity());
    mills.angle = fmod(mills.angle + dt*mills.view.speed, 2*PI);
}

static void Pose(MillSlot *slot, const SurfaceDrawView *view, uint32_t hash)
{
    Vector3 p = view->camera.position;
    SurfaceFrame reference = SurfaceFrameAtMapCoordinates(0, view->originX + (double)p.x,
                                                            view->originZ + (double)p.z, 0);
    SurfaceFrame patch = SurfaceFrameAt(slot->site);
    Vector3 origin = SurfaceFrameRelativePoint(&reference, patch.preciseOrigin);
    Vector3 up = SurfaceFrameTransformVector(&patch, &reference, (Vector3){0,1,0});
    Vector3 front = SurfaceFrameTransformVector(&patch, &reference, (Vector3){0,0,1});
    Vector3 right = Vector3CrossProduct(up, front);
    Matrix basis = {.m0=right.x,.m1=right.y,.m2=right.z, .m4=up.x,.m5=up.y,.m6=up.z,
                    .m8=front.x,.m9=front.y,.m10=front.z,
                    .m12=origin.x+p.x,.m13=origin.y,.m14=origin.z+p.z,.m15=1};
    slot->tower = MatrixMultiply(MatrixRotateY(slot->facing < 0 ? PI : 0), basis);
    slot->angle = mills.angle + (hash & 255)*(PI/512);
    slot->rotor = WindmillRotor(slot->tower, mills.pivot, slot->angle);
    slot->hub = Vector3Transform(mills.pivot, slot->tower);
}

void WindmillDraw(int index, const SurfaceDrawView *view, bool shadow, Color tint,
                  ChunkRenderCoverageStats *coverage)
{
    if (!mills.active) return;
    const Camera3D *camera = &view->camera;
    const Chunk *chunk = &ChunksView()[index];
    uint32_t hash;
    if (!HomeWindmillCandidate(chunk, mills.seed, &hash)) return;
    MillSlot *slot = &mills.slots[index];
    if (slot->frame != mills.frame) {
        slot->frame = mills.frame;
        uint64_t revision = ((uint64_t)chunk->generation<<32) | hash;
        for (int i = 0; i < chunk->sectionCount; i++) {
            const ChunkSection *s = chunk->sections[i];
            revision = revision*1099511628211ull ^ ((uint64_t)(unsigned)s->sectionY<<32) ^ s->dirtyStamp;
        }
        if (revision != slot->revision) {
            slot->revision = revision;
            slot->facing = HomeWindmillSite(chunk, &slot->site);
        }
        if (slot->facing) Pose(slot, view, hash);
    }
    if (!slot->facing) return;
    const ChunkSection *base = ChunkGetSectionConst(chunk, (slot->site.radial-1)/SURFACE_SECTION_HEIGHT);
    if (!base || !ChunksSectionSolidModel(chunk, base)) return;
    if (shadow ? !WorldRendererShadowSphereVisible(slot->hub, 12) :
                 !SphereInFrustum(camera, slot->hub, 12)) return;
    if (shadow) mills.view.shadows++;
    else {
        mills.view.visible++;
        float distance = Vector3DistanceSqr(camera->position, slot->hub);
        if (distance < mills.distance) {
            mills.distance = distance;
            mills.view.nearest = slot->site;
            mills.view.angle = slot->angle;
            mills.view.hub = Vector3Add(slot->hub, view->offset);
        }
    }
    for (int i = 0; i < 2; i++) {
        Model *model = i ? &mills.rotor : &mills.tower;
        Matrix transform = i ? slot->rotor : slot->tower;
        if (shadow) {
            WorldRendererDrawShadowModelTransformed(model, transform);
            coverage->shadowSolidDraws++;
            coverage->shadowSolidTriangles += model->meshes->triangleCount;
        } else {
            PerfRecordDrawCall(PERF_DRAW_SOLID);
            WorldRendererDrawModelTransformed(model, transform, tint, false);
            coverage->mainSolidDraws++;
            coverage->mainSolidTriangles += model->meshes->triangleCount;
        }
    }
}

WindmillView WindmillSnapshot(void) { return mills.view; }
