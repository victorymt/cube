#include "presentation/micro_rock.h"
#include "world/home_nature.h"

#include <math.h>
#include <string.h>
#include "raymath.h"

/* Sample the same continuous shape at both resolutions. The bedding planes
 * tilt across the boulder. Softer seams erode further below the cap. */
static uint8_t RockMaterial(float x, float y, float z)
{
    float bed = y + 0.15f*x - 0.07f*z + 0.035f*sinf(5*x + 3*z);
    float seam = sinf(12*bed + 0.4f*cosf(8*x));
    float erosion = 0.055f*seam + 0.025f*sinf(13*z - 4*x);
    float taper = fmaxf(y - 0.18f, 0.0f);
    float u = fabsf(x + 0.08f*z - 0.10f*taper);
    float v = fabsf(z - 0.13f*x);
    if (u + 0.39f*taper > 0.99f + erosion ||
        v + 0.57f*taper > 0.98f + erosion ||
        u + v + 0.76f*taper > 1.48f + erosion ||
        bed > 0.94f - 0.12f*v + 0.04f*cosf(7*x)) return 0;

    /* A tilted through-crack with a flared mouth on either face. */
    float fracture = x - 0.25f*y - 0.055f*sinf(8*y) + 0.025f*z;
    float gap = 0.21f - 0.43f*y*y + 0.075f*z*z + 0.025f*seam;
    if (fabsf(fracture) < gap) return 0;
    if (gap > 0 && fabsf(fracture) < gap + 0.10f) return 1;
    if (bed < -0.62f) return seam < -0.25f ? 1 : 2;
    if (bed > 0.73f) return 5;
    if (seam < -0.85f) return 2;
    if (seam > 0.82f) return 4;
    return 3;
}

bool MicroRockGenerate(MicroRock *rock, int n)
{
    if (!rock || (n != 16 && n != 32)) return false;
    /* V8 stone palette, darkest to lightest. */
    *rock = (MicroRock){.n = n, .palette = {
        {0}, {103, 98, 105, 255}, {119, 117, 121, 255}, {130, 126, 120, 255},
        {153, 147, 140, 255}, {171, 163, 152, 255}
    }};
    int index = 0;
    for (int z = 0; z < n; z++)
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                rock->cells[index++] = RockMaterial((2*x+1)/(float)n - 1,
                                                    (2*y+1)/(float)n - 1,
                                                    (2*z+1)/(float)n - 1);
    return true;
}

Mesh MicroRockOriginal(void)
{
    int count;
    const NatureTriangle *triangles = HomeNatureRockTriangles(&count);
    if (!triangles || !count) return (Mesh){0};
    Vector3 lo = triangles[0].p[0], hi = lo;
    for (int i = 0; i < count; i++) {
        for (int v = 0; v < 3; v++) {
            lo = Vector3Min(lo, triangles[i].p[v]);
            hi = Vector3Max(hi, triangles[i].p[v]);
        }
    }
    Vector3 span = Vector3Subtract(hi, lo);
    if (span.x <= 0 || span.y <= 0 || span.z <= 0) return (Mesh){0};
    Mesh mesh = {.vertexCount = count*3, .triangleCount = count};
    mesh.vertices = MemAlloc(mesh.vertexCount*3*sizeof(float));
    mesh.normals = MemAlloc(mesh.vertexCount*3*sizeof(float));
    mesh.colors = MemAlloc(mesh.vertexCount*4);
    if (!mesh.vertices || !mesh.normals || !mesh.colors) {
        MemFree(mesh.vertices);
        MemFree(mesh.normals);
        MemFree(mesh.colors);
        return (Mesh){0};
    }
    for (int i = 0; i < count; i++) {
        const NatureTriangle *tri = &triangles[i];
        /* Inverse transpose of the nonuniform scale into the unit box. */
        Vector3 normal = Vector3Normalize(Vector3Multiply(tri->normal, span));
        for (int v = 0; v < 3; v++) {
            int j = i*3 + v;
            Vector3 p = Vector3Divide(Vector3Subtract(tri->p[v], lo), span);
            memcpy(mesh.vertices + 3*j, &p, sizeof(p));
            memcpy(mesh.normals + 3*j, &normal, sizeof(normal));
            memcpy(mesh.colors + 4*j, &tri->color, sizeof(Color));
        }
    }
    return mesh;
}
