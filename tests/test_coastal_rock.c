/* Pine Bay landmarks (todo/12-natural-landscapes.md). Verify deterministic
 * siting, dry support, shoreline clearance and LOD hysteresis on synthetic
 * cells. The separate coastal replay checks actual terrain and GPU passes. */
#include "presentation/micro_rock.h"
#include "world/coastal_rock.h"
#include "world/home_windmill.h"
#include "world/terrain.h"
#include <assert.h>
#include <stdio.h>

static void TestCandidates(void)
{
    Chunk chunk = {.cubeGrid=true, .cubeKey={0,2,SURFACE_FACE_CHUNKS/2,SURFACE_FACE_CHUNKS/2}};
    int selected = 0;
    uint32_t hash, again;
    for (unsigned seed = 1; seed <= 100; ++seed) {
        bool candidate = CoastalRockCandidate(&chunk, seed, &hash);
        assert(candidate == CoastalRockCandidate(&chunk, seed, &again) && again == hash);
        assert(candidate != HomeWindmillCandidate(&chunk, seed, &again));
        selected += candidate;
    }
    assert(selected && selected < 100);
    chunk.cubeGrid = false;
    assert(!CoastalRockCandidate(&chunk, 1, &hash));
    chunk.cubeGrid = true;
    chunk.cubeKey.bodyId = 1;
    assert(!CoastalRockCandidate(&chunk, 1, &hash));
    chunk.cubeKey = (SurfaceCubeChunkKey){0,2,0,0};
    assert(!CoastalRockCandidate(&chunk, 1, &hash));
}

static void TestShelf(int du, int dv)
{
    Chunk chunk = {.cubeGrid=true, .cubeKey={0,2,SURFACE_FACE_CHUNKS/2-3,SURFACE_FACE_CHUNKS/2}};
    unsigned char water[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE] = {0};
    ChunkSection s = {.sectionY=HOME_SEA_LEVEL/SURFACE_SECTION_HEIGHT,
                      .waterVolumes=&water[0][0][0]};
    CoastalRockSite site;
    for (int x = 7; x <= 9; x++) for (int z = 7; z <= 9; z++)
        s.blocks[x][2][z] = BLOCK_SAND;
    s.blocks[8][2][8] = BLOCK_SHALE;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
    water[8+4*du][0][8+4*dv] = 255;
    assert(CoastalRockFind(&chunk, &s, 123, &site));
    assert(site.base.face == 2 && site.base.u == SURFACE_FACE_BLOCKS/2-40 && site.base.v == SURFACE_FACE_BLOCKS/2+8);
    assert(site.base.radial == HOME_SEA_LEVEL+3 && site.alongU == (du != 0));
    s.blocks[8+2*du][4][8+2*dv] = BLOCK_STONE;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
    s.blocks[8+2*du][4][8+2*dv] = BLOCK_AIR;
    s.blocks[7][2][7] = BLOCK_AIR;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
    s.blocks[7][2][7] = BLOCK_SAND;
    s.blocks[9][5][8] = BLOCK_PINE_LOG;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
    s.blocks[9][5][8] = BLOCK_AIR;
    water[9][3][7] = 1;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
    water[9][3][7] = 0;
    assert(CoastalRockFind(&chunk, &s, 123, &site));
    s.sectionY++;
    assert(!CoastalRockFind(&chunk, &s, 123, &site));
}

int main(void)
{
    TestCandidates();
    TestShelf(1,0);
    TestShelf(-1,0);
    TestShelf(0,1);
    TestShelf(0,-1);
    assert(!MicroRockFar(false, 225, 3) && MicroRockFar(false, 226, 3));
    assert(MicroRockFar(true, 144, 3) && !MicroRockFar(true, 143, 3));
    puts("Coastal rock tests passed");
    return 0;
}
