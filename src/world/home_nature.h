#ifndef VOXELCRAFT_HOME_NATURE_H
#define VOXELCRAFT_HOME_NATURE_H

#include "raylib.h"

typedef struct NatureTriangle {
    Vector3 p[3], normal;
    Color color;
} NatureTriangle;

typedef struct NaturePart {
    NatureTriangle *triangles;
    int count;
    Vector3 pivot;
} NaturePart;

/* Two named rigid parts. Caller owns both triangle arrays on success. */
#define HOME_WINDMILL_PATH "assets/models/homeworld/windmill.glb"
bool HomeWindmillRead(const char *path, NaturePart *tower, NaturePart *rotor);

/* Borrowed rock_0 geometry, valid until HomeNatureUnload. */
const NatureTriangle *HomeNatureRockTriangles(int *count);

/* Load before starting terrain workers and release after joining them. */
#define HOME_NATURE_PATH "assets/models/homeworld/nature.glb"
int HomeNatureLoad(const char *path);
void HomeNatureUnload(void);

#endif
