#ifndef VOXELCRAFT_HOME_ORBIT_H
#define VOXELCRAFT_HOME_ORBIT_H

#include "presentation/surface_draw_view.h"
#include "world/surface_topology.h"
#include "world/world_lighting.h"
#include "raymath.h"

// Space has +Y along the radius of the launch site. Transport all three
// directions together so moving past a pole never rolls or mirrors the disc.
typedef struct HomeOrbitView {
    SurfaceDrawView view;
    WorldLightingState lighting;
    float metresPerUnit;
    float skyVisibility;
    int cloudSteps;
    float storm;
    bool active;
} HomeOrbitView;

static inline bool HomeOrbitProject(HomeOrbitView *orbit, Camera3D camera,
                                    Vector3 centre, float radius, Vector3 launchSite)
{
    Vector3 offset = Vector3Subtract(camera.position, centre);
    float distance = Vector3Length(offset);
    if (!(radius > 0 && distance > 1.05f*radius) || !isfinite(distance)) return false;
    SurfaceFrame launch = SurfaceFrameAtMapCoordinates(0, launchSite.x, launchSite.z, 0);
    Vector3 radial = Vector3Add(Vector3Scale(launch.east, offset.x),
        Vector3Add(Vector3Scale(launch.up, offset.y), Vector3Scale(launch.north, offset.z)));
    Vector2 map;
    if (!SurfaceMapCoordinatesFromDirection(radial, &map)) return false;
    SurfaceFrame eye = SurfaceFrameAtMapCoordinates(0, map.x, map.y, 0);
    Vector3 front = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    front = SurfaceFrameTransformVector(&launch, &eye, front);
    camera.up = SurfaceFrameTransformVector(&launch, &eye, camera.up);
    orbit->metresPerUnit = SURFACE_RADIUS_BLOCKS/radius;
    camera.position = (Vector3){map.x, (distance-radius)*orbit->metresPerUnit, map.y};
    // Use a long sight vector before rebasing. A one metre vector loses
    // significant precision at several hundred kilometres altitude.
    camera.target = Vector3Add(camera.position, Vector3Scale(front, distance*orbit->metresPerUnit));
    orbit->view = SurfaceDrawFromCamera(camera, 0, 0, true);
    orbit->lighting.cameraPosition = camera.position;
    orbit->lighting.sunDirection = SurfaceFrameTransformVector(&launch, &eye,
                                                               orbit->lighting.sunDirection);
    return true;
}

struct ChunkRenderCoverageStats;
HomeOrbitView HomeOrbitForCamera(const Camera3D *camera, float dayTime, float spaceFade,
                                 double simulationTime, float dt);
void DrawHomeOrbit(const HomeOrbitView *orbit, Color tint, struct ChunkRenderCoverageStats *stats);

#endif
