// Verify a chart discovery survives reload and preserves the active target.
// Covers saved markers, intervals, duplicate pins, surface limits and bearings.
// Input and rendering are out of scope. See docs/visual/planet-field-log.dsl
// for the return journey from a shaft to a previously recorded cave.
#include "presentation/field_log.h"
#include "world/surface_topology.h"

#include <assert.h>
#include <string.h>

static FieldLogSite Sample(void)
{
    return (FieldLogSite){
        .surface = { WORLD_DIMENSION_HOME, 0 },
        .point = { 25.5f, -15.25f }, .terrain = "Forest",
        .cell = { .elevation = 140 }
    };
}

static void TestLayerObservations(void)
{
    MapMarkersReset();
    FieldLogSite site = Sample();
    uint32_t id = 0;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED);
    assert(MapMarkersSetTarget(id));
    uint32_t first = id;
    site.cell = (HomeWorldMapTerrainCell){
        .slice = MAP_SLICE_LOWER, .span = { -295, 116, -197 }
    };
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED);
    MapMarker marker;
    assert(id != first && MapMarkersFind(id, &marker));
    assert(strcmp(marker.name, "Lower cave / Y -295 to 115 / lake") == 0);
    assert(marker.color == MAP_MARKER_CYAN);
    uint32_t cave = id;
    site.cell.missing = true;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_MISSING && id == cave);
    site.cell.missing = false;
    site.cell.shaft = true;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED);
    uint32_t shaft = id;
    assert(MapMarkersFind(id, &marker) && marker.color == MAP_MARKER_AMBER);
    site.cell.slice = MAP_SLICE_UPPER;
    site.point.x += SURFACE_EQUATOR_BLOCKS;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_DUPLICATE && id == shaft);
    assert(MapMarkersCount(site.surface) == 3 && MapMarkersTargetId() == first);
    site.surface = (MapMarkerSurface){ WORLD_DIMENSION_PLANET, 99 };
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED && id != shaft);
    assert(MapMarkersCount(site.surface) == 1);
    FILE *file = tmpfile();
    assert(file && MapMarkersSaveState(file));
    MapMarkersReset();
    rewind(file);
    MapMarkerState state;
    assert(MapMarkersReadState(file, &state) && MapMarkersInstallState(&state));
    fclose(file);
    assert(MapMarkersTargetId() == first);
    assert(MapMarkersFind(cave, &marker) && marker.x == 25.5f && marker.z == -15.25f);
    assert(FieldLogRecord(site, &id) == FIELD_LOG_DUPLICATE);
}

static void TestCapacityAndNames(void)
{
    MapMarkersReset();
    FieldLogSite site = Sample();
    uint32_t id;
    site.cell = (HomeWorldMapTerrainCell){
        .slice = MAP_SLICE_ISLAND, .span = { 2800, 3200, 2800 }
    };
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED);
    MapMarker marker;
    assert(MapMarkersFind(id, &marker) && strstr(marker.name, "3199"));
    assert(MapMarkersUpdate(id, "Summit camp", MAP_MARKER_RED));
    assert(FieldLogRecord(site, &id) == FIELD_LOG_SAVED);
    for (int i = 2; i < MAP_MARKERS_PER_SURFACE; ++i)
        assert(MapMarkersCreate(site.surface, i, 0, "Note", MAP_MARKER_AMBER, NULL));
    uint32_t old = id;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_DUPLICATE && id == old);
    site.point.y += 2;
    assert(FieldLogRecord(site, &id) == FIELD_LOG_FULL && id == old);
    assert(MapMarkersCount(site.surface) == MAP_MARKERS_PER_SURFACE);
}

static void TestCourse(void)
{
    Vector2 origin = { 0 };
    float seam = SURFACE_EQUATOR_BLOCKS / 2;
    MapMarker marker = { .x = -seam + 32 };
    char text[48];
    FieldLogCourse(origin, (Vector2){seam - 32, 0}, &marker, text, sizeof(text));
    assert(strcmp(text, "E   64 m") == 0);
    marker.x = 0;
    FieldLogCourse(origin, origin, &marker, text, sizeof(text));
    assert(strcmp(text, "Here") == 0);
    marker.z = 1750;
    FieldLogCourse(origin, origin, &marker, text, sizeof(text));
    assert(strncmp(text, "N   ", 4) == 0 && strstr(text, "km"));
    marker.z = 0;
    marker.x = 100;
    FieldLogCourse((Vector2){0, SURFACE_EQUATOR_BLOCKS / 6}, origin, &marker, text, sizeof(text));
    assert(strcmp(text, "E   50 m") == 0);
}

int main(void)
{
    TestLayerObservations();
    TestCapacityAndNames();
    TestCourse();
    puts("field log tests passed");
    return 0;
}
