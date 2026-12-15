/* V9.0 (todo/13-microvoxels.md). Verify that the CPU mesh exactly covers
 * exposed voxel faces with correct material and winding. GPU depth and
 * image agreement are covered separately by the hidden scene test. */
#include "presentation/micro_rock.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void CheckEmpty(const MicroRock *rock)
{
    Mesh mesh = MicroRockExtract(rock);
    assert(!mesh.vertexCount && !mesh.triangleCount);
    assert(!mesh.vertices && !mesh.normals && !mesh.colors);
    unsigned char *data;
    assert(!MicroRockPack(rock, &data) && !data);
}

static void CheckPacked(const MicroRock *rock, const Mesh *original)
{
    unsigned char *data;
    int size = MicroRockPack(rock, &data);
    if (original->vertexCount / 6 > 16384) {
        assert(!size && !data);
        return;
    }
    assert(data && size > 0);
    Mesh mesh = MicroRockUnpack(data, size, rock->n);
    assert(mesh.indices && mesh.triangleCount == original->triangleCount);
    assert(mesh.vertexCount == original->vertexCount / 6 * 4);
    for (int i = 0; i < original->vertexCount; i++) {
        int j = mesh.indices[i];
        assert(j < mesh.vertexCount);
        assert(!memcmp(mesh.vertices + 3*j, original->vertices + 3*i, 3*sizeof(float)));
        assert(!memcmp(mesh.normals + 3*j, original->normals + 3*i, 3*sizeof(float)));
        assert(!memcmp(mesh.colors + 4*j, original->colors + 4*i, 4));
    }
    RL_FREE(mesh.vertices);
    RL_FREE(mesh.normals);
    RL_FREE(mesh.colors);
    RL_FREE(mesh.indices);
    assert(!MicroRockUnpack(data, size-1, rock->n).vertices);
    assert(!MicroRockUnpack(data, size, rock->n+1).vertices);
    data[size-1] = 0;
    assert(!MicroRockUnpack(data, size, rock->n).vertices);
    RL_FREE(data);
}

// Expand each output rectangle back to unit faces. Every occupied-to-air
// boundary must occur exactly once, with the material of the occupied cell.
static int CheckSurface(const MicroRock *rock)
{
    Mesh mesh = MicroRockExtract(rock);
    assert(mesh.vertexCount > 0 && mesh.vertexCount % 6 == 0);
    assert(mesh.triangleCount*3 == mesh.vertexCount && !mesh.indices);
    assert(mesh.vertices && mesh.normals && mesh.colors);
    CheckPacked(rock, &mesh);
    const int n = rock->n;
    unsigned char seen[32*32*32] = {0};
    for (int k = 0; k < mesh.vertexCount; k += 6) {
        const float *normal = mesh.normals + 3*k;
        int axis = normal[0] ? 0 : normal[1] ? 1 : 2;
        int u = (axis + 1) % 3, v = (axis + 2) % 3;
        assert(fabsf(normal[axis]) == 1 && !normal[u] && !normal[v]);
        int positive = normal[axis] > 0;
        int p[6][3], lo[3] = {n,n,n}, hi[3] = {0};
        for (int t = 0; t < 6; t++) {
            assert(!memcmp(normal, mesh.normals + (k+t)*3, 3*sizeof(float)));
            assert(!memcmp(mesh.colors + k*4, mesh.colors + (k+t)*4, 4));
            for (int d = 0; d < 3; d++) {
                float x = mesh.vertices[(k+t)*3 + d]*n;
                assert(x >= 0 && x <= n && fabsf(x - roundf(x)) < 0.0001f);
                p[t][d] = (int)roundf(x);
                if (p[t][d] < lo[d]) lo[d] = p[t][d];
                if (p[t][d] > hi[d]) hi[d] = p[t][d];
            }
        }
        assert(lo[axis] == hi[axis] && lo[u] < hi[u] && lo[v] < hi[v]);
        int corners[2] = {0};
        for (int t = 0; t < 6; t++) {
            assert(p[t][u] == lo[u] || p[t][u] == hi[u]);
            assert(p[t][v] == lo[v] || p[t][v] == hi[v]);
            int corner = (p[t][u] == hi[u]) + 2*(p[t][v] == hi[v]);
            corners[t/3] |= 1 << corner;
        }
        // Two triangles must share a diagonal, never an edge or a whole triangle.
        int shared = corners[0] & corners[1];
        assert(shared == 9 || shared == 6);
        for (int t = 0; t < 6; t += 3) {
            int *a = p[t], *b = p[t+1], *c = p[t+2];
            int cross = (b[u]-a[u])*(c[v]-a[v]) - (b[v]-a[v])*(c[u]-a[u]);
            assert(cross*normal[axis] == (hi[u]-lo[u])*(hi[v]-lo[v]));
        }
        int cell[3];
        cell[axis] = lo[axis] - positive;
        assert(cell[axis] >= 0 && cell[axis] < n);
        int bit = 1 << (axis*2 + positive);
        for (cell[u] = lo[u]; cell[u] < hi[u]; cell[u]++) {
            for (cell[v] = lo[v]; cell[v] < hi[v]; cell[v]++) {
                int index = cell[0] + n*(cell[1] + n*cell[2]);
                int material = rock->cells[index];
                assert(material && !(seen[index] & bit));
                assert(!memcmp(mesh.colors + k*4, &rock->palette[material], 4));
                seen[index] |= bit;
            }
        }
    }
    for (int i = 0; i < n*n*n; i++) {
        if (!rock->cells[i]) continue;
        int expected = 0;
        for (int axis = 0, step = 1; axis < 3; axis++, step *= n) {
            int coord = i / step % n;
            if (coord == 0 || !rock->cells[i-step]) expected |= 1 << (axis*2);
            if (coord == n-1 || !rock->cells[i+step]) expected |= 2 << (axis*2);
        }
        assert(seen[i] == expected);
    }
    RL_FREE(mesh.vertices);
    RL_FREE(mesh.normals);
    RL_FREE(mesh.colors);
    return mesh.vertexCount / 6;
}

int main(void)
{
    MicroRock rock = {0};
    rock.palette[1] = (Color){42, 48, 89, 255};
    rock.palette[7] = (Color){22, 17, 91, 133};
    CheckEmpty(NULL);
    CheckEmpty(&rock);
    rock.n = 33;
    CheckEmpty(&rock);
    rock.n = 1;
    CheckEmpty(&rock);
    rock.cells[0] = 8;
    CheckEmpty(&rock);
    rock.cells[0] = 1;
    assert(CheckSurface(&rock) == 6);
    rock.n = 2;
    rock.cells[1] = 7;
    assert(CheckSurface(&rock) == 10);
    for (int n = 16; n <= 32; n *= 2) {
        rock.n = n;
        memset(rock.cells, 1, n*n*n);
        assert(CheckSurface(&rock) == 6);
        for (int z = 0; z < n; z++) {
            for (int y = n/4; y < 3*n/4; y++) {
                for (int x = n/4; x < 3*n/4; x++) rock.cells[x+n*(y+n*z)] = 0;
            }
        }
        assert(CheckSurface(&rock) == 16);
    }
    // Opposing faces of adjacent cells on the same plane must never merge.
    rock.n = 7;
    for (int i = 0; i < 343; i++) rock.cells[i] = i % 2;
    assert(CheckSurface(&rock) == 171*6);
    rock.n = 32;
    for (int i = 0; i < 32*32*32; i++) rock.cells[i] = (i + i/32 + i/1024) % 2;
    assert(CheckSurface(&rock) == 16384*6);
    puts("test_micro_mesh passed");
    return 0;
}
