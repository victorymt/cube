/* Intent: verify stage 2 of todo/15-subvoxel-system.md at face boundaries.
 * Scope: mesh winding, texture continuity, aperture and spherical projection.
 * Excludes GPU lighting and shadow maps, covered by test_subvoxel_e2e.py.
 */
#include "presentation/subvoxel_mesh.h"
#include "raymath.h"
#include "world/block_atlas.h"
#include "world/surface_pose.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static Vector3 Vertex(const float *v, int i)
{
    return (Vector3){ v[3 * i], v[3 * i + 1], v[3 * i + 2] };
}

static void Projection(const Mesh *mesh, int u, int v, int faces)
{
    SurfaceAddress site = { 0, SURFACE_FACE_POS_X, u, v, 125 };
    SurfaceFrame patch = SurfaceFrameAt(site);
    unsigned mask = 0;
    for (int i = 0; i < mesh->vertexCount; i++) {
        Vector3 local = Vertex(mesh->vertices, i);
        SurfaceVector p = SurfaceFrameLocalToPlanet(&patch, local);
        SurfaceCoordinates coord;
        assert(SurfaceCoordinatesFromPoint(p, &coord));
        mask |= 1u << coord.face;
        assert(fabs((coord.radial - 125) * 8 - round((coord.radial - 125) * 8)) < .01);
    }
    int touched = 0;
    for (; mask; mask >>= 1) touched += mask & 1;
    assert(touched == faces);
}

int main(void)
{
    SubvoxelVolume *v = SubvoxelCreate(NULL, NULL);
    SubvoxelBox box = { { -16, 0, -8 }, { 16, 24, 8 } };
    SubvoxelShape wall[] = {
        { SUBVOXEL_BOX, { BLOCK_BRICK, 1 }, .geometry.box = box },
        { SUBVOXEL_BOX, { BLOCK_AIR, 0 }, .geometry.box = { { -4, 8, -8 }, { 4, 16, 8 } } }
    };
    double radius = SURFACE_RADIUS_BLOCKS + 125;
    assert(!SubvoxelBuildMesh(v, box, radius).vertices);
    assert(SubvoxelApply(v, box, wall, 2));
    assert(!SubvoxelBuildMesh(v, box, NAN).vertices);
    Mesh mesh = SubvoxelBuildMesh(v, box, radius);
    int faces = 2 * (32 * 24 + 24 * 16 + 16 * 32) - 2 * 8 * 8 + 4 * 8 * 16;
    assert(mesh.vertexCount == 6 * faces && mesh.triangleCount == 2 * faces);
    Vector2 tile[6];
    AtlasUVs(TextureForBlockFace(BLOCK_BRICK, 0), tile);
    int aperture = 0;
    for (int i = 0; i < mesh.vertexCount; i += 3) {
        Vector3 a = Vertex(mesh.vertices, i), b = Vertex(mesh.vertices, i + 1),
                c = Vertex(mesh.vertices, i + 2);
        Vector3 normal =
            Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
        assert(Vector3DotProduct(normal, Vertex(mesh.normals, i)) > .999f);
        /* The axis of the opening must hit neither end cap. Its right
         * inner wall must face inward, even when viewed from the back. */
        Vector3 center = Vector3Scale(Vector3Add(a, Vector3Add(b, c)), 1.0f / 3);
        assert(fabsf(center.x) > .49f || fabsf(center.y - 1.5f) > .49f);
        if (fabsf(center.x - .5f) < .002f && fabsf(center.y - 1.5f) < .49f && fabsf(center.z) < .99f) {
            assert(normal.x < -.999f);
            ++aperture;
        }
        float lo = 1, hi = 0;
        for (int j = i; j < i + 3; j++) {
            float u = mesh.texcoords[2 * j];
            lo = fminf(lo, u);
            hi = fmaxf(hi, u);
        }
        assert(lo >= tile[0].x && hi <= tile[1].x);
        assert(fabsf((hi - lo) * 8 - (tile[1].x - tile[0].x)) < 1e-6f);
    }
    assert(aperture == 2 * 8 * 16);
    Projection(&mesh, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS/2, 1);
    Projection(&mesh, SURFACE_FACE_BLOCKS-1, SURFACE_FACE_BLOCKS/2, 2);
    Projection(&mesh, SURFACE_FACE_BLOCKS-1, 0, 3);
    UnloadMesh(mesh);
    SubvoxelDestroy(v);
    puts("subvoxel mesh tests passed");
    return 0;
}
