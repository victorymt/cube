#include "presentation/render_horizon.h"

#include "presentation/world_renderer.h"
#include "core/config.h"
#include "core/perf.h"
#include "world/world_surface_snapshot.h"
#include "world/world_state.h"
#include "raymath.h"
#include "rlgl.h"

#include <math.h>
#include <string.h>

// Nested lattices share one tangent frame. Each ring doubles the stride,
// from half a chunk near the player to eight chunks at the outer edge.
// Two spare rows keep the old footprint intact while the next one fills.
enum { HALF = 16, SIDE = 2*HALF + 1, CACHE = SIDE + 2, LEVELS = 5,
       STEP = CHUNK_SIZE/2, SAMPLES_PER_FRAME = 80, FADE_FRAMES = 20 };

typedef struct HorizonPoint {
    int x, z;
    bool valid;
    Vector3 planet;
    float ground, sea;
    Biome biome;
    bool wet, rock, wooded, river;
    float slope;
    Vector3 normal;
} HorizonPoint;

typedef struct HorizonRing {
    HorizonPoint points[CACHE][CACHE];
    int next;
    int cx, cz;
    int targetX, targetZ;
    bool ready;
} HorizonRing;

typedef struct HorizonGrid {
    uint64_t anchor;
    SurfaceFrame frame;
    HorizonRing rings[LEVELS];
} HorizonGrid;

static HorizonGrid grids[2];
static HorizonGrid *active, *pending;
static uint64_t generation;
static Vector3 lastOrigin;
static uint64_t anchorId;

// Sampling keeps rolling during a fade. Freeze both footprints, including
// their edge samples, so a later strip cannot overwrite the outgoing coast.
static HorizonGrid snapshots[2];
static HorizonGrid *shown, *outgoing;
static int fadeFrame;

void ResetSurfaceHorizon(void)
{
    active = pending = shown = outgoing = NULL;
    fadeFrame = 0;
}

static Color WaterColor(float depth)
{
    return ColorLerp((Color){ 52, 158, 161, 255 }, (Color){ 20, 70, 112, 255 },
                     Clamp((depth - 1)/14.0f, 0, 1));
}

static HorizonPoint *PointAt(HorizonRing *ring, int x, int z)
{
    return &ring->points[(z%CACHE + CACHE)%CACHE][(x%CACHE + CACHE)%CACHE];
}

static bool Matches(const HorizonPoint *point, int x, int z)
{
    return point->valid && point->x == x && point->z == z;
}

static HorizonGrid *StartGrid(HorizonGrid *grid, SurfaceFrame frame)
{
    memset(grid, 0, sizeof(*grid));
    grid->anchor = ++anchorId;
    grid->frame = frame;
    return grid;
}

static bool SampleGrid(HorizonGrid *grid, Vector3 origin,
                       const SurfaceContract *contract, int *budget)
{
    // Invert the radial projection of the tangent plane when sliding it.
    Vector3 offset = SurfaceFramePlanetToLocal(&grid->frame, origin);
    offset = Vector3Scale(offset, SURFACE_RADIUS_BLOCKS/(SURFACE_RADIUS_BLOCKS + offset.y));
    for (int level = 0; level < LEVELS; ++level) {
        HorizonRing *ring = &grid->rings[level];
        int step = STEP << level;
        // Even coordinates make all four corners vertices of the next ring.
        int cx = 2*(int)roundf(offset.x/(2*step));
        int cz = 2*(int)roundf(offset.z/(2*step));
        // Finish each strip before taking another step. A diagonal move
        // needs more samples than one frame can provide.
        if (ring->next == SIDE*SIDE && (cx != ring->cx || cz != ring->cz)) {
            ring->targetX = ring->cx + (int)Clamp(cx - ring->cx, -2, 2);
            ring->targetZ = ring->cz + (int)Clamp(cz - ring->cz, -2, 2);
            ring->next = 0;
        }
        for (; ring->next < SIDE*SIDE; ring->next++) {
            int x = ring->targetX + ring->next%SIDE - HALF;
            int z = ring->targetZ + ring->next/SIDE - HALF;
            HorizonPoint *point = PointAt(ring, x, z);
            if (Matches(point, x, z)) continue;
            if (level > 0) {
                HorizonPoint *inner = PointAt(ring - 1, 2*x, 2*z);
                if (Matches(inner, 2*x, 2*z)) {
                    *point = *inner;
                    point->x = x;
                    point->z = z;
                    continue;
                }
            }
            if (!*budget) return false;
            (*budget)--;
            Vector3 local = { x*step, 0, z*step };
            Vector3 ray = SurfaceFrameLocalToPlanet(&grid->frame, local);
            SurfaceAddress address = SurfaceAddressFromDirection(
                grid->frame.anchor.bodyId, ray, 0);
            SurfaceContractSample sample;
            if (!SurfaceContractSampleAt(contract, address, &sample)) return false;
            bool wet = sample.waterDepth > 0;
            float ground = sample.elevation + 1;
            float sea = wet ? sample.waterSurface : sample.seaLevel + 1;
            Vector3 up = Vector3Normalize(ray);
            *point = (HorizonPoint){ .x = x, .z = z, .valid = true,
                .planet = Vector3Scale(up, SURFACE_RADIUS_BLOCKS + (wet ? sea : ground)),
                .ground = ground, .sea = sea, .biome = sample.biome, .wet = wet,
                .wooded = sample.woodedStand, .river = sample.riverCorridor,
                .slope = sample.slope,
                .rock = sample.bathymetryMaterial == BATHYMETRY_MATERIAL_ROCK };
            if (wet) point->normal = up;
        }
        ring->cx = ring->targetX;
        ring->cz = ring->targetZ;
        ring->ready = true;
    }
    return true;
}

typedef struct ReliefPoint {
    Vector3 base;
    float ground, water, haze, daylight;
} ReliefPoint;

typedef struct HorizonVertex {
    const HorizonPoint *source;
    ReliefPoint relief;
    Vector3 p;
    Color color;
    bool valid;
    unsigned outside;
} HorizonVertex;

static Vector3 TerrainNormal(HorizonRing *ring, HorizonPoint *point)
{
    if (Vector3LengthSqr(point->normal) > 0) return point->normal;
    HorizonPoint *east = PointAt(ring, point->x + 1, point->z);
    HorizonPoint *north = PointAt(ring, point->x, point->z + 1);
    if (!Matches(east, point->x + 1, point->z) || !Matches(north, point->x, point->z + 1))
        return Vector3Normalize(point->planet);
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(
        Vector3Subtract(east->planet, point->planet),
        Vector3Subtract(north->planet, point->planet)));
    if (Vector3DotProduct(normal, point->planet) < 0) normal = Vector3Negate(normal);
    point->normal = normal;
    return normal;
}

// A quad can safely be discarded only if all four corners lie outside
// the same clip plane. Keep straddling quads for the GPU to clip.
static unsigned OutsidePlanes(Vector3 p, const Matrix *m)
{
    float x = m->m0*p.x + m->m4*p.y + m->m8*p.z + m->m12;
    float y = m->m1*p.x + m->m5*p.y + m->m9*p.z + m->m13;
    float w = m->m3*p.x + m->m7*p.y + m->m11*p.z + m->m15;
    return (x < -w) | ((x > w) << 1) | ((y < -w) << 2) | ((y > w) << 3);
}

static HorizonVertex Project(HorizonRing *ring, HorizonPoint *point,
                             const SurfaceFrame *view,
                             const Matrix *clip, Vector3 sun,
                             Vector3 camera, float radius, const WorldLightingState *light)
{
    Vector3 p = SurfaceFramePlanetToLocal(view, point->planet);
    float range = sqrtf(p.x*p.x + p.z*p.z);
    // Bury the inner skirt under the real voxel terrain. The sampled water
    // must stay below the transparent water pass even at grazing angles.
    float overlap = Clamp((radius - range)/(radius*0.42f), 0, 1);
    p.y -= 1.5f + 40*overlap*overlap;
    if (range <= radius*0.42f) return (HorizonVertex){ 0 };
    float diffuse = fmaxf(0, Vector3DotProduct(TerrainNormal(ring, point), sun));
    float daylight = Clamp(light->ambientStrength*0.58f + light->directStrength*diffuse*0.48f, 0.1f, 1);

    float distance = sqrtf(range*range + (p.y-camera.y)*(p.y-camera.y));
    float haze = 1 - expf(-fmaxf(distance - light->fogStart, 0)*light->fogDensity);
    Color color = { 0 };
    if (point->wet) {
        Color base = ColorLerp(BLACK, WaterColor(point->sea - point->ground), daylight);
        color = ColorLerp(base, light->fogColor, haze);
    }
    p.x += camera.x;
    p.z += camera.z;
    Vector3 datum = p;
    datum.y -= point->wet ? point->sea : point->ground;
    return (HorizonVertex){ point, { datum, point->ground, point->sea, haze, daylight },
                            p, color, true, OutsidePlanes(p, clip) };
}

static void Emit(HorizonVertex v)
{
    rlColor4ub(v.color.r, v.color.g, v.color.b, 255);
    rlVertex3f(v.p.x, v.p.y, v.p.z);
}

// Subdivide only visible land and coast cells. Interpolate ground relative
// to the waterline, never the colour of the sea into the side of a hill.
// Each tile sits on a curved datum, so even a level sea follows the planet.
enum { MAX_TILES = 4, COARSE_LEVEL = 3 };

static ReliefPoint Interpolate(ReliefPoint a, ReliefPoint b, float t)
{
    return (ReliefPoint){ Vector3Lerp(a.base, b.base, t),
        Lerp(a.ground, b.ground, t), Lerp(a.water, b.water, t),
        Lerp(a.haze, b.haze, t), Lerp(a.daylight, b.daylight, t) };
}

static float Top(ReliefPoint p)
{
    return fmaxf(roundf(p.ground), p.water);
}

static void EmitWall(Vector3 a, Vector3 b, float low, float high, Color color)
{
    if (low == high) return;
    rlColor4ub(color.r, color.g, color.b, 255);
    rlVertex3f(a.x, a.y+low, a.z);
    rlVertex3f(b.x, b.y+low, b.z);
    rlVertex3f(b.x, b.y+high, b.z);
    rlVertex3f(a.x, a.y+high, a.z);
}

static Color LandColor(const HorizonPoint *source, float height, float grade, float detail)
{
    if (source->rock) return (Color){ 115, 113, 108, 255 };
    if (source->biome == BIOME_SNOW || (source->biome == BIOME_MOUNTAIN && height >= 166))
        return (Color){ 222, 231, 231, 255 };
    if (source->river) return grade > .28f ? (Color){ 140, 130, 111, 255 }
                                           : (Color){ 112, 139, 72, 255 };
    // Exposed strata on steep scarps, grass in shallow mountain saddles.
    if ((source->biome == BIOME_MOUNTAIN && height + 4*detail >= 126) ||
        grade > .78f + .22f*detail || source->slope > .85f) {
        int bed = (int)height % 13;
        return bed < 2 ? (Color){ 103, 106, 109, 255 } :
               bed < 5 ? (Color){ 158, 151, 137, 255 } : (Color){ 133, 132, 129, 255 };
    }
    if (source->biome == BIOME_DESERT) return (Color){ 210, 188, 136, 255 };
    if (source->biome == BIOME_SWAMP) return (Color){ 94, 111, 65, 255 };
    if (source->wooded || source->biome == BIOME_FOREST) return (Color){ 79, 135, 67, 255 };
    return (Color){ 119, 161, 72, 255 };
}

static Color Lit(Color albedo, ReliefPoint p, float shade, Color fog)
{
    float light = Clamp(p.daylight*shade, .1f, 1)*(1-p.haze);
    return (Color){ albedo.r*light + fog.r*p.haze, albedo.g*light + fog.g*p.haze,
                    albedo.b*light + fog.b*p.haze, 255 };
}

// Two visible sides and the cap of a distant crown. All offsets are
// relative to the stepped surface, including the buried overlap skirt.
static void CrownLayer(Vector3 p, Vector3 camera, float half, float low, float high,
                       Color leaves, ReliefPoint light, Color fog)
{
    float dx = camera.x < p.x ? -half : half;
    float dz = camera.z < p.z ? -half : half;
    Vector3 front = { p.x+dx, p.y, p.z+dz };
    Vector3 side = { p.x+dx, p.y, p.z-dz };
    Vector3 end = { p.x-dx, p.y, p.z+dz };
    EmitWall(front, side, low, high, Lit(leaves, light, .63f, fog));
    EmitWall(front, end, low, high, Lit(leaves, light, .82f, fog));
    Color cap = Lit(leaves, light, 1.12f, fog);
    rlColor4ub(cap.r, cap.g, cap.b, 255);
    rlVertex3f(front.x, p.y+high, front.z);
    rlVertex3f(side.x, p.y+high, side.z);
    rlVertex3f(end.x, p.y+high, side.z);
    rlVertex3f(end.x, p.y+high, end.z);
}

static bool HasTree(const HorizonPoint *source, float y, int level, uint32_t noise)
{
    if (level >= COARSE_LEVEL || source->wet || source->rock || source->river ||
        y <= source->sea+3 || y >= 166 || source->biome == BIOME_DESERT ||
        (source->biome == BIOME_MOUNTAIN && y >= 126)) return false;
    bool dense = source->wooded || source->biome == BIOME_FOREST;
    unsigned threshold = dense ? 39 : 8;
    return (noise & 255) < (threshold << level);
}

static void EmitTree(ReliefPoint center, Vector3 nw, Vector3 ne, Vector3 sw, Vector3 se,
                     float y, int level, uint32_t noise, Vector3 camera, Color fog)
{
    // Jitter within the projected tile so the trunk follows its slope even
    // across a cube edge. Avoid trees on collapsed seam triangles.
    float u = .17f + ((noise >> 8) & 15)*.044f;
    float v = .17f + ((noise >> 12) & 15)*.044f;
    Vector3 p = Vector3Lerp(Vector3Lerp(nw, ne, u), Vector3Lerp(sw, se, u), v);
    float h = 6 + ((noise >> 16) & 7);
    float half = 1.2f + .38f*level + ((noise >> 20) & 3)*.23f;
    Color leaves = noise & (1u << 19) ? (Color){ 38, 103, 74, 255 } : (Color){ 65, 120, 60, 255 };
    CrownLayer(p, camera, .55f, y-.75f, y+2, (Color){ 85, 66, 47, 255 }, center, fog);
    CrownLayer(p, camera, half, y+2, y+h*.69f, leaves, center, fog);
    CrownLayer(p, camera, half*.52f, y+h*.69f, y+h, leaves, center, fog);
}

// At the change from four to two tiles, pairs of fine edge segments
// must meet the same height as the single coarse segment opposite them.
static float EdgeTop(ReliefPoint a, ReliefPoint b, int index, int tiles, bool coarse)
{
    return Top(Interpolate(a, b, coarse ? (index <= 2 ? .25f : .75f) : (index-.5f)/tiles));
}

// Cache only terrain properties. Position, fog, illumination and the inner
// overlap skirt follow the camera each frame. The rolling slot is keyed by
// the cell in the active tangent frame and by its snapped ring boundaries.
typedef struct ReliefTile {
    float height;
    Color top, wall;
    uint32_t tree;
} ReliefTile;

typedef struct ReliefPatch {
    uint64_t anchor;
    int x, z, edges;
    ReliefTile tiles[MAX_TILES][MAX_TILES];
    float west[MAX_TILES], north[MAX_TILES], east[MAX_TILES], south[MAX_TILES];
} ReliefPatch;

static ReliefPatch patches[LEVELS][SIDE-1][SIDE-1];

static ReliefPatch *PreparePatch(HorizonGrid *grid, HorizonVertex a, HorizonVertex b, HorizonVertex c,
                                 HorizonVertex d, int level, int x, int z, int tiles)
{
    HorizonRing *ring = &grid->rings[level];
    int gx = ring->cx + x - HALF - 1, gz = ring->cz + z - HALF - 1;
    ReliefPatch *patch = &patches[level][(unsigned)gz % (SIDE-1)][(unsigned)gx % (SIDE-1)];
    int edges = (x == 1) | ((z == 1) << 1) | ((x == SIDE-1) << 2) | ((z == SIDE-1) << 3);
    if (level+1 < LEVELS && ring[1].ready) edges |= 16;
    if (patch->anchor == grid->anchor && patch->x == gx && patch->z == gz && patch->edges == edges)
        return patch;
    patch->anchor = grid->anchor;
    patch->x = gx;
    patch->z = gz;
    patch->edges = edges;
    bool seam = level == COARSE_LEVEL-1;
    for (int k = 0; k < tiles; k++) {
        patch->west[k] = EdgeTop(a.relief, c.relief, k+1, tiles, seam && x == 1);
        patch->north[k] = EdgeTop(a.relief, b.relief, k+1, tiles, seam && z == 1);
        patch->east[k] = EdgeTop(b.relief, d.relief, k+1, tiles, seam && x == SIDE-1);
        patch->south[k] = EdgeTop(c.relief, d.relief, k+1, tiles, seam && z == SIDE-1);
    }
    uint32_t seed = (uint32_t)gx*73856093u ^ (uint32_t)gz*19349663u;
    for (int j = 0; j < tiles; j++) {
        float v = (j+.5f)/tiles;
        ReliefPoint left = Interpolate(a.relief, c.relief, v);
        ReliefPoint right = Interpolate(b.relief, d.relief, v);
        for (int i = 0; i < tiles; i++) {
            float u = (i+.5f)/tiles;
            ReliefPoint center = Interpolate(left, right, u);
            float dx = right.ground - left.ground;
            float dz = Lerp(c.relief.ground-a.relief.ground, d.relief.ground-b.relief.ground, u);
            float grade = fmaxf(fabsf(dx), fabsf(dz))/(STEP << level);
            uint32_t noise = (seed + (unsigned)(j*tiles+i))*2654435761u;
            noise ^= noise >> 16;
            noise *= 2246822519u;
            noise ^= noise >> 13;
            float detail = (float)(noise >> 24)/255 - .5f;
            if (center.ground > center.water + 2)
                center.ground += detail*fminf(3.5f, grade*(STEP << level)*1.3f/tiles);
            float y = Top(center), depth = center.water - center.ground;
            Color base;
            uint32_t tree = 0;
            const HorizonPoint *source = v < .5f ? (u < .5f ? a.source : b.source)
                                                  : (u < .5f ? c.source : d.source);
            if (depth > .5f) base = WaterColor(depth);
            else if (!source->river && !source->rock && source->biome != BIOME_SNOW &&
                     y <= center.water + 3.5f + detail && grade < .78f) {
                // Keep the sediment strip distinct from the adjacent upland.
                base = (Color){ 220, 194, 131, 255 };
            } else {
                // Blend land colours alone. Mixing in wet corner colours
                // smears the waterline across a whole hillside.
                Color north = ColorLerp(LandColor(a.source, y, grade, detail),
                                        LandColor(b.source, y, grade, detail), u);
                Color south = ColorLerp(LandColor(c.source, y, grade, detail),
                                        LandColor(d.source, y, grade, detail), u);
                base = ColorLerp(north, south, v);
                if (!(edges & 15) && grade < .45f && HasTree(source, y, level, noise)) tree = noise;
                base = ColorLerp(BLACK, base, tree ? .75f : .93f + .14f*detail);
            }
            Color wall = ColorLerp(base, (Color){ 109, 101, 90, 255 }, .54f);
            patch->tiles[j][i] = (ReliefTile){ y, base, wall, tree };
        }
    }
    return patch;
}

static void EmitRelief(HorizonGrid *grid, HorizonVertex a, HorizonVertex b, HorizonVertex c, HorizonVertex d,
                       Color fog, int level, int x, int z, Vector3 camera)
{
    if (a.source->wet && b.source->wet && c.source->wet && d.source->wet) {
        Emit(a); Emit(c); Emit(d); Emit(b);
        return;
    }
    int tiles = level < COARSE_LEVEL ? MAX_TILES : MAX_TILES/2;
    ReliefPatch *patch = PreparePatch(grid, a, b, c, d, level, x, z, tiles);
    ReliefPoint rows[2][MAX_TILES+1];
    for (int j = 0; j <= tiles; j++) {
        float t = (float)j/tiles;
        ReliefPoint left = Interpolate(a.relief, c.relief, t);
        ReliefPoint right = Interpolate(b.relief, d.relief, t);
        ReliefPoint *row = rows[j%2], *prev = rows[1-j%2];
        for (int i = 0; i <= tiles; i++) {
            row[i] = Interpolate(left, right, (float)i/tiles);
            if (!i || !j) continue;
            ReliefPoint nw = prev[i-1], ne = prev[i], sw = row[i-1], se = row[i];
            ReliefPoint center = { .daylight = (nw.daylight+ne.daylight+sw.daylight+se.daylight)*.25f,
                                   .haze = (nw.haze+ne.haze+sw.haze+se.haze)*.25f };
            ReliefTile tile = patch->tiles[j-1][i-1];
            float y = tile.height;
            Color top = Lit(tile.top, center, 1, fog);
            rlColor4ub(top.r, top.g, top.b, 255);
            rlVertex3f(nw.base.x, nw.base.y+y, nw.base.z);
            rlVertex3f(sw.base.x, sw.base.y+y, sw.base.z);
            rlVertex3f(se.base.x, se.base.y+y, se.base.z);
            rlVertex3f(ne.base.x, ne.base.y+y, ne.base.z);
            if (tile.tree) EmitTree(center, nw.base, ne.base, sw.base, se.base,
                                    y, level, tile.tree, camera, fog);
            float west = i > 1 ? patch->tiles[j-1][i-2].height : patch->west[j-1];
            float north = j > 1 ? patch->tiles[j-2][i-1].height : patch->north[i-1];
            if (west != y || (i == tiles && patch->east[j-1] != y)) {
                Color side = Lit(tile.wall, center, .68f + .3f*center.haze, fog);
                EmitWall(nw.base, sw.base, y, west, side);
                if (i == tiles) EmitWall(ne.base, se.base, y, patch->east[j-1], side);
            }
            if (north != y || (j == tiles && patch->south[i-1] != y)) {
                Color side = Lit(tile.wall, center, .82f + .17f*center.haze, fog);
                EmitWall(nw.base, ne.base, y, north, side);
                if (j == tiles) EmitWall(sw.base, se.base, y, patch->south[i-1], side);
            }
        }
    }
}

static bool SameFootprint(const HorizonGrid *a, const HorizonGrid *b)
{
    if (a->anchor != b->anchor) return false;
    for (int i = 0; i < LEVELS; ++i) {
        const HorizonRing *r = &a->rings[i], *s = &b->rings[i];
        if (r->cx != s->cx || r->cz != s->cz) return false;
    }
    return true;
}

static void PublishGrid(bool complete)
{
    // During initial loading, display each available ring immediately.
    if (!shown) {
        if (active->rings[LEVELS-1].ready) {
            shown = snapshots;
            *shown = *active;
        }
        return;
    }
    if (outgoing) {
        // A quick reversal retraces the same mask. For continued motion,
        // finish this pair before picking up the newest sampled footprint.
        if (SameFootprint(active, outgoing)) {
            if (--fadeFrame > 0) return;
            shown = outgoing;
        } else if (++fadeFrame < FADE_FRAMES) return;
        outgoing = NULL;
    }
    if (!complete || SameFootprint(active, shown)) return;
    outgoing = shown;
    shown = shown == snapshots ? snapshots + 1 : snapshots;
    *shown = *active;
    fadeFrame = 1;
}

static void DrawHorizonGrid(HorizonGrid *grid, SurfaceFrame view, Matrix clip, Vector3 camera,
                            Vector3 sun, float radius, const WorldLightingState *lighting)
{
    HorizonVertex rows[2][SIDE];
    bool drawing = false;
    for (int level = 0; level < LEVELS; level++) {
        HorizonRing *ring = &grid->rings[level];
        if (!ring->ready) break;
        HorizonRing *inner = level ? ring - 1 : NULL;
        int left = inner ? (inner->cx - HALF)/2 : 0;
        int right = left + HALF;
        int top = inner ? (inner->cz - HALF)/2 : 0;
        int bottom = top + HALF;
        for (int j = 0; j < SIDE; j++) {
            HorizonVertex *row = rows[j%2], *prev = rows[1-j%2];
            int z = ring->cz + j - HALF;
            for (int i = 0; i < SIDE; i++) {
                int x = ring->cx + i - HALF;
                if (inner && x > left && x < right && z > top && z < bottom) {
                    row[i] = (HorizonVertex){ 0 };
                    continue;
                }
                // Snap odd vertices to the coarser lattice. Use the same
                // point and normal on both sides of each shared edge.
                bool edge = !i || !j || i == SIDE-1 || j == SIDE-1;
                HorizonRing *source = ring;
                int sx = x, sz = z;
                if (edge && level+1 < LEVELS && ring[1].ready) {
                    source = ring + 1;
                    sx = (x - i%2)/2;
                    sz = (z - j%2)/2;
                }
                HorizonPoint *point = PointAt(source, sx, sz);
                row[i] = Matches(point, sx, sz)
                    ? Project(source, point, &view, &clip, sun, camera, radius, lighting)
                    : (HorizonVertex){ 0 };
                if (!i || !j || !row[i].valid || !row[i-1].valid ||
                    !prev[i].valid || !prev[i-1].valid) continue;
                if (row[i].outside & row[i-1].outside & prev[i].outside & prev[i-1].outside)
                    continue;
                if (!drawing) {
                    rlDrawRenderBatchActive();
                    rlDisableBackfaceCulling();
                    rlBegin(RL_QUADS);
                    PerfRecordDrawCall(PERF_DRAW_SOLID);
                    drawing = true;
                }
                EmitRelief(grid, prev[i-1], prev[i], row[i-1], row[i],
                           lighting->fogColor, level, i, j, camera);
            }
        }
    }
    if (drawing) {
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
}

float DrawSurfaceHorizon(Vector3 camera, int distanceChunks,
                        const WorldLightingState *lighting)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    if (!lighting || lighting->underwaterAmount > 0.01f || !context.active ||
        context.kind != WORLD_SURFACE_HOME || WorldTerrainMode() != TERRAIN_VARIED ||
        distanceChunks < 1) return 0;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    if (!contract) return 0;
    SurfaceFrame view = SurfaceFrameAtMapCoordinates(context.bodyId,
        context.originX + camera.x, context.originZ + camera.z, 0);
    float travel = active ? Vector3DistanceSqr(view.origin, active->frame.origin) : 0;
    if (!active || generation != WorldCurrentGeneration() || travel > 1024*1024 ||
        Vector3DistanceSqr(view.origin, lastOrigin) > 64*64) {
        ResetSurfaceHorizon();
        active = StartGrid(grids, view);
        generation = WorldCurrentGeneration();
    } else if (!pending && travel > 512*512) {
        // Keep the old plane sliding while the next anchor fills in. Only
        // publish complete replacements, never a sweep of half-drawn rows.
        pending = StartGrid(active == grids ? grids + 1 : grids, view);
    }
    lastOrigin = view.origin;
    int budget = SAMPLES_PER_FRAME;
    bool complete = SampleGrid(active, view.origin, contract, &budget);
    if (pending && SampleGrid(pending, view.origin, contract, &budget)) {
        active = pending;
        complete = true;
        pending = NULL;
    }
    float radius = (float)distanceChunks * CHUNK_SIZE;
    Vector3 sun = Vector3Subtract(SurfaceFrameLocalToPlanet(&view, lighting->sunDirection),
                                  view.origin);
    Matrix clip = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    PublishGrid(complete);
    // Very short view distances have too few intact cells outside the
    // inner skirt for a continuous band of overlap.
    float overlapRadius = shown && distanceChunks >= 5 ? radius : 0;
    if (outgoing) {
        float t = (float)fadeFrame / FADE_FRAMES;
        float fraction = t*t*(3-2*t);
        if (WorldRendererBeginHorizonFade(fraction, false)) {
            DrawHorizonGrid(outgoing, view, clip, camera, sun, radius, lighting);
            EndShaderMode();
            if (WorldRendererBeginHorizonFade(fraction, true)) {
                DrawHorizonGrid(shown, view, clip, camera, sun, radius, lighting);
                EndShaderMode();
                return overlapRadius;
            }
        }
        outgoing = NULL;
    }
    DrawHorizonGrid(shown ? shown : active, view, clip, camera, sun, radius, lighting);
    return overlapRadius;
}
