#include "presentation/micro_rock.h"
#include "presentation/coastal_landmark.h"
#include "presentation/micro_shading.h"
#include "raymath.h"
#include "rlgl.h"
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The timed diagnostic owns its queries. Read them only on teardown, never
// between frames and never nest a second elapsed-time query in the frame one.
enum { WARMUP = 120, SAMPLES = 600 };
static struct {
    RockExperiment config;
    Material material;
    Mesh mesh, distant;
    bool far[27];
    int eyeLoc, sizeLoc, viewLoc;
    GLuint queries[2*SAMPLES];
    int frames;
} sample;

static int CompareNs(const void *a, const void *b)
{
    GLuint64 x = *(const GLuint64 *)a, y = *(const GLuint64 *)b;
    return (x > y) - (x < y);
}

static void FinishTiming(void)
{
    GLuint64 times[SAMPLES];
    int count = 0;
    for (int i = 0; i < SAMPLES && i < sample.frames - WARMUP; i++) {
        GLuint64 start, end;
        glGetQueryObjectui64v(sample.queries[2*i], GL_QUERY_RESULT, &start);
        glGetQueryObjectui64v(sample.queries[2*i+1], GL_QUERY_RESULT, &end);
        if (end >= start) times[count++] = end - start;
    }
    glDeleteQueries(2*SAMPLES, sample.queries);
    qsort(times, count, sizeof(*times), CompareNs);
    printf("MICRO_TIMER samples=%d", count);
    if (count) printf(" rock_gpu_p95_ms=%.6f", times[(count*95-1)/100]/1e6);
    printf("\n");
}

void MicroRockShutdown(void)
{
    if (sample.queries[0]) FinishTiming();
    if (sample.config.traverse) MicroDdaShutdown();
    if (sample.mesh.vertices) UnloadMesh(sample.mesh);
    if (sample.distant.vertices) UnloadMesh(sample.distant);
    if (sample.material.maps) UnloadMaterial(sample.material);
    memset(&sample, 0, sizeof(sample));
}

Mesh MicroRockLoad(int n)
{
    const char *path = n == 32 ? "assets/models/homeworld/cracked-32.mrq"
                               : "assets/models/homeworld/cracked-16.mrq";
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (!data) return (Mesh){0};
    Mesh mesh = MicroRockUnpack(data, size, n);
    UnloadFileData(data);
    return mesh;
}

static int MeshBytes(const Mesh *mesh)
{
    return mesh->vertexCount*28 + (mesh->indices ? mesh->triangleCount*6 : 0);
}

bool MicroRockUpload(Mesh *mesh)
{
    if (!mesh->vertices) return false;
    UploadMesh(mesh, false);
    return mesh->vaoId && mesh->vboId &&
           mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION] &&
           mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL] &&
           mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR] &&
           (!mesh->texcoords || mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD]) &&
           (!mesh->texcoords2 || mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_TEXCOORD2]) &&
           (!mesh->indices || mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES]);
}

static bool UploadSurface(void)
{
    const char *vs = "#version 330 core\n"
        "in vec3 vertexPosition, vertexNormal; in vec4 vertexColor; uniform mat4 mvp;\n"
        "out vec3 pos, color, normal;\n"
        "void main(){ pos=vertexPosition; color=vertexColor.rgb; normal=vertexNormal;\n"
        "gl_Position=mvp*vec4(pos,1.0); }\n";
    const char *fs = "#version 330 core\n"
        "in vec3 pos, color, normal; out vec4 finalColor;\n"
        "uniform vec3 eye; uniform float edgeSize; uniform int viewMode;\n"
        MICRO_SHADE_GLSL
        "void main(){ finalColor=microShade(color,normal,length(eye-pos)*edgeSize,0,viewMode); }\n";
    if (!MicroRockUpload(&sample.mesh)) return false;
    if (sample.config.lod && !MicroRockUpload(&sample.distant)) return false;
    sample.material = LoadMaterialDefault();
    sample.material.maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
    Shader shader = LoadShaderFromMemory(vs, fs);
    sample.material.shader = shader;
    if (!shader.id || shader.id == rlGetShaderIdDefault() || !shader.locs) return false;
    sample.eyeLoc = GetShaderLocation(shader, "eye");
    sample.sizeLoc = GetShaderLocation(shader, "edgeSize");
    sample.viewLoc = GetShaderLocation(shader, "viewMode");
    return sample.eyeLoc >= 0 && sample.sizeLoc >= 0 && sample.viewLoc >= 0;
}

bool MicroRockConfigure(RockExperiment config)
{
    MicroRockShutdown();
    if (!config.count) return true;
    if (config.count < 0 || config.count > 27) return false;
    sample.config = config;
    MicroRock rock;
    int n = config.resolution;
    if (config.lod && config.view == MICRO_FINAL && !config.timed) {
        if (!CoastalRockInit()) goto fail;
        return true;
    }
    if (config.traverse) {
        if (!MicroRockGenerate(&rock, n) || !MicroDdaInit(&rock)) goto fail;
    } else {
        sample.mesh = n ? MicroRockLoad(n) : MicroRockOriginal();
        if (config.lod) sample.distant = MicroRockLoad(16);
        if (!UploadSurface()) goto fail;
    }
    if (config.timed) {
        GLint bits = 0;
        glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits);
        if (!bits) goto fail;
        glGenQueries(2*SAMPLES, sample.queries);
        if (!sample.queries[0]) goto fail;
    }
    int buffers = config.traverse ? 8*12+36*2 : MeshBytes(&sample.mesh) + MeshBytes(&sample.distant);
    if (config.lod) {
        printf("MICRO_ROCK_LOD draws=%d near_triangles=%d far_triangles=%d buffer_bytes=%d\n",
               config.count, sample.mesh.triangleCount, sample.distant.triangleCount, buffers);
        return true;
    }
    printf("MICRO_ROCK n=%d dda=%d draws=%d triangles=%d buffer_bytes=%d texture_bytes=%d cpu_arrays=%d\n",
           n, config.traverse, config.count, config.count*(config.traverse ? 12 : sample.mesh.triangleCount),
           buffers, config.traverse ? n*n*n : 0, buffers);
    return true;
fail:
    MicroRockShutdown();
    return false;
}

static void DrawSurface(Vector3 corner, float size, Vector3 camera, int view, int index)
{
    Vector3 eye = Vector3Scale(Vector3Subtract(camera, corner), 1.0f/size);
    Matrix model = MatrixMultiply(MatrixScale(size, size, size), MatrixTranslate(corner.x, corner.y, corner.z));
    rlEnableShader(sample.material.shader.id);
    rlSetUniform(sample.eyeLoc, &eye, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(sample.sizeLoc, &size, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(sample.viewLoc, &view, SHADER_UNIFORM_INT, 1);
    // Distance in model units, with a one-edge dead band for each instance.
    if (sample.config.lod) {
        Vector3 center = {0.5f, 0.5f, 0.5f};
        float distance2 = Vector3DistanceSqr(eye, center);
        sample.far[index] = MicroRockFar(sample.far[index], distance2, 1);
    }
    DrawMesh(sample.far[index] ? sample.distant : sample.mesh, sample.material, model);
}

void MicroRockDraw(const SurfaceDrawView *view, bool shadow, Color tint, ChunkRenderCoverageStats *coverage)
{
    RockExperiment c = sample.config;
    if (!c.count) return;
    Vector3 camera = view->camera.position;
    bool lit = c.lod && c.view == MICRO_FINAL && !c.timed;
    if (shadow && !lit) return;
    rlDrawRenderBatchActive();
    int i = sample.frames - WARMUP;
    bool timed = c.timed && i >= 0 && i < SAMPLES;
    if (timed) glQueryCounter(sample.queries[2*i], GL_TIMESTAMP);
    for (int k = 0; k < c.count; k++) {
        Vector3 p = {c.x - view->offset.x, c.y, c.z - view->offset.z};
        if (c.count > 1) {
            p.x += (k%3 - 1)*1.05f*c.size;
            p.y += ((k/3)%3 - 1)*1.05f*c.size;
            p.z -= (k/9)*1.05f*c.size;
        }
        if (lit) CoastalRockPreview(p, c.size, camera, &sample.far[k], shadow, tint, coverage);
        else if (c.traverse) MicroDdaDraw(p, c.size, camera, c.view);
        else DrawSurface(p, c.size, camera, c.view, k);
    }
    if (timed) glQueryCounter(sample.queries[2*i+1], GL_TIMESTAMP);
    if (c.timed && sample.frames < WARMUP+SAMPLES) sample.frames++;
}
