#include "presentation/micro_rock.h"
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
    Mesh mesh;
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
    if (sample.material.maps) UnloadMaterial(sample.material);
    memset(&sample, 0, sizeof(sample));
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
    if (!sample.mesh.vertices) return false;
    UploadMesh(&sample.mesh, false);
    if (!sample.mesh.vaoId || !sample.mesh.vboId ||
        !sample.mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION] ||
        !sample.mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL] ||
        !sample.mesh.vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR]) return false;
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
    sample.config = config;
    MicroRock rock;
    int n = config.resolution;
    if (n && !MicroRockGenerate(&rock, n)) goto fail;
    if (config.traverse) {
        if (!n || !MicroDdaInit(&rock)) goto fail;
    } else {
        sample.mesh = n ? MicroRockExtract(&rock) : MicroRockOriginal();
        if (!UploadSurface()) goto fail;
    }
    if (config.timed) {
        GLint bits = 0;
        glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits);
        if (!bits) goto fail;
        glGenQueries(2*SAMPLES, sample.queries);
        if (!sample.queries[0]) goto fail;
    }
    int buffers = config.traverse ? 8*12+36*2 : sample.mesh.vertexCount*28;
    printf("MICRO_ROCK n=%d dda=%d draws=%d triangles=%d buffer_bytes=%d texture_bytes=%d cpu_arrays=%d\n",
           n, config.traverse, config.count, config.count*(config.traverse ? 12 : sample.mesh.triangleCount),
           buffers, config.traverse ? n*n*n : 0, buffers);
    return true;
fail:
    MicroRockShutdown();
    return false;
}

static void DrawSurface(Vector3 corner, float size, Vector3 camera, int view)
{
    Vector3 eye = Vector3Scale(Vector3Subtract(camera, corner), 1.0f/size);
    Matrix model = MatrixMultiply(MatrixScale(size, size, size), MatrixTranslate(corner.x, corner.y, corner.z));
    rlEnableShader(sample.material.shader.id);
    rlSetUniform(sample.eyeLoc, &eye, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(sample.sizeLoc, &size, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(sample.viewLoc, &view, SHADER_UNIFORM_INT, 1);
    DrawMesh(sample.mesh, sample.material, model);
}

void MicroRockDraw(Vector3 camera)
{
    RockExperiment c = sample.config;
    if (!c.count) return;
    rlDrawRenderBatchActive();
    int i = sample.frames - WARMUP;
    bool timed = c.timed && i >= 0 && i < SAMPLES;
    if (timed) glQueryCounter(sample.queries[2*i], GL_TIMESTAMP);
    for (int k = 0; k < c.count; k++) {
        Vector3 p = {c.x, c.y, c.z};
        if (c.count > 1) {
            p.x += (k%3 - 1)*1.05f*c.size;
            p.y += ((k/3)%3 - 1)*1.05f*c.size;
            p.z -= (k/9)*1.05f*c.size;
        }
        if (c.traverse) MicroDdaDraw(p, c.size, camera, c.view);
        else DrawSurface(p, c.size, camera, c.view);
    }
    if (timed) glQueryCounter(sample.queries[2*i+1], GL_TIMESTAMP);
    if (c.timed && sample.frames < WARMUP+SAMPLES) sample.frames++;
}
