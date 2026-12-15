#include "world/subvoxel_internal.h"

#include <limits.h>
#include <math.h>

static bool Inside(SubvoxelBox b, SubvoxelPos p)
{
    return p.x >= b.min.x && p.x < b.max.x && p.y >= b.min.y && p.y < b.max.y && p.z >= b.min.z &&
           p.z < b.max.z;
}

static bool PointValid(SubvoxelPoint p)
{
    return p.x >= INT_MIN && p.x < INT_MAX && p.y >= INT_MIN && p.y < INT_MAX && p.z >= INT_MIN &&
           p.z < INT_MAX;
}

static bool RadiusValid(double r)
{
    return r > 0 && r <= INT_MAX;
}

/* Walk the original centreline, clipping only the writes. At an edge or corner
 * advance one axis at a time (x, y, z), so even a one-cell twig is connected
 * by faces. Each intersection is measured from the original endpoint. */
static bool Spine(SubvoxelEdit *edit, SubvoxelBox clip, const SubvoxelShape *s)
{
    SubvoxelPoint a = s->geometry.segment.a, b = s->geometry.segment.b;
    double start[] = { a.x, a.y, a.z }, delta[] = { b.x - a.x, b.y - a.y, b.z - a.z };
    int cell[] = { (int)floor(a.x), (int)floor(a.y), (int)floor(a.z) };
    int last[] = { (int)floor(b.x), (int)floor(b.y), (int)floor(b.z) };
    for (;;) {
        SubvoxelPos p = { cell[0], cell[1], cell[2] };
        if (Inside(clip, p) && !SubvoxelWrite(edit, p, s->value)) return false;
        int axis = -1;
        double next = INFINITY;
        for (int i = 0; i < 3; ++i) {
            if (cell[i] == last[i]) continue;
            double edge = cell[i] + (delta[i] > 0);
            double t = (edge - start[i]) / delta[i];
            if (t < next) {
                next = t;
                axis = i;
            }
        }
        if (axis < 0) return true;
        cell[axis] += delta[axis] > 0 ? 1 : -1;
    }
}

static double Square(double x)
{
    return x * x;
}

static bool Covers(const SubvoxelShape *s, SubvoxelPoint p)
{
    if (s->kind == SUBVOXEL_BOX) return true;
    if (s->kind == SUBVOXEL_ELLIPSOID) {
        SubvoxelPoint c = s->geometry.ellipsoid.center, r = s->geometry.ellipsoid.radii;
        return Square((p.x - c.x) / r.x) + Square((p.y - c.y) / r.y) + Square((p.z - c.z) / r.z) <= 1;
    }
    SubvoxelPoint a = s->geometry.segment.a, b = s->geometry.segment.b;
    double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    double length2 = dx * dx + dy * dy + dz * dz;
    double t = ((p.x - a.x) * dx + (p.y - a.y) * dy + (p.z - a.z) * dz) / length2;
    t = fmax(0, fmin(1, t));
    double radius = (1 - t) * s->geometry.segment.radiusA + t * s->geometry.segment.radiusB;
    return Square(p.x - a.x - t * dx) + Square(p.y - a.y - t * dy) + Square(p.z - a.z - t * dz) <=
           Square(radius);
}

/* Clamp before converting to integers, including shapes extending past the
 * coordinate range. The bounds are conservative for rounded end caps. */
static void ClipAxis(int *lo, int *hi, double min, double max)
{
    *lo = (int)fmax(*lo, floor(min));
    *hi = (int)fmin(*hi, ceil(max));
}

bool SubvoxelRasterize(SubvoxelEdit *edit, SubvoxelBox clip, const SubvoxelShape *s)
{
    SubvoxelPoint a, b, r = { 0 };
    switch (s->kind) {
    case SUBVOXEL_BOX: {
        SubvoxelBox box = s->geometry.box;
        if (!SubvoxelBoundsValid(box)) return false;
        a = (SubvoxelPoint){ box.min.x, box.min.y, box.min.z };
        b = (SubvoxelPoint){ box.max.x, box.max.y, box.max.z };
        break;
    }
    case SUBVOXEL_ELLIPSOID:
        a = b = s->geometry.ellipsoid.center;
        r = s->geometry.ellipsoid.radii;
        if (!PointValid(a) || !RadiusValid(r.x) || !RadiusValid(r.y) || !RadiusValid(r.z)) return false;
        break;
    case SUBVOXEL_SEGMENT: {
        a = s->geometry.segment.a;
        b = s->geometry.segment.b;
        double ra = s->geometry.segment.radiusA, rb = s->geometry.segment.radiusB;
        if (!PointValid(a) || !PointValid(b) || !RadiusValid(ra) || !RadiusValid(rb) ||
            Square(a.x - b.x) + Square(a.y - b.y) + Square(a.z - b.z) == 0)
            return false;
        r.x = r.y = r.z = fmax(ra, rb);
        break;
    }
    default:
        return false;
    }
    SubvoxelPos lo = clip.min, hi = clip.max;
    ClipAxis(&lo.x, &hi.x, fmin(a.x, b.x) - r.x, fmax(a.x, b.x) + r.x);
    ClipAxis(&lo.y, &hi.y, fmin(a.y, b.y) - r.y, fmax(a.y, b.y) + r.y);
    ClipAxis(&lo.z, &hi.z, fmin(a.z, b.z) - r.z, fmax(a.z, b.z) + r.z);
    if (lo.x >= hi.x || lo.y >= hi.y || lo.z >= hi.z) return true;
    for (int y = lo.y; y < hi.y; ++y)
        for (int z = lo.z; z < hi.z; ++z)
            for (int x = lo.x; x < hi.x; ++x) {
                SubvoxelPoint center = { x + 0.5, y + 0.5, z + 0.5 };
                if (Covers(s, center) && !SubvoxelWrite(edit, (SubvoxelPos){ x, y, z }, s->value))
                    return false;
            }
    return s->kind != SUBVOXEL_SEGMENT || Spine(edit, clip, s);
}
