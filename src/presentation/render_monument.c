#include "presentation/render_monument.h"
#include "presentation/render_horizon.h"
#include "presentation/world_renderer.h"
#include "core/perf.h"
#include "world/block_atlas.h"
#include "world/monument_shape.h"
#include "world/surface_far.h"
#include "world/monument_traffic.h"
#include "space/space_state.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"
#include <math.h>
#include <string.h>

typedef struct Layer {
    Model model;
    int parts;
    bool prepared;
} Layer;

typedef struct ModelSite {
    Layer layers[RELIC_LEVELS];
    Vector3 centre;
    float radius;
    bool valid;
} ModelSite;

static struct {
    uint64_t generation;
    uint32_t seed;
    MonumentAtlas atlas;
    ModelSite site[MONUMENT_CAPACITY + MONUMENT_SECTORS];
    MonumentShape scratch;
    Layer courier;
} cache;

static const Color finish[RELIC_FINISH_COUNT] = {
    [RELIC_BASALT]={46,54,66,255}, [RELIC_IRON]={73,86,98,255},
    [RELIC_ARMOUR]={157,163,159,255}, [RELIC_PORCELAIN]={216,214,192,255},
    [RELIC_COPPER]={174,91,56,255}, [RELIC_OXIDE]={51,101,108,255},
    [RELIC_BRASS]={204,161,91,255}, [RELIC_LIGHT]={64,241,254,255},
    [RELIC_AMBER]={255,161,68,255}, [RELIC_SNOW]={222,240,246,255},
    [RELIC_MOSS]={85,124,73,255}
};

static void EmitPart(Mesh *mesh, int base, const MonumentPart *p)
{
    const Vector3 axis[3]={{p->cosine,p->sine,0},{-p->sine,p->cosine,0},{0,0,1}};
    const float ext[3]={p->half.x,p->half.y,p->half.z};
    const int corner[6]={0,1,3,0,3,2};
    bool lit = p->finish==RELIC_LIGHT || p->finish==RELIC_AMBER;
    for (int f=0; f<6; ++f) {
        int a=f/2, b=(a+1)%3, c=(a+2)%3, sign=f%2?1:-1;
        Vector3 n = Vector3Scale(axis[a],sign);
        Vector3 origin = Vector3Add(p->centre,Vector3Scale(n,ext[a]));
        Vector3 u = Vector3Scale(axis[b],ext[b]*sign);
        Vector3 v = Vector3Scale(axis[c],ext[c]);
        Vector2 uv[6];
        AtlasRepeatedUVs(TEX_WHITE,fminf(30,ext[b]*.5f),fminf(30,ext[c]*.5f),uv);
        float ao = .87f + .11f*n.y;
        for (int k=0; k<6; ++k) {
            int i=base+6*f+k;
            Vector3 xyz = Vector3Add(origin,Vector3Add(Vector3Scale(u,corner[k]&1 ? 1 : -1),
                                                      Vector3Scale(v,corner[k]&2 ? 1 : -1)));
            memcpy(mesh->vertices+i*3,&xyz,sizeof(Vector3));
            memcpy(mesh->normals+i*3,&n,sizeof(Vector3));
            memcpy(mesh->colors+i*4,&finish[p->finish],sizeof(Color));
            memcpy(mesh->texcoords+i*2,&uv[k],sizeof(Vector2));
            mesh->texcoords2[i*2]=ao;
            mesh->texcoords2[i*2+1]=lit?1.5f:0;
        }
    }
}

static bool Upload(Layer *layer, const MonumentShape *shape, int detail)
{
    int parts=0;
    for (int i=0; i<shape->count; ++i) parts+=shape->part[i].detail==detail;
    if (!parts) { layer->prepared=true; return true; }
    int n=36*parts;
    Mesh mesh = {.vertexCount=n,.triangleCount=n/3};
    mesh.vertices=MemAlloc(n*3*sizeof(float));
    mesh.normals=MemAlloc(n*3*sizeof(float));
    mesh.texcoords=MemAlloc(n*2*sizeof(float));
    mesh.texcoords2=MemAlloc(n*2*sizeof(float));
    mesh.colors=MemAlloc(n*4);
    if (!mesh.vertices || !mesh.normals || !mesh.texcoords || !mesh.texcoords2 || !mesh.colors) {
        UnloadMesh(mesh);
        return false;
    }
    int j=0;
    for (int i=0; i<shape->count; ++i) {
        if (shape->part[i].detail==detail) EmitPart(&mesh,36*j++,&shape->part[i]);
    }
    UploadMesh(&mesh,false);
    if (!mesh.vaoId) { UnloadMesh(mesh); return false; }
    layer->model = LoadModelFromMesh(mesh);
    SetMaterialTexture(layer->model.materials,MATERIAL_MAP_DIFFUSE,ChunksBlockAtlas());
    layer->parts=parts;
    layer->prepared=true;
    return true;
}

static void Drop(Layer *layer)
{
    if (layer->model.meshCount) UnloadModel(layer->model);
    *layer = (Layer){0};
}

void RenderMonumentsShutdown(void)
{
    for (int i=0; i<MONUMENT_CAPACITY + MONUMENT_SECTORS; ++i) {
        for (int k=0; k<RELIC_LEVELS; ++k) Drop(&cache.site[i].layers[k]);
        cache.site[i].valid=false;
    }
    Drop(&cache.courier);
    cache.generation=0;
    cache.atlas=(MonumentAtlas){0};
}

static Vector3 Project(const SurfaceFrame *f, SurfaceVector v)
{
    Vector3 a = {v.x,v.y,v.z};
    return (Vector3){Vector3DotProduct(f->east,a),Vector3DotProduct(f->up,a),
                     Vector3DotProduct(f->north,a)};
}

static Matrix SiteTransform(const SurfaceBasis *site, const SurfaceFrame *f, Vector3 camera)
{
    Vector3 x=Project(f,site->right), y=Project(f,site->up), z=Project(f,site->forward);
    Vector3 origin=SurfaceFrameRelativePoint(f,site->origin);
    return (Matrix){.m0=x.x,.m1=x.y,.m2=x.z, .m4=y.x,.m5=y.y,.m6=y.z,
        .m8=z.x,.m9=z.y,.m10=z.z, .m12=origin.x+camera.x,.m13=origin.y,
        .m14=origin.z+camera.z,.m15=1};
}

static void Draw(Layer *layer, int level, Matrix transform, Color tint, bool shadow,
                 ChunkRenderCoverageStats *stats)
{
    if (!layer->parts) return;
    int triangles=layer->parts*12;
    if (shadow) {
        WorldRendererDrawShadowModelTransformed(&layer->model,transform);
        if (WorldRendererLandscapePass()) {
            ++stats->landscapeMonuments;
            stats->landscapeTriangles += triangles;
            return;
        }
        ++stats->shadowSolidDraws;
        stats->shadowSolidTriangles+=triangles;
        ++stats->monumentShadows;
    } else {
        PerfRecordDrawCall(PERF_DRAW_SOLID);
        WorldRendererDrawMonument(&layer->model,transform,tint);
        ++stats->mainSolidDraws;
        stats->mainSolidTriangles+=triangles;
        ++stats->monumentDraws;
        stats->monumentParts+=layer->parts;
        if (level==RELIC_WALK) stats->monumentWalk+=layer->parts;
    }
}

static void RenderSite(const Camera3D *camera, bool shadow, Color tint,
                       ChunkRenderCoverageStats *stats, const SurfaceFrame *ref,
                       const MonumentSite *site, ModelSite *slot)
{
    Vector3 pos=camera->position;
    Matrix transform=SiteTransform(&site->frame,ref,pos);
    Vector3 anchor={transform.m12,transform.m13,transform.m14};
    bool built=false;
    if (!slot->valid) {
        if (shadow ? !WorldRendererShadowSphereVisible(anchor,MonumentReach(site)) :
            !SurfaceHorizonVisible(camera,anchor,MonumentReach(site))) return;
        built=MonumentBuild(site,&cache.scratch);
        if (!built) { ++stats->monumentMissing; return; }
        MonumentGroup g=cache.scratch.bounds;
        slot->centre=Vector3Scale(Vector3Add(g.low,g.high),.5f);
        slot->radius=Vector3Distance(g.low,g.high)*.5f+1;
        slot->valid=true;
    }
    Vector3 centre=Vector3Transform(slot->centre,transform);
    float distance=Vector3Distance(pos,centre)-slot->radius;
    // Layers add detail without swapping the silhouette or sealing holes.
    // Only keep fine meshes resident while within reach of the site.
    const float limit[RELIC_LEVELS]={INFINITY,23000,3100};
    if (!shadow)
        for (int k=1; k<RELIC_LEVELS; ++k)
            if (slot->layers[k].prepared && distance>limit[k]*1.25f) Drop(&slot->layers[k]);
    if (shadow ? !WorldRendererShadowSphereVisible(centre,slot->radius) :
        !SurfaceHorizonVisible(camera,centre,slot->radius)) return;
    for (int k=0; k<RELIC_LEVELS; ++k) {
        Layer *layer=&slot->layers[k];
        if (distance>limit[k] || (shadow && WorldRendererLandscapePass() &&
                                 k==RELIC_WALK)) continue;
        if (!layer->prepared) {
            if (!built) built=MonumentBuild(site,&cache.scratch);
            if (!built || !Upload(layer,&cache.scratch,k)) {
                ++stats->monumentMissing;
                break;
            }
        }
        Draw(layer,k,transform,tint,shadow,stats);
    }
}

// Traffic is visual. Its simulated flight, pose and geometry never enter
// the static monument collision or picking cache.
static void RenderConvoy(const Camera3D *camera, const SurfaceFrame *ref,
                         const MonumentSite *site, Color tint, ChunkRenderCoverageStats *stats)
{
    if (!site->traffic) return;
    Matrix base=SiteTransform(&site->frame,ref,camera->position);
    Vector3 origin={base.m12,base.m13,base.m14};
    if (Vector3DistanceSqr(camera->position,origin)>22100.0f*22100) return;
    Matrix local[MONUMENT_CONVOY];
    int count=MonumentConvoy(site,SpaceElapsedSimulationTime(),local);
    for (int j=0; j<count; ++j) {
        Matrix pose=MatrixMultiply(local[j],base);
        Vector3 p={pose.m12,pose.m13,pose.m14};
        if (Vector3DistanceSqr(p,camera->position)>12000.0f*12000 ||
            !SurfaceHorizonVisible(camera,p,44)) continue;
        if (!cache.courier.prepared) {
            MonumentCourier(&cache.scratch);
            if (!Upload(&cache.courier,&cache.scratch,RELIC_OUTLINE)) return;
        }
        PerfRecordDrawCall(PERF_DRAW_SOLID);
        WorldRendererDrawMonument(&cache.courier.model,pose,tint);
        ++stats->mainSolidDraws;
        stats->mainSolidTriangles+=cache.courier.parts*12;
    }
}

void RenderMonuments(const SurfaceDrawView *view, bool shadow, Color tint,
                      ChunkRenderCoverageStats *stats)
{
    WorldSurfaceContext world=WorldCurrentSurfaceContext();
    if (cache.generation!=WorldCurrentGeneration()) {
        // The small site table owns its coordinates. Keep it through launch
        // even after the simulation has released the active home contract.
        if (world.kind!=WORLD_SURFACE_NONE || cache.seed!=world.seed ||
            cache.generation+1!=WorldCurrentGeneration() || !cache.atlas.count) {
            RenderMonumentsShutdown();
            const MonumentAtlas *sites=SurfaceContractMonuments(FarSurfaceContract());
            if (!sites) return;
            cache.atlas=*sites;
        }
        cache.seed=world.seed;
        cache.generation=WorldCurrentGeneration();
    }
    const MonumentAtlas *atlas=&cache.atlas;
    const Camera3D *camera = &view->camera;
    Vector3 pos=camera->position;
    SurfaceFrame ref=SurfaceFrameAtMapCoordinates(0,view->originX+(double)pos.x,
                                                    view->originZ+(double)pos.z,0);
    for (int i=0; i<atlas->count; ++i) {
        const MonumentSite *site=&atlas->sites[i];
        RenderSite(camera,shadow,tint,stats,&ref,site,&cache.site[i]);
        if (!shadow) RenderConvoy(camera,&ref,site,tint,stats);
        if (site->kind!=MONUMENT_SPIRE) continue;
        for (int j=0; j<MONUMENT_SECTORS; ++j) {
            MonumentSite arc;
            if (MonumentOrbitSector(site,j,&arc))
                RenderSite(camera,shadow,tint,stats,&ref,&arc,&cache.site[MONUMENT_CAPACITY+j]);
        }
    }
}
