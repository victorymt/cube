#include "world/terrain_littoral_internal.h"
#include "world/chunks.h"
#include "raymath.h"
#include <math.h>

// A wave-cut inlet crosses a real shoreline. Project sites onto the sphere
// before orienting them so neither a chunk nor a face edge resets a cave.
// The furthest site that can affect a sample is within hypot(SHELL,REACH)
// of it before jitter, so the eight surrounding lattice points suffice.
enum { PITCH = 164, SHELL = 90, REACH = 108, JITTER = 15 };
_Static_assert((PITCH-JITTER)*(PITCH-JITTER) > SHELL*SHELL + REACH*REACH,
               "sea cave outside lookup tile");

typedef struct Inlet {
    Vector3 center, inland, across;
    float width, height, bend;
} Inlet;

typedef struct InletTile {
    bool valid;
    uint32_t seed;
    int x, y, z, count;
    Inlet sites[8];
} InletTile;

static float Offset(uint32_t bits)
{
    return ((float)(bits & 255u)/127.5f - 1)*JITTER;
}

static bool CrossesShore(uint32_t seed, Vector3 center, Vector3 axis, Vector3 *inland)
{
    Vector3 arm = Vector3Scale(axis,50);
    SurfaceTerrainSample a = {0}, b = {0};
    float h = TerrainHomeBaselineAtDirection(seed,Vector3Normalize(Vector3Add(center,arm)),&a);
    float k = TerrainHomeBaselineAtDirection(seed,Vector3Normalize(Vector3Subtract(center,arm)),&b);
    if (h < HOME_SEA_LEVEL && a.continentalness < .5f &&
        k > HOME_SEA_LEVEL+48 && b.strata.kind == PROVINCE_HEADLAND)
        *inland = Vector3Negate(axis);
    else if (k < HOME_SEA_LEVEL && b.continentalness < .5f &&
             h > HOME_SEA_LEVEL+48 && a.strata.kind == PROVINCE_HEADLAND)
        *inland = axis;
    else return false;
    return true;
}

static const InletTile *Inlets(uint32_t seed, Vector3 p)
{
    static _Thread_local InletTile tile;
    int x = (int)floorf(p.x/PITCH), y = (int)floorf(p.y/PITCH), z = (int)floorf(p.z/PITCH);
    if (tile.valid && tile.seed == seed && tile.x == x && tile.y == y && tile.z == z)
        return &tile;
    tile = (InletTile){.valid=true,.seed=seed,.x=x,.y=y,.z=z};
    for (int i=0; i<8; ++i) {
        int u=x+(i&1), v=y+((i>>1)&1), w=z+(i>>2);
        uint32_t h = Hash3D(u, v, w) ^ seed ^ 0x469efa13u;
        Vector3 c = {u*PITCH + Offset(h), v*PITCH + Offset(h>>8), w*PITCH + Offset(h>>16)};
        if (fabsf(Vector3Length(c)-SURFACE_RADIUS_BLOCKS) > SHELL) continue;
        Vector3 n = Vector3Normalize(c);
        c = Vector3Scale(n,SURFACE_RADIUS_BLOCKS);
        Vector3 side = Vector3Normalize(Vector3CrossProduct(n,(Vector3){0,1,0}));
        Vector3 axis = Vector3RotateByAxisAngle(side,n,(float)(h>>24)*.006136f);
        Vector3 inland;
        if (!CrossesShore(seed,c,axis,&inland) &&
            !CrossesShore(seed,c,Vector3CrossProduct(n,axis),&inland)) continue;
        tile.sites[tile.count++] = (Inlet){c, inland, Vector3CrossProduct(n,inland),
            15+(float)(h&15u), 14+(float)((h>>8)&15u), Offset(h>>16)*.38f};
    }
    return &tile;
}

void TerrainLittoralCave(uint32_t seed, Vector3 direction, int step, SurfaceTerrainSample *s)
{
    if (s->continentalness < .496f || s->continentalness > .516f ||
        fabsf(direction.y) > .85f || s->strata.layers.count || s->landform.hasWater ||
        (s->strata.kind != PROVINCE_NONE && s->strata.kind != PROVINCE_HEADLAND) ||
        (s->continentalness < .5f && s->elevation >= HOME_SEA_LEVEL)) return;
    // Keep a single distant sample from widening the opening to a whole patch.
    float major = fmaxf(fabsf(direction.x),fmaxf(fabsf(direction.y),fabsf(direction.z)));
    float spacing = (2*SURFACE_RADIUS_BLOCKS/SURFACE_FACE_BLOCKS)*major*sqrtf(major)*step;
    if (spacing >= 32) return;
    Vector3 p = Vector3Scale(direction,SURFACE_RADIUS_BLOCKS);
    const InletTile *tile = Inlets(seed,p);
    int bottom = INT16_MAX, top = INT16_MIN;
    for (int i=0; i<tile->count; ++i) {
        const Inlet *inlet = tile->sites+i;
        Vector3 d = Vector3Subtract(p,inlet->center);
        if (Vector3LengthSqr(d) > REACH*REACH) continue;
        float x = (Vector3DotProduct(d,inlet->inland)-18)/84;
        float z = Vector3DotProduct(d,inlet->across)-inlet->bend*sinf(x*4);
        float breadth = inlet->width*Clamp((32-spacing)/20,0,1);
        float cross = z*z/(breadth*breadth);
        float radius = x*x + cross;
        if (radius >= 1) continue;
        // A drowned channel runs down the middle. Raised benches on either
        // side and at the back stay dry, below the scalloped vault.
        float joint = TerrainDirectionalNoise(seed,direction,1.f/23,2137u)-.5f;
        float arch = sqrtf(1-radius);
        float channel = x > 0 ? radius : cross;
        int low = HOME_SEA_LEVEL+2-(int)lroundf(9*Clamp((.62f-channel)*2,0,1));
        int high = HOME_SEA_LEVEL+3+(int)lroundf(arch*(inlet->height+12*joint));
        if (low < bottom) bottom = low;
        if (high > top) top = high;
    }
    if (bottom >= top) return;
    int water = bottom > HOME_SEA_LEVEL+1 ? bottom : HOME_SEA_LEVEL+1;
    if (TerrainLayersAddCavity(&s->strata.layers,bottom,top,water))
        s->strata.kind = PROVINCE_HEADLAND;
}

BlockType TerrainHeadlandRock(const SurfaceTerrainSample *s, int radial)
{
    // Dipping sedimentary beds continue down to the wave-cut platform even
    // under hundreds of metres of overburden. Dark seams divide pale caps.
    int bed = (radial+(int)floorf(s->erosion*31+s->ridge*6))%113;
    if (bed < 5 || (bed >= 46 && bed < 49)) return BLOCK_SHALE;
    if (bed < 22) return BLOCK_SANDSTONE;
    if (bed < 67) return BLOCK_LIMESTONE;
    if (bed < 84) return BLOCK_CHALK;
    if (bed < 92) return BLOCK_SHALE;
    return BLOCK_DOLOMITE;
}
