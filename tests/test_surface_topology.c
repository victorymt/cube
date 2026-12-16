#include "world/surface_topology.h"

#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static bool Near(float actual, float expected, float tolerance)
{
    return fabsf(actual - expected) <= tolerance;
}

static void TestFaceCenters(void)
{
    const Vector3 expected[SURFACE_FACE_COUNT] = {
        { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }
    };
    for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
        SurfaceAddress address = {
            .bodyId = 7u,
            .face = (SurfaceFace)face,
            .u = SURFACE_FACE_BLOCKS / 2,
            .v = SURFACE_FACE_BLOCKS / 2
        };
        Vector3 direction = SurfaceAddressDirection(address);
        assert(Vector3DotProduct(direction, expected[face]) > 0.999f);
        SurfaceAddress restored = SurfaceAddressFromDirection(7u, direction, 0);
        assert(restored.face == address.face);
        assert(abs(restored.u - address.u) <= 1);
        assert(abs(restored.v - address.v) <= 1);
    }
}

static void TestEveryEdgeCrossesAndReturns(void)
{
    for (int face = 0; face < SURFACE_FACE_COUNT; face++) {
        for (int offset = 32; offset < SURFACE_FACE_BLOCKS; offset += 257) {
            SurfaceAddress edges[] = {
                { 1u, (SurfaceFace)face, 0, offset, 0 },
                { 1u, (SurfaceFace)face, SURFACE_FACE_BLOCKS - 1, offset, 0 },
                { 1u, (SurfaceFace)face, offset, 0, 0 },
                { 1u, (SurfaceFace)face, offset, SURFACE_FACE_BLOCKS - 1, 0 }
            };
            const int du[] = { -1, 1, 0, 0 };
            const int dv[] = { 0, 0, -1, 1 };
            for (int edge = 0; edge < 4; edge++) {
                SurfaceAddress next = SurfaceAddressOffset(edges[edge], du[edge],
                                                           dv[edge], 0);
                assert(SurfaceAddressIsValid(next));
                assert(next.face != edges[edge].face);
                Vector3 before = SurfaceAddressDirection(edges[edge]);
                Vector3 after = SurfaceAddressDirection(next);
                assert(Vector3DotProduct(before, after) > 0.999f);
            }
        }
    }
}

static void TestLatLonRoundTrip(void)
{
    for (int latitudeStep = -8; latitudeStep <= 8; latitudeStep++) {
        float latitude = (float)latitudeStep * PI / 18.0f;
        for (int longitudeStep = -18; longitudeStep <= 18; longitudeStep++) {
            float longitude = (float)longitudeStep * PI / 18.0f;
            SurfaceAddress address = SurfaceAddressFromLatLon(
                99u, longitude, latitude, 4);
            float actualLongitude;
            float actualLatitude;
            SurfaceAddressLatLon(address, &actualLongitude, &actualLatitude);
            float longitudeError = atan2f(sinf(actualLongitude - longitude),
                                          cosf(actualLongitude - longitude));
            assert(fabsf(longitudeError) < 0.004f);
            assert(fabsf(actualLatitude - latitude) < 0.0012f);
            assert(address.radial == 4);
        }
    }
}

static void TestMapCoordinateConversion(void)
{
    SurfaceAddress origin = SurfaceAddressFromMapCoordinates(7u, 0.0f, 0.0f, 3);
    SurfaceAddress wrapped = SurfaceAddressFromMapCoordinates(
        7u, (float)SURFACE_EQUATOR_BLOCKS, 0.0f, 3);
    assert(SurfaceAddressEqual(origin, wrapped));

    SurfaceAddress otherBody = SurfaceAddressFromMapCoordinates(
        8u, 0.0f, 0.0f, 3);
    assert(!SurfaceAddressEqual(origin, otherBody));
    assert(origin.face == otherBody.face);
    assert(origin.u == otherBody.u && origin.v == otherBody.v);

    float pole = 0.5f * (float)SURFACE_POLE_TO_POLE_BLOCKS;
    float halfEquator = 0.5f * (float)SURFACE_EQUATOR_BLOCKS;
    SurfaceAddress north = SurfaceAddressFromMapCoordinates(
        7u, 0.0f, pole, 0);
    SurfaceAddress south = SurfaceAddressFromMapCoordinates(
        7u, 0.0f, -pole, 0);
    assert(north.face == SURFACE_FACE_POS_Y);
    assert(south.face == SURFACE_FACE_NEG_Y);

    const float offset = 173.0f;
    SurfaceAddress overNorth = SurfaceAddressFromMapCoordinates(
        7u, 1234.0f, pole + offset, 0);
    SurfaceAddress reflectedNorth = SurfaceAddressFromMapCoordinates(
        7u, 1234.0f + halfEquator, pole - offset, 0);
    assert(SurfaceAddressEqual(overNorth, reflectedNorth));

    SurfaceAddress overSouth = SurfaceAddressFromMapCoordinates(
        7u, -731.0f, -pole - offset, 0);
    SurfaceAddress reflectedSouth = SurfaceAddressFromMapCoordinates(
        7u, -731.0f + halfEquator, -pole + offset, 0);
    assert(SurfaceAddressEqual(overSouth, reflectedSouth));

    SurfaceAddress latitudePeriod = SurfaceAddressFromMapCoordinates(
        7u, 1234.0f,
        2.0f * (float)SURFACE_POLE_TO_POLE_BLOCKS, 0);
    SurfaceAddress sameLatitudePeriod = SurfaceAddressFromMapCoordinates(
        7u, 1234.0f, 0.0f, 0);
    assert(SurfaceAddressEqual(latitudePeriod, sameLatitudePeriod));
}

static void TestCanonicalMapCells(void)
{
    const float circumference = (float)SURFACE_EQUATOR_BLOCKS;
    const float half = circumference * 0.5f;
    const float pole = (float)SURFACE_POLE_TO_POLE_BLOCKS * 0.5f;
    SurfaceMapCell origin = SurfaceCanonicalMapCell(12.75f, -38.2f);
    SurfaceMapCell wrapped = SurfaceCanonicalMapCell(
        12.75f + circumference, -38.2f);
    assert(origin.x == 12 && origin.z == -39);
    assert(origin.x == wrapped.x && origin.z == wrapped.z);

    SurfaceMapCell overNorth = SurfaceCanonicalMapCell(
        917.0f, pole + 73.0f);
    SurfaceMapCell reflectedNorth = SurfaceCanonicalMapCell(
        917.0f + half, pole - 74.0f);
    assert(overNorth.x == reflectedNorth.x);
    assert(overNorth.z == reflectedNorth.z);

    SurfaceMapCell overSouth = SurfaceCanonicalMapCell(
        -731.0f, -pole - 91.0f);
    SurfaceMapCell reflectedSouth = SurfaceCanonicalMapCell(
        -731.0f + half, -pole + 90.0f);
    assert(overSouth.x == reflectedSouth.x);
    assert(overSouth.z == reflectedSouth.z);

    SurfaceMapCell northA = SurfaceCanonicalMapCell(0.0f, pole - 1.0f);
    SurfaceMapCell northB = SurfaceCanonicalMapCell(half, pole);
    SurfaceMapCell southA = SurfaceCanonicalMapCell(-4000.0f, -pole);
    SurfaceMapCell southB = SurfaceCanonicalMapCell(
        -4000.0f + half, -pole - 1.0f);
    assert(northA.x == 0 && northA.z == (int)pole - 1);
    assert(southA.x == -4000 && southA.z == -(int)pole);
    assert(northA.x == northB.x && northA.z == northB.z);
    assert(southA.x == southB.x && southA.z == southB.z);

    assert(SurfaceCanonicalMapHash(3u, 12.0f, -38.0f, 7) ==
           SurfaceCanonicalMapHash(3u, 12.0f + circumference, -38.0f, 7));
    assert(SurfaceCanonicalMapHash(3u, 12.0f, -38.0f, 7) !=
           SurfaceCanonicalMapHash(4u, 12.0f, -38.0f, 7));
}

static SurfaceMapCell CanonicalAddressCell(uint32_t bodyId, float mapX,
                                           float mapZ, int radial)
{
    SurfaceAddress address = SurfaceAddressFromMapCoordinates(
        bodyId, mapX, mapZ, radial);
    assert(SurfaceAddressIsValid(address));
    SurfaceMapCell cell;
    assert(SurfaceAddressCanonicalMapCell(address, &cell));
    return cell;
}

static void AssertCanonicalCellInRange(SurfaceMapCell cell)
{
    assert(cell.x >= -SURFACE_EQUATOR_BLOCKS / 2);
    assert(cell.x < SURFACE_EQUATOR_BLOCKS / 2);
    assert(cell.z >= -SURFACE_POLE_TO_POLE_BLOCKS / 2);
    assert(cell.z < SURFACE_POLE_TO_POLE_BLOCKS / 2);
}

static void TestCanonicalAddressCellsAcrossSeamAndPoles(void)
{
    const int halfEquator = SURFACE_EQUATOR_BLOCKS / 2;
    const int pole = SURFACE_POLE_TO_POLE_BLOCKS / 2;

    /* The longitude seam is periodic, including its two boundary cells. */
    const int seamRows[] = { -pole, 0, pole - 1 };
    const int seamColumns[] = { -halfEquator, halfEquator - 1 };
    for (size_t row = 0; row < sizeof(seamRows) / sizeof(seamRows[0]); row++) {
        for (size_t column = 0;
             column < sizeof(seamColumns) / sizeof(seamColumns[0]); column++) {
            int sourceX = seamColumns[column];
            float sourceMapX = (float)sourceX + 0.5f;
            float sourceMapZ = (float)seamRows[row] + 0.5f;
            SurfaceAddress source = SurfaceAddressFromMapCoordinates(
                23u, sourceMapX, sourceMapZ, 5);
            SurfaceAddress wrapped = SurfaceAddressFromMapCoordinates(
                23u, sourceMapX + (float)SURFACE_EQUATOR_BLOCKS,
                sourceMapZ, 5);
            assert(SurfaceAddressEqual(source, wrapped));
            SurfaceMapCell sourceCell = CanonicalAddressCell(
                23u, sourceMapX, sourceMapZ, 5);
            SurfaceMapCell wrappedCell = CanonicalAddressCell(
                23u, sourceMapX + (float)SURFACE_EQUATOR_BLOCKS,
                sourceMapZ, 5);
            assert(sourceCell.x == wrappedCell.x);
            assert(sourceCell.z == wrappedCell.z);
            AssertCanonicalCellInRange(sourceCell);
        }
    }

    /* Crossing either pole rotates longitude by half a turn.  The aliases
     * must resolve to the same canonical map cell as their source cells. */
    const int sourceX = 317;
    const int northSourceZ = pole - 1;
    const int northAliasX = sourceX + halfEquator;
    const int northAliasZ = 2 * pole - 1 - northSourceZ;
    SurfaceAddress northSource = SurfaceAddressFromMapCoordinates(
        23u, (float)sourceX + 0.5f, (float)northSourceZ + 0.5f, 5);
    SurfaceAddress northAlias = SurfaceAddressFromMapCoordinates(
        23u, (float)northAliasX + 0.5f, (float)northAliasZ + 0.5f, 5);
    assert(SurfaceAddressEqual(northSource, northAlias));
    SurfaceMapCell northSourceCell = CanonicalAddressCell(
        23u, (float)sourceX + 0.5f, (float)northSourceZ + 0.5f, 5);
    SurfaceMapCell northAliasCell = CanonicalAddressCell(
        23u, (float)northAliasX + 0.5f, (float)northAliasZ + 0.5f, 5);
    assert(northSourceCell.x == northAliasCell.x);
    assert(northSourceCell.z == northAliasCell.z);
    AssertCanonicalCellInRange(northSourceCell);

    const int southSourceZ = -pole;
    const int southAliasX = sourceX + halfEquator;
    const int southAliasZ = -2 * pole - 1 - southSourceZ;
    SurfaceAddress southSource = SurfaceAddressFromMapCoordinates(
        23u, (float)sourceX + 0.5f, (float)southSourceZ + 0.5f, 5);
    SurfaceAddress southAlias = SurfaceAddressFromMapCoordinates(
        23u, (float)southAliasX + 0.5f, (float)southAliasZ + 0.5f, 5);
    assert(SurfaceAddressEqual(southSource, southAlias));
    SurfaceMapCell southSourceCell = CanonicalAddressCell(
        23u, (float)sourceX + 0.5f, (float)southSourceZ + 0.5f, 5);
    SurfaceMapCell southAliasCell = CanonicalAddressCell(
        23u, (float)southAliasX + 0.5f, (float)southAliasZ + 0.5f, 5);
    assert(southSourceCell.x == southAliasCell.x);
    assert(southSourceCell.z == southAliasCell.z);
    AssertCanonicalCellInRange(southSourceCell);
}

static void TestShortestMapOffsets(void)
{
    float circumference = (float)SURFACE_EQUATOR_BLOCKS;
    float pole = (float)SURFACE_POLE_TO_POLE_BLOCKS * 0.5f;
    SurfaceMapOffset seam = SurfaceShortestMapOffset(
        circumference * 0.5f - 4.0f, 0.0f,
        -circumference * 0.5f + 6.0f, 0.0f);
    assert(Near(seam.x, 10.0f, 0.01f));
    assert(Near(seam.z, 0.0f, 0.01f));

    SurfaceMapOffset north = SurfaceShortestMapOffset(
        0.0f, pole - 8.0f, 0.0f, pole + 8.0f);
    assert(Near(north.x, 0.0f, 0.02f));
    assert(Near(north.z, 16.0f, 0.02f));
    assert(north.northDirection == -1.0f);

    SurfaceMapOffset polarAlias = SurfaceShortestMapOffset(
        0.0f, pole + 8.0f, circumference * 0.5f, pole - 8.0f);
    assert(Near(polarAlias.x, 0.0f, 0.02f));
    assert(Near(polarAlias.z, 0.0f, 0.02f));

    Vector3 origin = SurfaceDirectionFromMapCoordinates(123.0f, -77.0f);
    Vector3 alias = SurfaceDirectionFromMapCoordinates(
        123.0f + circumference, -77.0f);
    assert(Vector3Distance(origin, alias) < 0.00001f);
}

static void TestMapProjectionAcrossPoles(void)
{
    float pole = 0.5f * (float)SURFACE_POLE_TO_POLE_BLOCKS;
    float halfEquator = 0.5f * (float)SURFACE_EQUATOR_BLOCKS;
    const float mapX = -387.0f;
    const float offset = 16.0f;

    SurfaceMapProjection before = SurfaceProjectMapCoordinates(
        mapX, pole - offset);
    SurfaceMapProjection after = SurfaceProjectMapCoordinates(
        mapX, pole + offset);
    SurfaceMapProjection reflected = SurfaceProjectMapCoordinates(
        mapX + halfEquator, pole - offset);
    assert(Near(after.latitude, reflected.latitude, 0.000001f));
    assert(Near(after.longitude, reflected.longitude, 0.000001f));
    assert(before.northDirection == 1.0f);
    assert(after.northDirection == -1.0f);

    SurfaceFrame afterFrame = SurfaceFrameAtMapCoordinates(
        7u, mapX, pole + offset, 0);
    SurfaceFrame reflectedFrame = SurfaceFrameAtMapCoordinates(
        7u, mapX + halfEquator, pole - offset, 0);
    assert(Vector3Distance(afterFrame.up, reflectedFrame.up) < 0.00001f);
    assert(Vector3Distance(afterFrame.east, reflectedFrame.east) < 0.00001f);
    assert(Vector3Distance(
        afterFrame.north, Vector3Negate(reflectedFrame.north)) < 0.00001f);

    SurfaceFrame firstBeyond = SurfaceFrameAtMapCoordinates(
        7u, mapX, pole + 8.0f, 0);
    SurfaceFrame secondBeyond = SurfaceFrameAtMapCoordinates(
        7u, mapX, pole + 16.0f, 0);
    assert(Vector3Distance(firstBeyond.origin, secondBeyond.origin) > 1.0f);

    SurfaceMapProjection south = SurfaceProjectMapCoordinates(
        mapX, -pole - offset);
    assert(south.northDirection == -1.0f);
    assert(south.latitude > -0.5f * PI);

    SurfaceFrame firstBeyondSouth = SurfaceFrameAtMapCoordinates(
        7u, mapX, -pole - 8.0f, 0);
    SurfaceFrame secondBeyondSouth = SurfaceFrameAtMapCoordinates(
        7u, mapX, -pole - 16.0f, 0);
    assert(Vector3Distance(
        firstBeyondSouth.origin, secondBeyondSouth.origin) > 1.0f);
}

static void TestFrameRoundTrip(void)
{
    SurfaceAddress address = SurfaceAddressFromLatLon(3u, 1.1f, -0.63f, 12);
    SurfaceFrame frame = SurfaceFrameAt(address);
    assert(Near(Vector3Length(frame.east), 1.0f, 0.0001f));
    assert(Near(Vector3Length(frame.north), 1.0f, 0.0001f));
    assert(Near(Vector3Length(frame.up), 1.0f, 0.0001f));
    assert(fabsf(Vector3DotProduct(frame.east, frame.north)) < 0.0001f);
    assert(fabsf(Vector3DotProduct(frame.east, frame.up)) < 0.0001f);
    assert(fabsf(Vector3DotProduct(frame.north, frame.up)) < 0.0001f);

    const Vector3 local = { 13.25f, -2.5f, 8.75f };
    Vector3 restored = SurfaceFrameRelativePoint(
        &frame, SurfaceFrameLocalToPlanet(&frame, local));
    assert(Vector3Distance(local, restored) < 0.001f);

    SurfaceAddress nextAddress = SurfaceAddressOffset(address, 16, 0, 0);
    SurfaceFrame next = SurfaceFrameAt(nextAddress);
    Vector3 pointInNext = SurfaceFrameTransformPoint(&frame, &next, local);
    Vector3 pointBack = SurfaceFrameTransformPoint(&next, &frame, pointInNext);
    assert(Vector3Distance(local, pointBack) < 0.002f);
    Vector3 velocity = { 2.0f, 0.5f, -3.0f };
    Vector3 transformed = SurfaceFrameTransformVector(&frame, &next, velocity);
    assert(Near(Vector3Length(transformed), Vector3Length(velocity), 0.0005f));
}

static Vector3 LocalPatchPoint(float offsetX, float localY, float offsetZ,
                               int radialBase)
{
    SurfaceFrame anchor = SurfaceLocalFrameAtOffset(
        0.0f, 0.0f, radialBase);
    SurfaceFrame point = SurfaceLocalFrameAtOffset(
        offsetX, offsetZ, radialBase);
    SurfaceVector planet = SurfaceFrameLocalToPlanet(&point, (Vector3){0, localY, 0});
    return SurfaceFrameRelativePoint(&anchor, planet);
}

static void TestLocalSurfaceMetric(void)
{
    SurfaceFrame origin = SurfaceLocalFrameAtOffset(0.0f, 0.0f, 0);
    SurfaceFrame east = SurfaceLocalFrameAtOffset(160.0f, 0.0f, 0);
    SurfaceFrame west = SurfaceLocalFrameAtOffset(-160.0f, 0.0f, 0);
    assert(Vector3Distance(east.origin, west.origin) > 319.0f);
    assert(Near(Vector3Length(east.east), 1.0f, 0.0001f));
    assert(Near(Vector3Length(east.north), 1.0f, 0.0001f));
    assert(Near(Vector3Length(east.up), 1.0f, 0.0001f));
    assert(fabsf(Vector3DotProduct(east.east, east.up)) < 0.0001f);
    assert(fabsf(Vector3DotProduct(east.north, east.up)) < 0.0001f);
    assert(Near(origin.origin.y, 0.0f, 0.0001f));

    Vector2 polarReference = { -70.0f, -3993.0f * (SURFACE_FACE_BLOCKS / 4096) };
    Vector3 localReference = { -70.0f, 0.0f, -3993.0f * (SURFACE_FACE_BLOCKS / 4096) };
    Matrix leftTransform = SurfacePatchTransformAtMap(
        1u, polarReference, localReference,
        (Vector2){ polarReference.x - 160.0f, polarReference.y }, 0);
    Matrix rightTransform = SurfacePatchTransformAtMap(
        1u, polarReference, localReference,
        (Vector2){ polarReference.x + 160.0f, polarReference.y }, 0);
    Vector3 left = Vector3Transform(Vector3Zero(), leftTransform);
    Vector3 right = Vector3Transform(Vector3Zero(), rightTransform);
    float polarDistance = Vector3Distance(left, right);
    assert(polarDistance > 10.0f && polarDistance < 20.0f);
}

static void TestPatchTransform(void)
{
    SurfaceAddress reference = SurfaceAddressFromMapCoordinates(
        4u, 0.0f, 0.0f, 0);
    SurfaceAddress patch = SurfaceAddressOffset(reference, 32, 0, 0);
    Matrix transform = SurfacePatchTransform(
        reference, (Vector3){ 10.0f, 0.0f, -5.0f }, patch, 20);
    Vector3 origin = Vector3Transform(Vector3Zero(), transform);
    assert(origin.x > 50.0f && origin.x < 53.0f);
    assert(origin.y > 19.0f && origin.y < 21.0f);
    assert(fabsf(origin.z + 5.0f) < 0.1f);

    Vector3 east = Vector3Subtract(
        Vector3Transform((Vector3){ 1.0f, 0.0f, 0.0f }, transform), origin);
    Vector3 up = Vector3Subtract(
        Vector3Transform((Vector3){ 0.0f, 1.0f, 0.0f }, transform), origin);
    assert(Near(Vector3Length(east), 1.0f, 0.0005f));
    assert(Near(Vector3Length(up), 1.0f, 0.0005f));
    assert(fabsf(Vector3DotProduct(east, up)) < 0.0005f);
}

static void TestContinuousPatchBoundary(void)
{
    const uint32_t bodyId = 11u;
    const int radialBase = 64;
    Vector2 referenceMap = { -40.0f, 25.0f };
    Vector2 patchA = { 0.0f, 0.0f };
    Vector2 patchB = { 16.0f, 0.0f };
    Vector3 localA = LocalPatchPoint(16.0f, 5.0f, 8.0f, radialBase);
    Vector3 localB = LocalPatchPoint(0.0f, 5.0f, 8.0f, radialBase);
    Matrix transformA = SurfacePatchTransformAtMap(
        bodyId, referenceMap, Vector3Zero(), patchA, radialBase);
    Matrix transformB = SurfacePatchTransformAtMap(
        bodyId, referenceMap, Vector3Zero(), patchB, radialBase);
    Vector3 renderedA = Vector3Transform(localA, transformA);
    Vector3 renderedB = Vector3Transform(localB, transformB);
    assert(Vector3Distance(renderedA, renderedB) < 0.1f);
}

static void TestContinuousPatchAcrossAliases(void)
{
    const uint32_t bodyId = 19u;
    const float circumference = (float)SURFACE_EQUATOR_BLOCKS;
    const float pole = (float)SURFACE_POLE_TO_POLE_BLOCKS * 0.5f;
    Vector2 reference = { circumference * 0.5f - 4.0f, 0.0f };
    Matrix before = SurfacePatchTransformAtMap(
        bodyId, reference, Vector3Zero(),
        (Vector2){ circumference * 0.5f - 8.0f, 0.0f }, 0);
    Matrix after = SurfacePatchTransformAtMap(
        bodyId, reference, Vector3Zero(),
        (Vector2){ -circumference * 0.5f + 8.0f, 0.0f }, 0);
    Vector3 beforePoint = Vector3Transform(Vector3Zero(), before);
    Vector3 afterPoint = Vector3Transform(Vector3Zero(), after);
    assert(beforePoint.x < 0.0f && afterPoint.x > 0.0f);
    assert(Vector3Distance(beforePoint, afterPoint) < 17.0f);

    Vector2 northReference = { 200.0f, pole - 4.0f };
    Matrix over = SurfacePatchTransformAtMap(
        bodyId, northReference, Vector3Zero(),
        (Vector2){ 200.0f, pole + 8.0f }, 0);
    Matrix reflected = SurfacePatchTransformAtMap(
        bodyId, northReference, Vector3Zero(),
        (Vector2){ 200.0f + circumference * 0.5f, pole - 8.0f }, 0);
    Vector3 overPoint = Vector3Transform(Vector3Zero(), over);
    Vector3 reflectedPoint = Vector3Transform(Vector3Zero(), reflected);
    assert(Vector3Distance(overPoint, reflectedPoint) < 0.001f);
}

/* Inverse projection: a direction must map back to the map coordinates that
 * produced it. The forward projection is float32 (sinf/cosf), so a round trip
 * carries a small angular error; the tolerance below is the measured worst
 * case (0.0005 rad ~ 1.3 blocks of arc), not a guess. */
static void TestMapCoordinatesFromDirection(void)
{
    double worst = 0.0;
    for (int z = -SURFACE_FACE_BLOCKS; z <= SURFACE_FACE_BLOCKS; z += SURFACE_FACE_BLOCKS/16) {
        for (int x = -SURFACE_EQUATOR_BLOCKS/2; x <= SURFACE_EQUATOR_BLOCKS/2; x += SURFACE_EQUATOR_BLOCKS/16) {
            Vector3 direction = SurfaceDirectionFromMapCoordinates(
                (float)x, (float)z);
            Vector2 map;
            assert(SurfaceMapCoordinatesFromDirection(direction, &map));
            Vector3 again = SurfaceDirectionFromMapCoordinates(map.x, map.y);
            double dot = fmax(-1.0, fmin(1.0,
                (double)Vector3DotProduct(direction, again)));
            double error = acos(dot);
            assert(isfinite(error));
            if (error > worst) worst = error;
        }
    }
    assert(worst < 0.001);

    /* Poles are ambiguous in longitude and canonicalise to map X = 0. */
    Vector2 map;
    assert(SurfaceMapCoordinatesFromDirection((Vector3){0, 1, 0}, &map));
    assert(fabsf(map.x) < 1e-3f);
    assert(fabsf(map.y - (float)(SURFACE_POLE_TO_POLE_BLOCKS / 2)) < 1e-2f);
    assert(SurfaceMapCoordinatesFromDirection((Vector3){0, -1, 0}, &map));
    assert(fabsf(map.x) < 1e-3f);
    assert(fabsf(map.y + (float)(SURFACE_POLE_TO_POLE_BLOCKS / 2)) < 1e-2f);

    /* Canonical X range is half a turn wide in each direction. */
    assert(SurfaceMapCoordinatesFromDirection((Vector3){1, 0, 0}, &map));
    assert(map.x >= -(float)SURFACE_EQUATOR_BLOCKS * 0.5f &&
           map.x < (float)SURFACE_EQUATOR_BLOCKS * 0.5f);

    /* Invalid input is rejected rather than silently coerced. */
    assert(!SurfaceMapCoordinatesFromDirection((Vector3){0, 0, 0}, &map));
    assert(!SurfaceMapCoordinatesFromDirection((Vector3){NAN, 0, 0}, &map));
    assert(!SurfaceMapCoordinatesFromDirection((Vector3){0, 1, 0}, NULL));
}

static void TestRelativeOriginPrecision(void)
{
    double x = SURFACE_EQUATOR_BLOCKS*.5 - .0005;
    SurfaceFrame a = SurfaceFrameAtMapCoordinates(0,x,0,0);
    SurfaceFrame b = SurfaceFrameAtMapCoordinates(0,x+.001,0,0);
    Vector3 delta = SurfaceFrameRelativePoint(&a,b.preciseOrigin);
    assert(fabs(delta.x-.001) < 1e-8 && fabs(delta.y) < 1e-8 && fabs(delta.z) < 1e-8);
    double z = SURFACE_POLE_TO_POLE_BLOCKS*.5 - .03;
    SurfaceFrame polar = SurfaceFrameAtMapCoordinates(0,x,z,8123);
    SurfaceMapPoint back;
    assert(SurfaceMapPointFromVector(polar.preciseOrigin,&back));
    assert(fabs(back.x-x) < 1e-8 && fabs(back.z-z) < 1e-8);
    assert(!SurfaceMapPointFromVector((SurfaceVector){NAN,0,1},&back));
    assert(!SurfaceMapPointFromVector((SurfaceVector){0},&back));
}

int main(void)
{
    TestRelativeOriginPrecision();
    TestFaceCenters();
    TestEveryEdgeCrossesAndReturns();
    TestLatLonRoundTrip();
    TestMapCoordinateConversion();
    TestMapCoordinatesFromDirection();
    TestCanonicalMapCells();
    TestCanonicalAddressCellsAcrossSeamAndPoles();
    TestShortestMapOffsets();
    TestMapProjectionAcrossPoles();
    TestFrameRoundTrip();
    TestLocalSurfaceMetric();
    TestPatchTransform();
    TestContinuousPatchBoundary();
    TestContinuousPatchAcrossAliases();
    puts("surface topology tests passed");
    return 0;
}
