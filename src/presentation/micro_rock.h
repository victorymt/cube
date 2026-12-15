#ifndef VOXELCRAFT_MICRO_ROCK_H
#define VOXELCRAFT_MICRO_ROCK_H

#include "core/rock_experiment.h"
#include "raylib.h"
#include <stdint.h>

/* V9.0 debug experiment. Local positions are in [0,1]^3, +Y up, crack along Z.
 * Index x + n*(y + n*z). Material 0 is air. */
typedef struct MicroRock {
    int n;
    uint8_t cells[32*32*32];
    Color palette[8];
} MicroRock;

bool MicroRockConfigure(RockExperiment config);
Mesh MicroRockLoad(int n);
bool MicroRockUpload(Mesh *mesh);
static inline bool MicroRockFar(bool far, float distanceSquared, float size)
{
    if (distanceSquared > 25*size*size) return true;
    if (distanceSquared < 16*size*size) return false;
    return far;
}
void MicroRockShutdown(void);

bool MicroRockGenerate(MicroRock *rock, int n);
/* CPU mesh arrays, triangle soup, position, normal, RGBA only. */
Mesh MicroRockOriginal(void);
Mesh MicroRockExtract(const MicroRock *rock);
/* The caller owns packed bytes (RL_FREE) and unpacked indexed meshes. */
int MicroRockPack(const MicroRock *rock, unsigned char **output);
Mesh MicroRockUnpack(const unsigned char *data, int size, int n);

/* One resource per active experiment. Camera and minimum corner use world
 * coordinates. size is the cube edge length. */
bool MicroDdaInit(const MicroRock *rock);
void MicroDdaDraw(Vector3 minimum, float size, Vector3 camera, MicroView view);
void MicroDdaShutdown(void);

#endif
