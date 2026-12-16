#include "presentation/subvoxel_gallery.h"
#include "core/perf.h"
#include "presentation/subvoxel_mesh.h"
#include "presentation/world_renderer.h"
#include "raymath.h"
#include "world/actor_motion.h"
#include "world/home_tree_wood.h"

static struct {
    Model model;
    uint64_t revision;
} gallery;

void SubvoxelGalleryClear(void)
{
    if (gallery.model.meshCount) UnloadModel(gallery.model);
    gallery.model = (Model){0};
    gallery.revision = 0;
}

static bool Refresh(const SubvoxelScene *scene)
{
    if (scene && gallery.revision == scene->revision) return true;
    SubvoxelGalleryClear();
    if (!scene) return false;
    Mesh mesh = SubvoxelBuildMesh(scene->volume, scene->bounds, scene->radius);
    if (!mesh.vertices) return false;
    UploadMesh(&mesh, false);
    if (!mesh.vaoId || !mesh.vboId) {
        UnloadMesh(mesh);
        return false;
    }
    gallery.model = LoadModelFromMesh(mesh);
    SetMaterialTexture(gallery.model.materials, MATERIAL_MAP_DIFFUSE, ChunksBlockAtlas());
    gallery.revision = scene->revision;
    return true;
}

static bool GalleryTransform(const SubvoxelScene *scene, Vector3 eye, Vector3 offset, Matrix *out)
{
    SurfacePose pose;
    SurfaceBasis b;
    if (!WorldActorPoseFromLocal(Vector3Add(eye, offset), &pose) || !SurfacePoseBasis(&pose, &b)) return false;
    const SurfaceBasis *s = &scene->basis;
    Vector3 p = Vector3Add(eye, SurfacePointToLocal(&b, s->origin));
    *out = (Matrix){.m0 = SurfaceVectorDot(b.right, s->right),
                    .m1 = SurfaceVectorDot(b.up, s->right),
                    .m2 = SurfaceVectorDot(b.forward, s->right),
                    .m4 = SurfaceVectorDot(b.right, s->up),
                    .m5 = SurfaceVectorDot(b.up, s->up),
                    .m6 = SurfaceVectorDot(b.forward, s->up),
                    .m8 = SurfaceVectorDot(b.right, s->forward),
                    .m9 = SurfaceVectorDot(b.up, s->forward),
                    .m10 = SurfaceVectorDot(b.forward, s->forward),
                    .m12 = p.x,
                    .m13 = p.y,
                    .m14 = p.z,
                    .m15 = 1};
    return true;
}

void SubvoxelGalleryGuide(Vector3 eye, SubvoxelHit hit, const SurfaceAddress *treeRoot)
{
    SubvoxelScene tree = {.revision = hit.revision};
    const SubvoxelScene *scene = SubvoxelSceneCurrent();
    if (treeRoot) {
        if (!HomeTreeFrame(*treeRoot, &tree)) return;
        scene = &tree;
    }
    Matrix pose;
    if (!scene || hit.revision != scene->revision || !GalleryTransform(scene, eye, Vector3Zero(), &pose)) return;
    Vector3 v[8];
    for (int i = 0; i < 8; ++i) {
        SubvoxelPos p = {hit.cell.x + (i & 1), hit.cell.y + ((i >> 1) & 1), hit.cell.z + (i >> 2)};
        v[i] = Vector3Transform(SubvoxelProject(p, scene->radius), pose);
        v[i] = Vector3Lerp(v[i], eye, .003f);
        for (int j = 1; j < 8; j *= 2)
            if (i & j) DrawLine3D(v[i], v[i ^ j], WHITE);
    }
}

void SubvoxelGalleryDraw(const SurfaceDrawView *view, bool shadow, Color tint,
                         ChunkRenderCoverageStats *coverage)
{
    const SubvoxelScene *scene = SubvoxelSceneCurrent();
    Matrix pose;
    const Camera3D *camera = &view->camera;
    if (!Refresh(scene) || !GalleryTransform(scene, camera->position, view->offset, &pose)) return;
    Vector3 center = Vector3Transform((Vector3){0, 2, 0}, pose);
    if (shadow) {
        if (!WorldRendererShadowSphereVisible(center, 9)) return;
        WorldRendererDrawShadowModelTransformed(&gallery.model, pose);
        coverage->shadowSolidDraws++;
        coverage->shadowSolidTriangles += gallery.model.meshes->triangleCount;
    } else {
        if (!SphereInFrustum(camera, center, 9)) return;
        PerfRecordDrawCall(PERF_DRAW_SOLID);
        WorldRendererDrawModelTransformed(&gallery.model, pose, tint, false);
        coverage->mainSolidDraws++;
        coverage->mainSolidTriangles += gallery.model.meshes->triangleCount;
    }
}
