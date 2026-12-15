/* Intent: exercise interactive fine cells on a spherical Homeworld.
 * Scope: projected rays, continuous body sweeps, journal replay and corrupt saves.
 * Excludes the GPU, ordinary cube hits and actual mouse dispatch (DSL replay).
 * Requirement: todo/15-subvoxel-system.md, stage 3.
 */
#include "world/subvoxel_scene.h"
#include "world/world_environment.h"
#include "world/block_edits.h"
#include "core/config.h"
#include <assert.h>
#include <math.h>

static WorldDimension dimension = WORLD_DIMENSION_HOME;
static unsigned first, last;
WorldDimension WorldCurrentDimension(void)
{
    return dimension;
}
void WorldRecordSubvoxelEdit(unsigned begin, unsigned end)
{
    first = begin;
    last = end;
}
void WorldForgetSubvoxelEdits(void)
{
    first = last = 0;
}

static bool SceneRay(float x, float y, float z, double limit, SubvoxelHit *out)
{
    const SubvoxelScene *s = SubvoxelSceneCurrent();
    return SubvoxelSceneRay(s, SurfacePointFromLocal(&s->basis, (Vector3){x, y, z}), s->basis.forward,
                            limit, out);
}

static void TestQueries(void)
{
    assert(SubvoxelScenePlace((Vector2){-2047.68f, 1604.77f}, 176, 1.570796f));
    SubvoxelHit hit;
    assert(!SceneRay(.5f, 1.25f, -2, 4, &hit));
    assert(!SceneRay(.5f, 1.25f, 0, 4, &hit));
    assert(!SceneRay(4, 1.55f, -2, 4, &hit));
    assert(!SceneRay(3, .5f, -2, 1.7, &hit));
    assert(SceneRay(3, .5f, -2, 2, &hit));
    assert(hit.value.owner == 4 && hit.cell.z == -2 && hit.normal.z == -1 &&
           fabs(hit.distance - 1.75) < .002);
    assert(SceneRay(3, .5f, 0, 2, &hit) && hit.distance == 0);
    assert(SceneRay(-2.7f, 1.55f, -2, 4, &hit) && hit.value.owner == 2);
    assert(SubvoxelSceneCut(hit, true) > 512);
    assert(!SubvoxelSceneCut(hit, true));
    assert(!SceneRay(-2.7f, 1.55f, -2, 4, &hit));
    assert(SceneRay(-2.7f, 2.1f, -2, 4, &hit));
    assert(SubvoxelSceneReplay(first, last, false));
    assert(!SubvoxelSceneReplay(first, last, false));
    assert(SceneRay(-2.7f, 1.55f, -2, 4, &hit) && hit.value.owner == 2);
    double before = hit.distance;
    assert(SubvoxelSceneCut(hit, false) == 1);
    assert(SceneRay(-2.7f, 1.55f, -2, 4, &hit) && fabs(hit.distance - before - .125) < .001);
    assert(!SubvoxelSceneCarve((SubvoxelBox){{-53, 0, 0}, {1, 1, 1}}));
}

static void TestSweep(void)
{
    assert(SubvoxelScenePlace((Vector2){0}, 130, 0));
    const SubvoxelScene *s = SubvoxelSceneCurrent();
    SurfacePose center, feet;
    assert(SurfacePoseFromGeographic(0, 0, 0, 130, 0, 0, &center));
    Vector3 half = {PLAYER_RADIUS, PLAYER_HEIGHT * .5f, PLAYER_RADIUS}, forward = {0, 0, 5};
    double t;
    assert(SurfacePoseDisplace(&center, .5, -2, 0, &feet));
    assert(SubvoxelSceneSweep(s, &feet, half, forward, &t) && t > 0 && t < .4);
    assert(SurfacePoseDisplace(&center, 4, -2, 0, &feet));
    assert(SubvoxelSceneSweep(s, &feet, half, forward, &t) && fabs(t - .294) < .004);
    assert(!SubvoxelSceneSweep(s, &feet, half, (Vector3){0}, &t));
    assert(SubvoxelSceneSweep(s, &feet, half, (Vector3){0, -1, 0}, &t) && t < .003);
    assert(SubvoxelSceneCarve((SubvoxelBox){{27, 0, -2}, {43, 8, 2}}) == 512);
    assert(!SubvoxelSceneSweep(s, &feet, half, forward, &t));
    assert(SubvoxelSceneReplay(first, last, false));
    assert(SubvoxelSceneSweep(s, &feet, half, forward, &t));
    assert(SubvoxelSceneReplay(first, last, true));
    assert(!SubvoxelSceneSweep(s, &feet, half, forward, &t));
    /* Leave one thin layer. Both endpoints are free. */
    assert(SubvoxelSceneCarve((SubvoxelBox){{21, 0, -2}, {27, 27, 1}}));
    assert(SurfacePoseDisplace(&center, 3, -2, 0, &feet));
    assert(SubvoxelSceneSweep(s, &feet, half, forward, &t) && t > .36 && t < .38);
}

static void TestSave(void)
{
    FILE *file = tmpfile();
    assert(file && SubvoxelSceneSave(file));
    SubvoxelSceneClear();
    assert(!SubvoxelSceneCurrent());
    rewind(file);
    assert(SubvoxelSceneLoad(file));
    dimension = WORLD_DIMENSION_PLANET;
    assert(!SubvoxelSceneCurrent());
    dimension = WORLD_DIMENSION_HOME;
    SubvoxelHit hit;
    assert(!SceneRay(4, .5, -2, 4, &hit));
    assert(SceneRay(3, .5, -2, 4, &hit) && hit.cell.z == 1);
    uint64_t revision = hit.revision;
    /* Duplicate the first removal. Rejection keeps the previous scene. */
    unsigned char bytes[4];
    assert(!fseek(file, 32, SEEK_SET) && fread(bytes, 4, 1, file) == 1);
    assert(!fseek(file, 36, SEEK_SET) && fwrite(bytes, 4, 1, file) == 1);
    rewind(file);
    assert(!SubvoxelSceneLoad(file));
    assert(!fseek(file, 8, SEEK_SET) && fputc(2, file) != EOF);
    rewind(file);
    assert(!SubvoxelSceneLoad(file));
    fclose(file);
    file = tmpfile();
    assert(file && fputs("SUBVOX01", file) >= 0);
    rewind(file);
    assert(!SubvoxelSceneLoad(file));
    fclose(file);
    assert(SubvoxelSceneCurrent()->revision == revision);
    SubvoxelSceneClear();
}

int main(void)
{
    TestQueries();
    TestSweep();
    TestSave();
    puts("subvoxel scene tests passed");
}
