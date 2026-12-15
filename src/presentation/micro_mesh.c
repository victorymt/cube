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
    if (mesh->indices) {
        int offset = mesh->vertexCount / 4 * 6;
        for (int k = 0; k < 6; k++)
            mesh->indices[offset+k] = (unsigned short)(mesh->vertexCount + corners[face > 0][k]);
    }
    for (int k = 0; k < (mesh->indices ? 4 : 6); k++) {
        int corner = mesh->indices ? k : corners[face > 0][k];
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
static int ExtractRectangles(const MicroRock *rock, Mesh *mesh, unsigned char *packed)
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
                    if (packed) {
                        // Low bits hold axis, sign and palette index. All distances are cells.
                        *packed++ = axis | ((face > 0) << 2) | (abs(face) << 3);
                        *packed++ = plane;
                        *packed++ = i;
                        *packed++ = j;
                        *packed++ = width;
                        *packed++ = height;
                    }
                    rectangles++;
                    i += width;
                }
            }
        }
    }
    return rectangles;
}

static int RectangleCount(const MicroRock *rock)
{
    if (!rock || rock->n < 1 || rock->n > 32) return 0;
    for (int i = 0; i < rock->n*rock->n*rock->n; i++) {
        if (rock->cells[i] >= sizeof(rock->palette)/sizeof(rock->palette[0])) return 0;
    }
    return ExtractRectangles(rock, NULL, NULL);
}

static Mesh AllocateRectangles(int count, bool indexed)
{
    int vertices = count * (indexed ? 4 : 6);

    Mesh mesh = {.triangleCount = count*2};
    mesh.vertices = RL_MALLOC(vertices*3*sizeof(float));
    mesh.normals = RL_MALLOC(vertices*3*sizeof(float));
    mesh.colors = RL_MALLOC(vertices*4);
    if (indexed) mesh.indices = RL_MALLOC(count*6*sizeof(*mesh.indices));
    if (!mesh.vertices || !mesh.normals || !mesh.colors || (indexed && !mesh.indices)) {
        RL_FREE(mesh.indices);
        RL_FREE(mesh.vertices);
        RL_FREE(mesh.normals);
        RL_FREE(mesh.colors);
        return (Mesh){0};
    }
    return mesh;
}

Mesh MicroRockExtract(const MicroRock *rock)
{
    int count = RectangleCount(rock);
    if (!count) return (Mesh){0};
    Mesh mesh = AllocateRectangles(count, false);
    if (mesh.vertices) ExtractRectangles(rock, &mesh, NULL);
    return mesh;
}

// MRQ1, resolution, little-endian rectangle count, eight RGBA entries,
// followed by six bytes per greedy quad. Four vertices fit a 16-bit index.
enum { HEADER = 7 + 8*4, QUAD = 6, MAX_QUADS = 65536/4 };

int MicroRockPack(const MicroRock *rock, unsigned char **output)
{
    if (!output) return 0;
    *output = NULL;
    int count = RectangleCount(rock);
    if (!count || count > MAX_QUADS) return 0;
    int size = HEADER + QUAD*count;
    unsigned char *data = RL_MALLOC(size);
    if (!data) return 0;
    memcpy(data, "MRQ1", 4);
    data[4] = rock->n;
    data[5] = count & 255;
    data[6] = count >> 8;
    memcpy(data+7, rock->palette, 8*4);
    ExtractRectangles(rock, NULL, data+HEADER);
    *output = data;
    return size;
}

Mesh MicroRockUnpack(const unsigned char *data, int size, int n)
{
    if (!data || size < HEADER || memcmp(data, "MRQ1", 4) ||
        n < 1 || n > 32 || data[4] != n) return (Mesh){0};
    int count = data[5] | (data[6] << 8);
    if (!count || count > MAX_QUADS || size != HEADER + QUAD*count) return (Mesh){0};
    for (int k = 0; k < count; ++k) {
        const unsigned char *q = data + HEADER + QUAD*k;
        int material = q[0] >> 3;
        if ((q[0] & 3) == 3 || material < 1 || material > 7 || q[1] > n ||
            !q[4] || !q[5] || q[2]+q[4] > n || q[3]+q[5] > n) return (Mesh){0};
    }
    Mesh mesh = AllocateRectangles(count, true);
    if (!mesh.vertices) return mesh;
    MicroRock rock;
    rock.n = n;
    memcpy(rock.palette, data+7, 8*4);
    for (int k = 0; k < count; ++k) {
        const unsigned char *q = data + HEADER + QUAD*k;
        int face = (q[0] >> 3) * ((q[0] & 4) ? 1 : -1);
        EmitRectangle(&mesh, q[0] & 3, q[1], q[2], q[3], q[4], q[5], face, &rock);
    }
    return mesh;
}
