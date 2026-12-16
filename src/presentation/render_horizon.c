#include "presentation/render_horizon.h"
#include "presentation/world_renderer.h"
#include "world/surface_far.h"
#include "world/world_surface_snapshot.h"
#include "raymath.h"
#include <stdlib.h>

// Each cut starts at the six face origins. Only the paths to selected
// patches, live columns and edits are resident, even on a full globe view.
typedef struct Leaf {
    FarPatch patch;
    Vector3 centre;
    Matrix transform;
    uint64_t used;
    unsigned border, queuedBorder;
    bool visible, waterVisible, caster, built, dirty, blocked, standby;
    FarJob *ticket;
    struct Leaf *next, *queuedNext;
} Leaf;

typedef struct Slot {
    struct Slot *children;
    Leaf *leaf;
    uint64_t branch, exact, standby;
} Slot;

static Slot roots[SURFACE_FACE_COUNT];
static Leaf *leaves, *previous;
static uint64_t generation, frame;
static Vector3 focus;
static SurfaceFrame reference;
static int range = 2048, quality = 2;
static float cutRange, cutHeight;
static struct {
    bool valid;
    int count;
    uint64_t patches, faces;
} selection;

static bool Split(Slot *slot)
{
    if (!slot->children) slot->children = calloc(4, sizeof(*slot->children));
    if (!slot->children) return false;
    slot->branch = frame;
    return true;
}

static Slot *Child(Slot *slot, SurfaceAddress a, int half)
{
    return slot->children + ((a.u & half) != 0) + 2*((a.v & half) != 0);
}

static bool MarkExact(SurfaceAddress a, bool standby)
{
    Slot *slot = &roots[a.face];
    for (int size = SURFACE_FACE_BLOCKS; size > CHUNK_SIZE; size /= 2) {
        if (!Split(slot)) return false;
        slot->exact = frame;
        slot = Child(slot, a, size/2);
    }
    slot->exact = frame;
    if (standby) slot->standby = frame;
    return true;
}

// Find either a containing leaf or the root of the replacement subtree.
static Slot *Covering(SurfaceAddress a, int *size, int target)
{
    Slot *slot = &roots[a.face];
    *size = SURFACE_FACE_BLOCKS;
    while (*size > target && slot->children) {
        *size /= 2;
        slot = Child(slot, a, *size);
    }
    return slot;
}

static FarNeighbor Lookup(SurfaceAddress a)
{
    int size;
    Slot *slot = Covering(a, &size, CHUNK_SIZE);
    return (FarNeighbor){size, slot->exact == frame ? 1 :
        slot->leaf ? slot->leaf->patch.step : 0};
}

static void Prune(Slot *slot, bool all)
{
    if (all || (slot->leaf && slot->leaf->used != frame)) slot->leaf = NULL;
    if (!slot->children) return;
    bool drop = all || slot->branch != frame;
    for (int i = 0; i < 4; i++) Prune(slot->children+i, drop);
    if (drop) {
        free(slot->children);
        slot->children = NULL;
    }
}

static void Sweep(bool all)
{
    for (int f = 0; f < SURFACE_FACE_COUNT; f++) Prune(roots+f, all);
    Leaf **link = &leaves;
    while (*link) {
        Leaf *leaf = *link;
        if (!all && leaf->used == frame) {
            link = &leaf->next;
            continue;
        }
        FarPatch *p = &leaf->patch;
        *link = leaf->next;
        FarCancelPatch(&leaf->ticket);
        if (!all && leaf->built && !leaf->blocked && !leaf->standby) {
            leaf->next = previous;
            previous = leaf;
        } else {
            FarReleasePatch(p);
            free(leaf);
        }
    }
}

void ResetSurfaceHorizon(void)
{
    selection.valid = false;
    while (previous) {
        Leaf *old = previous;
        previous = old->next;
        FarReleasePatch(&old->patch);
        free(old);
    }
    Sweep(true);
    FarStopWorkers();
}

int SurfaceHorizonRangeAt(float altitude)
{
    if (range < 2048) return range;
    float r = SURFACE_RADIUS_BLOCKS;
    float height = (floorf(fmaxf(altitude,0)/64)+1)*64;
    float horizon = r*sqrtf(2*height/(r+height));
    return (int)ceilf(fminf(2*r,range*CHUNK_SIZE+horizon)/CHUNK_SIZE);
}

void ConfigureSurfaceHorizon(int distance, int detail)
{
    if (distance != range || quality != detail) selection.valid = false;
    range = distance;
    quality = detail;
}

static void Select(Slot *slot, SurfaceAddress origin, int size, ChunkRenderCoverageStats *stats)
{
    int half = size / 2;
    Vector3 center = FarPoint(origin.face, origin.u+half, origin.v+half, 0);
    // Normalizing a point on the cube is Lipschitz on each face. The
    // center-to-corner chord is bounded by 0.901 * size in physical blocks.
    float nearest = Vector3Distance(center, focus) - size;
    if (nearest > cutRange) return;
    // Projected error depends on slant range. Keep enough samples for
    // nearby peaks even when the camera is several kilometres above sea.
    float distance = hypotf(fmaxf(0,nearest), cutHeight);
    bool split = distance < size * (4 + quality * 2) || slot->exact == frame;
    if (size > CHUNK_SIZE && split) {
        if (!Split(slot)) { stats->farMissing++; return; }
        for (int i = 0; i < 4; i++) {
            SurfaceAddress child = origin;
            child.u += (i&1)*half;
            child.v += (i>>1)*half;
            Select(slot->children+i, child, half, stats);
        }
        return;
    }
    if (slot->exact == frame && slot->standby != frame) return;
    int step = size / 8;
    if (size == CHUNK_SIZE && distance < 224) step = 1;
    Leaf *leaf = slot->leaf;
    if (!leaf || leaf->patch.size != size || leaf->patch.step != step) {
        leaf = calloc(1, sizeof(*leaf));
        if (!leaf) { stats->farMissing++; return; }
        leaf->centre = center;
        leaf->patch.origin = origin;
        leaf->patch.size = size;
        leaf->patch.step = step;
        leaf->dirty = true;
        leaf->next = leaves;
        leaves = leaf;
        slot->leaf = leaf;
    }
    leaf->used = frame;
    leaf->standby = slot->exact == frame;
    if (leaf->standby) return;
    stats->farPatches++;
    stats->farFaces |= 1u << origin.face;
}

// A dyadic neighbor occupies a whole aligned interval even across a
// reversed face edge. Skip the interval with a single lookup.
static unsigned Border(const FarPatch *p)
{
    unsigned hash = 2166136261u;
    for (int side = 0; side < 4; side++) {
        for (int t = 0; t < p->size;) {
            SurfaceAddress a = p->origin;
            a.u += side < 2 ? (side ? p->size - 1 : 0) : t;
            a.v += side >= 2 ? (side == 3 ? p->size - 1 : 0) : t;
            FarNeighbor other = Lookup(FarAcross(a, side));
            hash = (hash ^ other.step) * 16777619u;
            hash = (hash ^ other.size) * 16777619u;
            t += other.size;
        }
    }
    return hash;
}

// Quadtree footprints are disjoint or nested. Keep the old parent until
// every replacement is built, or the old children until their parent is
// built. An exact edit takes precedence even during a change of resolution.
static bool Waiting(const Slot *slot)
{
    if (slot->leaf) return !slot->leaf->built;
    if (slot->children)
        for (int i = 0; i < 4; i++) if (Waiting(slot->children+i)) return true;
    return false;
}

static void BlockReplacements(Slot *slot)
{
    if (slot->leaf) slot->leaf->blocked = true;
    if (slot->children)
        for (int i = 0; i < 4; i++) BlockReplacements(slot->children+i);
}

static bool KeepPrevious(const FarPatch *p)
{
    int size;
    Slot *slot = Covering(p->origin, &size, p->size);
    if (slot->exact == frame || !Waiting(slot)) return false;
    BlockReplacements(slot);
    return true;
}

// The horizon is the cone of rays tangent to the reference sphere.
// Test the entire bounding sphere against both its side and the plane of
// tangency. A mountain can project above the horizon even with its foot hidden.
bool SurfaceHorizonVisible(const Camera3D *camera, Vector3 center, float radius)
{
    const float r = SURFACE_RADIUS_BLOCKS;
    Vector3 pos = camera->position;
    if (pos.y > 0) {
        float eye = r + pos.y;
        float tangent = sqrtf(pos.y*(2*r+pos.y));
        float depth = pos.y - center.y;
        if ((depth-radius)*eye > tangent*tangent &&
            depth*r - hypotf(center.x-pos.x,center.z-pos.z)*tangent > radius*eye)
            return false;
    }
    return SphereInFrustum(camera,center,radius);
}

static void Cull(Leaf *leaf, const Camera3D *camera, bool eligible)
{
    const FarPatch *p = &leaf->patch;
    leaf->visible = leaf->waterVisible = false;
    leaf->caster = eligible && p->solid;
    if (!eligible) return;
    Vector3 t = SurfaceFrameRelativePoint(&reference,p->anchor);
    Vector3 east = reference.east, up = reference.up, north = reference.north;
    leaf->transform = (Matrix){
        .m0=east.x, .m4=east.y, .m8=east.z, .m12=t.x+camera->position.x,
        .m1=up.x, .m5=up.y, .m9=up.z, .m13=t.y,
        .m2=north.x, .m6=north.y, .m10=north.z, .m14=t.z+camera->position.z, .m15=1};
    leaf->visible = p->solid && SurfaceHorizonVisible(camera,
        Vector3Transform(p->center, leaf->transform), p->radius);
    leaf->waterVisible = p->wet && SurfaceHorizonVisible(camera,
        Vector3Transform(p->waterCenter, leaf->transform), p->waterRadius);
}

static void Handoff(const Camera3D *camera)
{
    for (Leaf *leaf = leaves; leaf; leaf = leaf->next) leaf->blocked = false;
    Leaf **link = &previous;
    while (*link) {
        Leaf *old = *link;
        FarPatch *p = &old->patch;
        if (KeepPrevious(p)) {
            Cull(old, camera, true);
            link = &old->next;
        } else {
            *link = old->next;
            FarReleasePatch(p);
            free(old);
        }
    }
}

// A cold cut can contain thousands of tiles behind the observer. Order
// workers by estimated sight lines without making visibility a residency
// condition. Estimation uses the reference sphere only. Real bounds and
// the occlusion test remain authoritative once a mesh has been published.
static int Priority(const Leaf *leaf, const Camera3D *camera, Vector3 forward)
{
    int size=leaf->patch.size;
    Vector3 delta=Vector3Subtract(leaf->centre,reference.origin);
    float x=Vector3DotProduct(delta,reference.east);
    float z=Vector3DotProduct(delta,reference.north);
    float y=Vector3DotProduct(delta,reference.up)-camera->position.y;
    float range2=x*x+z*z;
    float along=x*forward.x+z*forward.z;
    float dot=along+y*forward.y;
    float cos2=dot*dot/fmaxf(1,range2+y*y);
    // Use horizontal bearing for nearby mountains and steep upward views,
    // where a sea-level aim point may be well below the visible terrain.
    bool ahead=along>0 && along*along>range2*(1-forward.y*forward.y)*.32f;
    bool front=dot>0 && cos2>.32f;
    if (camera->position.y<12000) front |= ahead;
    if (leaf->standby || leaf->built) return 1;
    if (front) return size>=128 ? 0 : 1;
    if (size<=32) return 2;
    return 3;
}

static void Schedule(const Camera3D *camera, int available, ChunkRenderCoverageStats *stats)
{
    if (available<=0) return;
    enum { BANDS=4 };
    Leaf *heads[BANDS]={0};
    Vector3 forward=Vector3Normalize(Vector3Subtract(camera->target,camera->position));
    for (Leaf *leaf=leaves; leaf; leaf=leaf->next) {
        if (!leaf->dirty || leaf->ticket) continue;
        int band=Priority(leaf,camera,forward);
        leaf->queuedNext=heads[band];
        heads[band]=leaf;
    }
    // Reserve part of every batch for close replacements. Otherwise cold
    // horizon work would starve the live boundary during continuous flight.
    while (available>0) {
        bool any=false;
        for (int i=0; i<BANDS && available>0; ++i) {
            int quota=i==0 ? 8 : i==1 ? 6 : 1;
            while (heads[i] && quota-- && available>0) {
                any=true;
                Leaf *leaf=heads[i];
                heads[i]=leaf->queuedNext;
                FarStatus status=FarQueuePatch(&leaf->patch,Lookup,&leaf->ticket);
                if (status==FAR_FAILED) { stats->farMissing++; continue; }
                leaf->queuedBorder=leaf->border;
                available--;
                if (status==FAR_READY) return;
            }
        }
        if (!any) break;
    }
}

void PrepareSurfaceHorizon(const Camera3D *camera, const LiveLodColumn *live, int count,
                           ChunkRenderCoverageStats *stats)
{
    if (generation != WorldCurrentGeneration()) {
        ResetSurfaceHorizon();
        generation = WorldCurrentGeneration();
    }
    Vector3 pos = camera->position;
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    reference = SurfaceFrameAtMapCoordinates(world.bodyId,
        (double)world.originX+pos.x, (double)world.originZ+pos.z, 0);
    // Quantise only the selection. The camera frame and all culling are
    // updated on every draw. This avoids changing the cut with head motion.
    float height = floorf(fmaxf(pos.y,0)/64)*64;
    float slant = fmaxf(0.0f, fmaxf((height-384)*.22f, height-10240));
    float reach = SurfaceHorizonRangeAt(pos.y) * CHUNK_SIZE;
    // Each live column has a unique key. Equal cardinality and membership
    // preserve the whole cut, including edited columns outside the window.
    bool reuse = selection.valid && selection.count == count &&
                 cutHeight == slant && cutRange == reach &&
                 Vector3DistanceSqr(focus, reference.origin) < 1.0f;
    for (int i = 0; reuse && i < count; i++) {
        int size;
        Slot *slot = Covering(live[i].source->surfaceAddress, &size, CHUNK_SIZE);
        reuse = size == CHUNK_SIZE && slot->exact == frame &&
                (slot->standby == frame) == live[i].boundary;
    }
    stats->farRange = range;
    stats->farQuality = quality;
    if (reuse) {
        stats->farPatches = selection.patches;
        stats->farFaces = selection.faces;
    } else {
        focus = reference.origin;
        cutHeight = slant;
        cutRange = reach;
        frame++;
        for (int i = 0; i < count; i++) {
            // Build a hidden replacement just inside the live boundary.
            if (!MarkExact(live[i].source->surfaceAddress, live[i].boundary)) stats->farMissing++;
        }
        for (int face = 0; face < SURFACE_FACE_COUNT; face++)
            Select(roots+face, (SurfaceAddress){world.bodyId,face,0,0,0}, SURFACE_FACE_BLOCKS, stats);
        Sweep(false);
        for (Leaf *leaf = leaves; leaf; leaf = leaf->next) {
            unsigned border = Border(&leaf->patch);
            if (leaf->border == border) continue;
            leaf->dirty = true;
            leaf->border = border;
        }
        selection.valid = !stats->farMissing;
        selection.count = count;
        selection.patches = stats->farPatches;
        selection.faces = stats->farFaces;
    }
    // Keep the previous model on a border rebuild. Bound CPU staging and
    // GPU submissions independently, including when the camera stands still.
    enum { MAX_IN_FLIGHT = 256, UPLOAD_LIMIT = 96 };
    int active = 0;
    double start = GetTime();
    for (Leaf *leaf = leaves; leaf; leaf = leaf->next) {
        if (!leaf->ticket) continue;
        if (stats->farBuilt < UPLOAD_LIMIT && (!stats->farBuilt || GetTime()-start < .002)) {
            FarStatus status = FarPublishPatch(&leaf->patch, &leaf->ticket,
                                               leaf->border != leaf->queuedBorder);
            if (status == FAR_READY) {
                leaf->dirty = false;
                leaf->built = true;
                stats->farBuilt++;
            } else if (status == FAR_FAILED) stats->farMissing++;
        }
        if (leaf->ticket) active++;
    }
    if (active<MAX_IN_FLIGHT) Schedule(camera,MAX_IN_FLIGHT-active,stats);
    Handoff(camera);
    for (Leaf *leaf = leaves; leaf; leaf = leaf->next) {
        FarPatch *p = &leaf->patch;
        stats->farPending += leaf->dirty;
        stats->farCached += p->cached && !leaf->standby;
        Cull(leaf, camera, leaf->built && !leaf->blocked && !leaf->standby);
    }
}

static void DrawList(Leaf *list, bool water, Color tint, ChunkRenderCoverageStats *stats)
{
    for (Leaf *leaf = list; leaf; leaf = leaf->next) {
        FarPatch *p = &leaf->patch;
        if (!(water ? leaf->waterVisible : leaf->visible)) continue;
        const Model *model = water ? &p->water : &p->terrain;
        if (water) WorldRendererDrawOcean(model, leaf->transform, tint);
        else WorldRendererDrawModelTransformed(model, leaf->transform, tint, false);
        if (water) stats->farWater++;
        else stats->farDraws++;
    }
}

void DrawSurfaceHorizon(bool water, Color tint, ChunkRenderCoverageStats *stats)
{
    DrawList(previous, water, tint, stats);
    DrawList(leaves, water, tint, stats);
}

// Use the same ownership decision as colour, including parents which are
// still covering unfinished children. A mountain behind the eye can cast
// across the entire visible valley, so camera culling is deliberately absent.
static void ShadowList(Leaf *list, ChunkRenderCoverageStats *stats)
{
    for (Leaf *leaf = list; leaf; leaf = leaf->next) {
        if (!leaf->caster) continue;
        const FarPatch *p = &leaf->patch;
        Vector3 centre = Vector3Transform(p->center, leaf->transform);
        if (!WorldRendererShadowSphereVisible(centre, p->radius)) continue;
        WorldRendererDrawShadowModelTransformed(&p->terrain, leaf->transform);
        ++stats->landscapeShadows;
        for (int i=0; i<p->terrain.meshCount; ++i)
            stats->landscapeTriangles += p->terrain.meshes[i].triangleCount;
    }
}

void DrawSurfaceHorizonShadows(ChunkRenderCoverageStats *stats)
{
    ShadowList(previous, stats);
    ShadowList(leaves, stats);
}

Matrix SurfaceHorizonFrame(void)
{
    // The renderer subtracts the current camera's horizontal position
    // before applying this frame. Altitude is already relative to the datum.
    Vector3 x=reference.east, y=reference.up, z=reference.north;
    return (Matrix){.m0=x.x,.m1=x.y,.m2=x.z, .m4=y.x,.m5=y.y,.m6=y.z,
        .m8=z.x,.m9=z.y,.m10=z.z, .m12=reference.origin.x,
        .m13=reference.origin.y,.m14=reference.origin.z,.m15=1};
}
