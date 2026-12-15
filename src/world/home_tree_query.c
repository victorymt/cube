#include "world/home_tree_query.h"
#include "world/home_tree_wood.h"
#include "world/chunks.h"
#include "world/world_cube.h"
#include "world/world_surface_snapshot.h"
#include <math.h>

bool HomeTreeOwnsLog(SurfaceAddress cell, BlockType type)
{
    if (cell.bodyId || type < BLOCK_OAK_LOG || type > BLOCK_WILLOW_LOG || (type - BLOCK_OAK_LOG) % 2)
        return false;
    int index;
    const Chunk *owner = ChunkFloraStructureOwnerChunkAtCubeCell(cell, type, &index);
    return owner && owner->cubeWorldGeneration == WorldCurrentGeneration() &&
           owner->floraStructures[index].primaryBlock == type;
}

static bool Present(void *ctx, SurfaceAddress a)
{
    const FloraStructureInstance *tree = ctx;
    BlockType type;
    if (!WorldCubeBlockAt((WorldBlockAddress){.dimension = WORLD_DIMENSION_HOME, .at.surface = a},
                          &type) ||
        type != tree->primaryBlock)
        return false;
    int i;
    const Chunk *chunk = ChunkFloraStructureOwnerChunkAtCubeCell(a, type, &i);
    return chunk && SurfaceAddressEqual(chunk->floraStructures[i].rootAddress, tree->rootAddress);
}

typedef struct Query {
    const SurfacePose *feet;
    Vector3 half, delta;
    SurfaceVector origin, dir;
    double length, pad, best;
    SurfaceAddress root, log;
    SubvoxelHit hit;
    SurfaceGeometryHit geometry;
    bool found;
} Query;

static bool Intersects(Vector3 a, Vector3 b, float radius, float height, double pad)
{
    double near = 0, far = 1;
    double start[] = {a.x, a.y, a.z}, end[] = {b.x, b.y, b.z};
    double lo[] = {-radius - pad, -pad, -radius - pad},
           hi[] = {radius + pad, height + pad, radius + pad};
    for (int i = 0; i < 3; i++) {
        double d = end[i] - start[i];
        if (fabs(d) < 1e-8) {
            if (start[i] < lo[i] || start[i] > hi[i]) return false;
        } else {
            double t = (lo[i] - start[i]) / d, u = (hi[i] - start[i]) / d;
            near = fmax(near, fmin(t, u));
            far = fmin(far, fmax(t, u));
            if (near > far) return false;
        }
    }
    return true;
}

static void TestTree(Query *q, FloraStructureInstance *tree)
{
    SubvoxelScene frame;
    if (!HomeTreeFrame(tree->rootAddress, &frame)) return;
    Vector3 start = SurfacePointToLocal(&frame.basis, q->origin);
    SurfaceVector end =
        SurfaceVectorAdd(q->origin, SurfaceVectorScale(q->dir, q->feet ? q->length : q->best));
    Vector3 finish = SurfacePointToLocal(&frame.basis, end);
    if (!Intersects(start, finish, 6, tree->maxY - tree->groundY + 1, q->pad)) return;
    /* Below the first possible branch the roots are the widest feature. */
    if (fmax(start.y, finish.y) + q->pad < 2 && !Intersects(start, finish, 2.4f, 2, q->pad)) return;
    HomeTreeWood wood;
    if (!HomeTreeWoodBuild(&wood, tree, Present, tree)) return;
    double fraction;
    SubvoxelHit hit;
    if (q->feet) {
        if (SubvoxelSceneSweep(&wood.scene, q->feet, q->half, q->delta, &fraction)) {
            q->best = fmin(q->best, fraction);
            q->found = true;
        }
    } else if (SubvoxelSceneRay(&wood.scene, q->origin, q->dir, q->best, &hit) &&
               HomeTreeLogAt(&wood, hit, &q->log)) {
        q->found = true;
        q->best = hit.distance;
        q->root = tree->rootAddress;
        hit.value.owner = SurfaceCubeCellHash(q->root);
        q->hit = hit;
        SubvoxelPos n = hit.normal;
        SurfaceVector normal =
            SurfaceVectorAdd(SurfaceVectorScale(frame.basis.right, n.x),
                             SurfaceVectorAdd(SurfaceVectorScale(frame.basis.up, n.y),
                                              SurfaceVectorScale(frame.basis.forward, n.z)));
        if (!n.x && !n.y && !n.z) normal = SurfaceVectorScale(q->dir, -1);
        Vector3 face, u, v;
        SurfaceCubeFaceAxes(q->log.face, &face, &u, &v);
        double x = SurfaceVectorDot(normal, (SurfaceVector){u.x, u.y, u.z});
        double z = SurfaceVectorDot(normal, (SurfaceVector){v.x, v.y, v.z});
        WorldBlockSide side = n.y                 ? (n.y > 0 ? WORLD_BLOCK_UP : WORLD_BLOCK_DOWN)
                              : fabs(x) > fabs(z) ? (x > 0 ? WORLD_BLOCK_U_PLUS : WORLD_BLOCK_U_MINUS)
                                                  : (z > 0 ? WORLD_BLOCK_V_PLUS : WORLD_BLOCK_V_MINUS);
        q->geometry = (SurfaceGeometryHit){
            q->best, SurfaceVectorAdd(q->origin, SurfaceVectorScale(q->dir, q->best)), normal, side};
    }
    SubvoxelDestroy(wood.volume);
}

/* A root can overhang a different column. Visit the neighbouring columns
 * along the segment and ask the resident owner for each surviving log. */
static bool Run(Query *q)
{
    SurfaceCubeChunkKey previous = {.u = -1};
    SurfaceAddress seen[128];
    unsigned count = 0;
    for (double t = 0;; t += 4) {
        SurfaceAddress cell;
        SurfaceCubeChunkKey key;
        SurfaceVector pos = SurfaceVectorAdd(q->origin, SurfaceVectorScale(q->dir, fmin(t, q->length)));
        if (SurfaceCellFromPoint(0, pos, &cell) && SurfaceCubeChunkAt(cell, &key) &&
            !SurfaceCubeChunkKeyEqual(key, previous)) {
            previous = key;
            SurfaceCubeCandidate keys[13];
            unsigned n;
            if (!SurfaceCubeNeighborhood(key, 2, keys, 13, &n)) break;
            for (unsigned k = 0; k < n; k++) {
                Chunk *chunk = FindCubeChunk(keys[k].key);
                if (!chunk || !chunk->loaded || chunk->cubeWorldGeneration != WorldCurrentGeneration())
                    continue;
                for (int i = 0; i < chunk->floraStructureCount; i++) {
                    FloraStructureInstance *tree = chunk->floraStructures + i;
                    if (!tree->cubeNative || tree->kind != FLORA_STRUCTURE_HOME_TREE) continue;
                    unsigned j = 0;
                    while (j < count && !SurfaceAddressEqual(seen[j], tree->rootAddress))
                        j++;
                    if (j < count) continue;
                    if (count < 128) seen[count++] = tree->rootAddress;
                    TestTree(q, tree);
                    if (q->found && q->best == 0) return true;
                }
            }
        }
        if (t >= q->length || (!q->feet && t >= q->best)) break;
    }
    return q->found;
}

bool HomeTreeSweep(const SurfacePose *feet, Vector3 half, Vector3 delta, double *fraction)
{
    SurfaceBasis basis;
    if (!feet || !fraction || feet->bodyId || !SurfacePoseBasis(feet, &basis)) return false;
    SurfaceVector move = SurfaceVectorSubtract(SurfacePointFromLocal(&basis, delta), basis.origin);
    double length = SurfaceVectorLength(move);
    if (!isfinite(length)) return false;
    Query q = {.feet = feet,
               .half = half,
               .delta = delta,
               .origin = SurfaceVectorAdd(basis.origin, SurfaceVectorScale(basis.up, half.y)),
               .dir = length > 0 ? SurfaceVectorScale(move, 1 / length) : (SurfaceVector){0},
               .length = length,
               .best = 1,
               .pad = sqrt(half.x * half.x + half.y * half.y + half.z * half.z) + .02};
    if (!Run(&q)) return false;
    *fraction = q.best;
    return true;
}

bool HomeTreeRay(SurfaceVector origin, SurfaceVector direction, double limit, SurfaceAddress *log,
                 SurfaceAddress *root, SubvoxelHit *hit, SurfaceGeometryHit *geometry)
{
    if (!(limit > 0) || !isfinite(limit) || !log || !root || !hit || !geometry) return false;
    Query q = {.origin = origin,
               .dir = SurfaceVectorNormalize(direction),
               .length = fmin(limit, 8192),
               .best = limit,
               .pad = .02};
    if (!Run(&q)) return false;
    *log = q.log;
    *root = q.root;
    *hit = q.hit;
    *geometry = q.geometry;
    return true;
}
