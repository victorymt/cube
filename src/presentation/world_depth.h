#ifndef VOXELCRAFT_WORLD_DEPTH_H
#define VOXELCRAFT_WORLD_DEPTH_H

#include "raylib.h"

// Keep perspective depth (near = 1/8 m) in the first three quarters of
// the buffer. Ordinary nearby models and microvoxels share that projection.
// Reserve the last quarter for terrain, water and clouds beyond 512 m.
// BeginMode3D/EndMode3D own the matrix stack so other views are unaffected.
static inline Matrix WorldPlanetProjection(Matrix projection)
{
    projection.m10 = -0.5f;
    projection.m14 = -0.1875f;
    return projection;
}

// At the join, window depth = 0.75 - 0.09375 / 512. Twelve octaves
// cover distances up to 2097152 m. The unmodified projection has z/w
// near one at this distance. Encode before rasterization for early Z.
#define WORLD_DEPTH_VERTEX_GLSL \
    "    if (gl_Position.w > 512.0 && gl_Position.z < 0.75*gl_Position.w) {\n" \
    "        float t = log2(gl_Position.w/512.0)/12.0;\n" \
    "        gl_Position.z = mix(0.4996337890625, 1.0, t)*gl_Position.w;\n" \
    "    }\n"

#define WORLD_DEPTH_DECODE_GLSL \
    "float viewDepth(float z, vec2 proj) {\n" \
    "    const float split = 0.74981689453125;\n" \
    "    if (proj.x == -0.5 && z >= split)\n" \
    "        return 512.0*exp2(12.0*(z-split)/(1.0-split));\n" \
    "    return -proj.y/max(1.0 - 2.0*z - proj.x, 0.000001);\n" \
    "}\n"

#endif
