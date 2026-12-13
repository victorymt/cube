#include "presentation/micro_rock.h"
#include "presentation/micro_shading.h"

#include "raymath.h"
#include "rlgl.h"
#include <GL/gl.h>
#include <string.h>

static struct {
    Mesh box;
    Material material;
    GLuint volume;
    int eyeLoc, sizeLoc, viewLoc;
} dda;

static const char vertexShader[] =
    "#version 330 core\n"
    "in vec3 vertexPosition;\n"
    "uniform mat4 mvp;\n"
    "out vec3 boxExit;\n"
    "void main() {\n"
    "    boxExit = vertexPosition;\n"
    "    gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

static const char fragmentShader[] =
    "#version 330 core\n"
    "#extension GL_ARB_gpu_shader5 : require\n"
    // Match MSAA coverage on internal edges as well as the proxy silhouette.
    "sample in vec3 boxExit;\n"
    "out vec4 finalColor;\n"
    "uniform mat4 mvp;\n"
    "uniform vec3 eye, palette[8];\n"
    "uniform usampler3D volume;\n"
    "uniform float edgeSize;\n"
    "uniform int viewMode;\n"
    MICRO_SHADE_GLSL
    "vec3 faceNormal(bvec3 axes, vec3 stride) {\n"
    "    if (axes.x) return vec3(-stride.x, 0, 0);\n"
    "    if (axes.y) return vec3(0, -stride.y, 0);\n"
    "    return vec3(0, 0, -stride.z);\n"
    "}\n"
    "void main() {\n"
    "    vec3 ray = normalize(boxExit - eye);\n"
    "    bvec3 parallel = lessThan(abs(ray), vec3(1e-8));\n"
    "    vec3 inv = 1.0 / mix(ray, vec3(1.0), parallel);\n"
    "    vec3 a = -eye * inv, b = (1.0-eye) * inv;\n"
    "    vec3 lo = mix(min(a,b), vec3(-1e20), parallel);\n"
    "    vec3 hi = mix(max(a,b), vec3(1e20), parallel);\n"
    "    float enter = max(lo.x, max(lo.y, lo.z));\n"
    "    float leave = min(hi.x, min(hi.y, hi.z));\n"
    // Clip against z + w = 0 in homogeneous space, including when inside the box.
    "    vec4 origin = mvp * vec4(eye, 1.0);\n"
    "    vec4 direction = mvp * vec4(ray, 0.0);\n"
    "    float nearT = -(origin.z + origin.w) / (direction.z + direction.w);\n"
    "    float t = max(enter, max(nearT, 0.0));\n"
    "    if (t >= leave) discard;\n"
    "    int n = textureSize(volume, 0).x;\n"
    "    vec3 stride = sign(ray);\n"
    "    vec3 start = (eye + ray*t) * float(n);\n"
    "    vec3 first = mix(floor(start), ceil(start)-1.0, lessThan(ray,vec3(0)));\n"
    "    ivec3 cell = clamp(ivec3(first), ivec3(0), ivec3(n-1));\n"
    "    vec3 boundary = (vec3(cell) + max(stride,0.0)) / float(n);\n"
    "    vec3 nextT = mix((boundary-eye)*inv, vec3(1e20), parallel);\n"
    "    vec3 delta = abs(inv) / float(n);\n"
    "    vec3 normal = faceNormal(equal(lo,vec3(enter)), stride);\n"
    // Match the mesh's backface culling if the near plane cuts through solid rock.
    "    bool fromAir = t == enter;\n"
    "    for (int steps = 1; steps <= 96; ++steps) {\n"
    "        uint id = texelFetch(volume, cell, 0).r;\n"
    "        if (id != 0u && fromAir) {\n"
    "            vec4 hit = mvp * vec4(eye + ray*t, 1.0);\n"
    "            gl_FragDepth = 0.5 * (hit.z / hit.w + 1.0);\n"
    "            finalColor = microShade(palette[id], normal, t*edgeSize, steps, viewMode);\n"
    "            return;\n"
    "        }\n"
    "        fromAir = id == 0u;\n"
    "        t = min(nextT.x, min(nextT.y, nextT.z));\n"
    "        if (t >= leave) break;\n"
    // At a shared edge or corner skip zero-length cells, using XYZ normal priority.
    "        bvec3 axes = equal(nextT, vec3(t));\n"
    "        cell += ivec3(mix(vec3(0.0), stride, axes));\n"
    "        if (any(lessThan(cell,ivec3(0))) || any(greaterThanEqual(cell,ivec3(n)))) break;\n"
    "        nextT += mix(vec3(0.0), delta, axes);\n"
    "        normal = faceNormal(axes, stride);\n"
    "    }\n"
    "    discard;\n"
    "}\n";

static bool UploadBox(void)
{
    // Inward winding draws only the exit faces, also visible from inside.
    static const float vertices[] = {
        0,0,0, 1,0,0, 1,1,0, 0,1,0,
        0,0,1, 1,0,1, 1,1,1, 0,1,1
    };
    static const unsigned short indices[] = {
        0,3,7, 0,7,4, 1,5,6, 1,6,2,
        0,4,5, 0,5,1, 3,2,6, 3,6,7,
        0,1,2, 0,2,3, 4,7,6, 4,6,5
    };
    Mesh *box = &dda.box;
    box->vertexCount = 8;
    box->triangleCount = 12;
    box->vertices = MemAlloc(sizeof(vertices));
    box->indices = MemAlloc(sizeof(indices));
    if (!box->vertices || !box->indices) return false;
    memcpy(box->vertices, vertices, sizeof(vertices));
    memcpy(box->indices, indices, sizeof(indices));
    UploadMesh(box, false);
    return box->vaoId && box->vboId && box->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION] &&
           box->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES];
}

static bool UploadVolume(const MicroRock *rock)
{
    int n = rock->n;
    GLint previous, width = 0;
    glGenTextures(1, &dda.volume);
    if (!dda.volume) return false;
    glGetIntegerv(GL_TEXTURE_BINDING_3D, &previous);
    glBindTexture(GL_TEXTURE_3D, dda.volume);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // Both supported row lengths satisfy every GL_UNPACK_ALIGNMENT value.
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8UI, n, n, n, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, rock->cells);
    glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_WIDTH, &width);
    glBindTexture(GL_TEXTURE_3D, previous);
    return width == n;
}

bool MicroDdaInit(const MicroRock *rock)
{
    MicroDdaShutdown();
    if (!rock || (rock->n != 16 && rock->n != 32)) return false;
    for (int i = 0; i < rock->n*rock->n*rock->n; ++i) if (rock->cells[i] >= 8) return false;

    dda.material = LoadMaterialDefault();
    dda.material.maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
    Shader shader = LoadShaderFromMemory(vertexShader, fragmentShader);
    dda.material.shader = shader;
    if (!shader.id || shader.id == rlGetShaderIdDefault() || !shader.locs) goto fail;
    int paletteLoc = GetShaderLocation(shader, "palette[0]");
    int volumeLoc = GetShaderLocation(shader, "volume");
    dda.eyeLoc = GetShaderLocation(shader, "eye");
    dda.sizeLoc = GetShaderLocation(shader, "edgeSize");
    dda.viewLoc = GetShaderLocation(shader, "viewMode");
    if (paletteLoc < 0 || volumeLoc < 0 || dda.eyeLoc < 0 || dda.sizeLoc < 0 || dda.viewLoc < 0 ||
        !UploadBox() || !UploadVolume(rock)) goto fail;

    Vector3 palette[8];
    for (int i = 0; i < 8; ++i) {
        Color c = rock->palette[i];
        palette[i] = (Vector3){ c.r/255.0f, c.g/255.0f, c.b/255.0f };
    }
    int slot = 0;
    rlEnableShader(shader.id);
    rlSetUniform(paletteLoc, palette, SHADER_UNIFORM_VEC3, 8);
    rlSetUniform(volumeLoc, &slot, SHADER_UNIFORM_INT, 1);
    rlDisableShader();
    return true;

fail:
    MicroDdaShutdown();
    return false;
}

void MicroDdaDraw(Vector3 minimum, float size, Vector3 camera, MicroView view)
{
    if (!dda.volume || size <= 0.0f) return;
    Vector3 eye = Vector3Scale(Vector3Subtract(camera, minimum), 1.0f/size);
    Matrix model = MatrixMultiply(MatrixScale(size, size, size), MatrixTranslate(minimum.x, minimum.y, minimum.z));
    int mode = view;
    rlEnableShader(dda.material.shader.id);
    rlSetUniform(dda.eyeLoc, &eye, SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(dda.sizeLoc, &size, SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(dda.viewLoc, &mode, SHADER_UNIFORM_INT, 1);
    rlActiveTextureSlot(0);
    GLint previous;
    glGetIntegerv(GL_TEXTURE_BINDING_3D, &previous);
    glBindTexture(GL_TEXTURE_3D, dda.volume);
    DrawMesh(dda.box, dda.material, model);
    glBindTexture(GL_TEXTURE_3D, previous);
}

void MicroDdaShutdown(void)
{
    if (dda.volume) glDeleteTextures(1, &dda.volume);
    if (dda.box.vertices || dda.box.indices) UnloadMesh(dda.box);
    if (dda.material.maps) UnloadMaterial(dda.material);
    memset(&dda, 0, sizeof(dda));
}
