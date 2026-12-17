#ifndef VOXELCRAFT_MOVING_FRAME_H
#define VOXELCRAFT_MOVING_FRAME_H

#include "world/surface_pose.h"

#include <stddef.h>
#include <stdint.h>

// Instantaneous rigid pose. All axes, the origin velocity (m/s) and the
// right-handed angular velocity (rad/s) are expressed in the parent frame.
// Local coordinates follow SurfaceBasis (+X right, +Y up, +Z forward), in m.
typedef struct MovingPose {
    SurfaceBasis basis;
    SurfaceVector velocity, angularVelocity;
} MovingPose;

// Indices refer to one caller-owned snapshot. ROOT is its common inertial
// coordinate system. Only ancestry is bounded, not the number of siblings.
#define MOVING_FRAME_ROOT SIZE_MAX
#define MOVING_FRAME_MAX_DEPTH 32

typedef struct MovingFrame {
    size_t parent;
    MovingPose pose;
} MovingFrame;

// A point at rest with its axes parallel to the parent.
MovingPose MovingPoseAt(SurfaceVector origin);
// Use the frame of pose->bodyId as parent. Follow the tangent plane during
// great-circle travel, with additional yaw in rad/s about local up. Camera
// pitch stays independent of the horizontal deck, as in SurfacePoseBasis.
bool MovingPoseFromSurface(const SurfacePose *pose, double yawRate, MovingPose *out);
// Change the reference frame without changing physical motion. Both endpoints
// can be ROOT. The input and output may alias. Failure leaves the output intact.
bool MovingPoseTransform(const MovingFrame *frames, size_t count, size_t from,
                         size_t to, const MovingPose *pose, MovingPose *out);

#endif
