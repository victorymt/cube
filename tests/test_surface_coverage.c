#include "world/surface_coverage.h"
#include "core/config.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void TestCoverage(void)
{
    SurfaceCubeCoverageCandidate all[SURFACE_COVERAGE_MAX_CANDIDATES], bounded[625];
    const double positions[] = {0, SURFACE_FACE_BLOCKS/2, SURFACE_FACE_BLOCKS};
    unsigned maximum = 0;
    for (int face = 0; face < 6; face++) for (int u = 0; u < 3; u++) for (int v = 0; v < 3; v++) {
        SurfaceVector focus;
        assert(SurfacePointFromCoordinates((SurfaceCoordinates){(SurfaceFace)face, positions[u], positions[v], 100}, &focus));
        SurfaceCubeCoverageResult full, small;
        assert(SurfaceCoverageCollect(9, focus, 208, all, SURFACE_COVERAGE_MAX_CANDIDATES, &full));
        assert(!full.saturated && full.admitted == full.requested && full.admitted > 200);
        assert(SurfaceCoverageCollect(9, focus, 208, bounded, 625, &small));
        assert(small.requested == full.requested && small.admitted <= 625);
        assert(small.saturated == (full.requested > 625));
        if (full.requested > maximum) maximum = full.requested;
        for (unsigned i = 0; i < full.admitted; i++) {
            assert(all[i].key.bodyId == 9 && SurfaceCubeChunkKeyIsValid(all[i].key));
            assert(all[i].minimumDistance <= 208.000001);
            SurfaceCubeCoverageCandidate distance;
            assert(SurfaceCubeChunkDistance(all[i].key, focus, &distance));
            assert(fabs(distance.minimumDistance - all[i].minimumDistance) < 1e-8);
            assert(fabs(distance.centerDistance - all[i].centerDistance) < 1e-8);
            if (i) assert(all[i].centerDistance >= all[i - 1].centerDistance);
            if (i < small.admitted) assert(SurfaceCubeChunkKeyEqual(all[i].key, bounded[i].key));
            for (unsigned j = 0; j < i; j++) assert(!SurfaceCubeChunkKeyEqual(all[i].key, all[j].key));
        }
        // Independently sample the requested cap in physical directions.
        SurfaceVector up = SurfaceVectorNormalize(focus);
        SurfaceVector axis = fabs(up.y) > .9 ? (SurfaceVector){1, 0, 0} : (SurfaceVector){0, 1, 0};
        SurfaceVector north = SurfaceVectorNormalize(SurfaceVectorSubtract(axis, SurfaceVectorScale(up, SurfaceVectorDot(up, axis))));
        SurfaceVector east = SurfaceVectorCross(up, north);
        for (int a = 0; a < 72; a++) for (int r = 0; r <= 4; r++) {
            double bearing = a*acos(-1.0)/36, angle = r*52.0/SURFACE_RADIUS_BLOCKS;
            SurfaceVector tangent = SurfaceVectorAdd(SurfaceVectorScale(north, cos(bearing)), SurfaceVectorScale(east, sin(bearing)));
            SurfaceVector point = SurfaceVectorScale(SurfaceVectorAdd(SurfaceVectorScale(up, cos(angle)),
                SurfaceVectorScale(tangent, sin(angle))), SURFACE_RADIUS_BLOCKS);
            SurfaceAddress cell; SurfaceCubeChunkKey key;
            assert(SurfaceCellFromPoint(9, point, &cell) && SurfaceCubeChunkAt(cell, &key));
            bool found = false;
            for (unsigned i = 0; i < full.admitted; i++) if (SurfaceCubeChunkKeyEqual(all[i].key, key)) found = true;
            assert(found);
        }
    }
    assert(maximum > 625);
    printf("cube coverage maximum requested=%u; budget saturation reported\n", maximum);
}

static void TestBounds(void)
{
    const int stride = (SURFACE_FACE_CHUNKS-1)/15;
    for (int face = 0; face < 6; face++) for (int u = 0; u < SURFACE_FACE_CHUNKS; u += stride)
        for (int v = 0; v < SURFACE_FACE_CHUNKS; v += stride) {
        SurfaceCubeChunkKey key = {9, (SurfaceFace)face, u, v};
        SurfaceVector center; double radius;
        assert(SurfaceCubeChunkBounds(key, -2048, 256, &center, &radius));
        for (int i = 0; i <= 4; i++) for (int j = 0; j <= 4; j++) for (int h = 0; h <= 2; h++) {
            SurfaceVector point;
            assert(SurfacePointFromCoordinates((SurfaceCoordinates){key.face, u*16 + i*4, v*16 + j*4, -2048 + h*1152}, &point));
            assert(SurfaceVectorLength(SurfaceVectorSubtract(point, center)) <= radius);
        }
    }
}

/* A chunk's footprint memoizes the center direction and corner angle that
 * SurfaceCubeChunkBounds derives. The memo is one entry per thread, so a lookup
 * that reused it across different keys -- or across faces -- would return another
 * chunk's bounds. Walking keys in an order that keeps evicting it is the point:
 * the answer must not depend on what was asked before. */
static void TestBoundsMemo(void)
{
    /* Recompute the bounds from the public primitives, without the memo. */
    SurfaceCubeChunkKey keys[64];
    SurfaceVector expectedCenter[64];
    double expectedRadius[64];
    int count = 0;
    int sectionYs[4] = {-128, -1, 0, 23};
    for (int i = 0; i < 16; i++) {
        for (int s = 0; s < 4; s++) {
            if (count == 64) break;
            SurfaceCubeChunkKey key = {9, (SurfaceFace)(i % 6),
                (unsigned)(i * 37) % 256u, (unsigned)(i * 91) % 256u};
            int sectionY = sectionYs[s];
            SurfaceVector center, direction;
            double radius, angle = 0;
            const int size = SURFACE_FACE_BLOCKS / SURFACE_FACE_CHUNKS;
            double u = key.u * size, v = key.v * size;
            assert(SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
                u + size * .5, v + size * .5, 0}, &direction));
            direction = SurfaceVectorNormalize(direction);
            for (int c = 0; c < 4; c++) {
                SurfaceVector corner;
                assert(SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
                    u + ((c & 1) ? size : 0), v + ((c & 2) ? size : 0), 0}, &corner));
                SurfaceVector n = SurfaceVectorNormalize(corner);
                double a = atan2(SurfaceVectorLength(SurfaceVectorCross(direction, n)),
                                 SurfaceVectorDot(direction, n));
                if (a > angle) angle = a;
            }
            double low = SURFACE_RADIUS_BLOCKS + sectionY * SURFACE_SECTION_HEIGHT;
            double high = low + SURFACE_SECTION_HEIGHT;
            double middle = low * .5 + high * .5;
            radius = fmax(hypot(low * sin(angle), low * cos(angle) - middle),
                          hypot(high * sin(angle), high * cos(angle) - middle)) + 1e-7;
            center = SurfaceVectorScale(direction, middle);
            keys[count] = key;
            expectedCenter[count] = center;
            expectedRadius[count] = radius;
            count++;
        }
    }
    assert(count == 64);
    /* Forward, backward, and a stride that misses the previous key every time. */
    for (int pass = 0; pass < 3; pass++) {
        for (int n = 0; n < count; n++) {
            int i = pass == 0 ? n : pass == 1 ? count - 1 - n : (n * 7) % count;
            SurfaceCubeChunkKey key = keys[i];
            int sectionY = (i % 4) == 0 ? -128 : (i % 4) == 1 ? -1 : (i % 4) == 2 ? 0 : 23;
            SurfaceVector center; double radius;
            assert(SurfaceCubeChunkBounds(key, sectionY * SURFACE_SECTION_HEIGHT,
                sectionY * SURFACE_SECTION_HEIGHT + SURFACE_SECTION_HEIGHT,
                &center, &radius));
            /* expectedCenter already holds the unit direction scaled to this
             * section's middle radius, so both must agree to the double rounding
             * the independent recomputation above carries. */
            assert(fabs(radius - expectedRadius[i]) < 1e-6);
            assert(SurfaceVectorLength(SurfaceVectorSubtract(center,
                expectedCenter[i])) < 1e-6);
        }
    }
}

int main(void)
{
    TestCoverage(); TestBounds(); TestBoundsMemo();
    puts("surface physical coverage tests passed");
    return 0;
}
