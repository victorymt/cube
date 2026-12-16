#include "world/terrain_mountains_internal.h"
#include "world/chunks.h"
#include "world/terrain.h"
#include "raymath.h"
#include <math.h>

// A range sits in the tangent plane of one jittered 3D lattice point.
// The support plus jitter cannot exceed the spacing: when a lattice corner
// drops out of the eight-corner search its influence is already zero.
enum { SPACING = 30000, JITTER = 6200, REACH = SPACING - JITTER };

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

// A ridge segment divides two catchments. Its convex upper flank gives
// way to a resistant wall, then to a concave scree apron. Relief is in
// metres so a smaller spur also has a narrower supporting rock mass.
static float Ridge(float x, float y, Crest a, Crest b, float aspect)
{
    float dx = b.along-a.along, dy = b.across-a.across;
    x -= a.along;
    y -= a.across;
    float t = Clamp((x*dx+y*dy)/(dx*dx+dy*dy),0,1);
    float h = Lerp(a.height,b.height,t);
    float d = hypotf(x-t*dx, y-t*dy) * aspect;
    float wall = .17f*h * Ramp(.085f*h, .27f*h, d);
    float core = h - .72f*d - wall;
    float apron = .45f*h - .26f*d;
    return fmaxf(core,apron);
}

// Main divide with passes, hanging side valleys and tributary spurs.
// Each massif has a single tangent frame, including at a cube corner.
static float RangeHeight(Vector3 delta, Vector3 up, uint32_t shape,
                         float warp, float fracture)
{
    Vector3 pole = fabsf(up.y) < .95f ? (Vector3){0,1,0} : (Vector3){0,0,1};
    Vector3 east = Vector3Normalize(Vector3CrossProduct(up, pole));
    Vector3 north = Vector3CrossProduct(east, up);
    Vector3 axis = Vector3Normalize(Vector3Add(Vector3Scale(east, SignedValue(shape)),
                                             Vector3Scale(north, SignedValue(shape >> 10))));
    float x = Vector3DotProduct(delta,axis)+warp;
    float y = Vector3DotProduct(delta,Vector3CrossProduct(axis,up))+fracture;
    float rank = .5f+.5f*SignedValue(shape >> 20);
    float elevation = 1150+3500*rank + 3550*Ramp(.7f,1,rank);
    float relief = 0;
    for (int side=-1; side<=1; side+=2) {
        Crest a = {0,0,elevation};
        for (int i=1; i<=6; ++i) {
            shape = Mix(shape + (uint32_t)i);
            float length = 2840+650*SignedValue(shape);
            float bend = 1560*SignedValue(shape >> 10);
            float h = elevation * (1-.086f*i) * ((i&1) ? .68f : 1.0f);
            Crest b = {a.along+side*length, a.across+bend,
                       h*(1+.18f*SignedValue(shape >> 20))};
            relief = fmaxf(relief,Ridge(x,y,a,b,.85f+SignedValue(shape)*.17f));
            if (i&1) {
                for (int branch=-1;branch<=1;branch+=2) {
                    uint32_t key = Mix(shape+(uint32_t)branch);
                    float offset = branch*(2250+650*SignedValue(key));
                    Crest rib = {a.along+side*(1200+900*SignedValue(key >> 10)),
                                 a.across+offset, a.height*(.65f+.12f*SignedValue(key >> 20))};
                    Crest toe = {rib.along+side*2320,rib.across+offset*.9f,rib.height*.55f};
                    relief = fmaxf(relief,Ridge(x,y,a,rib,1.14f));
                    relief = fmaxf(relief,Ridge(x,y,rib,toe,1.04f));
                }
            }
            a = b;
        }
    }
    return fmaxf(0,relief);
}

float TerrainMountainElevation(uint32_t seed, Vector3 direction, float base,
                               float continentalness, float detail)
{
    if (continentalness <= .51f) return base;
    float inland = Ramp(.51f,.61f,continentalness);
    Vector3 p = Vector3Scale(direction,SURFACE_RADIUS_BLOCKS);
    int ix = (int)floorf(p.x/SPACING), iy = (int)floorf(p.y/SPACING);
    int iz = (int)floorf(p.z/SPACING);
    float relief = 0;
    float fold = TerrainDirectionalNoise(seed,direction,1.f/5200,1249u) - .5f;
    float fault = TerrainDirectionalNoise(seed,direction,1.f/1800,1271u) - .5f;
    for (int i=0; i<8; ++i) {
        int x = ix+(i&1), y = iy+((i>>1)&1), z = iz+(i>>2);
        uint32_t bits = Mix((Hash3D(x,y,z)^seed)+0xf73401ffu);
        Vector3 center = {x*SPACING+JITTER*SignedValue(bits),
                          y*SPACING+JITTER*SignedValue(bits>>10),
                          z*SPACING+JITTER*SignedValue(bits>>20)};
        Vector3 delta = Vector3Subtract(p,center);
        float d2 = Vector3LengthSqr(delta);
        if (d2 >= (float)REACH*REACH) continue;
        float weight = 1-Ramp(14500.f*14500, (float)REACH*REACH, d2);
        float h = RangeHeight(delta,Vector3Normalize(center),Mix(bits),
                              fold*940 + detail*9, fault*370 - fold*1090);
        relief = fmaxf(relief,weight*h);
    }
    // Even away from a principal divide the uplands have exposed folds.
    float foldRelief = 1-fabsf(fold*2);
    float foothills = 800*Ramp(.54f,.80f,continentalness) *
        Ramp(.3f,1,foldRelief) * (.60f+fault*.5f);
    if (relief > 0) {
        float ribs = TerrainDirectionalNoise(seed,direction,1.f/380,1261u);
        float rock = TerrainDirectionalNoise(seed,direction,1.f/90,1291u);
        relief += Ramp(0,1400,relief)*(185*(ribs-.5f)+45*(rock-.5f)+detail*8);
    }
    return base+inland*(foothills+fmaxf(0,relief));
}

// Use a tetrahedron around the sample so the gradient stays in world space
// across cube edges and poles. The atlas slope belongs to a river reach.
static Vector3 MountainGradient(uint32_t seed, Vector3 direction)
{
    const Vector3 corners[] = {{1,1,1}, {1,-1,-1}, {-1,1,-1}, {-1,-1,1}};
    const float span = 2.25f;
    Vector3 gradient = {0};
    for (int i = 0; i < 4; ++i) {
        Vector3 step = Vector3Scale(corners[i], span / SURFACE_RADIUS_BLOCKS);
        Vector3 p = Vector3Normalize(Vector3Add(direction, step));
        float height = TerrainHomeBaselineAtDirection(seed, p, NULL);
        gradient = Vector3Add(gradient, Vector3Scale(corners[i], height));
    }
    // Remove the radial component left by curvature over the sample span.
    Vector3 radial = Vector3Scale(direction, Vector3DotProduct(gradient, direction));
    return Vector3Scale(Vector3Subtract(gradient, radial), 1 / (4 * span));
}

BlockType TerrainMountainSurface(uint32_t seed, Vector3 direction, int height)
{
    if (height < 125) return BLOCK_GRASS;
    Vector3 gradient = MountainGradient(seed, direction);
    float slope = Vector3Length(gradient);
    Vector3 east = Vector3CrossProduct(direction, (Vector3){0,1,0});
    float exposure = Vector3DotProduct(gradient, east);
    float drift = TerrainDirectionalNoise(seed, direction, .024f, 1279u) - .5f;
    // A west wind strips the windward scarp. Higher up, only the steepest
    // ribs protrude through the snowfields on the sheltered side.
    float snowline = 2420 - 1650*fabsf(direction.y) + 360*drift +
                    150*exposure + 1150*fmaxf(0,slope-.65f);
    if (height >= snowline && slope < 1.75f + .36f*drift) return BLOCK_SNOW;
    if (height < fminf(snowline-120, 1660+220*drift) &&
        slope < .65f+.28f*drift) return BLOCK_GRASS;
    if (slope > 1.34f+drift*.25f) return BLOCK_SLATE;
    if (slope > .78f+drift*.3f) return BLOCK_GNEISS;
    return BLOCK_STONE;
}
