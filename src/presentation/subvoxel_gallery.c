#include "presentation/subvoxel_gallery.h"
#include "core/perf.h"
#include "presentation/subvoxel_mesh.h"
#include "presentation/world_renderer.h"
#include "raymath.h"
#include "world/surface_topology.h"
#include "world/world_surface_snapshot.h"

/* The preview is anchored in the same geographic frame as the camera. A
 * surface change invalidates the entire preview, including its GPU storage. */
static struct {
    Model model;
    Vector2 map;
    float height, yaw;
    uint64_t generation;
} gallery;

static Mesh Samples(double radius)
{
    static const SubvoxelBox bounds = { { -52, -8, -18 }, { 52, 48, 18 } };
    static const SubvoxelShape recipe[] = {
        { SUBVOXEL_BOX, { BLOCK_DRESSED_STONE, 0 }, .geometry.box = { { -52, -8, -18 }, { 52, 0, 18 } } },
        /* Slender birch and a wider, forked oak. */
        { SUBVOXEL_SEGMENT,
          { BLOCK_BIRCH_LOG, 1 },
          .geometry.segment = { { -42, 0, 0 }, { -41, 38, 0 }, 2.5, 1 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_BIRCH_LOG, 1 },
          .geometry.segment = { { -41, 21, 0 }, { -47, 30, 1 }, 1, .5 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_BIRCH_LOG, 1 },
          .geometry.segment = { { -41, 26, 0 }, { -35, 35, -2 }, 1, .5 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -22, 0, 0 }, { -21, 38, 1 }, 7, 2 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -21, 19, 0 }, { -11, 34, 3 }, 3, 1 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -21, 26, 1 }, { -31, 38, -2 }, 2.5, .75 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -22, 7, 0 }, { -31, 0, 6 }, 4, 1.5 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -22, 7, 0 }, { -15, 0, 9 }, 4, 1.5 } },
        { SUBVOXEL_SEGMENT,
          { BLOCK_OAK_LOG, 2 },
          .geometry.segment = { { -22, 7, 0 }, { -19, 0, -10 }, 4, 1.5 } },
        /* Tunnel and window pierce the entire object. */
        { SUBVOXEL_ELLIPSOID, { BLOCK_STONE, 3 }, .geometry.ellipsoid = { { 4, 9, 0 }, { 14, 12, 10 } } },
        { SUBVOXEL_ELLIPSOID, { BLOCK_AIR, 0 }, .geometry.ellipsoid = { { 4, 10, 0 }, { 5, 5, 24 } } },
        { SUBVOXEL_BOX, { BLOCK_BRICK, 4 }, .geometry.box = { { 21, 0, -2 }, { 49, 27, 2 } } },
        { SUBVOXEL_BOX, { BLOCK_AIR, 0 }, .geometry.box = { { 27, 8, -2 }, { 43, 21, 2 } } },
    };
    SubvoxelVolume *v = SubvoxelCreate(NULL, NULL);
    Mesh mesh = { 0 };
    if (v && SubvoxelApply(v, bounds, recipe, sizeof(recipe) / sizeof(recipe[0])))
        mesh = SubvoxelBuildMesh(v, bounds, radius);
    SubvoxelDestroy(v);
    return mesh;
}

void SubvoxelGalleryClear(void)
{
    if (gallery.model.meshCount) UnloadModel(gallery.model);
    gallery.model = (Model){ 0 };
}

bool SubvoxelGalleryPlace(Vector3 p, float yaw)
{
    if (!WorldIsSurfaceActive() || !isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z) || !isfinite(yaw))
        return false;
    Mesh mesh = Samples(SURFACE_RADIUS_BLOCKS + p.y);
    if (!mesh.vertices) return false;
    UploadMesh(&mesh, false);
    if (!mesh.vaoId || !mesh.vboId) {
        UnloadMesh(mesh);
        return false;
    }
    Model model = LoadModelFromMesh(mesh);
    SetMaterialTexture(model.materials, MATERIAL_MAP_DIFFUSE, ChunksBlockAtlas());
    SubvoxelGalleryClear();
    gallery.model = model;
    gallery.generation = WorldCurrentGeneration();
    gallery.map = (Vector2){ WorldSurfaceMapOriginX() + p.x, WorldSurfaceMapOriginZ() + p.z };
    gallery.height = p.y;
    gallery.yaw = yaw;
    return true;
}

void SubvoxelGalleryDraw(const Camera3D *camera, bool shadow, Color tint,
                         ChunkRenderCoverageStats *coverage)
{
    if (!gallery.model.meshCount) return;
    if (gallery.generation != WorldCurrentGeneration()) {
        SubvoxelGalleryClear();
        return;
    }
    Vector3 p = camera->position;
    Vector2 map = { WorldSurfaceMapOriginX() + p.x, WorldSurfaceMapOriginZ() + p.z };
    Matrix basis =
        SurfacePatchTransformAtMap(WorldCurrentSurfaceId(), map, (Vector3){ p.x, 0, p.z }, gallery.map, 0);
    Matrix pose = MatrixMultiply(MatrixTranslate(0, gallery.height, 0), basis);
    pose = MatrixMultiply(MatrixRotateY(gallery.yaw), pose);
    Vector3 center = Vector3Transform((Vector3){ 0, 2, 0 }, pose);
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
