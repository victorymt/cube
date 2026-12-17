// A photographer can cross the polar seam at a constant physical speed and
// frame a shot without losing small adjustments or the original viewpoint.
// These tests cover the home planet camera math. Live input, streaming and
// simulation pause are checked by the planet-photo scene.
#include "gameplay/photo_camera.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static const Camera3D north = {
    .position = {0, 2000, 0}, .target = {0, 2000, 1024},
    .up = {0, 1, 0}, .fovy = 70, .projection = CAMERA_PERSPECTIVE
};

static double Distance(const SurfacePose *a, const SurfacePose *b)
{
    return SurfaceVectorLength(SurfaceVectorSubtract(a->position, b->position));
}

static void TestTravel(void)
{
    PhotoCamera camera;
    assert(PhotoCameraBegin(&camera, north, 1, 0, 0));
    SurfacePose start = camera.pose;
    assert(PhotoCameraMove(&camera, 25, 0, 0));
    assert(camera.view.position.x < -24.0f);
    assert(fabs(Distance(&camera.pose, &start) - 25) < 1e-6);
    assert(PhotoCameraLook(&camera, acos(-1) / 2, acos(-1) / 6));
    assert(PhotoCameraMove(&camera, 0, 3, 100));
    assert(camera.view.position.x > 59);
    assert(fabs(SurfacePoseAltitude(&camera.pose) - 2053) < 1e-6);
    PhotoCameraSetLens(&camera, 3, 10000);
    assert(camera.speed == 2048 && camera.view.fovy == 5);
    PhotoCameraSetLens(&camera, 135, 0.01f);
    assert(camera.speed == 0.25f && camera.view.fovy == 120);
    assert(PhotoCameraReset(&camera));
    assert(camera.view.position.x == 0 && camera.view.target.z == 1024);
    assert(camera.view.fovy == 70 && Distance(&start, &camera.pose) == 0);
}

static void TestPoleAndSeam(void)
{
    PhotoCamera camera;
    int pole = SURFACE_EQUATOR_BLOCKS / 4;
    assert(PhotoCameraBegin(&camera, north, 1, 17000, pole - 12));
    SurfacePose start = camera.pose;
    assert(PhotoCameraMove(&camera, 0, 0, 40));
    assert(fabs(Distance(&camera.pose, &start) - 40) < 1e-5);
    assert(camera.view.target.z < camera.view.position.z);
    assert(PhotoCameraMove(&camera, 0, 0, -40));
    assert(Distance(&camera.pose, &start) < 1e-6);
    assert(PhotoCameraBegin(&camera, north, 1, 2 * pole - 1, 0));
    assert(PhotoCameraMove(&camera, -3, 0, 0));
    assert(camera.view.position.x < -3 * pole);
    start = camera.pose;
    for (int i = 0; i < 1000; i++) assert(PhotoCameraMove(&camera, 0.001, 0, 0));
    assert(fabs(Distance(&camera.pose, &start) - 1) < 1e-6);
    assert(PhotoCameraMove(&camera, 2, 0, 0));
    assert(fabs(camera.view.position.x) < 0.01);
}

static void TestReentry(void)
{
    PhotoCamera camera;
    Camera3D high = north;
    high.position.y = high.target.y = 396000;
    assert(PhotoCameraBegin(&camera, high, 1, 0, 0));
    assert(PhotoCameraMove(&camera, 3000, 3500, 2000));
    assert(fabs(SurfacePoseAltitude(&camera.pose) - 399500) < 1e-5);
    assert(!PhotoCameraMove(&camera, 0, 1000, 0));
    assert(fabs(SurfacePoseAltitude(&camera.pose) - 399500) < 1e-5);
    assert(PhotoCameraMove(&camera, 0, -399500, 0));
    assert(!PhotoCameraMove(&camera, 0, SURFACE_MIN_Y - 1, 0));
}

static void TestInvalid(void)
{
    PhotoCamera camera;
    assert(!PhotoCameraBegin(&camera, (Camera3D){0}, 1, 0, 0));
    assert(PhotoCameraBegin(&camera, north, 1, 0, 0));
    SurfacePose start = camera.pose;
    assert(!PhotoCameraMove(&camera, NAN, 0, 0));
    assert(!PhotoCameraMove(&camera, 0, -1e12, 0));
    assert(!PhotoCameraLook(&camera, INFINITY, 0));
    assert(PhotoCameraLook(&camera, 0, -1e12));
    assert(camera.view.target.z > 1 && camera.view.target.y < 1000);
    assert(Distance(&start, &camera.pose) == 0);
}

int main(void)
{
    TestTravel();
    TestPoleAndSeam();
    TestReentry();
    TestInvalid();
    puts("photo camera tests passed");
    return 0;
}
