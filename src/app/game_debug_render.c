#define _POSIX_C_SOURCE 200809L
#include "world/subvoxel_scene.h"
#include "presentation/render_lod_live.h"
#include "presentation/render_horizon.h"
#include "app/game_debug_render.h"

#include "app/game_runtime.h"
#include "gameplay/interaction.h"
#include "gameplay/player.h"
#include "gameplay/player_motion.h"
#include "gameplay/player_state.h"
#include "world/flora_taxa.h"
#include "world/block_edits.h"
#include "world/block_types.h"
#include "world/chunks.h"
#include "world/surface_contract.h"
#include "world/world_surface_snapshot.h"
#include "presentation/world_renderer.h"
#include "presentation/micro_rock.h"

#include "raymath.h"
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void RenderCommandError(GameRuntime *game, const char *reason)
{
    game->debugCommandFailed = true;
    snprintf(game->debugCommandFailure, sizeof(game->debugCommandFailure),
             "%s", reason);
}

// The DSL never accepts a filename. Each debug process owns its working directory.
static const char worldFile[] = "world.frag", waterFile[] = "water.frag";

static bool ExportFragment(const char *path, const char *source)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    size_t length = strlen(source);
    bool ok = write(fd, source, length) == (ssize_t)length;
    if (close(fd) != 0) ok = false;
    if (!ok) unlink(path);
    return ok;
}

static char *ReadFragment(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return NULL;
    struct stat info;
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) ||
        info.st_size <= 0 || info.st_size > 256 * 1024) {
        close(fd);
        return NULL;
    }
    size_t size = (size_t)info.st_size;
    char *source = malloc(size + 1);
    // Reject truncated, growing or binary files before handing anything to GL.
    bool ok = source && read(fd, source, size + 1) == (ssize_t)size &&
              !memchr(source, '\0', size);
    if (close(fd) != 0 || !ok) {
        free(source);
        return NULL;
    }
    source[size] = '\0';
    return source;
}

static const char *ApplyShaderAction(DebugShaderAction action)
{
    if (action == DEBUG_SHADER_BUILTIN) return WorldRendererSetShaderPreview(NULL);
    if (action == DEBUG_SHADER_EXPORT) {
        WorldShaderSources sources = WorldRendererBuiltinSources();
        if (!ExportFragment(worldFile, sources.world)) return "shader_export_world";
        if (!ExportFragment(waterFile, sources.water)) {
            unlink(worldFile);
            return "shader_export_water";
        }
        return NULL;
    }
    char *world = ReadFragment(worldFile);
    if (!world) return "shader_read_world";
    char *water = ReadFragment(waterFile);
    const char *error = water ? WorldRendererSetShaderPreview(&(WorldShaderSources){world, water})
                              : "shader_read_water";
    free(water);
    free(world);
    return error;
}

static const char *RenderFloraKindName(FloraStructureKind kind)
{
    switch (kind) {
    case FLORA_STRUCTURE_ALIEN_CANOPY: return "alien_canopy";
    case FLORA_STRUCTURE_CRYSTAL: return "crystal";
    case FLORA_STRUCTURE_SPORE: return "spore";
    case FLORA_STRUCTURE_THERMAL_VENT: return "thermal_vent";
    case FLORA_STRUCTURE_HOME_TREE: return "home_tree";
    }
    return "unknown";
}

static const char *RenderFloraTaxonName(FloraTaxonId id)
{
    const FloraTaxon *taxon = FloraTaxonAt(id);
    return taxon ? taxon->commonName : "none";
}

static const Chunk *RenderFloraOwnerChunk(int x, int y, int z,
                                          BlockType block, int *outOwner)
{
    if (outOwner) *outOwner = -1;
    const Chunk *chunks = ChunksView();
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        const Chunk *chunk = &chunks[index];
        if (!chunk->loaded) continue;
        int owner = ChunkFloraStructureOwnerAtBlock(chunk, x, y, z, block);
        if (owner < 0) continue;
        if (outOwner) *outOwner = owner;
        return chunk;
    }
    return NULL;
}

static void RenderPick(GameRuntime *game)
{
    int screenX = game->debugControl.renderPickX;
    int screenY = game->debugControl.renderPickY;
    int screenWidth = GetScreenWidth();
    int screenHeight = GetScreenHeight();
    game->renderPickActive = true;
    game->renderPickHit = false;
    game->renderPickLiquid = false;
    game->renderPickBlock = BLOCK_AIR;
    game->renderPickFlora = false;
    game->renderPickFloraRoot = (Vector3){ 0 };
    game->renderPickFloraKind = FLORA_STRUCTURE_ALIEN_CANOPY;
    game->renderPickFloraTaxon = FLORA_TAXON_COUNT;
    game->renderPickPosition = (Vector3){ 0 };
    game->renderPickNormal = (Vector3){ 0 };
    game->renderPickDistance = 0.0f;
    game->renderPickHasAddress = false;
    game->renderPickAddress = (WorldBlockAddress){ 0 };
    game->renderPickScreenX = screenX;
    game->renderPickScreenY = screenY;
    if (screenX < 0 || screenY < 0 || screenX >= screenWidth ||
        screenY >= screenHeight) {
        RenderCommandError(game, "render_pick_out_of_bounds");
        DebugControlReply(
            &game->debugControl,
            "DEBUG_CONTROL render pick error reason=out_of_bounds "
            "screen=%d,%d viewport=%d,%d\n",
            screenX, screenY, screenWidth, screenHeight);
        return;
    }

    // Unproject in a camera-centred frame. Inverting the view matrix
    // with the full world translation can lose the subpixel ray offset.
    Camera3D camera = game->camera;
    camera.target = Vector3Subtract(camera.target, camera.position);
    camera.position = (Vector3){0};
    Ray ray = GetScreenToWorldRay((Vector2){ (float)screenX, (float)screenY }, camera);
    ray.position = Vector3Add(ray.position, game->camera.position);
    float maxDistance = (float)(MAX_RENDER_DISTANCE_CHUNKS * CHUNK_SIZE +
                                CHUNK_SIZE * 2);
    HitResult hit = RaycastBlocksFiltered(
        ray.position, ray.direction, maxDistance, RAYCAST_BLOCK_ALL);
    game->renderPickRayOrigin = ray.position;
    game->renderPickRayDirection = ray.direction;
    game->renderPickHit = hit.hit;
    if (hit.hit) {
        game->renderPickHasAddress = hit.hasAddress;
        game->renderPickAddress = hit.address;
        game->renderPickPosition = (Vector3){
            (float)hit.x, (float)hit.y, (float)hit.z
        };
        game->renderPickNormal = (Vector3){
            (float)hit.nx, (float)hit.ny, (float)hit.nz
        };
        game->renderPickDistance = hit.distance;
        WorldCell pickedCell;
        if (hit.landedHull) {
            game->renderPickBlock = BLOCK_SPACESHIP;
        } else if (hit.fine.revision) {
            game->renderPickBlock = hit.fine.value.material;
        } else if (hit.hasAddress &&
            SurfaceContractCellRead(WorldCurrentSurfaceContract(),
                                    hit.address.at.surface, &pickedCell)) {
            game->renderPickBlock = pickedCell.waterVolume > 0u
                ? BLOCK_WATER : pickedCell.block;
        } else {
            game->renderPickBlock = GetBlockAt(hit.x, hit.y, hit.z);
        }
        game->renderPickLiquid = IsLiquidBlock(game->renderPickBlock);
        int owner = -1;
        const Chunk *chunk = hit.hasAddress
            ? ChunkFloraStructureOwnerChunkAtCubeCell(
                  hit.address.at.surface, game->renderPickBlock, &owner)
            : (hit.fine.revision || hit.landedHull) ? NULL : RenderFloraOwnerChunk(
                  hit.x, hit.y, hit.z, game->renderPickBlock, &owner);
        if (chunk && owner >= 0) {
            const FloraStructureInstance *structure =
                &chunk->floraStructures[owner];
            game->renderPickFlora = true;
            game->renderPickFloraRoot = (Vector3){
                (float)structure->rootX,
                (float)structure->groundY,
                (float)structure->rootZ
            };
            game->renderPickFloraKind = structure->kind;
            game->renderPickFloraTaxon = (FloraTaxonId)structure->taxonId;
        }
    }
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL render pick ok screen=%d,%d viewport=%d,%d "
        "ray_origin=%.3f,%.3f,%.3f ray_direction=%.6f,%.6f,%.6f "
        "hit=%d position=%d,%d,%d normal=%d,%d,%d distance=%.3f "
        "block=\"%s\" block_id=%d liquid=%d flora=%d flora_kind=%s "
        "flora_taxon=\"%s\" flora_root=%.3f,%.3f,%.3f max_distance=%.1f\n",
        screenX, screenY, screenWidth, screenHeight,
        ray.position.x, ray.position.y, ray.position.z,
        ray.direction.x, ray.direction.y, ray.direction.z,
        hit.hit ? 1 : 0,
        hit.x, hit.y, hit.z, hit.nx, hit.ny, hit.nz,
        game->renderPickDistance, BlockName(game->renderPickBlock),
        (int)game->renderPickBlock, game->renderPickLiquid ? 1 : 0,
        game->renderPickFlora ? 1 : 0,
        RenderFloraKindName(game->renderPickFloraKind),
        game->renderPickFlora ?
            RenderFloraTaxonName(game->renderPickFloraTaxon) : "none",
        game->renderPickFloraRoot.x, game->renderPickFloraRoot.y,
        game->renderPickFloraRoot.z,
        maxDistance);
}

/* The anchor is inside the tunnel wall at foot level. Keep the authored
 * anchor and step the observer back onto the clear edge of the plinth. */
static bool PlaceGallery(Player *player)
{
    Vector3 p = player->position;
    Vector2 map = { WorldSurfaceMapOriginX() + p.x, WorldSurfaceMapOriginZ() + p.z };
    SurfacePose anchor, observer;
    Vector3 forward = FlatForward(player->yaw), position;
    if (WorldCurrentDimension() != WORLD_DIMENSION_HOME ||
        !PlayerSurfacePoseFromLocal(p, &anchor) ||
        !SurfacePoseDisplace(&anchor, -1.8 * forward.x, -1.8 * forward.z, 0, &observer) ||
        !PlayerLocalFromSurfacePose(&observer, &position)) return false;
    if (PlayerOverlapsWorldWithOptions(position, true)) {
        if (!PlayerFindLandingSpot(position, (int)ceilf(p.y), (int)ceilf(p.y) + 6,
                                   &position)) return false;
    }
    if (!SubvoxelScenePlace(map, p.y, player->yaw)) return false;
    PlayerPlaceAt(player, position, (Vector3){0}, player->yaw, player->pitch, false, player->floating);
    PlayerResetRuntimeState(player);
    return true;
}

bool GameDebugRenderDispatch(GameRuntime *game, DebugControlCommand command)
{
    if (!game) return false;
    if (command == DEBUG_CONTROL_COMMAND_RENDER_PICK) {
        RenderPick(game);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_FAR) {
        ConfigureSurfaceHorizon(game->debugControl.farDistance, game->debugControl.farDetail);
        DebugControlReply(&game->debugControl, "DEBUG_CONTROL render far ok chunks=%d detail=%d\n",
                          game->debugControl.farDistance, game->debugControl.farDetail);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY) {
        DelayLiveLod(game->debugControl.lodDelayFrames);
        DebugControlReply(&game->debugControl, "DEBUG_CONTROL render lod delay ok frames=%d\n",
                          game->debugControl.lodDelayFrames);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL) {
        bool enabled = game->debugControl.subvoxelGallery;
        if (game->debugControl.subvoxelCarve) {
            const int *b = game->debugControl.subvoxelBox;
            unsigned n = SubvoxelSceneCarve((SubvoxelBox){ {b[0],b[1],b[2]}, {b[3],b[4],b[5]} });
            if (!n) RenderCommandError(game, "subvoxel_carve_failed");
            DebugControlReply(&game->debugControl, "DEBUG_CONTROL render subvoxel carve %s removed=%u\n",
                              n ? "ok" : "error", n);
            return true;
        }
        if (enabled && !PlaceGallery(&game->player)) {
            RenderCommandError(game, "subvoxel_gallery_unavailable");
            DebugControlReply(&game->debugControl, "DEBUG_CONTROL render subvoxel error reason=subvoxel_gallery_unavailable\n");
        } else {
            if (!enabled) SubvoxelSceneClear();
            DebugControlReply(&game->debugControl, "DEBUG_CONTROL render subvoxel ok enabled=%d\n", enabled);
        }
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_ROCK) {
        if (!MicroRockConfigure(game->debugControl.rock)) {
            RenderCommandError(game, "rock_experiment_unavailable");
            DebugControlReply(&game->debugControl, "DEBUG_CONTROL render rock error reason=rock_experiment_unavailable\n");
        } else {
            DebugControlReply(&game->debugControl, "DEBUG_CONTROL render rock ok count=%d\n",
                              game->debugControl.rock.count);
        }
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_DEBUG) {
        WorldRendererSetDebugMode(game->debugControl.renderDebugMode);
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL render debug ok mode=%s\n",
                          RenderDebugModeName(WorldRendererDebugMode()));
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_RENDER_SHADER) {
        DebugShaderAction action = game->debugControl.shaderAction;
        const char *error = ApplyShaderAction(action);
        if (error) RenderCommandError(game, error);
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL render shader %s action=%s active=%s revision=%u%s%s\n",
                          error ? "error" : "ok",
                          action == DEBUG_SHADER_EXPORT ? "export" :
                          action == DEBUG_SHADER_RELOAD ? "reload" : "builtin",
                          WorldRendererShaderPreviewActive() ? "preview" : "builtin",
                          WorldRendererShaderRevision(), error ? " reason=" : "", error ? error : "");
        return true;
    }
    return false;
}

static bool RenderDslNumber(DebugDslValue *outValue, double value)
{
    *outValue = (DebugDslValue){ .type = DEBUG_DSL_VALUE_NUMBER,
                                 .as.number = value };
    return true;
}

static bool RenderDslBool(DebugDslValue *outValue, bool value)
{
    *outValue = (DebugDslValue){ .type = DEBUG_DSL_VALUE_BOOL,
                                 .as.boolean = value };
    return true;
}

static bool RenderDslString(DebugDslValue *outValue, const char *value)
{
    *outValue = (DebugDslValue){ .type = DEBUG_DSL_VALUE_STRING,
                                 .as.string = value ? value : "none" };
    return true;
}

static bool RenderDslVec3(DebugDslValue *outValue, Vector3 value)
{
    *outValue = (DebugDslValue){ .type = DEBUG_DSL_VALUE_VEC3,
                                 .as.vec3 = { value.x, value.y, value.z } };
    return true;
}

bool GameDebugRenderDslResolve(GameRuntime *game, const char *name,
                               DebugDslValue *outValue)
{
    if (!game || !name || !outValue) return false;
    if (strncmp(name, "render.coverage.", 16u) == 0) {
        ChunkRenderCoverageStats coverage = ChunksGetRenderCoverageStats();
        const char *field = name + 16u;
#define RENDER_COVERAGE_NUMBER(fieldName, fieldValue) \
        if (strcmp(field, fieldName) == 0) \
            return RenderDslNumber(outValue, (fieldValue))
        if (strcmp(field, "saturated") == 0)
            return RenderDslBool(outValue, coverage.saturated);
        RENDER_COVERAGE_NUMBER("far_range", coverage.farRange);
        RENDER_COVERAGE_NUMBER("far_quality", coverage.farQuality);
        RENDER_COVERAGE_NUMBER("far_patches", coverage.farPatches);
        RENDER_COVERAGE_NUMBER("far_built", coverage.farBuilt);
        RENDER_COVERAGE_NUMBER("far_upload_limit", coverage.farUploadLimit);
        RENDER_COVERAGE_NUMBER("far_upload_budget_us", coverage.farUploadBudgetUs);
        RENDER_COVERAGE_NUMBER("far_upload_bytes", coverage.farUploadBytes);
        RENDER_COVERAGE_NUMBER("far_tickets", coverage.farTickets);
        RENDER_COVERAGE_NUMBER("far_resident", coverage.farResident);
        RENDER_COVERAGE_NUMBER("far_published", coverage.farPublished);
        RENDER_COVERAGE_NUMBER("far_cpu_tile_bytes", coverage.farCpuTileBytes);
        RENDER_COVERAGE_NUMBER("far_gpu_vertex_bytes", coverage.farGpuVertexBytes);
        RENDER_COVERAGE_NUMBER("far_pending", coverage.farPending);
        RENDER_COVERAGE_NUMBER("far_faces", coverage.farFaces);
        RENDER_COVERAGE_NUMBER("far_missing", coverage.farMissing);
        RENDER_COVERAGE_NUMBER("far_draws", coverage.farDraws);
        RENDER_COVERAGE_NUMBER("far_water", coverage.farWater);
        RENDER_COVERAGE_NUMBER("landscape_shadows", coverage.landscapeShadows);
        RENDER_COVERAGE_NUMBER("landscape_pending", coverage.landscapePending);
        RENDER_COVERAGE_NUMBER("landscape_triangles", coverage.landscapeTriangles);
        RENDER_COVERAGE_NUMBER("landscape_monuments", coverage.landscapeMonuments);
        RENDER_COVERAGE_NUMBER("far_edited", coverage.farEdited);
        RENDER_COVERAGE_NUMBER("far_cached", coverage.farCached);
        RENDER_COVERAGE_NUMBER("live_pending", coverage.livePending);
        RENDER_COVERAGE_NUMBER("live_requested", coverage.liveRequested);
        RENDER_COVERAGE_NUMBER("live_local", coverage.liveLocal);
        RENDER_COVERAGE_NUMBER("live_backup", coverage.liveBackup);
        RENDER_COVERAGE_NUMBER("live_held", coverage.liveHeld);
        RENDER_COVERAGE_NUMBER("live_changes", coverage.liveChanges);
        RENDER_COVERAGE_NUMBER("live_missing", coverage.liveMissing);
        RENDER_COVERAGE_NUMBER("live_duplicates", coverage.liveDuplicates);
        RENDER_COVERAGE_NUMBER("monument_draws", coverage.monumentDraws);
        RENDER_COVERAGE_NUMBER("monument_parts", coverage.monumentParts);
        RENDER_COVERAGE_NUMBER("monument_walk", coverage.monumentWalk);
        RENDER_COVERAGE_NUMBER("monument_shadows", coverage.monumentShadows);
        RENDER_COVERAGE_NUMBER("monument_missing", coverage.monumentMissing);
        RENDER_COVERAGE_NUMBER("frame_sequence", coverage.frameSequence);
        RENDER_COVERAGE_NUMBER("observation_sequence",
                               coverage.observationSequence);
        RENDER_COVERAGE_NUMBER("requested", coverage.requested);
        RENDER_COVERAGE_NUMBER("admitted", coverage.admitted);
        RENDER_COVERAGE_NUMBER("target_exact",
                               coverage.lod.targetChunks[CHUNK_LOD_EXACT]);
        RENDER_COVERAGE_NUMBER("target_half",
                               coverage.lod.targetChunks[CHUNK_LOD_HALF]);
        RENDER_COVERAGE_NUMBER("target_quarter",
                               coverage.lod.targetChunks[CHUNK_LOD_QUARTER]);
        RENDER_COVERAGE_NUMBER("active_exact",
                               coverage.lod.activeChunks[CHUNK_LOD_EXACT]);
        RENDER_COVERAGE_NUMBER("active_half",
                               coverage.lod.activeChunks[CHUNK_LOD_HALF]);
        RENDER_COVERAGE_NUMBER("active_quarter",
                               coverage.lod.activeChunks[CHUNK_LOD_QUARTER]);
        RENDER_COVERAGE_NUMBER("target_missing_sections",
                               coverage.lod.targetMissingSections);
        RENDER_COVERAGE_NUMBER("main_admission_culled_columns",
                               coverage.mainAdmissionCulledColumns);
        RENDER_COVERAGE_NUMBER("main_distance_culled_columns",
                               coverage.mainDistanceCulledColumns);
        RENDER_COVERAGE_NUMBER("main_candidate_sections",
                               coverage.mainCandidateSections);
        RENDER_COVERAGE_NUMBER("main_frustum_culled_sections",
                               coverage.mainFrustumCulledSections);
        RENDER_COVERAGE_NUMBER("main_visible_sections",
                               coverage.mainVisibleSections);
        RENDER_COVERAGE_NUMBER("main_target_lod_missing_sections",
                               coverage.mainTargetLodMissingSections);
        RENDER_COVERAGE_NUMBER("main_drawn_sections",
                               coverage.mainDrawnSections);
        RENDER_COVERAGE_NUMBER("main_solid_draws", coverage.mainSolidDraws);
        RENDER_COVERAGE_NUMBER("main_water_draws", coverage.mainWaterDraws);
        RENDER_COVERAGE_NUMBER("main_flora_draws", coverage.mainFloraDraws);
        RENDER_COVERAGE_NUMBER("main_solid_triangles",
                               coverage.mainSolidTriangles);
        RENDER_COVERAGE_NUMBER("main_water_triangles",
                               coverage.mainWaterTriangles);
        RENDER_COVERAGE_NUMBER("main_flora_triangles",
                               coverage.mainFloraTriangles);
        RENDER_COVERAGE_NUMBER("shadow_admission_culled_columns",
                               coverage.shadowAdmissionCulledColumns);
        RENDER_COVERAGE_NUMBER("shadow_distance_culled_columns",
                               coverage.shadowDistanceCulledColumns);
        RENDER_COVERAGE_NUMBER("shadow_candidate_sections",
                               coverage.shadowCandidateSections);
        RENDER_COVERAGE_NUMBER("shadow_frustum_culled_sections",
                               coverage.shadowFrustumCulledSections);
        RENDER_COVERAGE_NUMBER("shadow_visible_sections",
                               coverage.shadowVisibleSections);
        RENDER_COVERAGE_NUMBER("shadow_target_lod_missing_sections",
                               coverage.shadowTargetLodMissingSections);
        RENDER_COVERAGE_NUMBER("shadow_drawn_sections",
                               coverage.shadowDrawnSections);
        RENDER_COVERAGE_NUMBER("shadow_solid_draws", coverage.shadowSolidDraws);
        RENDER_COVERAGE_NUMBER("shadow_water_draws", coverage.shadowWaterDraws);
        RENDER_COVERAGE_NUMBER("shadow_flora_draws", coverage.shadowFloraDraws);
        RENDER_COVERAGE_NUMBER("shadow_solid_triangles",
                               coverage.shadowSolidTriangles);
        RENDER_COVERAGE_NUMBER("shadow_water_triangles",
                               coverage.shadowWaterTriangles);
        RENDER_COVERAGE_NUMBER("shadow_flora_triangles",
                               coverage.shadowFloraTriangles);
#undef RENDER_COVERAGE_NUMBER
        return false;
    }

    if (strcmp(name, "render.debug_mode") == 0) {
        return RenderDslString(outValue,
                               RenderDebugModeName(WorldRendererDebugMode()));
    }
    if (strcmp(name, "render.cloud_layers") == 0) {
        return RenderDslNumber(outValue, WorldRendererCloudLayerCount());
    }
    if (strcmp(name, "render.pick.active") == 0) {
        return RenderDslBool(outValue, game->renderPickActive);
    }
    if (strcmp(name, "render.pick.hit") == 0) {
        return RenderDslBool(outValue, game->renderPickActive &&
                             game->renderPickHit);
    }
    if (strcmp(name, "render.pick.screen") == 0) {
        return RenderDslVec3(outValue, (Vector3){
            (float)game->renderPickScreenX,
            (float)game->renderPickScreenY,
            0.0f
        });
    }
    if (strcmp(name, "render.pick.ray_origin") == 0) {
        return RenderDslVec3(outValue, game->renderPickRayOrigin);
    }
    if (strcmp(name, "render.pick.ray_direction") == 0) {
        return RenderDslVec3(outValue, game->renderPickRayDirection);
    }
    if (strcmp(name, "render.pick.position") == 0) {
        return RenderDslVec3(outValue, game->renderPickPosition);
    }
    if (strcmp(name, "render.pick.normal") == 0) {
        return RenderDslVec3(outValue, game->renderPickNormal);
    }
    if (strcmp(name, "render.pick.address.face") == 0) {
        return RenderDslNumber(outValue, game->renderPickHasAddress ?
                               (int)game->renderPickAddress.at.surface.face : -1);
    }
    if (strcmp(name, "render.pick.address.u") == 0) {
        return RenderDslNumber(outValue, game->renderPickHasAddress ?
                               game->renderPickAddress.at.surface.u : -1);
    }
    if (strcmp(name, "render.pick.address.v") == 0) {
        return RenderDslNumber(outValue, game->renderPickHasAddress ?
                               game->renderPickAddress.at.surface.v : -1);
    }
    if (strcmp(name, "render.pick.address.radial") == 0) {
        return RenderDslNumber(outValue, game->renderPickHasAddress ?
                               game->renderPickAddress.at.surface.radial : -1);
    }
    if (strcmp(name, "render.pick.distance") == 0) {
        return RenderDslNumber(outValue, game->renderPickActive &&
                               game->renderPickHit ?
                               game->renderPickDistance : -1.0);
    }
    if (strcmp(name, "render.pick.block") == 0) {
        return RenderDslString(outValue, game->renderPickActive ?
                               BlockName(game->renderPickBlock) : "air");
    }
    if (strcmp(name, "render.pick.liquid") == 0) {
        return RenderDslBool(outValue, game->renderPickActive &&
                             game->renderPickLiquid);
    }
    if (strcmp(name, "render.pick.flora") == 0) {
        return RenderDslBool(outValue, game->renderPickActive &&
                             game->renderPickFlora);
    }
    if (strcmp(name, "render.pick.flora_kind") == 0) {
        return RenderDslString(outValue, game->renderPickActive &&
                               game->renderPickFlora ?
                               RenderFloraKindName(game->renderPickFloraKind) :
                               "none");
    }
    if (strcmp(name, "render.pick.flora_taxon") == 0) {
        return RenderDslString(outValue, game->renderPickFlora ?
                               RenderFloraTaxonName(
                                   game->renderPickFloraTaxon) : "none");
    }
    if (strcmp(name, "render.pick.flora_root") == 0) {
        return RenderDslVec3(outValue, game->renderPickFlora ?
                             game->renderPickFloraRoot : (Vector3){ 0 });
    }
    return false;
}
