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
#include "world/surface_cube.h"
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

/* Stair treads rise along the owning face's +V axis. Project the leading
 * edge of the footprint on that face, including across a cube seam. */
static double ActorStairHeight(const SurfacePose *feet, float radius,
                              SurfaceAddress address)
{
    Vector3 n, u, v;
    SurfaceBasis basis;
    if (!SurfacePoseBasis(feet, &basis) ||
        !SurfaceCubeFaceAxes(address.face, &n, &u, &v)) return 1.0;
    double highV = 0;
    for (int ix = -1; ix <= 1; ix += 2) {
        for (int iz = -1; iz <= 1; iz += 2) {
            SurfaceVector point = SurfacePointFromLocal(&basis,
                (Vector3){ix * radius, 0, iz * radius});
            double major = point.x * n.x + point.y * n.y + point.z * n.z;
            if (major <= 0) return 1.0;
            double axis = point.x * v.x + point.y * v.y + point.z * v.z;
            double local = (axis / major + 1) * .5 * SURFACE_FACE_BLOCKS - address.v;
            highV = fmax(highV, local);
        }
    }
    return highV < 1.0/3 ? 1.0/3 : highV < 2.0/3 ? 2.0/3 : 1.0;
}

/* The broad phase collects whole cells. A half slab and the three treads
 * of a stair only obstruct feet below their rendered top. */
static double ActorCubeObstacleTop(const WorldBlockBoxQuery *box,
                                   const ActorCollider *collider,
                                   const SurfacePose *feet)
{
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    double top = -INFINITY;
    for (unsigned i = 0; i < box->count; i++) {
        WorldCell cell;
        SurfaceAddress address = box->cells[i].at.surface;
        if (!SurfaceContractCellRead(contract, address, &cell)) continue;
        double height = cell.block >= BLOCK_COLOR_START && cell.block <= BLOCK_COLOR_END
            ? 1.0 : BlockCatalogGet(cell.block)->collisionHeight;
        if (height <= 0 || HomeTreeOwnsLog(address, cell.block)) continue;
        if (address.radial + 1.0 <= top) continue;
        if (IsStairsBlock(cell.block)) {
            height = ActorStairHeight(feet, collider->radius - ACTOR_CUBE_COLLISION_SKIN,
                                      address);
        }
        top = fmax(top, address.radial + height);
    }
    return top;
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

/* Probe just above the toes so the grip releases as the feet clear the lip.
 * The short reach beyond the square footprint covers the gap left when a
 * horizontal substep collides. Unknown cells can block movement but never
 * supply a grip. */
ActorWallGrip WorldActorWallGrip(const ActorBody *body,
                                 const ActorCollider *collider)
{
    if (!body || !ActorColliderIsValid(collider) || !isfinite(body->yaw) ||
        !ActorVectorIsFinite(body->position) || !WorldIsSurfaceActive())
        return ACTOR_GRIP_NONE;
    float x = sinf(body->yaw), z = cosf(body->yaw);
    float reach = collider->radius / fmaxf(fabsf(x), fabsf(z)) + .09f;
    Vector3 offset = {x * reach, .01f, z * reach};
    BlockType block;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    if (SurfaceContractSupportsPhysicalPose(contract)) {
        SurfacePose feet, probe;
        SurfaceAddress address;
        WorldCell cell;
        if (!ActorPose(body->position, body->surfaceRemainder, &feet) ||
            !SurfacePoseDisplace(&feet, offset.x, offset.z, offset.y, &probe) ||
            !SurfaceCellFromPoint(feet.bodyId, probe.position, &address) ||
            !SurfaceContractCellRead(contract, address, &cell)) return ACTOR_GRIP_NONE;
        block = cell.block;
    } else {
        Vector3 probe = Vector3Add(body->position, offset);
        ActorCollisionBounds bounds;
        if (!ActorCollisionBoundsAt(collider, probe, &bounds)) return ACTOR_GRIP_NONE;
        int ix = (int)floorf(probe.x), iy = bounds.minY, iz = (int)floorf(probe.z);
        if (WorldBlockRegionAt(iy) != WORLD_BLOCK_REGION_SURFACE ||
            !SurfaceBlockReadyAt(ix, iy, iz) || BlockCollisionHeightAt(ix, iy, iz) < 1)
            return ACTOR_GRIP_NONE;
        block = GetBlockAt(ix, iy, iz);
    }
    if (block == BLOCK_WOOD_LATTICE) return ACTOR_GRIP_LADDER;
    const BlockCatalogEntry *entry = BlockCatalogGet(block);
    BlockSurface finish = entry->material.surface;
    if (entry->collisionHeight == 1 && entry->material.acoustic == BLOCK_ACOUSTIC_ROCK &&
        (finish == BLOCK_SURFACE_ROUGH || finish == BLOCK_SURFACE_POROUS))
        return ACTOR_GRIP_ROCK;
    return ACTOR_GRIP_NONE;
}

/* The actor's pose is at the feet. The query is centred halfway up the body. */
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
    return ActorCubeObstacleTop(&body, collider, feet) >
           SurfacePoseAltitude(feet) + ACTOR_CUBE_COLLISION_SKIN;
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

/* Find the first support in a short downward sweep. Require a real solid
 * contact. Unknown cells and the open edge of a cliff are never footholds. */
static bool ActorCubeSettle(const ActorCollider *collider, ActorBody *body,
                            float drop, bool allowUnready)
{
    SurfacePose feet, lower;
    if (drop <= 0 || !ActorPose(body->position, body->surfaceRemainder, &feet) ||
        !SurfacePoseDisplace(&feet, 0, 0, -drop, &lower)) return false;
    WorldBlockBoxQuery box;
    ActorCollider sole = *collider;
    sole.height = drop + 2 * ACTOR_CUBE_COLLISION_SKIN;
    if (!ActorCubeBox(&sole, &lower, &box)) return false;
    double altitude = SurfacePoseAltitude(&feet);
    double top = ActorCubeObstacleTop(&box, collider, &lower);
    double fraction;
    if (WorldActorFineSweep(collider, &feet, (Vector3){0,-drop,0}, &fraction)) {
        top = fmax(top, altitude - drop * fraction);
    }
    if (top < altitude - drop || top > altitude + ACTOR_CUBE_COLLISION_SKIN)
        return false;
    Vector3 down = {0, fminf(0, (float)(top - altitude) + ACTOR_CUBE_COLLISION_SKIN), 0};
    ActorBody trial = *body;
    if (!ActorCubeTryAxis(collider, &trial, down, allowUnready)) return false;
    trial.onGround = true;
    trial.velocity.y = 0;
    *body = trial;
    return true;
}

/* Sweep up, across, and back to support. The low retry handles curved decks
 * with little headroom. An unsuccessful retry preserves the partial slide. */
static bool ActorCubeWalkAxis(const ActorCollider *collider, ActorBody *body,
                              Vector3 delta, bool allowUnready, bool canStepUp)
{
    ActorBody start = *body;
    if (ActorCubeTryAxis(collider, body, delta, allowUnready)) return true;
    if (!canStepUp || !start.onGround || !collider->stepHeight) return false;
    const float lifts[] = {0.125f, 1.0f / 3.0f, collider->stepHeight};
    for (unsigned i = 0; i < sizeof lifts / sizeof lifts[0]; ++i) {
        float lift = fminf(lifts[i], collider->stepHeight);
        ActorBody trial = start;
        if (!ActorCubeTryAxis(collider, &trial, (Vector3){0, lift, 0}, allowUnready))
            return false;
        if (ActorCubeTryAxis(collider, &trial, delta, allowUnready) &&
            ActorCubeSettle(collider, &trial, lift + .003f, allowUnready)) {
            *body = trial;
            return true;
        }
        if (lift == collider->stepHeight) break;
    }
    return false;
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
            if (step.y < 0) {
                // A stopped voxel substep may still leave a large gap to the
                // floor. Resolve the last fraction once, on actual descent.
                if (body->velocity.y < -0.5f)
                    ActorCubeSettle(collider, body, -step.y, allowUnready);
                body->onGround = true;
            }
            body->velocity.y = 0.0f;
        } else if (step.y > 0.0f) {
            body->onGround = false;
        } else if (step.y < 0 && canStepUp && collider->stepHeight > 0) {
            body->onGround = false;
            ActorCubeSettle(collider, body, collider->stepHeight + step.y + .003f,
                            allowUnready);
        }
        if (!ActorCubeWalkAxis(
                collider, body, (Vector3){step.x, 0.0f, 0.0f}, allowUnready, canStepUp)) {
            body->velocity.x = 0.0f;
        }
        if (!ActorCubeWalkAxis(
                collider, body, (Vector3){0.0f, 0.0f, step.z}, allowUnready, canStepUp)) {
            body->velocity.z = 0.0f;
        }
        // Check the destination footprint on the same tick that the trailing
        // edge clears a tread. A deeper ledge must immediately lose support.
        if (canStepUp && body->onGround && collider->stepHeight > 0 &&
            (step.x != 0 || step.z != 0)) {
            body->onGround = ActorCubeSettle(collider, body,
                collider->stepHeight + .003f, allowUnready);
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
    } else if (!canStepUp || !TryActorStepUp(collider, body, next, allowUnready)) {
        body->velocity.x = 0.0f;
    }

    next = body->position;
    next.z += delta.z;
    if (!WorldActorOverlaps(collider, next, allowUnready)) {
        body->position.z = next.z;
    } else if (!canStepUp || !TryActorStepUp(collider, body, next, allowUnready)) {
        body->velocity.z = 0.0f;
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
