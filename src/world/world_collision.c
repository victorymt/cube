#include "world/world_collision.h"
#include "world/home_tree_query.h"
#include "world/monument_shape.h"

#include "world/block_edits.h"
#include "world/block_types.h"
#include "world/surface_contract.h"
#include "world/surface_pose.h"
#include "world/surface_topology.h"
#include "world/world_cube.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"

#include <limits.h>
#include <math.h>

#define CAMERA_POINT_MARGIN 0.025f

static bool PointIsFinite(Vector3 position)
{
    return isfinite(position.x) && isfinite(position.y) && isfinite(position.z) &&
        position.x >= (float)INT_MIN && position.x <= (float)INT_MAX &&
        position.y >= (float)INT_MIN && position.y <= (float)INT_MAX &&
        position.z >= (float)INT_MIN && position.z <= (float)INT_MAX;
}

static bool CubePointInsideSolid(Vector3 position)
{
    if (!PointIsFinite(position)) return true;
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(
        (double)context.originX + position.x,
        (double)context.originZ + position.z);
    SurfacePose pose;
    if (!SurfacePoseFromGeographic(
            context.bodyId, (double)projection.longitude,
            (double)projection.latitude, (double)position.y, 0.0, 0.0,
            &pose)) {
        return true;
    }

    if (context.bodyId == 0) {
        if (MonumentContains(SurfaceContractMonuments(WorldCurrentSurfaceContract()),
                             pose.position)) return true;
        if (position.y >= SURFACE_MAX_Y_EXCLUSIVE) return false;
    }

    BlockType type = BLOCK_AIR;
    if (!WorldCubeBlockAtPoint(context.bodyId, pose.position, &type)) {
        // Keep the camera outside unpublished terrain unless the same
        // bounds used by the flight sweep prove that this cell is air.
        SurfaceAddress cell;
        SurfaceContractSample sample;
        const SurfaceContract *world = WorldCurrentSurfaceContract();
        if (context.bodyId != 0 || !SurfaceCellFromPoint(0, pose.position, &cell) ||
            !SurfaceContractSampleAt(world, cell, &sample) || sample.openSkyRadial <= 0 ||
            cell.radial < sample.openSkyRadial) return true;
        type = BLOCK_AIR;
    }
    if (context.bodyId == 0) {
        SurfaceAddress a;
        double fraction;
        Vector3 margin = {CAMERA_POINT_MARGIN, CAMERA_POINT_MARGIN, CAMERA_POINT_MARGIN};
        if (HomeTreeSweep(&pose, margin, (Vector3){0}, &fraction)) return true;
        if (SurfaceCellFromPoint(0, pose.position, &a) && HomeTreeOwnsLog(a, type)) return false;
    }
    float height = BlockCollisionHeight(type);
    if (height <= 0.0f) return false;
    float offset = position.y - floorf(position.y);
    if (offset > CAMERA_POINT_MARGIN && offset < height - CAMERA_POINT_MARGIN)
        return true;
    // An internal face between two filled cells has no exposed margin.
    if (offset > CAMERA_POINT_MARGIN && height < 1.0f) return false;
    float step = offset <= CAMERA_POINT_MARGIN ? -1.0f : 1.0f;
    if (position.y + step >= SURFACE_MAX_Y_EXCLUSIVE) return false;
    SurfaceVector other = SurfaceVectorAdd(pose.position, SurfaceVectorScale(
        SurfaceVectorNormalize(pose.position), step));
    BlockType adjacent;
    if (!WorldCubeBlockAtPoint(context.bodyId, other, &adjacent)) return false;
    return step < 0 ? BlockCollisionHeight(adjacent) >= 1.0f
                    : BlockCollisionHeight(adjacent) > CAMERA_POINT_MARGIN;
}

static bool LegacyPointInsideSolid(Vector3 position)
{
    if (!PointIsFinite(position)) return true;
    int x = (int)floorf(position.x);
    int y = (int)floorf(position.y);
    int z = (int)floorf(position.z);
    BlockType type = GetBlockAt(x, y, z);
    float top;
    if (type == BLOCK_STONE_STAIRS || type == BLOCK_WOOD_STAIRS) {
        float zFraction = position.z - (float)z;
        int step = (int)floorf(zFraction * 3.0f);
        if (step < 0) step = 0;
        if (step > 2) step = 2;
        top = (float)y + (float)(step + 1) / 3.0f;
    } else {
        float height = BlockCollisionHeightAt(x, y, z);
        if (height <= 0.0f) return false;
        top = (float)y + height;
    }
    return position.y > (float)y + CAMERA_POINT_MARGIN &&
           position.y < top - CAMERA_POINT_MARGIN;
}

bool WorldMonumentDistance(Vector3 origin, Vector3 direction, float limit, float *distance)
{
    const MonumentAtlas *atlas = SurfaceContractMonuments(WorldCurrentSurfaceContract());
    if (!distance || !atlas) return false;
    WorldSurfaceContext ctx = WorldCurrentSurfaceContext();
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(
        (double)ctx.originX + origin.x,(double)ctx.originZ + origin.z);
    SurfacePose pose;
    SurfaceBasis basis;
    if (!SurfacePoseFromGeographic(ctx.bodyId,projection.longitude,projection.latitude,
                                   origin.y,0,0,&pose) || !SurfacePoseBasis(&pose,&basis)) return false;
    SurfaceVector ray = SurfaceVectorSubtract(SurfacePointFromLocal(&basis,direction),pose.position);
    double d;
    if (!MonumentRay(atlas,pose.position,ray,limit,&d)) return false;
    *distance = (float)d;
    return true;
}

bool WorldPointInsideSolid(Vector3 position)
{
    if (WorldIsSurfaceActive() &&
        SurfaceContractSupportsPhysicalPose(WorldCurrentSurfaceContract())) {
        return CubePointInsideSolid(position);
    }
    return LegacyPointInsideSolid(position);
}
