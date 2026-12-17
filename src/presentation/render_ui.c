#include "presentation/render.h"
#include "presentation/render_ui.h"
#include "presentation/render_debug_hud_internal.h"
#include "core/game_notice.h"
#include "raymath.h"
#include "rlgl.h"
#include "world/block_atlas.h"
#include "world/chunks.h"
#include "gameplay/inventory.h"
#include "gameplay/map_markers.h"
#include "world/block_types.h"
#include "gameplay/interaction.h"
#include "space/planet_material.h"
#include "presentation/planet_renderer.h"
#include "space/planet_surface.h"
#include "world/terrain.h"
#include "space/space_query.h"
#include "space/space_state.h"
#include "space/space_units.h"
#include "world/world_environment.h"
#include "gameplay/ship.h"
#include "presentation/audio.h"
#include "core/perf.h"
#include "presentation/render_sort.h"
#include "presentation/world_lighting.h"
#include "presentation/world_renderer.h"

#include <math.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_FONT_PATH "assets/fonts/FSEX302-alt.ttf"
#define UI_FONT_BASE_SIZE 32
#define UI_CJK_FONT_PATH "assets/fonts/NotoSansCJKsc-Regular.otf"
#define UI_CJK_CODEPOINTS_PATH "assets/fonts/cjk-common.txt"
#define UI_CJK_FONT_BASE_SIZE 28

static Font uiFont = { 0 };
static bool uiFontReady = false;
static Font uiCjkFont = { 0 };
static bool uiCjkFontReady = false;

void UiFontShutdown(void)
{
    if (uiFontReady) UnloadFont(uiFont);
    if (uiCjkFontReady) UnloadFont(uiCjkFont);
    DebugHudFontShutdown();
    uiFont = (Font){ 0 };
    uiFontReady = false;
    uiCjkFont = (Font){ 0 };
    uiCjkFontReady = false;
}

static void UiAssetPaths(const char *relative, char *applicationPath,
                         size_t applicationPathSize, const char **paths)
{
    if (!applicationPath || applicationPathSize == 0u || !paths) return;
    applicationPath[0] = '\0';
    const char *applicationDirectory = GetApplicationDirectory();
    if (applicationDirectory) {
        size_t length = strlen(applicationDirectory);
        const char *separator = length > 0 && applicationDirectory[length - 1] == '/'
                                    ? "" : "/";
        snprintf(applicationPath, applicationPathSize, "%s%s%s",
                 applicationDirectory, separator, relative);
    }
    paths[0] = relative;
    paths[1] = applicationPath;
}

static const char *UiFirstExistingPath(const char *relative,
                                       char *applicationPath,
                                       size_t applicationPathSize)
{
    const char *paths[2] = { 0 };
    UiAssetPaths(relative, applicationPath, applicationPathSize, paths);
    for (int i = 0; i < 2; i++) {
        if (paths[i] && paths[i][0] != '\0' && FileExists(paths[i])) {
            return paths[i];
        }
    }
    return NULL;
}

void UiFontInit(void)
{
    UiFontShutdown();

    char applicationPath[512] = { 0 };
    const char *paths[2] = { 0 };
    UiAssetPaths(UI_FONT_PATH, applicationPath, sizeof(applicationPath), paths);
    for (int i = 0; i < 2; i++) {
        if (!paths[i] || paths[i][0] == '\0' || !FileExists(paths[i])) continue;
        Font loaded = LoadFontEx(paths[i], UI_FONT_BASE_SIZE, NULL, 0);
        if (!IsFontValid(loaded) || loaded.texture.id == 0 ||
            loaded.texture.id == GetFontDefault().texture.id) continue;
        uiFont = loaded;
        uiFontReady = true;
        SetTextureFilter(uiFont.texture, TEXTURE_FILTER_POINT);
        break;
    }
    if (!uiFontReady) {
        TraceLog(LOG_WARNING, "UI: Fixedsys font was not found; using default font");
    }

    char cjkFontApplicationPath[512] = { 0 };
    char codepointsApplicationPath[512] = { 0 };
    const char *cjkFontPath = UiFirstExistingPath(
        UI_CJK_FONT_PATH, cjkFontApplicationPath,
        sizeof(cjkFontApplicationPath));
    const char *codepointsPath = UiFirstExistingPath(
        UI_CJK_CODEPOINTS_PATH, codepointsApplicationPath,
        sizeof(codepointsApplicationPath));
    if (cjkFontPath && codepointsPath) {
        char *text = LoadFileText(codepointsPath);
        int codepointCount = 0;
        int *codepoints = text ? LoadCodepoints(text, &codepointCount) : NULL;
        if (codepoints && codepointCount > 0) {
            Font loaded = LoadFontEx(cjkFontPath, UI_CJK_FONT_BASE_SIZE,
                                     codepoints, codepointCount);
            if (IsFontValid(loaded) && loaded.texture.id != 0u &&
                loaded.texture.id != GetFontDefault().texture.id) {
                uiCjkFont = loaded;
                uiCjkFontReady = true;
                SetTextureFilter(uiCjkFont.texture, TEXTURE_FILTER_BILINEAR);
            }
        }
        if (codepoints) UnloadCodepoints(codepoints);
        if (text) UnloadFileText(text);
    }
    if (!uiCjkFontReady) {
        TraceLog(LOG_WARNING, "UI: Noto CJK fallback font was not loaded");
    }
    DebugHudFontInit(cjkFontPath);
}

static Font UiCodepointFont(int codepoint)
{
    if (codepoint > 127 && uiCjkFontReady) return uiCjkFont;
    return uiFontReady ? uiFont : GetFontDefault();
}

static float UiCodepointAdvance(Font font, int codepoint, float fontSize)
{
    GlyphInfo glyph = GetGlyphInfo(font, codepoint);
    float advance = glyph.advanceX > 0
        ? (float)glyph.advanceX : (float)glyph.image.width;
    if (advance <= 0.0f) advance = (float)font.baseSize * 0.5f;
    return advance * fontSize / (float)font.baseSize;
}

int UiMeasureText(const char *text, int fontSize)
{
    if (!text) return 0;
    float width = 0.0f;
    float maximum = 0.0f;
    for (int offset = 0; text[offset] != '\0';) {
        int bytes = 0;
        int codepoint = GetCodepointNext(text + offset, &bytes);
        if (bytes <= 0) bytes = 1;
        offset += bytes;
        if (codepoint == '\n') {
            maximum = fmaxf(maximum, width);
            width = 0.0f;
            continue;
        }
        width += UiCodepointAdvance(UiCodepointFont(codepoint), codepoint,
                                    (float)fontSize);
    }
    return (int)ceilf(fmaxf(maximum, width));
}

static void DrawUiTextLayer(const char *text, int x, int y, int fontSize,
                            Color color)
{
    if (!text) return;
    Vector2 position = { (float)x, (float)y };
    float lineStart = position.x;
    for (int offset = 0; text[offset] != '\0';) {
        int bytes = 0;
        int codepoint = GetCodepointNext(text + offset, &bytes);
        if (bytes <= 0) bytes = 1;
        offset += bytes;
        if (codepoint == '\n') {
            position.x = lineStart;
            position.y += (float)fontSize * 1.45f;
            continue;
        }
        Font font = UiCodepointFont(codepoint);
        DrawTextCodepoint(font, codepoint, position, (float)fontSize, color);
        position.x += UiCodepointAdvance(font, codepoint, (float)fontSize);
    }
}

void UiDrawText(const char *text, int x, int y, int fontSize, Color color)
{
    DrawUiTextLayer(text, x + 1, y + 2, fontSize, Fade(BLACK, 0.92f));
    DrawUiTextLayer(text, x, y, fontSize, color);
}

static float NormalizeHudHeading(float heading)
{
    if (!isfinite(heading)) return 0.0f;
    heading = fmodf(heading, 360.0f);
    return heading < 0.0f ? heading + 360.0f : heading;
}

float HudHeadingFromYaw(float yawRadians)
{
    return NormalizeHudHeading(180.0f - yawRadians * RAD2DEG);
}

const char *HudHeadingDirection(float headingDegrees)
{
    static const char *directions[] = {
        "N", "NE", "E", "SE", "S", "SW", "W", "NW"
    };
    float heading = NormalizeHudHeading(headingDegrees);
    int octant = (int)floorf((heading + 22.5f) / 45.0f) % 8;
    return directions[octant];
}

static int HudRoundedHeading(float headingDegrees)
{
    return (int)floorf(NormalizeHudHeading(headingDegrees) + 0.5f) % 360;
}

void HudFormatStatusLine(char *buffer, size_t bufferSize,
                         Vector3 playerPosition, float yaw, float pitch,
                         float dayTime)
{
    if (!buffer || bufferSize == 0u) return;
    float heading = HudHeadingFromYaw(yaw);
    int pitchDegrees = isfinite(pitch) ? (int)lroundf(pitch * RAD2DEG) : 0;
    float normalizedTime = isfinite(dayTime) ? fmodf(dayTime, 1.0f) : 0.0f;
    if (normalizedTime < 0.0f) normalizedTime += 1.0f;
    int hour = (int)(normalizedTime * 24.0f) % 24;
    snprintf(buffer, bufferSize,
             "XYZ %d %d %d   %s %03d   P%+03d   %02d:00",
             (int)floorf(playerPosition.x),
             (int)floorf(playerPosition.y),
             (int)floorf(playerPosition.z),
             HudHeadingDirection(heading), HudRoundedHeading(heading),
             pitchDegrees, hour);
}

static void DrawShipHudLamp(int x, int y, Color color, const char *label)
{
    DrawCircle(x, y, 5.0f, Fade(BLACK, 0.90f));
    DrawCircle(x, y, 3.0f, color);
    DrawCircleLines(x, y, 5.0f, Fade(color, 0.55f));
    UiDrawText(label, x + 10, y - 7, 14, Fade(WHITE, 0.88f));
}

static void DrawShipHeadingTape(Rectangle tape, float heading, Color accent)
{
    float centerX = tape.x + tape.width * 0.5f;
    float baseline = tape.y + tape.height - 8.0f;
    DrawLine((int)tape.x, (int)baseline,
             (int)(tape.x + tape.width), (int)baseline,
             Fade(WHITE, 0.24f));

    for (int offset = -45; offset <= 45; offset += 15) {
        float x = centerX + (float)offset * tape.width / 90.0f;
        float tickHeight = offset % 30 == 0 ? 8.0f : 5.0f;
        DrawLine((int)x, (int)(baseline - tickHeight),
                 (int)x, (int)baseline, Fade(WHITE, 0.56f));
    }

    DrawTriangle((Vector2){ centerX, tape.y + 3.0f },
                 (Vector2){ centerX - 5.0f, tape.y + 10.0f },
                 (Vector2){ centerX + 5.0f, tape.y + 10.0f }, accent);
    const char *headingText = TextFormat("HDG %03d", HudRoundedHeading(heading));
    int headingWidth = UiMeasureText(headingText, 15);
    UiDrawText(headingText, (int)(centerX - (float)headingWidth * 0.5f),
               (int)tape.y + 9, 15, accent);
}

void HudFormatFlightEta(char *text, size_t size, float seconds)
{
    if (!text || !size) return;
    if (!(seconds > 0) || !isfinite(seconds)) {
        snprintf(text, size, "--:--");
        return;
    }
    // Round up so that a fast final approach never reads as already there.
    int total = (int)ceilf(fminf(seconds, 999 * 3600));
    if (total < 3600) snprintf(text, size, "%02d:%02d", total / 60, total % 60);
    else snprintf(text, size, "%dH %02dM", total / 3600, total / 60 % 60);
}

static void DrawFlightWaypoint(const MapFlightGuidance *nav, int x, int y, int w)
{
    const Color pale = {206,230,234,255}, amber = {255,193,97,255};
    Color pin = MapMarkerColorValue(nav->target.color);
    char range[24], name[MAP_MARKER_NAME_SIZE + 4], eta[24];
    MapFormatDistance(range, sizeof(range), nav->distance);
    HudFormatFlightEta(eta, sizeof(eta), nav->etaSeconds);
    int rangeX = x + w - 13 - UiMeasureText(range, 15);
    snprintf(name, sizeof(name), "%s", nav->target.name);
    int available = rangeX - x - 40;
    if (UiMeasureText(name, 15) > available) {
        available -= UiMeasureText("...", 15);
        while (name[0] && UiMeasureText(name, 15) > available) MapMarkerNameBackspace(name);
        strcat(name, "...");
    }
    DrawLine(x+12, y, x+w-12, y, Fade(pale, .26f));
    DrawCircle(x+17, y+17, 4.0f, pin);
    UiDrawText(name, x+29, y+9, 15, WHITE);
    UiDrawText(range, rangeX, y+9, 15, pale);

    if (!nav->hasBearing) {
        UiDrawText(nav->overhead ? "OVER TARGET" : "ANTIPODE", x+13, y+31, 14, pale);
        return;
    }
    float turn = nav->turnRadians * RAD2DEG;
    // The tape covers +/-45 degrees. Pin the cue to its nearest edge for
    // targets outside the tape and keep the full angle in the readout.
    float cue = x + w*.5f + Clamp(turn, -45, 45) * (w-28)/90;
    DrawTriangle((Vector2){cue,y-14}, (Vector2){cue-5,y-6}, (Vector2){cue+5,y-6}, pin);
    const char *direction = fabsf(turn) < .5f ? "AHEAD" :
        TextFormat("%s %.0f", turn > 0 ? "RIGHT" : "LEFT", fabsf(turn));
    UiDrawText(direction, x+13, y+31, 14, pale);
    UiDrawText(TextFormat("ETA %s", eta), x+166, y+31, 14, pale);
    UiDrawText(TextFormat("CLOSE %+.1f M/S", nav->closingSpeed), x+13, y+52, 14, pale);
    if (ShipLandingAssistActive()) return;
    if (ShipAutopilotActive()) UiDrawText("G  CANCEL", x+166, y+52, 14, pale);
    else if (nav->brakeNow && !ShipSurfaceBraking()) UiDrawText("BRAKE NOW", x+166, y+52, 14, amber);
    else if (ShipGetFuel() > 0) UiDrawText("G  AUTOPILOT", x+166, y+52, 14, pale);
}

static void DrawApproach(const ShipApproach *scan, int x, int y, int w)
{
    const Color pale = {206,230,234,255}, amber = {255,193,97,255}, cyan = {114,232,222,255};
    const Color danger = {255,133,112,255};
    DrawLine(x+12, y, x+w-12, y, Fade(pale, .26f));
    const char *clearance = scan->below == FLIGHT_SOLID ? TextFormat("GAP %.1f M", scan->clearance) :
                            scan->below == FLIGHT_CLEAR ? TextFormat("GAP >%d M", SHIP_SCAN_METRES) :
                            scan->below == FLIGHT_PENDING ? "GAP PENDING" : "GAP --";
    UiDrawText(clearance, x+13, y+8, 15, scan->below == FLIGHT_PENDING ? amber : WHITE);
    UiDrawText(TextFormat("DRIFT %.1f M/S", scan->drift), x+166, y+8, 14, pale);
    if (ShipLandingAssistActive()) {
        UiDrawText(TextFormat("DOWN %.1f M/S", scan->descent), x+13, y+30, 14, cyan);
        UiDrawText("U  CANCEL", x+166, y+30, 14, cyan);
    } else if (scan->path == FLIGHT_PENDING) {
        UiDrawText("PATH PENDING", x+13, y+30, 14, amber);
    } else if (scan->path == FLIGHT_SOLID && scan->landing != SHIP_LANDING_READY) {
        Color alert = scan->brakeNow ? danger : amber;
        const char *hit = scan->drift == 0 && scan->descent > 0 ?
                          TextFormat("DOWN %.1f M/S", scan->descent) :
                          TextFormat("HIT %.1f M", scan->impactDistance);
        UiDrawText(hit, x+13, y+30, 14, alert);
        const char *action = scan->brakeNow ? (ShipSurfaceBraking() ? "BRAKING" : "SHIFT BRAKE") :
                             scan->impactSeconds > 99 ? "IN >99 S" :
                             TextFormat("IN %.1f S", scan->impactSeconds);
        UiDrawText(action, x+166, y+30, 14, alert);
    } else if (scan->pad == FLIGHT_PAD_WET) {
        UiDrawText("LIQUID  /  NO ASSIST", x+13, y+30, 14, amber);
    } else if (scan->landing == SHIP_LANDING_READY) {
        UiDrawText("LANDING READY", x+13, y+30, 14, cyan);
        UiDrawText("E  DISEMBARK", x+166, y+30, 14, cyan);
    } else if (scan->landing == SHIP_LANDING_BLOCKED) {
        UiDrawText("NO LANDING  /  CHECK SITE", x+13, y+30, 14, amber);
    } else if (scan->landing == SHIP_LANDING_SLOW_DOWN) {
        UiDrawText("BRAKE TO LAND", x+13, y+30, 14, amber);
    } else if (scan->pad == FLIGHT_PAD_READY && !ShipAutopilotActive() && ShipGetFuel() > 0) {
        UiDrawText("PAD CLEAR", x+13, y+30, 14, cyan);
        UiDrawText("U  LAND", x+166, y+30, 14, cyan);
    } else if (scan->pad == FLIGHT_PAD_BLOCKED) {
        UiDrawText("UNEVEN OR BLOCKED", x+13, y+30, 14, amber);
    } else {
        UiDrawText(TextFormat("SCAN %d M", SHIP_SCAN_METRES), x+13, y+30, 14, pale);
        if (scan->path == FLIGHT_CLEAR)
            UiDrawText(TextFormat("PATH %.1f M", scan->pathRange), x+166, y+30, 14, pale);
        else if (scan->pathRange == 0)
            UiDrawText("HOVER", x+166, y+30, 14, pale);
    }
}

static void DrawSurfaceInstruments(const ShipHudState *hud)
{
    const Color pale={206,230,234,255}, amber={255,193,97,255}, cyan={114,232,222,255};
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    int w = sw < 680 ? 296 : 310, x = sw-w-(sw < 680 ? 8 : 14), y = 14;
    bool compact = sh < 430 || sw < 640;
    const MapFlightGuidance *nav = &hud->waypoint;
    int extra = !nav->target.id ? 0 : nav->hasBearing ? 73 : 52;
    const ShipApproach *scan = &hud->approach;
    bool approach = scan->active && (scan->below != FLIGHT_CLEAR ||
                                     scan->path == FLIGHT_SOLID || scan->path == FLIGHT_PENDING);
    int instruments = compact ? 68 : 183;
    Rectangle panel={x,y,w,instruments+extra+(approach ? 53 : 0)};
    bool alert=ShipWaitingForTerrain() || ShipHullContact();
    const char *mode=ShipWaitingForTerrain() ? "TERRAIN PENDING" :
                     ShipHullContact() ? "CONTACT" : ShipSurfaceBraking() ? "BRAKING" :
                     ShipLandingAssistActive() ? TextFormat("LAND  %s", TextToUpper(ShipLandingAssistPhase())) :
                     ShipAutopilotActive() ? TextFormat("AUTO  %s", TextToUpper(ShipAutopilotPhase())) :
                     hud->cruising ? "CRUISE" : ShipFlightAssistEnabled() ? "ASSIST" : "MANEUVER";
    DrawRectangleRounded(panel,.045f,5,(Color){8,20,26,200});
    DrawRectangleRoundedLinesEx(panel,.045f,5,1.0f,Fade(pale,.32f));
    Color accent=alert || ShipSurfaceBraking() ? amber : cyan;
    DrawShipHudLamp(x+17,y+17,accent,mode);
    UiDrawText(TextFormat("FUEL %3.0f%%",ShipGetFuel()),x+219,y+10,14,
               ShipGetFuel()<20 ? amber : pale);
    DrawLine(x+12,y+32,x+w-12,y+32,Fade(pale,.26f));
    if (compact) {
        UiDrawText(TextFormat("%.1f M/S",hud->speed),x+13,y+40,14,accent);
        UiDrawText(TextFormat("ALT %.0f M",hud->altitude),x+166,y+40,14,WHITE);
        if (nav->target.id) DrawFlightWaypoint(nav, x, y+instruments, w);
        if (approach) DrawApproach(scan, x, y+instruments+extra, w);
        return;
    }
    UiDrawText("SPEED   M/S",x+13,y+41,13,Fade(pale,.8f));
    UiDrawText("ALT   M ASL",x+166,y+41,13,Fade(pale,.8f));
    UiDrawText(TextFormat(hud->speed<10 ? "%.1f" : "%.0f",hud->speed),
               x+12,y+54,30,accent);
    UiDrawText(TextFormat("%.0f",hud->altitude),x+165,y+54,30,WHITE);
    UiDrawText(TextFormat("SET %4.0f M/S",hud->targetSpeed),x+13,y+91,14,pale);
    UiDrawText(TextFormat("V/S %+5.1f M/S",hud->climb),x+166,y+91,14,pale);
    UiDrawText(TextFormat("STOP %.0f M",hud->brakingDistance),x+13,y+112,14,amber);
    UiDrawText(TextFormat("TRIP %.2f KM",ShipSurfaceDistance()/1000),x+166,y+112,14,pale);
    DrawShipHeadingTape((Rectangle){x+14,y+133,w-28,43},hud->heading,accent);
    if (nav->target.id) DrawFlightWaypoint(nav, x, y+183, w);
    if (approach) DrawApproach(scan, x, y+183+extra, w);
}

void DrawShipHud(const ShipHudState *hud)
{
    if (!hud) return;
    if (hud->surfaceFlight) {
        DrawSurfaceInstruments(hud);
        return;
    }
    int sw = GetScreenWidth();
    float panelWidth = fminf(500.0f, (float)sw - 24.0f);
    Rectangle panel = {
        (float)sw - panelWidth - 12.0f, 12.0f, panelWidth, 276.0f
    };
    const Color cyan = { 137, 217, 235, 255 };
    const Color amber = { 255, 198, 76, 255 };
    const Color green = { 123, 218, 157, 255 };
    const Color red = { 238, 100, 82, 255 };
    DrawRectangleRounded(panel, 0.035f, 6, (Color){ 12, 18, 22, 224 });
    DrawRectangleRoundedLinesEx(panel, 0.035f, 6, 1.5f,
                                Fade(cyan, 0.42f));

    int left = (int)panel.x + 16;
    int top = (int)panel.y;
    bool assist = ShipFlightAssistEnabled();
    Color modeColor = hud->warping ? cyan :
                      (hud->supercruising ? amber :
                       (hud->approaching ? green :
                        (hud->cruising ? cyan : (assist ? green : amber))));
    const char *driveMode = hud->driveMode ? hud->driveMode : "MANEUVER";

    UiDrawText("FLIGHT COMPUTER", left, top + 10, 15, Fade(cyan, 0.82f));
    int modeWidth = UiMeasureText(driveMode, 14) + 20;
    DrawShipHudLamp((int)(panel.x + panel.width) - modeWidth - 8,
                    top + 19, modeColor, driveMode);
    DrawLine(left, top + 36, (int)(panel.x + panel.width) - 16, top + 36,
             Fade(cyan, 0.24f));

    int rightColumn = (int)(panel.x + panel.width * 0.56f);
    bool physicalUnits = WorldIsSpaceActive();
    double displayedSpeed = physicalUnits
        ? SpaceUnitsGameVelocityToKilometersPerSecond(hud->speed)
        : hud->speed;
    UiDrawText(physicalUnits ? "REL VELOCITY" : "VELOCITY",
               left, top + 45, 13, Fade(WHITE, 0.50f));
    const char *speedText = physicalUnits
        ? TextFormat("%.2f", displayedSpeed)
        : TextFormat("%.0f", displayedSpeed);
    UiDrawText(speedText, left, top + 57, 34, modeColor);
    int speedWidth = UiMeasureText(speedText, 34);
    UiDrawText(physicalUnits ? "KM/S" : "BLK/S",
               left + speedWidth + 8, top + 72, 13,
               Fade(WHITE, 0.52f));

    const char *altitudeLabel = physicalUnits && !hud->nearPlanet
        ? "LOCAL Y"
        : (hud->subsurface ? "SUBSURFACE" :
           (hud->nearPlanet ? "SURFACE ALT" : "ALTITUDE"));
    double displayedAltitude = physicalUnits && hud->nearPlanet
        ? SpaceUnitsGameDistanceToKilometers(hud->altitude)
        : hud->altitude;
    UiDrawText(altitudeLabel,
               rightColumn, top + 45, 13, Fade(WHITE, 0.50f));
    const char *altitudeText = physicalUnits && hud->nearPlanet
        ? TextFormat("%.3g", displayedAltitude)
        : TextFormat("%.0f", displayedAltitude);
    UiDrawText(altitudeText, rightColumn, top + 60, 28,
               Fade(WHITE, 0.94f));
    int altitudeWidth = UiMeasureText(altitudeText, 28);
    UiDrawText(physicalUnits && hud->nearPlanet ? "KM" :
                   (physicalUnits ? "U" : "BLK"),
               rightColumn + altitudeWidth + 7, top + 72, 13,
               Fade(WHITE, 0.52f));

    DrawShipHeadingTape(
        (Rectangle){ panel.x + 16.0f, panel.y + 96.0f,
                     panel.width - 32.0f, 43.0f },
        hud->heading, amber);

    float fuelRatio = Clamp(ShipGetFuel() / SHIP_MAX_FUEL, 0.0f, 1.0f);
    Color fuelColor = fuelRatio > 0.20f ? amber : red;
    UiDrawText("FUEL", left, top + 146, 13, Fade(WHITE, 0.54f));
    UiDrawText(TextFormat("%03.0f%%", fuelRatio * 100.0f), left + 42,
               top + 145, 15, fuelColor);
    Rectangle fuelTrack = {
        panel.x + 16.0f, panel.y + 166.0f,
        panel.width * 0.48f - 22.0f, 7.0f
    };
    DrawRectangleRec(fuelTrack, Fade(WHITE, 0.13f));
    Rectangle fuelFill = fuelTrack;
    fuelFill.width *= fuelRatio;
    DrawRectangleRec(fuelFill, fuelColor);

    char environment[64];
    if (hud->submerged) {
        snprintf(environment, sizeof(environment), "%s",
                 hud->subsurface ? "AQUIFER" : "SUBMERGED");
    } else if (hud->atmosphere >= 0.0f) {
        snprintf(environment, sizeof(environment), "ATM %03.0f%%",
                 Clamp(hud->atmosphere, 0.0f, 100.0f));
    } else {
        snprintf(environment, sizeof(environment), "%s",
                 hud->nearPlanet ? "SURFACE REF" : "VACUUM");
    }
    UiDrawText("ENV", rightColumn, top + 146, 13, Fade(WHITE, 0.54f));
    UiDrawText(environment, rightColumn + 34, top + 145, 15,
               hud->submerged ? cyan :
               (hud->atmosphere > 70.0f ? amber : cyan));

    char gravity[128];
    if (ShipHasGravityPrimary()) {
        snprintf(gravity, sizeof(gravity), "GRAV %s  %.3g/%.3g AU",
                 ShipGravityPrimaryName(),
                 ShipGravityPrimaryDistance() /
                     (float)SPACE_UNITS_GAME_DISTANCE_PER_AU,
                 ShipGravitySphereOfInfluence() /
                     (float)SPACE_UNITS_GAME_DISTANCE_PER_AU);
    } else {
        snprintf(gravity, sizeof(gravity), "GRAV INTERPLANETARY");
    }

    char navigation[160];
    if (ShipHasNavigationTarget()) {
        const char *targetKind = ShipNavigationTargetIsSystem() ? "SYS" :
                                                                  "PLANET";
        const char *route = hud->warping ? "INTERSTELLAR WARP" :
                            (hud->supercruising ? "SUPERCRUISE" :
                             (hud->approaching ? "APPROACH" : "LOCK"));
        snprintf(navigation, sizeof(navigation), "%s // %s // %s",
                 targetKind, ShipNavigationTargetName(), route);
    } else {
        snprintf(navigation, sizeof(navigation), "SYS // %s // NO TARGET",
                 hud->systemName ? hud->systemName : "---");
    }
    double setSpeed = physicalUnits
        ? SpaceUnitsGameVelocityToKilometersPerSecond(hud->targetSpeed)
        : hud->targetSpeed;
    double closingSpeed = physicalUnits
        ? SpaceUnitsGameVelocityToKilometersPerSecond(hud->closingSpeed)
        : hud->closingSpeed;
    char propulsion[160];
    snprintf(propulsion, sizeof(propulsion), "SET %.2f %s  CLOSE %.2f %s",
             setSpeed, physicalUnits ? "KM/S" : "BLK/S",
             closingSpeed, physicalUnits ? "KM/S" : "BLK/S");
    char guidance[160];
    snprintf(guidance, sizeof(guidance), "BRAKE %.3g AU  ETA %s",
             hud->brakingDistance /
                 (float)SPACE_UNITS_GAME_DISTANCE_PER_AU,
             hud->etaSeconds > 0.0f && isfinite(hud->etaSeconds)
                 ? TextFormat("%.0f S", hud->etaSeconds)
                 : "---");

    int statusFont = 14;
    int statusWidth = (int)panel.width - 32;
    while (statusFont > 11 &&
           (UiMeasureText(propulsion, statusFont) > statusWidth ||
            UiMeasureText(guidance, statusFont) > statusWidth ||
            UiMeasureText(gravity, statusFont) > statusWidth ||
            UiMeasureText(navigation, statusFont) > statusWidth)) statusFont--;
    UiDrawText(propulsion, left, top + 180, statusFont, Fade(WHITE, 0.72f));
    UiDrawText(guidance, left, top + 200, statusFont, Fade(WHITE, 0.60f));
    UiDrawText(gravity, left, top + 220, statusFont, Fade(WHITE, 0.60f));
    UiDrawText(navigation, left, top + 242, statusFont,
               ShipHasNavigationTarget() ? modeColor : Fade(WHITE, 0.76f));
}

static const char *ShipLocatorReturnHint(WorldDimension dimension)
{
    switch (dimension) {
    case WORLD_DIMENSION_HOME: return "return to Homeworld";
    case WORLD_DIMENSION_PLANET: return "travel to that planet";
    case WORLD_DIMENSION_SPACE: return "launch into space";
    case WORLD_DIMENSION_NETHER: return "enter the Nether";
    default: return "return to its location";
    }
}

void DrawShipLocator(const Camera3D *camera, const ShipLocatorTarget *target)
{
    if (!camera || !target || target->status == SHIP_LOCATOR_TARGET_NONE) return;

    const Color accent = (Color){ 255, 198, 76, 255 };
    if (target->status == SHIP_LOCATOR_TARGET_REMOTE) {
        int screenWidth = GetScreenWidth();
        if (screenWidth <= 64) return;
        char text[128];
        snprintf(text, sizeof(text), "SHIP  %s  |  %s", target->location,
                 ShipLocatorReturnHint(target->dimension));
        int fontSize = 17;
        int maxWidth = screenWidth - 32;
        while (fontSize > 12 && UiMeasureText(text, fontSize) + 28 > maxWidth) {
            fontSize--;
        }
        if (UiMeasureText(text, fontSize) + 28 > maxWidth) {
            snprintf(text, sizeof(text), "SHIP  %.24s", target->location);
            while (strlen(text) > 4u &&
                   UiMeasureText(text, fontSize) + 28 > maxWidth) {
                text[strlen(text) - 1u] = '\0';
            }
        }
        int width = fminf((float)(UiMeasureText(text, fontSize) + 28),
                          (float)maxWidth);
        Rectangle bar = {
            ((float)screenWidth - (float)width) * 0.5f,
            18.0f,
            (float)width,
            34.0f
        };
        DrawRectangleRounded(bar, 0.08f, 5, Fade(BLACK, 0.76f));
        DrawRectangleRoundedLinesEx(bar, 0.08f, 5, 1.0f, Fade(accent, 0.68f));
        UiDrawText(text, (int)bar.x + 12, (int)bar.y + 8, fontSize, accent);
        return;
    }

    Vector3 cameraForward = Vector3Normalize(
        Vector3Subtract(camera->target, camera->position));
    Vector3 toTarget = Vector3Subtract(target->position, camera->position);
    bool behind = Vector3DotProduct(cameraForward, toTarget) <= 0.0f;
    Vector2 projected = GetWorldToScreen(target->position, *camera);
    ShipLocatorMarkerLayout layout = ShipLocatorMarkerLayoutEvaluate(
        projected, behind, GetScreenWidth(), GetScreenHeight(), 54.0f);
    if (!layout.visible) return;

    if (layout.onScreen) {
        DrawCircleV(layout.position, 13.0f, Fade(BLACK, 0.68f));
        DrawCircleLines((int)layout.position.x, (int)layout.position.y,
                        12.0f, accent);
        DrawTriangle(
            (Vector2){ layout.position.x, layout.position.y - 7.0f },
            (Vector2){ layout.position.x - 6.0f, layout.position.y + 6.0f },
            (Vector2){ layout.position.x + 6.0f, layout.position.y + 6.0f },
            accent);
    } else {
        Vector2 perpendicular = {
            -layout.direction.y,
            layout.direction.x
        };
        DrawTriangle(
            Vector2Add(layout.position, Vector2Scale(layout.direction, 13.0f)),
            Vector2Add(layout.position, Vector2Scale(perpendicular, 7.0f)),
            Vector2Subtract(layout.position, Vector2Scale(perpendicular, 7.0f)),
            accent);
    }

    char shipRange[24];
    MapFormatDistance(shipRange, sizeof(shipRange), target->distance);
    const char *label = TextFormat("SHIP  %s", shipRange);
    int fontSize = 16;
    int labelWidth = UiMeasureText(label, fontSize);
    int labelX = (int)(layout.position.x - (float)labelWidth * 0.5f);
    int labelY = (int)layout.position.y + 17;
    labelX = (int)Clamp((float)labelX, 10.0f,
                        (float)GetScreenWidth() - (float)labelWidth - 10.0f);
    labelY = (int)Clamp((float)labelY, 10.0f,
                        (float)GetScreenHeight() - 24.0f);
    UiDrawText(label, labelX, labelY, fontSize, accent);
}

static Vector2 MapNavigationEdgePosition(Vector2 direction, float margin)
{
    float screenWidth = (float)GetScreenWidth();
    float screenHeight = (float)GetScreenHeight();
    Vector2 center = { screenWidth * 0.5f, screenHeight * 0.5f };
    float halfWidth = fmaxf(20.0f, center.x - margin);
    float halfHeight = fmaxf(20.0f, center.y - margin);
    float horizontal = fabsf(direction.x) > 0.0001f
        ? halfWidth / fabsf(direction.x) : INFINITY;
    float vertical = fabsf(direction.y) > 0.0001f
        ? halfHeight / fabsf(direction.y) : INFINITY;
    return Vector2Add(center, Vector2Scale(direction,
                                            fminf(horizontal, vertical)));
}

void DrawMapNavigation(Vector3 playerPosition, float playerYaw)
{
    if (!WorldIsSurfaceActive()) return;
    MapMarkerSurface surface = {
        .dimension = WorldCurrentDimension(),
        .surfaceId = WorldCurrentSurfaceId()
    };
    MapMarker target;
    if (!MapMarkersTargetOnSurface(surface, &target)) return;

    double ox = WorldSurfaceMapOriginX(), oz = WorldSurfaceMapOriginZ();
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(
        ox + playerPosition.x, oz + playerPosition.z);
    SurfaceMapProjection to = SurfaceProjectMapCoordinates(ox + target.x, oz + target.z);
    float bearing, distance;
    if (!MapMarkerGreatCircle(from.longitude, from.latitude, to.longitude, to.latitude,
                              &bearing, &distance)) return;

    float relative = atan2f(sinf(bearing - playerYaw),
                            cosf(bearing - playerYaw));
    Vector2 direction = { sinf(relative), -cosf(relative) };
    Vector2 position = MapNavigationEdgePosition(direction, 88.0f);
    Vector2 perpendicular = { direction.y, -direction.x };
    Color accent = MapMarkerColorValue(target.color);
    DrawCircleV(position, 16.0f, Fade(BLACK, 0.72f));
    DrawTriangle(
        Vector2Add(position, Vector2Scale(direction, 12.0f)),
        Vector2Add(Vector2Subtract(position, Vector2Scale(direction, 6.0f)),
                   Vector2Scale(perpendicular, 8.0f)),
        Vector2Subtract(Vector2Subtract(position, Vector2Scale(direction, 6.0f)),
                        Vector2Scale(perpendicular, 8.0f)),
        accent);
    DrawCircleLines((int)position.x, (int)position.y, 15.0f,
                    Fade(accent, 0.82f));

    char name[MAP_MARKER_NAME_SIZE];
    snprintf(name, sizeof(name), "%s", target.name);
    char label[MAP_MARKER_NAME_SIZE + 32];
    int fontSize = 16;
    char range[24];
    MapFormatDistance(range, sizeof(range), distance);
    snprintf(label, sizeof(label), "%s  %s", name, range);
    int maximumWidth = GetScreenWidth() - 32;
    while (fontSize > 12 && UiMeasureText(label, fontSize) > maximumWidth) {
        fontSize--;
    }
    while (name[0] != '\0' && UiMeasureText(label, fontSize) > maximumWidth) {
        MapMarkerNameBackspace(name);
        snprintf(label, sizeof(label), "%s...  %s", name, range);
    }
    int labelWidth = UiMeasureText(label, fontSize);
    Vector2 labelCenter = Vector2Subtract(
        position, Vector2Scale(direction, 36.0f));
    int labelX = (int)(labelCenter.x - (float)labelWidth * 0.5f);
    int labelY = (int)labelCenter.y - fontSize / 2;
    labelX = (int)Clamp((float)labelX, 10.0f,
                        (float)GetScreenWidth() - (float)labelWidth - 10.0f);
    labelY = (int)Clamp((float)labelY, 10.0f,
                        (float)GetScreenHeight() - 26.0f);
    Rectangle background = {
        (float)labelX - 7.0f, (float)labelY - 4.0f,
        (float)labelWidth + 14.0f, (float)fontSize + 10.0f
    };
    DrawRectangleRec(background, Fade(BLACK, 0.72f));
    DrawRectangleLinesEx(background, 1.0f, Fade(accent, 0.54f));
    UiDrawText(label, labelX, labelY, fontSize, WHITE);
}

void DrawCrosshair(int screenWidth, int screenHeight)
{
    int cx = screenWidth / 2;
    int cy = screenHeight / 2;
    DrawLine(cx - 9, cy, cx - 3, cy, WHITE);
    DrawLine(cx + 3, cy, cx + 9, cy, WHITE);
    DrawLine(cx, cy - 9, cx, cy - 3, WHITE);
    DrawLine(cx, cy + 3, cx, cy + 9, WHITE);
}

void DrawHotbar(const BlockType *hotbar, int selectedIndex)
{
    int sw = GetScreenWidth();
    int y = GetScreenHeight() - 72;
    int slot = 50;
    int gap = 8;
    int total = HOTBAR_SIZE * slot + (HOTBAR_SIZE - 1) * gap;
    int x0 = sw / 2 - total / 2;

    for (int i = 0; i < HOTBAR_SIZE; i++) {
        BlockType block = hotbar[i];
        Rectangle rect = { (float)(x0 + i * (slot + gap)), (float)y, (float)slot, (float)slot };
        DrawRectangleRounded(rect, 0.12f, 6, Fade(BLACK, i == selectedIndex ? 0.72f : 0.45f));
        DrawRectangleRoundedLinesEx(rect, 0.12f, 6, i == selectedIndex ? 3.0f : 1.0f,
                                    i == selectedIndex ? WHITE : Fade(WHITE, 0.35f));

        BlockTexture texture = TextureForBlockFace(block, 2);
        Rectangle source = AtlasSourceRect(texture);
        Rectangle dest = { rect.x + 14.0f, rect.y + 11.0f, 22.0f, 22.0f };
        DrawTexturePro(ChunksBlockAtlas(), source, dest, Vector2Zero(), 0.0f,
                       WHITE);
        DrawRectangleLines((int)rect.x + 14, (int)rect.y + 11, 22, 22, Fade(BLACK, 0.35f));
        UiDrawText(i == 9 ? "0" : TextFormat("%d", i + 1), (int)rect.x + 6, (int)rect.y + 31, 14, Fade(WHITE, 0.85f));
        int count = InventoryCount(block);
        const char *countText = TextFormat("%d", count);
        int countFont = count >= 100 ? 11 : 13;
        int countWidth = UiMeasureText(countText, countFont);
        UiDrawText(countText, (int)(rect.x + rect.width - 5.0f - (float)countWidth), (int)rect.y + 31, countFont,
                 count > 0 ? WHITE : Fade((Color){ 238, 100, 82, 255 }, 0.9f));
    }

    BlockType selected = hotbar[selectedIndex];
    unsigned fraction = InventoryRemainder(selected);
    const char *label = fraction ? TextFormat("%s  x%d + %.1f%%", BlockName(selected),
        InventoryCount(selected), 100.0 * fraction / INVENTORY_VOLUME_PER_BLOCK) :
        TextFormat("%s  x%d", BlockName(selected), InventoryCount(selected));
    UiDrawText(label, x0, y - 24, 18, WHITE);
}

void DrawStatusHUD(Vector3 playerPosition, float yaw, float pitch,
                   float dayTime, bool autoSaveEnabled)
{
    char status[128];
    HudFormatStatusLine(status, sizeof(status), playerPosition, yaw, pitch,
                        dayTime);
    UiDrawText(status, 15, GetScreenHeight() - 32, 17, Fade(BLACK, 0.92f));
    UiDrawText(status, 14, GetScreenHeight() - 34, 17, Fade(WHITE, 0.9f));
    const char *saveText = TextFormat(
        "Auto-save: %s", autoSaveEnabled ? "60s" : "off");
    UiDrawText(saveText, 15, GetScreenHeight() - 14, 15,
               Fade(BLACK, 0.92f));
    UiDrawText(saveText, 14, GetScreenHeight() - 16, 15,
               Fade(WHITE, 0.65f));
}

int HotbarKeyToIndex(void)
{
    if (IsKeyPressed(KEY_ZERO)) return 9;
    for (int i = 0; i < 9 && i < HOTBAR_SIZE; i++) {
        if (IsKeyPressed(KEY_ONE + i)) return i;
    }
    return -1;
}

void DrawCenteredText(const char *text, int y, int fontSize, Color color)
{
    int width = UiMeasureText(text, fontSize);
    UiDrawText(text, GetScreenWidth() / 2 - width / 2, y, fontSize, color);
}

static bool DrawMenuButtonWithInput(Rectangle rect, const char *label,
                                    bool primary,
                                    const UiPointerSnapshot *input)
{
    bool hovered = input && UiPointInRect(input->position, rect);
    Color fill = primary ? (Color){ 68, 142, 90, 255 } : (Color){ 38, 45, 53, 255 };
    Color hoverFill = primary ? (Color){ 83, 164, 104, 255 } : (Color){ 52, 61, 70, 255 };

    DrawRectangleRounded(rect, 0.08f, 8, hovered ? hoverFill : fill);
    DrawRectangleRoundedLinesEx(rect, 0.08f, 8, 2.0f, hovered ? WHITE : Fade(WHITE, 0.55f));

    int fontSize = 24;
    int textWidth = UiMeasureText(label, fontSize);
    UiDrawText(label, (int)(rect.x + rect.width * 0.5f - textWidth * 0.5f),
             (int)(rect.y + rect.height * 0.5f - fontSize * 0.5f), fontSize, WHITE);

    return hovered && UiPointerPressed(input, INPUT_BUTTON_LEFT);
}

bool DrawMenuButton(Rectangle rect, const char *label, bool primary)
{
    Vector2 mouse = GetMousePosition();
    UiPointerSnapshot input = {
        .position = { mouse.x, mouse.y },
        .pressed = { IsMouseButtonPressed(MOUSE_BUTTON_LEFT) }
    };
    return DrawMenuButtonWithInput(rect, label, primary, &input);
}

static bool DrawTerrainOptionWithInput(Rectangle rect, const char *title,
                                       const char *subtitle, bool selected,
                                       const UiPointerSnapshot *input)
{
    bool hovered = input && UiPointInRect(input->position, rect);
    Color fill = selected ? (Color){ 45, 105, 78, 255 } : (Color){ 35, 44, 52, 255 };
    if (hovered && !selected) fill = (Color){ 45, 56, 66, 255 };

    DrawRectangleRounded(rect, 0.07f, 8, fill);
    DrawRectangleRoundedLinesEx(rect, 0.07f, 8, selected ? 3.0f : 1.5f,
                                selected ? (Color){ 224, 241, 202, 255 } : Fade(WHITE, 0.42f));

    UiDrawText(title, (int)rect.x + 18, (int)rect.y + 13, 22, WHITE);
    UiDrawText(subtitle, (int)rect.x + 18, (int)rect.y + 43, 15, Fade(WHITE, 0.72f));
    return hovered && UiPointerPressed(input, INPUT_BUTTON_LEFT);
}

bool DrawTerrainOption(Rectangle rect, const char *title, const char *subtitle,
                       bool selected)
{
    Vector2 mouse = GetMousePosition();
    UiPointerSnapshot input = {
        .position = { mouse.x, mouse.y },
        .pressed = { IsMouseButtonPressed(MOUSE_BUTTON_LEFT) }
    };
    return DrawTerrainOptionWithInput(rect, title, subtitle, selected, &input);
}

void StartPageUiReset(StartPageUiState *state, uint32_t selectedSeed)
{
    if (!state) return;
    *state = (StartPageUiState){ .displayedSeed = selectedSeed };
    snprintf(state->seedText, sizeof(state->seedText), "%u", selectedSeed);
}

void StartPageUiSync(StartPageUiState *state, uint32_t selectedSeed)
{
    if (!state) return;
    if (state->seedText[0] == '\0') {
        StartPageUiReset(state, selectedSeed);
        return;
    }
    if (!state->seedFocused && state->displayedSeed != selectedSeed) {
        snprintf(state->seedText, sizeof(state->seedText), "%u", selectedSeed);
        state->displayedSeed = selectedSeed;
    }
}

StartPageUiLayout StartPageUiLayoutFor(int screenWidth, int screenHeight)
{
    StartPageUiLayout layout = {
        .screenWidth = screenWidth,
        .screenHeight = screenHeight
    };
    const int tileSize = 54;
    const int gap = 10;
    int total = HOTBAR_SIZE * tileSize + (HOTBAR_SIZE - 1) * gap;
    int x0 = screenWidth / 2 - total / 2;
    int previewY = screenHeight / 2 - 82;
    for (int index = 0; index < HOTBAR_SIZE; index++) {
        layout.previewTiles[index] = (Rectangle){
            (float)(x0 + index * (tileSize + gap)), (float)previewY,
            (float)tileSize, (float)tileSize
        };
    }
    layout.varied = (Rectangle){ screenWidth / 2 - 252.0f,
                                 screenHeight / 2 + 6.0f, 240.0f, 72.0f };
    layout.flat = (Rectangle){ screenWidth / 2 + 12.0f,
                               screenHeight / 2 + 6.0f, 240.0f, 72.0f };
    layout.seed = (Rectangle){ screenWidth / 2 - 252.0f,
                               screenHeight / 2 + 106.0f, 356.0f, 48.0f };
    layout.random = (Rectangle){ screenWidth / 2 + 116.0f,
                                 screenHeight / 2 + 106.0f, 136.0f, 48.0f };
    layout.start = (Rectangle){ screenWidth / 2 - 130.0f,
                                screenHeight / 2 + 170.0f, 260.0f, 54.0f };
    layout.quit = (Rectangle){ screenWidth / 2 - 130.0f,
                               screenHeight / 2 + 236.0f, 260.0f, 48.0f };
    return layout;
}

static bool StartPageSeedValid(const StartPageUiState *state,
                               uint32_t *outSeed)
{
    if (!state || state->seedText[0] == '\0') return false;
    char *end = NULL;
    unsigned long long parsed = strtoull(state->seedText, &end, 10);
    if (!end || *end != '\0' || parsed == 0 || parsed > UINT32_MAX) {
        return false;
    }
    if (outSeed) *outSeed = (uint32_t)parsed;
    return true;
}

UiEventResult StartPageUiHandleEvent(StartPageUiState *state,
                                     bool *startGame, bool *quitGame,
                                     TerrainMode *selectedTerrain,
                                     uint32_t *selectedSeed,
                                     const StartPageUiLayout *layout,
                                     const InputFrame *frame,
                                     const InputEvent *event)
{
    if (!state || !layout || !frame || !event || !selectedTerrain ||
        !selectedSeed) {
        return UI_EVENT_IGNORED;
    }
    if (event->type == INPUT_EVENT_NONE) return UI_EVENT_IGNORED;
    StartPageUiSync(state, *selectedSeed);

    if (event->type == INPUT_EVENT_BUTTON_DOWN &&
        event->button == INPUT_BUTTON_LEFT) {
        bool onSeed = UiPointInRect(event->point, layout->seed);
        state->seedFocused = onSeed;
        if (onSeed) return UI_EVENT_HANDLED;
        if (UiPointInRect(event->point, layout->varied)) {
            *selectedTerrain = TERRAIN_VARIED;
            return UI_EVENT_HANDLED;
        }
        if (UiPointInRect(event->point, layout->flat)) {
            *selectedTerrain = TERRAIN_FLAT;
            return UI_EVENT_HANDLED;
        }
        if (UiPointInRect(event->point, layout->random)) {
            uint32_t randomSeed =
                ((uint32_t)GetRandomValue(0, 0xffff) << 16) |
                (uint32_t)GetRandomValue(0, 0xffff);
            if (randomSeed == 0) randomSeed = DEFAULT_WORLD_SEED;
            *selectedSeed = randomSeed;
            state->displayedSeed = randomSeed;
            snprintf(state->seedText, sizeof(state->seedText), "%u",
                     randomSeed);
            state->seedFocused = false;
            return UI_EVENT_HANDLED;
        }
        if (UiPointInRect(event->point, layout->start) &&
            StartPageSeedValid(state, selectedSeed) && startGame) {
            *startGame = true;
            return UI_EVENT_HANDLED;
        }
        if (UiPointInRect(event->point, layout->quit) && quitGame) {
            *quitGame = true;
            return UI_EVENT_HANDLED;
        }
        return UI_EVENT_CONSUMED;
    }

    if (event->type == INPUT_EVENT_TEXT_INPUT) {
        if (state->seedFocused && event->codepoint >= '0' &&
            event->codepoint <= '9') {
            size_t length = strlen(state->seedText);
            if (length + 1u < sizeof(state->seedText)) {
                state->seedText[length] = (char)event->codepoint;
                state->seedText[length + 1u] = '\0';
                StartPageSeedValid(state, selectedSeed);
            }
            return UI_EVENT_HANDLED;
        }
        return UI_EVENT_CONSUMED;
    }

    if (event->type == INPUT_EVENT_KEY_DOWN) {
        if (state->seedFocused && event->key == INPUT_KEY_BACKSPACE) {
            size_t length = strlen(state->seedText);
            if (length > 0u) state->seedText[length - 1u] = '\0';
            StartPageSeedValid(state, selectedSeed);
            return UI_EVENT_HANDLED;
        }
        if (event->key == INPUT_KEY_ENTER &&
            StartPageSeedValid(state, selectedSeed) && startGame) {
            *startGame = true;
            return UI_EVENT_HANDLED;
        }
        if (event->key == INPUT_KEY_ESCAPE && quitGame) {
            *quitGame = true;
            return UI_EVENT_HANDLED;
        }
        if (event->key == INPUT_KEY_TAB) {
            state->seedFocused = !state->seedFocused;
            return UI_EVENT_HANDLED;
        }
        return UI_EVENT_CONSUMED;
    }

    if (event->type == INPUT_EVENT_POINTER_MOVE ||
        event->type == INPUT_EVENT_BUTTON_UP ||
        event->type == INPUT_EVENT_WHEEL ||
        event->type == INPUT_EVENT_KEY_UP ||
        event->type == INPUT_EVENT_FILE_DROP) {
        return UI_EVENT_CONSUMED;
    }
    return UI_EVENT_CONSUMED;
}

void DrawStartPage(const StartPageUiState *state,
                   const StartPageUiLayout *layout,
                   const UiPointerSnapshot *pointer,
                   TerrainMode selectedTerrain, uint32_t selectedSeed)
{
    if (!state || !layout) return;
    int sw = layout->screenWidth;
    int sh = layout->screenHeight;
    InputPoint mouse = pointer ? pointer->position : (InputPoint){ 0 };

    ClearBackground((Color){ 96, 157, 213, 255 });
    DrawRectangleGradientV(0, 0, sw, sh, (Color){ 99, 166, 221, 255 },
                           (Color){ 58, 91, 78, 255 });

    BlockType previewBlocks[HOTBAR_SIZE] = {
        BLOCK_GRASS, BLOCK_DIRT, BLOCK_STONE, BLOCK_WOOD, BLOCK_PLANK,
        BLOCK_BRICK, BLOCK_SAND, BLOCK_SNOW, BLOCK_GLASS, BLOCK_WATER
    };
    DrawCenteredText("Voxelcraft", sh / 2 - 190, 64, WHITE);
    DrawCenteredText("Infinite block world", sh / 2 - 116, 24,
                     Fade(WHITE, 0.86f));
    for (int index = 0; index < HOTBAR_SIZE; index++) {
        Rectangle tile = layout->previewTiles[index];
        BlockTexture texture = TextureForBlockFace(previewBlocks[index], 2);
        DrawRectangleRounded((Rectangle){ tile.x - 4.0f, tile.y - 4.0f,
                                          tile.width + 8.0f,
                                          tile.height + 8.0f },
                             0.08f, 6, Fade(BLACK, 0.22f));
        DrawTexturePro(ChunksBlockAtlas(), AtlasSourceRect(texture), tile,
                       Vector2Zero(), 0.0f, WHITE);
        DrawRectangleLinesEx(tile, 2.0f, Fade(WHITE, 0.48f));
    }

    UiPointerSnapshot drawPointer = { .position = { mouse.x, mouse.y } };
    DrawTerrainOptionWithInput(layout->varied, "Varied",
                               "Rolling hills and trees",
                               selectedTerrain == TERRAIN_VARIED,
                               &drawPointer);
    DrawTerrainOptionWithInput(layout->flat, "Flat",
                               "Plain with image import",
                               selectedTerrain == TERRAIN_FLAT,
                               &drawPointer);

    uint32_t parsedSeed = 0;
    bool validSeed = StartPageSeedValid(state, &parsedSeed);
    DrawMenuButtonWithInput(layout->random, "Random", false, &drawPointer);
    DrawMenuButtonWithInput(layout->start, validSeed ? "Start" :
                            "Enter a valid seed", validSeed, &drawPointer);
    DrawMenuButtonWithInput(layout->quit, "Quit", false, &drawPointer);

    UiDrawText("World seed", (int)layout->seed.x, (int)layout->seed.y - 22,
               16, Fade(WHITE, 0.78f));
    DrawRectangleRounded(layout->seed, 0.07f, 8,
                         (Color){ 28, 35, 42, 255 });
    DrawRectangleRoundedLinesEx(
        layout->seed, 0.07f, 8, 2.0f,
        validSeed ? (state->seedFocused ? WHITE : Fade(WHITE, 0.48f))
                  : (Color){ 230, 92, 82, 255 });
    UiDrawText(state->seedText, (int)layout->seed.x + 15,
               (int)layout->seed.y + 12, 22, WHITE);
    if (state->seedFocused) {
        int caretX = (int)layout->seed.x + 15 +
                     UiMeasureText(state->seedText, 22);
        DrawRectangle(caretX + 2, (int)layout->seed.y + 11, 2, 25,
                      Fade(WHITE, 0.9f));
    }
    DrawCenteredText(TextFormat("Seed %u", selectedSeed), sh - 32, 16,
                     Fade(WHITE, 0.68f));
}

void DrawHelpPanel(bool floating, bool cursorReleased, int viewDistance)
{
    int x = 18;
    int y = 18;
    int w = 430;
    int h = 422;
    DrawRectangleRounded((Rectangle){ (float)x, (float)y, (float)w, (float)h }, 0.05f, 6, Fade(BLACK, 0.68f));
    UiDrawText("Voxelcraft", x + 14, y + 12, 24, WHITE);
    UiDrawText("WASD move    Shift sprint    Space jump/swim", x + 14, y + 48, 17, RAYWHITE);
    UiDrawText("LMB break    RMB place    MMB pick block", x + 14, y + 73, 17, RAYWHITE);
    UiDrawText("F float    Ctrl down (float)    Wheel hotbar", x + 14, y + 98, 17, RAYWHITE);
    UiDrawText("Tab mouse    M star map/warp    L locate ship", x + 14, y + 123, 17, RAYWHITE);
    UiDrawText("N scan organism    B biology atlas", x + 14, y + 148, 17, RAYWHITE);
    UiDrawText("RMB album    T telescope    H mark signal", x + 14, y + 173, 17, RAYWHITE);
    UiDrawText("Esc pause    F6 day/night    O orbit paths", x + 14, y + 198, 17, RAYWHITE);
    UiDrawText("F2 photo  F4 view  F5 save  F9 load  F10 shot", x + 14, y + 223, 17, RAYWHITE);
    UiDrawText(TextFormat("Fly above y=%.0f to reach space", SPACE_ENTER_Y),
             x + 14, y + 248, 17, RAYWHITE);
    UiDrawText("Break collects; place consumes blocks", x + 14, y + 273, 15, RAYWHITE);
    UiDrawText("Ship: RMB enter, Q lock planet, G navigate/cancel", x + 14, y + 297, 15, RAYWHITE);
    UiDrawText("WASD thrust, X cruise, F assist, E exit", x + 14, y + 321, 15, RAYWHITE);
    UiDrawText("1-0 blocks    [ ] distance    Flat: I import image", x + 14, y + 345, 15, RAYWHITE);
    UiDrawText("Planet: C scanner, break cores for discoveries", x + 14, y + 369, 15, RAYWHITE);
    const char *mode = ShipIsDriving() ? "Ship" : (floating ? "Floating" : "Walking");
    UiDrawText(TextFormat("%s    %s    View %d    FPS %d", mode,
                          cursorReleased ? "Mouse free" : "Mouse locked", viewDistance, GetFPS()),
               x + 14, y + 397, 16, Fade(RAYWHITE, 0.9f));
}

void DrawCursorReleasedOverlay(void)
{
    const char *text = "Mouse released - press Tab to return";
    int fontSize = 20;
    int width = UiMeasureText(text, fontSize) + 28;
    int x = GetScreenWidth() / 2 - width / 2;
    int y = GetScreenHeight() - 132;
    Rectangle rect = { (float)x, (float)y, (float)width, 46.0f };
    DrawRectangleRounded(rect, 0.08f, 8, Fade(BLACK, 0.58f));
    DrawRectangleRoundedLinesEx(rect, 0.08f, 8, 1.5f, Fade(WHITE, 0.42f));
    UiDrawText(text, x + 14, y + 13, fontSize, WHITE);
}

void DrawImportStatus(void)
{
    float timer = GameNoticeRemaining();
    if (timer <= 0.0f) return;

    const char *message = GameNoticeCurrent();
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    bool flying = ShipIsDriving() && HomeWorldSurfaceIsActive();
    bool compact = flying && (sw < 640 || sh < 430);
    int fontSize = 18, padding = 12;
    while (fontSize > 10 && UiMeasureText(message, fontSize) > sw-2*padding-10) --fontSize;
    int width = UiMeasureText(message, fontSize) + 2*padding;
    int x = (sw-width)/2, y = 18;
    if (flying && x+width > sw-336) {
        if (width < sw-348) x = 10;
        else y = sh-(compact ? 34 : 92);
    }
    int height = fontSize+12;
    Rectangle rect = {x,y,width,height};
    DrawRectangleRounded(rect, 0.08f, 8, Fade(BLACK, 0.54f));
    DrawRectangleRoundedLinesEx(rect, 0.08f, 8, 1.5f, Fade(WHITE, 0.38f));
    UiDrawText(message, x+padding, y+6, fontSize, WHITE);
}

const char *VisiblePathTail(const char *path, int maxWidth, int fontSize)
{
    if (UiMeasureText(path, fontSize) <= maxWidth) return path;

    const char *tail = path;
    int available = maxWidth - UiMeasureText("...", fontSize);
    while (*tail && UiMeasureText(tail, fontSize) > available) tail++;
    return tail;
}

void DrawImportDialog(const ImportDialog *dialog,
                      const ImportDialogUiLayout *layout,
                      const UiPointerSnapshot *pointer)
{
    if (!dialog || !dialog->open || !layout) return;

    int sw = layout->screenWidth;
    int sh = layout->screenHeight;
    Rectangle panel = layout->panel;
    Rectangle input = layout->input;

    DrawRectangle(0, 0, sw, sh, Fade(BLACK, 0.42f));
    DrawRectangleRounded(panel, 0.04f, 8, (Color){ 30, 38, 45, 245 });
    DrawRectangleRoundedLinesEx(panel, 0.04f, 8, 2.0f, Fade(WHITE, 0.45f));

    UiDrawText("Import image as blocks", (int)panel.x + 30, (int)panel.y + 24, 28, WHITE);
    UiDrawText("Flat mode only. PNG, JPG, BMP, TGA, GIF, QOI, PSD, HDR.",
             (int)panel.x + 30, (int)panel.y + 62, 16, Fade(WHITE, 0.72f));

    DrawRectangleRounded(input, 0.05f, 8, (Color){ 15, 20, 25, 255 });
    DrawRectangleRoundedLinesEx(input, 0.05f, 8, 2.0f, (Color){ 98, 160, 115, 255 });

    const char *shown = dialog->path[0] ? VisiblePathTail(dialog->path, (int)input.width - 44, 20) : "";
    int textX = (int)input.x + 16;
    if (dialog->path[0] && shown != dialog->path) {
        UiDrawText("...", textX, (int)input.y + 13, 20, Fade(WHITE, 0.85f));
        textX += UiMeasureText("...", 20);
    }
    UiDrawText(shown, textX, (int)input.y + 13, 20, dialog->path[0] ? WHITE : Fade(WHITE, 0.38f));

    if (((int)(GetTime() * 2.0) % 2) == 0) {
        int cursorX = textX + UiMeasureText(shown, 20) + 2;
        DrawLine(cursorX, (int)input.y + 11, cursorX, (int)input.y + 35, WHITE);
    }

    const char *modeText = TextFormat("Mode: %s  (Tab toggles)",
                                      dialog->relief ? "Grayscale relief" : "Flat color");
    int modeWidth = UiMeasureText(modeText, 18);
    UiDrawText(modeText, sw / 2 - modeWidth / 2, (int)panel.y + 140, 18, WHITE);

    DrawMenuButtonWithInput(layout->minus, "-", false, pointer);
    DrawMenuButtonWithInput(layout->plus, "+", false, pointer);

    const char *precisionText = TextFormat("Precision: max %d blocks per side (min 16)", dialog->maxBlocks);
    int precisionWidth = UiMeasureText(precisionText, 18);
    UiDrawText(precisionText, sw / 2 - precisionWidth / 2, (int)panel.y + 174, 18, WHITE);

    UiDrawText("Type path or Ctrl+V paste. Tab mode. [ ] adjusts. Enter imports. Esc cancels.",
             (int)panel.x + 30, (int)panel.y + 218, 16, Fade(WHITE, 0.76f));
}
