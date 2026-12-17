#include "presentation/surface_globe.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static float AngleDistance(float a, float b)
{
    return fabsf(atan2f(sinf(a - b), cosf(a - b)));
}

static void TestCenterHit(void)
{
    Rectangle destination = { 100.0f, 40.0f, 240.0f, 240.0f };
    float longitude = 0.0f;
    float latitude = 0.0f;
    float cameraLongitude = -0.82f;
    float cameraLatitude = 0.31f;
    assert(SurfaceGlobeHitTest(
        destination, cameraLongitude, cameraLatitude,
        (Vector2){ 220.0f, 160.0f }, &longitude, &latitude));
    assert(AngleDistance(longitude, cameraLongitude) < 0.001f);
    assert(fabsf(latitude - cameraLatitude) < 0.001f);
}

static void TestEdgeAndOutsideHits(void)
{
    Rectangle destination = { 10.0f, 20.0f, 200.0f, 200.0f };
    float longitude = 0.0f;
    float latitude = 0.0f;
    assert(SurfaceGlobeHitTest(
        destination, 0.0f, 0.0f, (Vector2){ 110.0f, 34.0f },
        &longitude, &latitude));
    assert(latitude > 0.9f);
    assert(!SurfaceGlobeHitTest(
        destination, 0.0f, 0.0f, (Vector2){ 12.0f, 22.0f },
        &longitude, &latitude));
    assert(!SurfaceGlobeHitTest(
        destination, 0.0f, 0.0f, (Vector2){ 400.0f, 400.0f },
        &longitude, &latitude));
}

static void TestCompassAndDateLine(void)
{
    Rectangle rect = { 10, 20, 200, 200 };
    float lon, lat;
    assert(SurfaceGlobeHitTest(rect, 0, 0, (Vector2){ 135, 95 }, &lon, &lat));
    assert(lon > 0.0f && lat > 0.0f);
    assert(SurfaceGlobeHitTest(rect, PI - 0.02f, 1.2f,
                              (Vector2){ 130, 120 }, &lon, &lat));
    assert(lon < -1.0f && lat > 1.0f);
}

static void TestRaisedPins(void)
{
    Rectangle rect = { 10, 20, 200, 200 };
    Vector2 screen;
    assert(SurfaceGlobeProjectMarker(rect, 0, 0, 0, 0, &screen));
    assert(fabsf(screen.x - 110) < 0.01f && fabsf(screen.y - 120) < 0.01f);
    assert(SurfaceGlobeProjectMarker(rect, PI - 0.03f, 1.2f,
                                     -PI + 0.05f, 1.25f, &screen));
    assert(screen.x > 110 && screen.y < 120);
    assert(!SurfaceGlobeProjectMarker(rect, 0, 0, PI, 0, &screen));
    assert(!SurfaceGlobeProjectMarker(rect, 0, 0, NAN, 0, &screen));
    // A pin at the limb protrudes past the silhouette of the unit sphere.
    assert(SurfaceGlobeProjectMarker(rect, 0, 0, 1.35f, 0, &screen));
    assert(!SurfaceGlobeHitTest(rect, 0, 0, screen, NULL, NULL));
    assert(!SurfaceGlobeProjectMarker(rect, 0, 0, 1.9f, 0, &screen));
}

int main(void)
{
    TestCenterHit();
    TestCompassAndDateLine();
    TestRaisedPins();
    TestEdgeAndOutsideHits();
    puts("surface globe tests passed");
    return 0;
}
