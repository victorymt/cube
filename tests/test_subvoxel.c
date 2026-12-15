/* Intent: verify shared fine-cell geometry for trunks, rocks and walls.
 * Scope: clipped generation, ownership, exposed faces and atomic edits.
 * Excludes spherical rendering, character movement and persistence.
 * Requirement: todo/15-subvoxel-system.md, local shapes (stage 1).
 */
#include "world/subvoxel.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

static const SubvoxelBox sample = { { -8, -8, -8 }, { 16, 16, 16 } };
static const SubvoxelBox unit = { { 0, 0, 0 }, { 8, 8, 8 } };
static const SubvoxelValue air = { BLOCK_AIR, 0 };
static const SubvoxelValue paint = { BLOCK_COLOR_END, UINT32_MAX };

static SubvoxelValue Read(SubvoxelVolume *v, int x, int y, int z)
{
    SubvoxelValue value;
    assert(SubvoxelRead(v, (SubvoxelPos){ x, y, z }, &value));
    return value;
}

static void Check(SubvoxelValue a, SubvoxelValue b)
{
    assert(a.material == b.material && a.owner == b.owner);
}

static void Split(void)
{
    SubvoxelPos parent;
    assert(SubvoxelSplit((SubvoxelPos){ -1, -8, -9 }, &parent) == 7 * 8 + 7);
    assert(parent.x == -1 && parent.y == -1 && parent.z == -2);
    assert(SubvoxelSplit((SubvoxelPos){ INT_MIN, INT_MAX, 8 }, &parent) == 7 * 64);
    assert(parent.x == INT_MIN / 8 && parent.y == INT_MAX / 8 && parent.z == 1);
}

/* The same shapes and addresses can be generated in independent clips. */
static const SubvoxelShape trunk[] = {
    { SUBVOXEL_SEGMENT, { BLOCK_OAK_LOG, 1 }, .geometry.segment = { { 4, 0, 4 }, { 4, 13, 4 }, 6, 1.5 } },
    { SUBVOXEL_SEGMENT, { BLOCK_WOOD, 1 }, .geometry.segment = { { 4, 0, 4 }, { 4, 13, 4 }, 2, 0.5 } },
    { SUBVOXEL_SEGMENT, { BLOCK_OAK_LOG, 1 }, .geometry.segment = { { 4, 8, 4 }, { 14, 14, -5 }, 1, 0.5 } },
};
static const SubvoxelShape rock[] = {
    { SUBVOXEL_ELLIPSOID, { BLOCK_STONE, 2 }, .geometry.ellipsoid = { { 4, 4, 4 }, { 10, 8, 7 } } },
    { SUBVOXEL_ELLIPSOID, { BLOCK_AIR, 0 }, .geometry.ellipsoid = { { 4, 4, 4 }, { 2, 2, 15 } } },
};
static const SubvoxelShape wall[] = {
    { SUBVOXEL_BOX, { BLOCK_BRICK, 3 }, .geometry.box = { { -8, 0, 3 }, { 16, 16, 5 } } },
    { SUBVOXEL_BOX, { BLOCK_AIR, 0 }, .geometry.box = { { 0, 4, 3 }, { 8, 12, 5 } } },
};

static SubvoxelVolume *Build(const SubvoxelShape *recipe, size_t count)
{
    SubvoxelVolume *v = SubvoxelCreate(NULL, NULL);
    SubvoxelVolume *split = SubvoxelCreate(NULL, NULL);
    assert(SubvoxelApply(v, sample, recipe, count));
    for (int y = 8; y >= -8; y -= 8)
        for (int z = 8; z >= -8; z -= 8)
            for (int x = 8; x >= -8; x -= 8) {
                SubvoxelBox clip = { { x, y, z }, { x + 8, y + 8, z + 8 } };
                assert(SubvoxelApply(split, clip, recipe, count));
            }
    for (int y = -8; y < 16; ++y)
        for (int z = -8; z < 16; ++z)
            for (int x = -8; x < 16; ++x) Check(Read(split, x, y, z), Read(v, x, y, z));
    SubvoxelDestroy(split);
    return v;
}

static void Samples(void)
{
    SubvoxelVolume *v = Build(trunk, 3);
    assert(Read(v, -1, 0, 4).material == BLOCK_OAK_LOG);
    Check(Read(v, -1, 10, 4), air);
    assert(Read(v, 4, 0, 4).material == BLOCK_WOOD);
    assert(Read(v, 14, 14, -5).owner == 1);
    assert(SubvoxelUndo(v) && SubvoxelParentCount(v) == 0);
    SubvoxelDestroy(v);

    v = Build(rock, 2);
    for (int z = -8; z < 16; ++z) Check(Read(v, 4, 4, z), air);
    assert(Read(v, 6, 4, 4).material == BLOCK_STONE);
    Check(Read(v, -5, -3, 4), air);
    SubvoxelDestroy(v);

    v = Build(wall, 2);
    for (int z = -8; z < 16; ++z) Check(Read(v, 4, 8, z), air);
    assert(SubvoxelSet(v, (SubvoxelPos){ 4, 8, 3 }, paint));
    Check(Read(v, 4, 8, 3), paint);
    Check(Read(v, 4, 8, 4), air);
    assert(SubvoxelUndo(v));
    Check(Read(v, 4, 8, 3), air);
    assert(Read(v, 4, 12, 3).owner == 3);
    SubvoxelDestroy(v);
}

static void ThinBranch(void)
{
    SubvoxelShape branch = { SUBVOXEL_SEGMENT,
                             { BLOCK_PINE_LOG, 5 },
                             .geometry.segment = { { -4.5, -4.5, 12.5 }, { 12.5, 12.5, -4.5 }, 0.5, 0.5 } };
    SubvoxelVolume *v = Build(&branch, 1);
    /* At a corner crossing, the next occupied cell shares a face. */
    for (int i = -5; i < 12; ++i) {
        assert(Read(v, i, i, 7 - i).owner == 5);
        assert(Read(v, i + 1, i, 7 - i).owner == 5);
        assert(Read(v, i + 1, i + 1, 7 - i).owner == 5);
    }
    assert(Read(v, 12, 12, -5).owner == 5);
    SubvoxelDestroy(v);
}

static bool Terrain(void *context, SubvoxelPos p, WorldCell *out)
{
    (void)context;
    if (p.x == 3) return false;
    *out = (WorldCell){ p.x == -1 && !p.y && !p.z ? BLOCK_STONE : BLOCK_AIR, p.x == 2 ? 5 : 0 };
    return true;
}

typedef struct Faces {
    int total, seam, stone, painted;
} Faces;

static bool Count(void *context, SubvoxelPos p, SubvoxelPos n, SubvoxelValue value)
{
    Faces *faces = context;
    assert(n.x * n.x + n.y * n.y + n.z * n.z == 1);
    ++faces->total;
    if ((p.x == 7 && n.x == 1) || (p.x == 8 && n.x == -1)) ++faces->seam;
    if (value.material == BLOCK_STONE) ++faces->stone;
    if (value.owner == paint.owner) ++faces->painted;
    return true;
}

static Faces Surface(SubvoxelVolume *v, SubvoxelBox box)
{
    Faces faces = { 0 };
    assert(SubvoxelVisitFaces(v, box, Count, &faces));
    return faces;
}

static void Seams(void)
{
    SubvoxelVolume *v = SubvoxelCreate(NULL, NULL);
    SubvoxelBox pair = { { 0, 0, 0 }, { 16, 8, 8 } };
    SubvoxelShape fill = { SUBVOXEL_BOX, paint, .geometry.box = pair };
    assert(Surface(v, pair).total == 0);
    assert(SubvoxelApply(v, pair, &fill, 1));
    Faces f = Surface(v, pair);
    assert(f.total == 640 && f.painted == 640 && f.seam == 0);
    assert(Surface(v, unit).total == 320);
    assert(SubvoxelSet(v, (SubvoxelPos){ 7, 3, 3 }, air));
    f = Surface(v, pair);
    assert(f.total == 646 && f.seam == 1);
    assert(SubvoxelUndo(v));
    assert(Surface(v, pair).total == 640);
    SubvoxelDestroy(v);

    v = SubvoxelCreate(Terrain, NULL);
    SubvoxelBox stone = { { -8, 0, 0 }, { 0, 8, 8 } };
    assert(SubvoxelSet(v, (SubvoxelPos){ 0, 3, 3 }, paint));
    assert(Surface(v, unit).total == 5);
    assert(Surface(v, stone).stone == 6 * 64 - 1);
    assert(SubvoxelSet(v, (SubvoxelPos){ -1, 3, 3 }, air));
    assert(Surface(v, unit).total == 6);
    assert(Read(v, -1, 3, 4).material == BLOCK_STONE);
    assert(SubvoxelUndo(v));
    assert(SubvoxelParentCount(v) == 1);
    assert(SubvoxelApply(v, stone, &(SubvoxelShape){ SUBVOXEL_BOX, air, .geometry.box = stone }, 1));
    assert(Surface(v, stone).total == 0);
    Check(Read(v, -1, 3, 4), air);
    assert(SubvoxelUndo(v) && Read(v, -1, 3, 4).material == BLOCK_STONE);
    SubvoxelDestroy(v);
}

static void Transactions(void)
{
    SubvoxelVolume *v = SubvoxelCreate(Terrain, NULL);
    assert(SubvoxelApply(v, sample, wall, 2));
    SubvoxelShape overlap = { SUBVOXEL_BOX, paint, .geometry.box = { { 0, 1, 3 }, { 10, 2, 4 } } };
    assert(SubvoxelApply(v, sample, &overlap, 1));
    Check(Read(v, 0, 1, 3), paint);
    assert(Read(v, 1, 1, 4).owner == 3);
    size_t parents = SubvoxelParentCount(v);
    SubvoxelShape ops[] = { wall[0],
                            { SUBVOXEL_BOX, paint, .geometry.box = { { 16, 0, 0 }, { 17, 1, 1 } } } };
    SubvoxelBox clip = { { -8, 0, 0 }, { 32, 16, 16 } };
    assert(!SubvoxelApply(v, clip, ops, 2)); /* wet */
    ops[1].geometry.box = (SubvoxelBox){ { 24, 0, 0 }, { 25, 1, 1 } };
    assert(!SubvoxelApply(v, clip, ops, 2)); /* unknown */
    SubvoxelValue value;
    assert(!SubvoxelRead(v, (SubvoxelPos){ 24, 0, 0 }, &value));
    assert(!SubvoxelSet(v, (SubvoxelPos){ 0, 0, 0 }, (SubvoxelValue){ BLOCK_WATER, 1 }));
    ops[1] = rock[0];
    ops[1].geometry.ellipsoid.radii.y = NAN;
    assert(!SubvoxelApply(v, clip, ops, 2));
    assert(SubvoxelApply(v, (SubvoxelBox){ { 0, -8, 0 }, { 8, 0, 8 } }, wall, 2));
    Check(Read(v, 0, 1, 3), paint);
    assert(SubvoxelParentCount(v) == parents && SubvoxelRevision(v) == 2);
    assert(SubvoxelUndo(v) && SubvoxelRevision(v) == 3);
    assert(!SubvoxelUndo(v));
    assert(Read(v, 0, 1, 3).owner == 3 && Read(v, 9, 1, 3).owner == 3);
    SubvoxelDestroy(v);
}

static bool Cancel(void *context, SubvoxelPos p, SubvoxelPos n, SubvoxelValue value)
{
    Count(context, p, n, value);
    return false;
}

static void Boundaries(void)
{
    SubvoxelVolume *v = SubvoxelCreate(Terrain, NULL);
    Faces f = { 0 };
    assert(SubvoxelSet(v, (SubvoxelPos){ 0, 0, 0 }, paint));
    assert(!SubvoxelVisitFaces(v, unit, Cancel, &f) && f.total == 1);
    assert(!SubvoxelVisitFaces(v, (SubvoxelBox){ { 24, 0, 0 }, { 25, 1, 1 } }, Count, &f));
    assert(SubvoxelUndo(v));
    assert(SubvoxelParentCount(v) == 0);
    SubvoxelDestroy(v);

    v = SubvoxelCreate(NULL, NULL);
    assert(SubvoxelSet(v, (SubvoxelPos){ INT_MIN, INT_MAX, -1 }, paint));
    Check(Read(v, INT_MIN, INT_MAX, -1), paint);
    assert(SubvoxelSet(v, (SubvoxelPos){ -1, 0, 0 }, paint));
    assert(SubvoxelSet(v, (SubvoxelPos){ -1, 0, 0 }, air));
    assert(SubvoxelParentCount(v) == 2); /* explicit air survives */
    Check(Read(v, -1, 0, 0), air);
    assert(SubvoxelUndo(v));
    Check(Read(v, -1, 0, 0), paint);
    assert(SubvoxelParentCount(v) == 2);
    SubvoxelDestroy(v);
}

static bool Quad(void *ctx, SubvoxelPos p, SubvoxelPos n, uint16_t material, int width, int height)
{
    int *count = ctx;
    if (!ctx) return true;
    assert(material == BLOCK_STONE && width == 8 && height == 8);
    if (n.x) assert(p.x == (n.x > 0 ? 7 : -8));
    (*count)++;
    return true;
}

static void MergedFaces(void)
{
    SubvoxelVolume *v = SubvoxelCreate(NULL, NULL);
    SubvoxelBox pair = {{-8, 0, 0}, {8, 8, 8}};
    SubvoxelShape box = {SUBVOXEL_BOX, {BLOCK_STONE, 1}, .geometry.box = pair};
    assert(v && SubvoxelApply(v, pair, &box, 1));
    int count = 0;
    assert(SubvoxelVisitTileQuads(v, Quad, &count) && count == 10);
    SubvoxelDestroy(v);

    for (int i = 0; i < 2; i++) {
        v = SubvoxelCreate(NULL, NULL);
        assert(SubvoxelSet(v, (SubvoxelPos){i ? INT_MIN : INT_MAX, 0, 0}, paint));
        assert(!SubvoxelVisitTileQuads(v, Quad, NULL));
        SubvoxelDestroy(v);
    }
}

int main(void)
{
    MergedFaces();
    Split();
    Samples();
    ThinBranch();
    Seams();
    Transactions();
    Boundaries();
    puts("subvoxel tests passed");
    return 0;
}
