#include "world/monument_traffic.h"
#include "world/monument_shape_internal.h"
#include "world/terrain_cube.h"

#include "raymath.h"
#include <math.h>

// A convoy occupies a closed path in one surveyed site's physical frame.
// Opposite banks of the opening are kilometres apart. Keep a common phase
// speed so a wing never cuts across the lead vehicle.
static double Period(const MonumentSite *site)
{
    return (site->kind == MONUMENT_RING ? 165 : 211) + site->key%37;
}

static void Route(const MonumentSite *site, double angle, int slot,
                  Vector3 *point, Vector3 *tangent)
{
    bool ring = site->kind == MONUMENT_RING;
    float side = slot ? (slot == 1 ? 1 : -1) : 0;
    float a = (ring ? .28f : .71f)*site->span + side*106;
    float b = (ring ? .21f : .34f)*site->span + side*106;
    float h = ring ? site->span*.5f+540 : 573;
    float c = cos(angle), s = sin(angle);
    float slope = ring ? .27f : .09f;
    *point = (Vector3){a*c, h + slope*a*c + 132*s + 38*side, b*s};
    *tangent = (Vector3){-a*s, -slope*a*s+132*c, b*c};
}

// Reject flights through a mountain. Probe all lanes after the deck
// datum is fixed, including the inner edge of the formation on turns.
bool MonumentFlightClear(const TerrainCubeContext *ctx, const MonumentSite *site)
{
    if (site->kind != MONUMENT_RING && site->kind != MONUMENT_CITADEL) return false;
    for (int i=0; i<192; ++i) for (int j=0; j<MONUMENT_CONVOY; ++j) {
        Vector3 p, tangent;
        Route(site,SURFACE_CIRCUMFERENCE_RADIANS*i/192,j,&p,&tangent);
        SurfaceVector point = SurfacePointFromLocal(&site->frame,p);
        SurfaceAddress cell;
        TerrainCubeColumn col;
        if (!SurfaceCellFromPoint(0,point,&cell) ||
            !TerrainCubeSampleColumn(ctx,cell,&col)) return false;
        if (SurfaceVectorLength(point) - SURFACE_RADIUS_BLOCKS <
            fmaxf(col.terrain.elevation,col.terrain.seaLevel) + 460) return false;
    }
    return true;
}

int MonumentConvoy(const MonumentSite *site, double seconds, Matrix *transforms)
{
    if (!site || !site->traffic || !transforms || !isfinite(seconds)) return 0;
    double period = Period(site);
    double phase = fmod(seconds,period)/period + (double)site->key/4294967296.0;
    double turn = site->key & 1 ? 1 : -1;
    for (int i=0; i<MONUMENT_CONVOY; ++i) {
        double t = phase - (i ? (i==1 ? 1.75 : 2.65)/period : 0);
        Vector3 p,f;
        Route(site,t*turn*SURFACE_CIRCUMFERENCE_RADIANS,i,&p,&f);
        f = Vector3Normalize(Vector3Scale(f,turn));
        Vector3 right = Vector3Normalize(Vector3CrossProduct((Vector3){0,1,0},f));
        // Bank toward the centre of the turn.
        right = Vector3RotateByAxisAngle(right,f,.22f*turn);
        Vector3 up = Vector3CrossProduct(f,right);
        transforms[i] = (Matrix){
            .m0=right.x,.m1=right.y,.m2=right.z,
            .m4=up.x,.m5=up.y,.m6=up.z, .m8=f.x,.m9=f.y,.m10=f.z,
            .m12=p.x,.m13=p.y,.m14=p.z,.m15=1};
    }
    return MONUMENT_CONVOY;
}

void MonumentCourier(MonumentShape *shape)
{
    shape->count=shape->groups=0;
    shape->overflow=false;
    shape->bounds=(MonumentGroup){0};
    Mason builder = {.shape=shape}, *m=&builder;
    MonumentGroupAt(m,0,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,0,0,11,7,39);
    MonumentBox(m,RELIC_OUTLINE,RELIC_PORCELAIN,0,1,13,9,7,19);
    MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,0,4,12,8,4,10);
    MonumentBox(m,RELIC_OUTLINE,RELIC_LIGHT,0,4,17,7,2,1);
    MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,0,4,-9,10,3,16);
    for (int k=-1; k<=1; k+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,k*11,0,-3,14,3,13);
        MonumentBox(m,RELIC_OUTLINE,RELIC_BRASS,k*13,0,-8,6,6,23);
        MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,k*13,4,-16,2,9,6);
        MonumentBox(m,RELIC_OUTLINE,RELIC_AMBER,k*13,9,-17,2,1.5f,3);
        MonumentBox(m,RELIC_OUTLINE,RELIC_LIGHT,k*13,0,-21,4,4,4);
        MonumentBox(m,RELIC_OUTLINE,RELIC_LIGHT,k*13,0,-30,2,2,15);
        for (int i=0; i<3; ++i)
            MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,k*6,-3,13-8*i,4,4,6);
    }
}
