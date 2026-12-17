#include "app/game_runtime.h"
#include "ecology/entity.h"
#include "gameplay/camera_distance.h"
#include "gameplay/ship.h"
#include "space/space_chunks.h"
#include "space/space_runtime.h"
#include "space/space_state.h"
#include "world/chunks.h"
#include <math.h>
#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"
#include "world/nether.h"
#include "world/world_state.h"
#include "world/world_environment.h"

void GameRequestWorldStreaming(Vector3 position, Vector3 velocity,
                               int effectiveRenderDistance,
                               unsigned coverageBudget)
{
    if (!WorldIsSurfaceActive()) return;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    if (SurfaceContractSupportsPhysicalCoverage(contract)) {
        SurfaceAddress playerCell = SurfaceAddressAtWorld(
            position.x, position.z, (int)floorf(position.y));
        SurfaceCoverageStatus status;
        (void)SurfaceContractCoverageUpdate(
            contract, playerCell,
            (double)effectiveRenderDistance * CHUNK_SIZE,
            coverageBudget, &status);
        ChunksUpdateLodTargets(position, true);
        return;
    }
    ChunkStreamingRequest request = {
        .position = position,
        .velocity = velocity,
        .effectiveRenderDistance = effectiveRenderDistance,
        .maxPreloadChunks = ShipIsDriving()
            ? CHUNK_PRELOAD_SHIP_MAX_DISTANCE
            : CHUNK_PRELOAD_WALK_MAX_DISTANCE
    };
    UpdateChunks(&request);
}

int GameUpdateWorldStreaming(GameRuntime *game, bool *localWorldActive)
{
    Vector3 focus = game->photoActive ? game->camera.position : game->player.position;
    Vector3 velocity = game->photoActive ? (Vector3){0} : game->player.velocity;
    float eyeHeight = game->photoActive ? focus.y : focus.y + EYE_HEIGHT;
    int effectiveRenderDistance = CameraStreamingDistanceForHeight(eyeHeight);
    *localWorldActive = WorldIsSurfaceActive();
    uint32_t currentEntityDimension = WorldCurrentSurfaceId();
    if (*localWorldActive != game->entitiesWorldActive ||
        (*localWorldActive &&
         currentEntityDimension != game->entitiesWorldDimension)) {
        EntitiesClear();
        game->evolutionScanLocked = false;
        game->evolutionLockedOrganismId = 0u;
        game->entitiesWorldActive = *localWorldActive;
        game->entitiesWorldDimension = currentEntityDimension;
    }
    if (*localWorldActive) {
        GameRequestWorldStreaming(focus, velocity, effectiveRenderDistance, 8u);
        if (WorldCurrentDimensionAt(eyeHeight) == WORLD_DIMENSION_NETHER) {
            UpdateNetherChunks(focus, effectiveRenderDistance, 4);
        }
        return effectiveRenderDistance;
    }
    if (WorldCurrentDimension() != WORLD_DIMENSION_PLANET) {
        SpaceProcessFinishedGenJobs();
        int spaceGenPerFrame = 2;
        if (ShipIsDriving()) {
            spaceGenPerFrame = ShipIsHighSpeedTransit()
                                   ? 16
                                   : (ShipIsCruising() ? 12 : 4);
        }
        UpdateSpaceChunks(game->player.position, effectiveRenderDistance,
                          spaceGenPerFrame);
        SpaceUpdateSolarGlow(game->player.position);
    }
    return effectiveRenderDistance;
}
