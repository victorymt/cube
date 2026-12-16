#include "world/flight_motion.h"
#include "world/block_catalog.h"
#include "world/block_types.h"
#include "world/home_tree_query.h"
#include "world/surface_contract.h"
#include "world/surface_cube.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"

#include <math.h>

// Travel in a transported tangent frame. Each segment below the edit
// ceiling spans at most 8 m, with less than a millimetre of curvature.
// A contact is left a few millimetres clear for the next frame.
enum { VOXEL_STEP = 8, FLIGHT_STEP = 24 };
static const double skin = .004;

typedef struct FlightSweep {
    const SurfaceContract *world;
    SurfaceBasis basis;
    double height, bottom, radius;
    Vector3 delta;
    double fraction;
    FlightContact contact;
} FlightSweep;

bool WorldFlightActive(void)
{
    return WorldCurrentDimension()==WORLD_DIMENSION_HOME &&
        SurfaceContractSupportsPhysicalPose(WorldCurrentSurfaceContract());
}

static bool Clip(double speed, double low, double high, double *start, double *end)
{
    if (fabs(speed)<1e-12) return low<=0 && high>=0;
    double a=low/speed, b=high/speed;
    *start=fmax(*start,fmin(a,b));
    *end=fmin(*end,fmax(a,b));
    return *start<=*end;
}

// Project a physical column footprint and the moving hull on a separating
// axis. Intersect time intervals, including the radial interval, so a
// diagonal descent does not hit every wall inside its bounding box.
static bool Horizontal(const FlightSweep *s, const Vector3 corners[4],
                       double x, double z, double *enter, double *exit)
{
    double lo=INFINITY, hi=-INFINITY;
    for (int i=0; i<4; ++i) {
        double d=x*corners[i].x+z*corners[i].z;
        lo=fmin(lo,d);
        hi=fmax(hi,d);
    }
    double r=s->radius*(fabs(x)+fabs(z));
    return Clip(s->delta.x*x+s->delta.z*z,lo-r,hi+r,enter,exit);
}

static bool Footprint(const FlightSweep *s, SurfaceAddress cell,
                      double *enter, double *exit)
{
    Vector3 p[4];
    for (int i=0; i<4; ++i) {
        SurfaceVector point;
        SurfaceCoordinates c={cell.face,cell.u+(i==1 || i==2),cell.v+(i>=2),cell.radial+.5};
        if (!SurfacePointFromCoordinates(c,&point)) return true;
        p[i]=SurfacePointToLocal(&s->basis,point);
    }
    if (!Horizontal(s,p,1,0,enter,exit) || !Horizontal(s,p,0,1,enter,exit)) return false;
    for (int i=0; i<4; ++i) {
        Vector3 edge=Vector3Subtract(p[(i+1)%4],p[i]);
        if (!Horizontal(s,p,-edge.z,edge.x,enter,exit)) return false;
    }
    return true;
}

static void TestCell(FlightSweep *s, SurfaceAddress cell, int *openSky)
{
    WorldCell value;
    bool known=SurfaceContractCellRead(s->world,cell,&value);
    if (known) {
        if (value.block==BLOCK_AIR) return;
        if (!(value.block>=BLOCK_COLOR_START && value.block<=BLOCK_COLOR_END) &&
            (BlockCatalogGet(value.block)->collisionHeight<=0 ||
             HomeTreeOwnsLog(cell,value.block))) return;
    }
    double enter=0, exit=s->fraction;
    if (!Clip(s->delta.y,cell.radial-s->bottom-s->height+.001,
              cell.radial+1-s->bottom-.001,&enter,&exit) ||
        !Footprint(s,cell,&enter,&exit)) return;
    // A profile frame can outrun the full terrain workers. Resolve just
    // this crossed column, once per segment. Always read the actual cell
    // first so an airborne edit wins even before its mesh has arrived.
    if (!known) {
        if (*openSky == 0) {
            SurfaceContractSample sample = {0};
            *openSky = SurfaceContractSampleAt(s->world,cell,&sample) && sample.openSkyRadial > 0
                ? sample.openSkyRadial : -1;
        }
        if (*openSky > 0 && cell.radial >= *openSky) return;
    }
    if (enter<s->fraction || s->contact==FLIGHT_CLEAR || known) {
        s->fraction=enter;
        s->contact=known ? FLIGHT_SOLID : FLIGHT_PENDING;
    }
}

static double Dot(SurfaceVector a, Vector3 b)
{
    return a.x*b.x+a.y*b.y+a.z*b.z;
}

// The extrema of u/n and v/n on the swept convex box are at vertices
// while n is positive. Project onto every incident face independently.
// There is no flood-fill, visited set or fixed cap on intersected cells.
static void SweepCells(FlightSweep *s)
{
    if (s->bottom+fmin(s->delta.y,0)>=SURFACE_MAX_Y_EXCLUSIVE) return;
    int first=(int)floor(s->bottom+fmin(s->delta.y,0)+.001);
    int last=(int)floor(s->bottom+s->height+fmax(s->delta.y,0)-.001);
    if (first>=SURFACE_MAX_Y_EXCLUSIVE) return;
    if (last>=SURFACE_MAX_Y_EXCLUSIVE) last=SURFACE_MAX_Y_EXCLUSIVE-1;
    if (first<SURFACE_MIN_Y) {
        double t=s->bottom<=SURFACE_MIN_Y ? 0 : (SURFACE_MIN_Y-s->bottom)/s->delta.y;
        if (t<=s->fraction) {
            s->contact=FLIGHT_SOLID;
            s->fraction=t;
        }
        first=SURFACE_MIN_Y;
    }
    SurfaceVector corners[16];
    for (int i=0; i<16; ++i) {
        Vector3 c={i&1?s->radius:-s->radius,i&2?s->height:0,i&4?s->radius:-s->radius};
        if (i&8) c=Vector3Add(c,s->delta);
        corners[i]=SurfacePointFromLocal(&s->basis,c);
    }
    const int side=SURFACE_FACE_BLOCKS;
    for (int face=0; face<SURFACE_FACE_COUNT; ++face) {
        Vector3 n,u,v;
        if (!SurfaceCubeFaceAxes(face,&n,&u,&v) || Dot(s->basis.up,n)<.55) continue;
        double minU=side, maxU=-1, minV=side, maxV=-1;
        for (int i=0; i<16; ++i) {
            double major=Dot(corners[i],n);
            double a=(1+Dot(corners[i],u)/major)*(.5*side);
            double b=(1+Dot(corners[i],v)/major)*(.5*side);
            minU=fmin(minU,a);
            maxU=fmax(maxU,a);
            minV=fmin(minV,b);
            maxV=fmax(maxV,b);
        }
        int x0=(int)fmax(0,floor(minU-.01)), x1=(int)fmin(side-1,floor(maxU+.01));
        int z0=(int)fmax(0,floor(minV-.01)), z1=(int)fmin(side-1,floor(maxV+.01));
        for (int x=x0; x<=x1; ++x) for (int z=z0; z<=z1; ++z) {
            int openSky = 0;
            for (int y=first; y<=last; ++y) {
                TestCell(s,(SurfaceAddress){0,face,x,z,y}, &openSky);
                if (s->fraction==0 && s->contact==FLIGHT_SOLID) return;
            }
        }
    }
}

static bool Geographic(const ActorBody *body, SurfacePose *pose)
{
    WorldSurfaceContext ctx=WorldCurrentSurfaceContext();
    SurfaceMapProjection p=SurfaceProjectMapCoordinates(
        (double)ctx.originX+body->position.x+body->surfaceRemainder.x,
        (double)ctx.originZ+body->position.z+body->surfaceRemainder.z);
    return SurfacePoseFromGeographic(ctx.bodyId,p.longitude,p.latitude,
        (double)body->position.y+body->surfaceRemainder.y,0,0,pose);
}

static FlightContact MoveSegment(SurfacePose *pose, const ActorCollider *hull,
                                 Vector3 delta, double *distance)
{
    FlightSweep s={.world=WorldCurrentSurfaceContract(),.bottom=SurfacePoseAltitude(pose),
                   .height=hull->height,.radius=hull->radius,.delta=delta,.fraction=1};
    if (!SurfacePoseBasis(pose,&s.basis)) return FLIGHT_INVALID;
    double fraction;
    if (WorldActorFineSweep(hull,pose,delta,&fraction)) {
        s.contact=FLIGHT_SOLID;
        s.fraction=fraction;
    }
    SweepCells(&s);
    if (s.contact!=FLIGHT_CLEAR) {
        double distance=Vector3Length(delta);
        if (distance*s.fraction<=skin) return s.contact;
        s.fraction-=skin/distance;
    }
    if (!SurfacePoseDisplace(pose,delta.x*s.fraction,delta.z*s.fraction,
                             delta.y*s.fraction,pose)) return FLIGHT_INVALID;
    *distance+=Vector3Length(delta)*s.fraction;
    return s.contact;
}

FlightContact WorldFlightTravel(ActorBody *body, const ActorCollider *hull, Vector3 delta,
                                double *travelled)
{
    if (!travelled) return FLIGHT_INVALID;
    *travelled=0;
    double distance=0;
    double length=Vector3Length(delta);
    SurfacePose pose;
    if (!body || !hull || !WorldFlightActive() || !isfinite(length) || length>2048 ||
        !(hull->radius>0 && hull->radius<=4 && hull->height>0 && hull->height<=8) ||
        !Geographic(body,&pose)) return FLIGHT_INVALID;
    if (SurfacePoseAltitude(&pose)<SURFACE_MIN_Y) return FLIGHT_INVALID;
    double low=SurfacePoseAltitude(&pose)+fmin(delta.y,0);
    int count=(int)fmax(1,ceil(length/(low>=SURFACE_MAX_Y_EXCLUSIVE ? FLIGHT_STEP : VOXEL_STEP)));
    Vector3 step=Vector3Scale(delta,1.0f/count);
    FlightContact contact=FLIGHT_CLEAR;
    for (int i=0; i<count && contact==FLIGHT_CLEAR; ++i)
        contact=MoveSegment(&pose,hull,step,&distance);
    if (contact==FLIGHT_INVALID || length==0) return contact;

    // The old north vector was parallel transported by SurfacePoseDisplace.
    // Resolve it against new north to carry the ship across a pole or seam.
    WorldSurfaceContext ctx=WorldCurrentSurfaceContext();
    ActorBody result=*body;
    SurfacePose north;
    SurfaceBasis basis;
    if (!SurfacePoseToMap(&pose,ctx.originX,ctx.originZ,
                          &result.position,&result.surfaceRemainder) ||
        !Geographic(&result,&north) || !SurfacePoseBasis(&north,&basis)) return FLIGHT_INVALID;
    double c=SurfaceVectorDot(pose.heading,basis.forward);
    double s=SurfaceVectorDot(pose.heading,basis.right);
    result.yaw=remainder(body->yaw+atan2(s,c),SURFACE_CIRCUMFERENCE_RADIANS);
    result.velocity.x=body->velocity.x*c+body->velocity.z*s;
    result.velocity.z=body->velocity.z*c-body->velocity.x*s;
    if (contact!=FLIGHT_CLEAR) result.velocity=Vector3Zero();
    result.onGround=contact==FLIGHT_SOLID && delta.y<0;
    *travelled=distance;
    *body=result;
    return contact;
}

FlightContact WorldFlightMove(ActorBody *body, const ActorCollider *hull, Vector3 delta)
{
    double travelled;
    return WorldFlightTravel(body,hull,delta,&travelled);
}

FlightContact WorldFlightClearance(const ActorBody *body, const ActorCollider *hull)
{
    if (!body) return FLIGHT_INVALID;
    ActorBody trial=*body;
    return WorldFlightMove(&trial,hull,(Vector3){0});
}
