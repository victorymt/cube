#include "gameplay/survey_scope.h"

#include "gameplay/map_markers.h"
#include "raymath.h"

#include <math.h>
#include <stdio.h>

float SurveyScopeFov(float normalFov)
{
    return 2 * RAD2DEG * atanf(tanf(normalFov * DEG2RAD * .5f) / SURVEY_MAGNIFICATION);
}

// A radio bearing can survive local terrain or fog. Reject signals behind
// the planet by testing the closest point on the finite sight line in the
// same curved frame used to draw the monument.
static bool AboveHorizon(Vector3 delta, float altitude)
{
    double eye = (double)SURFACE_RADIUS_BLOCKS + altitude;
    double length2 = (double)delta.x*delta.x + (double)delta.y*delta.y + (double)delta.z*delta.z;
    if (!(length2 > 1) || !isfinite(length2)) return false;
    double t = fmin(1, fmax(0, -eye*delta.y / length2));
    double closest2 = eye*eye + t*(2*eye*delta.y + t*length2);
    return closest2 >= (double)SURFACE_RADIUS_BLOCKS * SURFACE_RADIUS_BLOCKS;
}

SurveySignal SurveyScan(const MonumentAtlas *atlas, WorldSurfaceContext world,
                        const Camera3D *camera)
{
    SurveySignal best = {0};
    if (!atlas || !camera || !isfinite(camera->position.x) ||
        !isfinite(camera->position.y) || !isfinite(camera->position.z) ||
        !world.active || world.kind != WORLD_SURFACE_HOME ||
        world.bodyId || atlas->seed != world.seed || atlas->count > MONUMENT_CAPACITY)
        return best;
    Vector3 eye = camera->position;
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera->target, eye));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera->up));
    Vector3 up = Vector3CrossProduct(right, forward);
    if (!(Vector3LengthSqr(right) > .99f)) return best;
    double x = (double)world.originX + eye.x, z = (double)world.originZ + eye.z;
    SurfaceFrame frame = SurfaceFrameAtMapCoordinates(world.bodyId, x, z, 0);
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(x, z);
    for (int i = 0; i < atlas->count; ++i) {
        const MonumentSite *site = &atlas->sites[i];
        // The ring's aperture is also the point framed by its wooded approach.
        // Both the deck and the aperture lead to one and the same ground pin.
        int points = site->kind == MONUMENT_RING ? 2 : 1;
        for (int j = 0; j < points; ++j) {
            SurfaceVector point = j == 0 ? site->frame.origin : SurfacePointFromLocal(
                &site->frame, (Vector3){0, site->span*.5f, 0});
            Vector3 delta = SurfaceFrameRelativePoint(&frame, point);
            delta.y -= eye.y;
            if (!AboveHorizon(delta, eye.y)) continue;
            Vector3 ray = Vector3Normalize(delta);
            float aim = Vector3DotProduct(ray, forward);
            if (best.present && aim < best.direction.z) continue;
            SurfaceMapPoint map;
            if (!SurfaceMapPointFromVector(site->frame.origin, &map)) continue;
            SurfaceMapProjection to = SurfaceProjectMapCoordinates(map.x, map.z);
            float bearing, range;
            if (!MapMarkerGreatCircle(from.longitude, from.latitude, to.longitude, to.latitude,
                                      &bearing, &range)) continue;
            if (best.present && aim == best.direction.z && range >= best.range) continue;
            best = (SurveySignal){
                .present = true, .locked = aim >= cosf(SURVEY_LOCK_DEGREES * DEG2RAD),
                .kind = site->kind, .key = site->key,
                .map = {(float)(map.x - world.originX), (float)(map.z - world.originZ)},
                .direction = {Vector3DotProduct(ray, right), Vector3DotProduct(ray, up), aim},
                .range = range
            };
        }
    }
    return best;
}

uint32_t SurveyMark(const SurveyScope *scope)
{
    if (!scope || !scope->active || !scope->signal.present || !scope->signal.locked) return 0;
    const SurveySignal *signal = &scope->signal;
    MapMarkerSurface home = {WORLD_DIMENSION_HOME, 0};
    MapMarker pins[MAP_MARKERS_PER_SURFACE];
    int count = MapMarkersCollect(home, pins, MAP_MARKERS_PER_SURFACE);
    if (!isfinite(signal->map.x) || !isfinite(signal->map.y)) return 0;
    Vector2 map = SurfaceCanonicalMapPosition(signal->map.x, signal->map.y, NULL);
    for (int i = 0; i < count; ++i) {
        if (pins[i].x == map.x && pins[i].z == map.y)
            return MapMarkersSetTarget(pins[i].id) ? pins[i].id : 0;
    }
    char name[MAP_MARKER_NAME_SIZE];
    snprintf(name, sizeof(name), "%s %08X", MonumentName(signal->kind), signal->key);
    uint32_t id;
    if (!MapMarkersCreate(home, map.x, map.y, name, MAP_MARKER_CYAN, &id)) return 0;
    return MapMarkersSetTarget(id) ? id : 0;
}
