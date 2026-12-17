/* Check drainage, water and sediment against controlled relief. The highland
 * cases isolate bank shaping from the separate game and rendering tests. */
#include "world/landform_model.h"
#include "world/landform_relief_internal.h"
#include <assert.h>
#include "landform_assert.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "raymath.h"

static LandformBaseline FlatBaseline(Vector3 d, void *user)
{
    (void)d; (void)user;
    return (LandformBaseline){ 140, .6f, .5f };
}

static void TestDeposits(void)
{
    LandformAtlas *a = LandformBuild(80, FlatBaseline, NULL);
    assert(a);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i++) a->cells[i].width = 0;
    uint32_t id = LANDFORM_RESOLUTION * 64 + 64;
    LandformCell *c = &a->cells[id];
    c->downstream = LandformNeighbor(id, 1);
    LandformCell *d = &a->cells[c->downstream];
    d->downstream = LandformNeighbor(c->downstream, 1);
    c->width = 4; c->localArea = 1600; c->area = 100000; c->discharge = 60000;
    c->elevation = c->spill = 150; c->slope = .2f;
    d->elevation = d->spill = 140; d->slope = .01f;
    a->cells[LandformNeighbor(id, 2)].elevation = 160;
    a->cells[LandformNeighbor(id, 3)].elevation = 160;
    Vector3 axis = Vector3Normalize(Vector3Subtract(d->direction,
        Vector3Scale(c->direction, Vector3DotProduct(c->direction, d->direction))));
    axis = Vector3Normalize(Vector3Subtract(axis,
        Vector3Scale(d->direction, Vector3DotProduct(axis, d->direction))));
    Vector3 side = Vector3Normalize(Vector3CrossProduct(d->direction, axis));
    Vector3 p = Vector3Normalize(Vector3Add(d->direction,
        Vector3Scale(Vector3Add(Vector3Scale(axis, 18), Vector3Scale(side, 9)), 1.0f / SURFACE_RADIUS_BLOCKS)));
    LandformSample fan = LandformSampleAt(a, p, 140);
    assert(fan.kind == LANDFORM_FAN && fan.elevation > 140 && !fan.hasWater);
    assert(fabsf(fan.gravel + fan.sand + fan.fines - 1) < 1e-5f);
    c->discharge = 0;
    assert(LandformSampleAt(a, p, 140).kind != LANDFORM_FAN);
    c->discharge = 60000;
    d->slope = .15f;
    assert(LandformSampleAt(a, p, 140).kind != LANDFORM_FAN);
    d->slope = .01f;
    assert(LandformSampleAt(a, p, 160).kind != LANDFORM_FAN);
    a->cells[LandformNeighbor(id, 2)].elevation = 140;
    a->cells[LandformNeighbor(id, 3)].elevation = 140;
    assert(LandformSampleAt(a, p, 140).kind != LANDFORM_FAN);

    c->elevation = c->spill = 140; c->slope = .01f;
    Vector3 middle = Vector3Normalize(Vector3Lerp(c->direction, d->direction, .5f));
    p = Vector3Normalize(Vector3Add(middle, Vector3Scale(side, 16.0f / SURFACE_RADIUS_BLOCKS)));
    LandformSample plain = LandformSampleAt(a, p, 141);
    assert(plain.kind == LANDFORM_FLOODPLAIN && plain.elevation > 141);
    assert(plain.fines > plain.gravel && plain.wetness > 0);
    assert(fabsf(plain.gravel + plain.sand + plain.fines - 1) < 1e-5f);
    c->slope = .1f;
    assert(LandformSampleAt(a, p, 141).kind != LANDFORM_FLOODPLAIN);
    c->discharge = c->area * .1f;
    LandformSample dry = LandformSampleAt(a, middle, 140);
    assert(dry.kind == LANDFORM_DRY_CHANNEL && !dry.hasWater && dry.elevation < 140);
    assert(!strcmp(LandformKindName((LandformKind)-1), "unknown"));
    LandformDestroy(a);
}

static LandformBaseline Baseline(Vector3 d, void *user)
{
    float sea = *(float *)user;
    return (LandformBaseline){ sea + d.y * 80 + 15 * sinf(d.x * 22) * cosf(d.z * 17), .6f, .5f };
}

static void TestTerraces(void)
{
    LandformAtlas *a = LandformBuild(80, FlatBaseline, NULL);
    assert(a);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i++) a->cells[i].width = 0;
    uint32_t id = LANDFORM_RESOLUTION * 64 + 64;
    LandformCell *c = &a->cells[id];
    c->downstream = LandformNeighbor(id, 1);
    LandformCell *d = &a->cells[c->downstream];
    c->width = 4; c->localArea = 1600; c->area = 100000; c->discharge = 60000;
    c->elevation = c->spill = 140; c->slope = .01f;
    d->elevation = d->spill = 139;
    Vector3 middle = Vector3Normalize(Vector3Lerp(c->direction, d->direction, .5f));
    Vector3 side = Vector3Normalize(Vector3CrossProduct(c->direction, d->direction));
    Vector3 p = Vector3Normalize(Vector3Add(middle, Vector3Scale(side, 20.0f / SURFACE_RADIUS_BLOCKS)));
    LandformSample legacy = LandformSampleAt(a, p, 147);
    assert(legacy.kind != LANDFORM_TERRACE);
    a->terraces = true;
    LandformSample s = LandformSampleAt(a, p, 147);
    assert(s.kind == LANDFORM_TERRACE && !s.hasWater);
    assert(s.elevation > 143 && s.elevation < 145 && s.sedimentDepth > 1);
    assert(fabsf(s.gravel + s.sand + s.fines - 1) < 1e-5f);
    assert(LandformSampleAt(a, middle, 140).kind == LANDFORM_RIVER);
    assert(LandformSampleAt(a, p, 155).kind != LANDFORM_TERRACE);
    assert(LandformSampleAt(a, p, 140).kind != LANDFORM_TERRACE);
    c->slope = .1f;
    assert(LandformSampleAt(a, p, 147).kind != LANDFORM_TERRACE);
    c->slope = .01f; c->discharge = 10000;
    assert(LandformSampleAt(a, p, 147).kind != LANDFORM_TERRACE);
    c->discharge = 60000;
    a->terraces = false;
    s = LandformSampleAt(a, p, 147);
    AssertLandformEqual(s, legacy);
    LandformDestroy(a);
}

static void TestRiverBanks(void)
{
    LandformAtlas *a = LandformBuild(80, FlatBaseline, NULL);
    assert(a);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i++) a->cells[i].width = 0;
    uint32_t id = LANDFORM_RESOLUTION * 64 + 64;
    LandformCell *c = &a->cells[id];
    c->downstream = LandformNeighbor(id, 1);
    LandformCell *d = &a->cells[c->downstream];
    c->width = 4;
    c->area = d->area = 100000;
    c->discharge = 60000;
    c->elevation = c->spill = d->elevation = d->spill = 140;
    Vector3 middle = Vector3Normalize(Vector3Lerp(c->direction, d->direction, .5f));
    Vector3 side = Vector3Normalize(Vector3CrossProduct(c->direction, d->direction));
    unsigned wetBanks = 0, dryBanks = 0;
    for (int offset = -16; offset <= 16; offset++) {
        Vector3 p = Vector3Normalize(Vector3Add(middle,
            Vector3Scale(side, (float)offset / SURFACE_RADIUS_BLOCKS)));
        LandformSample s = LandformSampleAt(a, p, 144);
        if ((int)lroundf(s.elevation) < 140) {
            // Every carved column below this level must be connected water,
            // including the sloping banks outside the flat channel bed.
            assert(s.kind == LANDFORM_RIVER && s.hasWater);
            assert(fabsf(s.waterLevel - 140) < .001f);
            assert(s.sedimentDepth > 0);
            wetBanks += offset < -4 || offset > 4;
        } else {
            assert(!s.hasWater);
            dryBanks++;
        }
    }
    assert(wetBanks > 0 && dryBanks > 0);
    // A gully below the atlas bed must bank up to both sides of the water.
    // The channel core and ground beyond the transition retain their depths.
    LandformSample core = LandformSampleAt(a, middle, 131);
    a->mountainBanks = true;
    AssertLandformEqual(core, LandformSampleAt(a, middle, 131));
    for (int sideSign = -1; sideSign <= 1; sideSign += 2) {
        bool leftWater = false;
        for (int offset = 1; offset <= 21; offset++) {
            Vector3 p = Vector3Normalize(Vector3Add(middle,
                Vector3Scale(side, sideSign * (float)offset / SURFACE_RADIUS_BLOCKS)));
            LandformSample bank = LandformSampleAt(a, p, 131);
            if (!leftWater && !bank.hasWater) {
                assert(lroundf(bank.elevation) >= 140);
                leftWater = true;
            }
            if (leftWater) assert(!bank.hasWater);
            if (offset == 21) assert(bank.elevation == 131);
        }
        assert(leftWater);
    }
    // Broadening the wet shore must not introduce water in arid channels.
    c->discharge = c->area * .1f;
    for (int offset = -16; offset <= 16; offset++) {
        Vector3 p = Vector3Normalize(Vector3Add(middle,
            Vector3Scale(side, (float)offset / SURFACE_RADIUS_BLOCKS)));
        assert(!LandformSampleAt(a, p, 144).hasWater);
        LandformSample dry = LandformSampleAt(a, p, 131);
        assert(!dry.hasWater && dry.elevation <= 131);
    }
    LandformDestroy(a);
}

// Measure the three channel axes on a circle around a controlled junction.
// Swap the two discharges. The larger arm should turn through the
// confluence, and the smaller one should approach it at an acute angle.
static void TestConfluence(uint32_t junction, bool swap)
{
    LandformAtlas *a = LandformBuild(80, FlatBaseline, NULL);
    assert(a);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; ++i) a->cells[i].area = 0;
    uint32_t main = LandformNeighbor(junction, swap ? 2 : 0);
    uint32_t branch = LandformNeighbor(junction, swap ? 0 : 2);
    uint32_t outlet = LandformNeighbor(junction, 3);
    uint32_t reaches[] = { main, branch, junction };
    for (int i = 0; i < 3; ++i) {
        LandformCell *c = &a->cells[reaches[i]];
        c->downstream = i == 2 ? outlet : junction;
        c->area = i == 2 ? 56000000 : 27000000;
        c->discharge = c->area * (i == 0 ? .85f : i == 1 ? .3f : .60f);
        c->elevation = c->spill = i == 2 ? 140 : 149;
        c->watershed = outlet;
    }
    a->cells[outlet].elevation = a->cells[outlet].spill = 130;
    LandformBuildInput input = LandformLegacyBuildInput(80, FlatBaseline, NULL);
    assert(LandformTraceValleys(a, &input));
    Vector3 centre = a->cells[junction].direction;
    LandformSample join = LandformSampleAt(a, centre, 140);
    assert(join.hasWater && fabsf(join.waterLevel - 140) < .01f);
    Vector3 x = Vector3Normalize(Vector3CrossProduct(centre, a->cells[outlet].direction));
    Vector3 y = Vector3CrossProduct(centre, x), axis[3] = {0};
    float nearest[3] = { INFINITY, INFINITY, INFINITY };
    for (int i = 0; i < 720; ++i) {
        float t = i * PI / 360;
        Vector3 radial = Vector3Add(Vector3Scale(x, cosf(t)), Vector3Scale(y, sinf(t)));
        Vector3 p = Vector3Normalize(Vector3Add(centre, Vector3Scale(radial, 115 / SURFACE_RADIUS_BLOCKS)));
        LandformSample s = LandformSampleAt(a, p, 140);
        for (int k = 0; k < 3; ++k) {
            if (s.reach != reaches[k] || s.channelDistance >= nearest[k]) continue;
            axis[k] = radial;
            nearest[k] = s.channelDistance;
        }
    }
    for (int k = 0; k < 3; ++k) assert(nearest[k] < 1.0f);
    assert(Vector3DotProduct(axis[0], axis[2]) < -.90f);
    assert(Vector3DotProduct(axis[1], axis[2]) < -.30f);
    assert(Vector3DotProduct(axis[1], axis[0]) < .97f);
    LandformDestroy(a);
}

// Resolve a single reach independently of its internal spline. At every
// transect, follow the lowest channel distance in a window around the last
// station. This catches gaps in the sampled bed as well as a return to a
// straight centreline. The test plane descends steadily across a cube edge.
typedef struct TestReach {
    Vector3 from, delta, side;
} TestReach;

static LandformBaseline Incline(Vector3 p, void *user)
{
    const TestReach *r = user;
    float t = Vector3DotProduct(Vector3Subtract(p,r->from),r->delta) / Vector3LengthSqr(r->delta);
    return (LandformBaseline){174 - 12*t, .6f, .3f};
}

static Vector3 CrossSection(TestReach r, float t, float lateral)
{
    Vector3 centre = Vector3Add(r.from, Vector3Scale(r.delta, t));
    return Vector3Normalize(Vector3Add(centre, Vector3Scale(r.side, lateral/SURFACE_RADIUS_BLOCKS)));
}

static void TestMeander(void)
{
    LandformAtlas *a = LandformBuild(80, FlatBaseline, NULL);
    assert(a);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; ++i) a->cells[i].area = 0;
    uint32_t source = 49*LANDFORM_RESOLUTION;
    LandformCell *c = &a->cells[source];
    c->downstream = LandformNeighbor(source, 0);
    LandformCell *d = &a->cells[c->downstream];
    c->area = 36000000;
    c->discharge = c->area*.6f;
    c->elevation = c->spill = 174;
    d->elevation = d->spill = 162;
    c->hardness = .3f;
    c->slope = .01f;
    TestReach reach = { c->direction, Vector3Subtract(d->direction,c->direction),
                        Vector3Normalize(Vector3CrossProduct(c->direction,d->direction)) };
    LandformBuildInput input = LandformLegacyBuildInput(80, Incline, &reach);
    assert(LandformTraceValleys(a, &input));
    enum { STATIONS = 384 };
    int shift[STATIONS+1] = {0};
    float previous = 174, excursion = 0;
    for (int i = 0; i <= STATIONS; ++i) {
        float t = (float)i/STATIONS;
        int last = i ? shift[i-1] : 0;
        LandformSample best = {.channelDistance = INFINITY};
        for (int dx = -16; dx <= 16; ++dx) {
            Vector3 p = CrossSection(reach,t,last+dx);
            LandformSample s = LandformSampleAt(a,p,174-12*t);
            if (s.channelDistance < best.channelDistance) {
                best = s;
                shift[i] = last+dx;
            }
        }
        assert(best.channelDistance < .65f && best.hasWater && best.reach == source);
        assert(best.kind == LANDFORM_RIVER && lroundf(best.elevation) < floorf(best.waterLevel));
        assert(best.waterLevel <= previous+.01f && best.waterLevel > previous-.12f);
        previous = best.waterLevel;
        excursion = fmaxf(excursion, abs(shift[i]));
    }
    assert(fabsf(previous - 162) < .01f && excursion > 2*c->width);
    int left = 0, right = 0;
    for (int i = 48; i < STATIONS-16; ++i) {
        int turn = shift[i-16]+shift[i+16]-2*shift[i];
        if (abs(turn) < 8) continue;
        float t = (float)i/STATIONS;
        float reachSide = copysignf(c->width*.6f,turn);
        LandformSample inner = LandformSampleAt(a,CrossSection(reach,t,shift[i]+reachSide),174-12*t);
        LandformSample outer = LandformSampleAt(a,CrossSection(reach,t,shift[i]-reachSide),174-12*t);
        if (inner.sand > outer.sand + .08f && outer.gravel > inner.gravel + .08f &&
            outer.waterLevel-outer.elevation > inner.waterLevel-inner.elevation + .5f) {
            if (turn < 0) ++left;
            else ++right;
        }
    }
    assert(left >= 3 && right >= 3);
    LandformDestroy(a);
}

int main(void)
{
    TestMeander();
    TestConfluence(64*LANDFORM_RESOLUTION + 64, false);
    TestConfluence(52*LANDFORM_RESOLUTION, false);
    TestConfluence(52*LANDFORM_RESOLUTION, true);
    TestDeposits();
    TestTerraces();
    TestRiverBanks();
    double total = 0;
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i++) {
        assert(LandformCellAtDirection(LandformCellDirection(i)) == i);
        total += LandformCellArea(i);
        for (int e = 0; e < 4; e++) {
            uint32_t n = LandformNeighbor(i,e);
            assert(n != i && n < LANDFORM_CELL_COUNT);
            bool reciprocal = false;
            for (int j = 0; j < 4; j++) reciprocal |= LandformNeighbor(n,j) == i;
            assert(reciprocal);
        }
    }
    double sphere = 4.0 * PI * SURFACE_RADIUS_BLOCKS * SURFACE_RADIUS_BLOCKS;
    assert(fabs(total - sphere) < sphere * .00001);
    float sea = 80;
    clock_t start = clock();
    LandformAtlas *a = LandformBuild(sea, Baseline, &sea);
    LandformBuildInput input = LandformLegacyBuildInput(sea, Baseline, &sea);
    input.physics.radiusMeters *= 2;
    LandformAtlas *large = LandformBuildWithInput(&input);
    assert(large && fabsf(large->cells[0].localArea - 4 * LandformCellArea(0)) < .001f);
    LandformDestroy(large);
    input.physics.radiusMeters /= 2;
    LandformAtlas *b = LandformBuildWithInput(&input);
    assert(a && b && a->rivers && a->lakes);
    assert(!memcmp(a->cells, b->cells, sizeof(*a->cells) * LANDFORM_CELL_COUNT));
    assert(a->rivers == b->rivers && a->lakes == b->lakes && a->closedBasins == b->closedBasins);
    for (int terraces = 0; terraces <= 1; terraces++) {
        a->terraces = b->terraces = terraces;
        for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i += 31) {
            LandformSample old = LandformSampleAt(a, a->cells[i].direction, a->cells[i].elevation);
            LandformSample next = LandformSampleAt(b, a->cells[i].direction, a->cells[i].elevation);
            AssertLandformEqual(old, next);
        }
    }
    a->terraces = b->terraces = false;
    input.physics.liquidWater = false;
    assert(!LandformBuildWithInput(&input));
    input.physics.liquidWater = true;
    input.physics.gravity = NAN;
    assert(!LandformBuildWithInput(&input));
    assert(!LandformBuildWithInput(NULL));
    double outlets = 0;
    for (uint32_t i=0;i<LANDFORM_CELL_COUNT;i++) {
        LandformCell *c=&a->cells[i];
        if (c->downstream == LANDFORM_NONE) { outlets += c->area; continue; }
        LandformCell *d=&a->cells[c->downstream];
        assert(d->order < c->order && d->spill <= c->spill);
        assert(d->area >= c->area && d->discharge >= c->discharge);
        assert(d->watershed == c->watershed);
    }
    assert(fabs(outlets-total)<total*.00001);
    printf("landform: %u rivers, %u lake cells, %.2f MiB, %.3fs/build\n",a->rivers,a->lakes,a->bytes/1048576.0,(double)(clock()-start)/CLOCKS_PER_SEC/2);
    unsigned channels = 0;
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; i++) {
        LandformCell *c = &a->cells[i];
        if (c->width == 0 || c->spill - c->elevation > 1.5f) continue;
        LandformCell *d = &a->cells[c->downstream];
        float previous = INFINITY;
        for (int k = 0; k <= 8; k++) {
            float t = k / 8.0f;
            Vector3 p = { c->direction.x * (1-t) + d->direction.x * t,
                          c->direction.y * (1-t) + d->direction.y * t,
                          c->direction.z * (1-t) + d->direction.z * t };
            float length = sqrtf(p.x*p.x + p.y*p.y + p.z*p.z);
            p.x /= length; p.y /= length; p.z /= length;
            LandformSample s = LandformSampleAt(a, p, 150);
            assert(isfinite(s.elevation));
            assert(s.kind == LANDFORM_RIVER || s.kind == LANDFORM_LAKE || s.kind == LANDFORM_WETLAND);
            assert(s.hasWater && s.waterLevel > s.elevation);
            if (s.kind == LANDFORM_RIVER) {
                assert(s.hasWater && s.waterLevel > s.elevation);
                assert(s.waterLevel <= previous + .01f);
                previous = s.waterLevel;
                channels++;
            }
        }
    }
    assert(channels > 100);
    LandformDestroy(a); LandformDestroy(b);
    puts("landform tests passed");
}
