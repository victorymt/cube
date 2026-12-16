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
    uint64_t used;
    unsigned border, queuedBorder;
    bool visible, waterVisible, built, dirty, blocked, standby;
    FarJob *ticket;
    struct Leaf *next;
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
static Matrix transform;
static int range = 160, quality = 2;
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

int SurfaceHorizonRange(void) { return range; }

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
    if (nearest > range * CHUNK_SIZE) return;
    bool split = nearest < size * (4 + quality * 2) || slot->exact == frame;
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
    if (size == CHUNK_SIZE && nearest < 224) step = 1;
    Leaf *leaf = slot->leaf;
    if (!leaf || leaf->patch.size != size || leaf->patch.step != step) {
        leaf = calloc(1, sizeof(*leaf));
        if (!leaf) { stats->farMissing++; return; }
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

static void Cull(Leaf *leaf, const Camera3D *camera, bool eligible)
{
    const FarPatch *p = &leaf->patch;
    leaf->visible = eligible && p->solid && SphereInFrustum(camera,
        Vector3Transform(p->center, transform), p->radius);
    leaf->waterVisible = eligible && p->wet && SphereInFrustum(camera,
        Vector3Transform(p->waterCenter, transform), p->waterRadius);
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

void PrepareSurfaceHorizon(const Camera3D *camera, const LiveLodColumn *live, int count,
                           ChunkRenderCoverageStats *stats)
{
    if (generation != WorldCurrentGeneration()) {
        ResetSurfaceHorizon();
        generation = WorldCurrentGeneration();
    }
    Vector3 pos = camera->position;
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    SurfaceFrame view = SurfaceFrameAtMapCoordinates(world.bodyId, world.originX+pos.x, world.originZ+pos.z, 0);
    // Each live column has a unique key. Equal cardinality and membership
    // preserve the whole cut, including edited columns outside the window.
    bool reuse = selection.valid && selection.count == count && focus.x == view.origin.x &&
                 focus.y == view.origin.y && focus.z == view.origin.z;
    for (int i = 0; reuse && i < count; i++) {
        int size;
        Slot *slot = Covering(live[i].source->surfaceAddress, &size, CHUNK_SIZE);
        reuse = size == CHUNK_SIZE && slot->exact == frame;
    }
    focus = view.origin;
    transform = (Matrix){.m0=view.east.x, .m4=view.east.y, .m8=view.east.z, .m12=pos.x,
        .m1=view.up.x, .m5=view.up.y, .m9=view.up.z, .m13=-SURFACE_RADIUS_BLOCKS,
        .m2=view.north.x, .m6=view.north.y, .m10=view.north.z, .m14=pos.z, .m15=1};
    stats->farRange = range;
    stats->farQuality = quality;
    if (reuse) {
        stats->farPatches = selection.patches;
        stats->farFaces = selection.faces;
    } else {
        frame++;
        for (int i = 0; i < count; i++) {
            // Build a hidden replacement just inside the live boundary.
            bool standby = live[i].distance >= (LIVE_LOD_RADIUS-2)*CHUNK_SIZE &&
                live[i].distance <= LIVE_LOD_RADIUS*CHUNK_SIZE;
            if (!MarkExact(live[i].source->surfaceAddress, standby)) stats->farMissing++;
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
    // Prioritize the band adjacent to the live window, then the skyline.
    for (int ring = 0; ring < 2 && active < MAX_IN_FLIGHT; ring++) {
        for (Leaf *leaf = leaves; leaf && active < MAX_IN_FLIGHT; leaf = leaf->next) {
            if (!leaf->dirty || leaf->ticket || (leaf->patch.size > 32) != ring) continue;
            FarStatus status = FarQueuePatch(&leaf->patch, Lookup, &leaf->ticket);
            if (status == FAR_FAILED) { stats->farMissing++; continue; }
            leaf->queuedBorder = leaf->border;
            active++;
            if (status == FAR_READY) break; // no worker available, bound the fallback
        }
    }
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
        if (water) WorldRendererDrawOcean(model, transform, tint);
        else WorldRendererDrawModelTransformed(model, transform, tint, false);
        if (water) stats->farWater++;
        else stats->farDraws++;
    }
}

void DrawSurfaceHorizon(bool water, Color tint, ChunkRenderCoverageStats *stats)
{
    DrawList(previous, water, tint, stats);
    DrawList(leaves, water, tint, stats);
}
