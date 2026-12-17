#ifndef VOXELCRAFT_PHOTO_CAMERA_H
#define VOXELCRAFT_PHOTO_CAMERA_H

#include "world/surface_pose.h"

// The detached pose stays in planet-centred metres even if map coordinates
// wrap, or a single frame's displacement is smaller than a map float ULP.
typedef struct PhotoCamera {
    SurfacePose pose;
    SurfaceVector entryPosition;
    Camera3D entry;
    Camera3D view;
    int originX, originZ;
    float speed;
} PhotoCamera;

bool PhotoCameraBegin(PhotoCamera *camera, Camera3D view, uint32_t bodyId,
                      int originX, int originZ);
bool PhotoCameraReset(PhotoCamera *camera);
// Positive right moves towards screen right. Up is radial. Forward follows
// the lens, including pitch. Look angles are absolute radians, east of north.
bool PhotoCameraMove(PhotoCamera *camera, double right, double up, double forward);
bool PhotoCameraLook(PhotoCamera *camera, double yaw, double pitch);
double PhotoCameraYaw(const PhotoCamera *camera);
void PhotoCameraSetLens(PhotoCamera *camera, float verticalFov, float speed);

#endif
