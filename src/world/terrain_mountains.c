#include "world/terrain_mountains_internal.h"
#include "world/chunks.h"
#include "world/terrain.h"
#include "raymath.h"
#include <math.h>

// A range sits in the tangent plane of one jittered 3D lattice point.
// The support plus jitter cannot exceed the spacing: when a lattice corner
// drops out of the eight-corner search its influence is already zero.
enum { SPACING = 384, JITTER = 144, REACH = SPACING - JITTER };

typedef struct Crest {
    float along, across, height;
} Crest;

static uint32_t Mix(uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}

static float SignedValue(uint32_t bits)
{
    return (float)(bits & 1023u) / 511.5f - 1;
}

static float Ramp(float a, float b, float x)
{
    float t = Clamp((x - a)/(b - a), 0, 1);
    return t*t*(3 - 2*t);
}

// Sweep a broken ridgeline down to the valley. The hard band below the
// crest forms a scarp, with a gentler apron of rock below it.
static float Ridge(float x, float y, Crest a, Crest b, float steepness)
{
    float dx = b.along - a.along, dy = b.across - a.across;
    x -= a.along;
    y -= a.across;
    float t = Clamp((x*dx + y*dy)/(dx*dx + dy*dy), 0, 1);
    x -= t*dx;
    y -= t*dy;
    float distance = sqrtf(x*x + y*y);
    float drop = steepness*distance + 19*Ramp(16, 28, distance);
    return Lerp(a.height, b.height, t) - drop;
}

static float RangeHeight(Vector3 delta, Vector3 up, uint32_t shape,
                         float warp, float fracture)
{
    // Choose the frame once per range, even where it crosses a face or pole.
    Vector3 pole = fabsf(up.y) < .95f ? (Vector3){0,1,0} : (Vector3){0,0,1};
    Vector3 east = Vector3Normalize(Vector3CrossProduct(up, pole));
    Vector3 north = Vector3CrossProduct(east, up);
    Vector3 axis = Vector3Normalize(Vector3Add(Vector3Scale(east, SignedValue(shape)),
                                             Vector3Scale(north, SignedValue(shape >> 10))));
    float x = Vector3DotProduct(delta, axis) + warp;
    float y = Vector3DotProduct(delta, Vector3CrossProduct(axis, up)) + fracture;
    Crest peak = {0, 0, 227 + 11*SignedValue(shape >> 20)};
    float top = 0;
    for (int side = -1; side <= 1; side += 2) {
        shape = Mix(shape);
        float length = 108 + 24*SignedValue(shape);
        float bend = 24*SignedValue(shape >> 10);
        float pass = peak.height - (side < 0 ? 109 : 50) + 10*SignedValue(shape >> 20);
        uint32_t branch = Mix(shape + 1);
        Crest saddle = {side*length*.53f, -bend*.55f, pass};
        Crest tooth = {side*length, bend, peak.height - 26 + 9*SignedValue(branch)};
        Crest foot = {side*(length + 84), -bend, tooth.height - 64};
        Crest spur = {side*(26 + 14*SignedValue(branch >> 10)), side*69, peak.height - 94};
        Crest shoulder = {side*(length + 22), bend - side*52, tooth.height - 70};
        top = fmaxf(top, Ridge(x, y, peak, saddle, 1.54f));
        top = fmaxf(top, Ridge(x, y, saddle, tooth, 1.18f));
        top = fmaxf(top, Ridge(x, y, tooth, foot, .94f));
        top = fmaxf(top, Ridge(x, y, peak, spur, 1.71f));
        top = fmaxf(top, Ridge(x, y, tooth, shoulder, 1.15f));
        if (side > 0) {
            // A projecting buttress breaks up the high side of the divide.
            // Leave the opposite, lower pass open to the drainage network.
            Crest buttress = {length*.68f, 16 + 7*SignedValue(branch >> 20), peak.height - 28};
            top = fmaxf(top, Ridge(x, y, saddle, buttress, 2.15f));
            top = fmaxf(top, Ridge(x, y, buttress, tooth, 2.30f));
        }
    }
    return top;
}

float TerrainMountainElevation(uint32_t seed, Vector3 direction, float base,
                               float continentalness, float detail)
{
    // Keep the new divides inland of the lower foothills and their rivers.
    if (continentalness <= .62f || base >= 240) return base;
    float inland = Ramp(.62f, .70f, continentalness);
    Vector3 p = Vector3Scale(direction, SURFACE_RADIUS_BLOCKS);
    int ix = (int)floorf(p.x/SPACING);
    int iy = (int)floorf(p.y/SPACING);
    int iz = (int)floorf(p.z/SPACING);
    float height = base;
    for (int i = 0; i < 8; i++) {
        int x = ix + (i & 1), y = iy + ((i >> 1) & 1), z = iz + (i >> 2);
        uint32_t bits = Mix((Hash3D(x, y, z) ^ seed) + 0xf73401ffu);
        Vector3 center = {x*SPACING + JITTER*SignedValue(bits),
                          y*SPACING + JITTER*SignedValue(bits >> 10),
                          z*SPACING + JITTER*SignedValue(bits >> 20)};
        Vector3 delta = Vector3Subtract(p, center);
        float d2 = Vector3LengthSqr(delta);
        if (d2 >= REACH*REACH) continue;
        float weight = inland * (1 - Ramp(154*154, REACH*REACH, d2));
        float folds = TerrainDirectionalNoise(seed, direction, .041f, 1249u) - .5f;
        float summit = RangeHeight(delta, Vector3Normalize(center), Mix(bits),
                                   detail*23 + folds*7, folds*22 - detail*13);
        summit += detail*9 + folds*7;
        height = fmaxf(height, Lerp(base, summit, weight));
    }
    return fminf(240, height);
}
