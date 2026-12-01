#include "app/game_debug_block.h"

#include "app/game_runtime.h"
#include "world/block_atlas.h"
#include "world/chunks.h"
#include "world/block_types.h"
#include "world/block_edits.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"
#include "world/surface_contract.h"
#include "world/flora_taxa.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK_GALLERY_WIDTH 14
#define BLOCK_GALLERY_ROWS 3

static void BlockCommandError(GameRuntime *game, const char *reason)
{
    game->debugCommandFailed = true;
    snprintf(game->debugCommandFailure, sizeof(game->debugCommandFailure),
             "%s", reason);
}

static bool BlockNamesEqual(const char *left, const char *right)
{
    if (!left || !right) return false;
    for (;;) {
        while (*left == ' ' || *left == '-' || *left == '_') left++;
        while (*right == ' ' || *right == '-' || *right == '_') right++;
        int a = tolower((unsigned char)*left);
        int b = tolower((unsigned char)*right);
        if (a != b) return false;
        if (a == '\0') return true;
        left++;
        right++;
    }
}

static bool BlockResolve(const char *query, BlockType *outType)
{
    if (!query || !outType) return false;
    errno = 0;
    char *end = NULL;
    long numeric = strtol(query, &end, 10);
    if (end != query && *end == '\0' && errno == 0 &&
        numeric >= 0 && numeric <= BLOCK_COLOR_END &&
        IsValidBlockType((BlockType)numeric)) {
        *outType = (BlockType)numeric;
        return true;
    }
    for (int value = BLOCK_AIR; value <= BLOCK_BUILTIN_END; value++) {
        BlockType type = (BlockType)value;
        if (BlockNamesEqual(query, BlockName(type))) {
            *outType = type;
            return true;
        }
    }
    for (int value = BLOCK_COLOR_START; value <= BLOCK_COLOR_END; value++) {
        BlockType type = (BlockType)value;
        if (BlockNamesEqual(query, BlockName(type))) {
            *outType = type;
            return true;
        }
    }
    return false;
}

static const char *BlockShapeName(BlockRenderShape shape)
{
    switch (shape) {
    case BLOCK_RENDER_CROSS: return "cross";
    case BLOCK_RENDER_CARPET: return "carpet";
    case BLOCK_RENDER_CUBE:
    default: return "cube";
    }
}

static void BlockInspect(GameRuntime *game)
{
    BlockType type = BLOCK_AIR;
    if (!BlockResolve(game->debugControl.blockQuery, &type)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block inspect error "
                          "reason=unknown_block query=%s\n",
                          game->debugControl.blockQuery);
        BlockCommandError(game, "unknown_block");
        return;
    }
    BlockMaterialResponse material = BlockMaterialResponseFor(type);
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL block inspect ok id=%d name=\"%s\" "
        "texture_side=%d texture_top=%d texture_bottom=%d shape=%s "
        "collision=%.3f translucent=%s wind=%.3f impact=%.3f "
        "flammability=%.3f water_erodibility=%.3f stage05=%s\n",
        (int)type, BlockName(type), (int)TextureForBlockFace(type, 0),
        (int)TextureForBlockFace(type, 2),
        (int)TextureForBlockFace(type, 3),
        BlockShapeName(BlockRenderShapeFor(type)), BlockCollisionHeight(type),
        IsTranslucentBlock(type) ? "true" : "false",
        material.windResistance, material.impactResistance,
        material.flammability, material.waterErodibility,
        IsStage05Block(type) ? "true" : "false");
}

static void BlockGalleryPosition(BlockType type, int originX, int originZ,
                                 int *outX, int *outZ)
{
    int row = 0;
    int column = (int)type - BLOCK_STAGE05_START;
    if (type >= BLOCK_STAGE05_BIOGENIC_START) {
        row = 1;
        column = (int)type - BLOCK_STAGE05_BIOGENIC_START;
    }
    if (type >= BLOCK_FIRE_RESIDUE_START) {
        row = 2;
        column = (int)type - BLOCK_FIRE_RESIDUE_START;
    }
    *outX = originX + column;
    *outZ = originZ + row;
}

static void BlockGallery(GameRuntime *game)
{
    int originX = game->debugControl.blockGalleryX;
    int originY = game->debugControl.blockGalleryY;
    int originZ = game->debugControl.blockGalleryZ;
    if (!WorldIsSurfaceActive() || !WorldCanAccessBlockY(originY) ||
        originX > 1000000 - (BLOCK_GALLERY_WIDTH - 1) ||
        originZ > 1000000 - (BLOCK_GALLERY_ROWS - 1)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block gallery error "
                          "reason=invalid_region\n");
        BlockCommandError(game, "invalid_gallery_region");
        return;
    }
    for (int row = 0; row < BLOCK_GALLERY_ROWS; row++) {
        for (int column = 0; column < BLOCK_GALLERY_WIDTH; column++) {
            if (!SurfaceBlockReadyAt(originX + column, originY,
                                     originZ + row)) {
                DebugControlReply(
                    &game->debugControl,
                    "DEBUG_CONTROL block gallery error reason=region_unloaded "
                    "position=%d,%d,%d\n",
                    originX + column, originY, originZ + row);
                BlockCommandError(game, "gallery_region_unloaded");
                return;
            }
        }
    }

    WorldBeginUndoGroup();
    unsigned placed = 0u;
    for (int value = BLOCK_STAGE05_START; value <= BLOCK_STAGE05_END;
         value++) {
        int x = 0;
        int z = 0;
        BlockGalleryPosition((BlockType)value, originX, originZ, &x, &z);
        if (!SetBlock(x, originY, z, (BlockType)value)) {
            WorldEndUndoGroup();
            if (placed > 0u) UndoBlockEdit();
            DebugControlReply(
                &game->debugControl,
                "DEBUG_CONTROL block gallery error reason=mutation_failed "
                "position=%d,%d,%d placed=%u\n", x, originY, z, placed);
            BlockCommandError(game, "gallery_mutation_failed");
            return;
        }
        placed++;
    }
    WorldEndUndoGroup();
    game->blockGalleryActive = true;
    game->blockGalleryOrigin = (Vector3){ originX, originY, originZ };
    game->blockGalleryPlaced = placed;
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL block gallery ok origin=%d,%d,%d placed=%u rows=3 "
        "geology=14 biogenic=9 fire_residue=3\n",
        originX, originY, originZ, placed);
}

static void BlockSet(GameRuntime *game)
{
    int x = game->debugControl.blockSetX;
    int y = game->debugControl.blockSetY;
    int z = game->debugControl.blockSetZ;
    BlockType type = BLOCK_AIR;
    if (!WorldIsSurfaceActive() || !InHeight(y)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=invalid_position\n");
        BlockCommandError(game, "block_set_invalid_position");
        return;
    }
    if (!BlockResolve(game->debugControl.blockQuery, &type)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=unknown_block query=%s\n",
                          game->debugControl.blockQuery);
        BlockCommandError(game, "unknown_block");
        return;
    }
    if (!SurfaceBlockReadyAt(x, y, z)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=region_unloaded "
                          "position=%d,%d,%d\n", x, y, z);
        BlockCommandError(game, "block_set_region_unloaded");
        return;
    }
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    SurfaceAddress address = SurfaceAddressAtWorld((float)x, (float)z, y);
    WorldCell previousCell;
    if (!SurfaceContractCellRead(contract, address, &previousCell)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=cell_unresolved "
                          "position=%d,%d,%d\n", x, y, z);
        BlockCommandError(game, "block_set_cell_unresolved");
        return;
    }
    BlockType previous = previousCell.waterVolume > 0u
        ? BLOCK_WATER : previousCell.block;
    WorldCell nextCell = WorldCellWithBlock(previousCell, type);
    bool changed = WorldSurfaceCellWriteWithUndo(
        contract, address, nextCell, x, y, z, type);
    if (!changed) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=mutation_failed "
                          "position=%d,%d,%d\n", x, y, z);
        BlockCommandError(game, "block_set_mutation_failed");
        return;
    }
    WorldCell appliedCell;
    if (!SurfaceContractCellRead(contract, address, &appliedCell)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=readback_failed "
                          "position=%d,%d,%d\n", x, y, z);
        BlockCommandError(game, "block_set_readback_failed");
        return;
    }
    WorldCell expectedCell = WorldCellWithBlock(previousCell, type);
    BlockType applied = appliedCell.waterVolume > 0u
        ? BLOCK_WATER : appliedCell.block;
    if (!WorldCellEqual(appliedCell, expectedCell)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL block set error reason=readback_mismatch "
                          "position=%d,%d,%d expected=%s actual=%s\n",
                          x, y, z, BlockName(type), BlockName(applied));
        BlockCommandError(game, "block_set_readback_mismatch");
        return;
    }
    SurfaceMapCell canonical = SurfaceCanonicalMapCell(
        (float)WorldSurfaceMapOriginX() + (float)x,
        (float)WorldSurfaceMapOriginZ() + (float)z);
    canonical.x -= WorldSurfaceMapOriginX();
    canonical.z -= WorldSurfaceMapOriginZ();
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL block set ok raw=%d,%d,%d canonical=%d,%d,%d "
        "previous_id=%d previous_name=\"%s\" id=%d name=\"%s\"\n",
        x, y, z, canonical.x, y, canonical.z, (int)previous,
        BlockName(previous), (int)type, BlockName(type));
}

static bool ReadInspectedCell(const DebugControl *control, WorldCell *cell)
{
    int x = control->cellInspectX, y = control->cellInspectY, z = control->cellInspectZ;
    *cell = (WorldCell){BLOCK_AIR, 0};
    if (control->cellInspectByAddress) {
        if (!WorldIsSurfaceActive()) return false;
        SurfaceAddress address = {WorldCurrentSurfaceId(),
            (SurfaceFace)control->cellInspectFace, x, z, y};
        return SurfaceContractCellRead(WorldCurrentSurfaceContract(), address, cell);
    }
    if (WorldIsSurfaceActive())
        return SurfaceContractCellRead(WorldCurrentSurfaceContract(),
                                       SurfaceAddressAtWorld((float)x, (float)z, y), cell);
    cell->block = GetBlockAt(x, y, z);
    return true;
}

static void CellInspect(GameRuntime *game)
{
    int x = game->debugControl.cellInspectX;
    int y = game->debugControl.cellInspectY;
    int z = game->debugControl.cellInspectZ;
    if (!WorldCanAccessBlockY(y)) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL cell inspect error reason=invalid_position\n");
        BlockCommandError(game, "cell_inspect_invalid_position");
        return;
    }
    char position[96];
    if (game->debugControl.cellInspectByAddress) {
        SurfaceAddress address = {WorldCurrentSurfaceId(),
            (SurfaceFace)game->debugControl.cellInspectFace, x, z, y};
        if (!SurfaceAddressIsValid(address) || !WorldIsSurfaceActive()) {
            DebugControlReply(&game->debugControl,
                              "DEBUG_CONTROL cell inspect error "
                              "reason=invalid_address\n");
            BlockCommandError(game, "cell_inspect_invalid_address");
            return;
        }
        snprintf(position, sizeof(position), "address=%d,%d,%d,%d", address.face, x, z, y);
    } else {
        snprintf(position, sizeof(position), "position=%d,%d,%d", x, y, z);
    }
    WorldCell cell;
    bool known = ReadInspectedCell(&game->debugControl, &cell);
    if (!known) {
        DebugControlReply(&game->debugControl,
                          "DEBUG_CONTROL cell inspect ok %s known=0\n",
                          position);
        return;
    }
    FloraFloodTolerance tolerance = FloraFloodToleranceForBlock(cell.block);
    bool submerged = cell.waterVolume > 0u;
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL cell inspect ok %s known=1 "
        "block_id=%d block=\"%s\" water_volume=%u submerged=%d "
        "flood_tolerance=%d flood_tolerance_name=\"%s\"\n",
        position, (int)cell.block, BlockName(cell.block), cell.waterVolume,
        submerged ? 1 : 0, (int)tolerance,
        FloraFloodToleranceName(tolerance));
}

bool GameDebugBlockDispatch(GameRuntime *game, DebugControlCommand command)
{
    if (!game) return false;
    if (command == DEBUG_CONTROL_COMMAND_CELL_INSPECT) {
        CellInspect(game);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_BLOCK_INSPECT) {
        BlockInspect(game);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_BLOCK_SET) {
        BlockSet(game);
        return true;
    }
    if (command == DEBUG_CONTROL_COMMAND_BLOCK_GALLERY) {
        BlockGallery(game);
        return true;
    }
    return false;
}

static bool BlockDslNumber(DebugDslValue *outValue, double value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_NUMBER,
        .as.number = value
    };
    return true;
}

static bool BlockDslBool(DebugDslValue *outValue, bool value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_BOOL,
        .as.boolean = value
    };
    return true;
}

static bool BlockDslString(DebugDslValue *outValue, const char *value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_STRING,
        .as.string = value
    };
    return true;
}

bool GameDebugBlockDslResolve(const GameRuntime *game, const char *name,
                              DebugDslValue *outValue)
{
    if (!game || !name || !outValue) return false;
    if (strcmp(name, "block.catalog_count") == 0) {
        return BlockDslNumber(
            outValue, BLOCK_BUILTIN_END + 1 + COLOR_BLOCK_COUNT);
    }
    if (strcmp(name, "block.natural_count") == 0) {
        return BlockDslNumber(
            outValue, BLOCK_NATURAL_END - BLOCK_NATURAL_START + 1);
    }
    if (strcmp(name, "block.stage05_count") == 0) {
        return BlockDslNumber(
            outValue, BLOCK_STAGE05_END - BLOCK_STAGE05_START + 1);
    }
    if (strcmp(name, "block.gallery_active") == 0) {
        return BlockDslBool(outValue, game->blockGalleryActive);
    }
    if (strcmp(name, "block.gallery_origin") == 0) {
        *outValue = (DebugDslValue){
            .type = DEBUG_DSL_VALUE_VEC3,
            .as.vec3 = {
                game->blockGalleryOrigin.x,
                game->blockGalleryOrigin.y,
                game->blockGalleryOrigin.z
            }
        };
        return true;
    }
    if (strcmp(name, "block.gallery_placed") == 0) {
        return BlockDslNumber(outValue, game->blockGalleryPlaced);
    }
    if (strcmp(name, "block.gallery_rows") == 0) {
        return BlockDslNumber(outValue, BLOCK_GALLERY_ROWS);
    }
    if (strncmp(name, "cell.", 5u) == 0) {
        WorldCell cell;
        bool known = ReadInspectedCell(&game->debugControl, &cell);
        if (strcmp(name, "cell.known") == 0)
            return BlockDslBool(outValue, known);
        if (strcmp(name, "cell.block") == 0)
            return BlockDslString(outValue, BlockName(cell.block));
        if (strcmp(name, "cell.water_volume") == 0)
            return BlockDslNumber(outValue, known ? cell.waterVolume : 0u);
        if (strcmp(name, "cell.submerged") == 0)
            return BlockDslBool(outValue, known && cell.waterVolume > 0u);
        if (strcmp(name, "cell.flood_tolerance") == 0)
            return BlockDslNumber(outValue,
                (int)FloraFloodToleranceForBlock(cell.block));
    }
    return false;
}
