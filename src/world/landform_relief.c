#include "world/landform_relief_internal.h"
#include "raymath.h"
#include <math.h>
#include <stdlib.h>

// Resolve bends more finely than the longitudinal profile. Each drop
// retains its full head and can still form a waterfall and plunge pool.
enum { STEP = SURFACE_FACE_BLOCKS / LANDFORM_RESOLUTION, SEGMENTS = 6,
       MAX_SPANS = 5, LINKS = SEGMENTS * MAX_SPANS, VALLEY_RADIUS = 810 };

typedef struct LandformRiver {
    Vector3 axis[LINKS + 1];
    float bend[LINKS + 1], width[LINKS + 1], distance[LINKS + 1];
    float level[SEGMENTS + 1];
    Vector3 low, high;
    int spans;
} LandformRiver;

static float Ease(float t)
{
    t = Clamp(t, 0, 1);
    return t*t*(3-2*t);
}

// A junction has a preferred direction of flow. Keep the larger discharge
// on the through path and turn the smaller branches toward the outlet.
static const LandformCell *MainInflow(const LandformAtlas *a, uint32_t id)
{
    const LandformCell *main = NULL;
    for (int e = 0; e < 4; ++e) {
        const LandformCell *n = &a->cells[LandformNeighbor(id, e)];
        if (n->downstream == id && n->width > 0 &&
            (!main || n->discharge > main->discharge)) main = n;
    }
    return main;
}

static Vector3 FlowAt(const LandformAtlas *a, const LandformCell *c,
                      const LandformCell *main, const LandformCell *incoming)
{
    Vector3 out = Vector3Normalize(Vector3Subtract(a->cells[c->downstream].direction,
                                                    c->direction));
    if (!main) return out;
    Vector3 in = Vector3Normalize(Vector3Subtract(c->direction, main->direction));
    if (incoming && main != incoming) {
        // Fan the arms apart before they meet, including opposite feeders.
        in = Vector3Normalize(Vector3Subtract(c->direction, incoming->direction));
        out = Vector3Scale(out, 1.45f);
    }
    return Vector3Normalize(Vector3Add(in, out));
}

static float LateralSlope(Vector3 flow, Vector3 axis, Vector3 side)
{
    return Clamp(Vector3DotProduct(flow, side) / fmaxf(.4f, Vector3DotProduct(flow, axis)),
                 -1.45f, 1.45f);
}

// The flood gives a connected drainage graph, not a topographic profile.
// For the main stems, pick low passes along transverse sections of the
// original relief. Enforce a downhill course with common confluence levels.
static void TraceRiver(const LandformAtlas *a, uint32_t id, const LandformBuildInput *input)
{
    const LandformCell *c = &a->cells[id];
    const LandformCell *d = &a->cells[c->downstream];
    LandformRiver *river = &a->riversByIndex[c->riverIndex];
    Vector3 side = Vector3Normalize(Vector3CrossProduct(c->direction, d->direction));
    float length = Vector3Distance(c->direction, d->direction);
    float pass[SEGMENTS + 1] = {0};
    river->axis[0] = c->direction;
    river->level[0] = c->spill;
    float last = 0;
    for (int k = 1; k < SEGMENTS; ++k) {
        float t = (float)k / SEGMENTS;
        Vector3 centre = Vector3Lerp(c->direction, d->direction, t);
        float best = INFINITY, shift = 0;
        for (int i = -2; i <= 2; ++i) {
            float offset = .09f*i;
            Vector3 point = Vector3Normalize(Vector3Add(centre, Vector3Scale(side, offset*length)));
            float h = input->baseline(point, input->user).elevation;
            float cost = h + 210*(offset-last)*(offset-last) + 65*offset*offset;
            if (cost < best) {
                best = cost;
                shift = offset;
                pass[k] = offset;
                river->level[k] = Clamp(h, d->spill, river->level[k-1]);
            }
        }
        last = shift;
    }
    river->level[SEGMENTS] = d->spill;

    // Project a cubic spline onto the sphere. In steep, confined relief the
    // passes pin the bed. On gentler grades the channel migrates across the
    // valley. Its wavelength and phase vary with the reach and its rock.
    Vector3 axis = Vector3Normalize(Vector3Subtract(d->direction, c->direction));
    float slope[SEGMENTS+1], offset[SEGMENTS+1] = {0};
    const LandformCell *inlet = MainInflow(a, id), *primary = MainInflow(a, c->downstream);
    slope[0] = LateralSlope(FlowAt(a, c, inlet, NULL), axis, side)/SEGMENTS;
    slope[SEGMENTS] = d->width > 0 ? LateralSlope(FlowAt(a, d, primary, c), axis, side)/SEGMENTS : 0;
    float mobility = 1 - Ease((c->slope - .015f)/.16f);
    // Keep a confined chute on the chord between its surveyed passes.
    // Reprojecting intermediate points moves the thin lip of a cascade.
    river->spans = mobility > 0 ? MAX_SPANS : 1;
    int links = SEGMENTS*river->spans;
    river->axis[links] = d->direction;
    float phase = c->spill*.117f + c->hardness*8 +
                  Vector3DotProduct(c->direction, (Vector3){123, 247, -307});
    float frequency = 8 + 3*c->runoff + 3.5f*sinf(phase*.23f);
    float breadth = 1 - .45f*Ease((c->width-35)/65);
    for (int k = 1; k < SEGMENTS; ++k) {
        float t = (float)k/SEGMENTS, u = 1-t;
        float drift = .105f*(1-.50f*c->hardness)*sinf(phase + t*frequency);
        float hollow = .51f*pass[k] + .19f*(pass[k-1]+pass[k+1]);
        float turn = SEGMENTS*t*u*(slope[0]*u*u*u - slope[SEGMENTS]*t*t*t);
        offset[k] = Lerp(pass[k], turn + 16*t*t*u*u*(hollow + breadth*drift), mobility);
    }
    for (int k = 1; k < SEGMENTS; ++k) slope[k] = .5f*(offset[k+1]-offset[k-1]);
    for (int i = 1; i < links; ++i) {
        int k = i/river->spans;
        float t = (float)(i%river->spans)/river->spans, u = 1-t;
        float shift = Lerp(offset[k],offset[k+1],Ease(t)) +
                      t*u*(u*slope[k] - t*slope[k+1]);
        Vector3 centre = Vector3Lerp(c->direction,d->direction,(float)i/links);
        river->axis[i] = Vector3Normalize(Vector3Add(centre,Vector3Scale(side,length*shift)));
    }
    // A small tributary retains its own width until the last approach.
    // Narrow springs at their head, keeping steep plunge pools unobstructed.
    for (int i = 0; i <= links; ++i) {
        float t = (float)i/links;
        float join = primary == c ? t : Ease((t-.8f)/.2f);
        float width = Lerp(c->width, fmaxf(c->width,d->width), join);
        float variation = 4*t*(1-t)*(.15f*sinf(17*t+phase) + .09f*sinf(7*t-phase));
        if (!inlet) variation -= .65f*(1-Ease(t/.46f));
        river->width[i] = fmaxf(6, width*(1 + mobility*variation));
    }
    river->low = river->high = c->direction;
    for (int i = 1; i <= links; ++i) {
        Vector3 p = river->axis[i];
        river->low = Vector3Min(river->low, p);
        river->high = Vector3Max(river->high, p);
        Vector3 before = Vector3Subtract(p, river->axis[i-1]);
        river->distance[i] = river->distance[i-1] + Vector3Length(before)*SURFACE_RADIUS_BLOCKS;
        if (i == links) break;
        Vector3 after = Vector3Subtract(river->axis[i+1], p);
        float bend = Vector3DotProduct(Vector3Normalize(after),
                                      Vector3CrossProduct(Vector3Normalize(before), p));
        river->bend[i] = Clamp(4*bend,-1,1)*mobility;
    }
}

bool LandformTraceValleys(LandformAtlas *a, const LandformBuildInput *input)
{
    // Drainage area is in square metres. At this scale a single atlas
    // cell already dwarfs the former headwater threshold of 14000 m².
    a->rivers = 0;
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; ++i) {
        LandformCell *c = &a->cells[i];
        c->width = 0;
        if (c->downstream == LANDFORM_NONE || c->elevation <= a->seaLevel ||
            c->area < 12500000) continue;
        c->riverIndex = a->rivers++;
        c->width = Clamp(5 + sqrtf(c->discharge)*.0045f, 9, 112);
    }
    size_t count = a->rivers ? a->rivers : 1;
    a->riversByIndex = calloc(count, sizeof(*a->riversByIndex));
    if (!a->riversByIndex) return false;
    a->bytes += count * sizeof(*a->riversByIndex);
    for (uint32_t i = 0; i < LANDFORM_CELL_COUNT; ++i) {
        const LandformCell *c = &a->cells[i];
        if (c->width > 0) TraceRiver(a, i, input);
    }
    return true;
}

typedef struct Valley {
    float distance, width, level, grade, hardness, bedLevel, pool, bar;
    const LandformCell *cell;
} Valley;

// Preserve the head at both ends of every reach, including confluences.
// Concentrate the drop of a steep reach at resistant ledges. The channel
// bed falls ahead of the lip, leaving a connected water curtain over the
// scarp. A plunge pool dissipates the drop before the next ledge.
static void Ledge(float head, float tail, float length, float t, float across,
                  float hardness, float *water, float *floor, float *pool)
{
    float drop = head - tail;
    float level = Lerp(head, tail, t);
    *water = *floor = level;
    *pool = 0;
    if (drop < 85 || drop < .36f*length) return;
    float weight = Ease((drop - 85)/65) * Ease((drop/length - .36f)/.23f);
    // On the outer valley walls diffuse the incision into the hillslope.
    float distance = fabsf(across);
    float span = 1.6f + 1.25f*fmaxf(0, distance - 17);
    weight *= 1 - Ease((distance - 65)/110);
    if (weight <= 0) return;
    int shelves = drop > 230 && length > 175 ? 2 : 1;
    float flow = 0, bed = 0;
    for (int i = 0; i < shelves; ++i) {
        float lip = (i + .38f + .22f*hardness)/shelves;
        // Oblique bedding and broken ledges offset each side differently.
        float fold = 3.2f*sinf(across*.19f + head*.046f) +
                     1.6f*sinf(across*.57f) + across*(hardness-.5f);
        float x = (t - lip)*length + fold*Ease(8*t)*Ease(8*(1-t));
        flow += Ease(.5f + x/span);
        bed += Ease(.5f + (x+6.5f)/(span+2));
        *pool += Ease(x/6)*(1-Ease((x-8)/22));
    }
    float fraction = weight*(.82f + .12f*hardness);
    *water = Lerp(level, head - drop*flow/shelves, fraction);
    *floor = Lerp(level, head - drop*bed/shelves, fraction);
    *pool *= weight;
}

static Valley Project(const LandformAtlas *a, const LandformCell *c, Vector3 p)
{
    const LandformRiver *r = &a->riversByIndex[c->riverIndex];
    Valley v = {.distance = INFINITY, .cell = c, .hardness = c->hardness};
    float distances[LINKS], positions[LINKS];
    int links = SEGMENTS*r->spans;
    for (int i = 0; i < links; ++i) {
        Vector3 delta = Vector3Subtract(r->axis[i+1], r->axis[i]);
        Vector3 q = Vector3Subtract(p, r->axis[i]);
        float t = Clamp(Vector3DotProduct(q, delta) / Vector3LengthSqr(delta), 0, 1);
        distances[i] = Vector3LengthSqr(Vector3Subtract(q, Vector3Scale(delta, t)));
        positions[i] = t;
        v.distance = fminf(v.distance, distances[i]);
    }
    // At the angle bisector of a bend the two projections can have
    // different heights. Share the transition across the entire bank.
    float sum = 0, tolerance = v.distance + 1e-10f;
    float metres = sqrtf(v.distance)*SURFACE_RADIUS_BLOCKS;
    if (metres > VALLEY_RADIUS) return (Valley){.distance = metres};
    for (int i = 0; i < links; ++i) {
        float delta = distances[i] - v.distance;
        if (delta >= tolerance) continue;
        int k = i/r->spans;
        float w = Ease(1 - delta/tolerance);
        float start = r->distance[k*r->spans];
        float length = r->distance[(k+1)*r->spans] - start;
        float t = (Lerp(r->distance[i], r->distance[i+1], positions[i]) - start) / length;
        float width = Lerp(r->width[i], r->width[i+1], positions[i]);
        v.width += w * width;
        float water, floor, pool;
        Vector3 tangent = Vector3Subtract(r->axis[i+1], r->axis[i]);
        Vector3 side = Vector3CrossProduct(tangent,r->axis[i]);
        float sign = Vector3DotProduct(side, Vector3Subtract(p, r->axis[i]));
        float across = copysignf(metres, sign);
        Ledge(r->level[k],r->level[k+1],length,t,across,c->hardness,&water,&floor,&pool);
        float turn = Lerp(r->bend[i], r->bend[i+1], positions[i]);
        v.bar += w * turn * Clamp(across / width, -1, 1);
        v.level += w * water;
        v.bedLevel += w * floor;
        v.pool += w * pool;
        v.grade += w * (r->level[k] - r->level[k+1]) / length;
        sum += w;
    }
    v.width /= sum;
    v.level /= sum;
    v.bedLevel /= sum;
    v.pool /= sum;
    v.bar /= sum;
    v.grade /= sum;
    v.distance = metres;
    return v;
}

// A lake has a single spill elevation. Hold that elevation right up to
// a shore made of solid ground. Where a coarse divide cuts through a
// hollow the lateral moraine must meet the floor on *both* sides.
typedef struct Basin {
    float level, margin, span;
} Basin;

static void FillBasin(LandformSample *s, float base, Basin basin)
{
    float level = basin.level, distance = basin.margin, span = basin.span;
    float rim = floorf(level) + 1.0f - distance*.22f;
    float fill = Ease(1 + distance / (.45f*span));
    s->elevation = fmaxf(s->elevation,Lerp(base,rim,fill));
    if (distance > 0) s->waterLevel = fmaxf(s->waterLevel,level);
}

static void LakeSediment(LandformSample *s)
{
    if (lroundf(s->elevation) >= floorf(s->waterLevel)) {
        s->waterLevel = 0;
        return;
    }
    s->hasWater = true;
    s->kind = s->waterLevel - s->elevation < 2.5f ? LANDFORM_WETLAND : LANDFORM_LAKE;
    s->wetness = 1;
    s->gravel = .05f;
    s->sand = .15f;
    s->fines = .80f;
    s->sedimentDepth = 4;
}

static void CarveValley(LandformSample *s, Valley v, uint32_t reach)
{
    const LandformCell *c = v.cell;
    float distance = v.distance;
    s->channelDistance = distance;
    // The drainage graph routes through lakes. A submerged reach at
    // the spill level has no exposed banks inside that lake.
    if (s->hasWater && fabsf(v.level-s->waterLevel) < 1) return;
    // A broader valley carries the approach to an incised bed through
    // cliffs. The last few metres form a gravel bar with a dry shoulder.
    float level = v.level;
    // The inside of a bend receives a shallow point bar. Faster current
    // keeps the opposite bank deep and leaves a narrower strip of gravel.
    float bar = v.bar;
    float depth = Clamp(2 + .12f*v.width, 3, 13)*(1-.41f*bar) + v.pool*12;
    float offset = distance - v.width*(1 + .56f*v.pool - .15f*bar);
    float relief = fabsf(s->elevation-level);
    float shoulder = Clamp(3*v.width + 1.3f*relief, 75, 560);
    float throat = (.66f + .24f*bar)*v.width;
    float falloff = 1 - Ease((offset - throat)/shoulder);
    if (falloff <= 0) return;
    float bank = Lerp(v.bedLevel - depth, level + 1.2f, Ease(1 + offset/throat));
    // The scarp recedes under the entire lip, bank to bank. Without
    // this undercut the usual shallow gravel bar blocks falling water.
    float undercut = Ease((level-v.bedLevel)/3);
    if (offset < 0)
        bank = Lerp(bank,v.bedLevel - depth,undercut);
    float limit = level + 1.2f + fmaxf(0,offset) * (.12f + .45f*v.hardness);
    float target = offset < 0 ? bank :
        Clamp(s->elevation, level + 1.2f - .06f*offset, limit);
    // A tributary above a lake may need an embankment. Deposit on the
    // submerged side too, instead of stopping where the lake first
    // wets the bed. Only erosion extends to the full valley shoulder.
    if (target > s->elevation)
        falloff *= 1 - Ease(offset / Clamp(4*v.width, 72, 175));
    float ground = Lerp(s->elevation, target, falloff);
    if (s->hasWater && level >= s->waterLevel - 1) {
        if (ground <= s->elevation) return;
        if (lroundf(ground) < floorf(s->waterLevel)) {
            s->elevation = ground;
            LakeSediment(s);
            return;
        }
        s->waterLevel = s->wetness = s->sedimentDepth = 0;
        s->kind = LANDFORM_UPLAND;
        s->hasWater = false;
    }
    s->elevation = ground;
    if (offset >= 0 && s->hasWater) return;
    s->area = c->area;
    s->slope = v.grade;
    s->watershed = c->watershed;
    s->reach = reach;
    if (offset > v.width*2) return;
    bool perennial = c->discharge >= c->area*.18f;
    s->hasWater = perennial && offset <= 0 && lroundf(ground) < floorf(level);
    s->waterLevel = s->hasWater ? level : 0;
    s->wetness = s->hasWater ? 1 : perennial ? .6f : .15f;
    s->kind = !perennial ? LANDFORM_DRY_CHANNEL :
        s->hasWater ? LANDFORM_RIVER : LANDFORM_FLOODPLAIN;
    float inside = fmaxf(0,bar);
    s->gravel = .65f - .42f*inside - .19f*fminf(0,bar);
    s->fines = .1f + .05f*bar;
    s->sand = 1 - s->gravel - s->fines;
    float beach = v.width*(.40f + .22f*bar + .75f*inside);
    s->sedimentDepth = offset < 0 ? 3 : (1.5f+inside)*Ease(1-offset/beach);
}

static uint32_t OffsetCell(SurfaceAddress a, int x, int y)
{
    a.u += x*STEP;
    a.v += y*STEP;
    if ((unsigned)a.u >= SURFACE_FACE_BLOCKS || (unsigned)a.v >= SURFACE_FACE_BLOCKS) {
        a.u -= x*STEP;
        a.v -= y*STEP;
        a = SurfaceAddressOffset(a, x*STEP, y*STEP, 0);
    }
    return (a.face*LANDFORM_RESOLUTION + a.v/STEP)*LANDFORM_RESOLUTION + a.u/STEP;
}

LandformSample LandformValleyAt(const LandformAtlas *a, SurfaceAddress anchor,
                                Vector3 p, LandformSample s)
{
    Valley closest = {.distance = INFINITY}, branches[25];
    int branchCount = 0;
    uint32_t reach = LANDFORM_NONE;
    // Union equal-level cells before shaping the rim. At a divide with
    // unequal heads both banks contribute, never switch the entire bed
    // between the two spill elevations at a nearest-cell boundary.
    Basin lakes[25];
    int count = 0;
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
        uint32_t id = OffsetCell(anchor, x, y);
        const LandformCell *c = &a->cells[id];
        if (c->runoff >= .18f && c->spill - c->elevation > 1.5f && c->elevation > a->seaLevel) {
            float scale = sqrtf(c->localArea);
            float margin = .78f*scale - Vector3Distance(p,c->direction)*SURFACE_RADIUS_BLOCKS;
            if (margin > -.45f*scale) {
                int i = 0;
                while (i < count && lakes[i].level != c->spill) ++i;
                if (i == count || margin > lakes[i].margin) {
                    lakes[i] = (Basin){c->spill, margin, scale};
                    if (i == count) ++count;
                }
            }
        }
        if (c->width <= 0) continue;
        const LandformCell *next = &a->cells[c->downstream];
        if (c->spill == next->spill && c->elevation + 1.5f < c->spill &&
            next->elevation + 1.5f < next->spill) continue;
        const LandformRiver *r = &a->riversByIndex[c->riverIndex];
        Vector3 box = Vector3Clamp(p,r->low,r->high);
        float radius = VALLEY_RADIUS / SURFACE_RADIUS_BLOCKS;
        if (Vector3DistanceSqr(box,p) > radius*radius) continue;
        Valley v = Project(a,c,p);
        if (v.distance > VALLEY_RADIUS) continue;
        branches[branchCount++] = v;
        if (v.distance < closest.distance || (v.distance == closest.distance && id < reach)) {
            closest = v;
            reach = id;
        }
    }
    float base = s.elevation;
    for (int i = 0; i < count; ++i) FillBasin(&s, base, lakes[i]);
    if (s.waterLevel > 0) LakeSediment(&s);
    if (closest.cell) {
        float total = 0, level = 0, width = 0, hardness = 0, bed = 0, pool = 0, bar = 0;
        for (int i = 0; i < branchCount; ++i) {
            Valley b = branches[i];
            float separation = b.distance - closest.distance;
            float w = Ease(1 - separation / (.6f*closest.distance + 2)) *
                      Ease((VALLEY_RADIUS-b.distance) / 55);
            total += w;
            level += w*b.level;
            bed += w*b.bedLevel;
            pool += w*b.pool;
            bar += w*b.bar;
            width += w*b.width;
            hardness += w*b.hardness;
        }
        if (total > 0) {
            closest.level = level/total;
            closest.bedLevel = bed/total;
            closest.pool = pool/total;
            closest.bar = bar/total;
            closest.width = width/total;
            closest.hardness = hardness/total;
            CarveValley(&s,closest,reach);
        }
    }
    return s;
}
