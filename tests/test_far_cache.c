/* Two builds used the same cube version and cached different heights at a
 * shared edge. Exercise the actual on-disk patch path in fresh processes,
 * with controlled column heights. Mesh rendering stays in the LOD replay. */
#define _POSIX_C_SOURCE 200809L
#include "world/surface_far_internal.h"
#include "world/terrain_cube_internal.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

struct TerrainCubeContext {
    WorldSurfaceSnapshot world;
    uint64_t identity;
    int bed;
};

const WorldSurfaceSnapshot *TerrainCubeContextSnapshot(const TerrainCubeContext *context)
{ return &context->world; }

uint64_t TerrainCubeContextSampleIdentity(const TerrainCubeContext *context)
{ return context->identity; }

static int calls;

bool FarSampleCell(const TerrainCubeContext *context, SurfaceAddress address,
                   int step, FarCell *cell)
{
    assert(address.face == 0 && step == 16);
    ++calls;
    // Distinct sentinels exercise both bytes of the block and ice depth
    // beside the cliff offset, even when the record size stays unchanged.
    int slot = address.u / step + 2 * (address.v / step);
    *cell = (FarCell){.bed=context->bed, .water=context->bed, .block=BLOCK_COLOR_END-slot,
                      .iceDepth=340+slot, .cliffShift=13+slot};
    return true;
}

static void Check(const char *sampler, uint64_t identity, int bed, bool hit)
{
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        TerrainCubeContext ctx = {
            .world.context = {.active=true, .kind=WORLD_SURFACE_HOME, .seed=1234,
                              .topology=SURFACE_TOPOLOGY_CUBE_V2},
            .identity=identity, .bed=bed
        };
        FarPatch patch = {.size=32, .step=16};
        assert(FarSamplePatch(&patch, &ctx, sampler));
        assert(patch.cached == hit && calls == (hit ? 0 : 4));
        for (int i = 0; i < 4; ++i) {
            const FarCell *cell = &patch.cells[i];
            assert(cell->bed == ctx.bed && cell->water == ctx.bed);
            assert(cell->block == BLOCK_COLOR_END-i);
            assert(cell->iceDepth == 340+i && cell->cliffShift == 13+i);
        }
        _exit(0);
    }
    int status = 0;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(void)
{
    char dir[] = "/tmp/voxelcraft-far.XXXXXX";
    assert(mkdtemp(dir) && setenv("XDG_CACHE_HOME", dir, 1) == 0);
    char file[sizeof(dir)+32];
    snprintf(file, sizeof(file), "%s/voxelcraft-far.bin", dir);
    const char *a = FAR_SAMPLE_SHA256;
    assert(a && strlen(a) == 64);
    char b[65];
    memcpy(b, a, sizeof(b));
    b[63] = a[63] == '0' ? '1' : '0';
    Check(NULL, 1, 50, false);
    assert(access(file, F_OK) < 0);
    Check(a, 1, 80, false);
    Check(a, 1, 80, true);
    // The last digit differs. The slot, both versions and the tile match.
    Check(b, 1, 87, false);
    Check(b, 1, 87, true);
    Check(a, 1, 80, false);
    Check(a, 1, 80, true);
    Check(b, UINT64_C(1) << 32 | 1, 93, false);
    Check(b, UINT64_C(1) << 32 | 1, 93, true);
    assert(truncate(file, 4) == 0);
    Check(a, 1, 80, false);
    Check(a, 1, 80, true);
    assert(unlink(file) == 0 && rmdir(dir) == 0);
    puts("Far sample cache identity passed");
}
