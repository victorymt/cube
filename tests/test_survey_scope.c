// Verify fourfold magnification, signal acquisition and marker selection on
// Homeworld, including horizon rejection and pins across the date line.
// The tests use synthetic sites and exclude rendering and input routing.
// Source and end-to-end cases are in docs/visual/planet-signals.dsl.
#include "gameplay/survey_scope.h"
#include "gameplay/map_markers.h"
#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const WorldSurfaceContext home = {.active=true, .kind=WORLD_SURFACE_HOME, .seed=83};

static MonumentSite Site(double x, double z, float elevation, uint32_t key)
{
    SurfaceFrame f = SurfaceFrameAtMapCoordinates(0, x, z, (int)elevation);
    return (MonumentSite){
        .kind=MONUMENT_FOUNDRY, .key=key, .datum=elevation,
        .frame={.origin=f.preciseOrigin, .up={f.up.x, f.up.y, f.up.z}}
    };
}

static Camera3D Look(Vector3 position, Vector3 direction)
{
    return (Camera3D){.position=position, .target=Vector3Add(position, direction),
                      .up={0,1,0}, .fovy=75};
}

static void TestAcquisition(void)
{
    MonumentAtlas atlas = {.seed=83, .count=2,
        .sites={Site(1000,0,850,41), Site(0,22000,2200,62)}};
    Camera3D c = Look((Vector3){0,800,0}, (Vector3){0,0,1000});
    SurveySignal s = SurveyScan(&atlas, home, &c);
    assert(s.present && s.locked && s.key == 62 && fabsf(s.range-22000)<.1f);
    assert(fabsf(s.map.x)<.01f && fabsf(s.map.y-22000)<.01f);
    // Turn 10 degrees to the left, so the target moves to camera right.
    c.target.x += 176;
    s = SurveyScan(&atlas, home, &c);
    assert(s.present && !s.locked && s.direction.x>.16f);
    MapMarkersReset();
    assert(!SurveyMark(&(SurveyScope){.active=true,.signal=s}) && !MapMarkersTargetId());
    c.target = (Vector3){1000,850,0};
    s = SurveyScan(&atlas, home, &c);
    assert(s.locked && s.key == 41);
    c.target = c.position;
    assert(!SurveyScan(&atlas,home,&c).present);
    c = Look((Vector3){0,800,0}, (Vector3){0,0,1000});
    assert(!SurveyScan(NULL,home,&c).present);
    c.position.x = NAN;
    assert(!SurveyScan(&atlas,home,&c).present);
    c.position.x = 0;
    WorldSurfaceContext other = home;
    other.kind = WORLD_SURFACE_PLANET;
    assert(!SurveyScan(&atlas,other,&c).present);
    atlas.seed++;
    assert(!SurveyScan(&atlas,home,&c).present);
    for (float fov=70; fov<=90; fov+=10) {
        float zoom = SurveyScopeFov(fov);
        assert(fabsf(tanf(fov*DEG2RAD*.5f)/tanf(zoom*DEG2RAD*.5f)-4)<.001f);
    }
}

static void TestHorizon(void)
{
    MonumentAtlas atlas = {.seed=83, .count=1, .sites={Site(0,40000,200,81)}};
    Camera3D c = Look((Vector3){0,200,0}, (Vector3){0,0,1000});
    assert(!SurveyScan(&atlas,home,&c).present);
    atlas.sites[0].kind = MONUMENT_RING;
    atlas.sites[0].span = 9600;
    SurveySignal s = SurveyScan(&atlas,home,&c);
    assert(s.present && s.locked && s.key == 81);
    assert(fabsf(s.range-40000)<.1f);
    atlas.sites[0] = Site(SURFACE_EQUATOR_BLOCKS/2,0,5000,17);
    c.target = (Vector3){0,-100,1};
    assert(!SurveyScan(&atlas,home,&c).present);
}

static void TestPinAcrossDateLine(void)
{
    float seam = SURFACE_EQUATOR_BLOCKS*.5f;
    MonumentAtlas atlas = {.seed=83, .count=1, .sites={Site(-seam+600,0,800,91)}};
    Camera3D c = Look((Vector3){seam-400,800,0}, (Vector3){1000,0,0});
    SurveyScope scope = {.active=true, .signal=SurveyScan(&atlas,home,&c)};
    assert(scope.signal.locked && fabsf(scope.signal.range-1000)<.1f);
    MapMarkersReset();
    uint32_t id = SurveyMark(&scope);
    MapMarker pin;
    assert(id && MapMarkersTarget(&pin) && pin.id == id);
    assert(pin.x == -seam+600 && pin.z == 0 && strstr(pin.name,"foundry"));
    assert(MapMarkersUpdate(id, "Refinery", MAP_MARKER_GREEN));
    assert(MapMarkersSetTarget(0));
    assert(SurveyMark(&scope) == id && MapMarkersTarget(&pin));
    assert(pin.color == MAP_MARKER_GREEN && !strcmp(pin.name,"Refinery"));
    assert(MapMarkersCount(pin.surface) == 1);
    for (int i=1; i<MAP_MARKERS_PER_SURFACE; ++i)
        assert(MapMarkersCreate(pin.surface,i,i,"Base",MAP_MARKER_BLUE,NULL));
    scope.signal.map.x += 12;
    assert(SurveyMark(&scope) == 0 && MapMarkersTargetId() == id);
    scope.signal.map.x -= 12;
    assert(SurveyMark(&scope) == id);
    scope.active = false;
    assert(!SurveyMark(&scope));
}

int main(void)
{
    TestAcquisition();
    TestHorizon();
    TestPinAcrossDateLine();
    puts("survey scope tests passed");
    return 0;
}
