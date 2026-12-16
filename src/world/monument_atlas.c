#include "world/monument_internal.h"
#include "world/monument_traffic.h"
#include "world/terrain_cube_flora.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// The atlas contains sites and foundation profiles, never cells or meshes.
// A sparse equal-area survey precedes construction. Larger worlds need no
// extra samples unless the design calls for more centres of civilisation.
enum { CANDIDATES = 768, SEPARATION = 55000 };

typedef struct Candidate {
    MonumentSite site;
    float score[MONUMENT_KIND_COUNT];
} Candidate;

static uint32_t Mix(uint32_t x)
{
    x = (x^(x>>16))*0x7feb352du;
    x = (x^(x>>15))*0x846ca68bu;
    return x^(x>>16);
}

static double Unit(uint32_t x)
{
    return (double)Mix(x) / 4294967296.0;
}

const char *MonumentName(MonumentKind kind)
{
    static const char *const names[MONUMENT_KIND_COUNT] = {
        "ring", "viaduct", "foundry", "machine", "wreck", "citadel", "spire"
    };
    return (unsigned)kind < MONUMENT_KIND_COUNT ? names[kind] : "";
}

const MonumentSite *MonumentFind(const MonumentAtlas *atlas, const char *name, int ordinal)
{
    if (!atlas || !name || ordinal < 0) return NULL;
    for (int i=0; i<atlas->count; ++i)
        if (!strcmp(name,MonumentName(atlas->sites[i].kind)) && !ordinal--)
            return &atlas->sites[i];
    return NULL;
}

bool MonumentView(const MonumentSite *site, Vector3 from, Vector3 to,
                  SurfacePose *pose, double *yaw)
{
    if (!site || !pose || !yaw) return false;
    SurfaceVector p = SurfacePointFromLocal(&site->frame,from);
    SurfaceVector d = SurfaceVectorSubtract(SurfacePointFromLocal(&site->frame,to),p);
    double r = SurfaceVectorLength(p), length = SurfaceVectorLength(d);
    if (r < SURFACE_RADIUS_BLOCKS+SURFACE_MIN_Y || !(length > 1e-6) ||
        !isfinite(r) || !isfinite(length)) return false;
    double lon = atan2(p.z,p.x), lat = atan2(p.y,hypot(p.x,p.z));
    double east = d.z*cos(lon)-d.x*sin(lon);
    double north = d.y*cos(lat)-(d.x*cos(lon)+d.z*sin(lon))*sin(lat);
    double up = SurfaceVectorDot(d,p)/r;
    double angle = atan2(east,north);
    if (!SurfacePoseFromGeographic(0,lon,lat,r-SURFACE_RADIUS_BLOCKS,
            angle,atan2(up,hypot(east,north)),pose)) return false;
    *yaw = angle;
    return true;
}

static bool Dry(const SurfaceTerrainSample *s)
{
    return s->elevation > s->seaLevel+3 && !s->landform.hasWater;
}

// Survey rays are independent of the storage face. For a pier, iterate along
// the actual vertical in the structure frame, accounting for the curvature
// and slope underneath its foot.
static float Ground(const TerrainCubeContext *ctx, const MonumentSite *site,
                    float x, float z, int passes, TerrainCubeColumn *column)
{
    double y = 0;
    for (int i=0; i<passes; ++i) {
        SurfaceVector p = SurfacePointFromLocal(&site->frame,(Vector3){x,y,z});
        SurfaceAddress a;
        if (!SurfaceCellFromPoint(0,p,&a) || !TerrainCubeSampleColumn(ctx,a,column))
            return NAN;
        double r = (double)SURFACE_RADIUS_BLOCKS + column->terrain.elevation + 1;
        y = sqrt(r*r-(double)x*x-(double)z*z) - SURFACE_RADIUS_BLOCKS;
    }
    return (float)y;
}

static float Approach(const TerrainCubeContext *ctx, MonumentSite *site, uint32_t seed)
{
    float best = 0;
    for (int i=0; i<6; ++i) {
        float distance = 20000+2300*i;
        TerrainCubeColumn start;
        Ground(ctx,site,0,-distance,1,&start);
        const SurfaceTerrainSample *s = &start.terrain;
        if (!Dry(s) || s->elevation>1650 || !TerrainCubeWoodedStand(&start,seed)) continue;
        float ridge = 0, obstruction = 0;
        for (int j=1; j<10; ++j) {
            float t = .1f*j;
            TerrainCubeColumn mid;
            Ground(ctx,site,0,-distance*(1-t),1,&mid);
            float h = mid.terrain.elevation-s->elevation;
            float apparent = h - .5f*t*t*distance*distance/SURFACE_RADIUS_BLOCKS;
            obstruction = fmaxf(obstruction,apparent/t);
            if (t>.25f) ridge = fmaxf(ridge,h);
        }
        if (obstruction>8500) continue;
        float score = 3600 + fminf(3700,ridge) - .25f*fabsf(4000-obstruction);
        if (score <= best) continue;
        best = score;
        site->approach = start.address;
        site->approach.radial = (int)lroundf(s->elevation);
        site->approachDistance = distance;
    }
    return best;
}

static bool Survey(const TerrainCubeContext *ctx, uint32_t seed, int i, Candidate *c)
{
    uint32_t h = Mix(seed ^ (uint32_t)i*0x9e3779b9u);
    double lat = asin(2*(i+.1+.8*Unit(h))/CANDIDATES-1);
    double lon = i*2.399963229728653 + Unit(seed)*6.283185307179586 + .061*Unit(h+1);
    SurfacePose p;
    MonumentSite *s = &c->site;
    if (!SurfacePoseFromGeographic(0,lon,lat,0,Unit(h+2)*6.283185307179586,0,&p) ||
        !SurfacePoseBasis(&p,&s->frame)) return false;
    s->key = h;
    TerrainCubeColumn column;
    float base = Ground(ctx,s,0,0,1,&column);
    if (!isfinite(base) || base<30 || base>5600) return false;
    bool dry = Dry(&column.terrain);
    s->anchor = column.address;
    s->anchor.radial = (int)lroundf(column.terrain.elevation);
    float flank[2], peaks[2];
    for (int k=0; k<2; ++k) {
        float side = k ? 1 : -1;
        flank[k] = Ground(ctx,s,side*3600,0,1,&column);
        peaks[k] = flank[k];
        for (int j=1; j<=4; ++j)
            peaks[k] = fmaxf(peaks[k],Ground(ctx,s,side*(3600+2000*j),0,1,&column));
    }
    float valley = fminf(peaks[0],peaks[1])-base;
    float slope = fabsf(flank[0]-flank[1]);
    float height = fmaxf(flank[0],flank[1]);
    float variety = Unit(h+3)*370;
    float score = dry && base<2300 && height<3900 ? Approach(ctx,s,seed) : -10000;
    c->score[MONUMENT_RING] = score + variety - .2f*slope;
    c->score[MONUMENT_VIADUCT] = valley + variety + .2f*height;
    c->score[MONUMENT_FOUNDRY] = fminf(flank[0],flank[1])-base+variety;
    c->score[MONUMENT_MACHINE] = dry ? fminf(slope,2700)+variety : -10000;
    c->score[MONUMENT_WRECK] = dry ? variety - fabsf(slope-420) - .14f*base : -10000;
    c->score[MONUMENT_CITADEL] = fminf(4100,base) + variety;
    c->score[MONUMENT_SPIRE] = dry ? variety - .2f*slope - .11f*base : -10000;
    return true;
}

static bool Separate(const MonumentAtlas *atlas, const MonumentSite *s)
{
    for (int i=0; i<atlas->count; ++i) {
        SurfaceVector d = SurfaceVectorSubtract(atlas->sites[i].frame.up,s->frame.up);
        if (SurfaceVectorDot(d,d) < ((double)SEPARATION*SEPARATION)/
            ((double)SURFACE_RADIUS_BLOCKS*SURFACE_RADIUS_BLOCKS)) return false;
    }
    return true;
}

static void Foundations(const TerrainCubeContext *ctx, MonumentSite *s)
{
    static const float widths[MONUMENT_KIND_COUNT] = {
        9984, 23296, 8192, 5280, 6144, 4352, 2048
    };
    s->span = widths[s->kind]+(int)(Unit(s->key+4)*6)*512;
    if (s->kind==MONUMENT_SPIRE) s->span = 2048;
    float high = -INFINITY;
    TerrainCubeColumn col;
    for (int i=0; i<MONUMENT_SUPPORTS; ++i) {
        float x = s->span*((float)i/(MONUMENT_SUPPORTS-1)-.5f);
        s->bed[i] = Ground(ctx,s,x,0,4,&col);
        high = fmaxf(high,s->bed[i]);
    }
    float centre = s->bed[MONUMENT_SUPPORTS/2];
    float deck = high+275;
    switch (s->kind) {
    case MONUMENT_RING:
        // Include both landing aprons in the clearance envelope.
        for (int k=-1; k<=1; k+=2)
            for (int i=0; i<=3; ++i)
                high = fmaxf(high,Ground(ctx,s,k*s->span*.3125f,-i*320,4,&col));
        deck = high+720;
        break;
    case MONUMENT_VIADUCT: deck = high+420; break;
    case MONUMENT_FOUNDRY: deck = high+120; break;
    case MONUMENT_MACHINE: deck = centre+210; break;
    case MONUMENT_WRECK: deck = centre+143; break;
    case MONUMENT_CITADEL: deck = fmaxf(5900,high+1820); break;
    case MONUMENT_SPIRE: deck = high+860; break;
    default: break;
    }
    s->datum = ceilf(deck);
    for (int i=0; i<MONUMENT_SUPPORTS; ++i) s->bed[i] -= s->datum;
    s->frame.origin = SurfaceVectorScale(s->frame.up,(double)SURFACE_RADIUS_BLOCKS+s->datum);
}

MonumentAtlas *MonumentAtlasCreate(const TerrainCubeContext *ctx)
{
    if (!ctx || TerrainCubeContextMode(ctx)!=TERRAIN_VARIED) return NULL;
    const WorldSurfaceContext *world = &TerrainCubeContextSnapshot(ctx)->context;
    if (!world->active || world->kind!=WORLD_SURFACE_HOME || world->bodyId) return NULL;
    MonumentAtlas *atlas = calloc(1,sizeof(*atlas));
    Candidate *survey = calloc(CANDIDATES,sizeof(*survey));
    if (!atlas || !survey) {
        free(atlas);
        free(survey);
        return NULL;
    }
    atlas->seed = world->seed;
    int count = 0;
    for (int i=0; i<CANDIDATES; ++i)
        if (Survey(ctx,atlas->seed,i,&survey[count])) ++count;
    // Choose globally before building. Regenerating a site from the next
    // face, or varying the order of chunk requests, cannot create a twin.
    static const int quota[MONUMENT_KIND_COUNT] = {4,3,3,3,3,2,1};
    for (int round=0; round<4; ++round) {
        for (int k=0; k<MONUMENT_KIND_COUNT; ++k) {
            if (round>=quota[k] || atlas->count>=MONUMENT_CAPACITY) continue;
            int best = -1;
            float score = -5000;
            for (int j=0; j<count; ++j) {
                if (survey[j].score[k]<=score || !Separate(atlas,&survey[j].site)) continue;
                best = j;
                score = survey[j].score[k];
            }
            if (best<0) continue;
            MonumentSite *s = &atlas->sites[atlas->count++];
            *s = survey[best].site;
            s->kind = k;
            if (k!=MONUMENT_RING) {
                s->approach = (SurfaceAddress){0};
                s->approachDistance = 0;
            }
            Foundations(ctx,s);
            s->traffic = MonumentFlightClear(ctx,s);
        }
    }
    free(survey);
    return atlas;
}
