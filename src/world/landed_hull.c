#include "world/landed_hull.h"
#include "world/world_surface_snapshot.h"
#include "raymath.h"

#include <math.h>
#include <stddef.h>

static LandedHull parked;

const LandedHull *WorldStoredHull(void)
{
    return parked.size.radius > 0 ? &parked : NULL;
}

const LandedHull *WorldLandedHull(void)
{
    return parked.size.radius > 0 && WorldFlightActive() ? &parked : NULL;
}

void WorldInstallLandedHull(const LandedHull *hull)
{
    parked = hull ? *hull : (LandedHull){0};
}

bool WorldHullToActor(const LandedHull *hull, ActorBody *body)
{
    if (!hull || !body || !WorldFlightActive()) return false;
    WorldSurfaceContext ctx = WorldCurrentSurfaceContext();
    ActorBody result = {.yaw=hull->yaw, .onGround=true};
    if (!SurfacePoseToMap(&hull->feet,ctx.originX,ctx.originZ,
                          &result.position,&result.surfaceRemainder)) return false;
    *body = result;
    return true;
}

bool WorldHullFromActor(const ActorBody *body, const ActorCollider *size, LandedHull *hull)
{
    if (!body || !size || !hull || !isfinite(body->yaw) || !WorldFlightActive()) return false;
    WorldSurfaceContext ctx = WorldCurrentSurfaceContext();
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(
        (double)ctx.originX + body->position.x + body->surfaceRemainder.x,
        (double)ctx.originZ + body->position.z + body->surfaceRemainder.z);
    LandedHull result = {.size=*size, .yaw=body->yaw};
    if (!SurfacePoseFromGeographic(ctx.bodyId,p.longitude,p.latitude,
        (double)body->position.y+body->surfaceRemainder.y,0,0,&result.feet)) return false;
    *hull = result;
    return true;
}

bool WorldHullInView(const LandedHull *hull, Vector3 eye, Vector3 *offset)
{
    SurfacePose viewer;
    SurfaceBasis basis;
    if (!hull || !offset || !WorldActorPoseFromLocal(eye,&viewer) ||
        !SurfacePoseBasis(&viewer,&basis)) return false;
    *offset = SurfacePointToLocal(&basis,hull->feet.position);
    return true;
}

// Use the same tangent chart as the flying collider. The angular
// difference over a few metres is small, but matters near the poles.
// Expand the receiver by the walker's projection on each axis.
static bool HullInterval(const SurfaceBasis *frame, SurfaceVector point,
                         SurfaceVector travel, Vector3 padding, double *fraction)
{
    const LandedHull *h = &parked;
    Vector3 p = SurfacePointToLocal(frame,point);
    const SurfaceVector axes[] = {frame->right,frame->up,frame->forward};
    const double starts[] = {p.x,p.y-h->size.height*.5,p.z};
    const double extents[] = {h->size.radius+padding.x,h->size.height*.5+padding.y,
                              h->size.radius+padding.z};
    double lo=0, hi=1;
    for (int i=0; i<3; ++i) {
        double speed=SurfaceVectorDot(axes[i],travel);
        if (fabs(speed)<1e-12) {
            if (fabs(starts[i])>extents[i]) return false;
        } else {
            double a=(-extents[i]-starts[i])/speed, b=(extents[i]-starts[i])/speed;
            lo=fmax(lo,fmin(a,b));
            hi=fmin(hi,fmax(a,b));
            if (lo>hi) return false;
        }
    }
    *fraction=lo;
    return true;
}

bool WorldHullRay(SurfaceVector origin, SurfaceVector direction, double range, double *distance)
{
    SurfaceBasis frame;
    if (!distance || !WorldLandedHull() || !(range>=0) || !isfinite(range) ||
        !SurfacePoseBasis(&parked.feet,&frame)) return false;
    double length=SurfaceVectorLength(direction);
    if (!(length>0) || !isfinite(length)) return false;
    double t;
    if (!HullInterval(&frame,origin,SurfaceVectorScale(direction,range/length),
                      (Vector3){0},&t)) return false;
    *distance=t*range;
    return true;
}

static double Pad(const SurfaceBasis *b, SurfaceVector axis, Vector3 size)
{
    return fabs(SurfaceVectorDot(b->right,axis))*size.x+
           fabs(SurfaceVectorDot(b->up,axis))*size.y+
           fabs(SurfaceVectorDot(b->forward,axis))*size.z;
}

bool WorldHullSweep(const SurfacePose *feet, Vector3 half, Vector3 delta, double *fraction)
{
    if (!WorldLandedHull() || !feet || !fraction || feet->bodyId!=parked.feet.bodyId) return false;
    SurfaceVector diff=SurfaceVectorSubtract(feet->position,parked.feet.position);
    double reach=Vector3Length(delta)+Vector3Length(half)+2*parked.size.radius+
                 half.y+parked.size.height;
    if (SurfaceVectorDot(diff,diff)>reach*reach) return false;
    SurfaceBasis frame,b;
    if (!SurfacePoseBasis(&parked.feet,&frame) || !SurfacePoseBasis(feet,&b)) return false;
    SurfaceVector centre=SurfaceVectorAdd(feet->position,SurfaceVectorScale(b.up,half.y));
    SurfaceVector travel=SurfaceVectorSubtract(SurfacePointFromLocal(&b,delta),b.origin);
    half=Vector3SubtractValue(half,.001f);
    return HullInterval(&frame,centre,travel,(Vector3){
        Pad(&b,frame.right,half),Pad(&b,frame.up,half),Pad(&b,frame.forward,half)},fraction);
}

// All four landing pads have a short suspension stroke. A single column
// under the centre, one wing on a wall or an unloaded edge cannot support
// the ship. The placement query never changes the world or the pilot.
static bool Supported(const LandedHull *hull)
{
    const ActorCollider pad = {.radius=.16f,.height=.18f};
    for (int i=0; i<4; ++i) {
        double r = hull->size.radius*.55;
        LandedHull leg = *hull;
        ActorBody test;
        if (!SurfacePoseDisplace(&hull->feet,i&1 ? r:-r,i&2 ? r:-r,.04,&leg.feet) ||
            !WorldHullToActor(&leg,&test) ||
            WorldFlightMove(&test,&pad,(Vector3){0,-.39f,0})!=FLIGHT_SOLID) return false;
    }
    return true;
}

static bool Disembark(const ActorBody *landed, const ActorCollider *size,
                      const ActorCollider *walker, ActorBody *passenger)
{
    for (int i=0; i<8; ++i) {
        float angle=landed->yaw+(float[]){2,-2,4,0,3,-3,1,-1}[i]*(PI/4);
        float x=sinf(angle), z=cosf(angle);
        float d=(size->radius+walker->radius+.60f)/fmaxf(fabsf(x),fabsf(z));
        ActorBody body=*landed;
        if (WorldFlightMove(&body,walker,(Vector3){0,.10f,0})!=FLIGHT_CLEAR ||
            WorldFlightMove(&body,walker,(Vector3){x*d,0,z*d})!=FLIGHT_CLEAR ||
            WorldFlightMove(&body,walker,(Vector3){0,-1.25f,0})!=FLIGHT_SOLID ||
            WorldFlightClearance(&body,walker)!=FLIGHT_CLEAR) continue;
        body.velocity=(Vector3){0};
        body.floating=false;
        body.pitch=-.16f;
        body.yaw=remainderf(body.yaw+angle-landed->yaw+PI,2*PI);
        *passenger=body;
        return true;
    }
    return false;
}

bool WorldFindTouchdown(const ActorBody *body, const ActorCollider *size,
                        const ActorCollider *walker, float drop,
                        LandedHull *hull, ActorBody *passenger)
{
    if (!body || !size || !hull || !(drop>0 && drop<=8) || (passenger && !walker) ||
        !WorldFlightActive() || WorldLandedHull() ||
        WorldFlightClearance(body,size)!=FLIGHT_CLEAR) return false;
    ActorBody trial=*body;
    LandedHull result;
    if (WorldFlightMove(&trial,size,(Vector3){0,-drop,0})!=FLIGHT_SOLID ||
        WorldFlightClearance(&trial,size)!=FLIGHT_CLEAR ||
        !WorldHullFromActor(&trial,size,&result) || !Supported(&result) ||
        (passenger && !Disembark(&trial,size,walker,passenger))) return false;
    *hull=result;
    return true;
}
