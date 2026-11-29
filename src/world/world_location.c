#include "world/world_location.h"

#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"

#include <limits.h>
#include <math.h>
#include <stddef.h>

#define WORLD_BLOCK_BOX_CANDIDATE_CAPACITY 2048u
#define WORLD_BLOCK_BOX_CANDIDATE_HASH_CAPACITY 4096u

typedef struct WorldBlockBoxCandidates {
    WorldBlockAddress cells[WORLD_BLOCK_BOX_CANDIDATE_CAPACITY];
    unsigned hashSlots[WORLD_BLOCK_BOX_CANDIDATE_HASH_CAPACITY];
    unsigned count;
} WorldBlockBoxCandidates;

static bool IsSurface(WorldDimension dimension)
{
    return dimension == WORLD_DIMENSION_HOME || dimension == WORLD_DIMENSION_PLANET;
}

bool WorldBlockAddressIsValid(WorldBlockAddress address)
{
    if (IsSurface(address.dimension))
        return SurfaceAddressIsValid(address.at.surface) &&
            (double)address.at.surface.radial > -(double)SURFACE_RADIUS_BLOCKS;
    return address.dimension == WORLD_DIMENSION_SPACE || address.dimension == WORLD_DIMENSION_NETHER;
}

bool WorldBlockAddressEqual(WorldBlockAddress a, WorldBlockAddress b)
{
    if (!WorldBlockAddressIsValid(a) || !WorldBlockAddressIsValid(b) || a.dimension != b.dimension)
        return false;
    if (IsSurface(a.dimension)) return SurfaceAddressEqual(a.at.surface, b.at.surface);
    return a.at.cartesian.x == b.at.cartesian.x && a.at.cartesian.y == b.at.cartesian.y &&
        a.at.cartesian.z == b.at.cartesian.z;
}

uint32_t WorldBlockAddressHash(WorldBlockAddress address)
{
    uint32_t dimensionHash = (uint32_t)address.dimension;
    if (IsSurface(address.dimension)) {
        return SurfaceContractAddressHash(address.at.surface) ^
               (dimensionHash * 16777619u);
    }
    uint32_t fields[4] = {
        dimensionHash, (uint32_t)address.at.cartesian.x,
        (uint32_t)address.at.cartesian.y, (uint32_t)address.at.cartesian.z
    };
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 4; i++) {
        for (unsigned shift = 0; shift < 32; shift += 8) {
            hash = (hash ^ ((fields[i] >> shift) & 255u)) * 16777619u;
        }
    }
    return hash;
}

static bool BoxCandidatePush(WorldBlockBoxCandidates *candidates,
                             WorldDimension dimension, SurfaceAddress cell)
{
    WorldBlockAddress address = { .dimension = dimension,
                                  .at.surface = cell };
    unsigned slot = WorldBlockAddressHash(address) &
                    (WORLD_BLOCK_BOX_CANDIDATE_HASH_CAPACITY - 1u);
    while (candidates->hashSlots[slot] != 0u) {
        const unsigned existingIndex = candidates->hashSlots[slot] - 1u;
        if (WorldBlockAddressEqual(candidates->cells[existingIndex], address))
            return true;
        slot = (slot + 1u) &
               (WORLD_BLOCK_BOX_CANDIDATE_HASH_CAPACITY - 1u);
    }
    if (candidates->count >= WORLD_BLOCK_BOX_CANDIDATE_CAPACITY) return false;
    candidates->cells[candidates->count] = address;
    candidates->hashSlots[slot] = ++candidates->count;
    return true;
}

/* Keep the graph walk local to the body box. The normalized cube-face map is
 * 1-Lipschitz in face coordinates because its unnormalized direction has a
 * normal component of one. A cell's direction therefore moves by at most
 * sqrt(2)/SURFACE_FACE_BLOCKS from its centre; radial displacement adds at
 * most half a block. This sphere conservatively contains every point in the
 * cell, so cells outside it cannot overlap the body box. */
static bool BoxCellMayOverlap(const SurfaceAddress *cell,
                              const SurfaceBasis *basis,
                              Vector3 halfSize,
                              bool *outMayOverlap)
{
    if (!cell || !basis || !outMayOverlap) return false;
    SurfaceVector center;
    if (!SurfaceCellCenter(*cell, &center)) return false;
    const double outerRadius = SURFACE_RADIUS_BLOCKS +
                               (double)cell->radial + 1.0;
    const double cellRadius = 0.5 + fmax(0.0, outerRadius) *
                                      sqrt(2.0) / SURFACE_FACE_BLOCKS;
    const Vector3 local = SurfacePointToLocal(basis, center);
    if (!isfinite(local.x) || !isfinite(local.y) || !isfinite(local.z) ||
        !isfinite(cellRadius)) return false;
    *outMayOverlap = fabs((double)local.x) <= (double)halfSize.x + cellRadius + 1e-6 &&
                     fabs((double)local.y) <= (double)halfSize.y + cellRadius + 1e-6 &&
                     fabs((double)local.z) <= (double)halfSize.z + cellRadius + 1e-6;
    return true;
}

bool WorldBlockBoxCollect(const SurfacePose *pose, Vector3 halfSize,
                          WorldBlockBoxQuery *out)
{
    if (!out) return false;
    *out = (WorldBlockBoxQuery){0};
    if (!SurfacePoseIsValid(pose) || !isfinite(halfSize.x) ||
        !isfinite(halfSize.y) || !isfinite(halfSize.z) ||
        halfSize.x < 0.0f || halfSize.y < 0.0f || halfSize.z < 0.0f ||
        halfSize.x > 2.0f || halfSize.y > 2.0f || halfSize.z > 2.0f)
        return false;
    SurfaceBasis basis;
    if (!SurfacePoseBasis(pose, &basis)) return false;
    WorldDimension dimension = pose->bodyId == 0
        ? WORLD_DIMENSION_HOME : WORLD_DIMENSION_PLANET;
    SurfaceAddress start;
    if (!SurfaceCellFromPoint(pose->bodyId, pose->position, &start)) return false;

    /* Walk only cells whose conservative bound can meet the body box. Keep a
     * larger visited set than the public result, since the broad phase also
     * includes cells that the exact overlap test will discard. */
    WorldBlockBoxCandidates candidates = {0};
    bool mayOverlap = false;
    if (!BoxCellMayOverlap(&start, &basis, halfSize, &mayOverlap) ||
        !mayOverlap) return false;
    if (!BoxCandidatePush(&candidates, dimension, start)) return false;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    for (unsigned head = 0; head < candidates.count; head++) {
        SurfaceAddress current = candidates.cells[head].at.surface;
        for (int direction = SURFACE_DIRECTION_U_MINUS;
             direction <= SURFACE_DIRECTION_RADIAL_PLUS; direction++) {
            SurfaceAddress next;
            if (SurfaceContractNeighbor(contract, current,
                                        (SurfaceDirection)direction, &next,
                                        NULL)) {
                if (!BoxCellMayOverlap(&next, &basis, halfSize,
                                      &mayOverlap)) {
                    *out = (WorldBlockBoxQuery){0};
                    return false;
                }
                if (mayOverlap &&
                    !BoxCandidatePush(&candidates, dimension, next)) {
                    *out = (WorldBlockBoxQuery){0};
                    return false;
                }
            }
        }
    }

    /* Exact overlap: convert the cell's eight corners into the body frame and
     * keep the cell when any corner lies inside the half-extent box, or when
     * the body centre lies inside the cell. */
    for (unsigned i = 0; i < candidates.count; i++) {
        const SurfaceAddress cell = candidates.cells[i].at.surface;
        SurfaceVector corner;
        bool overlaps = false;
        for (int du = 0; du <= 1 && !overlaps; du++)
            for (int dv = 0; dv <= 1 && !overlaps; dv++)
                for (int dr = 0; dr <= 1 && !overlaps; dr++) {
                    if (!SurfacePointFromCoordinates((SurfaceCoordinates){
                            cell.face, cell.u + du, cell.v + dv,
                            cell.radial + dr}, &corner)) continue;
                    Vector3 local = SurfacePointToLocal(&basis, corner);
                    if (fabsf(local.x) <= halfSize.x + 1e-6f &&
                        fabsf(local.y) <= halfSize.y + 1e-6f &&
                        fabsf(local.z) <= halfSize.z + 1e-6f)
                        overlaps = true;
                }
        /* The inverse containment test is required when the body is smaller
         * than a cube cell: its corner can enter the cell while no cell corner
         * enters the body and the body centre remains in the adjacent cell.
         * Without this, a grounded player can sink into the floor and then get
         * stuck because horizontal moves remain "inside" the same cell. */
        for (int sx = -1; sx <= 1 && !overlaps; sx += 2)
            for (int sy = -1; sy <= 1 && !overlaps; sy += 2)
                for (int sz = -1; sz <= 1 && !overlaps; sz += 2) {
                    SurfaceVector planet = SurfacePointFromLocal(&basis,
                        (Vector3){ (float)sx * halfSize.x,
                                   (float)sy * halfSize.y,
                                   (float)sz * halfSize.z });
                    SurfaceAddress owner;
                    if (SurfaceCellFromPoint(pose->bodyId, planet, &owner) &&
                        SurfaceAddressEqual(owner, cell))
                        overlaps = true;
                }
        if (!overlaps) {
            /* The body centre may sit inside the cell even when no corner is
             * inside the body (a body smaller than one cell). */
            if (cell.face == start.face && cell.u == start.u && cell.v == start.v &&
                cell.radial == start.radial) overlaps = true;
        }
        if (!overlaps) continue;
        if (out->count >= WORLD_BLOCK_BOX_MAX_CELLS) {
            *out = (WorldBlockBoxQuery){0};
            return false;
        }
        out->cells[out->count++] = candidates.cells[i];
    }
    return out->count > 0u;
}

/* A landing spot needs the cell under the feet to be solid and the cells the
 * body occupies to be clear. Unknown terrain is never treated as air: a
 * location is only clear when every occupied cell is known and not solid. */
bool WorldBlockLocationClear(const SurfacePose *pose, Vector3 halfSize,
                             WorldBlockSolidFn isSolid,
                             WorldBlockSolidFn isKnown, void *user)
{
    if (!pose || !SurfacePoseIsValid(pose) || !isKnown || !isSolid)
        return false;
    /* Body cells: `pose->position` is the body centre, so the box is exactly
     * the physical volume the body occupies. A standing body's box must not
     * reach into the ground cell: the caller places the centre at
     * ground top + halfSize.y. */
    WorldBlockBoxQuery body;
    if (!WorldBlockBoxCollect(pose, halfSize, &body)) return false;
    if (!isKnown(&body, user)) return false;
    if (isSolid(&body, user)) return false;

    /* Ground cell: the cell immediately below the body's lowest occupied cell,
     * not merely one below the centre. Using the lowest enumerated cell keeps
     * this correct for tall and short bodies alike. */
    SurfaceAddress feet;
    if (!SurfaceCellFromPoint(pose->bodyId, pose->position, &feet)) return false;
    for (unsigned i = 0; i < body.count; i++) {
        const SurfaceAddress cell = body.cells[i].at.surface;
        if (cell.face == feet.face && cell.u == feet.u && cell.v == feet.v &&
            cell.radial < feet.radial) {
            feet.radial = cell.radial;
        }
    }
    if (feet.radial <= INT_MIN) return false;
    SurfaceAddress below = feet;
    below.radial--;
    if (!SurfaceAddressIsValid(below)) return false;
    WorldBlockAddress ground;
    ground.dimension = feet.bodyId == 0 ? WORLD_DIMENSION_HOME
                                        : WORLD_DIMENSION_PLANET;
    ground.at.surface = below;
    WorldBlockBoxQuery groundBox;
    groundBox.count = 1;
    groundBox.truncated = false;
    groundBox.cells[0] = ground;
    return isKnown(&groundBox, user) && isSolid(&groundBox, user);
}

bool WorldBlockNeighbor(WorldBlockAddress address, WorldBlockSide side,
                         WorldBlockAddress *outAddress, WorldBlockSide *outReturnSide)
{
    if (!outAddress || !WorldBlockAddressIsValid(address) || (unsigned)side >= 6)
        return false;
    WorldBlockAddress next = address;
    WorldBlockSide back = (WorldBlockSide)(side ^ 1);
    if (IsSurface(address.dimension)) {
        SurfaceDirection returned;
        if (!SurfaceContractNeighbor(WorldCurrentSurfaceContract(),
                                     address.at.surface,
                                     (SurfaceDirection)side, &next.at.surface,
                                     &returned)) return false;
        back = (WorldBlockSide)returned;
    } else {
        int *coordinate = IsSurface(address.dimension) ? &next.at.surface.radial
            : side < WORLD_BLOCK_V_MINUS ? &next.at.cartesian.x
            : side < WORLD_BLOCK_DOWN ? &next.at.cartesian.z : &next.at.cartesian.y;
        int delta = (side & 1) ? 1 : -1;
        if ((*coordinate == INT_MIN && delta < 0) || (*coordinate == INT_MAX && delta > 0))
            return false;
        *coordinate += delta;
    }
    if (!WorldBlockAddressIsValid(next)) return false;
    *outAddress = next;
    if (outReturnSide) *outReturnSide = back;
    return true;
}
