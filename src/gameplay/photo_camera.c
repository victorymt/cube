#include "gameplay/photo_camera.h"

#include <math.h>
#include <stddef.h>

bool PhotoCameraBegin(PhotoCamera *camera, Camera3D view, uint32_t bodyId,
                      int originX, int originZ)
{
    double dx = (double)view.target.x - view.position.x;
    double dy = (double)view.target.y - view.position.y;
    double dz = (double)view.target.z - view.position.z;
    double horizontal = hypot(dx, dz);
    if (!camera || !isfinite(dx) || !isfinite(dy) || !isfinite(dz) ||
        horizontal <= 0 || !isfinite(view.fovy) || view.fovy <= 0 ||
        view.fovy >= 180 || view.projection != CAMERA_PERSPECTIVE) return false;
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(
        (double)view.position.x + originX, (double)view.position.z + originZ);
    SurfacePose pose;
    if (!SurfacePoseFromGeographic(bodyId, p.longitude, p.latitude,
            view.position.y, atan2(dx, dz * p.northDirection),
            atan2(dy, horizontal), &pose)) return false;
    *camera = (PhotoCamera){
        .pose = pose, .entryPosition = pose.position, .entry = view, .view = view,
        .originX = originX, .originZ = originZ, .speed = 16.0f,
        .tuning = PHOTO_NEUTRAL
    };
    return true;
}

bool PhotoCameraReset(PhotoCamera *camera)
{
    return camera && PhotoCameraBegin(camera, camera->entry, camera->pose.bodyId,
                                        camera->originX, camera->originZ);
}

static SurfaceFrame PhotoFrame(const PhotoCamera *camera)
{
    SurfaceMapPoint point;
    SurfaceMapPointFromVector(camera->pose.position, &point);
    return SurfaceFrameAtMapCoordinates(camera->pose.bodyId, point.x, point.z, 0);
}

static SurfaceVector ToDouble(Vector3 v)
{
    return (SurfaceVector){v.x, v.y, v.z};
}

double PhotoCameraYaw(const PhotoCamera *camera)
{
    if (!camera || !SurfacePoseIsValid(&camera->pose)) return NAN;
    SurfaceFrame frame = PhotoFrame(camera);
    return atan2(SurfaceVectorDot(camera->pose.heading, ToDouble(frame.east)),
                 SurfaceVectorDot(camera->pose.heading, ToDouble(frame.north)));
}

static void UpdateTarget(PhotoCamera *camera)
{
    // Preserve angular resolution at the far end of the map, like CameraRig.
    double yaw = PhotoCameraYaw(camera);
    double pitch = camera->pose.pitch;
    Vector3 eye = camera->view.position;
    camera->view.target = (Vector3){
        eye.x + 1024.0 * sin(yaw) * cos(pitch),
        eye.y + 1024.0 * sin(pitch),
        eye.z + 1024.0 * cos(yaw) * cos(pitch)
    };
}

bool PhotoCameraMove(PhotoCamera *camera, double right, double up, double forward)
{
    if (!camera) return false;
    SurfacePose next;
    // SurfaceBasis.right is up cross forward. The image's +X points in the
    // opposite direction because the game camera looks along positive Z.
    double pitch = camera->pose.pitch;
    if (!SurfacePoseDisplace(&camera->pose, -right, forward * cos(pitch),
            up + forward * sin(pitch), &next)) return false;
    double altitude = SurfacePoseAltitude(&next);
    if (altitude < SURFACE_MIN_Y || altitude > SPACE_ENTER_Y ||
        !SurfacePoseToMap(&next, camera->originX, camera->originZ,
                          &camera->view.position, NULL)) return false;
    camera->pose = next;
    UpdateTarget(camera);
    return true;
}

bool PhotoCameraLook(PhotoCamera *camera, double yaw, double pitch)
{
    if (!camera || !isfinite(yaw) || !isfinite(pitch)) return false;
    SurfaceMapPoint map;
    if (!SurfaceMapPointFromVector(camera->pose.position, &map)) return false;
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(map.x, map.z);
    // Leave a horizontal component even when looking straight down so
    // the renderer can build the camera's right vector near the poles.
    const double limit = SURFACE_CIRCUMFERENCE_RADIANS * (89.5 / 360.0);
    SurfacePose oriented;
    if (!SurfacePoseFromGeographic(camera->pose.bodyId, p.longitude, p.latitude,
            SurfacePoseAltitude(&camera->pose), yaw,
            fmax(-limit, fmin(limit, pitch)), &oriented)) return false;
    camera->pose.heading = oriented.heading;
    camera->pose.pitch = oriented.pitch;
    UpdateTarget(camera);
    return true;
}

void PhotoCameraSetLens(PhotoCamera *camera, float verticalFov, float speed)
{
    if (!camera || !isfinite(verticalFov) || !isfinite(speed)) return;
    camera->view.fovy = fmaxf(5.0f, fminf(120.0f, verticalFov));
    camera->speed = fmaxf(0.25f, fminf(2048.0f, speed));
}
