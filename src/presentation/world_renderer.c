#include "presentation/world_depth.h"
#include "presentation/aerial_perspective.h"
#include "presentation/cloud_field.h"
#include "presentation/world_renderer.h"

#include "raymath.h"
#include "rlgl.h"

#include <math.h>
#include <stddef.h>
#include <string.h>
#include "core/config.h"

#define WORLD_SHADOW_SPAN 128.0f
#define WORLD_SHADOW_DISTANCE 300.0f
#define LANDSCAPE_SPAN 40960.0f
#define LANDSCAPE_DISTANCE 73728.0f
#define WORLD_RENDER_STRINGIFY_INNER(value) #value
#define WORLD_RENDER_STRINGIFY(value) WORLD_RENDER_STRINGIFY_INNER(value)
#define GREEDY_ATLAS_COORDINATES_GLSL \
    "void atlasCoordinates(vec2 encodedUv, out vec2 sampleUv, " \
        "out vec2 surfaceUv, out vec2 gradientX, out vec2 gradientY) {\n" \
    "    if (encodedUv.x >= 0.0 || encodedUv.y >= 0.0) {\n" \
    "        sampleUv = encodedUv; surfaceUv = encodedUv;\n" \
    "        gradientX = dFdx(encodedUv); gradientY = dFdy(encodedUv);\n" \
    "        return;\n" \
    "    }\n" \
    "    float stride = float(" \
        WORLD_RENDER_STRINGIFY(GREEDY_MESH_UV_STRIDE) ");\n" \
    "    float cellSize = float(" \
        WORLD_RENDER_STRINGIFY(ATLAS_CELL_SIZE) ");\n" \
    "    float tileSize = float(" \
        WORLD_RENDER_STRINGIFY(ATLAS_TILE_SIZE) ");\n" \
    "    float padding = float(" \
        WORLD_RENDER_STRINGIFY(ATLAS_TILE_PADDING) ") + 0.25;\n" \
    "    vec2 logicalUv = -encodedUv - vec2(1.0);\n" \
    "    vec2 tile = floor(logicalUv/stride);\n" \
    "    vec2 localUv = logicalUv - tile*stride;\n" \
    "    vec2 atlasSize = vec2(textureSize(texture0, 0));\n" \
    "    vec2 tileScale = vec2(tileSize - 0.5)/atlasSize;\n" \
    "    sampleUv = (tile*cellSize + vec2(padding) + " \
        "fract(localUv)*(tileSize - 0.5))/atlasSize;\n" \
    "    surfaceUv = localUv;\n" \
    "    gradientX = dFdx(localUv)*tileScale;\n" \
    "    gradientY = dFdy(localUv)*tileScale;\n" \
    "}\n"

typedef struct LandscapeShadow {
    RenderTexture2D target;
    Matrix frame, projection, receiver;
    Vector3 sun;
    uint64_t generation;
    unsigned age;
    bool dirty, pending;
} LandscapeShadow;

typedef struct SurfacePrograms {
    Shader surface, monument, water;
} SurfacePrograms;

typedef struct WorldRendererResources {
    LandscapeShadow landscape;
    float shadowHalfSpan, shadowDistance, shadowDepth;
    Vector3 shadowForward;
    bool landscapePass;
    Shader airShader;
    Shader surfaceShader;
    Shader monumentShader;
    Shader waterShader;
    SurfacePrograms builtin;
    unsigned shaderRevision;
    Shader shadowShader;
    Texture2D materialAtlas;
    Texture2D normalAtlas;
    RenderTexture2D shadowTarget;
    RenderTexture2D opaqueScene;
    Matrix lightMatrix;
    Vector3 shadowTargetPosition;
    Vector3 shadowRight;
    Vector3 shadowUp;
    WorldLightingState state;
    GraphicsQuality quality;
    GraphicsQualityProfile qualityProfile;
    int shadowMapSize;
    int frame;
    bool surfaceReady;
    bool waterReady;
    bool shadowReady;
    bool shadowPassActive;
} WorldRendererResources;

typedef struct ShadowCameraBasis {
    Vector3 forward;
    Vector3 right;
    Vector3 up;
} ShadowCameraBasis;

static WorldRendererResources resources = { 0 };
static RenderDebugMode worldRendererDebugMode = RENDER_DEBUG_MODE_FINAL;

// Negative U with positive V marks an animated prop. Greedy faces negate both.
// Both passes operate in the same section frame before the model transform.
#define NATURE_MOTION_GLSL \
    "uniform sampler2D texture0;\n" \
    "uniform vec4 natureMotion;\n" \
    "vec3 bendProp(vec3 p, inout vec2 uv, inout vec2 lighting) {\n" \
    "    const float packedBase = float(" WORLD_RENDER_STRINGIFY(ATLAS_PACKED_V_BASE) ");\n" \
    "    if (uv.y >= packedBase) uv = (uv - vec2(0.0, packedBase))/(4.0*vec2(textureSize(texture0, 0)));\n" \
    "    if (uv.x >= 0.0 || uv.y < 0.0) return p;\n" \
    "    float phase = floor(-uv.x);\n" \
    "    uv.x = fract(-uv.x);\n" \
    "    float weight = lighting.y; lighting.y = 0.0;\n" \
    "    float offset = phase*0.39269908;\n" \
    "    float t = natureMotion.z;\n" \
    "    if (phase >= 17.0) {\n" \
    "        p.xz += weight*(0.07+0.08*natureMotion.w)*vec2(sin(6.0*t+offset),0.48*cos(5.0*t+offset));\n" \
    "    } else {\n" \
    "        float gust = 0.12*sin(11.0*t+offset)+0.04*sin(23.0*t+offset);\n" \
    "        p.xz += natureMotion.xy*gust*weight;\n" \
    "    }\n" \
    "    return p;\n" \
    "}\n"

static const char *worldVertexShader =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "in vec2 vertexTexCoord2;\n"
    "in vec3 vertexNormal;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "uniform mat4 matModel;\n"
    "uniform mat4 lightMatrix;\n"
    "uniform int planetDepth;\n"
    "out vec2 fragTexCoord;\n"
    "centroid out vec2 coveredUv;\n"
    "out vec2 fragLighting;\n"
    "out vec4 fragColor;\n"
    "out vec3 fragPosition;\n"
    "out vec3 fragNormal;\n"
    "out vec4 fragLightPosition;\n"
    "out vec3 objectPoint;\n"
    NATURE_MOTION_GLSL
    "void main() {\n"
    "    fragTexCoord = vertexTexCoord; fragLighting = vertexTexCoord2;\n"
    "    vec3 pos = bendProp(vertexPosition, fragTexCoord, fragLighting);\n"
    "    coveredUv = fragTexCoord;\n"
    "    objectPoint = pos;\n"
    "    vec4 world = matModel*vec4(pos, 1.0);\n"
    "    fragPosition = world.xyz;\n"
    "    fragNormal = normalize((matModel*vec4(vertexNormal, 0.0)).xyz);\n"
    "    fragColor = vertexColor;\n"
    "    fragLightPosition = lightMatrix*world;\n"
    "    gl_Position = mvp*vec4(pos, 1.0);\n"
    // The clipper must see a linear homogeneous plane when a triangle
    // extends behind the camera. Relic faces encode depth per fragment.
    "#ifndef MONUMENT\n"
    "    if (planetDepth != 0)\n"
    WORLD_DEPTH_VERTEX_GLSL
    "#endif\n"
    "}\n";

// One fixed screen-space threshold for both representations. The two
// passes cover complementary samples and retain regular depth writes.
#define LOD_COVERAGE_GLSL \
    "uniform vec2 lodCoverage;\n" \
    "float coverageThreshold() {\n" \
    "    return fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(.06711056,.00583715))));\n" \
    "}\n" \
    "void applyLodCoverage() {\n" \
    "    if (lodCoverage.y == 0.0) return;\n" \
    "    float n = coverageThreshold();\n" \
    "    if ((n < lodCoverage.x) != (lodCoverage.y > 0.0)) discard;\n" \
    "}\n"

#define LANDSCAPE_SHADOW_GLSL \
    "uniform sampler2D texture4;\n" \
    "uniform mat4 landscapeMatrix;\n" \
    "uniform vec3 landscapeScale;\n" \
    "float landscapeShadow(vec3 normal) {\n" \
    "    if (landscapeScale.z <= 0.0) return 1.0;\n" \
    "    vec3 p = fragPosition-vec3(cameraPosition.x,0,cameraPosition.z);\n" \
    "    float range = length(p.xz);\n" \
    "    if (range >= 31500.0) return 1.0;\n" \
    "    float facing = max(0.0, dot(normal, sunDirection));\n" \
    "    // Offset receivers in metres, then compare four nearest packed depths.\n" \
    "    // Filtering packed colour first would blend empty space into the caster.\n" \
    "    p += normal*(1.0-facing)*landscapeScale.y;\n" \
    "    vec3 uvz = (landscapeMatrix*vec4(p,1.0)).xyz*0.5+0.5;\n" \
    "    float edge = max(abs(uvz.x-0.5),abs(uvz.y-0.5));\n" \
    "    if (edge >= 0.499 || uvz.z <= 0.0 || uvz.z >= 1.0) return 1.0;\n" \
    "    vec2 pixel = uvz.xy/landscapeScale.x-0.5;\n" \
    "    vec2 f = fract(pixel);\n" \
    "    float visibility = 0.0;\n" \
    "    float z = uvz.z - (0.8+2.1*(1.0-facing))*landscapeScale.y/147456.0;\n" \
    "    for (int j=0; j<2; j++) for (int i=0; i<2; i++) {\n" \
    "        vec3 raw = texelFetch(texture4, ivec2(floor(pixel))+ivec2(i,j), 0).rgb;\n" \
    "        float depth = dot(raw, vec3(1.0,1.0/255.0,1.0/65025.0));\n" \
    "        vec2 weight = mix(1.0-f,f,vec2(i,j));\n" \
    "        visibility += weight.x*weight.y*step(z,depth);\n" \
    "    }\n" \
    "    float fade = (1.0-smoothstep(0.40,0.49,edge))*(1.0-smoothstep(20500.0,31500.0,range));\n" \
    "    return 1.0-landscapeScale.z*(1.0-visibility)*fade;\n" \
    "}\n"

// Use the same light and depth cue for nearby voxels, distant terrain,
// monuments and water. The atlas contributes only the cutout silhouette.
_Static_assert(RENDER_DEBUG_MODE_CLAY == 7, "clay shader mode changed");
#define CLAY_GLSL \
    "vec4 clay(vec3 n, float visibility, float contact, float value) {\n" \
    "    float diffuse = max(0.0, dot(n, normalize(sunDirection)));\n" \
    "    float fill = 0.29 + 0.09*n.y;\n" \
    "    float grey = value * (fill + 0.48*diffuse*visibility)*mix(0.68,1.0,contact);\n" \
    "    float range = length(fragPosition-cameraPosition);\n" \
    "    float haze = (1.0-exp(-range/18000.0))*0.66*\n" \
    "                 (1.0-smoothstep(8000.0,38000.0,cameraPosition.y));\n" \
    "    return vec4(vec3(mix(grey,0.88,haze)),1.0);\n" \
    "}\n"

// When one mip texel spans the padding, the four texels around a cell's
// centre cover exactly the artwork. Coarser levels include replicated edges.
_Static_assert(ATLAS_TILE_SIZE == 2*ATLAS_TILE_PADDING && ATLAS_TILE_PADDING > 0 &&
               (ATLAS_TILE_PADDING & (ATLAS_TILE_PADDING - 1)) == 0,
               "Atlas mip filtering requires a power-of-two half-tile border");
static const char *worldFragmentShader =
    "#version 330\n"
    LOD_COVERAGE_GLSL
    "in vec2 fragTexCoord;\n"
    "in vec2 fragLighting;\n"
    "in vec4 fragColor;\n"
    "in vec3 fragPosition;\n"
    "in vec3 fragNormal;\n"
    "in vec4 fragLightPosition;\n"
    "#ifdef MONUMENT\n"
    "in vec3 objectPoint;\n"
    "uniform int planetDepth;\n"
    "#endif\n"
    "uniform sampler2D texture0;\n"
    "uniform sampler2D texture1;\n"
    "uniform sampler2D texture2;\n"
    "uniform sampler2D texture3;\n"
    "uniform vec4 colDiffuse;\n"
    "uniform vec3 sunDirection;\n"
    "uniform vec3 sunColor;\n"
    "uniform vec3 ambientColor;\n"
    "uniform vec3 fogColor;\n"
    "uniform vec3 cameraPosition; uniform vec3 mapOffset;\n"
    "uniform float directStrength;\n"
    "uniform float ambientStrength;\n"
    "uniform float shadowStrength;\n"
    "uniform float fogDensity;\n"
    "uniform float fogStart;\n"
    "uniform float wetness;\n"
    "uniform float exposure;\n"
    "uniform float saturation;\n"
    "uniform float warmth;\n"
    "uniform float sceneTime;\n"
    "uniform float underwaterAmount;\n"
    "uniform float underwaterDepth;\n"
    "uniform float causticStrength;\n"
    "uniform int shadowEnabled;\n"
    "uniform int debugMode;\n"
    "uniform vec2 shadowTexelSize;\n"
    "out vec4 finalColor;\n"
    AIR_COLUMN_GLSL
    CLOUD_FIELD_GLSL
    CLOUD_SHADOW_GLSL
    LANDSCAPE_SHADOW_GLSL
    AERIAL_PERSPECTIVE_GLSL
    GREEDY_ATLAS_COORDINATES_GLSL
    CLAY_GLSL
    "vec4 blockAlbedo(vec2 uv, vec2 dx, vec2 dy) {\n"
    "    const float cell = float(" WORLD_RENDER_STRINGIFY(ATLAS_CELL_SIZE) ");\n"
    "    const float pad = float(" WORLD_RENDER_STRINGIFY(ATLAS_TILE_PADDING) ");\n"
    "    vec4 texel = textureGrad(texture0, uv, dx, dy);\n"
    // Monument panels tint a plain white tile with vertex colours. They
    // have no repeating pattern to filter, even on long, narrow faces.
    "#ifdef MONUMENT\n"
    "    return texel;\n"
    "#else\n"
    "    vec2 size = vec2(textureSize(texture0, 0));\n"
    "    vec2 x = dx*size, y = dy*size;\n"
    "    float span = max(length(x), length(y));\n"
    "    if (span <= pad*0.5 || size.x != cell*float(" WORLD_RENDER_STRINGIFY(ATLAS_COLUMNS) ")) return texel;\n"
    // Dividing footprint area by the long side gives the width in texels.
    // Keep regular mip filtering when both axes are already minified.
    "    float ratio = abs(x.x*y.y-x.y*y.x)/(span*span);\n"
    "    float narrow = ratio*span;\n"
    "    float weight = 1.0-smoothstep(0.5, 1.0, narrow);\n"
    "    if (ratio >= 0.25 || weight <= 0.0) return texel;\n"
    "    vec2 center = (floor(uv*size/cell)+0.5)*cell/size;\n"
    "    vec3 mean = textureLod(texture0, center, log2(pad)).rgb;\n"
    "    float fade = smoothstep(pad*0.5, pad, span)*(1.0-smoothstep(0.125, 0.25, ratio));\n"
    "    return vec4(mix(texel.rgb, mean, fade*weight), texel.a);\n"
    "#endif\n"
    "}\n"
    "float unpackDepth(vec3 encodedDepth) {\n"
    "    return dot(encodedDepth, vec3(1.0, 1.0/255.0, 1.0/65025.0));\n"
    "}\n"
    "mat3 cotangentFrame(vec3 n, vec3 p, vec2 uv) {\n"
    "    vec3 dp1 = dFdx(p); vec3 dp2 = dFdy(p);\n"
    "    vec2 duv1 = dFdx(uv); vec2 duv2 = dFdy(uv);\n"
    "    vec3 dp2perp = cross(dp2, n);\n"
    "    vec3 dp1perp = cross(n, dp1);\n"
    "    vec3 t = dp2perp*duv1.x + dp1perp*duv2.x;\n"
    "    vec3 b = dp2perp*duv1.y + dp1perp*duv2.y;\n"
    "    float inv = inversesqrt(max(max(dot(t,t), dot(b,b)), 0.0001));\n"
    "    return mat3(t*inv, b*inv, n);\n"
    "}\n"
    "float sampleShadow(vec3 normal) {\n"
    "    if (shadowEnabled == 0 || fragLightPosition.w <= 0.0) return 1.0;\n"
    "    vec3 coord = fragLightPosition.xyz/fragLightPosition.w;\n"
    "    coord = coord*0.5 + 0.5;\n"
    "    if (coord.x <= 0.0 || coord.x >= 1.0 || coord.y <= 0.0 ||\n"
    "        coord.y >= 1.0 || coord.z <= 0.0 || coord.z >= 1.0) return 1.0;\n"
    "    float slope = 1.0 - max(dot(normal, sunDirection), 0.0);\n"
    "    float bias = 0.00020 + slope*0.00055;\n"
    "    float visible = 0.0;\n"
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n"
    "        vec3 encodedDepth = texture(texture3, coord.xy + vec2(x,y)*shadowTexelSize).rgb;\n"
    "        visible += coord.z - bias <= unpackDepth(encodedDepth) ? 1.0 : 0.0;\n"
    "    }\n"
    "    return mix(1.0 - shadowStrength, 1.0, visible/9.0);\n"
    "}\n"
    "void main() {\n"
    "    vec2 atlasUv, surfaceUv, atlasDx, atlasDy;\n"
    "    atlasCoordinates(fragTexCoord, atlasUv, surfaceUv, atlasDx, atlasDy);\n"
    "    vec4 texel = blockAlbedo(atlasUv, atlasDx, atlasDy)*fragColor*colDiffuse;\n"
    "#ifdef MONUMENT\n"
    // Large faces can cross the 512 m join within one triangle. Interpolating
    // logarithmic depth at the corners falsely brings the far end forward.
    "    float z = 1.0/gl_FragCoord.w;\n"
    "    gl_FragDepth = planetDepth == 0 || z<512.0 ? gl_FragCoord.z :\n"
    "        mix(.74981689453125,1.0,log2(z/512.0)/12.0);\n"
    "    vec3 cell = floor(objectPoint*.03125);\n"
    "    float weathering = fract(dot(cell,vec3(.10317,.5721,.7193)));\n"
    "    vec3 axis = abs(normalize(cross(dFdx(objectPoint),dFdy(objectPoint))));\n"
    "    vec2 plate = axis.z>.51 ? objectPoint.xy :\n"
    "                 axis.y>axis.x ? objectPoint.xz : objectPoint.zy;\n"
    "    vec2 g = abs(fract(plate/vec2(12.0,8.0)+.5)-.5)*vec2(12.0,8.0);\n"
    "    float footprint = max(length(dFdx(plate)),length(dFdy(plate)));\n"
    "    float joint = (1.0-smoothstep(.055,.13+footprint,min(g.x,g.y)))\n"
    "                  *(1.0-smoothstep(.25,1.3,footprint));\n"
    "    texel.rgb *= 1.02-.145*weathering*(1.0-smoothstep(8.0,38.0,footprint))-.45*joint;\n"
    "#endif\n"
    "    applyLodCoverage();\n"
    "    if (texel.a < 0.08) discard;\n"
    "    vec4 material = textureGrad(texture1, atlasUv, atlasDx, atlasDy);\n"
    "    vec3 sampledNormal = textureGrad(texture2, atlasUv, atlasDx, atlasDy).xyz*2.0 - 1.0;\n"
    "    vec3 geometricNormal = normalize(fragNormal);\n"
    "    vec3 normal = normalize(cotangentFrame(geometricNormal, fragPosition, surfaceUv)*sampledNormal);\n"
    "    float ao = fragLighting.x > 0.01 ? clamp(fragLighting.x, 0.42, 1.0) : 1.0;\n"
    "    float localLight = clamp(fragLighting.y, 0.0, 1.5);\n"
    "    float film = wetness*mix(0.18, 1.0, max(geometricNormal.y, 0.0))*ao;\n"
    "    float roughness = clamp(material.r - film*0.18, 0.08, 1.0);\n"
    "    float specularStrength = clamp(material.g + film*0.22, 0.0, 1.0);\n"
    "    float foliage = step(0.90, material.a);\n"
    "    float metallic = step(0.70, material.a) - foliage;\n"
    "    vec3 viewDir = normalize(cameraPosition - fragPosition);\n"
    "    vec2 sunlightHere = sunlight(fragPosition-cameraPosition);\n"
    "    vec3 lightDir = normalize(sunDirection);\n"
    "    float nDotL = max(dot(normal, lightDir), 0.0);\n"
    "    float broad = landscapeShadow(geometricNormal);\n"
    "    float shadow = min(sampleShadow(geometricNormal),broad);\n"
    "    if (debugMode == 7) {\n"
    "        finalColor = clay(geometricNormal, shadow, ao, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec3 halfDir = normalize(lightDir + viewDir);\n"
    "    float specPower = mix(8.0, 128.0, 1.0 - roughness);\n"
    "    float specular = pow(max(dot(normal, halfDir), 0.0), specPower)*specularStrength;\n"
    "    float fresnel = pow(1.0 - max(dot(normal, viewDir), 0.0), 5.0);\n"
    // The atlas contains display RGB. Decode before lighting and keep the
    // albedo inspector in the same colour space as the original artwork.
    "    vec3 base = pow(max(texel.rgb, vec3(0.0)), vec3(2.2));\n"
    "    float contact = ao*ao;\n"
    "    vec3 diffuse = base*sunColor*sunlightHere.x*nDotL*shadow*(1.0 - metallic*0.62);\n"
    "    vec3 specularColor = mix(vec3(0.04), base, metallic);\n"
    "    vec3 highlights = specularColor*sunColor*sunlightHere.x*specular*shadow*(0.4 + fresnel);\n"
    "    diffuse *= mix(0.46, 1.0, contact);\n"
    "    float backlight = max(-dot(geometricNormal, lightDir), 0.0);\n"
    "    float through = foliage*sunlightHere.x*backlight*mix(0.16, 0.45, shadow);\n"
    "    diffuse += base*sunColor*vec3(1.24, 1.08, 0.65)*through*ao;\n"
    "    vec3 skyFill = mix(vec3(0.73, 0.85, 1.0), vec3(1.0), shadow);\n"
    "    vec3 ambient = base*ambientColor*skyFill*sunlightHere.y*contact*mix(.74,1.0,broad);\n"
    "    vec3 torch = base*vec3(1.0, 0.58, 0.24)*localLight*1.55;\n"
    "    vec3 emission = base*material.b*2.4;\n"
    "    vec3 color = (ambient + diffuse)*(1.0 - film*0.13) + highlights + torch + emission;\n"
    "    if (debugMode != 0) {\n"
    "        vec3 debugColor = color;\n"
    "        if (debugMode == 1) debugColor = texel.rgb;\n"
    "        else if (debugMode == 2) debugColor = geometricNormal*0.5 + 0.5;\n"
    "        else if (debugMode == 3) debugColor = vec3(ao);\n"
    "        else if (debugMode == 4) debugColor = diffuse;\n"
    "        else if (debugMode == 5) debugColor = highlights;\n"
    "        else if (debugMode == 6) debugColor = vec3(shadow);\n"
    "        finalColor = vec4(clamp(debugColor, 0.0, 1.0), texel.a);\n"
    "        return;\n"
    "    }\n"
    "    vec2 sea = fragPosition.xz + mapOffset.xz;\n"
    "    float causticA = sin(sea.x*1.17 + sceneTime*1.55 + sin(sea.y*0.71));\n"
    "    float causticB = sin(sea.y*1.31 - sceneTime*1.23 + sin(sea.x*0.63));\n"
    "    float caustic = pow(max(causticA*causticB, 0.0), 3.0);\n"
    "    caustic *= max(geometricNormal.y, 0.0)*causticStrength*underwaterAmount;\n"
    "    color += base*vec3(0.20, 0.58, 0.64)*caustic*sunlightHere.x;\n"
    "    color *= exposure;\n"
    "    color = color/(color + vec3(1.0));\n"
    "    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));\n"
    "    color = mix(vec3(luma), color, saturation);\n"
    "    color *= mix(vec3(1.0), vec3(1.08, 0.99, 0.90), warmth);\n"
    "    color = pow(max(color, vec3(0.0)), vec3(1.0/2.2));\n"
    "    float distanceToCamera = length(cameraPosition - fragPosition);\n"
    "    vec3 absorption = exp(-distanceToCamera*underwaterAmount*\n"
    "        vec3(0.052, 0.017, 0.008)*(1.0 + underwaterDepth*0.012));\n"
    "    color *= absorption;\n"
    "    finalColor = vec4(aerialPerspective(color, -viewDir, distanceToCamera, .96), texel.a);\n"
    "}\n";

static const char *waterFragmentShader =
    "#version 330\n"
    "in vec2 fragTexCoord; in vec2 fragLighting; in vec4 fragColor;\n"
    "centroid in vec2 coveredUv;\n"
    "in vec3 fragPosition; in vec3 fragNormal; in vec4 fragLightPosition;\n"
    "uniform sampler2D texture0; uniform sampler2D texture1;\n"
    "uniform vec4 colDiffuse; uniform vec3 sunDirection; uniform vec3 sunColor;\n"
    "uniform vec3 ambientColor; uniform vec3 fogColor; uniform vec3 cameraPosition; uniform vec3 mapOffset;\n"
    "uniform float directStrength; uniform float ambientStrength; uniform float fogDensity;\n"
    "uniform float fogStart; uniform float wetness; uniform float sceneTime;\n"
    "uniform float exposure; uniform float saturation; uniform float warmth;\n"
    "uniform sampler2D texture2; uniform sampler2D texture3;\n"
    "uniform vec2 depthProjection; uniform mat4 waterViewProjection;\n"
    "uniform float waveStrength; uniform float underwaterAmount;\n"
    "uniform int debugMode;\n"
    "out vec4 finalColor;\n"
    AIR_COLUMN_GLSL
    CLOUD_FIELD_GLSL
    CLOUD_SHADOW_GLSL
    LANDSCAPE_SHADOW_GLSL
    AERIAL_PERSPECTIVE_GLSL
    GREEDY_ATLAS_COORDINATES_GLSL
    CLAY_GLSL
    "vec2 hash22(vec2 p) {\n"
    "    vec3 v = fract(p.xyx*vec3(0.1031,0.1030,0.0973));\n"
    "    v += dot(v, v.yzx+33.33);\n"
    "    return fract((v.xx+v.yz)*v.zy);\n"
    "}\n"
    "vec2 waves(vec2 p) {\n"
    "    vec2 i = floor(p), f = fract(p);\n"
    "    f = f*f*(3.0-2.0*f);\n"
    "    return mix(mix(hash22(i), hash22(i+vec2(1,0)), f.x),\n"
    "               mix(hash22(i+vec2(0,1)), hash22(i+1.0), f.x), f.y)*2.0-1.0;\n"
    "}\n"
    "// Filter short waves as their footprint approaches a pixel.\n"
    "vec2 waterSlope(vec2 p, float footprint, float rain) {\n"
    "    float t = sceneTime;\n"
    "    vec2 swell = waves(p*vec2(0.32,0.58) + vec2(0.13,-0.32)*t);\n"
    "    vec2 q = mat2(0.94,0.342,-0.342,0.94)*p;\n"
    "    vec2 crest = waves(q*vec2(1.25,3.0) + swell*0.64 + vec2(-0.28,-1.1)*t);\n"
    "    vec2 fine = waves(p*vec2(4.5,9.2) + crest*0.6 + vec2(0.48,-2.1)*t);\n"
    "    vec2 slope = swell*0.56*(1.0-smoothstep(0.48,1.75,footprint));\n"
    "    slope += crest*0.67*(1.0-smoothstep(0.12,0.55,footprint));\n"
    "    slope += fine*0.43*(1.0-smoothstep(0.035,0.18,footprint));\n"
    "    if (rain > 0.01 && footprint < 0.09) {\n"
    "        vec2 cell = p*3.6;\n"
    "        vec2 seed = hash22(floor(cell));\n"
    "        float age = fract(t*1.9 + seed.x);\n"
    "        vec2 delta = fract(cell)-0.5-(seed-0.5)*0.32;\n"
    "        float r = length(delta);\n"
    "        float ring = (r-age*0.38)*48.0;\n"
    "        slope += rain*delta*7.0*sin(ring)*exp(-0.1*ring*ring)*(1.0-age)\n"
    "                 *(1.0-smoothstep(0.025,0.09,footprint));\n"
    "    }\n"
    "    return slope*(0.055 + 0.105*waveStrength);\n"
    "}\n"
    WORLD_DEPTH_DECODE_GLSL
    "float sceneDepth(vec2 uv) {\n"
    "    float d = textureLod(texture2, uv, 0.0).r;\n"
    "    return viewDepth(d, depthProjection);\n"
    "}\n"
    "// Trace upward into the opaque scene. Fade incomplete rays into the sky.\n"
    "vec3 reflectedScene(vec3 dir, vec3 sky, float strength) {\n"
    "    vec4 origin = waterViewProjection*vec4(fragPosition,1.0);\n"
    "    vec4 stepDir = waterViewProjection*vec4(dir,0.0);\n"
    "    float last = 0.0, end = 0.32;\n"
    "    for (int i=0; i<10; i++) {\n"
    "        vec4 clip = origin + stepDir*end;\n"
    "        if (clip.w <= 0.0) break;\n"
    "        vec2 uv = clip.xy/clip.w*0.5+0.5;\n"
    "        if (any(greaterThan(abs(uv-0.5),vec2(0.5)))) break;\n"
    "        if (sceneDepth(uv) < clip.w) {\n"
    "            for (int j=0; j<4; j++) {\n"
    "                float mid = (last+end)*0.5;\n"
    "                vec4 probe = origin + stepDir*mid;\n"
    "                vec2 pos = probe.xy/probe.w*0.5+0.5;\n"
    "                if (sceneDepth(pos) < probe.w) { end=mid; uv=pos; } else last=mid;\n"
    "            }\n"
    "            float gap = origin.w + stepDir.w*end - sceneDepth(uv);\n"
    "            vec2 edge = min(uv,1.0-uv);\n"
    "            float weight = smoothstep(0.0,0.045,min(edge.x,edge.y));\n"
    "            weight *= 1.0-smoothstep(0.12,0.42+0.05*end,gap);\n"
    "            weight *= strength;\n"
    "            return mix(sky, textureLod(texture3,uv,0.0).rgb, weight);\n"
    "        }\n"
    "        last = end;\n"
    "        end = end*1.58+0.15;\n"
    "    }\n"
    "    return sky;\n"
    "}\n"
    "void main() {\n"
    "    vec2 atlasUv, surfaceUv, atlasDx, atlasDy;\n"
    "    atlasCoordinates(fragTexCoord, atlasUv, surfaceUv, atlasDx, atlasDy);\n"
    // The centre of an MSAA pixel can lie outside a thin water face and
    // read another tile's material. Keep centre gradients for mip selection.
    "    if (coveredUv.x >= 0.0 || coveredUv.y >= 0.0) atlasUv = coveredUv;\n"
    "    float footprint = length(fwidth(fragPosition.xz));\n"
    "    vec4 texel = textureGrad(texture0, atlasUv, atlasDx, atlasDy)*fragColor*colDiffuse;\n"
    "    if (texel.a < 0.04) discard;\n"
    "    vec4 material = textureGrad(texture1, atlasUv, atlasDx, atlasDy);\n"
    "    float water = 1.0 - smoothstep(0.06, 0.16, abs(material.a - 0.25));\n"
    "    vec3 normal = normalize(fragNormal);\n"
    "    if (!gl_FrontFacing) normal = -normal;\n"
    "    if (debugMode == 7) {\n"
    "        finalColor = clay(normal, landscapeShadow(normal), 1.0, mix(1.0,0.60,water));\n"
    "        return;\n"
    "    }\n"
    "    vec3 viewDir = normalize(cameraPosition - fragPosition);\n"
    "    vec2 sunlightHere = sunlight(fragPosition-cameraPosition);\n"
    "    vec3 lightDir = normalize(sunDirection);\n"
    "    float distanceToCamera = length(cameraPosition - fragPosition);\n"
    "    sunlightHere.x *= landscapeShadow(normal);\n"
    "    vec3 base = texel.rgb*(ambientColor*sunlightHere.y + 0.34);\n"
    "    float alpha = texel.a;\n"
    "    if (water > 0.5) {\n"
    "        float air = 1.0 - underwaterAmount;\n"
    "        float rain = smoothstep(0.0,0.7,wetness);\n"
    "        vec2 slope = waterSlope(fragPosition.xz + mapOffset.xz, footprint, rain);\n"
    "        float top = smoothstep(0.55,0.95,normal.y)*air;\n"
    "        vec3 n = normalize(normal + vec3(slope.x,0.0,slope.y)*top);\n"
    "        float facing = clamp(dot(n,viewDir),0.0,1.0);\n"
    "        // Unresolved waves scatter the horizon reflection over a wider angle.\n"
    "        float rough = smoothstep(0.16,1.5,footprint);\n"
    "        float fresnel = 0.025 + mix(0.94,0.60,rough)*pow(1.0-facing,4.3);\n"
    "        vec3 ray = reflect(-viewDir,n);\n"
    "        vec3 sky = fogColor*mix(vec3(1.02),vec3(0.47,0.72,0.95),smoothstep(0.0,0.65,ray.y));\n"
    "        vec3 reflected = sky;\n"
    "        float path = 8.0;\n"
    "        vec3 bed = vec3(0.0);\n"
    "        bool resolved = depthProjection.y < 0.0;\n"
    "        if (resolved) {\n"
    "            vec2 uv = gl_FragCoord.xy/vec2(textureSize(texture2,0));\n"
    "            path = max(0.0,distanceToCamera*(sceneDepth(uv)*gl_FragCoord.w-1.0));\n"
    "            if (top > 0.5 && path < 45.0) {\n"
    "                vec4 offset = waterViewProjection*vec4(slope.x,0.0,slope.y,0.0);\n"
    "                vec2 bend = offset.xy - (uv*2.0-1.0)*offset.w;\n"
    "                vec2 sampleUv = clamp(uv + bend*min(path,3.5)*gl_FragCoord.w*0.40,0.001,0.999);\n"
    "                float refracted = distanceToCamera*(sceneDepth(sampleUv)*gl_FragCoord.w-1.0);\n"
    "                // Keep above-water silhouettes out of the transmitted image.\n"
    "                if (refracted > 0.0 && abs(refracted-path) < 2.0+path*0.6) {\n"
    "                    path = refracted;\n"
    "                    uv = sampleUv;\n"
    "                }\n"
    "                bed = textureLod(texture3,uv,0.0).rgb;\n"
    "            }\n"
    "            float strength = smoothstep(0.035,0.075,fresnel)*smoothstep(0.0,0.06,ray.y);\n"
    "            strength *= 1.0-smoothstep(25.0,55.0,distanceToCamera);\n"
    "            if (top > 0.5 && strength > 0.0) reflected = reflectedScene(ray,sky,strength);\n"
    "        }\n"
    "        vec3 light = (ambientColor*sunlightHere.y + 0.32*sunlightHere.x)*exposure;\n"
    "        vec3 sea = mix(vec3(0.055,0.46,0.47),vec3(0.018,0.17,0.29),1.0-exp(-path*0.13));\n"
    "        sea = mix(sea,vec3(0.085,0.23,0.28),rain*0.52)*light;\n"
    "        // Wave faces tilted toward the viewer catch more skylight in deep water.\n"
    "        sea *= 1.0 + clamp((facing-viewDir.y)*2.8,-0.18,0.26)*top;\n"
    "        vec3 transmission = exp(-path*vec3(0.54,0.235,0.18));\n"
    "        vec3 body = resolved && top > 0.5 ? mix(sea,bed,transmission) : sea;\n"
    "        float glint = pow(max(dot(ray,lightDir),0.0),mix(520.0,120.0,waveStrength));\n"
    "        reflected += sunColor*glint*sunlightHere.x*3.8;\n"
    "        vec3 color = mix(body,reflected,fresnel*top);\n"
    "        alpha = resolved && top > 0.5 ? 1.0 : mix(0.36,0.98,1.0-exp(-path*air*0.31));\n"
    "        float fall = (1.0-smoothstep(0.10,0.52,abs(normal.y)))*air;\n"
    "        fall *= 1.0-smoothstep(900.0,2300.0,distanceToCamera);\n"
    "        if (fall > 0.0) {\n"
    "            float crossFlow = dot(fragPosition.xz + mapOffset.xz,vec2(0.83,0.61));\n"
    "            vec2 sheet = vec2(crossFlow,fragPosition.y + 15.0*sceneTime);\n"
    "            vec2 foam = waves(sheet*vec2(0.64,0.085));\n"
    "            float streak = waves(sheet*vec2(2.1,0.23)+foam*0.55).x;\n"
    "            float spray = smoothstep(-0.75,0.83,foam.x+0.44*streak);\n"
    "            vec3 aerated = mix(vec3(0.23,0.46,0.52),vec3(0.71,0.79,0.85),spray);\n"
    "            color = mix(color,aerated*light,fall*0.84);\n"
    "            alpha = mix(alpha,0.85+0.14*spray,fall);\n"
    "        }\n"
    "        finalColor = vec4(aerialPerspective(color, -viewDir, distanceToCamera, .94),alpha);\n"
    "        return;\n"
    "    }\n"
    "    vec3 halfDir = normalize(viewDir + lightDir);\n"
    "    float highlight = pow(max(dot(normal, halfDir), 0.0), mix(72.0, 150.0, water))*sunlightHere.x;\n"
    "    vec3 color = (base + sunColor*highlight*0.55)*exposure;\n"
    "    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));\n"
    "    color = mix(vec3(luma), color, saturation);\n"
    "    color *= mix(vec3(1.0), vec3(1.08, 0.99, 0.90), warmth);\n"
    "    finalColor = vec4(aerialPerspective(color, -viewDir, distanceToCamera, .94), alpha);\n"
    "}\n";

static const char *shadowVertexShader =
    "#version 330\n"
    "in vec3 vertexPosition; in vec2 vertexTexCoord;\n"
    "uniform mat4 mvp; out vec2 fragTexCoord;\n"
    "in vec2 vertexTexCoord2;\n"
    NATURE_MOTION_GLSL
    "void main() { fragTexCoord = vertexTexCoord;\n"
    "    vec2 lighting = vertexTexCoord2;\n"
    "    gl_Position = mvp*vec4(bendProp(vertexPosition, fragTexCoord, lighting),1.0); }\n";

static const char *shadowFragmentShader =
    "#version 330\n"
    LOD_COVERAGE_GLSL
    "in vec2 fragTexCoord; uniform sampler2D texture0; uniform vec4 colDiffuse;\n"
    "out vec4 finalColor;\n"
    GREEDY_ATLAS_COORDINATES_GLSL
    "vec3 packDepth(float depth) {\n"
    "    vec3 encodedDepth = fract(depth*vec3(1.0,255.0,65025.0));\n"
    "    encodedDepth.xy -= encodedDepth.yz/255.0; return encodedDepth;\n"
    "}\n"
    "void main() { vec2 atlasUv, surfaceUv, atlasDx, atlasDy;\n"
    "    atlasCoordinates(fragTexCoord, atlasUv, surfaceUv, atlasDx, atlasDy);\n"
    "    applyLodCoverage();\n"
    "    if (textureGrad(texture0,atlasUv,atlasDx,atlasDy).a*colDiffuse.a < 0.08) discard;\n"
    "    finalColor = vec4(packDepth(gl_FragCoord.z), 1.0); }\n";

static float ClampFinite(float value, float minimum, float maximum, float fallback)
{
    if (!isfinite(value)) return fallback;
    return Clamp(value, minimum, maximum);
}

typedef enum MaterialProfileId {
    MATERIAL_PROFILE_DEFAULT = 0,
    MATERIAL_PROFILE_WATER,
    MATERIAL_PROFILE_GLASS,
    MATERIAL_PROFILE_ICE,
    MATERIAL_PROFILE_PORTAL,
    MATERIAL_PROFILE_METAL,
    MATERIAL_PROFILE_EMISSIVE,
    MATERIAL_PROFILE_TORCH,
    MATERIAL_PROFILE_LUMINOUS_POD,
    MATERIAL_PROFILE_SNOW,
    MATERIAL_PROFILE_STONE,
    MATERIAL_PROFILE_OBSIDIAN,
    MATERIAL_PROFILE_SOIL,
    MATERIAL_PROFILE_WOOD,
    MATERIAL_PROFILE_CRYSTAL,
    MATERIAL_PROFILE_FOLIAGE,
    MATERIAL_PROFILE_COUNT
} MaterialProfileId;

static const WorldMaterialProfile materialProfiles[MATERIAL_PROFILE_COUNT] = {
    [MATERIAL_PROFILE_DEFAULT] = { 0.82f, 0.10f, 0.0f,
                                   WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_WATER] = { 0.12f, 0.88f, 0.0f,
                                 WORLD_MATERIAL_WATER },
    [MATERIAL_PROFILE_GLASS] = { 0.10f, 0.82f, 0.0f,
                                 WORLD_MATERIAL_GLASS },
    [MATERIAL_PROFILE_ICE] = { 0.24f, 0.82f, 0.0f,
                               WORLD_MATERIAL_GLASS },
    [MATERIAL_PROFILE_PORTAL] = { 0.10f, 0.82f, 0.62f,
                                  WORLD_MATERIAL_GLASS },
    [MATERIAL_PROFILE_METAL] = { 0.34f, 0.72f, 0.0f,
                                 WORLD_MATERIAL_METAL },
    [MATERIAL_PROFILE_EMISSIVE] = { 0.48f, 0.22f, 1.0f,
                                    WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_TORCH] = { 0.48f, 0.22f, 0.82f,
                                 WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_LUMINOUS_POD] = { 0.48f, 0.22f, 0.76f,
                                        WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_SNOW] = { 0.88f, 0.22f, 0.0f,
                                WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_STONE] = { 0.90f, 0.08f, 0.0f,
                                 WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_OBSIDIAN] = { 0.30f, 0.58f, 0.0f,
                                    WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_SOIL] = { 0.96f, 0.04f, 0.0f,
                                WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_WOOD] = { 0.78f, 0.08f, 0.0f,
                                WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_CRYSTAL] = { 0.28f, 0.64f, 0.0f,
                                   WORLD_MATERIAL_OPAQUE },
    [MATERIAL_PROFILE_FOLIAGE] = { 0.84f, 0.10f, 0.0f,
                                   WORLD_MATERIAL_OPAQUE }
};

static const unsigned char materialProfileByTexture[TEX_COUNT] = {
    [TEX_WATER] = MATERIAL_PROFILE_WATER,
    [TEX_GLASS] = MATERIAL_PROFILE_GLASS,
    [TEX_ICE] = MATERIAL_PROFILE_ICE,
    [TEX_NETHER_PORTAL] = MATERIAL_PROFILE_PORTAL,
    [TEX_IRON_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_GOLD_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_COPPER_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_TIN_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_SILVER_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_NICKEL_ORE] = MATERIAL_PROFILE_METAL,
    [TEX_METEORITE] = MATERIAL_PROFILE_METAL,
    [TEX_SPACESHIP] = MATERIAL_PROFILE_METAL,
    [TEX_LAVA] = MATERIAL_PROFILE_EMISSIVE,
    [TEX_STAR_MATTER] = MATERIAL_PROFILE_EMISSIVE,
    [TEX_GLOWSTONE] = MATERIAL_PROFILE_EMISSIVE,
    [TEX_TORCH] = MATERIAL_PROFILE_TORCH,
    [TEX_LUMINOUS_POD] = MATERIAL_PROFILE_LUMINOUS_POD,
    [TEX_SNOW] = MATERIAL_PROFILE_SNOW,
    [TEX_STONE] = MATERIAL_PROFILE_STONE,
    [TEX_BEDROCK] = MATERIAL_PROFILE_STONE,
    [TEX_MOON_ROCK] = MATERIAL_PROFILE_STONE,
    [TEX_NETHERRACK] = MATERIAL_PROFILE_STONE,
    [TEX_STONE_BRICKS] = MATERIAL_PROFILE_STONE,
    [TEX_OBSIDIAN] = MATERIAL_PROFILE_OBSIDIAN,
    [TEX_GRAVEL] = MATERIAL_PROFILE_STONE,
    [TEX_MOSSY_STONE] = MATERIAL_PROFILE_STONE,
    [TEX_BASALT] = MATERIAL_PROFILE_STONE,
    [TEX_GRANITE] = MATERIAL_PROFILE_STONE,
    [TEX_LIMESTONE] = MATERIAL_PROFILE_STONE,
    [TEX_SHALE] = MATERIAL_PROFILE_STONE,
    [TEX_MARBLE] = MATERIAL_PROFILE_STONE,
    [TEX_PUMICE] = MATERIAL_PROFILE_STONE,
    [TEX_SULFUR_ORE] = MATERIAL_PROFILE_STONE,
    [TEX_CHALK] = MATERIAL_PROFILE_STONE,
    [TEX_GNEISS] = MATERIAL_PROFILE_STONE,
    [TEX_SCORIA] = MATERIAL_PROFILE_STONE,
    [TEX_VENT_CHIMNEY] = MATERIAL_PROFILE_STONE,
    [TEX_GRASS_TOP] = MATERIAL_PROFILE_SOIL,
    [TEX_GRASS_SIDE] = MATERIAL_PROFILE_SOIL,
    [TEX_DIRT] = MATERIAL_PROFILE_SOIL,
    [TEX_SAND] = MATERIAL_PROFILE_SOIL,
    [TEX_MOON_SAND] = MATERIAL_PROFILE_SOIL,
    [TEX_SOUL_SAND] = MATERIAL_PROFILE_SOIL,
    [TEX_CLAY] = MATERIAL_PROFILE_SOIL,
    [TEX_MUD] = MATERIAL_PROFILE_SOIL,
    [TEX_RED_SAND] = MATERIAL_PROFILE_SOIL,
    [TEX_PEAT] = MATERIAL_PROFILE_SOIL,
    [TEX_PERMAFROST] = MATERIAL_PROFILE_SOIL,
    [TEX_ROCK_SALT] = MATERIAL_PROFILE_SOIL,
    [TEX_VOLCANIC_ASH] = MATERIAL_PROFILE_SOIL,
    [TEX_LOAM] = MATERIAL_PROFILE_SOIL,
    [TEX_PODZOL] = MATERIAL_PROFILE_SOIL,
    [TEX_SILT] = MATERIAL_PROFILE_SOIL,
    [TEX_LATERITE] = MATERIAL_PROFILE_SOIL,
    [TEX_REGOLITH] = MATERIAL_PROFILE_SOIL,
    [TEX_SALT_CRUST] = MATERIAL_PROFILE_SOIL,
    [TEX_MOSS_CARPET] = MATERIAL_PROFILE_SOIL,
    [TEX_LICHEN] = MATERIAL_PROFILE_SOIL,
    [TEX_MICROBIAL_MAT] = MATERIAL_PROFILE_SOIL,
    [TEX_MYCELIUM] = MATERIAL_PROFILE_SOIL,
    [TEX_CHEMO_MAT] = MATERIAL_PROFILE_SOIL,
    [TEX_WOOD_SIDE] = MATERIAL_PROFILE_WOOD,
    [TEX_WOOD_TOP] = MATERIAL_PROFILE_WOOD,
    [TEX_PLANK] = MATERIAL_PROFILE_WOOD,
    [TEX_FENCE] = MATERIAL_PROFILE_WOOD,
    [TEX_DOOR] = MATERIAL_PROFILE_WOOD,
    [TEX_LIVING_STEM] = MATERIAL_PROFILE_WOOD,
    [TEX_FUNGAL_STEM] = MATERIAL_PROFILE_WOOD,
    [TEX_CRYSTAL] = MATERIAL_PROFILE_CRYSTAL,
    [TEX_PACKED_ICE] = MATERIAL_PROFILE_CRYSTAL,
    [TEX_QUARTZ_ORE] = MATERIAL_PROFILE_CRYSTAL,
    [TEX_CRYSTAL_BLOOM] = MATERIAL_PROFILE_CRYSTAL,
    [TEX_LEAVES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_OAK_LEAVES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_BIRCH_LEAVES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_ASPEN_LEAVES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_WILLOW_LEAVES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_SPRUCE_NEEDLES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_PINE_NEEDLES] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_TALL_GRASS] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_FERN] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_REED] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_CANOPY_FROND] = MATERIAL_PROFILE_FOLIAGE,
    [TEX_SPORE_CAP] = MATERIAL_PROFILE_FOLIAGE
};

WorldMaterialProfile WorldMaterialForTexture(BlockTexture texture)
{
    if ((unsigned int)texture >= (unsigned int)TEX_COUNT)
        return materialProfiles[MATERIAL_PROFILE_DEFAULT];
    return materialProfiles[materialProfileByTexture[texture]];
}

WorldLightingState WorldLightingStateSanitize(WorldLightingState state)
{
    if (!isfinite(state.sunDirection.x) || !isfinite(state.sunDirection.y) ||
        !isfinite(state.sunDirection.z) ||
        Vector3LengthSqr(state.sunDirection) < 0.0001f) {
        state.sunDirection = (Vector3){ 0.3f, 0.9f, 0.2f };
    }
    state.sunDirection = Vector3Normalize(state.sunDirection);
    if (!isfinite(state.cameraPosition.x) || !isfinite(state.cameraPosition.y) ||
        !isfinite(state.cameraPosition.z)) state.cameraPosition = Vector3Zero();
    state.directStrength = ClampFinite(state.directStrength, 0.0f, 4.0f, 0.0f);
    state.ambientStrength = ClampFinite(state.ambientStrength, 0.02f, 2.0f, 0.2f);
    state.shadowStrength = ClampFinite(state.shadowStrength, 0.0f, 0.92f, 0.0f);
    state.fogDensity = ClampFinite(state.fogDensity, 0.0f, 0.20f, 0.0f);
    state.seaRadius = ClampFinite(state.seaRadius, 0, 1000000, 0);
    state.weatherExtinction = ClampFinite(state.weatherExtinction, 0, .2f, 0);
    state.fogStart = ClampFinite(state.fogStart, 0.0f, 10000.0f, 48.0f);
    state.underwaterAmount = ClampFinite(state.underwaterAmount, 0.0f, 1.0f, 0.0f);
    state.underwaterDepth = ClampFinite(state.underwaterDepth, 0.0f, 512.0f, 0.0f);
    state.causticStrength = ClampFinite(state.causticStrength, 0.0f, 1.0f, 0.0f);
    state.wetness = ClampFinite(state.wetness, 0.0f, 1.0f, 0.0f);
    state.exposure = ClampFinite(state.exposure, 0.25f, 2.5f, 1.0f);
    state.saturation = ClampFinite(state.saturation, 0.0f, 1.5f, 1.0f);
    state.warmth = ClampFinite(state.warmth, 0.0f, 1.0f, 0.0f);
    state.natureWind.x = ClampFinite(state.natureWind.x, -1, 1, 0);
    state.natureWind.y = ClampFinite(state.natureWind.y, -1, 1, 0);
    state.naturePhase = ClampFinite(state.naturePhase, 0, 2*PI, 0);
    state.waveStrength = ClampFinite(state.waveStrength, 0.0f, 1.0f, 0.18f);
    state.time = ClampFinite(state.time, -1000000.0f, 1000000.0f, 0.0f);
    if (state.shadowStrength <= 0.001f || state.directStrength <= 0.001f) {
        state.shadowsEnabled = false;
    }
    return state;
}

static unsigned char ByteFromUnit(float value)
{
    return (unsigned char)Clamp(value*255.0f + 0.5f, 0.0f, 255.0f);
}

static Texture2D MakeMaterialAtlas(bool normalMap)
{
    int width = ATLAS_CELL_SIZE*ATLAS_COLUMNS;
    int height = ATLAS_CELL_SIZE*ATLAS_ROWS_FOR(TEX_COUNT);
    Image image = GenImageColor(width, height,
                                normalMap ? (Color){128,128,255,255} : BLANK);
    if (!image.data) return (Texture2D){ 0 };
    for (int tile = 0; tile < TEX_COUNT; tile++) {
        WorldMaterialProfile profile = WorldMaterialForTexture((BlockTexture)tile);
        int cellX = (tile%ATLAS_COLUMNS)*ATLAS_CELL_SIZE;
        int cellY = (tile/ATLAS_COLUMNS)*ATLAS_CELL_SIZE;
        for (int y = 0; y < ATLAS_CELL_SIZE; y++) {
            for (int x = 0; x < ATLAS_CELL_SIZE; x++) {
                Color pixel;
                if (normalMap) {
                    unsigned int hash = (unsigned int)(tile*73856093u) ^
                                        (unsigned int)(x*19349663u) ^
                                        (unsigned int)(y*83492791u);
                    float amount = profile.roughness*0.055f;
                    if (profile.kind == WORLD_MATERIAL_WATER ||
                        profile.kind == WORLD_MATERIAL_GLASS) amount *= 0.20f;
                    float nx = ((float)(hash & 255u)/255.0f - 0.5f)*amount;
                    float ny = ((float)((hash >> 8) & 255u)/255.0f - 0.5f)*amount;
                    Vector3 normal = Vector3Normalize((Vector3){nx, ny, 1.0f});
                    pixel = (Color){ ByteFromUnit(normal.x*0.5f + 0.5f),
                                     ByteFromUnit(normal.y*0.5f + 0.5f),
                                     ByteFromUnit(normal.z*0.5f + 0.5f), 255 };
                } else {
                    // Reserve the last alpha slot for light-transmitting foliage.
                    float kind = materialProfileByTexture[tile] == MATERIAL_PROFILE_FOLIAGE
                        ? 1.0f : (float)profile.kind/4.0f;
                    pixel = (Color){ ByteFromUnit(profile.roughness),
                                     ByteFromUnit(profile.specular),
                                     ByteFromUnit(profile.emission),
                                     ByteFromUnit(kind) };
                }
                ImageDrawPixel(&image, cellX + x, cellY + y, pixel);
            }
        }
    }
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (texture.id != 0) {
        SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(texture, TEXTURE_WRAP_CLAMP);
    }
    return texture;
}

static void BindNatureMotion(Shader shader, const WorldLightingState *state)
{
    // Surface wave strength eases on presentation frames, even while paused.
    // Kelp needs both phase and amplitude to follow the simulation clock.
    float drift = Clamp(Vector2LengthSqr(state->natureWind), 0, 1);
    Vector4 params = {state->natureWind.x, state->natureWind.y, state->naturePhase, drift};
    SetShaderValue(shader, GetShaderLocation(shader, "natureMotion"), &params, SHADER_UNIFORM_VEC4);
}

static void ConfigureShaderLocations(Shader *shader)
{
    if (!shader || !shader->id || shader->id == rlGetShaderIdDefault() || !shader->locs) return;
    shader->locs[SHADER_LOC_VERTEX_TEXCOORD02] =
        GetShaderLocationAttrib(*shader, "vertexTexCoord2");
    // DrawMesh uses the roughness slot for the shadow map in the opaque
    // pass and for resolved scene colour in the transparent pass.
    shader->locs[SHADER_LOC_MAP_ROUGHNESS] =
        GetShaderLocation(*shader, "texture3");
    shader->locs[SHADER_LOC_MAP_OCCLUSION] =
        GetShaderLocation(*shader, "texture4");
}

static bool RequiredLocationsPresent(Shader shader)
{
    return shader.id != 0 &&
           GetShaderLocation(shader, "cameraPosition") >= 0 &&
           GetShaderLocation(shader, "sunDirection") >= 0;
}

static void UnloadWorldShader(Shader shader)
{
    if (shader.id != 0) {
        UnloadShader(shader);
    } else if (shader.locs) {
        // A failed LoadShaderFromMemory still allocates its location table.
        MemFree(shader.locs);
    }
}

static SurfacePrograms CurrentPrograms(void)
{
    return (SurfacePrograms){resources.surfaceShader, resources.monumentShader, resources.waterShader};
}

static void UsePrograms(SurfacePrograms set)
{
    resources.surfaceShader = set.surface;
    resources.monumentShader = set.monument;
    resources.waterShader = set.water;
}

static void UnloadPrograms(SurfacePrograms set)
{
    UnloadWorldShader(set.surface);
    UnloadWorldShader(set.monument);
    UnloadWorldShader(set.water);
}

// raylib can leave the vertex object allocated if fragment compilation fails.
// Preflight editable fragments only. Keep the normal startup path unchanged.
static Shader LoadProgram(const char *vertex, const char *fragment, bool preview)
{
    if (preview) {
        unsigned id = rlLoadShader(fragment, RL_FRAGMENT_SHADER);
        if (!id) return (Shader){0};
        rlUnloadShader(id);
    }
    Shader shader = LoadShaderFromMemory(vertex, fragment);
    ConfigureShaderLocations(&shader);
    return shader;
}

static Shader LoadMonumentProgram(const char *world, bool preview)
{
    const char *vertexBody = strchr(worldVertexShader, '\n');
    const char *body = strchr(world, '\n');
    const char prefix[] = "#version 330\n#define MONUMENT 1\n";
    Shader shader = {0};
    if (!body || !vertexBody) return shader;
    char *fragment = MemAlloc(sizeof(prefix) + strlen(body));
    char *vertex = MemAlloc(sizeof(prefix) + strlen(vertexBody));
    if (fragment && vertex) {
        memcpy(fragment, prefix, sizeof(prefix) - 1);
        strcpy(fragment + sizeof(prefix) - 1, body);
        memcpy(vertex, prefix, sizeof(prefix) - 1);
        strcpy(vertex + sizeof(prefix) - 1, vertexBody);
        shader = LoadProgram(vertex, fragment, preview);
    }
    MemFree(vertex);
    MemFree(fragment);
    return shader;
}

void WorldRendererShutdown(void)
{
    if (resources.opaqueScene.id) UnloadRenderTexture(resources.opaqueScene);
    if (resources.landscape.target.id) UnloadRenderTexture(resources.landscape.target);
    if (resources.shadowTarget.id != 0) UnloadRenderTexture(resources.shadowTarget);
    if (resources.materialAtlas.id != 0) UnloadTexture(resources.materialAtlas);
    if (resources.normalAtlas.id != 0) UnloadTexture(resources.normalAtlas);
    UnloadWorldShader(resources.airShader);
    UnloadPrograms(CurrentPrograms());
    UnloadPrograms(resources.builtin);
    UnloadWorldShader(resources.shadowShader);
    resources = (WorldRendererResources){ 0 };
}

bool WorldRendererInit(GraphicsQuality quality)
{
    WorldRendererShutdown();
    if (quality < GRAPHICS_QUALITY_LOW || quality >= GRAPHICS_QUALITY_COUNT) {
        quality = GRAPHICS_QUALITY_MEDIUM;
    }
    resources.quality = quality;
    resources.qualityProfile = GraphicsQualityProfileFor(quality);
    resources.airShader = LoadShaderFromMemory(NULL, airFragmentShader);
    resources.surfaceShader = LoadProgram(worldVertexShader, worldFragmentShader, false);
    resources.monumentShader = LoadMonumentProgram(worldFragmentShader, false);
    resources.waterShader = LoadProgram(worldVertexShader, waterFragmentShader, false);
    resources.shadowShader = LoadShaderFromMemory(shadowVertexShader,
                                                   shadowFragmentShader);
    ConfigureShaderLocations(&resources.shadowShader);
    resources.materialAtlas = MakeMaterialAtlas(false);
    resources.normalAtlas = MakeMaterialAtlas(true);
    resources.surfaceReady = RequiredLocationsPresent(resources.surfaceShader) &&
                             resources.surfaceShader.locs[SHADER_LOC_MAP_ROUGHNESS] >= 0 &&
                             resources.materialAtlas.id != 0 &&
                             resources.normalAtlas.id != 0;
    resources.waterReady = RequiredLocationsPresent(resources.waterShader) &&
                           resources.materialAtlas.id != 0;
    bool shadowShaderReady = resources.shadowShader.id != 0 &&
        GetShaderLocation(resources.shadowShader, "texture0") >= 0;
    if (resources.surfaceReady && shadowShaderReady &&
        resources.qualityProfile.shadowMapSize > 0) {
        resources.shadowMapSize = resources.qualityProfile.shadowMapSize;
        resources.shadowTarget = LoadRenderTexture(resources.shadowMapSize,
                                                    resources.shadowMapSize);
        resources.shadowReady = resources.shadowTarget.id != 0 &&
                                resources.shadowTarget.texture.id != 0;
    }
    if (!resources.surfaceReady) {
        TraceLog(LOG_WARNING, "WORLD: realtime lighting unavailable; using legacy rendering");
    } else if (!resources.shadowReady && resources.qualityProfile.shadowMapSize > 0) {
        TraceLog(LOG_WARNING, "WORLD: shadow map unavailable; using unshadowed lighting");
    }
    return resources.surfaceReady;
}

bool WorldRendererSetQuality(GraphicsQuality quality)
{
    if (quality == resources.quality && resources.surfaceReady) return true;
    GraphicsQuality previous = resources.quality;
    if (WorldRendererInit(quality)) return true;
    (void)WorldRendererInit(previous);
    return false;
}

GraphicsQuality WorldRendererQuality(void) { return resources.quality; }

void WorldRendererSetDebugMode(RenderDebugMode mode)
{
    worldRendererDebugMode = (mode >= 0 && mode < RENDER_DEBUG_MODE_COUNT)
        ? mode : RENDER_DEBUG_MODE_FINAL;
}

RenderDebugMode WorldRendererDebugMode(void)
{
    return worldRendererDebugMode;
}

int WorldRendererCloudLayerCount(void)
{
    return CloudFieldLayerCount(&resources.state);
}

int WorldRendererShadowChunkRadius(void)
{
    return resources.qualityProfile.shadowChunkRadius;
}

static bool ShadowSphereVisibleForBasis(Vector3 target, Vector3 right,
                                        Vector3 up, Vector3 center,
                                        float radius, float halfSpan)
{
    if (!isfinite(radius) || radius < 0.0f) return false;
    Vector3 offset = Vector3Subtract(center, target);
    return fabsf(Vector3DotProduct(offset, right)) <= halfSpan + radius &&
           fabsf(Vector3DotProduct(offset, up)) <= halfSpan + radius;
}

bool WorldRendererShadowSphereVisible(Vector3 center, float radius)
{
    if (!resources.shadowPassActive) return false;
    float depth = resources.shadowDistance + Vector3DotProduct(resources.shadowForward,
        Vector3Subtract(center, resources.shadowTargetPosition));
    if (depth < -radius || depth > resources.shadowDepth+radius) return false;
    return ShadowSphereVisibleForBasis(
        resources.shadowTargetPosition, resources.shadowRight,
        resources.shadowUp, center, radius, resources.shadowHalfSpan);
}

bool WorldRendererIsReady(void) { return resources.surfaceReady; }
bool WorldRendererShadowsReady(void) { return resources.shadowReady; }

uint64_t WorldRendererTextureBytes(void)
{
    uint64_t atlasBytes = (uint64_t)(ATLAS_CELL_SIZE*ATLAS_COLUMNS) *
                          (uint64_t)(ATLAS_CELL_SIZE*ATLAS_ROWS_FOR(TEX_COUNT)) * 4u;
    uint64_t total = 0;
    if (resources.materialAtlas.id != 0) total += atlasBytes;
    if (resources.normalAtlas.id != 0) total += atlasBytes;
    if (resources.opaqueScene.depth.id) {
        total += (uint64_t)resources.opaqueScene.depth.width *
                 (uint64_t)resources.opaqueScene.depth.height * 8u;
    }
    if (resources.shadowReady) {
        uint64_t pixels = (uint64_t)resources.shadowMapSize *
                          (uint64_t)resources.shadowMapSize;
        total += pixels*8u;
        if (resources.landscape.target.id) total += pixels*8u;
    }
    return total;
}

static Vector3 ColorVector(Color color)
{
    return (Vector3){ color.r/255.0f, color.g/255.0f, color.b/255.0f };
}

static ShadowCameraBasis ShadowCameraBasisForDirection(Vector3 lightDirection)
{
    Vector3 upHint = fabsf(lightDirection.y) > 0.96f ?
                         (Vector3){ 0.0f, 0.0f, 1.0f } :
                         (Vector3){ 0.0f, 1.0f, 0.0f };
    ShadowCameraBasis basis = {
        .forward = Vector3Negate(lightDirection),
    };
    basis.right = Vector3Normalize(
        Vector3CrossProduct(basis.forward, upHint));
    basis.up = Vector3Normalize(
        Vector3CrossProduct(basis.right, basis.forward));
    return basis;
}

static Vector3 LightSpaceShadowTarget(Vector3 cameraPosition,
                                      ShadowCameraBasis basis,
                                      float texelSize)
{
    double lightX = Vector3DotProduct(cameraPosition, basis.right);
    double lightY = Vector3DotProduct(cameraPosition, basis.up);
    double snappedX = round(lightX/texelSize)*texelSize;
    double snappedY = round(lightY/texelSize)*texelSize;
    Vector3 target = cameraPosition;
    target = Vector3Add(target, Vector3Scale(
        basis.right, (float)(snappedX - lightX)));
    target = Vector3Add(target, Vector3Scale(
        basis.up, (float)(snappedY - lightY)));
    return target;
}

static void BindAir(Shader shader, const WorldLightingState *state)
{
    const float air[3] = {state->seaRadius, state->cameraPosition.y-HOME_SEA_LEVEL,
                          state->weatherExtinction};
    SetShaderValue(shader, GetShaderLocation(shader, "airShell"), air, SHADER_UNIFORM_VEC3);
}

bool WorldRendererDrawSky(const Camera3D *camera, const WorldLightingState *state,
                          Color zenith)
{
    Shader shader = resources.airShader;
    if (!state || !camera || state->seaRadius <= 0 || !shader.id ||
        shader.id == rlGetShaderIdDefault() || camera->projection != CAMERA_PERSPECTIVE)
        return false;
    Vector2 viewport = { (float)GetRenderWidth(), (float)GetRenderHeight() };
    if (viewport.x < 1 || viewport.y < 1) return false;
    float scale = tanf(camera->fovy * DEG2RAD * .5f);
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera->target, camera->position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera->up));
    Vector3 up = Vector3Scale(Vector3CrossProduct(right, forward), scale);
    right = Vector3Scale(right, scale*viewport.x/viewport.y);
    Vector3 top = ColorVector(zenith), fog = ColorVector(state->fogColor);
    BindAir(shader, state);
    SetShaderValue(shader, GetShaderLocation(shader, "viewport"), &viewport, SHADER_UNIFORM_VEC2);
    SetShaderValue(shader, GetShaderLocation(shader, "viewForward"), &forward, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "viewRight"), &right, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "viewUp"), &up, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "sunDirection"),
                   &state->sunDirection, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "skyColor"), &top, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "fogColor"), &fog, SHADER_UNIFORM_VEC3);
    BeginShaderMode(shader);
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), WHITE);
    EndShaderMode();
    return true;
}

static void SetCommonUniforms(Shader shader, Vector3 mapOffset)
{
    WorldLightingState *state = &resources.state;
    int planet = rlGetMatrixProjection().m10 == -.5f;
    SetShaderValue(shader, GetShaderLocation(shader, "planetDepth"), &planet, SHADER_UNIFORM_INT);
    BindAir(shader, state);
    BindCloudField(shader, state);
    SetShaderValue(shader, GetShaderLocation(shader, "mapOffset"),
                   &mapOffset, SHADER_UNIFORM_VEC3);
    Vector3 sunColor = ColorVector(state->sunColor);
    Vector3 ambient = ColorVector(state->ambientColor);
    Vector3 fog = ColorVector(state->fogColor);
    float farStrength = resources.landscape.generation && state->shadowsEnabled ?
        fminf(.94f,1.42f*state->shadowStrength)*
        Clamp((55000.0f-state->cameraPosition.y)/22000.0f,0,1) : 0;
    int shadowEnabled = resources.shadowReady && state->shadowsEnabled ? 1 : 0;
    int shadowMapSize = resources.shadowMapSize > 0 ? resources.shadowMapSize : 1;
    Vector2 shadowTexel = { 1.0f/(float)shadowMapSize,
                            1.0f/(float)shadowMapSize };
    SetShaderValue(shader, GetShaderLocation(shader, "sunDirection"),
                   &state->sunDirection, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "sunColor"),
                   &sunColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "ambientColor"),
                   &ambient, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "fogColor"),
                   &fog, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "cameraPosition"),
                   &state->cameraPosition, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "directStrength"),
                   &state->directStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "ambientStrength"),
                   &state->ambientStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowStrength"),
                   &state->shadowStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "fogDensity"),
                   &state->fogDensity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "fogStart"),
                   &state->fogStart, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "underwaterAmount"),
                   &state->underwaterAmount, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "underwaterDepth"),
                   &state->underwaterDepth, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "causticStrength"),
                   &state->causticStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "wetness"),
                   &state->wetness, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "exposure"),
                   &state->exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "saturation"),
                   &state->saturation, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "warmth"),
                   &state->warmth, SHADER_UNIFORM_FLOAT);
    BindNatureMotion(shader, state);
    SetShaderValue(shader, GetShaderLocation(shader, "waveStrength"),
                   &state->waveStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, GetShaderLocation(shader, "sceneTime"),
                   &state->time, SHADER_UNIFORM_FLOAT);
    Vector3 scale = {shadowTexel.x, LANDSCAPE_SPAN*shadowTexel.x, farStrength};
    SetShaderValue(shader, GetShaderLocation(shader, "landscapeScale"), &scale, SHADER_UNIFORM_VEC3);
    SetShaderValueMatrix(shader, GetShaderLocation(shader, "landscapeMatrix"),
                         resources.landscape.receiver);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowEnabled"),
                   &shadowEnabled, SHADER_UNIFORM_INT);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowTexelSize"),
                   &shadowTexel, SHADER_UNIFORM_VEC2);
    SetShaderValueMatrix(shader, GetShaderLocation(shader, "lightMatrix"),
                         resources.lightMatrix);
    int debugMode = (int)worldRendererDebugMode;
    SetShaderValue(shader, GetShaderLocation(shader, "debugMode"),
                   &debugMode, SHADER_UNIFORM_INT);
}

void WorldRendererPrepare(const WorldLightingState *state, Vector3 mapOffset)
{
    if (!state) return;
    resources.state = WorldLightingStateSanitize(*state);
    resources.state.cameraPosition = Vector3Subtract(resources.state.cameraPosition, mapOffset);
    if (resources.surfaceReady) SetCommonUniforms(resources.surfaceShader, mapOffset);
    if (resources.surfaceReady && resources.monumentShader.id)
        SetCommonUniforms(resources.monumentShader, mapOffset);
    if (resources.waterReady) SetCommonUniforms(resources.waterShader, mapOffset);
}

static Material PrepareWorldMaterial(Material material, Shader shader,
                                     bool transparent)
{
    material.shader = shader;
    material.maps[MATERIAL_MAP_METALNESS].texture = resources.materialAtlas;
    material.maps[MATERIAL_MAP_OCCLUSION].texture = resources.landscape.target.texture;
    if (transparent && resources.opaqueScene.depth.id) {
        material.maps[MATERIAL_MAP_NORMAL].texture = resources.opaqueScene.depth;
        material.maps[MATERIAL_MAP_ROUGHNESS].texture = resources.opaqueScene.texture;
    } else if (!transparent) {
        material.maps[MATERIAL_MAP_NORMAL].texture = resources.normalAtlas;
        if (resources.shadowReady) {
            material.maps[MATERIAL_MAP_ROUGHNESS].texture =
                resources.shadowTarget.texture;
        }
    }
    return material;
}

/* A section has one unindexed VAO and one atlas. Keep the shader and
 * material maps bound between sections, without reordering transparent draws
 * or changing the per-section matrix multiplication order used by raylib. */
static struct {
    bool active;
    unsigned shader, atlas;
    unsigned maps[MATERIAL_MAP_OCCLUSION+1];
    Matrix view, projection, parent;
} surfaceBatch;

static void ReleaseSurfaceBindings(void)
{
    if (!surfaceBatch.shader) return;
    rlDisableVertexArray();
    for (int i = 0; i <= MATERIAL_MAP_OCCLUSION; i++) {
        if (!surfaceBatch.maps[i]) continue;
        rlActiveTextureSlot(i);
        rlDisableTexture();
        surfaceBatch.maps[i] = 0;
    }
    rlActiveTextureSlot(0);
    rlDisableShader();
    surfaceBatch.shader = 0;
}

WorldShaderSources WorldRendererBuiltinSources(void)
{
    return (WorldShaderSources){worldFragmentShader, waterFragmentShader};
}

bool WorldRendererShaderPreviewActive(void) { return resources.builtin.surface.id != 0; }
unsigned WorldRendererShaderRevision(void) { return resources.shaderRevision; }

// The same uniforms are uploaded to each program every frame. Compare active
// bindings by name and type, since a successful relink can reorder locations.
static bool CompatibleProgram(Shader original, Shader candidate)
{
    if (!candidate.id || candidate.id == rlGetShaderIdDefault() || !candidate.locs) return false;
    typedef void (*ProgramInfo)(unsigned, unsigned, int *);
    typedef void (*UniformInfo)(unsigned, unsigned, int, int *, int *, unsigned *, char *);
    typedef void (*UniformIndices)(unsigned, int, const char *const *, unsigned *);
    typedef int (*OutputLocation)(unsigned, const char *);
    ProgramInfo info = (ProgramInfo)rlGetProcAddress("glGetProgramiv");
    UniformInfo uniform = (UniformInfo)rlGetProcAddress("glGetActiveUniform");
    UniformIndices indices = (UniformIndices)rlGetProcAddress("glGetUniformIndices");
    OutputLocation output = (OutputLocation)rlGetProcAddress("glGetFragDataLocation");
    if (!info || !uniform || !indices || !output || output(candidate.id, "finalColor") != 0)
        return false;
    int count = 0, expected = 0;
    const unsigned activeUniforms = 0x8B86; // GL_ACTIVE_UNIFORMS
    info(original.id, activeUniforms, &expected);
    info(candidate.id, activeUniforms, &count);
    if (count != expected || count <= 0) return false;
    for (int i = 0; i < count; i++) {
        char name[128], check[128];
        int size, actualSize;
        unsigned type, actualType, index = ~0u;
        uniform(original.id, i, sizeof(name), NULL, &size, &type, name);
        const char *key = name;
        indices(candidate.id, 1, &key, &index);
        if (index >= (unsigned)count || GetShaderLocation(candidate, name) < 0) return false;
        uniform(candidate.id, index, sizeof(check), NULL, &actualSize, &actualType, check);
        if (actualSize != size || actualType != type || strcmp(name, check)) return false;
    }
    for (int i = SHADER_LOC_VERTEX_POSITION; i <= SHADER_LOC_VERTEX_COLOR; i++) {
        if (original.locs[i] != candidate.locs[i]) return false;
    }
    return true;
}

const char *WorldRendererSetShaderPreview(const WorldShaderSources *preview)
{
    if (!resources.surfaceReady || !resources.waterReady || !resources.monumentShader.id ||
        resources.monumentShader.id == rlGetShaderIdDefault() || surfaceBatch.active ||
        resources.shadowPassActive || resources.landscapePass) return "shader_unavailable";
    if (!preview) {
        if (WorldRendererShaderPreviewActive()) {
            UnloadPrograms(CurrentPrograms());
            UsePrograms(resources.builtin);
            resources.builtin = (SurfacePrograms){0};
        }
        return NULL;
    }
    const char version[] = "#version 330\n";
    if (!preview->world || !preview->water ||
        strncmp(preview->world, version, sizeof(version) - 1) ||
        strncmp(preview->water, version, sizeof(version) - 1)) return "shader_version";

    SurfacePrograms builtin = WorldRendererShaderPreviewActive() ? resources.builtin : CurrentPrograms();
    SurfacePrograms next = {0};
    const char *error = "shader_world";
    next.surface = LoadProgram(worldVertexShader, preview->world, true);
    if (!CompatibleProgram(builtin.surface, next.surface)) goto reject;
    error = "shader_monument";
    next.monument = LoadMonumentProgram(preview->world, true);
    if (!CompatibleProgram(builtin.monument, next.monument)) goto reject;
    error = "shader_water";
    next.water = LoadProgram(worldVertexShader, preview->water, true);
    if (!CompatibleProgram(builtin.water, next.water)) goto reject;

    if (WorldRendererShaderPreviewActive()) UnloadPrograms(CurrentPrograms());
    resources.builtin = builtin;
    UsePrograms(next);
    resources.shaderRevision++;
    return NULL;
reject:
    UnloadPrograms(next);
    return error;
}

void WorldRendererSetLodCoverage(bool shadow, float exactFraction, int pass)
{
    Shader shader = shadow ? resources.shadowShader : resources.surfaceShader;
    if (!shader.id) return;
    ReleaseSurfaceBindings();
    Vector2 coverage = { exactFraction, (float)pass };
    SetShaderValue(shader, GetShaderLocation(shader, "lodCoverage"), &coverage, SHADER_UNIFORM_VEC2);
}

void WorldRendererBeginSurfaceBatch(void)
{
    if (!resources.surfaceReady || rlIsStereoRenderEnabled()) return;
    surfaceBatch.active = true;
    surfaceBatch.view = rlGetMatrixModelview();
    surfaceBatch.projection = rlGetMatrixProjection();
    surfaceBatch.parent = rlGetMatrixTransform();
}

void WorldRendererEndSurfaceBatch(void)
{
    ReleaseSurfaceBindings();
    surfaceBatch.active = false;
}

static bool BatchEligible(const Model *model)
{
    if (model->meshCount != 1 || !model->meshes || !model->meshes->vaoId ||
        model->meshes->indices || model->boneMatrices || model->materialCount != 1 ||
        !model->materials || !model->materials->maps ||
        (model->meshMaterial && *model->meshMaterial != 0)) return false;
    const MaterialMap *diffuse = &model->materials->maps[MATERIAL_MAP_DIFFUSE];
    return diffuse->texture.id && ColorIsEqual(diffuse->color, WHITE);
}

#ifdef WORLD_RENDERER_TESTING
bool WorldRendererTestBatchEligible(const Model *model) { return BatchEligible(model); }
#endif

static bool DrawSurfaceSection(const Model *model, Matrix transform, Shader shader,
                               bool transparent, bool shadow)
{
    if (!BatchEligible(model)) return false;
    unsigned atlas = model->materials->maps[MATERIAL_MAP_DIFFUSE].texture.id;
    if (surfaceBatch.shader != shader.id || surfaceBatch.atlas != atlas) {
        ReleaseSurfaceBindings();
        surfaceBatch.shader = shader.id;
        surfaceBatch.atlas = atlas;
        rlEnableShader(shader.id);
        const float white[] = {1, 1, 1, 1};
        rlSetUniform(shader.locs[SHADER_LOC_COLOR_DIFFUSE], white, SHADER_UNIFORM_VEC4, 1);
        surfaceBatch.maps[0] = atlas;
        if (!shadow) {
            surfaceBatch.maps[1] = resources.materialAtlas.id;
            surfaceBatch.maps[MATERIAL_MAP_OCCLUSION] = resources.landscape.target.texture.id;
            surfaceBatch.maps[2] = transparent ? resources.opaqueScene.depth.id : resources.normalAtlas.id;
            if (transparent) surfaceBatch.maps[3] = resources.opaqueScene.texture.id;
            else if (resources.shadowReady) surfaceBatch.maps[3] = resources.shadowTarget.texture.id;
        }
        for (int i = 0; i <= MATERIAL_MAP_OCCLUSION; i++) {
            if (!surfaceBatch.maps[i]) continue;
            rlActiveTextureSlot(i);
            rlEnableTexture(surfaceBatch.maps[i]);
            rlSetUniform(shader.locs[SHADER_LOC_MAP_DIFFUSE + i], &i, SHADER_UNIFORM_INT, 1);
        }
    }
    if (!rlEnableVertexArray(model->meshes->vaoId)) return false;
    Matrix local = MatrixMultiply(transform, surfaceBatch.parent);
    if (!shadow) rlSetUniformMatrix(shader.locs[SHADER_LOC_MATRIX_MODEL], local);
    Matrix mvp = MatrixMultiply(MatrixMultiply(local, surfaceBatch.view), surfaceBatch.projection);
    rlSetUniformMatrix(shader.locs[SHADER_LOC_MATRIX_MVP], mvp);
    rlDrawVertexArray(0, model->meshes->vertexCount);
    return true;
}

static void DrawShadedMeshes(const Model *model, Matrix transform, Shader shader,
                             bool transparent, bool shadow)
{
    if (surfaceBatch.active) {
        if (DrawSurfaceSection(model, transform, shader, transparent, shadow)) return;
        ReleaseSurfaceBindings();
    }
    if (!model->meshes) return;
    for (int i = 0; i < model->meshCount; i++) {
        int slot = model->meshMaterial ? model->meshMaterial[i] : 0;
        if (slot < 0 || slot >= model->materialCount) continue;
        Material material = model->materials[slot];
        if (!material.maps) continue;
        /* raylib 6 allocates and reads 12 maps per material. Shader-specific
           textures belong to this draw, not to the caller's shared model. */
        MaterialMap maps[12];
        if (shadow) material.shader = shader;
        else {
            memcpy(maps, material.maps, sizeof(maps));
            material.maps = maps;
            material = PrepareWorldMaterial(material, shader, transparent);
        }
        if (model->boneMatrices && shader.locs &&
            shader.locs[SHADER_LOC_MATRIX_BONETRANSFORMS] >= 0) {
            rlEnableShader(shader.id);
            rlSetUniformMatrices(shader.locs[SHADER_LOC_MATRIX_BONETRANSFORMS],
                                 model->boneMatrices, model->skeleton.boneCount);
        }
        DrawMesh(model->meshes[i], material, transform);
    }
}

void WorldRendererDrawModel(const Model *model, Vector3 translation,
                            Color fallbackTint,
                            bool transparent)
{
    if (!model || model->materialCount <= 0 || !model->materials) return;
    Shader shader = transparent && resources.waterReady ? resources.waterShader :
                    resources.surfaceShader;
    if (!resources.surfaceReady || shader.id == 0) {
        DrawModel(*model, translation, 1.0f, fallbackTint);
        return;
    }
    Matrix transform = MatrixMultiply(
        model->transform,
        MatrixTranslate(translation.x, translation.y, translation.z));
    if (transparent) rlDisableBackfaceCulling();
    DrawShadedMeshes(model, transform, shader, transparent, false);
    if (transparent) rlEnableBackfaceCulling();
}

static void DrawModelTransformed(const Model *model, Matrix transform,
                                 Color fallbackTint, bool transparent,
                                 bool twoSided)
{
    if (!model || model->materialCount <= 0 || !model->materials) return;
    Shader shader = transparent && resources.waterReady ? resources.waterShader :
                    resources.surfaceShader;
    Model drawModel = *model;
    drawModel.transform = transform;
    bool disableCulling = twoSided;
    if (!resources.surfaceReady || shader.id == 0) {
        if (disableCulling) rlDisableBackfaceCulling();
        DrawModel(drawModel, Vector3Zero(), 1.0f, fallbackTint);
        if (disableCulling) rlEnableBackfaceCulling();
        return;
    }
    if (disableCulling) rlDisableBackfaceCulling();
    DrawShadedMeshes(model, transform, shader, transparent, false);
    if (disableCulling) rlEnableBackfaceCulling();
}

void WorldRendererDrawMonument(const Model *model, Matrix transform, Color tint)
{
    if (resources.surfaceReady && resources.monumentShader.id) {
        DrawShadedMeshes(model,transform,resources.monumentShader,false,false);
    } else DrawModelTransformed(model,transform,tint,false,false);
}

void WorldRendererDrawModelTransformed(const Model *model, Matrix transform,
                                       Color fallbackTint, bool transparent)
{
    DrawModelTransformed(model, transform, fallbackTint, transparent, transparent);
}

// Only the outer shell is visible from above. Drawing the back of the
// planet into the same resolved water pass can overwrite the nearer ocean.
void WorldRendererDrawOcean(const Model *model, Matrix transform, Color tint)
{
    DrawModelTransformed(model, transform, tint, true, false);
}

void WorldRendererDrawModelTransformedTwoSided(
    const Model *model, Matrix transform, Color fallbackTint)
{
    DrawModelTransformed(model, transform, fallbackTint, false, true);
}

// Water needs colour and depth before transparent draws. Once the water pass
// finishes, clouds can reuse the same attachment to resolve depth alone.
// UnloadRenderTexture releases the colour texture, depth attachment and FBO.
static Texture2D CaptureOpaqueScene(bool includeColor)
{
    RenderTexture2D *target = &resources.opaqueScene;
    int width = GetRenderWidth(), height = GetRenderHeight();
    if (width <= 0 || height <= 0 || rlGetActiveFramebuffer() != 0) return (Texture2D){0};
    if (target->depth.width != width || target->depth.height != height) {
        if (target->id) UnloadRenderTexture(*target);
        *target = (RenderTexture2D){ .id = rlLoadFramebuffer(),
            .depth = { .width = width, .height = height, .mipmaps = 1 },
            .texture = { .width = width, .height = height, .mipmaps = 1,
                         .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 } };
        if (target->id) {
            target->depth.id = rlLoadTextureDepth(width, height, false);
            rlFramebufferAttach(target->id, target->depth.id, RL_ATTACHMENT_DEPTH,
                                RL_ATTACHMENT_TEXTURE2D, 0);
            target->texture.id = rlLoadTexture(NULL, width, height, target->texture.format, 1);
            rlFramebufferAttach(target->id, target->texture.id, RL_ATTACHMENT_COLOR_CHANNEL0,
                                RL_ATTACHMENT_TEXTURE2D, 0);
            if (!target->depth.id || !target->texture.id || !rlFramebufferComplete(target->id)) {
                UnloadRenderTexture(*target);
                *target = (RenderTexture2D){0};
            } else {
                SetTextureFilter(target->texture, TEXTURE_FILTER_BILINEAR);
                SetTextureWrap(target->texture, TEXTURE_WRAP_CLAMP);
            }
        }
    }
    if (!target->id) return (Texture2D){0};
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, target->id);
    const int opaqueMask = 0x00000100 | (includeColor ? 0x00004000 : 0); // depth, optional colour
    rlBlitFramebuffer(0, 0, width, height, 0, 0, width, height, opaqueMask);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, 0);
    return target->depth;
}

Texture2D WorldRendererResolveCloudDepth(void)
{
    // Ships and entities draw after water. Flush their actual geometry before
    // clipping cloud rays so fog attenuates only the path in front of them.
    rlDrawRenderBatchActive();
    return CaptureOpaqueScene(false);
}

static void CaptureWaterBackground(void)
{
    if (!CaptureOpaqueScene(true).id) return;
    Matrix projection = rlGetMatrixProjection();
    Vector2 depth = { projection.m10, projection.m14 };
    Shader shader = resources.waterShader;
    SetShaderValueMatrix(shader, GetShaderLocation(shader, "waterViewProjection"),
                         MatrixMultiply(rlGetMatrixModelview(), projection));
    SetShaderValue(shader, GetShaderLocation(shader, "depthProjection"),
                   &depth, SHADER_UNIFORM_VEC2);
}

void WorldRendererBeginPlanetDepth(void)
{
    rlSetMatrixProjection(WorldPlanetProjection(rlGetMatrixProjection()));
}

void WorldRendererBeginWaterPass(void)
{
    rlDrawRenderBatchActive();
    if (resources.waterReady) CaptureWaterBackground();
    rlEnableDepthTest();
    rlDisableDepthMask();
}

void WorldRendererEndWaterPass(void)
{
    rlDrawRenderBatchActive();
    if (resources.waterReady) {
        Shader shader = resources.waterShader;
        Vector2 disabled = { 0 };
        SetShaderValue(shader, GetShaderLocation(shader, "depthProjection"),
                       &disabled, SHADER_UNIFORM_VEC2);
    }
    rlEnableDepthMask();
}

static Matrix BeginShadowPass(Vector3 focus, const WorldLightingState *state, bool wide)
{
    resources.state = WorldLightingStateSanitize(*state);
    Vector3 light = resources.state.sunDirection;
    ShadowCameraBasis basis = ShadowCameraBasisForDirection(light);
    float span = wide ? LANDSCAPE_SPAN : WORLD_SHADOW_SPAN;
    float distance = wide ? LANDSCAPE_DISTANCE : WORLD_SHADOW_DISTANCE;
    float depth = wide ? LANDSCAPE_DISTANCE*2 : 4000;
    Vector3 target = LightSpaceShadowTarget(focus, basis, span/resources.shadowMapSize);
    Camera3D lightCamera = {
        .position = Vector3Add(target,Vector3Scale(light,distance)),
        .target = target, .up = basis.up, .fovy = span, .projection = CAMERA_ORTHOGRAPHIC
    };
    resources.shadowTargetPosition = target;
    resources.shadowRight = basis.right;
    resources.shadowUp = basis.up;
    resources.shadowForward = basis.forward;
    resources.shadowHalfSpan = .5f*span;
    resources.shadowDistance = distance;
    resources.shadowDepth = depth;
    Matrix projection = MatrixOrtho(-span*.5,span*.5,-span*.5,span*.5,.05,depth);
    BindNatureMotion(resources.shadowShader, &resources.state);
    BeginTextureMode(wide ? resources.landscape.target : resources.shadowTarget);
    ClearBackground(WHITE);
    BeginMode3D(lightCamera);
    // BeginMode3D borrows the eye's clip planes. The light must use the
    // same depth interval for rasterisation and receiver comparisons.
    rlSetMatrixProjection(projection);
    resources.shadowPassActive = true;
    resources.landscapePass = wide;
    return MatrixMultiply(GetCameraMatrix(lightCamera),projection);
}

// Keep the shadow fixed to the planet even when the local map origin
// changes. Subtract the planet origins before rotating into the old frame.
static Matrix LandscapeToCachedFrame(Matrix current, Matrix cached)
{
    current.m12 -= cached.m12;
    current.m13 -= cached.m13;
    current.m14 -= cached.m14;
    cached.m12 = cached.m13 = cached.m14 = 0;
    return MatrixMultiply(current,MatrixTranspose(cached));
}

static LandscapeAction LandscapeRefresh(LandscapeShadow *map, uint64_t generation, Matrix frame,
                                        Vector3 light, bool pending, bool built, unsigned interval)
{
    Matrix local = LandscapeToCachedFrame(frame,map->frame);
    map->receiver = MatrixMultiply(local,map->projection);
    Vector3 movement = {local.m12,local.m13,local.m14};
    local.m12 = local.m13 = local.m14 = 0;
    float sunShift = Vector3DistanceSqr(Vector3Transform(light,local),map->sun);
    map->age++;
    map->dirty |= built || (map->pending && !pending);
    if (generation != map->generation || Vector3LengthSqr(movement) > 2048*2048 ||
        sunShift > .02f*.02f) return LANDSCAPE_DRAW;
    // Refresh in groups during streaming. Reuse a settled map indefinitely
    // when both the clock and the observer are stationary.
    if (map->dirty || sunShift > .0015f*.0015f || Vector3LengthSqr(movement) > 512*512)
        return map->age >= interval ? LANDSCAPE_DRAW : LANDSCAPE_DEFER;
    return LANDSCAPE_SKIP;
}

bool WorldRendererLandscapePass(void)
{
    return resources.landscapePass;
}

LandscapeAction WorldRendererBeginLandscapeShadow(const Camera3D *camera,
                                      const WorldLightingState *state,
                                      uint64_t generation, Matrix frame,
                                      bool pending, bool built)
{
    LandscapeShadow *map = &resources.landscape;
    if (!generation || !camera || !state || !resources.shadowReady ||
        !state->shadowsEnabled || state->shadowStrength <= .001f ||
        state->seaRadius <= 0 || camera->position.y >= 55000) {
        map->generation = 0;
        return LANDSCAPE_SKIP;
    }
    unsigned interval = resources.quality == GRAPHICS_QUALITY_HIGH ? 12 : 20;
    LandscapeAction action = LandscapeRefresh(map, generation, frame, state->sunDirection,
                                              pending, built, interval);
    if (action != LANDSCAPE_DRAW) return action;
    if (!map->target.id) {
        int size = resources.shadowMapSize;
        map->target = LoadRenderTexture(size,size);
        if (!map->target.id || !map->target.texture.id) {
            if (map->target.id) UnloadRenderTexture(map->target);
            *map = (LandscapeShadow){0};
            return LANDSCAPE_SKIP;
        }
    }
    Vector3 eye = camera->position;
    Matrix shadow = BeginShadowPass((Vector3){eye.x, HOME_SEA_LEVEL, eye.z}, state, true);
    map->projection = MatrixMultiply(MatrixTranslate(eye.x,0,eye.z),shadow);
    map->receiver = map->projection;
    map->frame = frame;
    map->sun = resources.state.sunDirection;
    map->generation = generation;
    map->age = 0;
    map->pending = pending;
    map->dirty = false;
    return LANDSCAPE_DRAW;
}

bool WorldRendererBeginShadow(const Camera3D *camera,
                              const WorldLightingState *state)
{
    resources.frame++;
    if (!camera || !state || !resources.shadowReady ||
        !state->shadowsEnabled || state->shadowStrength <= 0.001f ||
        resources.qualityProfile.shadowUpdateInterval <= 0 ||
        (resources.frame > 1 &&
         (resources.frame - 1) % resources.qualityProfile.shadowUpdateInterval != 0))
        return false;
    resources.lightMatrix = BeginShadowPass(camera->position,state,false);
    return true;
}

#ifdef WORLD_RENDERER_TESTING
Matrix WorldRendererTestLandscapeFrame(Matrix current, Matrix cached)
{
    return LandscapeToCachedFrame(current,cached);
}

LandscapeAction WorldRendererTestLandscapeRefresh(Matrix current, Vector3 light, unsigned age,
                                      bool pending, bool built)
{
    LandscapeShadow map = {.frame=MatrixIdentity(),.generation=1,.sun={0,1,0},
                           .age=age, .pending=true};
    return LandscapeRefresh(&map,1,current,light,pending,built,20);
}

bool WorldRendererTestShadowSphereVisible(Vector3 target,
                                          Vector3 lightDirection,
                                          Vector3 center, float radius)
{
    lightDirection = Vector3Normalize(lightDirection);
    Vector3 cameraUp = fabsf(lightDirection.y) > 0.96f ?
                           (Vector3){ 0.0f, 0.0f, 1.0f } :
                           (Vector3){ 0.0f, 1.0f, 0.0f };
    Vector3 forward = Vector3Negate(lightDirection);
    Vector3 right = Vector3Normalize(
        Vector3CrossProduct(forward, cameraUp));
    Vector3 up = Vector3Normalize(Vector3CrossProduct(right, forward));
    return ShadowSphereVisibleForBasis(target, right, up, center, radius, WORLD_SHADOW_SPAN*.5f);
}

Vector3 WorldRendererTestLightSpaceShadowTarget(Vector3 cameraPosition,
                                                Vector3 lightDirection,
                                                int shadowMapSize)
{
    if (shadowMapSize <= 0) return cameraPosition;
    lightDirection = Vector3Normalize(lightDirection);
    ShadowCameraBasis basis = ShadowCameraBasisForDirection(lightDirection);
    return LightSpaceShadowTarget(
        cameraPosition, basis, WORLD_SHADOW_SPAN/(float)shadowMapSize);
}
#endif

void WorldRendererDrawShadowModel(const Model *model, Vector3 translation)
{
    if (!resources.shadowPassActive || !model || model->materialCount <= 0 ||
        !model->materials) return;
    Matrix transform = MatrixMultiply(
        model->transform,
        MatrixTranslate(translation.x, translation.y, translation.z));
    DrawShadedMeshes(model, transform, resources.shadowShader, false, true);
}

static void DrawShadowModelTransformed(const Model *model, Matrix transform,
                                       bool twoSided)
{
    if (!resources.shadowPassActive || !model || model->materialCount <= 0 ||
        !model->materials) return;
    if (twoSided) rlDisableBackfaceCulling();
    DrawShadedMeshes(model, transform, resources.shadowShader, false, true);
    if (twoSided) rlEnableBackfaceCulling();
}

void WorldRendererDrawShadowModelTransformed(const Model *model,
                                             Matrix transform)
{
    DrawShadowModelTransformed(model, transform, false);
}

void WorldRendererDrawShadowModelTransformedTwoSided(const Model *model,
                                                     Matrix transform)
{
    DrawShadowModelTransformed(model, transform, true);
}

void WorldRendererEndShadow(void)
{
    if (!resources.shadowPassActive) return;
    EndMode3D();
    EndTextureMode();
    resources.shadowPassActive = false;
    resources.landscapePass = false;
}
