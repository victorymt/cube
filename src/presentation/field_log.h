#ifndef VOXELCRAFT_FIELD_LOG_H
#define VOXELCRAFT_FIELD_LOG_H

#include "core/input_event.h"
#include "gameplay/map_markers.h"
#include "presentation/homeworld_map_model.h"

// Chart coordinates, like saved markers. The chart supplies its
// exact survey column, including the selected radial interval.
typedef struct FieldLogSite {
    MapMarkerSurface surface;
    Vector2 point;
    Vector2 origin;
    HomeWorldMapTerrainCell cell;
    const char *terrain;
} FieldLogSite;

typedef enum FieldLogResult {
    FIELD_LOG_READY,
    FIELD_LOG_SAVED,
    FIELD_LOG_DUPLICATE,
    FIELD_LOG_MISSING,
    FIELD_LOG_FULL
} FieldLogResult;

typedef struct FieldLog {
    bool open;
    uint32_t selected;
    FieldLogResult result;
} FieldLog;

typedef enum FieldLogAction {
    FIELD_LOG_PASS,
    FIELD_LOG_HANDLED,
    FIELD_LOG_TRACK,
    FIELD_LOG_EDIT
} FieldLogAction;

bool FieldLogDescribe(FieldLogSite site, char name[MAP_MARKER_NAME_SIZE],
                      MapMarkerColor *color);
FieldLogResult FieldLogRecord(FieldLogSite site, uint32_t *selected);
void FieldLogCourse(Vector2 origin, Vector2 observer, const MapMarker *marker,
                    char *text, size_t size);
FieldLogAction FieldLogUpdate(FieldLog *log, Rectangle map, FieldLogSite site,
                              const InputFrame *input, MapMarker *chosen);
void FieldLogDraw(const FieldLog *log, Rectangle map, FieldLogSite site, Vector2 observer);

#endif
