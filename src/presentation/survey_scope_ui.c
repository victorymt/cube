#include "presentation/survey_scope_ui.h"

#include "gameplay/map_markers.h"
#include "presentation/render_ui.h"
#include "raymath.h"

#include <math.h>

static void Label(const char *text, int x, int y, int size, Color ink)
{
    int width = UiMeasureText(text, size);
    DrawRectangle(x-width/2-12, y-6, width+24, size+12, (Color){5, 16, 23, 224});
    UiDrawText(text, x-width/2, y, size, ink);
}

static void Direction(const SurveySignal *signal, Vector2 centre, float radius,
                      float focal, Color ink)
{
    Vector3 ray = signal->direction;
    Vector2 offset = {ray.x, -ray.y};
    float lateral = Vector2Length(offset);
    if (ray.z > 0 && focal*lateral < radius*ray.z) {
        Vector2 p = Vector2Add(centre, Vector2Scale(offset, focal/ray.z));
        DrawPolyLinesEx(p, 4, 10, 0, 4, (Color){0, 12, 20, 200});
        DrawPolyLinesEx(p, 4, 10, 0, 2, ink);
    } else {
        Vector2 axis = lateral > .0001f ? Vector2Normalize(offset) : (Vector2){1,0};
        Vector2 normal = {-axis.y, axis.x};
        Vector2 tip = Vector2Add(centre, Vector2Scale(axis, radius));
        Vector2 base = Vector2Subtract(tip, Vector2Scale(axis, 17));
        for (int side = -1; side <= 1; side += 2) {
            Vector2 wing = Vector2Add(base, Vector2Scale(normal, 10*side));
            DrawLineEx(tip, wing, 6, (Color){0, 12, 20, 200});
            DrawLineEx(tip, wing, 3, ink);
        }
    }
}

void DrawSurveyScope(const SurveyScope *scope, float fov)
{
    if (!scope->active) {
        if (scope->hint) {
            const char *hint = "RADIO SIGNAL   [T] SURVEY";
            Label(hint, GetScreenWidth()-28-UiMeasureText(hint,15)/2, 24, 15,
                  (Color){255, 201, 114, 255});
        }
        return;
    }
    int w = GetScreenWidth(), h = GetScreenHeight();
    Vector2 centre = {w*.5f, h*.5f};
    float radius = fminf(w, h)*.435f;
    float focal = h*.5f/tanf(fov*.5f*DEG2RAD);
    const SurveySignal *s = &scope->signal;
    Color ink = s->locked ? (Color){85, 247, 213, 255} : (Color){255, 201, 114, 255};
    Color pale = {199, 229, 232, 255};
    DrawRing(centre, radius, hypotf(w, h), 0, 360, 160, (Color){2, 10, 15, 228});
    DrawRing(centre, radius-2, radius, 0, 360, 160, Fade(pale, .8f));
    for (int i = 0; i < 60; ++i) {
        float a = i*6*DEG2RAD;
        Vector2 d = {sinf(a), cosf(a)};
        DrawLineEx(Vector2Add(centre, Vector2Scale(d, radius-4)),
                   Vector2Add(centre, Vector2Scale(d, radius-(i%5 ? 10 : 19))),
                   i%5 ? 1 : 2, Fade(pale, .85f));
    }
    float lockRadius = focal*tanf(SURVEY_LOCK_DEGREES*DEG2RAD);
    for (int i = 0; i < 4; ++i) {
        DrawRing(centre, lockRadius-1, lockRadius+2, i*90-16, i*90+16, 15, BLACK);
        DrawRing(centre, lockRadius, lockRadius+1, i*90-16, i*90+16, 15, ink);
    }
    DrawCircleV(centre, 3, BLACK);
    DrawCircleV(centre, 1.5f, pale);
    if (s->present) Direction(s, centre, radius-31, focal, ink);
    int font = w < 640 ? 13 : 17;
    Label(TextFormat("SURVEY   %.0fX     [T] CLOSE", SURVEY_MAGNIFICATION),
          w/2, h/2-radius+38, font, pale);
    const char *readout = "NO RADIO SIGNAL   /   SEEK HIGH GROUND";
    if (s->present) {
        char distance[24];
        MapFormatDistance(distance, sizeof(distance), s->range);
        readout = s->locked ? TextFormat("RADIO LOCK   %s   %s   [H] MARK", MonumentName(s->kind), distance)
                            : TextFormat("RADIO   %s   CENTRE SIGNAL", distance);
    }
    Label(readout, w/2, h/2+radius-38-font, font, ink);
}
