#include "presentation/coastal_landmark.h"
#include "presentation/micro_rock.h"
#include "presentation/world_renderer.h"
#include "world/block_atlas.h"
#include "world/coastal_rock.h"
#include "world/surface_topology.h"
#include "world/terrain.h"
#include "world/world_environment.h"
#include "world/world_state.h"
#include "core/perf.h"
#include "raymath.h"
#include <string.h>

typedef struct RockSlot {
    uint64_t frame, world;
    uint32_t generation, hash, stamp;
    CoastalRockSite site;
    bool valid, far, present;
    Matrix transform;
    Vector3 center;
} RockSlot;

static struct {
    Model nearModel, farModel;
    RockSlot slots[MAX_ACTIVE_CHUNKS];
    uint64_t frame;
    uint32_t seed;
    float distance;
    bool active, attempted;
    CoastalRockView view;
} rocks;

static Model Upload(int n)
{
    Mesh mesh = MicroRockLoad(n);
    if (!mesh.vertices) return (Model){0};
    mesh.texcoords = MemAlloc(mesh.vertexCount*2*sizeof(float));
    mesh.texcoords2 = MemAlloc(mesh.vertexCount*2*sizeof(float));
    if (!mesh.texcoords || !mesh.texcoords2) goto fail;
    Vector2 uv[6];
    AtlasUVs(TEX_WHITE, uv);
    for (int i = 0; i < mesh.vertexCount; i++) {
        mesh.texcoords[2*i] = (uv[0].x+uv[2].x)*.5f;
        mesh.texcoords[2*i+1] = (uv[0].y+uv[2].y)*.5f;
        mesh.texcoords2[2*i] = 1;
        mesh.texcoords2[2*i+1] = 0;
    }
    if (!MicroRockUpload(&mesh)) goto fail;
    Model model = LoadModelFromMesh(mesh);
    SetMaterialTexture(model.materials, MATERIAL_MAP_DIFFUSE, ChunksBlockAtlas());
    return model;
fail:
    UnloadMesh(mesh);
    return (Model){0};
}

bool CoastalRockInit(void)
{
    if (rocks.attempted) return rocks.nearModel.meshCount != 0;
    rocks.attempted = true;
    rocks.nearModel = Upload(32);
    rocks.farModel = Upload(16);
    if (rocks.nearModel.meshCount && rocks.farModel.meshCount) return true;
    if (rocks.nearModel.meshCount) UnloadModel(rocks.nearModel);
    if (rocks.farModel.meshCount) UnloadModel(rocks.farModel);
    rocks.nearModel = rocks.farModel = (Model){0};
    TraceLog(LOG_WARNING, "Cannot load coastal rock meshes");
    return false;
}

void CoastalRockShutdown(void)
{
    if (rocks.nearModel.meshCount) UnloadModel(rocks.nearModel);
    if (rocks.farModel.meshCount) UnloadModel(rocks.farModel);
    memset(&rocks, 0, sizeof(rocks));
}

void CoastalRockPrepare(bool home)
{
    rocks.view = (CoastalRockView){0};
    rocks.distance = INFINITY;
    rocks.frame++;
    rocks.seed = WorldGetSeed();
    rocks.active = home && WorldTerrainMode() == TERRAIN_VARIED;
}

static void Submit(Matrix transform, bool far, bool shadow, Color tint,
                   ChunkRenderCoverageStats *coverage)
{
    Model *model = far ? &rocks.farModel : &rocks.nearModel;
    if (shadow) {
        WorldRendererDrawShadowModelTransformed(model, transform);
        coverage->shadowSolidDraws++;
        coverage->shadowSolidTriangles += model->meshes->triangleCount;
        rocks.view.shadows++;
    } else {
        PerfRecordDrawCall(PERF_DRAW_SOLID);
        WorldRendererDrawModelTransformed(model, transform, tint, false);
        coverage->mainSolidDraws++;
        coverage->mainSolidTriangles += model->meshes->triangleCount;
        if (!far) rocks.view.nearCount++;
    }
}

void CoastalRockPreview(Vector3 corner, float size, Vector3 camera, bool *far,
                        bool shadow, Color tint, ChunkRenderCoverageStats *coverage)
{
    if (!rocks.nearModel.meshCount) return;
    Vector3 center = Vector3AddValue(corner, size*.5f);
    if (shadow && !WorldRendererShadowSphereVisible(center, size)) return;
    *far = MicroRockFar(*far, Vector3DistanceSqr(center, camera), size);
    Matrix m = MatrixMultiply(MatrixScale(size,size,size), MatrixTranslate(corner.x,corner.y,corner.z));
    Submit(m, *far, shadow, tint, coverage);
    if (!shadow) rocks.view.previews++;
}

static void Pose(RockSlot *slot, const SurfaceDrawView *view)
{
    const float size = 3;
    Vector3 camera = view->camera.position;
    SurfaceFrame reference = SurfaceFrameAtMapCoordinates(0, view->originX + (double)camera.x,
                                                          view->originZ + (double)camera.z, 0);
    SurfaceFrame patch = SurfaceFrameAt(slot->site.base);
    Vector3 p = SurfaceFrameRelativePoint(&reference, patch.preciseOrigin);
    p.x += camera.x;
    p.z += camera.z;
    Vector3 up = SurfaceFrameTransformVector(&patch, &reference, (Vector3){0,1,0});
    Vector3 front = SurfaceFrameTransformVector(&patch, &reference,
        slot->site.alongU ? (Vector3){1,0,0} : (Vector3){0,0,1});
    Vector3 right = Vector3CrossProduct(up, front);
    // Seat the bottom slightly below the tangent plane so curvature leaves no gap.
    slot->center = Vector3Add(p, Vector3Scale(up, size*.5f-.12f));
    Matrix basis = {.m0=right.x,.m1=right.y,.m2=right.z, .m4=up.x,.m5=up.y,.m6=up.z,
                    .m8=front.x,.m9=front.y,.m10=front.z,
                    .m12=slot->center.x,.m13=slot->center.y,.m14=slot->center.z,.m15=1};
    Matrix local = MatrixMultiply(MatrixTranslate(-.5f,-.5f,-.5f),MatrixScale(size,size,size));
    slot->transform = MatrixMultiply(local, basis);
    slot->far = MicroRockFar(slot->far, Vector3DistanceSqr(slot->center,camera), size);
}

void CoastalRockDraw(int index, const SurfaceDrawView *view, bool shadow, Color tint,
                     ChunkRenderCoverageStats *coverage)
{
    if (!rocks.active) return;
    const Camera3D *camera = &view->camera;
    const Chunk *chunk = &ChunksView()[index];
    uint32_t hash;
    if (!CoastalRockCandidate(chunk, rocks.seed, &hash)) return;
    RockSlot *slot = &rocks.slots[index];
    if (slot->frame != rocks.frame) {
        slot->frame = rocks.frame;
        const ChunkSection *s = ChunkGetSectionConst(chunk, HOME_SEA_LEVEL/SURFACE_SECTION_HEIGHT);
        slot->present = false;
        if (!s) { slot->valid = false; return; }
        if (!slot->valid || slot->generation != chunk->generation || slot->hash != hash ||
            slot->world != chunk->cubeWorldGeneration || slot->stamp != s->dirtyStamp) {
            slot->generation = chunk->generation;
            slot->world = chunk->cubeWorldGeneration;
            slot->hash = hash;
            slot->stamp = s->dirtyStamp;
            slot->valid = true;
            CoastalRockSite previous = slot->site;
            slot->site = (CoastalRockSite){0};
            if (!CoastalRockFind(chunk, s, hash, &slot->site) ||
                previous.base.u != slot->site.base.u || previous.base.v != slot->site.base.v ||
                previous.base.face != slot->site.base.face || previous.base.radial != slot->site.base.radial)
                slot->far = false;
        }
        slot->present = slot->site.base.radial && ChunksSectionSolidModel(chunk,s);
        if (slot->present) Pose(slot, view);
    }
    if (!slot->present) return;
    if (shadow ? !WorldRendererShadowSphereVisible(slot->center, 3) :
                 !SphereInFrustum(camera, slot->center, 3)) return;
    if (!CoastalRockInit()) return;
    Submit(slot->transform, slot->far, shadow, tint, coverage);
    if (shadow) return;
    rocks.view.visible++;
    float distance = Vector3DistanceSqr(slot->center, camera->position);
    if (distance < rocks.distance) {
        rocks.distance = distance;
        rocks.view.nearest = slot->site.base;
        rocks.view.center = Vector3Add(slot->center, view->offset);
    }
}

CoastalRockView CoastalRockSnapshot(void) { return rocks.view; }
