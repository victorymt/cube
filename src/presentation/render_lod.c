#include "presentation/render_lod.h"
#include "core/config.h"
#include "world/block_types.h"
#include "world/surface_lod.h"
#include "world/surface_pose.h"
#include "world/world_surface_snapshot.h"
#include "raymath.h"
#include "rlgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Freeze the source and the lighting for the entire shot, including mode changes.
enum { SIDE = 512, BORDER = CHUNK_SIZE, WIDTH = SIDE + 2*BORDER, MAX_QUADS = 16383 };
static struct {
    uint64_t generation;
    SurfaceLodPatch *patch;
    Mesh *meshes;
    int count;
    Material material;
    RenderTexture2D target;
    int view;
    bool failed;
} sample;

// IDs ride in the unused normal attribute. Use exact RGB bytes for ID maps.
static const char vertexShader[] =
    "#version 330\n"
    "in vec3 vertexPosition, vertexNormal; in vec4 vertexColor; uniform mat4 mvp;\n"
    "flat out vec3 ids; out vec3 color;\n"
    "void main(){ gl_Position=mvp*vec4(vertexPosition,1); ids=vertexNormal; color=vertexColor.rgb; }";
static const char fragmentShader[] =
    "#version 330\n"
    "flat in vec3 ids; in vec3 color; uniform int view; out vec4 result;\n"
    "vec3 bytes(uint x){ return vec3(x&255u,(x>>8)&255u,(x>>16)&255u)/255.; }\n"
    "void main(){ float z=1./gl_FragCoord.w; vec3 rgb=color;\n"
    " if(view==1) rgb=bytes(uint(round(z*1024.)));\n"
    " if(view==2) rgb=bytes(uint(ids.x));\n"
    " if(view==3) rgb=bytes(uint(ids.y));\n"
    " if(view==4) rgb=bytes(uint(ids.z));\n"
    " result=vec4(rgb,1); }";

static void ReleaseGeometry(void)
{
    for (int i = 0; i < sample.count; i++) UnloadMesh(sample.meshes[i]);
    free(sample.meshes);
    sample.meshes = NULL;
    sample.count = 0;
}

void ResetLodSample(void)
{
    if (sample.target.id) UnloadRenderTexture(sample.target);
    ReleaseGeometry();
    if (sample.material.maps) UnloadMaterial(sample.material);
    SurfaceLodRelease(sample.patch);
    memset(&sample, 0, sizeof(sample));
}

static bool UploadBatch(Mesh *mesh)
{
    UploadMesh(mesh, false);
    if (!mesh->vaoId) return false;
    // DrawMesh uses the VAO. Keep the index pointer until UnloadMesh since
    // raylib also uses it to distinguish indexed from unindexed draws.
    MemFree(mesh->vertices);
    MemFree(mesh->colors);
    MemFree(mesh->normals);
    mesh->vertices = mesh->normals = NULL;
    mesh->colors = NULL;
    return true;
}

static Mesh *NextQuad(void)
{
    Mesh *mesh = sample.count ? sample.meshes + sample.count-1 : NULL;
    if (mesh && mesh->vertexCount < 4*MAX_QUADS) return mesh;
    if (mesh && !UploadBatch(mesh)) return NULL;
    Mesh *list = realloc(sample.meshes, (sample.count+1)*sizeof(Mesh));
    if (!list) return NULL;
    sample.meshes = list;
    mesh = list + sample.count++;
    *mesh = (Mesh){
        .vertices = MemAlloc(MAX_QUADS*12*sizeof(float)),
        .normals = MemAlloc(MAX_QUADS*12*sizeof(float)),
        .colors = MemAlloc(MAX_QUADS*16),
        .indices = MemAlloc(MAX_QUADS*6*sizeof(unsigned short))
    };
    return mesh->vertices && mesh->normals && mesh->colors && mesh->indices ? mesh : NULL;
}

static BlockType MaterialOf(const SurfaceLodRun *run)
{
    if (!run) return BLOCK_AIR;
    if (run->water) return BLOCK_WATER;
    // Small ground cover uses cutout cards in the game. Do not turn them into walls.
    return WorldCellBlockIsPlant(run->block) ? BLOCK_AIR : run->block;
}

static bool Face(int x, int z, int size, int side, float low, float high,
                 const SurfaceLodRun *run)
{
    static const int corners[6][4] = {
        {0,2,6,4}, {1,3,7,5}, {0,1,5,4}, {2,3,7,6}, {0,1,3,2}, {4,5,7,6}
    };
    static const float light[] = {.69f,.87f,.78f,.60f,.48f,1};
    Mesh *mesh = NextQuad();
    if (!mesh) return false;
    SurfaceLodPatch *patch = sample.patch;
    SurfaceAddress cell = patch->origin;
    cell.u += x;
    cell.v += z;
    BlockType type = MaterialOf(run);
    Color color = BlockBaseColor(type);
    if (type == BLOCK_WATER) {
        float depth = fminf(1, (run->top-run->bottom)/12.f);
        color = (Color){65-32*depth, 167-66*depth, 177-26*depth, 255};
    }
    uint32_t root = run->root ? SurfaceContractAddressHash(patch->roots[run->root-1]) : 0;
    uint32_t owner = 1 + cell.u/CHUNK_SIZE + SURFACE_FACE_CHUNKS*(cell.v/CHUNK_SIZE);
    int first = mesh->vertexCount;
    for (int i = 0; i < 4; i++) {
        int bits = corners[side][i];
        SurfaceVector point;
        if (!SurfacePointFromCoordinates((SurfaceCoordinates){cell.face,
            cell.u + ((bits & 1) ? size : 0), cell.v + ((bits & 2) ? size : 0),
            bits & 4 ? high : low}, &point)) return false;
        int index = first+i;
        float *xyz = mesh->vertices + 3*index;
        xyz[0] = point.x;
        xyz[1] = point.y;
        xyz[2] = point.z;
        float *ids = mesh->normals + 3*index;
        ids[0] = type;
        ids[1] = root & 0xffffff;
        ids[2] = owner;
        unsigned char *rgb = mesh->colors + 4*index;
        rgb[0] = color.r*light[side];
        rgb[1] = color.g*light[side];
        rgb[2] = color.b*light[side];
        rgb[3] = 255;
    }
    static const int indices[] = {0,1,2,0,2,3};
    for (int i = 0; i < 6; i++) mesh->indices[3*mesh->triangleCount+i] = first+indices[i];
    mesh->vertexCount += 4;
    mesh->triangleCount += 2;
    return true;
}

static bool BuildColumn(int x, int z, SurfaceLodColumn column)
{
    SurfaceLodPatch *patch = sample.patch;
    static const int adjacent[] = {-1, 1, -WIDTH, WIDTH};
    for (unsigned i = 0; i < column.count; i++) {
        const SurfaceLodRun *run = patch->runs + column.first+i;
        BlockType type = MaterialOf(run);
        if (type == BLOCK_AIR) continue;
        float top = run->top;
        if (run->water) top -= 1.f - run->water/255.f;
        const SurfaceLodRun *above = SurfaceLodAt(patch, column, run->top);
        const SurfaceLodRun *below = SurfaceLodAt(patch, column, run->bottom-1);
        if (above && !MaterialOf(above) && !Face(x,z,1,5,top,top,run)) return false;
        if (below && !MaterialOf(below) && !Face(x,z,1,4,run->bottom,run->bottom,run)) return false;
        for (int side = 0; side < 4; side++) {
            SurfaceLodColumn near = patch->columns[z*WIDTH+x+adjacent[side]];
            for (unsigned j = 0; j < near.count; j++) {
                const SurfaceLodRun *other = patch->runs + near.first+j;
                if (other->top <= run->bottom) continue;
                if (other->bottom >= top) break;
                if (MaterialOf(other)) continue;
                if (!Face(x,z,1,side,fmaxf(run->bottom, other->bottom),
                          fminf(top, other->top),run)) return false;
            }
        }
    }
    return true;
}

static bool BuildGeometry(void)
{
    for (int z = BORDER; z < WIDTH-BORDER; z++)
        for (int x = BORDER; x < WIDTH-BORDER; x++)
            if (!BuildColumn(x,z,sample.patch->columns[z*WIDTH+x])) return false;
    return sample.count && UploadBatch(sample.meshes + sample.count-1);
}

static int Start(int cell)
{
    int start = cell/CHUNK_SIZE * CHUNK_SIZE - WIDTH/2;
    if (start < 0) return 0;
    return start > SURFACE_FACE_BLOCKS-WIDTH ? SURFACE_FACE_BLOCKS-WIDTH : start;
}

static bool Capture(SurfaceAddress focus)
{
    focus.u = Start(focus.u);
    focus.v = Start(focus.v);
    sample.patch = SurfaceLodCapture(focus, WIDTH);
    if (!sample.patch) return false;
    fprintf(stderr, "LOD sample face=%d u=%d v=%d width=%d runs=%u structures=%u\n",
        focus.face, focus.u+BORDER, focus.v+BORDER, SIDE,
        sample.patch->runCount, sample.patch->rootCount);
    sample.material = LoadMaterialDefault();
    sample.material.shader = LoadShaderFromMemory(vertexShader, fragmentShader);
    sample.view = GetShaderLocation(sample.material.shader, "view");
    return sample.view >= 0 && BuildGeometry();
}

bool DrawLodSample(Camera3D camera, RenderDebugMode mode)
{
    if (mode < RENDER_DEBUG_MODE_LOD_REFERENCE) {
        if (sample.patch || sample.failed) ResetLodSample();
        return false;
    }
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    float x = world.originX + camera.position.x, z = world.originZ + camera.position.z;
    SurfaceAddress focus = SurfaceAddressFromMapCoordinates(world.bodyId, x, z, 0);
    if (sample.generation != WorldCurrentGeneration()) ResetLodSample();
    if (!sample.patch && !sample.failed) {
        sample.generation = WorldCurrentGeneration();
        sample.failed = !world.active || world.kind != WORLD_SURFACE_HOME || !Capture(focus);
        if (sample.failed) fprintf(stderr, "LOD sample unavailable\n");
    }
    if (sample.failed || focus.face != sample.patch->origin.face) {
        ClearBackground(MAGENTA);
        return true;
    }
    int view = mode - RENDER_DEBUG_MODE_LOD_REFERENCE;
    // Multisample resolve would average adjacent identifiers into fictitious IDs.
    if (view) {
        int width = GetScreenWidth(), height = GetScreenHeight();
        if (sample.target.texture.width != width || sample.target.texture.height != height) {
            if (sample.target.id) UnloadRenderTexture(sample.target);
            sample.target = LoadRenderTexture(width, height);
        }
        if (!IsRenderTextureValid(sample.target)) {
            ClearBackground(MAGENTA);
            return true;
        }
        BeginTextureMode(sample.target);
    }
    ClearBackground(view ? BLACK : (Color){181,211,236,255});
    SurfaceFrame f = SurfaceFrameAtMapCoordinates(world.bodyId, x, z, 0);
    Matrix transform = {
        .m0=f.east.x, .m4=f.east.y, .m8=f.east.z,
        .m1=f.up.x, .m5=f.up.y, .m9=f.up.z,
        .m2=f.north.x, .m6=f.north.y, .m10=f.north.z,
        .m12=camera.position.x-Vector3DotProduct(f.origin,f.east),
        .m13=-Vector3DotProduct(f.origin,f.up),
        .m14=camera.position.z-Vector3DotProduct(f.origin,f.north), .m15=1
    };
    BeginMode3D(camera);
    rlDisableBackfaceCulling();
    SetShaderValue(sample.material.shader, sample.view, &view, SHADER_UNIFORM_INT);
    for (int i = 0; i < sample.count; i++) DrawMesh(sample.meshes[i], sample.material, transform);
    rlEnableBackfaceCulling();
    EndMode3D();
    if (view) {
        EndTextureMode();
        Texture2D t = sample.target.texture;
        DrawTextureRec(t, (Rectangle){0,0,t.width,-t.height}, (Vector2){0}, WHITE);
    }
    return true;
}
