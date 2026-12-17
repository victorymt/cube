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
    unsigned border;
    bool visible, waterVisible, caster, dirty, published, standby;
    FarJob *ticket;
    struct Leaf *next, *queuedNext;
} Leaf;

typedef struct Slot {
    struct Slot *children;
    Leaf *leaf, *front;
    uint64_t branch, exact;
} Slot;

static Slot roots[SURFACE_FACE_COUNT];
static Leaf *leaves;
static uint64_t generation, frame;
static Vector3 focus, lastEye;
static float lookAhead;
static SurfaceFrame reference;
enum { MAX_IN_FLIGHT = 256 };
static int range = 2048, quality = 2;
static float cutRange, cutHeight;
static struct {
    bool valid, building, cold, orbit, atlas, preview;
    WorldSurfaceKind kind;
    uint32_t seed;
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

static bool MarkExact(SurfaceAddress a)
{
    Slot *slot = &roots[a.face];
    for (int size = SURFACE_FACE_BLOCKS; size > CHUNK_SIZE; size /= 2) {
        if (!Split(slot)) return false;
        slot->exact = frame;
        slot = Child(slot, a, size/2);
    }
    slot->exact = frame;
    return true;
}

// Find either a containing leaf or the root of the replacement subtree.
static Slot *Covering(SurfaceAddress a, int *size, int target)
{
    Slot *slot = &roots[a.face];
    *size = SURFACE_FACE_BLOCKS;
    while (*size > target && slot->branch == frame && slot->children) {
        *size /= 2;
        slot = Child(slot, a, *size);
    }
    return slot;
}

static FarNeighbor Lookup(SurfaceAddress a)
{
    int size;
    Slot *slot = Covering(a, &size, CHUNK_SIZE);
    return (FarNeighbor){size, slot->exact==frame ? 1 :
        slot->leaf && slot->leaf->used==frame ?
        slot->leaf->patch.step : 0};
}

// Keep a published cut and a staging cut in one sparse tree. They share
// immutable meshes until either a sample stride or an edge changes.
static void Commit(Slot *slot, bool drop)
{
    if (drop || (slot->leaf && slot->leaf->used != frame)) slot->leaf = NULL;
    slot->front = slot->leaf;
    if (!slot->children) return;
    drop |= slot->branch != frame;
    for (int i=0; i<4; ++i) Commit(slot->children+i, drop);
    if (drop) {
        free(slot->children);
        slot->children = NULL;
    }
}

static void Sweep(bool all)
{
    for (int f=0; f<SURFACE_FACE_COUNT; ++f) Commit(roots+f,all);
    Leaf **link=&leaves;
    while (*link) {
        Leaf *leaf=*link;
        if (!all && leaf->used == frame) {
            leaf->published = true;
            link=&leaf->next;
        } else {
            *link=leaf->next;
            FarCancelPatch(&leaf->ticket);
            FarReleasePatch(&leaf->patch);
            free(leaf);
        }
    }
    selection.building=false;
    selection.cold=all;
}

void ResetSurfaceHorizon(void)
{
    selection.valid=false;
    selection.patches=selection.faces=0;
    lastEye=Vector3Zero();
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
    if (nearest > cutRange+lookAhead && slot->exact!=frame) return;
    // Projected error depends on slant range. Keep enough samples for
    // nearby peaks even when the camera is several kilometres above sea.
    float distance = hypotf(fmaxf(0,nearest), cutHeight);
    // A cube texel at a corner spans less than half the area of the
    // same texel at the face centre. The differential area scales as
    // 1 / length^3 under radial projection. Select by projected spacing.
    float du=(origin.u+half)*2.0f/SURFACE_FACE_BLOCKS-1;
    float dv=(origin.v+half)*2.0f/SURFACE_FACE_BLOCKS-1;
    float inverse=1/sqrtf(1+du*du+dv*dv);
    float spacing=inverse*sqrtf(inverse);
    // Publish one small, closed cut first. Keep the ground under the eye
    // exact, and use the same height, cave, ocean and edge samples as the
    // eventual detailed cut. Never mix incomplete children into this cut.
    float density=selection.preview ? 1.0f : 2+quality;
    bool split=distance<size*density*spacing || slot->exact==frame;
    if (size>CHUNK_SIZE && distance<(selection.preview ? 32 : 80)) split=true;
    // One complete 64 by 64 sample grid per face in both reference frames.
    // Its footprints and neighbours are independent of orbital camera motion.
    if (selection.orbit) split=size>SURFACE_FACE_BLOCKS/4;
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
    int step=size/16;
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

// A changed border needs a second mesh while the old edge is on screen.
// Neighbour strides are frozen from enqueue to commit. Reuse the sampled
// interior, including its cache provenance.
static bool StageEdges(void)
{
    for (Leaf *leaf=leaves; leaf; leaf=leaf->next) {
        if (leaf->used != frame) continue;
        unsigned border=Border(&leaf->patch);
        if (!leaf->published) { leaf->border=border; continue; }
        if (border==leaf->border) continue;
        Leaf *next=calloc(1,sizeof(*next));
        if (!next) return false;
        int size;
        Slot *slot=Covering(leaf->patch.origin,&size,leaf->patch.size);
        next->patch=leaf->patch;
        next->patch.terrain=(Model){0};
        next->patch.water=(Model){0};
        next->patch.solid=next->patch.wet=false;
        next->patch.gpuVertexBytes=next->patch.cpuVertexBytes=0;
        next->centre=leaf->centre;
        next->border=border;
        next->dirty=true;
        next->used=frame;
        leaf->used=0;
        next->next=leaves;
        slot->leaf=leaves=next;
    }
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

// A live mesh replaces only a full-resolution tile. If the previous
// cut is coarser here, keep drawing that parent until all siblings and
// both sides of the seam are ready.
static bool OwnLive(SurfaceAddress a)
{
    Slot *slot=&roots[a.face];
    for (int size=SURFACE_FACE_BLOCKS; size>CHUNK_SIZE; size/=2) {
        if (slot->front || (selection.cold && slot->leaf && slot->leaf->used==frame)) return false;
        if (!slot->children) return selection.cold;
        slot=Child(slot,a,size/2);
    }
    Leaf *leaf=selection.cold ? slot->leaf : slot->front;
    if (!leaf) return true;
    leaf->standby=true;
    return true;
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
    if (leaf->patch.step==1) return 1;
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
                FarStatus status=FarQueuePatch(&leaf->patch,Lookup,selection.atlas,&leaf->ticket);
                if (status==FAR_FAILED) { stats->farMissing++; continue; }
                available--;
                if (status==FAR_READY) return;
            }
        }
        if (!any) break;
    }
}

// Poll before selection. If the eye moved during a build we can enqueue
// the next cut on the commit frame, and report only real pending meshes.
static void Publish(const Camera3D *camera, ChunkRenderCoverageStats *stats)
{
    // Detail 2 retains the original 96 tiles / 3 ms. Always allow the first
    // ready tile so even an expensive upload cannot starve the next cut.
    unsigned budgetMs = quality == 1 ? 2 : quality == 3 ? 4 : 3;
    stats->farUploadLimit = 32 * budgetMs;
    stats->farUploadBudgetUs = 1000 * budgetMs;
    int active=0, pending=0;
    double start = GetTime();
    for (Leaf *leaf = leaves; leaf; leaf = leaf->next) {
        leaf->standby=false;
        if (!leaf->dirty) continue;
        ++pending;
        if (!leaf->ticket) continue;
        if (stats->farBuilt < stats->farUploadLimit &&
            (!stats->farBuilt || GetTime()-start < budgetMs * .001)) {
            FarStatus status = FarPublishPatch(&leaf->patch, &leaf->ticket, false);
            if (status == FAR_READY) {
                leaf->dirty = false;
                stats->farBuilt++;
                stats->farUploadBytes += leaf->patch.gpuVertexBytes;
                --pending;
            } else if (status == FAR_FAILED) stats->farMissing++;
        }
        if (leaf->ticket) active++;
    }
    if (selection.building && !pending) Sweep(false);
    stats->farPending=pending;
    if (pending>active && active<MAX_IN_FLIGHT) Schedule(camera,MAX_IN_FLIGHT-active,stats);
}

static void Restore(Slot *slot)
{
    slot->leaf=slot->front;
    if (slot->children)
        for (int i=0; i<4; ++i) Restore(slot->children+i);
}

static void DiscardTarget(void)
{
    for (int f=0; f<SURFACE_FACE_COUNT; ++f) Restore(roots+f);
    Leaf **link=&leaves;
    while (*link) {
        Leaf *leaf=*link;
        if (leaf->published) { link=&leaf->next; continue; }
        *link=leaf->next;
        FarCancelPatch(&leaf->ticket);
        FarReleasePatch(&leaf->patch);
        free(leaf);
    }
    selection.valid=false;
}

void PrepareSurfaceHorizon(const SurfaceDrawView *view, LiveLodColumn *live, int count,
                           float clearance, ChunkRenderCoverageStats *stats)
{
    const Camera3D *camera = &view->camera;
    Vector3 pos = camera->position;
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    bool orbit = count == 0 && (world.kind == WORLD_SURFACE_NONE ||
        (world.kind == WORLD_SURFACE_HOME && pos.y >= 380000));
    if (generation != WorldCurrentGeneration()) {
        // Only a completed, unedited whole globe may cross the immediate
        // home/space handoff. No worker ticket outlives its world generation.
        bool handoff = orbit && selection.orbit && selection.valid && !selection.building &&
            !stats->farEdited && selection.kind != world.kind && selection.seed == world.seed &&
            generation+1 == WorldCurrentGeneration();
        if (!handoff) ResetSurfaceHorizon();
        generation = WorldCurrentGeneration();
    }
    // A failed quality change can disable the shader without changing
    // world generation. Discard both packed residents and queued uploads
    // before the legacy renderer sees any encoded atlas coordinates.
    bool atlas = WorldRendererIsReady();
    if (selection.atlas && !atlas && leaves) ResetSurfaceHorizon();
    selection.atlas = atlas;
    selection.kind=world.kind;
    selection.seed=world.seed;
    reference = SurfaceFrameAtMapCoordinates(world.bodyId,
        (double)view->originX + pos.x, (double)view->originZ + pos.z, 0);
    // Quantise only the selection. The camera frame and all culling are
    // updated on every draw. This avoids changing the cut with head motion.
    float height = floorf(fmaxf(pos.y,0)/64)*64;
    float slant = fmaxf(0.0f, fmaxf((height-384)*.22f, height-10240));
    // A summit or detached shelf extends beyond the live radius. Limit
    // the slant estimate there while preserving the full horizon range.
    float gap = floorf(fmaxf(clearance,0)/64)*64;
    slant = fminf(slant, fmaxf(128,gap));
    float reach = orbit ? 2*SURFACE_RADIUS_BLOCKS : SurfaceHorizonRangeAt(pos.y) * CHUNK_SIZE;
    // Advance the sampling centre along actual surface motion. This
    // includes strafing and reversals. Never displace the view or shift
    // an edit or the required outer radius behind the observer.
    Vector3 motion=Vector3Subtract(reference.origin,lastEye);
    lastEye=reference.origin;
    float stride=Vector3Length(motion);
    Vector3 next=reference.origin;
    if (stride>.4f && stride<24 && pos.y<12000 && range>=32) {
        float lead=fminf(stride*20,64);
        next=Vector3Add(next,Vector3Scale(motion,lead/stride));
    }
    // Freeze the target while workers build it. The live set is tested
    // independently against the currently published footprints each frame.
    if (!selection.orbit && (selection.building || selection.valid) &&
        stride>fmaxf(4096,cutRange)) {
        // A distant jump cannot reuse the previous cap. Drop it
        // immediately and build a new local view.
        ResetSurfaceHorizon();
        lastEye=reference.origin;
    }
    Publish(camera,stats);
    bool moved = selection.orbit != orbit || (!orbit && (cutHeight != slant ||
                 cutRange != reach || Vector3DistanceSqr(focus,next) >= 16*16));
    bool refine = selection.preview && !selection.cold;
    if (!selection.building && selection.valid && !moved && (stride<=.4f || stats->farEdited)) {
        for (int i=0; i<count; ++i) {
            FarNeighbor n=Lookup(live[i].source->surfaceAddress);
            if (n.size != CHUNK_SIZE || n.step != 1) { refine=true; break; }
        }
    }
    stats->farRange = range;
    stats->farQuality = quality;
    if (!selection.building && (!selection.valid || moved || refine)) {
        uint64_t failures=stats->farMissing;
        selection.orbit=orbit;
        selection.preview=selection.cold && !orbit && range>=2048;
        focus=next;
        lookAhead=Vector3Distance(next,reference.origin);
        cutHeight=slant;
        cutRange=reach;
        ++frame;
        for (int i=0; i<count; ++i) {
            // A ready backup can be the only exact view of a high shelf.
            // Keep its footprint in the next cut, including during cruise.
            if (!MarkExact(live[i].source->surfaceAddress)) ++stats->farMissing;
        }
        for (int face=0; face<SURFACE_FACE_COUNT; ++face)
            Select(roots+face,(SurfaceAddress){world.bodyId,face,0,0,0},SURFACE_FACE_BLOCKS,stats);
        if (stats->farMissing!=failures || !StageEdges()) {
            if (stats->farMissing==failures) ++stats->farMissing;
            DiscardTarget();
        } else {
            selection.valid=true;
            selection.building=true;
            selection.patches=stats->farPatches;
            selection.faces=stats->farFaces;
            for (Leaf *leaf=leaves; leaf; leaf=leaf->next) stats->farPending+=leaf->dirty;
            if (stats->farPending) Schedule(camera,MAX_IN_FLIGHT,stats);
            else Sweep(false);
        }
    }
    stats->farFaces=selection.faces;
    stats->farPatches=selection.patches;
    for (int i=0; i<count; ++i) {
        live[i].deferred = !OwnLive(live[i].source->surfaceAddress);
        if (live[i].deferred) {
            ++stats->livePending;
        } else {
            if (live[i].local) ++stats->liveLocal;
            else ++stats->liveBackup;
            if (stats->farPatches) --stats->farPatches;
        }
    }
    for (Leaf *leaf=leaves; leaf; leaf=leaf->next) {
        // Include standby and staging tiles. During a handoff both cuts own
        // memory even though just one of them can be submitted for drawing.
        stats->farResident++;
        stats->farPublished+=leaf->published;
        stats->farTickets += leaf->ticket != NULL;
        stats->farCpuTileBytes += sizeof(*leaf) + leaf->patch.cpuVertexBytes;
        stats->farGpuVertexBytes += leaf->patch.gpuVertexBytes;
        bool eligible=leaf->published && !leaf->standby;
        stats->farCached+=leaf->patch.cached && eligible;
        Cull(leaf,camera,eligible);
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
