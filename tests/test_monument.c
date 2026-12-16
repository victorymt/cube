/* Survey the actual spherical relief. The list must be independent of
 * frame order, map origin, terrain generation number and chunk residency.
 * The structure-local look direction remains valid well past the horizon. */
#include "world/monument_internal.h"
#include "world/terrain_cube_flora.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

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
