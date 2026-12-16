#include "world/surface_coverage.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static double Angle(SurfaceVector a, SurfaceVector b)
{
    return atan2(SurfaceVectorLength(SurfaceVectorCross(a, b)), SurfaceVectorDot(a, b));
}

/* A chunk's footprint on the cube face: its center direction and the angle from
 * that center to its farthest corner. It is a pure function of the face and the
 * chunk indices -- four corner conversions, no world state -- so it never needs
 * invalidation, and it is 88% of the cost of SurfaceCubeChunkBounds (0.97 of
 * 1.11 us), which the renderer calls once per visible section.
 *
 * One entry is enough. The render loop visits a chunk's sections consecutively
 * and both passes walk the same chunk list, so the natural locality is "the same
 * chunk as last time": measured over a 625-column x 13-section workload that is a
 * 92.3% hit rate, and a 4096-slot table only raises it to 99.0% without making the
 * frame measurably faster. A table would also add 192 KB and a sharing question;
 * this is 40 bytes and per-thread, so concurrent samplers cannot interfere. */
typedef struct FootprintMemoEntry {
    bool valid;
    SurfaceCubeChunkKey key;
    SurfaceVector direction;
    double angle;
} FootprintMemoEntry;

static _Thread_local FootprintMemoEntry footprintMemo;

static bool Footprint(SurfaceCubeChunkKey key, SurfaceVector *outDirection, double *outAngle)
{
    if (!SurfaceCubeChunkKeyIsValid(key)) return false;
    if (footprintMemo.valid && SurfaceCubeChunkKeyEqual(footprintMemo.key, key)) {
        *outDirection = footprintMemo.direction;
        *outAngle = footprintMemo.angle;
        return true;
    }
    const int size = SURFACE_FACE_BLOCKS / SURFACE_FACE_CHUNKS;
    double u = key.u*size, v = key.v*size;
    SurfaceVector center;
    if (!SurfacePointFromCoordinates((SurfaceCoordinates){key.face, u + size*.5, v + size*.5, 0}, &center))
        return false;
    center = SurfaceVectorNormalize(center);
    double angle = 0;
    for (int i = 0; i < 4; i++) {
        SurfaceVector corner;
        if (!SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
            u + ((i & 1) ? size : 0), v + ((i & 2) ? size : 0), 0}, &corner)) return false;
        angle = fmax(angle, Angle(center, SurfaceVectorNormalize(corner)));
    }
    footprintMemo = (FootprintMemoEntry){true, key, center, angle};
    *outDirection = center;
    *outAngle = angle;
    return true;
}

bool SurfaceCubeChunkBounds(SurfaceCubeChunkKey key, double minRadial, double maxRadial,
                             SurfaceVector *outCenter, double *outRadius)
{
    if (!outCenter || !outRadius || !isfinite(minRadial) || !isfinite(maxRadial) ||
        minRadial > maxRadial || minRadial <= -(double)SURFACE_RADIUS_BLOCKS) return false;
    SurfaceVector direction;
    double angle;
    if (!Footprint(key, &direction, &angle)) return false;
    double low = SURFACE_RADIUS_BLOCKS + minRadial, high = SURFACE_RADIUS_BLOCKS + maxRadial;
    double middle = low*.5 + high*.5;
    if (!isfinite(high) || !isfinite(middle)) return false;
    // hypot avoids cancellation in r*r+c*c-2*r*c*cos(angle) for thin patches.
    double x = low*sin(angle), y = low*cos(angle) - middle;
    double radius = hypot(x, y);
    radius = fmax(radius, hypot(high*sin(angle), high*cos(angle) - middle));
    if (!isfinite(radius)) return false;
    *outCenter = SurfaceVectorScale(direction, middle);
    *outRadius = radius + 1e-7;
    return true;
}

// Only admitted candidates need a visited entry. An outside neighbor can be
// checked again from at most three other sides. Zero is empty, the remaining
// entries point into the unsorted queue. Load factor never exceeds 1/2.
enum { VISITED_SLOTS = 2 * SURFACE_COVERAGE_MAX_CANDIDATES };
static unsigned VisitedSlot(const uint16_t *visited, const SurfaceCubeCoverageCandidate *queue,
                            SurfaceCubeChunkKey key)
{
    unsigned slot = SurfaceCubeChunkKeyHash(key) % VISITED_SLOTS;
    while (visited[slot] && !SurfaceCubeChunkKeyEqual(queue[visited[slot]-1].key, key))
        slot = (slot+1) % VISITED_SLOTS;
    return slot;
}

static SurfaceCubeCoverageCandidate Candidate(SurfaceCubeChunkKey key, SurfaceVector focus)
{
    SurfaceVector direction;
    double patchAngle;
    // Every caller supplies a validated key from the exact neighbor primitive.
    if (!Footprint(key, &direction, &patchAngle)) return (SurfaceCubeCoverageCandidate){.key = key, .minimumDistance = INFINITY};
    double angle = Angle(direction, focus);
    return (SurfaceCubeCoverageCandidate){key, angle*SURFACE_RADIUS_BLOCKS,
        fmax(0, angle - patchAngle)*SURFACE_RADIUS_BLOCKS};
}

static int CompareCandidates(const void *left, const void *right)
{
    const SurfaceCubeCoverageCandidate *a = left, *b = right;
    if (a->centerDistance != b->centerDistance) return a->centerDistance < b->centerDistance ? -1 : 1;
    if (a->key.face != b->key.face) return a->key.face < b->key.face ? -1 : 1;
    if (a->key.u != b->key.u) return a->key.u < b->key.u ? -1 : 1;
    return (a->key.v > b->key.v) - (a->key.v < b->key.v);
}

bool SurfaceCubeChunkDistance(SurfaceCubeChunkKey key, SurfaceVector focus,
                               SurfaceCubeCoverageCandidate *out)
{
    if (!out || !SurfaceCubeChunkKeyIsValid(key) || !SurfaceVectorIsFinite(focus) ||
        SurfaceVectorLength(focus) == 0) return false;
    SurfaceCubeCoverageCandidate candidate = Candidate(key, SurfaceVectorNormalize(focus));
    if (!isfinite(candidate.minimumDistance)) return false;
    *out = candidate;
    return true;
}

bool SurfaceCoverageCollect(uint32_t bodyId, SurfaceVector focus, double radius,
                             SurfaceCubeCoverageCandidate *out, unsigned capacity,
                             SurfaceCubeCoverageResult *outResult)
{
    if (!out || !outResult || !capacity || !isfinite(radius) || radius < 0 ||
        radius > SURFACE_COVERAGE_MAX_RADIUS || !SurfaceVectorIsFinite(focus) ||
        SurfaceVectorLength(focus) == 0) return false;
    focus = SurfaceVectorNormalize(focus);
    SurfaceAddress cell;
    SurfaceCubeChunkKey first;
    if (!SurfaceCellFromPoint(bodyId, SurfaceVectorScale(focus, SURFACE_RADIUS_BLOCKS), &cell) ||
        !SurfaceCubeChunkAt(cell, &first)) return false;
    SurfaceCubeCoverageCandidate *queue = malloc(sizeof(*queue)*SURFACE_COVERAGE_MAX_CANDIDATES);
    uint16_t visited[VISITED_SLOTS] = {0};
    if (!queue) return false;
    unsigned count = 1;
    queue[0] = Candidate(first, focus);
    visited[VisitedSlot(visited, queue, first)] = 1;
    for (unsigned head = 0; head < count; head++) for (int edge = 0; edge < 4; edge++) {
        SurfaceCubeChunkKey next;
        if (!SurfaceCubeChunkNeighbor(queue[head].key, (SurfaceCubeEdge)edge, &next, NULL)) { free(queue); return false; }
        unsigned slot = VisitedSlot(visited, queue, next);
        if (visited[slot]) continue;
        SurfaceCubeCoverageCandidate candidate = Candidate(next, focus);
        if (candidate.minimumDistance > radius + 1e-7) continue;
        if (count == SURFACE_COVERAGE_MAX_CANDIDATES) { free(queue); return false; }
        queue[count++] = candidate;
        visited[slot] = count;
    }
    qsort(queue, count, sizeof(*queue), CompareCandidates);
    unsigned admitted = count < capacity ? count : capacity;
    memcpy(out, queue, admitted*sizeof(*out));
    *outResult = (SurfaceCubeCoverageResult){count, admitted, admitted < count};
    free(queue);
    return true;
}

SurfaceCoverageEvidence SurfaceCoverageEvidenceBuild(
    unsigned requested, unsigned admitted, unsigned ready, unsigned pending,
    unsigned missing, unsigned submitted, unsigned released, bool saturated,
    unsigned duplicates, unsigned stale, unsigned targetLodReady,
    unsigned targetLodMissingSections,
    uint64_t observationSequence,
    bool localTerrainReady)
{
    bool visualReady = localTerrainReady && admitted > 0u && !saturated &&
        ready == admitted && pending == 0u && missing == 0u &&
        targetLodReady >= admitted && targetLodMissingSections == 0u;
    return (SurfaceCoverageEvidence){
        .observationSequence = observationSequence,
        .requested = requested,
        .admitted = admitted,
        .ready = ready,
        .pending = pending,
        .missing = missing,
        .submitted = submitted,
        .released = released,
        .duplicates = duplicates,
        .stale = stale,
        .targetLodReady = targetLodReady,
        .targetLodMissingSections = targetLodMissingSections,
        .saturated = saturated,
        .localTerrainReady = localTerrainReady,
        .visualReady = visualReady
    };
}
