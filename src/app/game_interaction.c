#include "raylib.h"
#include "raymath.h"

#include "app/game_interaction.h"
#include "app/game_geology.h"
#include "core/game_notice.h"
#include "presentation/album_ui.h"
#include "presentation/audio.h"
#include "gameplay/discovery.h"
#include "ecology/ecology.h"
#include "ecology/entity.h"
#include "ecology/evolution_catalog.h"
#include "world/fluid.h"
#include "app/game_runtime.h"
#include "gameplay/interaction.h"
#include "gameplay/ship_docking.h"
#include "gameplay/player_actor.h"
#include "gameplay/player_motion.h"
#include "app/game_ui_input.h"
#include "gameplay/player_state.h"
#include "gameplay/inventory.h"
#include "presentation/particles.h"
#include "gameplay/player.h"
#include "presentation/render.h"
#include "space/space_query.h"
#include "space/space_state.h"
#include "world/terrain.h"
#include "world/weather.h"
#include "world/world_state.h"
#include "world/block_types.h"
#include "world/block_edits.h"
#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"
#include "world/world_environment.h"

#include <math.h>

bool GameInteractionObserveEvolutionInfo(const EntityEvolutionDebugInfo *info)
{
    if (!info || !info->valid) return false;
    EvolutionCatalogObservation observation = {
        .worldSeed = PlanetWorldIsActive() ? PlanetWorldSeed() : WorldGetSeed(),
        .surfaceId = EcologyWorldSurfaceId(),
        .x = (int)floorf(info->positionX),
        .z = (int)floorf(info->positionZ),
        .organismId = info->organismId,
        .lineageId = info->lineageId,
        .speciesId = info->speciesId,
        .motherId = info->motherId,
        .fatherId = info->fatherId,
        .genome = info->genome,
        .phenotype = info->phenotype
    };
    return EvolutionCatalogObserve(&observation);
}

void GameInteractionQueueDebugMouse(GameRuntime *game, bool right)
{
    if (!game || game->screen != SCREEN_PLAYING) return;
    if (right) {
        game->debugMouseRightPressed = true;
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL mouse right queued\n");
        GameDebugTraceEvent(game, "mouse_right_queued");
        return;
    }
    game->debugMouseLeftPressed = true;
    game->debugLeftPressFrame = game->debugFrame;
    game->debugLeftHandleFrame = game->debugLeftSetBlockFrame = 0u;
    game->debugLeftMeshFrame = 0u;
    game->debugLeftMeshPending = false;
    game->debugLeftHasAddress = false;
    game->debugLeftAddress = (WorldBlockAddress){ 0 };
    DebugControlReply(&game->debugControl, "DEBUG_CONTROL mouse left "
                      "queued frame=%llu\n",
                      (unsigned long long)game->debugLeftPressFrame);
    GameDebugTraceEvent(game, "mouse_left_queued");
}

static void GamePrioritizeInteractionMesh(GameInteractionContext *context,
                                          int x, int y, int z)
{
    context->meshPriority = true;
    context->meshPriorityHasAddress = false;
    context->meshPriorityX = x;
    context->meshPriorityY = y;
    context->meshPriorityZ = z;
}

static void GamePrioritizeInteractionMeshAddress(
    GameInteractionContext *context, WorldBlockAddress address)
{
    context->meshPriority = true;
    context->meshPriorityHasAddress = true;
    context->meshPriorityAddress = address;
}

static int GameUpdateInteractionTargets(GameRuntime *game, bool inputBlocked,
                                        GameInteractionContext *context)
{
    *context = (GameInteractionContext){ 0 };
    int effectiveRenderDistance = CameraManagerRenderDistance(&game->cameras);
    const Camera3D *interactionCamera =
        CameraManagerInteractionCamera(&game->cameras);
    if (!interactionCamera) interactionCamera = &game->camera;
    Vector3 aimEye = interactionCamera->position;
    if (!WorldIsSpaceActive()) {
        aimEye = (Vector3){
            game->player.position.x,
            game->player.position.y + EYE_HEIGHT,
            game->player.position.z
        };
    }
    Vector3 aimDir = Vector3Normalize(
        Vector3Subtract(interactionCamera->target, interactionCamera->position));
    context->hit = RaycastBlocksFiltered(aimEye, aimDir, REACH_DISTANCE,
                                          RAYCAST_BLOCK_SOLID);
    context->interactionHit = RaycastBlocksFiltered(
        aimEye, aimDir, REACH_DISTANCE, RAYCAST_BLOCK_ALL);
    context->entityHit = EntityRayHit(aimEye, aimDir, REACH_DISTANCE);
    if (!inputBlocked && !game->debugSimulate && IsKeyPressed(KEY_N)) {
        if (game->evolutionScanLocked) {
            game->evolutionScanLocked = false;
            game->evolutionLockedOrganismId = 0u;
            GameNoticePost("Evolution scan unlocked.");
        } else {
            EntityEvolutionDebugInfo scanInfo = { 0 };
            if (EntityEvolutionInspect(context->entityHit, &scanInfo)) {
                game->evolutionScanLocked =
                    GameInteractionObserveEvolutionInfo(&scanInfo);
                game->evolutionLockedOrganismId = game->evolutionScanLocked
                    ? scanInfo.organismId : 0u;
                GameNoticePost(game->evolutionScanLocked
                    ? "Evolution scan locked; species added to atlas."
                    : "Evolution scan failed.");
            } else {
                GameNoticePost("Aim at an evolvable organism to scan.");
            }
        }
    }
    if (HomeWorldSpaceFade(game->camera.position) > 0.05f) {
        if (ShipIsDriving() && WorldIsSpaceActive()) {
            context->haveAimBody = SpacePlanetNavigationPick(
                game->player.position, aimDir, &context->aimBody);
        } else {
            context->haveAimBody = SpaceBodyPick(
                aimEye, aimDir, &context->aimBody);
        }
    }
    context->hitParkedShip =
        context->hit.landedHull || (context->hit.hit && !context->hit.fine.revision &&
        ShipResolveParkedAt(context->hit.x, context->hit.y,
                            context->hit.z, &context->hitShip));
    return effectiveRenderDistance;
}

static bool GameCollectBlockAt(int x, int y, int z, BlockType type, bool *overlay)
{
    if (overlay) *overlay = false;
    GameGeologyCollection result = GameGeologyCollectAt(x, y, z, type);
    if (result != GAME_GEOLOGY_NO_DEPOSIT) {
        if (overlay) *overlay = true;
        return result == GAME_GEOLOGY_COLLECTED;
    }
    if (type == BLOCK_AIR || InventoryCount(type) >= INVENTORY_MAX_PER_BLOCK) return false;
    if (!SetBlock(x, y, z, BLOCK_AIR)) return false;
    return InventoryAdd(type, 1) == 1;
}

static BlockType GameHitBlockType(const HitResult *hit)
{
    if (!hit || !hit->hit) return BLOCK_AIR;
    if (hit->landedHull) return BLOCK_SPACESHIP;
    if (hit->fine.revision) return hit->fine.value.material;
    if (hit->hasAddress) {
        WorldCell cell;
        if (SurfaceContractCellRead(WorldCurrentSurfaceContract(),
                                    hit->address.at.surface, &cell)) {
            if (cell.block >= BLOCK_LANDSCAPE_PLANT_START && cell.block <= BLOCK_LANDSCAPE_END)
                return cell.block;
            if (cell.waterVolume > 0u) return BLOCK_WATER;
            if (cell.block != BLOCK_AIR) return cell.block;
        }
    }
    return GetBlockAt(hit->x, hit->y, hit->z);
}

static BlockType GameAddressBlockType(WorldBlockAddress address)
{
    WorldCell cell;
    if (!SurfaceContractCellRead(WorldCurrentSurfaceContract(),
                                 address.at.surface, &cell)) return BLOCK_AIR;
    if (cell.waterVolume > 0u) return BLOCK_WATER;
    return cell.block;
}

static bool GameExchangeBlock(BlockType type, bool collect)
{
    return collect ? InventoryAdd(type, 1) == 1 : InventoryConsume(type, 1);
}

static bool GameCollectHitBlock(const HitResult *hit, BlockType type,
                                bool *overlay)
{
    if (!hit || !hit->hit) return false;
    if (!hit->hasAddress) {
        return GameCollectBlockAt(hit->x, hit->y, hit->z, type, overlay);
    }
    if (hit->fine.revision)
        return WorldCollectHomeLog(hit->address.at.surface, type, GameExchangeBlock);
    SurfaceMapCell canonical;
    if (SurfaceAddressCanonicalMapCell(hit->address.at.surface, &canonical)) {
        GameGeologyCollection result = GameGeologyCollectAt(
            canonical.x - WorldSurfaceMapOriginX(),
            hit->address.at.surface.radial,
            canonical.z - WorldSurfaceMapOriginZ(), type);
        if (result != GAME_GEOLOGY_NO_DEPOSIT) {
            if (overlay) *overlay = true;
            return result == GAME_GEOLOGY_COLLECTED;
        }
    }
    if (type == BLOCK_AIR || InventoryCount(type) >= INVENTORY_MAX_PER_BLOCK) {
        return false;
    }
    // Water lives in a separate volume channel, not in the block slot.
    if (type != BLOCK_WATER)
        return WorldCollectCubeBlock(hit->address, type, GameExchangeBlock);
    if (!SurfaceContractCellWrite(WorldCurrentSurfaceContract(),
                                  hit->address.at.surface,
                                  (WorldCell){ BLOCK_AIR, 0u })) return false;
    return InventoryAdd(type, 1) == 1;
}

#ifdef GAME_INTERACTION_TESTING
bool GameInteractionTestCollectBlockAt(int x, int y, int z, BlockType type)
{
    return GameCollectBlockAt(x, y, z, type, NULL);
}
#endif

static void GameHandleLeftInteraction(
    GameRuntime *game, bool inputBlocked,
    GameInteractionContext *context)
{
    bool debugLeftPressed = game->debugMouseLeftPressed;
    bool leftPressed = debugLeftPressed ||
        (!game->debugSimulate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
    if (debugLeftPressed) {
        game->debugMouseLeftPressed = false;
        game->debugLeftHandleFrame = game->debugFrame;
    }

    if (!inputBlocked && context->interactionHit.hit &&
        GameHitBlockType(&context->interactionHit) == BLOCK_WATER &&
        leftPressed) {
        if (InventoryCount(BLOCK_WATER) >= INVENTORY_MAX_PER_BLOCK) {
            GameNoticePost("Inventory full: Water");
        } else if (FluidTryCollectUnit(
                       context->interactionHit.x, context->interactionHit.y,
                       context->interactionHit.z)) {
            if (context->interactionHit.hasAddress) {
                GamePrioritizeInteractionMeshAddress(
                    context, context->interactionHit.address);
            } else {
                GamePrioritizeInteractionMesh(
                    context, context->interactionHit.x,
                    context->interactionHit.y, context->interactionHit.z);
            }
            InventoryAdd(BLOCK_WATER, 1);
            AudioPlayPick();
            GameNoticePost(TextFormat(
                "Collected Water (%d)", InventoryCount(BLOCK_WATER)));
        } else {
            GameNoticePost("Need 255 connected water volume to collect.");
        }
    } else if (!inputBlocked && context->hit.fine.revision && !context->hit.hasAddress && leftPressed) {
        /* Debug samples are editable, but never grant inventory. */
        unsigned count = SubvoxelSceneCut(context->hit.fine, true);
        if (count) AudioPlayBreak();
        if (debugLeftPressed) DebugControlReply(&game->debugControl,
            "DEBUG_CONTROL mouse left subvoxel removed=%u owner=%u\n",
            count, context->hit.fine.value.owner);
    } else if (!inputBlocked && context->entityHit >= 0 && leftPressed) {
        float harvestDaylight = 0.0f;
        float harvestSunset = 0.0f;
        PlanetLightState harvestLight = { 0 };
        if (!PlanetWorldLightStateAt(game->player.position, &harvestLight)) {
            DayNightFactors(game->dayTime, &harvestDaylight, &harvestSunset);
        } else {
            harvestDaylight = harvestLight.daylight;
        }
        EntityKill(context->entityHit, ENTITY_DEATH_PLAYER,
                   harvestDaylight);
    } else if (!inputBlocked && context->hitParkedShip && leftPressed) {
        if (context->hit.landedHull) {
            if (InventoryCount(BLOCK_SPACESHIP)<INVENTORY_MAX_PER_BLOCK && ShipStowDocked()) {
                InventoryAdd(BLOCK_SPACESHIP,1);
                AudioPlayPick();
            }
            return;
        }
        if (InventoryAdd(BLOCK_SPACESHIP, 1) > 0) {
            Vector3 center = {
                (float)context->hitShip.coreX +
                    (context->hitShip.legacy ? 0.5f : 1.0f),
                (float)context->hitShip.coreY + 0.5f,
                (float)context->hitShip.coreZ +
                    (context->hitShip.legacy ? 0.5f : 1.0f)
            };
            if (ShipRemoveParkedAt(context->hit.x, context->hit.y,
                                   context->hit.z, true)) {
                GamePrioritizeInteractionMesh(
                    context, context->hit.x, context->hit.y, context->hit.z);
            }
            ParticlesEmitBurst(center, BlockBaseColor(BLOCK_SPACESHIP),
                               20, 3.0f, 0.7f);
            AudioPlayBreak();
        } else {
            GameNoticePost("Inventory full: Spaceship");
        }
    } else if (!inputBlocked && context->hit.hit && leftPressed &&
               WorldCanAccessBlockY(context->hit.y)) {
        BlockType brokenType = GameHitBlockType(&context->hit);
        PlanetPoi claimedPoi = { 0 };
        bool poiCore = PlanetPoiIsCore(context->hit.x, context->hit.y,
                                       context->hit.z);
        bool poiClaimed = PlanetPoiIsClaimed(context->hit.x, context->hit.y,
                                             context->hit.z);
        if (PlanetPoiTryClaim(context->hit.x, context->hit.y,
                              context->hit.z, &claimedPoi)) {
            ParticlesEmitBurst(
                (Vector3){ context->hit.x + 0.5f,
                           context->hit.y + 0.5f,
                           context->hit.z + 0.5f },
                BlockBaseColor(claimedPoi.rewardBlock), 24, 3.8f, 0.85f);
            AudioPlayBreak();
            GameNoticePost(TextFormat(
                "Survey complete: %s, +%d %s", claimedPoi.name,
                claimedPoi.rewardAmount,
                BlockName(claimedPoi.rewardBlock)));
        } else if (poiClaimed) {
            GameNoticePost("This discovery has already been catalogued.");
        } else if (!poiCore && brokenType != BLOCK_AIR &&
                   InventoryCount(brokenType) < INVENTORY_MAX_PER_BLOCK) {
            bool overlay = false;
            bool removed = GameCollectHitBlock(
                &context->hit, brokenType, &overlay);
            if (removed) {
                const BlockMaterial *material = BlockMaterialFor(brokenType);
                ParticlesEmitBurst(
                    (Vector3){ context->hit.x + 0.5f,
                               context->hit.y + 0.5f,
                               context->hit.z + 0.5f },
                    BlockBaseColor(brokenType), 16, BlockFragmentSpeed(material), 0.7f);
                AudioPlayFracture(material);
                if (!overlay) {
                    if (context->hit.hasAddress) {
                        GamePrioritizeInteractionMeshAddress(
                            context, context->hit.address);
                    } else {
                        GamePrioritizeInteractionMesh(
                            context, context->hit.x, context->hit.y,
                            context->hit.z);
                    }
                }
                if (overlay) GameNoticePost(TextFormat(
                    "Collected %s: %d blocks + %.1f%% toward next block",
                    BlockName(brokenType), InventoryCount(brokenType),
                    100.0 * InventoryRemainder(brokenType) / INVENTORY_VOLUME_PER_BLOCK));
            } else {
                GameNoticePost(overlay ? "This deposit must finish cooling before collection." :
                    "This material cannot be collected.");
            }
            if (removed && debugLeftPressed) {
                game->debugLeftSetBlockFrame = game->debugFrame;
                game->debugLeftMeshFrame = overlay ? game->debugFrame : 0u;
                game->debugLeftTargetX = context->hit.x;
                game->debugLeftTargetY = context->hit.y;
                game->debugLeftTargetZ = context->hit.z;
                game->debugLeftHasAddress = context->hit.hasAddress;
                game->debugLeftAddress = context->hit.hasAddress
                    ? context->hit.address : (WorldBlockAddress){ 0 };
                game->debugLeftMeshPending = !overlay;
                GameDebugTraceEvent(game, "mouse_left_set_block");
            }
        } else if (!poiCore && brokenType != BLOCK_AIR) {
            GameNoticePost(
                TextFormat("Inventory full: %s", BlockName(brokenType)));
        }
    }
}

static void GamePreparePlacement(GameRuntime *game, bool inputBlocked,
                                 GameInteractionContext *context)
{
    context->placeX = 0;
    context->placeY = 0;
    context->placeZ = 0;
    context->hasPlaceAddress = false;
    context->canPlace = false;
    context->placementDirection = ShipDirectionFromYaw(game->player.yaw);
    if (context->hit.landedHull) return;
    if (!inputBlocked && context->hit.hit && (!context->hit.fine.revision || context->hit.hasAddress)) {
        if (context->hit.hasAddress) {
            WorldBlockAddress place;
            if (WorldBlockNeighbor(context->hit.address,
                                   context->hit.enteringSide,
                                   &place, NULL)) {
                context->hasPlaceAddress = true;
                context->placeAddress = place;
                context->placeY = place.at.surface.radial;
                SurfaceMapCell canonical;
                if (SurfaceAddressCanonicalMapCell(place.at.surface,
                                                   &canonical)) {
                    WorldSurfaceContext surface = WorldCurrentSurfaceContext();
                    context->placeX = canonical.x - surface.originX;
                    context->placeZ = canonical.z - surface.originZ;
                } else {
                    context->placeX = context->hit.x + context->hit.nx;
                    context->placeZ = context->hit.z + context->hit.nz;
                }
            }
        }
        if (!context->hasPlaceAddress) {
            context->placeX = context->hit.x + context->hit.nx;
            context->placeY = context->hit.y + context->hit.ny;
            context->placeZ = context->hit.z + context->hit.nz;
        }
        if (game->hotbar[game->selectedIndex] == BLOCK_SPACESHIP) {
            ActorBody ship = PlayerActorBody(&game->player);
            if (InventoryCount(BLOCK_SPACESHIP)<=0) return;
            if (WorldFlightActive()) {
                context->showHull=context->hasPlaceAddress && !WorldLandedHull() && !ShipIsDriving();
                context->canPlace=context->showHull &&
                    ShipDeploySurface(context->placeAddress.at.surface,&ship,false,&context->hullPreview);
            } else {
                context->canPlace=ShipCanPlaceParked(context->placeX,context->placeY,context->placeZ,
                                                      context->placementDirection,&ship);
            }
        } else {
            BlockType selectedType = game->hotbar[game->selectedIndex];
            BlockType targetType = context->hasPlaceAddress
                ? GameAddressBlockType(context->placeAddress)
                : GetBlockAt(context->placeX, context->placeY, context->placeZ);
            bool targetAvailable = targetType == BLOCK_AIR ||
                (WorldIsSurfaceActive() && targetType == BLOCK_WATER);
            context->canPlace =
                InventoryCount(game->hotbar[game->selectedIndex]) > 0 &&
                targetAvailable &&
                WorldBlockRegionAt(context->placeY) !=
                    WORLD_BLOCK_REGION_NONE &&
                (selectedType == BLOCK_WATER ||
                 !BlockWouldOverlapPlayer(
                     context->placeX, context->placeY, context->placeZ,
                     selectedType, game->player.position));
            if (selectedType == BLOCK_WATER) {
                context->canPlace =
                    context->canPlace && WorldIsSurfaceActive() &&
                    WorldBlockRegionAt(context->placeY) ==
                        WORLD_BLOCK_REGION_SURFACE;
            }
        }
    }
}

static void GameOpenAlbumFromWorld(GameRuntime *game)
{
    if (WeatherGetCurrent() == WEATHER_RAIN) {
        game->albumRainSuspended = true;
        AudioSetRain(false);
    }
    AlbumUiOpen();
    game->albumOpen = true;
    GameHaltOnFootForUi(game);
    game->cursorReleased = false;
    GameWindowCaptureCursor(game->windowMode, false);
}

static void GameUseNetherPortal(GameRuntime *game)
{
    Vector3 landing = game->player.position;
    bool entering = !WorldNetherIsActive();
    WorldSetNetherActive(entering);
    bool foundLanding = false;
    if (entering) {
        landing.y = -46.0f;
        foundLanding = PlayerFindLandingSpot(
            landing, NETHER_LAYER_Y + 1, NETHER_LAYER_TOP - 1, &landing);
        GameNoticePost("Entered the Nether.");
    } else {
        float groundY = (float)WorldSurfaceHeightAt(
            (int)floorf(game->player.position.x),
            (int)floorf(game->player.position.z));
        landing.y = groundY + 3.0f;
        int landingMinY = (int)floorf(landing.y) -
                          PLAYER_LANDING_SEARCH_DEPTH;
        if (landingMinY < WorldSurfaceMinY()) {
            landingMinY = WorldSurfaceMinY();
        }
        foundLanding = PlayerFindLandingSpot(
            landing, landingMinY, WorldSurfaceMaxYExclusive() - 1, &landing);
        GameNoticePost("Back to the surface.");
    }
    if (!foundLanding) {
        WorldSetNetherActive(!entering);
        GameNoticePost("Portal destination is obstructed.");
        return;
    }
    PlayerPlaceAt(&game->player, landing, Vector3Zero(), game->player.yaw,
                  game->player.pitch, false, false);
    game->wasInSpace = false;
}

static bool GameToggleAccessBlock(const HitResult *hit,
                                  BlockType currentType,
                                  BlockType closedType,
                                  BlockType openType)
{
    BlockType replacement = currentType == closedType ? openType : closedType;
    AudioPlayPlace();
    if (hit->hasAddress) {
        return SurfaceContractCellWrite(WorldCurrentSurfaceContract(),
                                        hit->address.at.surface,
                                        WorldCellFromLegacyBlock(replacement));
    }
    return SetBlock(hit->x, hit->y, hit->z, replacement);
}

static bool GamePlaceSelectedBlock(GameRuntime *game,
                                   const GameInteractionContext *context)
{
    BlockType placedType = game->hotbar[game->selectedIndex];
    if (placedType == BLOCK_SPACESHIP) {
        if (InventoryConsume(placedType, 1)) {
            ActorBody owner = PlayerActorBody(&game->player);
            bool placed = WorldFlightActive() ?
                context->hasPlaceAddress &&
                    ShipDeploySurface(context->placeAddress.at.surface,&owner,true,NULL) :
                ShipPlaceParked(context->placeX, context->placeY, context->placeZ,
                                context->placementDirection, true);
            if (!placed) {
                InventoryAdd(placedType, 1);
                GameNoticePost("Find level ground with space for the whole ship.");
            } else {
                ParticlesEmitBurst(
                    (Vector3){ context->placeX + 1.0f,
                               context->placeY + 0.5f,
                               context->placeZ + 1.0f },
                    BlockBaseColor(placedType), 16, 2.5f, 0.6f);
                AudioPlayPlace();
                return true;
            }
        }
    } else if (placedType == BLOCK_WATER) {
        if (InventoryConsume(placedType, 1)) {
            if (!FluidTryDepositUnit(context->placeX, context->placeY,
                                     context->placeZ)) {
                InventoryAdd(placedType, 1);
                GameNoticePost(
                    "Water needs 255 free loaded neighbor volume.");
            } else {
                ParticlesEmitBurst(
                    (Vector3){ context->placeX + 0.5f,
                               context->placeY + 0.5f,
                               context->placeZ + 0.5f },
                    BlockBaseColor(placedType), 8, 2.0f, 0.5f);
                AudioPlayPlace();
                return true;
            }
        }
    } else if (InventoryConsume(placedType, 1)) {
        bool placed = context->hasPlaceAddress
            ? SurfaceContractCellWrite(WorldCurrentSurfaceContract(),
                context->placeAddress.at.surface,
                WorldCellFromLegacyBlock(placedType))
            : SetBlock(context->placeX, context->placeY, context->placeZ,
                       placedType);
        if (!placed) {
            InventoryAdd(placedType, 1);
            GameNoticePost(
                "Cannot place block: water has no loaded escape volume.");
        } else {
            ParticlesEmitBurst(
                (Vector3){ context->placeX + 0.5f,
                           context->placeY + 0.5f,
                           context->placeZ + 0.5f },
                BlockBaseColor(placedType), 8, 2.0f, 0.5f);
            AudioPlayPlace();
            return true;
        }
    }
    return false;
}

static bool GameTryEnterShip(GameRuntime *game, const HitResult *hit)
{
    if (!game || !hit || ShipIsDriving()) return false;
    ActorBody ship = PlayerActorBody(&game->player);
    if (!ShipTryEnter(hit->x, hit->y, hit->z, &ship)) return false;
    PlayerApplyActorBody(&game->player, &ship);
    return true;
}

static void GameHandleRightInteraction(
    GameRuntime *game, bool inputBlocked,
    GameInteractionContext *context)
{
    bool debugRightPressed = game->debugMouseRightPressed;
    bool rightPressed = debugRightPressed ||
        (!game->debugSimulate && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT));
    if (debugRightPressed) game->debugMouseRightPressed = false;
    if (inputBlocked || !context->hit.hit || !rightPressed) {
        return;
    }
    if (context->hit.fine.revision && !context->hit.hasAddress) {
        unsigned count = SubvoxelSceneCut(context->hit.fine, false);
        if (count) AudioPlayBreak();
        if (debugRightPressed) DebugControlReply(&game->debugControl,
            "DEBUG_CONTROL mouse right subvoxel removed=%u owner=%u\n",
            count, context->hit.fine.value.owner);
        return;
    }
    BlockType targetType = GameHitBlockType(&context->hit);
    if (targetType == BLOCK_ALBUM) {
        GameOpenAlbumFromWorld(game);
    } else if (context->hitParkedShip) {
        if (!GameTryEnterShip(game,&context->hit))
            GameNoticePost("Check the hull for obstructions.");
    } else if (targetType == BLOCK_NETHER_PORTAL) {
        GameUseNetherPortal(game);
    } else if (targetType == BLOCK_DOOR || targetType == BLOCK_DOOR_OPEN) {
        if (GameToggleAccessBlock(&context->hit, targetType, BLOCK_DOOR,
                                  BLOCK_DOOR_OPEN)) {
            if (context->hit.hasAddress) {
                GamePrioritizeInteractionMeshAddress(
                    context, context->hit.address);
            } else {
                GamePrioritizeInteractionMesh(
                    context, context->hit.x, context->hit.y, context->hit.z);
            }
        }
    } else if (targetType == BLOCK_FENCE_GATE ||
               targetType == BLOCK_FENCE_GATE_OPEN) {
        if (GameToggleAccessBlock(&context->hit, targetType,
                                  BLOCK_FENCE_GATE, BLOCK_FENCE_GATE_OPEN)) {
            if (context->hit.hasAddress) {
                GamePrioritizeInteractionMeshAddress(
                    context, context->hit.address);
            } else {
                GamePrioritizeInteractionMesh(
                    context, context->hit.x, context->hit.y, context->hit.z);
            }
        }
    } else if (context->canPlace) {
        if (GamePlaceSelectedBlock(game, context)) {
            if (context->hasPlaceAddress) {
                GamePrioritizeInteractionMeshAddress(
                    context, context->placeAddress);
            } else {
                GamePrioritizeInteractionMesh(
                    context, context->placeX, context->placeY,
                    context->placeZ);
            }
        }
    } else if (game->hotbar[game->selectedIndex] == BLOCK_SPACESHIP &&
               InventoryCount(BLOCK_SPACESHIP) > 0) {
        GameNoticePost("Find level ground with space for the whole ship.");
    }
}

static void GameHandleMiddlePick(GameRuntime *game, bool inputBlocked,
                                 const GameInteractionContext *context)
{
    if (game->debugSimulate || inputBlocked || !context->hit.hit ||
        !IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) {
        return;
    }
    BlockType picked = GameHitBlockType(&context->hit);
    if (!context->hit.fine.revision && ShipResolveParkedAt(context->hit.x, context->hit.y,
                            context->hit.z, NULL)) {
        picked = BLOCK_SPACESHIP;
    }
    if (picked != BLOCK_AIR && IsValidBlockType(picked)) {
        game->hotbar[game->selectedIndex] = picked;
        AudioPlayPick();
        GameNoticePost(TextFormat(
            "Picked %s (%d)", BlockName(picked), InventoryCount(picked)));
    }
}

int GameUpdateInteractions(GameRuntime *game, bool inputBlocked,
                           GameInteractionContext *context)
{
    int effectiveRenderDistance = GameUpdateInteractionTargets(
        game, inputBlocked, context);
    GameHandleLeftInteraction(game, inputBlocked, context);
    GamePreparePlacement(game, inputBlocked, context);
    GameHandleRightInteraction(game, inputBlocked, context);
    GameHandleMiddlePick(game, inputBlocked, context);
    return effectiveRenderDistance;
}
