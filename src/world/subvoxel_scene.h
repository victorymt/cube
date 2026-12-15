#ifndef VOXELCRAFT_SUBVOXEL_SCENE_H
#define VOXELCRAFT_SUBVOXEL_SCENE_H

#include "world/subvoxel.h"
#include "world/surface_pose.h"
#include <stdio.h>

/* One Homeworld sample anchored independently of the streaming origin. */
typedef struct SubvoxelScene {
    const SubvoxelVolume *volume;
    SubvoxelBox bounds;
    SurfaceBasis basis;
    double radius;
    uint64_t revision;
} SubvoxelScene;

typedef struct SubvoxelHit {
    SubvoxelPos cell, normal;
    SubvoxelValue value;
    uint64_t revision;
    double distance;
} SubvoxelHit;

const SubvoxelScene *SubvoxelSceneCurrent(void);
bool SubvoxelScenePlace(Vector2 map, float height, float yaw);
void SubvoxelSceneClear(void);
/* Local projected vertices are shared by mesh, selection guide and queries. */
Vector3 SubvoxelProject(SubvoxelPos p, double radius);
void SubvoxelFaceCorners(SubvoxelPos p, SubvoxelPos normal, double radius, Vector3 corners[4]);
bool SubvoxelSceneRay(const SubvoxelScene *scene, SurfaceVector origin, SurfaceVector direction,
                      double limit, SubvoxelHit *out);
/* Feet and displacement in the actor's east/up/north frame. Zero displacement tests overlap. */
bool SubvoxelSceneSweep(const SubvoxelScene *scene, const SurfacePose *feet, Vector3 half, Vector3 delta,
                        double *fraction);

/* Cut a one-block-high section of a log, or carve one fine cell. */
unsigned SubvoxelSceneCut(SubvoxelHit hit, bool section);
unsigned SubvoxelSceneCarve(SubvoxelBox box);
/* Ranges in the removal journal are replayed by the world's shared undo stack. */
bool SubvoxelSceneReplay(unsigned begin, unsigned end, bool forward);
bool SubvoxelSceneSave(FILE *file);
bool SubvoxelSceneLoad(FILE *file);

#endif
