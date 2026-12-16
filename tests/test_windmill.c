/* Homeworld landmarks (todo/12-natural-landscapes.md). Catch incompatible
 * Blender pivots, off-axis rotation and placement over gaps or trees after
 * edits. The hidden windmill scene covers actual GPU submission and shadows. */
#include "presentation/windmill.h"
#include "world/home_nature.h"
#include "world/home_windmill.h"
#include "raymath.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

static void TestParts(void)
{
    NaturePart tower, rotor;
    assert(!HomeWindmillRead(HOME_NATURE_PATH, &tower, &rotor));
    assert(HomeWindmillRead(HOME_WINDMILL_PATH, &tower, &rotor));
    assert(tower.count == 1992 && rotor.count == 984);
    assert(Vector3Distance(rotor.pivot, (Vector3){0,8.35f,3.22f}) < .001f);
    Matrix pose = MatrixMultiply(MatrixRotateY(1.5f), MatrixTranslate(10,20,30));
    Vector3 hub = Vector3Transform(rotor.pivot, pose);
    for (int i = 0; i < 32; i++) {
        float a = 2*PI*i/32;
        Matrix turn = WindmillRotor(pose, rotor.pivot, a);
        assert(Vector3Distance(Vector3Transform(Vector3Zero(), turn), hub) < .0001f);
        Vector3 end = Vector3Transform((Vector3){6,0,0}, turn);
        Vector3 expected = Vector3Add(rotor.pivot, (Vector3){6*cosf(a),6*sinf(a),0});
        assert(Vector3Distance(end, Vector3Transform(expected, pose)) < .0001f);
    }
    assert(!WindmillSpeed(0) && !WindmillSpeed(1));
    assert(WindmillSpeed(.6f) > WindmillSpeed(.12f) && WindmillSpeed(.12f) > 0);
    free(tower.triangles);
    free(rotor.triangles);
}

static void TestSite(void)
{
    ChunkSection ground = {.sectionY=5}, air = {.sectionY=6};
    ChunkSection *sections[] = {&ground, &air};
    Chunk chunk = {.cubeGrid=true, .sections=sections, .sectionCount=2,
                   .cubeKey={0,0,SURFACE_FACE_CHUNKS/2,SURFACE_FACE_CHUNKS/2}};
    uint32_t h, again;
    int selected = 0;
    for (unsigned seed = 1; seed <= 100; seed++) {
        bool valid = HomeWindmillCandidate(&chunk, seed, &h);
        assert(valid == HomeWindmillCandidate(&chunk, seed, &again) && again == h);
        selected += valid;
    }
    assert(selected > 0 && selected < 100);
    chunk.cubeKey.bodyId = 1;
    assert(!HomeWindmillCandidate(&chunk, 1, &h));
    chunk.cubeKey.bodyId = 0;
    SurfaceAddress site;
    for (int x = 0; x < 16; x++) for (int z = 0; z < 16; z++)
        for (int y = 0; y < 16; y++) ground.blocks[x][y][z] = BLOCK_STONE;
    assert(!HomeWindmillSite(&chunk, &site));
    for (int x = 0; x < 16; x++) for (int z = 13; z < 16; z++)
        for (int y = 10; y < 16; y++) ground.blocks[x][y][z] = BLOCK_AIR;
    assert(HomeWindmillSite(&chunk, &site) == -1);
    assert(site.radial == 96 && site.u == SURFACE_FACE_BLOCKS/2+8 && site.v == SURFACE_FACE_BLOCKS/2+8);
    air.blocks[12][6][11] = BLOCK_PINE_LOG;
    assert(!HomeWindmillSite(&chunk, &site));
    air.blocks[12][6][11] = BLOCK_AIR;
    ground.blocks[7][15][7] = ground.blocks[7][14][7] = BLOCK_AIR;
    assert(!HomeWindmillSite(&chunk, &site));
}

int main(void)
{
    TestParts();
    TestSite();
    puts("Windmill tests passed");
    return 0;
}
