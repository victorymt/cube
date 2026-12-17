#include "presentation/field_log.h"

#include "presentation/render_ui.h"
#include "presentation/homeworld_map_layout.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { ROW_HEIGHT = 38, MAX_ROWS = 7 };

typedef struct LogLayout {
    Rectangle opener, panel, close, record, edit, track;
    int rows;
} LogLayout;

static LogLayout Layout(Rectangle map)
{
    float width = fminf(520, GetScreenWidth() - 28);
    int rows = (GetScreenHeight() - 244) / ROW_HEIGHT;
    if (rows < 1) rows = 1;
    if (rows > MAX_ROWS) rows = MAX_ROWS;
    float height = fminf(208 + rows * ROW_HEIGHT, GetScreenHeight()-8);
    bool narrow = width < 360;
    float x = floorf((GetScreenWidth() - width) / 2);
    float y = floorf((GetScreenHeight() - height) / 2);
    return (LogLayout){
        .opener = MapLogButton(map),
        .panel = {x, y, width, height}, .rows = rows,
        .close = {x + width - (narrow ? 85 : 105), y + 13, narrow ? 67 : 87, 30},
        .record = {x + width - (narrow ? 112 : 141), y + 57, narrow ? 94 : 123, 32},
        .edit = {x + 18, y + height - 51, narrow ? 78 : 112, 33},
        .track = {x + width - (narrow ? 164 : 192), y + height - 51, narrow ? 146 : 174, 33}
    };
}

static Rectangle Row(LogLayout layout, int slot)
{
    return (Rectangle){ layout.panel.x + 18, layout.panel.y + 132 + slot * ROW_HEIGHT,
                        layout.panel.width - 36, ROW_HEIGHT - 3 };
}

static int Collect(const FieldLog *log, MapMarkerSurface surface, MapMarker *markers, int *index)
{
    int count = MapMarkersCollect(surface, markers, MAP_MARKERS_PER_SURFACE);
    *index = count - 1;
    for (int i = 0; i < count; ++i) {
        if (markers[i].id == log->selected) *index = i;
    }
    return count;
}

static int PageStart(int count, int index, int rows)
{
    return count - 1 - (count - 1 - index) / rows * rows;
}

FieldLogAction FieldLogUpdate(FieldLog *log, Rectangle map, FieldLogSite site,
                              const InputFrame *input, MapMarker *chosen)
{
    LogLayout layout = Layout(map);
    Vector2 mouse = {input->pointer.x, input->pointer.y};
    bool pressed = InputFrameButtonPressed(input, NULL, INPUT_BUTTON_LEFT, false);
    bool toggle = InputFrameKeyPressed(input, NULL, INPUT_KEY_J, false);
    if (!log->open) {
        if (!toggle && !(pressed && CheckCollisionPointRec(mouse, layout.opener)))
            return FIELD_LOG_PASS;
        log->open = true;
        log->result = FIELD_LOG_READY;
    } else if (toggle || InputFrameKeyPressed(input, NULL, INPUT_KEY_ESCAPE, false) ||
               (pressed && (CheckCollisionPointRec(mouse, layout.close) ||
                            !CheckCollisionPointRec(mouse, layout.panel)))) {
        log->open = false;
        return FIELD_LOG_HANDLED;
    } else if (InputFrameKeyPressed(input, NULL, INPUT_KEY_N, false) ||
               (pressed && CheckCollisionPointRec(mouse, layout.record))) {
        log->result = FieldLogRecord(site, &log->selected);
        return FIELD_LOG_HANDLED;
    }
    MapMarker markers[MAP_MARKERS_PER_SURFACE];
    int index;
    int count = Collect(log, site.surface, markers, &index);
    if (!count) {
        log->selected = 0;
        return FIELD_LOG_HANDLED;
    }
    int start = PageStart(count, index, layout.rows);
    float wheel = InputFrameWheel(input, NULL, false);
    if (wheel > 0 || InputFrameKeyPressed(input, NULL, INPUT_KEY_UP, false))
        index = (index + 1) % count;
    if (wheel < 0 || InputFrameKeyPressed(input, NULL, INPUT_KEY_DOWN, false))
        index = (index + count - 1) % count;
    for (int i = 0; pressed && i < layout.rows && start >= i; ++i) {
        if (CheckCollisionPointRec(mouse, Row(layout, i))) index = start - i;
    }
    log->selected = markers[index].id;
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_ENTER, false) ||
        (pressed && CheckCollisionPointRec(mouse, layout.track))) {
        *chosen = markers[index];
        log->open = false;
        return FIELD_LOG_TRACK;
    }
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_E, false) ||
        (pressed && CheckCollisionPointRec(mouse, layout.edit))) {
        *chosen = markers[index];
        log->open = false;
        return FIELD_LOG_EDIT;
    }
    return FIELD_LOG_HANDLED;
}

static const Color mint = { 119, 225, 189, 255 };
static const Color ink = { 17, 30, 32, 255 };

static void Button(Rectangle rect, const char *title, bool enabled, bool primary)
{
    Color fill = primary ? mint : (Color){48, 71, 73, 255};
    if (enabled && CheckCollisionPointRec(GetMousePosition(), rect))
        fill = primary ? (Color){165, 245, 213, 255} : (Color){70, 94, 96, 255};
    DrawRectangleRounded(rect, .27f, 4, enabled ? fill : Fade(fill, .35f));
    UiDrawText(title, (int)(rect.x + (rect.width - UiMeasureText(title, 15)) / 2),
               (int)(rect.y + (rect.height - 15) / 2), 15,
               enabled ? (primary ? ink : WHITE) : Fade(WHITE, .48f));
}

static void Fitted(const char *name, int x, int y, int width, int size, Color color)
{
    char text[MAP_MARKER_NAME_SIZE + 4];
    snprintf(text, sizeof(text), "%s", name);
    if (UiMeasureText(text, size) > width) {
        int remain = width - UiMeasureText("...", size);
        while (text[0] && UiMeasureText(text, size) > remain) MapMarkerNameBackspace(text);
        strcat(text, "...");
    }
    UiDrawText(text, x, y, size, color);
}

void FieldLogDraw(const FieldLog *log, Rectangle map, FieldLogSite site, Vector2 observer)
{
    LogLayout layout = Layout(map);
    if (!log->open) {
        Button(layout.opener, map.width < 245 ? "J" : "Field log  J", true, false);
        return;
    }
    Rectangle panel = layout.panel;
    int x = (int)panel.x + 18, y = (int)panel.y;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, .58f));
    DrawRectangleRounded(panel, .045f, 6, ink);
    DrawRectangleRoundedLinesEx(panel, .045f, 6, 1, Fade(mint, .55f));
    MapMarker markers[MAP_MARKERS_PER_SURFACE];
    int index;
    int count = Collect(log, site.surface, markers, &index);
    bool narrow = panel.width < 360;
    UiDrawText("Field log", x, y + 15, narrow ? 19 : 24, WHITE);
    UiDrawText(TextFormat("%d / %d", count, MAP_MARKERS_PER_SURFACE), x + (narrow ? 98 : 125),
               y + 21, 15, mint);
    Button(layout.close, "Back  J", true, false);
    char description[MAP_MARKER_NAME_SIZE];
    MapMarkerColor color;
    bool valid = FieldLogDescribe(site, description, &color);
    int caption = (int)layout.record.x-x-10;
    Fitted(valid ? description : "No layer at this point", x, y + 53,
           caption, narrow ? 15 : 17, valid ? WHITE : Fade(WHITE, .58f));
    static const char *const messages[] = {
        "Survey point", "Added to map", "Already recorded",
        "Choose another point", "Marker limit reached"
    };
    Fitted(messages[log->result], x, y + 78, caption, 14,
               log->result >= FIELD_LOG_MISSING ? ORANGE : mint);
    Button(layout.record, "Record  N", valid, true);
    DrawLine(x, y + 101, (int)(panel.x + panel.width - 18), y + 101, Fade(WHITE, .17f));
    UiDrawText(narrow ? "Arrows or wheel" : "NEWEST FIRST   /   Arrows or wheel",
               x, y + 109, 13, Fade(WHITE, .7f));
    if (!count) {
        UiDrawText(narrow ? "Record a point here." : "Record a point to find your way back.",
                   x, y + 140, 15, Fade(WHITE, .72f));
    } else {
        int start = PageStart(count, index, layout.rows);
        UiDrawText(TextFormat("%d of %d", count - index, count),
                   (int)(panel.x + panel.width - 86), y + 109, 13, mint);
        for (int i = 0; i < layout.rows && start >= i; ++i) {
            const MapMarker *marker = &markers[start - i];
            Rectangle rect = Row(layout, i);
            bool selected = start - i == index;
            bool target = marker->id == MapMarkersTargetId();
            bool hover = CheckCollisionPointRec(GetMousePosition(), rect);
            DrawRectangleRounded(rect, .17f, 4,
                                 Fade(mint, selected ? .22f : hover ? .13f : .045f));
            if (selected) DrawRectangleRec((Rectangle){rect.x, rect.y, 3, rect.height}, mint);
            int top = (int)rect.y + 9;
            DrawCircle(x + 19, top + 8, 5, MapMarkerColorValue(marker->color));
            if (target) DrawCircleLines(x + 19, top + 8, 9, WHITE);
            char course[40];
            FieldLogCourse(site.origin, observer, marker, course, sizeof(course));
            int left = (int)(rect.x + rect.width) - UiMeasureText(course, 15) - 12;
            Fitted(marker->name, x + 35, top, left - x - 47, 16, WHITE);
            UiDrawText(course, left, top + 1, 15, mint);
        }
    }
    Button(layout.edit, "Edit  E", count > 0, false);
    Button(layout.track, "Navigate  Enter", count > 0, true);
}
