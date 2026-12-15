/* Intent: all six generated species have physical, editable wood.
 * Scope: shared silhouettes, seams, taper, ownership, cuts and tile meshing.
 * Excludes GPU submission and inventory (pine-bay-tree.dsl).
 * Requirement: todo/15-subvoxel-system.md, stage 4.
 */
#include "world/home_tree_wood.h"
#include "world/home_tree_shape.h"
#include "world/surface_cube.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static bool Present(void *ctx, SurfaceAddress a)
{
    return !ctx || !SurfaceAddressEqual(*(SurfaceAddress *)ctx, a);
}

static int Width(const HomeTreeWood *w, int y)
{
    int count = 0;
    for (int x = -24; x < 24; x++) {
        SubvoxelValue v;
        assert(SubvoxelRead(w->volume, (SubvoxelPos){x, y, 0}, &v));
        if (v.owner == 1) count++;
    }
    return count;
}

static void Species(int taxon, int u, int v)
{
    const FloraTaxon *t = FloraTaxonAt(taxon);
    SurfaceAddress root = {0, SURFACE_FACE_POS_X, u, v, 111};
    FloraStructureInstance tree = {.rootAddress = root,
                                   .taxonId = taxon,
                                   .groundY = 110,
                                   .maxY = 130,
                                   .shapeHash = 0x99d937u,
                                   .primaryBlock = t->primaryBlock,
                                   .accentBlock = t->accentBlock};
    HomeTreeWood w;
    assert(HomeTreeWoodBuild(&w, &tree, Present, NULL));
    HomeTreeProfile p = HomeTreeProfileFor(taxon, tree.shapeHash, 20);
    assert(w.branchCount > 0 && p.trunkHeight == HomeTreeTrunkHeight(taxon, tree.shapeHash));
    assert(Width(&w, 0) > Width(&w, 12));
    assert(Width(&w, 12) >= Width(&w, p.trunkHeight * 8 - 1));
    assert(fabs(Width(&w, 12) - 16 * p.radius) <= 2);
    if (u == 0 && v == 0) {
        bool crossed = false;
        for (unsigned i = 0; i < w.branchCount; i++)
            crossed |= w.branches[i].face != root.face;
        assert(crossed);
    }
    SurfaceVector origin = SurfacePointFromLocal(&w.scene.basis, (Vector3){0, 1.5, -3});
    SubvoxelHit hit;
    assert(SubvoxelSceneRay(&w.scene, origin, w.scene.basis.forward, 5, &hit));
    SurfaceAddress log;
    assert(HomeTreeLogAt(&w, hit, &log));
    assert(log.u == root.u && log.v == root.v && log.radial == 112);
    assert(fabs(hit.distance - (3 - p.radius)) < .16);
    int foot = Width(&w, 0), upper = Width(&w, 19);
    assert(upper > 0);
    SubvoxelDestroy(w.volume);
    assert(HomeTreeWoodBuild(&w, &tree, Present, &log));
    assert(Width(&w, 0) == foot && Width(&w, 19) == upper && Width(&w, 12) == 0);
    assert(!SubvoxelSceneRay(&w.scene, origin, w.scene.basis.forward, 5, &hit));
    SubvoxelDestroy(w.volume);
    HomeTreeTier tiers[3];
    int n = HomeTreeCrown(taxon, tree.shapeHash, 20, 9, 7, tiers);
    assert(n >= 2 && n <= 3 && tiers[0].bottom == p.crownBase && tiers[n - 1].top == 19);
    for (int i = 1; i < n; i++)
        assert(tiers[i - 1].top + 1 == tiers[i].bottom);
}

int main(void)
{
    assert(HomeTreeProfileFor(FLORA_TAXON_OAK, 9u << 16, 14).radius > 1);
    assert(HomeTreeProfileFor(FLORA_TAXON_BIRCH, 0, 14).radius < .25);
    for (int i = FLORA_TAXON_OAK; i <= FLORA_TAXON_WILLOW; i++) {
        Species(i, 2048, 2048);
        Species(i, 0, 2048);
        Species(i, 0, 0);
    }
    puts("natural tree wood tests passed");
}
