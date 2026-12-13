/* V9.0 (todo/13-microvoxels.md). Verify deterministic material indices,
 * the through-crack and the V8 control geometry. This does not test the
 * shader or measure performance. */
#include "presentation/micro_rock.h"
#include "world/home_nature.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "raymath.h"

static void TestCrack(int n)
{
    MicroRock rock, repeat;
    assert(MicroRockGenerate(&rock, n) && rock.n == n);
    assert(MicroRockGenerate(&repeat, n));
    assert(memcmp(rock.cells, repeat.cells, sizeof(rock.cells)) == 0);
    assert(memcmp(rock.palette, repeat.palette, sizeof(rock.palette)) == 0);
    assert(rock.palette[0].a == 0);
    int touched = 0;
    for (int z = 0; z < n; z++) {
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                int material = rock.cells[x + n*(y + n*z)];
                if (x >= n/2-1 && x <= n/2 && y >= n/2-1 && y <= n/2)
                    assert(material == 0);
                if (!material) continue;
                assert(material < 8 && rock.palette[material].a == 255);
                touched |= (x == 0) | ((x == n-1) << 1) |
                           ((y == 0) << 2) | ((y == n-1) << 3) |
                           ((z == 0) << 4) | ((z == n-1) << 5);
            }
        }
    }
    assert(touched == 63);
    /* A framed aperture, with stone on the sides, above and below. */
    int middle = n/2 + n*(n/2 + n*(n/2));
    assert(rock.cells[middle - n/4] && rock.cells[middle + n/4]);
    assert(rock.cells[middle - n*(n/2-1)] && rock.cells[middle + n*(n/2-2)]);
}

static void TestOriginal(void)
{
    assert(MicroRockOriginal().vertexCount == 0);
    assert(HomeNatureLoad(HOME_NATURE_PATH) > 0);
    Mesh mesh = MicroRockOriginal();
    int count;
    const NatureTriangle *source = HomeNatureRockTriangles(&count);
    assert(source && count == mesh.triangleCount && mesh.vertexCount == 3*count);
    assert(mesh.vertices && mesh.normals && mesh.colors && !mesh.indices);
    for (int i = 0; i < mesh.vertexCount; i++)
        assert(memcmp(mesh.colors + 4*i, &source[i/3].color, sizeof(Color)) == 0);
    HomeNatureUnload();
    assert(MicroRockOriginal().vertexCount == 0);

    BoundingBox box = GetMeshBoundingBox(mesh);
    assert(Vector3Equals(box.min, Vector3Zero()));
    assert(Vector3Equals(box.max, Vector3One()));
    for (int i = 0; i < count; i++) {
        Vector3 p[3];
        memcpy(p, mesh.vertices + 9*i, sizeof(p));
        Vector3 expected = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p[1], p[0]),
                                                               Vector3Subtract(p[2], p[0])));
        for (int v = 0; v < 3; v++) {
            Vector3 normal;
            memcpy(&normal, mesh.normals + 9*i + 3*v, sizeof(normal));
            assert(Vector3DotProduct(normal, expected) > 0.9999f);
        }
    }
    MemFree(mesh.vertices);
    MemFree(mesh.normals);
    MemFree(mesh.colors);
}

int main(void)
{
    MicroRock invalid;
    assert(!MicroRockGenerate(NULL, 32));
    assert(!MicroRockGenerate(&invalid, 0));
    assert(!MicroRockGenerate(&invalid, 64));
    TestCrack(16);
    TestCrack(32);
    TestOriginal();
    puts("micro rock tests passed");
    return 0;
}
