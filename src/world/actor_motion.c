#include "world/actor_motion.h"
#include "world/landed_hull.h"
#include "world/subvoxel_scene.h"
#include "world/home_tree_query.h"
#include "world/monument_shape.h"

#include "space/space_chunks.h"
#include "world/block_catalog.h"
#include "world/block_edits.h"
#include "world/block_types.h"
#include "world/chunks.h"
#include "world/surface_contract.h"
#include "world/world_environment.h"
#include "world/world_location.h"
#include "world/world_surface_snapshot.h"

#include "raymath.h"

#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#define ACTOR_COLLISION_STEP 0.25f
#define ACTOR_MAX_MOVE_SUBSTEPS 64u
#define ACTOR_CUBE_COLLISION_SKIN 0.001f

typedef struct ActorCollisionBounds {
    int minX;
    int maxX;
    int minY;
    int maxY;
    int minZ;
    int maxZ;
} ActorCollisionBounds;

static bool ActorCubeBodyQuery(const ActorCollider *collider, Vector3 position,
                               WorldBlockBoxQuery *outBody);

static bool ActorVectorIsFinite(Vector3 value)
{
    return isfinite(value.x) && isfinite(value.y) && isfinite(value.z);
}

static bool ActorColliderIsValid(const ActorCollider *collider)
{
    return collider && isfinite(collider->radius) &&
        isfinite(collider->height) && isfinite(collider->stepHeight) &&
        collider->radius > 0.0f && collider->height > 0.0f &&
        collider->stepHeight >= 0.0f;
}

static bool IsStairsBlock(BlockType type)
{
    return type == BLOCK_STONE_STAIRS || type == BLOCK_WOOD_STAIRS;
}

static float StairsCollisionTop(int x, int y, int z, float actorZ)
{
    (void)x;
    float zFraction = actorZ - (float)z;
    int step = (int)floorf(zFraction * 3.0f);
    if (step < 0) step = 0;
    if (step > 2) step = 2;
    return (float)y + (float)(step + 1) / 3.0f;
}

static bool ActorCollisionBoundsAt(const ActorCollider *collider,
                                   Vector3 position,
                                   ActorCollisionBounds *outBounds)
{
    if (!ActorColliderIsValid(collider) || !outBounds ||
        !ActorVectorIsFinite(position)) {
        return false;
    }

    double minX = floor((double)position.x - (double)collider->radius);
    double maxX = floor((double)position.x + (double)collider->radius);
    double minY = floor((double)position.y);
    double maxY = floor((double)position.y + (double)collider->height);
    double minZ = floor((double)position.z - (double)collider->radius);
    double maxZ = floor((double)position.z + (double)collider->radius);
    if (minX < (double)INT_MIN || maxX > (double)INT_MAX ||
        minY < (double)INT_MIN || maxY > (double)INT_MAX ||
        minZ < (double)INT_MIN || maxZ > (double)INT_MAX) {
        return false;
    }

    *outBounds = (ActorCollisionBounds){
        .minX = (int)minX,
        .maxX = (int)maxX,
        .minY = (int)minY,
        .maxY = (int)maxY,
        .minZ = (int)minZ,
        .maxZ = (int)maxZ
    };
    return true;
}

static int ActorChunkCoordinate(int blockCoordinate)
{
    if (blockCoordinate >= 0) return blockCoordinate / CHUNK_SIZE;
    return -(((-blockCoordinate - 1) / CHUNK_SIZE) + 1);
}

int WorldActorMissingSurfaceChunkCount(const ActorCollider *collider,
                                       Vector3 position)
{
    if (WorldIsSurfaceActive() &&
        SurfaceContractSupportsPhysicalPose(WorldCurrentSurfaceContract())) {
        WorldBlockBoxQuery body;
        if (!ActorCubeBodyQuery(collider, position, &body)) return 1;
        const SurfaceContract *contract = WorldCurrentSurfaceContract();
        SurfaceChunkHandle missing[WORLD_BLOCK_BOX_MAX_CELLS];
        unsigned missingCount = 0u;
        for (unsigned i = 0; i < body.count; i++) {
            WorldCell cell;
            if (SurfaceContractCellRead(
                    contract, body.cells[i].at.surface, &cell)) continue;
            SurfaceChunkHandle chunk;
            if (!SurfaceContractChunkFromAddress(
                    contract, body.cells[i].at.surface, &chunk)) {
                missingCount++;
                continue;
            }
            bool seen = false;
            for (unsigned j = 0; j < missingCount; j++) {
                if (SurfaceContractChunkEqual(contract, missing[j], chunk)) {
                    seen = true;
                    break;
                }
            }
            if (!seen && missingCount < WORLD_BLOCK_BOX_MAX_CELLS)
                missing[missingCount++] = chunk;
        }
        return (int)missingCount;
    }

    ActorCollisionBounds bounds;
    if (!ActorCollisionBoundsAt(collider, position, &bounds)) return 0;
    int surfaceY = INT_MIN;
    for (int y = bounds.minY; y <= bounds.maxY; y++) {
        if (WorldBlockRegionAt(y) == WORLD_BLOCK_REGION_SURFACE) {
            surfaceY = y;
            break;
        }
    }
    if (surfaceY == INT_MIN) return 0;

    int missingCx[4] = { 0 };
    int missingCz[4] = { 0 };
    int missingCount = 0;
    for (int x = bounds.minX; x <= bounds.maxX; x++) {
        for (int z = bounds.minZ; z <= bounds.maxZ; z++) {
            if (SurfaceBlockReadyAt(x, surfaceY, z)) continue;
            int cx = ActorChunkCoordinate(x);
            int cz = ActorChunkCoordinate(z);
            bool found = false;
            for (int index = 0; index < missingCount; index++) {
                if (missingCx[index] == cx && missingCz[index] == cz) {
                    found = true;
                    break;
                }
            }
            if (!found && missingCount < 4) {
                missingCx[missingCount] = cx;
                missingCz[missingCount] = cz;
                missingCount++;
            }
        }
    }
    return missingCount;
}

static float ActorGroundCeiling(const ActorCollider *collider, Vector3 position)
{
    ActorCollisionBounds bounds;
    if (!ActorCollisionBoundsAt(collider, position, &bounds)) return INFINITY;

    float minTop = INFINITY;
    for (int64_t x = bounds.minX; x <= bounds.maxX; x++) {
        for (int64_t y = bounds.minY; y <= bounds.maxY; y++) {
            for (int64_t z = bounds.minZ; z <= bounds.maxZ; z++) {
                BlockType type = GetBlockAt((int)x, (int)y, (int)z);
                float top;
                if (IsStairsBlock(type)) {
                    top = StairsCollisionTop((int)x, (int)y, (int)z,
                                             position.z);
                } else {
                    float height = BlockCollisionHeightAt((int)x, (int)y,
                                                          (int)z);
                    if (height <= 0.0f) continue;
                    top = (float)y + height;
                }
                if (top > position.y && top < minTop) minTop = top;
            }
        }
    }
    return minTop;
}

static bool TryActorStepUp(const ActorCollider *collider, ActorBody *body,
                           Vector3 next, bool allowUnready)
{
    float ceiling = ActorGroundCeiling(collider, next);
    if (ceiling == INFINITY) return false;

    float rise = ceiling - body->position.y;
    if (rise <= 0.0f || rise > collider->stepHeight) return false;

    Vector3 raised = next;
    raised.y += rise;
    if (WorldActorOverlaps(collider, raised, allowUnready)) return false;

    body->position.y += rise;
    body->position.x = next.x;
    body->position.z = next.z;
    return true;
}

/* Cube-world overlap test. On a cube surface the body is a physical box around
 * a body-centred pose, so it cannot share the legacy map-cell bounds. The
 * actor's feet are `position`; the box is centred half a body above that. */
static bool ActorCubeSolid(const WorldBlockBoxQuery *box, void *user)
{
    (void)user;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    for (unsigned i = 0; i < box->count; i++) {
        WorldCell cell;
        if (!SurfaceContractCellRead(contract, box->cells[i].at.surface,
                                     &cell)) continue;
        if (cell.block >= BLOCK_COLOR_START && cell.block <= BLOCK_COLOR_END)
            return true;
        if (BlockCatalogGet(cell.block)->collisionHeight > 0.0f &&
            !HomeTreeOwnsLog(box->cells[i].at.surface, cell.block)) return true;
    }
    return false;
}

static bool ActorCubeKnown(const WorldBlockBoxQuery *box, void *user)
{
    (void)user;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    for (unsigned i = 0; i < box->count; i++) {
        WorldCell cell;
        if (!SurfaceContractCellRead(contract, box->cells[i].at.surface,
                                     &cell)) return false;
    }
    return true;
}

bool WorldActorFineSweep(const ActorCollider *collider, const SurfacePose *feet,
                           Vector3 delta, double *fraction)
{
    Vector3 half = { collider->radius, collider->height * .5f, collider->radius };
    bool hit = SubvoxelSceneSweep(SubvoxelSceneCurrent(), feet, half, delta, fraction);
    const MonumentAtlas *atlas = SurfaceContractMonuments(WorldCurrentSurfaceContract());
    double relic;
    if (MonumentSweep(atlas, feet, half, delta, &relic) && (!hit || relic < *fraction)) {
        *fraction = relic;
        hit = true;
    }
    double parked;
    if (WorldHullSweep(feet,half,delta,&parked) && (!hit || parked<*fraction)) {
        *fraction=parked;
        hit=true;
    }
    double tree;
    if (HomeTreeSweep(feet, half, delta, &tree) && (!hit || tree < *fraction)) {
        *fraction = tree;
        return true;
    }
    return hit;
}

static bool ActorPose(Vector3 high, Vector3 low, SurfacePose *out)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    if (!context.active || !out) return false;
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(
        (double)context.originX + high.x + low.x, (double)context.originZ + high.z + low.z);
    return SurfacePoseFromGeographic(context.bodyId, p.longitude, p.latitude,
                                      (double)high.y + low.y, 0, 0, out);
}

static bool ActorCubeBox(const ActorCollider *collider, const SurfacePose *feet,
                         WorldBlockBoxQuery *outBody)
{
    if (!outBody || !ActorColliderIsValid(collider)) return false;
    double altitude = SurfacePoseAltitude(feet);
    if (!isfinite(altitude) || altitude < SURFACE_MIN_Y) return false;
    double height = collider->height;
    if (altitude + height > SURFACE_MAX_Y_EXCLUSIVE) {
        if (feet->bodyId != 0) return false;
        // The edit limit clips the voxel query only. An actor can straddle
        // the last row or fly entirely outside the terrain volume.
        height = SURFACE_MAX_Y_EXCLUSIVE - altitude;
        if (height <= ACTOR_CUBE_COLLISION_SKIN) {
            *outBody = (WorldBlockBoxQuery){0};
            return true;
        }
    }
    SurfacePose centre = *feet;
    centre.position = SurfaceVectorAdd(centre.position, SurfaceVectorScale(
        SurfaceVectorNormalize(centre.position), height*.5));
    const Vector3 half = {
        collider->radius - ACTOR_CUBE_COLLISION_SKIN,
        fmaxf(0, (float)(height*.5) - ACTOR_CUBE_COLLISION_SKIN),
        collider->radius - ACTOR_CUBE_COLLISION_SKIN
    };
    return WorldBlockBoxCollect(&centre, half, outBody);
}

static bool ActorOverlapsCubePose(const ActorCollider *collider, const SurfacePose *feet,
                                  bool allowUnready)
{
    WorldBlockBoxQuery body;
    if (!ActorCubeBox(collider, feet, &body)) return true;
    if (SubvoxelSceneCurrent() || feet->bodyId == 0) {
        double fraction;
        if (WorldActorFineSweep(collider, feet, (Vector3){0}, &fraction)) return true;
    }
    if (!allowUnready && !ActorCubeKnown(&body, NULL)) return true;
    return ActorCubeSolid(&body, NULL);
}

static bool ActorCubeBodyQuery(const ActorCollider *collider, Vector3 position,
                               WorldBlockBoxQuery *outBody)
{
    SurfacePose feet;
    return WorldActorPoseFromLocal(position, &feet) && ActorCubeBox(collider, &feet, outBody);
}

bool WorldActorOverlaps(const ActorCollider *collider, Vector3 position,
                        bool allowUnready)
{
    if (!ActorColliderIsValid(collider)) return true;
    if (WorldIsSurfaceActive() &&
        SurfaceContractSupportsPhysicalPose(WorldCurrentSurfaceContract())) {
        SurfacePose feet;
        return !WorldActorPoseFromLocal(position, &feet) ||
               ActorOverlapsCubePose(collider, &feet, allowUnready);
    }

    ActorCollisionBounds bounds;
    if (!ActorCollisionBoundsAt(collider, position, &bounds)) return true;

    if (WorldBlockRegionAt(NETHER_LAYER_Y) == WORLD_BLOCK_REGION_NETHER) {
        if (position.y < (float)NETHER_LAYER_Y) return true;
    } else if (WorldIsSurfaceActive() &&
               (position.y < (float)SURFACE_MIN_Y ||
                position.y + collider->height >
                    (float)SURFACE_MAX_Y_EXCLUSIVE)) {
        return true;
    }

    for (int64_t x = bounds.minX; x <= bounds.maxX; x++) {
        for (int64_t y = bounds.minY; y <= bounds.maxY; y++) {
            for (int64_t z = bounds.minZ; z <= bounds.maxZ; z++) {
                WorldBlockRegion region = WorldBlockRegionAt((int)y);
                bool ready = region == WORLD_BLOCK_REGION_SURFACE
                    ? SurfaceBlockReadyAt((int)x, (int)y, (int)z)
                    : (region != WORLD_BLOCK_REGION_SPACE ||
                       SpaceBlockReadyAt((int)x, (int)y, (int)z));
                if (!ready) {
                    if (allowUnready) continue;
                    return true;
                }
                BlockType type = GetBlockAt((int)x, (int)y, (int)z);
                float top;
                if (IsStairsBlock(type)) {
                    top = StairsCollisionTop((int)x, (int)y, (int)z,
                                             position.z);
                } else {
                    float height = BlockCollisionHeightAt((int)x, (int)y,
                                                          (int)z);
                    if (height <= 0.0f) continue;
                    top = (float)y + height;
                }
                if (position.y < top &&
                    position.y + collider->height > (float)y) return true;
            }
        }
    }
    return false;
}

bool WorldActorFindLandingSpot(const ActorCollider *collider, Vector3 start,
                               int minY, int maxY, bool allowUnready,
                               Vector3 *out)
{
    if (!ActorColliderIsValid(collider)) return false;
    Vector3 spot = start;
    if (spot.y < (float)minY) spot.y = (float)minY;
    if (spot.y > (float)maxY) spot.y = (float)maxY;

    int safety = 0;
    while (WorldActorOverlaps(collider, spot, allowUnready) && safety < 12) {
        spot.y += 1.0f;
        safety++;
        if (spot.y > (float)maxY) spot.y = (float)maxY;
    }
    if (WorldActorOverlaps(collider, spot, allowUnready)) return false;

    while (spot.y > (float)minY) {
        Vector3 below = spot;
        below.y -= 1.0f;
        if (below.y < (float)minY ||
            WorldActorOverlaps(collider, below, allowUnready)) break;
        spot = below;
    }
    if (out) *out = spot;
    return true;
}

bool WorldActorPoseFromLocal(Vector3 position, SurfacePose *outPose)
{
    return ActorPose(position, (Vector3){0}, outPose);
}

bool WorldActorLocalFromPose(const SurfacePose *pose, Vector3 *outPosition)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    return context.active && SurfacePoseToMap(pose, context.originX, context.originZ,
                                             outPosition, NULL);
}

static bool ActorCubeTryAxis(const ActorCollider *collider, ActorBody *body,
                             Vector3 delta, bool allowUnready)
{
    SurfacePose pose;
    if (!delta.x && !delta.y && !delta.z) return true;
    if (!ActorPose(body->position, body->surfaceRemainder, &pose)) return false;
    double fraction;
    bool stopped = WorldActorFineSweep(collider, &pose, delta, &fraction);
    if (stopped) {
        /* Stop just short of contact so a following tangential axis can slide. */
        float length = Vector3Length(delta);
        if (length == 0 || fraction * length <= ACTOR_CUBE_COLLISION_SKIN) return false;
        delta = Vector3Scale(delta, (float)fraction - ACTOR_CUBE_COLLISION_SKIN / length);
    }
    SurfacePose next;
    if (!SurfacePoseDisplace(&pose, (double)delta.x, (double)delta.z,
                             (double)delta.y, &next)) return false;
    if (ActorOverlapsCubePose(collider, &next, allowUnready)) return false;
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    if (!SurfacePoseToMap(&next, context.originX, context.originZ,
                          &body->position, &body->surfaceRemainder)) return false;
    return !stopped;
}

/* A straight deck gains radial height towards either end. If the level
 * sweep catches the floor, try the same step a little higher, then settle
 * onto a real contact. All three legs use the regular clearance checks.
 * A failed retry preserves the partial movement up to a wall. */
static bool ActorCubeWalkAxis(const ActorCollider *collider, ActorBody *body,
                              Vector3 delta, bool allowUnready, bool canStepUp)
{
    ActorBody trial = *body;
    if (ActorCubeTryAxis(collider, body, delta, allowUnready)) return true;
    if (!canStepUp || !trial.onGround || !collider->stepHeight) return false;
    float lift = fminf(.125f, collider->stepHeight);
    if (!ActorCubeTryAxis(collider, &trial, (Vector3){0,lift,0}, allowUnready) ||
        !ActorCubeTryAxis(collider, &trial, delta, allowUnready)) return false;
    SurfacePose pose;
    double fraction;
    Vector3 lower = {0,-lift,0};
    if (!ActorPose(trial.position, trial.surfaceRemainder, &pose) ||
        !WorldActorFineSweep(collider, &pose, lower, &fraction)) return false;
    lower.y *= (float)fraction;
    lower.y = fminf(0, lower.y + ACTOR_CUBE_COLLISION_SKIN);
    if (!ActorCubeTryAxis(collider, &trial, lower, allowUnready)) return false;
    *body = trial;
    return true;
}

static bool ActorCubeDisplace(const ActorCollider *collider, ActorBody *body,
                              Vector3 delta, bool allowUnready, bool canStepUp)
{
    float span = fmaxf(fabsf(delta.x), fmaxf(fabsf(delta.y), fabsf(delta.z)));
    unsigned steps = 1u;
    if (span > ACTOR_COLLISION_STEP)
        steps = (unsigned)ceilf(span / ACTOR_COLLISION_STEP);
    if (steps > ACTOR_MAX_MOVE_SUBSTEPS) steps = ACTOR_MAX_MOVE_SUBSTEPS;
    Vector3 step = Vector3Scale(delta, 1.0f / (float)steps);

    Vector3 start = body->position, low = body->surfaceRemainder;
    for (unsigned i = 0; i < steps; i++) {
        bool verticalOk = ActorCubeTryAxis(
            collider, body, (Vector3){0.0f, step.y, 0.0f}, allowUnready);
        if (!verticalOk) {
            if (step.y <= 0.0f) {
                body->onGround = true;
                body->velocity.y = 0.0f;
            } else {
                body->velocity.y = 0.0f;
            }
        } else if (step.y > 0.0f) {
            body->onGround = false;
        }
        if (!ActorCubeWalkAxis(
                collider, body, (Vector3){step.x, 0.0f, 0.0f}, allowUnready, canStepUp)) {
            body->velocity.x = 0.0f;
        }
        if (!ActorCubeWalkAxis(
                collider, body, (Vector3){0.0f, 0.0f, step.z}, allowUnready, canStepUp)) {
            body->velocity.z = 0.0f;
        }
    }
    return Vector3DistanceSqr(start, body->position) > 0.0f ||
           Vector3DistanceSqr(low, body->surfaceRemainder) > 0.0f;
}

static void MoveActorStep(const ActorCollider *collider, ActorBody *body,
                          Vector3 delta, bool canStepUp, bool allowUnready)
{
    Vector3 next = body->position;
    next.x += delta.x;
    if (!WorldActorOverlaps(collider, next, allowUnready)) {
        body->position.x = next.x;
    } else {
        body->velocity.x = 0.0f;
        if (canStepUp) TryActorStepUp(collider, body, next, allowUnready);
    }

    next = body->position;
    next.z += delta.z;
    if (!WorldActorOverlaps(collider, next, allowUnready)) {
        body->position.z = next.z;
    } else {
        body->velocity.z = 0.0f;
        if (canStepUp) TryActorStepUp(collider, body, next, allowUnready);
    }

    next = body->position;
    next.y += delta.y;
    body->onGround = false;
    if (!WorldActorOverlaps(collider, next, allowUnready)) {
        body->position.y = next.y;
    } else {
        if (delta.y < 0.0f) body->onGround = true;
        body->velocity.y = 0.0f;
    }
}

bool WorldActorResolveMotion(const ActorBody *body,
                             const ActorCollider *collider,
                             const ActorMotionRequest *request,
                             ActorMotionResult *outResult)
{
    if (!outResult) return false;
    *outResult = (ActorMotionResult){ 0 };
    if (!body || !ActorColliderIsValid(collider) || !request ||
        !ActorVectorIsFinite(body->position) ||
        !ActorVectorIsFinite(request->delta)) {
        return false;
    }

    ActorBody working = *body;
    if (WorldIsSurfaceActive() &&
        SurfaceContractSupportsPhysicalPose(WorldCurrentSurfaceContract())) {
        if (request->delta.y < 0.0f) working.onGround = false;
        outResult->moved = ActorCubeDisplace(
            collider, &working, request->delta, request->allowUnready, request->canStepUp);
    } else {
        working.surfaceRemainder = (Vector3){0};
        bool canStepUp = request->canStepUp && WorldIsSurfaceActive();
        float maxDistance = fmaxf(fabsf(request->delta.x),
            fmaxf(fabsf(request->delta.y), fabsf(request->delta.z)));
        float maxAllowedDistance = ACTOR_COLLISION_STEP *
            (float)ACTOR_MAX_MOVE_SUBSTEPS;
        unsigned substeps;
        Vector3 delta = request->delta;
        if (maxDistance > maxAllowedDistance) {
            substeps = ACTOR_MAX_MOVE_SUBSTEPS;
            float scale = maxAllowedDistance / maxDistance;
            delta = Vector3Scale(delta, scale);
        } else {
            substeps = (unsigned)ceilf(maxDistance / ACTOR_COLLISION_STEP);
            if (substeps == 0u) substeps = 1u;
        }

        Vector3 step = Vector3Scale(delta, 1.0f / (float)substeps);
        for (unsigned index = 0; index < substeps; index++) {
            MoveActorStep(collider, &working, step, canStepUp,
                          request->allowUnready);
        }
        outResult->moved = Vector3DistanceSqr(body->position,
                                               working.position) > 0.0f;
    }
    outResult->body = working;
    return true;
}
