#include "presentation/field_log.h"

#include "world/surface_topology.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

bool FieldLogDescribe(FieldLogSite site, char name[MAP_MARKER_NAME_SIZE],
                      MapMarkerColor *color)
{
    HomeWorldMapTerrainCell cell = site.cell;
    if (cell.missing || !isfinite(site.point.x) || !isfinite(site.point.y)) return false;
    TerrainLayer span = cell.span;
    if (cell.slice != MAP_SLICE_SURFACE && (span.high <= span.low ||
        span.waterEnd < span.low || span.waterEnd > span.high)) return false;
    int length;
    switch (cell.slice) {
    case MAP_SLICE_SURFACE:
        if (!site.terrain || !isfinite(cell.elevation)) return false;
        *color = cell.waterDepth > 0 ? MAP_MARKER_BLUE : MAP_MARKER_GREEN;
        length = cell.waterDepth > 0
            ? snprintf(name, MAP_MARKER_NAME_SIZE, "%s / %d m deep", site.terrain, cell.waterDepth)
            : snprintf(name, MAP_MARKER_NAME_SIZE, "%s / Y %.0f", site.terrain, cell.elevation);
        break;
    case MAP_SLICE_ISLAND:
        *color = MAP_MARKER_MAGENTA;
        length = snprintf(name, MAP_MARKER_NAME_SIZE, "Sky island / Y %d to %d",
                          span.low, span.high - 1);
        break;
    case MAP_SLICE_UPPER:
    case MAP_SLICE_LOWER:
        *color = cell.shaft ? MAP_MARKER_AMBER : MAP_MARKER_CYAN;
        length = snprintf(name, MAP_MARKER_NAME_SIZE, "%s / Y %d to %d%s",
                          cell.shaft ? "Shaft" :
                          cell.slice == MAP_SLICE_UPPER ? "Upper cave" : "Lower cave",
                          span.low, span.high - 1,
                          span.waterEnd == span.high ? " / flooded" :
                          span.waterEnd > span.low ? " / lake" : "");
        break;
    default:
        return false;
    }
    return length > 0 && length < MAP_MARKER_NAME_SIZE && MapMarkerNameIsValid(name);
}

FieldLogResult FieldLogRecord(FieldLogSite site, uint32_t *selected)
{
    MapMarkerColor color;
    char name[MAP_MARKER_NAME_SIZE];
    if (!FieldLogDescribe(site, name, &color)) return FIELD_LOG_MISSING;
    Vector2 point = SurfaceCanonicalMapPosition(site.point.x, site.point.y, NULL);
    MapMarker markers[MAP_MARKERS_PER_SURFACE];
    int count = MapMarkersCollect(site.surface, markers, MAP_MARKERS_PER_SURFACE);
    // Two cave charts can show the same shaft. Reuse the observation while
    // leaving the player's own notes and other layers at this site alone.
    for (int i = 0; i < count; i++) {
        if (markers[i].x == point.x && markers[i].z == point.y &&
            strcmp(markers[i].name, name) == 0) {
            *selected = markers[i].id;
            return FIELD_LOG_DUPLICATE;
        }
    }
    return MapMarkersCreate(site.surface, point.x, point.y, name, color, selected)
        ? FIELD_LOG_SAVED : FIELD_LOG_FULL;
}

void FieldLogCourse(Vector2 origin, Vector2 observer, const MapMarker *marker,
                    char *text, size_t size)
{
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(
        (double)origin.x + observer.x, (double)origin.y + observer.y);
    SurfaceMapProjection to = SurfaceProjectMapCoordinates(
        (double)origin.x + marker->x, (double)origin.y + marker->z);
    float bearing = 0, distance = 0;
    bool valid = MapMarkerGreatCircle(from.longitude, from.latitude,
                                      to.longitude, to.latitude, &bearing, &distance);
    char range[24];
    MapFormatDistance(range, sizeof(range), distance);
    if (!valid || distance < 0.5f || distance >= PI * SURFACE_MAP_RADIUS - 0.5) {
        snprintf(text, size, "%s", !valid ? "--" : distance < 0.5f ? "Here" : range);
        return;
    }
    static const char *directions[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    int sector = ((int)lroundf(bearing * RAD2DEG / 45.0f) + 8) % 8;
    snprintf(text, size, "%s   %s", directions[sector], range);
}
