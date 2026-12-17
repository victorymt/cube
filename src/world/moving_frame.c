#include "world/moving_frame.h"

#include <math.h>

MovingPose MovingPoseAt(SurfaceVector origin)
{
    return (MovingPose){.basis = {origin, {1,0,0}, {0,1,0}, {0,0,1}}};
}

static bool Valid(const MovingPose *pose)
{
    const SurfaceBasis *b = &pose->basis;
    // The inverse uses a transpose. Reject skew, scale and reflections.
    const double tolerance = 1e-9;
    return SurfaceVectorIsFinite(b->origin) && SurfaceVectorIsFinite(pose->velocity) &&
        SurfaceVectorIsFinite(pose->angularVelocity) &&
        fabs(SurfaceVectorDot(b->right, b->right) - 1) < tolerance &&
        fabs(SurfaceVectorDot(b->up, b->up) - 1) < tolerance &&
        fabs(SurfaceVectorDot(b->right, b->up)) < tolerance &&
        SurfaceVectorLength(SurfaceVectorSubtract(SurfaceVectorCross(b->right, b->up),
                                                   b->forward)) < tolerance;
}

bool MovingPoseFromSurface(const SurfacePose *pose, double yawRate, MovingPose *out)
{
    SurfaceBasis b;
    if (!out || !isfinite(yawRate) || !SurfacePoseBasis(pose, &b)) return false;
    b.forward = SurfaceVectorCross(b.right, b.up);
    SurfaceVector transport = SurfaceVectorScale(SurfaceVectorCross(b.up, pose->velocity),
                                                  1 / SurfaceVectorLength(pose->position));
    MovingPose result = {b, pose->velocity,
        SurfaceVectorAdd(transport, SurfaceVectorScale(b.up, yawRate))};
    if (!Valid(&result)) return false;
    *out = result;
    return true;
}

static SurfaceVector Rotate(const SurfaceBasis *b, SurfaceVector v)
{
    return SurfaceVectorAdd(SurfaceVectorScale(b->right, v.x), SurfaceVectorAdd(
        SurfaceVectorScale(b->up, v.y), SurfaceVectorScale(b->forward, v.z)));
}

static SurfaceVector Unrotate(const SurfaceBasis *b, SurfaceVector v)
{
    return (SurfaceVector){SurfaceVectorDot(v, b->right), SurfaceVectorDot(v, b->up),
                            SurfaceVectorDot(v, b->forward)};
}

// Velocity of a point fixed on the moving frame at parent-space offset r.
static SurfaceVector CarriedVelocity(const MovingPose *frame, SurfaceVector r)
{
    return SurfaceVectorAdd(frame->velocity, SurfaceVectorCross(frame->angularVelocity, r));
}

static MovingPose ToParent(const MovingPose *frame, MovingPose local)
{
    const SurfaceBasis *b = &frame->basis;
    SurfaceVector r = Rotate(b, local.basis.origin);
    return (MovingPose){
        {SurfaceVectorAdd(b->origin, r), Rotate(b, local.basis.right),
         Rotate(b, local.basis.up), Rotate(b, local.basis.forward)},
        SurfaceVectorAdd(CarriedVelocity(frame, r), Rotate(b, local.velocity)),
        SurfaceVectorAdd(frame->angularVelocity, Rotate(b, local.angularVelocity))};
}

static MovingPose FromParent(const MovingPose *frame, MovingPose parent)
{
    const SurfaceBasis *b = &frame->basis;
    SurfaceVector r = SurfaceVectorSubtract(parent.basis.origin, b->origin);
    return (MovingPose){
        {Unrotate(b, r), Unrotate(b, parent.basis.right),
         Unrotate(b, parent.basis.up), Unrotate(b, parent.basis.forward)},
        Unrotate(b, SurfaceVectorSubtract(parent.velocity, CarriedVelocity(frame, r))),
        Unrotate(b, SurfaceVectorSubtract(parent.angularVelocity, frame->angularVelocity))};
}

typedef struct FramePath {
    size_t index[MOVING_FRAME_MAX_DEPTH], depth;
} FramePath;

static bool Path(const MovingFrame *frames, size_t count, size_t index, FramePath *path)
{
    path->depth = 0;
    while (index != MOVING_FRAME_ROOT) {
        // A cycle can never reach ROOT within the bounded path.
        if (index >= count || path->depth == MOVING_FRAME_MAX_DEPTH ||
            !Valid(&frames[index].pose)) return false;
        path->index[path->depth++] = index;
        index = frames[index].parent;
    }
    return true;
}

bool MovingPoseTransform(const MovingFrame *frames, size_t count, size_t from,
                         size_t to, const MovingPose *pose, MovingPose *out)
{
    FramePath a, b;
    if (!out || !pose || (!frames && count) || !Valid(pose) ||
        !Path(frames, count, from, &a) || !Path(frames, count, to, &b)) return false;
    // Never add a common ancestor's astronomical offset to a cabin-sized step.
    while (a.depth && b.depth && a.index[a.depth-1] == b.index[b.depth-1]) {
        --a.depth;
        --b.depth;
    }
    MovingPose result = *pose;
    for (size_t i = 0; i < a.depth; ++i)
        result = ToParent(&frames[a.index[i]].pose, result);
    while (b.depth)
        result = FromParent(&frames[b.index[--b.depth]].pose, result);
    if (!Valid(&result)) return false;
    *out = result;
    return true;
}
