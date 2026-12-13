#include "presentation/micro_rock.h"

#include <stdlib.h>
#include <string.h>

static void EmitRectangle(Mesh *mesh, int axis, int plane, int i, int j,
                          int width, int height, int face, const MicroRock *rock)
{
    // The cyclic u,v basis has u x v = +axis. Reverse winding for -axis.
    static const int corners[2][6] = {{0, 3, 1, 0, 2, 3}, {0, 1, 3, 0, 3, 2}};
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    const Color color = rock->palette[abs(face)];
    for (int k = 0; k < 6; k++) {
        int corner = corners[face > 0][k];
        int vertex = mesh->vertexCount++;
        float *position = mesh->vertices + vertex*3;
        float *normal = mesh->normals + vertex*3;
        position[axis] = (float)plane / rock->n;
        position[u] = (float)(i + width*(corner & 1)) / rock->n;
        position[v] = (float)(j + height*(corner >> 1)) / rock->n;
        normal[axis] = face > 0 ? 1.0f : -1.0f;
        normal[u] = normal[v] = 0.0f;
        memcpy(mesh->colors + vertex*4, &color, 4);
    }
}

// A signed material encodes both color and which side of a plane is solid.
// Count first so the CPU buffers retained by raylib fit the merged surface.
static int ExtractRectangles(const MicroRock *rock, Mesh *mesh)
{
    const int n = rock->n;
    const int stride[3] = {1, n, n*n};
    int8_t mask[32][32];
    int rectangles = 0;
    for (int axis = 0; axis < 3; axis++) {
        int du = stride[(axis + 1) % 3], dv = stride[(axis + 2) % 3];
        for (int plane = 0; plane <= n; plane++) {
            for (int j = 0; j < n; j++) {
                for (int i = 0; i < n; i++) {
                    int index = plane*stride[axis] + i*du + j*dv;
                    int a = plane > 0 ? rock->cells[index - stride[axis]] : 0;
                    int b = plane < n ? rock->cells[index] : 0;
                    mask[j][i] = (a && b) ? 0 : a - b;
                }
            }
            for (int j = 0; j < n; j++) {
                for (int i = 0; i < n; ) {
                    int face = mask[j][i];
                    if (!face) {
                        i++;
                        continue;
                    }
                    int width = 1, height = 1;
                    while (i + width < n && mask[j][i + width] == face) width++;
                    while (j + height < n &&
                           memcmp(&mask[j][i], &mask[j + height][i], width) == 0) height++;
                    for (int row = j; row < j + height; row++) memset(&mask[row][i], 0, width);
                    if (mesh) EmitRectangle(mesh, axis, plane, i, j, width, height, face, rock);
                    rectangles++;
                    i += width;
                }
            }
        }
    }
    return rectangles;
}

Mesh MicroRockExtract(const MicroRock *rock)
{
    if (!rock || rock->n < 1 || rock->n > 32) return (Mesh){0};
    for (int i = 0; i < rock->n*rock->n*rock->n; i++) {
        if (rock->cells[i] >= sizeof(rock->palette)/sizeof(rock->palette[0])) return (Mesh){0};
    }
    int count = ExtractRectangles(rock, NULL);
    if (!count) return (Mesh){0};

    Mesh mesh = {0};
    mesh.vertices = RL_MALLOC(count*6*3*sizeof(float));
    mesh.normals = RL_MALLOC(count*6*3*sizeof(float));
    mesh.colors = RL_MALLOC(count*6*4);
    if (!mesh.vertices || !mesh.normals || !mesh.colors) {
        RL_FREE(mesh.vertices);
        RL_FREE(mesh.normals);
        RL_FREE(mesh.colors);
        return (Mesh){0};
    }
    ExtractRectangles(rock, &mesh);
    mesh.triangleCount = mesh.vertexCount / 3;
    return mesh;
}
