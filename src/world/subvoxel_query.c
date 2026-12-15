#include "world/subvoxel_scene.h"
#include "world/surface_geometry.h"
#include <math.h>

/* Keep a single tangent grid across face boundaries. Identical fine-grid
 * vertices follow the same arithmetic even when emitted from different tiles.
 * Subtract the anchor radius before conversion to float. */
Vector3 SubvoxelProject(SubvoxelPos p, double radius)
{
    double x = (double)p.x / SUBVOXEL_SIDE, z = (double)p.z / SUBVOXEL_SIDE;
    double scale = (radius + (double)p.y / SUBVOXEL_SIDE) / sqrt(x * x + radius * radius + z * z);
    return (Vector3){x * scale, radius * (scale - 1), z * scale};
}

void SubvoxelFaceCorners(SubvoxelPos p, SubvoxelPos n, double radius, Vector3 corners[4])
{
    for (int i = 0; i < 4; i++) {
        int u = i & 1, v = i >> 1;
        SubvoxelPos q = {p.x + (n.x ? n.x > 0 : u), p.y + (n.y ? n.y > 0 : v),
                         p.z + (n.z   ? n.z > 0
                                : n.x ? u
                                      : v)};
        corners[i] = SubvoxelProject(q, radius);
    }
}

static SurfaceVector LocalAxis(const SurfaceBasis *basis, SurfaceVector axis)
{
    return (SurfaceVector){SurfaceVectorDot(axis, basis->right), SurfaceVectorDot(axis, basis->up),
                           SurfaceVectorDot(axis, basis->forward)};
}

typedef struct Query {
    const SubvoxelScene *scene;
    SurfaceBasis local;
    SurfaceVector direction;
    Vector3 half, delta;
    bool sweep;
    SubvoxelHit best;
} Query;

static bool Face(void *context, SubvoxelPos p, SubvoxelPos n, SubvoxelValue value)
{
    Query *q = context;
    Vector3 vertices[4];
    SubvoxelFaceCorners(p, n, q->scene->radius, vertices);
    SurfaceVector v[4];
    for (int i = 0; i < 4; ++i)
        v[i] = (SurfaceVector){vertices[i].x, vertices[i].y, vertices[i].z};
    SurfaceTriangle triangles[2] = {{v[0], v[1], v[3], 0}, {v[0], v[3], v[2], 0}};
    double distance = INFINITY;
    if (q->sweep) {
        SurfaceGeometryHit hit;
        if (SurfaceSweepTriangles(triangles, 2, &q->local, q->half, q->delta, &hit))
            distance = hit.distance;
    } else {
        for (int i = 0; i < 2; ++i) {
            double t;
            if (SurfaceRayTriangle(q->local.origin, q->direction, triangles[i], &t))
                distance = fmin(t, distance);
        }
    }
    if (distance <= q->best.distance && (!q->best.value.material || distance < q->best.distance - 1e-9))
        q->best = (SubvoxelHit){p, n, value, q->scene->revision, distance};
    return true;
}

/* Bounds are expanded by one fine cell for projection curvature (<0.03
 * blocks at this recipe's extremities). Clip before converting to integers. */
static bool Range(double a, double b, double pad, int *lo, int *hi)
{
    double low = floor((fmin(a, b) - pad) * SUBVOXEL_SIDE) - 1;
    double high = ceil((fmax(a, b) + pad) * SUBVOXEL_SIDE) + 1;
    if (low >= *hi || high <= *lo) return false;
    if (low > *lo) *lo = (int)low;
    if (high < *hi) *hi = (int)high;
    return true;
}

static bool Run(Query *q, SurfaceVector end, double pad)
{
    const SubvoxelScene *s = q->scene;
    SubvoxelBox box = s->bounds;
    SurfaceVector a = q->local.origin;
    if (!SurfaceVectorIsFinite(a) || !SurfaceVectorIsFinite(end) || !isfinite(pad) ||
        !Range(a.x, end.x, pad, &box.min.x, &box.max.x) ||
        !Range(a.y, end.y, pad, &box.min.y, &box.max.y) ||
        !Range(a.z, end.z, pad, &box.min.z, &box.max.z))
        return false;
    /* A box fully inside a solid has no exposed faces within its bounds. */
    double r = s->radius, y = r + a.y;
    if (y > 0 && fabs(a.x) <= 9 && fabs(a.z) <= 9 &&
        a.y >= (double)s->bounds.min.y / SUBVOXEL_SIDE - 1 &&
        a.y <= (double)s->bounds.max.y / SUBVOXEL_SIDE + 1) {
        SubvoxelPos p = {(int)floor(a.x * r / y * SUBVOXEL_SIDE),
                         (int)floor((sqrt(a.x * a.x + y * y + a.z * a.z) - r) * SUBVOXEL_SIDE),
                         (int)floor(a.z * r / y * SUBVOXEL_SIDE)};
        SubvoxelValue v;
        if (SubvoxelRead(s->volume, p, &v) && v.material) {
            q->best = (SubvoxelHit){.cell = p, .value = v, .revision = s->revision};
            return true;
        }
    }
    return SubvoxelVisitFaces(s->volume, box, Face, q) && q->best.value.material;
}

bool SubvoxelSceneRay(const SubvoxelScene *s, SurfaceVector origin, SurfaceVector direction,
                      double limit, SubvoxelHit *out)
{
    if (!s || !out || !isfinite(limit) || limit <= 0 || !SurfaceVectorIsFinite(direction) ||
        SurfaceVectorLength(direction) < 1e-9)
        return false;
    Query q = {.scene = s,
               .direction = LocalAxis(&s->basis, SurfaceVectorNormalize(direction)),
               .best.distance = limit};
    q.local.origin = LocalAxis(&s->basis, SurfaceVectorSubtract(origin, s->basis.origin));
    if (!Run(&q, SurfaceVectorAdd(q.local.origin, SurfaceVectorScale(q.direction, limit)), 0))
        return false;
    *out = q.best;
    return true;
}

bool SubvoxelSceneSweep(const SubvoxelScene *s, const SurfacePose *feet, Vector3 half, Vector3 delta,
                        double *fraction)
{
    SurfaceBasis actor;
    if (!s || !fraction || !feet || feet->bodyId || !SurfacePoseBasis(feet, &actor)) return false;
    Query q = {.scene = s, .sweep = true, .half = half, .delta = delta, .best.distance = 1};
    q.local.right = LocalAxis(&s->basis, actor.right);
    q.local.forward = LocalAxis(&s->basis, actor.forward);
    q.local.up = LocalAxis(&s->basis, actor.up);
    q.local.origin = LocalAxis(&s->basis, SurfaceVectorSubtract(actor.origin, s->basis.origin));
    q.local.origin = SurfaceVectorAdd(q.local.origin, SurfaceVectorScale(q.local.up, half.y));
    /* A small skin allows motion parallel to a supporting surface. */
    q.half.x -= .001f;
    q.half.y -= .001f;
    q.half.z -= .001f;
    double pad = sqrt(half.x * half.x + half.y * half.y + half.z * half.z);
    if (!Run(&q, SurfacePointFromLocal(&q.local, delta), pad)) return false;
    *fraction = q.best.distance;
    return true;
}
