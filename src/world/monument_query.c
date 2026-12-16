#include "world/monument_shape.h"

#include <math.h>
#include <string.h>

// One immutable recipe per querying thread. Only a site within reach can
// displace this cache entry. A new surface never borrows memory from it.
typedef struct ShapeCache {
    bool valid;
    MonumentSite site;
    MonumentShape shape;
} ShapeCache;

static _Thread_local ShapeCache cache;

static const MonumentShape *LocalShape(const MonumentSite *site)
{
    if (!cache.valid || memcmp(site,&cache.site,sizeof(*site))!=0) {
        cache.valid = MonumentBuild(site,&cache.shape);
        if (!cache.valid) return NULL;
        memcpy(&cache.site,site,sizeof(*site));
    }
    return &cache.shape;
}

typedef struct Query {
    SurfaceVector start, delta, axis[3];
    double ext[3], pad, length;
    double best;
    bool hit;
} Query;

static SurfaceVector Local(const SurfaceBasis *b, SurfaceVector v)
{
    return (SurfaceVector){SurfaceVectorDot(v,b->right),SurfaceVectorDot(v,b->up),
                           SurfaceVectorDot(v,b->forward)};
}

static bool Intersects(const MonumentGroup *g, SurfaceVector start, SurfaceVector end,
                       double pad)
{
    return g->count &&
        !(fmax(start.x,end.x)+pad<g->low.x || fmin(start.x,end.x)-pad>g->high.x ||
          fmax(start.y,end.y)+pad<g->low.y || fmin(start.y,end.y)-pad>g->high.y ||
          fmax(start.z,end.z)+pad<g->low.z || fmin(start.z,end.z)-pad>g->high.z);
}

typedef struct Sweep {
    SurfaceVector delta, offset;
    SurfaceVector moving[3], fixed[3];
    double entry, exit;
} Sweep;

static double Extent(const SurfaceVector v[3], SurfaceVector n)
{
    return fabs(SurfaceVectorDot(v[0],n))+fabs(SurfaceVectorDot(v[1],n))+
           fabs(SurfaceVectorDot(v[2],n));
}

// Continuous separating-axis intervals. No speed-dependent substep is
// needed to hit a narrow railing. A stationary point inside also hits.
static bool Clip(Sweep *s, SurfaceVector n)
{
    if (SurfaceVectorDot(n,n)<1e-18) return true;
    double r = Extent(s->fixed,n)+Extent(s->moving,n);
    double start = SurfaceVectorDot(s->offset,n);
    double speed = SurfaceVectorDot(s->delta,n);
    if (fabs(speed)<1e-12) return fabs(start)<=r;
    double lo = (-r-start)/speed, hi = (r-start)/speed;
    s->entry = fmax(s->entry,fmin(lo,hi));
    s->exit = fmin(s->exit,fmax(lo,hi));
    return s->entry<=s->exit;
}

static void Visit(const MonumentSite *site, Query *q)
{
    SurfaceVector d = SurfaceVectorSubtract(q->start,site->frame.origin);
    double radius = MonumentReach(site)+q->length+q->pad;
    if (SurfaceVectorDot(d,d)>radius*radius) return;
    const MonumentShape *shape = LocalShape(site);
    if (!shape) return;
    SurfaceVector start = Local(&site->frame,d);
    Sweep sweep = {.delta=Local(&site->frame,q->delta)};
    SurfaceVector end = SurfaceVectorAdd(start,sweep.delta);
    if (!Intersects(&shape->bounds,start,end,q->pad)) return;
    SurfaceVector axes[3];
    for (int j=0; j<3; ++j) {
        axes[j] = Local(&site->frame,q->axis[j]);
        sweep.moving[j] = SurfaceVectorScale(axes[j],q->ext[j]);
    }
    for (int i=0; i<shape->groups; ++i) {
        const MonumentGroup *g = &shape->group[i];
        if (!Intersects(g,start,end,q->pad)) continue;
        for (int j=g->first; j<g->first+g->count; ++j) {
            const MonumentPart *p = &shape->part[j];
            float c=p->cosine, t=p->sine;
            SurfaceVector a[3] = {{c,t,0},{-t,c,0},{0,0,1}};
            sweep.offset = SurfaceVectorSubtract(start,(SurfaceVector){
                p->centre.x,p->centre.y,p->centre.z});
            sweep.fixed[0] = SurfaceVectorScale(a[0],p->half.x);
            sweep.fixed[1] = SurfaceVectorScale(a[1],p->half.y);
            sweep.fixed[2] = SurfaceVectorScale(a[2],p->half.z);
            sweep.entry=0;
            sweep.exit=q->best;
            if (!Clip(&sweep,a[2]) || !Clip(&sweep,a[0]) || !Clip(&sweep,a[1])) continue;
            bool hit=true;
            for (int k=0; q->pad>0 && hit && k<3; ++k) {
                hit=Clip(&sweep,axes[k]);
                for (int l=0; hit && l<3; ++l)
                    hit=Clip(&sweep,SurfaceVectorCross(axes[k],a[l]));
            }
            if (!hit) continue;
            q->hit=true;
            q->best=sweep.entry;
            if (!q->best) return;
        }
    }
}

static void VisitOrbit(const MonumentSite *spire, Query *q)
{
    double reach = q->pad+q->length*q->best;
    double radius = (double)SURFACE_RADIUS_BLOCKS + MONUMENT_ORBIT;
    if (fabs(SurfaceVectorLength(q->start)-radius)>reach+1900 ||
        fabs(SurfaceVectorDot(q->start,spire->frame.forward))>reach+1900) return;
    double theta = atan2(SurfaceVectorDot(q->start,spire->frame.right),
                         SurfaceVectorDot(q->start,spire->frame.up));
    double step = SURFACE_CIRCUMFERENCE_RADIANS/MONUMENT_SECTORS;
    // Use the closest angle and both neighbours for short steps. A long
    // ray can reach the opposite hemisphere, so consider every sector.
    int first = (int)lround(theta/step)-1+MONUMENT_SECTORS;
    int count = reach<7000 ? 3 : MONUMENT_SECTORS;
    for (int i=0; i<count && q->best>0; ++i) {
        MonumentSite arc;
        if (MonumentOrbitSector(spire,(first+i)%MONUMENT_SECTORS,&arc)) Visit(&arc,q);
    }
}

static bool Run(const MonumentAtlas *atlas, Query *q)
{
    if (!atlas || !SurfaceVectorIsFinite(q->start) || !SurfaceVectorIsFinite(q->delta) ||
        !isfinite(q->pad)) return false;
    q->length = SurfaceVectorLength(q->delta);
    q->best = 1;
    for (int i=0; i<atlas->count && q->best>0; ++i) {
        const MonumentSite *site = &atlas->sites[i];
        Visit(site,q);
        if (site->kind==MONUMENT_SPIRE) VisitOrbit(site,q);
    }
    return q->hit;
}

bool MonumentSweep(const MonumentAtlas *atlas, const SurfacePose *feet,
                   Vector3 half, Vector3 delta, double *fraction)
{
    SurfaceBasis b;
    if (!atlas || !feet || feet->bodyId || !fraction || !SurfacePoseBasis(feet,&b) ||
        !(half.x>0 && half.y>0 && half.z>0)) return false;
    Query q = {
        .start=SurfaceVectorAdd(b.origin,SurfaceVectorScale(b.up,half.y)),
        .delta=SurfaceVectorSubtract(SurfacePointFromLocal(&b,delta),b.origin),
        .axis={b.right,b.up,b.forward},
        .ext={fmax(0,half.x-.001),fmax(0,half.y-.001),fmax(0,half.z-.001)},
        .pad=hypot(hypot(half.x,half.z),half.y)
    };
    if (!Run(atlas,&q)) return false;
    *fraction=q.best;
    return true;
}

bool MonumentRay(const MonumentAtlas *atlas, SurfaceVector origin, SurfaceVector direction,
                 double length, double *distance)
{
    double l = SurfaceVectorLength(direction);
    if (!atlas || !distance || !isfinite(l) || l<=0 || !isfinite(length) || length<0)
        return false;
    Query q = {.start=origin,.delta=SurfaceVectorScale(direction,length/l)};
    if (!Run(atlas,&q)) return false;
    *distance=q.best*length;
    return true;
}

bool MonumentContains(const MonumentAtlas *atlas, SurfaceVector point)
{
    Query q = {.start=point};
    return Run(atlas,&q);
}
