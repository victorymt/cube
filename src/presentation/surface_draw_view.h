#ifndef VOXELCRAFT_SURFACE_DRAW_VIEW_H
#define VOXELCRAFT_SURFACE_DRAW_VIEW_H

#include "raylib.h"
#include <math.h>
#include <stdbool.h>

// Keep the simulation and its canonical map intact. Only surface passes
// operate in this translated chart. Each matrix then combines metre-scale
// translations, even next to the longitude seam. Radial y is still altitude.
typedef struct SurfaceDrawView {
    Camera3D camera;
    Vector3 offset;
    int originX, originZ;
} SurfaceDrawView;

static inline SurfaceDrawView SurfaceDrawFromCamera(Camera3D camera, int originX,
                                                     int originZ, bool physical)
{
    SurfaceDrawView view = {.camera = camera, .originX = originX, .originZ = originZ};
    if (!physical) return view;
    // Integer offsets keep the map identity exact. Move only at these
    // boundaries so the view and shadow maps stay stable between shifts.
    int x = (int)roundf(camera.position.x / 64) * 64;
    int z = (int)roundf(camera.position.z / 64) * 64;
    view.offset = (Vector3){x, 0, z};
    view.originX += x;
    view.originZ += z;
    view.camera.position.x -= x;
    view.camera.position.z -= z;
    view.camera.target.x -= x;
    view.camera.target.z -= z;
    return view;
}

#endif
