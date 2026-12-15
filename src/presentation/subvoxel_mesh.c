#include "presentation/subvoxel_mesh.h"
#include "raymath.h"
#include "world/block_atlas.h"

#include <limits.h>
#include <math.h>
#include <string.h>

typedef struct Builder {
    Mesh mesh;
    double radius;
    int count;
} Builder;

/* Keep a single tangent grid across face boundaries. Identical fine-grid
 * vertices follow the same arithmetic even when emitted from different tiles.
 * Subtract the anchor radius before conversion to float. */
static Vector3 Project(SubvoxelPos p, double radius)
{
    double x = (double)p.x / SUBVOXEL_SIDE, z = (double)p.z / SUBVOXEL_SIDE;
    double scale = (radius + (double)p.y / SUBVOXEL_SIDE) / sqrt(x * x + radius * radius + z * z);
    return (Vector3){ x * scale, radius * (scale - 1), z * scale };
}

static int TileOffset(int i)
{
    int offset = i % SUBVOXEL_SIDE;
    return offset < 0 ? offset + SUBVOXEL_SIDE : offset;
}

static bool Emit(void *context, SubvoxelPos p, SubvoxelPos n, SubvoxelValue value)
{
    Builder *b = context;
    Mesh *mesh = &b->mesh;
    /* Count first, then fill exactly one allocation per vertex stream. */
    if (!mesh->vertices) {
        if (b->count > (int)(UINT_MAX / (3 * sizeof(float))) - 6) return false;
        b->count += 6;
        return true;
    }
    if (b->count + 6 > mesh->vertexCount) return false;
    int face = n.x ? (n.x > 0 ? 0 : 1) : n.y ? (n.y > 0 ? 2 : 3) : (n.z > 0 ? 4 : 5);
    Vector2 tile[6];
    AtlasUVs(TextureForBlockFace(value.material, face), tile);
    /* A complete texture spans one block, including across negative indices. */
    int s = TileOffset(n.x ? p.z : p.x), t = TileOffset(n.y ? p.z : p.y);
    Vector3 corners[4];
    Vector2 uv[4];
    for (int i = 0; i < 4; i++) {
        int u = i & 1, v = i >> 1;
        SubvoxelPos q = { p.x + (n.x ? n.x > 0 : u), p.y + (n.y ? n.y > 0 : v),
                          p.z + (n.z   ? n.z > 0
                                 : n.x ? u
                                       : v) };
        corners[i] = Project(q, b->radius);
        uv[i] = (Vector2){ tile[0].x + (tile[2].x - tile[0].x) * (s + u) / SUBVOXEL_SIDE,
                           tile[0].y + (tile[2].y - tile[0].y) * (t + v) / SUBVOXEL_SIDE };
    }
    /* The UV plane points toward -X, -Y or +Z before winding reversal. */
    static const int forward[] = { 0, 1, 3, 0, 3, 2 }, reverse[] = { 0, 2, 3, 0, 3, 1 };
    const int *indices = n.z > 0 || n.x < 0 || n.y < 0 ? forward : reverse;
    Vector3 a = Vector3Subtract(corners[indices[1]], corners[0]);
    Vector3 c = Vector3Subtract(corners[indices[5]], corners[0]);
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(a, c));
    for (int i = 0; i < 6; i++) {
        int j = b->count++, k = indices[i];
        memcpy(mesh->vertices + j * 3, &corners[k], sizeof(Vector3));
        memcpy(mesh->normals + j * 3, &normal, sizeof(Vector3));
        memcpy(mesh->texcoords + j * 2, &uv[k], sizeof(Vector2));
        mesh->texcoords2[j * 2] = 1;
        mesh->texcoords2[j * 2 + 1] = 0;
        memset(mesh->colors + j * 4, 255, 4);
    }
    return true;
}

Mesh SubvoxelBuildMesh(const SubvoxelVolume *volume, SubvoxelBox bounds, double radius)
{
    Builder b = { .radius = radius };
    if (!volume || !isfinite(radius) || radius <= 0 || radius + (double)bounds.min.y / SUBVOXEL_SIDE <= 0 ||
        !SubvoxelVisitFaces(volume, bounds, Emit, &b) || !b.count)
        return (Mesh){ 0 };
    int n = b.count;
    b.count = 0;
    b.mesh = (Mesh){ .vertexCount = n,
                     .triangleCount = n / 3,
                     .vertices = MemAlloc(n * 3 * sizeof(float)),
                     .normals = MemAlloc(n * 3 * sizeof(float)),
                     .texcoords = MemAlloc(n * 2 * sizeof(float)),
                     .texcoords2 = MemAlloc(n * 2 * sizeof(float)),
                     .colors = MemAlloc(n * 4) };
    if (!b.mesh.vertices || !b.mesh.normals || !b.mesh.texcoords || !b.mesh.texcoords2 || !b.mesh.colors ||
        !SubvoxelVisitFaces(volume, bounds, Emit, &b) || b.count != n) {
        UnloadMesh(b.mesh);
        return (Mesh){ 0 };
    }
    return b.mesh;
}
