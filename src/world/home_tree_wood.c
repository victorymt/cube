#include "world/home_tree_wood.h"
#include "world/home_tree_shape.h"
#include "world/surface_cube.h"
#include <math.h>

HomeTreeProfile HomeTreeProfileFor(int taxon, uint32_t hash, int height)
{
    /* Diameter at breast height in eighths. Use independent bits for age
     * so neighbouring trees of the same height can have different girths. */
    static const unsigned char diameters[][2] = {
        [FLORA_TAXON_OAK] = {8, 17},    [FLORA_TAXON_BIRCH] = {3, 6}, [FLORA_TAXON_ASPEN] = {4, 7},
        [FLORA_TAXON_SPRUCE] = {6, 11}, [FLORA_TAXON_PINE] = {5, 10}, [FLORA_TAXON_WILLOW] = {8, 14}};
    if ((unsigned)taxon > FLORA_TAXON_WILLOW) return (HomeTreeProfile){0};
    const unsigned char *d = diameters[taxon];
    double r = (d[0] + ((hash >> 16) % (1 + d[1] - d[0]))) * .5 / SUBVOXEL_SIDE;
    int trunk = HomeTreeTrunkHeight(taxon, hash);
    bool conifer = taxon == FLORA_TAXON_PINE || taxon == FLORA_TAXON_SPRUCE;
    int crown = conifer ? 4 : trunk - (taxon == FLORA_TAXON_WILLOW ? 5 : 4);
    if (crown < 2) crown = 2;
    int shoulder = height - (conifer ? height / 4 : 2);
    return (HomeTreeProfile){trunk, crown,          shoulder > crown ? shoulder : crown,
                             r,     r * 1.25 + .09, fmax(.11, r * .32)};
}

int HomeTreeCrown(int taxon, uint32_t hash, int height, int width, int depth, HomeTreeTier tiers[3])
{
    HomeTreeProfile p = HomeTreeProfileFor(taxon, hash, height);
    if (!p.trunkHeight || p.crownBase >= height) return 0;
    int count = 0, base = p.crownBase;
    int u = width < 4 ? 1 : width / 4, v = depth < 4 ? 1 : depth / 4;
    if ((taxon == FLORA_TAXON_PINE || taxon == FLORA_TAXON_SPRUCE) && (u > 1 || v > 1)) {
        int lower = base + (p.shoulder - base) / 2;
        tiers[count++] = (HomeTreeTier){base, lower, u, v};
        base = lower + 1;
        if (u > 1) u--;
        if (v > 1) v--;
    }
    if (base <= p.shoulder) tiers[count++] = (HomeTreeTier){base, p.shoulder, u, v};
    if (p.shoulder + 1 < height)
        tiers[count++] = (HomeTreeTier){p.shoulder + 1, height - 1, u / 2, v / 2};
    return count;
}

bool HomeTreeFrame(SurfaceAddress root, SubvoxelScene *scene)
{
    SurfaceBasis *basis = &scene->basis;
    Vector3 n, u, v;
    if (!SurfaceCubeFaceAxes(root.face, &n, &u, &v) ||
        !SurfacePointFromCoordinates(
            (SurfaceCoordinates){root.face, root.u + .5, root.v + .5, root.radial}, &basis->origin))
        return false;
    basis->up = SurfaceVectorNormalize(basis->origin);
    basis->forward =
        SurfaceVectorNormalize(SurfaceVectorCross((SurfaceVector){u.x, u.y, u.z}, basis->up));
    basis->right = SurfaceVectorCross(basis->up, basis->forward);
    scene->radius = (double)SURFACE_RADIUS_BLOCKS + root.radial;
    return true;
}

typedef struct WoodBuilder {
    HomeTreeWood *wood;
    HomeTreeHasLog hasLog;
    void *context;
    SubvoxelShape shapes[128];
    unsigned count;
    BlockType block;
    double branchRadius;
} WoodBuilder;

static SubvoxelShape Limb(WoodBuilder *b, unsigned id, SubvoxelPoint a, SubvoxelPoint c, double ra,
                          double rc)
{
    return (SubvoxelShape){SUBVOXEL_SEGMENT, {b->block, id}, .geometry.segment = {a, c, ra, rc}};
}

/* Project the actual transported branch cell into the root plane. This
 * preserves attachment to the original leaf clusters even at a face edge. */
static SubvoxelPoint Joint(const SubvoxelScene *scene, SurfaceAddress cell)
{
    SurfaceVector center;
    SurfaceCellCenter(cell, &center);
    Vector3 p = SurfacePointToLocal(&scene->basis, center);
    double scale = SUBVOXEL_SIDE * scene->radius / (scene->radius + p.y);
    return (SubvoxelPoint){p.x * scale, round(p.y * SUBVOXEL_SIDE), p.z * scale};
}

static bool Branch(void *ctx, int x, int y, int z, int nx, int ny, int nz, int step)
{
    WoodBuilder *b = ctx;
    HomeTreeWood *w = b->wood;
    SurfaceAddress root = w->root, a, c;
    if (!SurfaceCellOffset(root, nx - root.u, nz - root.v, ny, &c) || !b->hasLog(b->context, c))
        return true;
    if (!SurfaceCellOffset(root, x - root.u, z - root.v, y, &a) ||
        w->branchCount >= sizeof(w->branches) / sizeof(*w->branches))
        return false;
    w->branches[w->branchCount++] = c;
    SubvoxelPoint start = Joint(&w->scene, a), end = Joint(&w->scene, c);
    if (SurfaceAddressEqual(a, c)) return true;
    double radius = fmax(.8, b->branchRadius - .52 * (step - 1));
    b->shapes[b->count++] = Limb(b, 1 + w->branchCount, start, end, radius, fmax(.65, radius - .52));
    return true;
}

bool HomeTreeWoodBuild(HomeTreeWood *w, const FloraStructureInstance *tree, HomeTreeHasLog hasLog,
                       void *context)
{
    *w = (HomeTreeWood){.root = tree->rootAddress};
    HomeTreeProfile p = HomeTreeProfileFor(tree->taxonId, tree->shapeHash, tree->maxY - tree->groundY);
    if (!p.trunkHeight || !HomeTreeFrame(w->root, &w->scene)) return false;
    const int side = SUBVOXEL_SIDE, h = side * p.trunkHeight;
    w->scene.bounds = (SubvoxelBox){{-64, 0, -64}, {64, h + 32, 64}};
    w->scene.revision = 1;
    WoodBuilder b = {.wood = w,
                     .hasLog = hasLog,
                     .context = context,
                     .block = tree->primaryBlock,
                     .branchRadius = fmin(2.6, 1.0 + 2 * p.radius)};
    HomeTreeShapeSpec spec = {.rootX = w->root.u,
                              .baseY = w->root.radial,
                              .rootZ = w->root.v,
                              .taxonId = tree->taxonId,
                              .shapeHash = tree->shapeHash,
                              .primaryBlock = tree->primaryBlock,
                              .accentBlock = tree->accentBlock,
                              .branch = Branch};
    if (!HomeTreeShapeEmit(&spec, NULL, &b)) return false;
    w->volume = SubvoxelCreate(NULL, NULL);
    if (!w->volume) return false;
    w->scene.volume = w->volume;
    if (b.count && !SubvoxelApply(w->volume, w->scene.bounds, b.shapes, b.count)) goto failed;
    /* Clip the same taper to each surviving run. Rounded caps cannot fill a
     * removed band or change its neighbours when a section is regenerated. */
    SubvoxelPoint foot = {0}, breast = {0, side, 0}, top = {0, h, 0};
    b.count = 0;
    b.shapes[b.count++] = Limb(&b, 1, foot, breast, side * p.footRadius, side * p.radius);
    b.shapes[b.count++] = Limb(&b, 1, breast, top, side * p.radius, side * p.tipRadius);
    int roots = p.radius > .6 ? 5 : 3;
    for (int i = 0; i < roots; i++) {
        double angle = (tree->shapeHash & 255u) * .02454 + i * 6.283185307 / roots;
        double length = side * (p.footRadius + .32 + .12 * ((tree->shapeHash >> (i * 3)) & 3u));
        SubvoxelPoint end = {cos(angle) * length, 0, sin(angle) * length};
        b.shapes[b.count++] =
            Limb(&b, 1, (SubvoxelPoint){0, side * .68, 0}, end, side * p.radius * .62, 1.05);
    }
    int first = -1;
    for (int i = 0; i <= p.trunkHeight; i++) {
        SurfaceAddress log = w->root;
        log.radial += i;
        if (i < p.trunkHeight && hasLog(context, log)) {
            if (first < 0) first = i;
        } else if (first >= 0) {
            SubvoxelBox clip = w->scene.bounds;
            clip.min.y = first * side;
            clip.max.y = i * side;
            if (!SubvoxelApply(w->volume, clip, b.shapes, b.count)) goto failed;
            first = -1;
        }
    }
    return true;
failed:
    SubvoxelDestroy(w->volume);
    w->volume = NULL;
    return false;
}

bool HomeTreeLogAt(const HomeTreeWood *wood, SubvoxelHit hit, SurfaceAddress *cell)
{
    unsigned id = hit.value.owner;
    if (!id || id > 1 + wood->branchCount) return false;
    if (id == 1) {
        *cell = wood->root;
        cell->radial += hit.cell.y / SUBVOXEL_SIDE;
    } else
        *cell = wood->branches[id - 2];
    return true;
}
