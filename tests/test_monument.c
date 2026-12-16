/* Survey the actual spherical relief. The list must be independent of
 * frame order, map origin, terrain generation number and chunk residency.
 * The structure-local look direction remains valid well past the horizon. */
#include "world/monument_internal.h"
#include "world/monument_shape.h"
#include "world/terrain_cube_flora.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// Solid foundations, a hollow bearing and a walkable deck must agree with
// the geometry emitted for all three levels of the renderer.
static void CheckShape(const MonumentAtlas *atlas, const MonumentSite *s)
{
    MonumentShape *shape = malloc(sizeof(*shape));
    assert(shape && MonumentBuild(s,shape));
    int detail[RELIC_LEVELS] = {0};
    int parts = 0;
    for (int i=0; i<shape->groups; ++i) {
        const MonumentGroup *g = &shape->group[i];
        assert(g->first==parts);
        for (int j=0; j<g->count; ++j) {
            const MonumentPart *p = &shape->part[parts++];
            assert(p->finish<RELIC_FINISH_COUNT && p->detail<RELIC_LEVELS);
            detail[p->detail]++;
            SurfaceVector centre = SurfacePointFromLocal(&s->frame,p->centre);
            assert(SurfaceVectorLength(SurfaceVectorSubtract(centre,s->frame.origin)) <
                   MonumentReach(s));
            assert(MonumentContains(atlas,centre));
        }
    }
    assert(parts==shape->count && detail[0]>0 && detail[1]>0 && detail[2]>0);
    free(shape);
    double distance;
    if (s->kind==MONUMENT_RING) {
        float r = s->span/2;
        // A 30 km ray through the centre must not hit a proxy disk.
        SurfaceVector a = SurfacePointFromLocal(&s->frame,(Vector3){0,r+540,-15000});
        assert(!MonumentRay(atlas,a,s->frame.forward,30000,&distance));
        a = SurfacePointFromLocal(&s->frame,(Vector3){r,r+540,-15000});
        assert(MonumentRay(atlas,a,s->frame.forward,30000,&distance));
        assert(distance>14500 && distance<14800);
        // Test a hall's portal and a side pier with the same bearings.
        float x = -.625f*r;
        a = SurfacePointFromLocal(&s->frame,(Vector3){x,6,-1200});
        assert(!MonumentRay(atlas,a,s->frame.forward,1760,&distance));
        a = SurfacePointFromLocal(&s->frame,(Vector3){x+41,6,-1200});
        assert(MonumentRay(atlas,a,s->frame.forward,1760,&distance));
        assert(distance>290 && distance<320);
        // Test a fast vertical sweep and the first contact using an actor
        // aligned to the local gravity at the far corner of the apron.
        SurfacePose feet;
        double yaw;
        assert(MonumentView(s,(Vector3){x,18,-969},(Vector3){x,17,-610},&feet,&yaw));
        double fraction;
        assert(MonumentSweep(atlas,&feet,(Vector3){.3f,.875f,.3f},
                             (Vector3){0,-1800,0},&fraction));
        assert(fraction*1800>17.95 && fraction*1800<18.05);
        assert(!MonumentSweep(atlas,&feet,(Vector3){.3f,.875f,.3f},
                              (Vector3){0,-17,0},&fraction));
    } else if (s->kind==MONUMENT_VIADUCT || s->kind==MONUMENT_FOUNDRY) {
        for (int i=-30; i<=30; ++i) {
            float x = s->span*i/64;
            SurfaceVector a = SurfacePointFromLocal(&s->frame,(Vector3){x,4,0});
            assert(MonumentRay(atlas,a,SurfaceVectorScale(s->frame.up,-1),6,&distance));
            assert(fabs(distance-4)<.001);
        }
    } else if (s->kind==MONUMENT_SPIRE) {
        MonumentSite arc, next;
        for (int i=0; i<MONUMENT_SECTORS; ++i) {
            assert(MonumentOrbitSector(s,i,&arc));
            assert(MonumentOrbitSector(s,(i+1)%MONUMENT_SECTORS,&next));
            SurfaceVector join = SurfacePointFromLocal(&arc.frame,(Vector3){arc.span*.5f,0,0});
            SurfaceVector other = SurfacePointFromLocal(&next.frame,(Vector3){-next.span*.5f,0,0});
            assert(SurfaceVectorLength(SurfaceVectorSubtract(join,other))<.001);
            for (int j=-2; j<=2; ++j) {
                SurfaceVector p = SurfacePointFromLocal(&arc.frame,(Vector3){arc.span*.5f+j,2,0});
                assert(MonumentRay(atlas,p,SurfaceVectorScale(arc.frame.up,-1),8,&distance));
                assert(distance>1.85 && distance<2.15);
            }
            assert(!MonumentContains(atlas,SurfacePointFromLocal(&arc.frame,(Vector3){0,2,0})));
            assert(MonumentContains(atlas,SurfacePointFromLocal(&arc.frame,(Vector3){0,-2,0})));
        }
        assert(!MonumentOrbitSector(s,MONUMENT_SECTORS,&arc));
        assert(MonumentOrbitSector(s,0,&arc));
        SurfaceVector a = SurfacePointFromLocal(&arc.frame,(Vector3){0,5,-1250});
        assert(MonumentRay(atlas,a,SurfaceVectorScale(s->frame.up,-1),13,&distance));
        assert(fabs(distance-5)<.001);
        for (int h=1; h<=25; h+=4) {
            a = SurfacePointFromLocal(&arc.frame,(Vector3){0,h,-1250});
            assert(!MonumentRay(atlas,a,s->frame.forward,3200,&distance));
        }
    } else {
        float z = s->kind==MONUMENT_WRECK ? -856 : s->kind==MONUMENT_MACHINE ? -983 : -779;
        SurfaceVector a = SurfacePointFromLocal(&s->frame,(Vector3){0,6,z-290});
        assert(!MonumentRay(atlas,a,s->frame.forward,580,&distance));
        assert(MonumentRay(atlas,a,SurfaceVectorScale(s->frame.up,-1),8,&distance));
        assert(fabs(distance-6)<.001);
        a = SurfacePointFromLocal(&s->frame,(Vector3){0,5,z});
        assert(MonumentRay(atlas,a,s->frame.up,41,&distance));
        assert(distance>26 && distance<35);
        if (s->kind==MONUMENT_CITADEL) {
            a = SurfacePointFromLocal(&s->frame,(Vector3){-s->span*.42f,5,0});
            assert(!MonumentRay(atlas,a,s->frame.right,s->span*.84f,&distance));
        }
    }
}

static MonumentAtlas *Generate(uint32_t seed, uint64_t generation)
{
    WorldSurfaceSnapshot snapshot = {
        .context={.active=true,.kind=WORLD_SURFACE_HOME,.seed=seed,
                  .topology=SURFACE_TOPOLOGY_CUBE_V2,.originX=(int)generation*73}
    };
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&snapshot,TERRAIN_VARIED,generation);
    assert(ctx);
    MonumentAtlas *a = MonumentAtlasCreate(ctx);
    assert(a && a->count>=12 && a->count<=MONUMENT_CAPACITY && a->seed==seed);
    int counts[MONUMENT_KIND_COUNT] = {0};
    for (int i=0; i<a->count; ++i) {
        const MonumentSite *s = &a->sites[i];
        CheckShape(a,s);
        assert((unsigned)s->kind<MONUMENT_KIND_COUNT);
        assert(MonumentFind(a,MonumentName(s->kind),counts[s->kind]++)==s);
        assert(fabs(SurfaceVectorLength(s->frame.origin)-SURFACE_RADIUS_BLOCKS-s->datum)<1e-6);
        assert(s->span>=1000 && s->span<50000);
        for (int j=0; j<i; ++j)
            assert(SurfaceVectorLength(SurfaceVectorSubtract(s->frame.up,
                a->sites[j].frame.up))*SURFACE_RADIUS_BLOCKS>=55000);
        if (s->kind==MONUMENT_RING) {
            TerrainCubeColumn c;
            assert(s->approachDistance>=20000);
            assert(TerrainCubeSampleColumn(ctx,s->approach,&c));
            assert(TerrainCubeWoodedStand(&c,seed) && !c.terrain.landform.hasWater);
            assert(c.terrain.elevation>c.terrain.seaLevel && s->span>9000);
        }
        for (int j=0; j<MONUMENT_SUPPORTS; j++) {
            assert(isfinite(s->bed[j]));
            if (s->kind!=MONUMENT_MACHINE && s->kind!=MONUMENT_WRECK) assert(s->bed[j]<0);
        }
        SurfacePose pose;
        double yaw;
        Vector3 from = {2480,31000,-46870}, to = {3100,2110,50};
        assert(!MonumentView(s,to,to,&pose,&yaw));
        assert(MonumentView(s,from,to,&pose,&yaw));
        SurfaceVector target = SurfacePointFromLocal(&s->frame,to);
        SurfaceVector ray = SurfaceVectorNormalize(SurfaceVectorSubtract(target,pose.position));
        assert(fabs(SurfaceVectorDot(ray,pose.heading)-cos(pose.pitch))<1e-8);
        assert(fabs(SurfaceVectorDot(ray,SurfaceVectorNormalize(pose.position))-sin(pose.pitch))<1e-8);
        if (generation==1 && seed==DEFAULT_WORLD_SEED)
            printf("%s %d (%d %d %d) deck=%.0f span=%.0f beds=%.0f/%.0f/%.0f approach=%.0f\n",
                   MonumentName(s->kind),counts[s->kind]-1,s->anchor.face,s->anchor.u,s->anchor.v,
                   s->datum,s->span,s->bed[0],s->bed[8],s->bed[16],s->approachDistance);
    }
    for (int i=0; i<MONUMENT_KIND_COUNT; ++i) assert(counts[i]);
    assert(!MonumentFind(a,"spire",1) && !MonumentFind(a,"unknown",0));
    TerrainCubeContextRelease(ctx);
    ctx = TerrainCubeContextCreate(&snapshot,TERRAIN_FLAT,2);
    assert(ctx && !MonumentAtlasCreate(ctx));
    TerrainCubeContextRelease(ctx);
    return a;
}

int main(void)
{
    MonumentAtlas *a = Generate(DEFAULT_WORLD_SEED,1);
    MonumentAtlas *b = Generate(991,2);
    MonumentAtlas *c = Generate(DEFAULT_WORLD_SEED,3);
    assert(a->count==c->count);
    for (int i=0; i<a->count; ++i) {
        assert(a->sites[i].key==c->sites[i].key);
        assert(SurfaceAddressEqual(a->sites[i].anchor,c->sites[i].anchor));
        assert(a->sites[i].datum==c->sites[i].datum);
        for (int j=0; j<MONUMENT_SUPPORTS; ++j)
            assert(a->sites[i].bed[j]==c->sites[i].bed[j]);
        for (int j=0; j<b->count; ++j)
            assert(!SurfaceAddressEqual(a->sites[i].anchor,b->sites[j].anchor));
    }
    free(a);
    free(b);
    free(c);
    puts("monument tests passed");
    return 0;
}
