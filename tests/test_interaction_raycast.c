/* Interaction and image-import integration: selection must honor filters,
 * overlays, iteration limits, and cube hooks, while import must enforce its
 * budgets without leaving image or undo state behind on failure. Scope covers
 * production raycasting and import helpers. It does not cover rendering, input
 * routing, or real image decoding. Source: interaction regression coverage. */
#include "gameplay/interaction.h"
#include "space/space.h"
#include "world/world_state.h"
#include "world/block_types.h"
#include "world/block_catalog.h"
#include "world/block_edits.h"
#include "world/world_environment.h"

#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int solidX = -1;
static BlockType foreground = BLOCK_AIR;
static int waterX = -1;
static int overlayX = -1;
static float overlaySolid, overlayLiquid;
static int blockQueries = 0;
static int testFileBytes = 1024;
static int loadImageCalls = 0;
static int unloadImageCalls = 0;
static int undoBeginCalls = 0;
static int undoEndCalls = 0;
static int importedBlockWrites = 0;
static int dirtyChunkCalls = 0;
static unsigned char testImageData = 0u;
static Image nextImage = { 0 };
static char importMessage[160] = { 0 };

TerrainMode terrainMode = TERRAIN_FLAT;

TerrainMode WorldTerrainMode(void)
{
    return terrainMode;
}

void WorldSetTerrainMode(TerrainMode mode)
{
    terrainMode = mode;
}

bool FileExists(const char *fileName)
{
    return fileName && fileName[0] != '\0';
}

bool IsFileExtension(const char *fileName, const char *ext)
{
    (void)fileName;
    (void)ext;
    return true;
}

int GetFileLength(const char *fileName)
{
    (void)fileName;
    return testFileBytes;
}

Image LoadImage(const char *fileName)
{
    (void)fileName;
    loadImageCalls++;
    return nextImage;
}

void UnloadImage(Image image)
{
    assert(image.data != NULL);
    unloadImageCalls++;
}

void ImageResizeNN(Image *image, int newWidth, int newHeight)
{
    assert(image && image->data);
    image->width = newWidth;
    image->height = newHeight;
}

Color GetImageColor(Image image, int x, int y)
{
    (void)image;
    (void)x;
    (void)y;
    return (Color){ 0, 0, 0, 0 };
}

const char *TextFormat(const char *text, ...)
{
    static char formatted[256];
    va_list args;
    va_start(args, text);
    vsnprintf(formatted, sizeof(formatted), text, args);
    va_end(args);
    return formatted;
}

void GameNoticePost(const char *message)
{
    snprintf(importMessage, sizeof(importMessage), "%s",
             message ? message : "");
}

void WorldBeginUndoGroup(void)
{
    undoBeginCalls++;
}

void WorldEndUndoGroup(void)
{
    undoEndCalls++;
}

bool SetBlockForImport(int x, int y, int z, BlockType type)
{
    (void)x;
    (void)y;
    (void)z;
    (void)type;
    importedBlockWrites++;
    /* Production SetBlockForImport owns dirty marking through SetBlockCore. */
    dirtyChunkCalls++;
    return true;
}

BlockType NearestImageBlock(Color color)
{
    (void)color;
    return BLOCK_STONE;
}

int WorldSurfaceHeightAt(int x, int z)
{
    (void)x;
    (void)z;
    return 0;
}

bool InHeight(int y)
{
    return y >= 0 && y < WORLD_HEIGHT;
}

void WorldToChunkLocal(int x, int z, int *cx, int *cz, int *lx, int *lz)
{
    *cx = x / CHUNK_SIZE;
    *cz = z / CHUNK_SIZE;
    *lx = x % CHUNK_SIZE;
    *lz = z % CHUNK_SIZE;
}

void MarkChunkDirty(int cx, int cz)
{
    (void)cx;
    (void)cz;
    dirtyChunkCalls++;
}

BlockType GetBlockAt(int x, int y, int z)
{
    blockQueries++;
    if (x == overlayX && y == 0 && z == 0) {
        return overlayLiquid > overlaySolid ? BLOCK_LAVA : BLOCK_BASALT;
    }
    if (x == waterX && y == 0 && z == 0) return BLOCK_WATER;
    if (x == 1 && y == 0 && z == 0 && foreground != BLOCK_AIR) return foreground;
    return x == solidX && y == 0 && z == 0 ? BLOCK_STONE : BLOCK_AIR;
}

BlockType GetBlockBaseAt(int x, int y, int z)
{
    if (x == overlayX && y == 0 && z == 0) return BLOCK_AIR;
    return GetBlockAt(x, y, z);
}
float BlockCollisionHeightAt(int x, int y, int z)
{
    if (x == overlayX && y == 0 && z == 0) return overlaySolid;
    return BlockCollisionHeight(GetBlockAt(x, y, z));
}
float BlockLiquidHeightAt(int x, int y, int z)
{
    if (x == overlayX && y == 0 && z == 0) return overlayLiquid;
    return IsLiquidBlock(GetBlockAt(x, y, z)) ? 1.0f : 0.0f;
}

bool IsLiquidBlock(BlockType type)
{
    return type == BLOCK_WATER || type == BLOCK_LAVA;
}

float BlockCollisionHeight(BlockType type)
{
    return BlockCatalogGet(type)->collisionHeight;
}

bool IsTranslucentBlock(BlockType type)
{
    return type == BLOCK_WATER || type == BLOCK_LAVA;
}

WorldBlockRegion WorldBlockRegionAt(int y)
{
    (void)y;
    return WORLD_BLOCK_REGION_SURFACE;
}

bool SpaceBlockReadyAt(int x, int y, int z)
{
    (void)x;
    (void)y;
    (void)z;
    return true;
}

static void ResetRayWorld(void)
{
    solidX = -1;
    foreground = BLOCK_AIR;
    waterX = -1;
    overlayX = -1;
    overlaySolid = overlayLiquid = 0.0f;
    blockQueries = 0;
}

static void ResetImportWorld(void)
{
    testFileBytes = 1024;
    loadImageCalls = 0;
    unloadImageCalls = 0;
    undoBeginCalls = 0;
    undoEndCalls = 0;
    importedBlockWrites = 0;
    dirtyChunkCalls = 0;
    nextImage = (Image){ 0 };
    importMessage[0] = '\0';
}

static void TestRaycastRejectsInvalidInput(void)
{
    ResetRayWorld();
    Vector3 origin = { 0.1f, 0.1f, 0.1f };
    Vector3 zero = { 0.0f, 0.0f, 0.0f };
    Vector3 nanDirection = { NAN, 0.0f, 0.0f };
    Vector3 nanOrigin = { NAN, 0.0f, 0.0f };
    Vector3 hugeOrigin = { (float)INT_MAX, 0.0f, 0.0f };

    assert(!RaycastBlocks(origin, zero, 4.0f).hit);
    assert(RaycastCameraOcclusion(origin, zero, 4.0f) < 0.0f);
    assert(!RaycastBlocks(origin, nanDirection, 4.0f).hit);
    assert(RaycastCameraOcclusion(nanOrigin, (Vector3){ 1.0f, 0.0f, 0.0f },
                                  4.0f) < 0.0f);
    assert(!RaycastBlocks(origin, (Vector3){ 1.0f, 0.0f, 0.0f }, -1.0f).hit);
    assert(RaycastCameraOcclusion(origin, (Vector3){ 1.0f, 0.0f, 0.0f },
                                  INFINITY) < 0.0f);
    assert(!RaycastBlocks(hugeOrigin, (Vector3){ 1.0f, 0.0f, 0.0f },
                          4.0f).hit);
    assert(blockQueries == 0);
}

static void TestRaycastNormalizesDirection(void)
{
    ResetRayWorld();
    solidX = 1;
    Vector3 origin = { 0.1f, 0.1f, 0.1f };
    HitResult hit = RaycastBlocks(
        origin, (Vector3){ 2.0f, 0.0f, 0.0f }, 0.5f);
    assert(!hit.hit);
    assert(RaycastCameraOcclusion(
               origin, (Vector3){ 2.0f, 0.0f, 0.0f }, 0.5f) < 0.0f);

    hit = RaycastBlocks(origin, (Vector3){ 2.0f, 0.0f, 0.0f }, 2.0f);
    assert(hit.hit);
    assert(hit.x == 1 && hit.y == 0 && hit.z == 0);
    assert(hit.nx == -1 && hit.ny == 0 && hit.nz == 0);
    float occlusion = RaycastCameraOcclusion(
        origin, (Vector3){ 2.0f, 0.0f, 0.0f }, 2.0f);
    assert(fabsf(occlusion - 0.9f) < 0.0001f);
}

static void TestRaycastHasIterationLimit(void)
{
    ResetRayWorld();
    HitResult hit = RaycastBlocks(
        (Vector3){ 0.1f, 0.1f, 0.1f },
        (Vector3){ 1.0f, 0.0f, 0.0f }, FLT_MAX);
    assert(!hit.hit);
    assert(blockQueries <= 4096);

    blockQueries = 0;
    assert(RaycastCameraOcclusion(
               (Vector3){ 0.1f, 0.1f, 0.1f },
               (Vector3){ 1.0f, 0.0f, 0.0f }, FLT_MAX) < 0.0f);
    assert(blockQueries <= 4096);
}

static void TestRaycastCanIgnoreLiquids(void)
{
    ResetRayWorld();
    waterX = 1;
    solidX = 2;
    Vector3 origin = { 0.1f, 0.1f, 0.1f };
    Vector3 direction = { 1.0f, 0.0f, 0.0f };

    HitResult all = RaycastBlocks(origin, direction, 4.0f);
    assert(all.hit && all.x == 1);
    HitResult solid = RaycastBlocksFiltered(origin, direction, 4.0f,
                                            RAYCAST_BLOCK_SOLID);
    assert(solid.hit && solid.x == 2);
    assert(solid.nx == -1 && solid.ny == 0 && solid.nz == 0);
}

static void TestPlacementOverlapUsesPlacedBlock(void)
{
    Vector3 player = { 0.5f, 1.0f, 0.5f };
    assert(BlockWouldOverlapPlayer(0, 1, 0, BLOCK_STONE, player));
    assert(!BlockWouldOverlapPlayer(0, 0, 0, BLOCK_STONE, player));

    player.x = 1.0f - PLAYER_RADIUS;
    assert(!BlockWouldOverlapPlayer(1, 1, 0, BLOCK_STONE, player));
}

static void TestSelectablePassThroughBlocks(void)
{
    ResetRayWorld();
    const Vector3 origin = { 0.5f, 0.75f, 0.5f }, right = { 1, 0, 0 };
    solidX = 2;
    const BlockType types[] = { BLOCK_DOOR_OPEN, BLOCK_FENCE_GATE_OPEN, BLOCK_FLOWER };
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        foreground = types[i];
        HitResult hit = RaycastBlocks(origin, right, 3.0f);
        assert(hit.hit && hit.x == 1 && hit.nx == -1);
    }
    foreground = BLOCK_SLAB;
    HitResult above = RaycastBlocks(origin, right, 3.0f);
    assert(above.hit && above.x == 2);
    HitResult below = RaycastBlocks((Vector3){0.5f, 0.25f, 0.5f}, right, 3.0f);
    assert(below.hit && below.x == 1);
}

static void TestPartialOverlayRaycasts(void)
{
    ResetRayWorld();
    overlayX = 1; overlaySolid = 0.125f;
    Vector3 right = { 1, 0, 0 }, down = { 0, -1, 0 };
    Vector3 above = { 0.5f, 0.75f, 0.5f };
    assert(!RaycastBlocks(above, right, 4).hit);
    assert(RaycastCameraOcclusion(above, right, 4) < 0);
    solidX = 2;
    HitResult hit = RaycastBlocks(above, right, 4);
    assert(hit.hit && hit.x == 2 && hit.nx == -1);
    assert(fabsf(RaycastCameraOcclusion(above, right, 4) - 1.5f) < 1e-5f);

    Vector3 side = { 0.5f, 0.0625f, 0.5f };
    hit = RaycastBlocks(side, right, 4);
    assert(hit.hit && hit.x == 1 && hit.nx == -1 && hit.ny == 0);
    assert(fabsf(RaycastCameraOcclusion(side, right, 4) - 0.5f) < 1e-5f);
    Vector3 top = { 1.5f, 0.75f, 0.5f };
    assert(!RaycastBlocks(top, down, 0.5f).hit);
    hit = RaycastBlocks(top, down, 0.7f);
    assert(hit.hit && hit.x == 1 && hit.nx == 0 && hit.ny == 1 && hit.nz == 0);
    assert(fabsf(RaycastCameraOcclusion(top, down, 1) - 0.625f) < 1e-5f);
    // Enter the voxel through its side, then intersect the thin top face.
    hit = RaycastBlocks((Vector3){0.5f,0.5f,0.5f}, (Vector3){1,-0.5f,0}, 4);
    assert(hit.hit && hit.x == 1 && hit.ny == 1 && hit.nx == 0);

    solidX = -1;
    overlayLiquid = 0.5f;
    Vector3 inLiquid = { 0.5f, 0.375f, 0.5f };
    assert(!RaycastBlocksFiltered(inLiquid, right, 4, RAYCAST_BLOCK_SOLID).hit);
    hit = RaycastBlocksFiltered(inLiquid, right, 4, RAYCAST_BLOCK_LIQUID);
    assert(hit.hit && hit.x == 1 && hit.nx == -1);
    assert(!RaycastBlocksFiltered(side, right, 4, RAYCAST_BLOCK_LIQUID).hit);
    assert(RaycastBlocksFiltered(side, right, 4, RAYCAST_BLOCK_SOLID).hit);
    assert(RaycastCameraOcclusion(inLiquid, right, 4) < 0);
    assert(RaycastCameraOcclusion(side, right, 4) >= 0);
    assert(!RaycastBlocks(above, right, 4).hit);
    hit = RaycastBlocksFiltered(top, down, 1, RAYCAST_BLOCK_LIQUID);
    assert(hit.hit && hit.ny == 1);
    assert(!RaycastBlocksFiltered(top, down, 0.2f, RAYCAST_BLOCK_LIQUID).hit);
    overlaySolid = 0;
    assert(!RaycastBlocksFiltered(side, right, 4, RAYCAST_BLOCK_SOLID).hit);
    assert(RaycastCameraOcclusion(side, right, 4) < 0);
}

static void TestImageImportLimits(void)
{
    assert(ClampImportPrecision(INT_MIN) == IMPORT_MIN_BLOCKS);
    assert(ClampImportPrecision(INT_MAX) == IMPORT_MAX_BLOCKS);
    assert(AdjustImportPrecision(IMPORT_MIN_BLOCKS, INT_MIN) ==
           IMPORT_MIN_BLOCKS);
    assert(AdjustImportPrecision(IMPORT_MAX_BLOCKS, INT_MAX) ==
           IMPORT_MAX_BLOCKS);
    assert(AdjustImportPrecision(64, 16) == 80);

    ImageImportPlan plan = { 0 };
    assert(BuildImageImportPlan(1920, 1080, 64, false, &plan));
    assert(plan.targetWidth == 64 && plan.targetHeight == 36);
    assert(plan.sourcePixels == 1920u * 1080u);
    assert(plan.targetPixels == 64u * 36u);
    assert(plan.maximumBlockOperations == plan.targetPixels);

    assert(BuildImageImportPlan(256, 256, 256, false, &plan));
    assert(plan.targetPixels == IMPORT_MAX_TARGET_PIXELS);
    assert(!BuildImageImportPlan(256, 256, 256, true, &plan));
    assert(BuildImageImportPlan(64, 64, 64, true, &plan));
    assert(plan.maximumBlockOperations == IMPORT_MAX_BLOCK_OPERATIONS);

    assert(!BuildImageImportPlan(0, 64, 64, false, &plan));
    assert(!BuildImageImportPlan(INT_MAX, INT_MAX, 64, false, &plan));
    assert(!BuildImageImportPlan(IMPORT_MAX_SOURCE_DIMENSION,
                                 IMPORT_MAX_SOURCE_DIMENSION,
                                 64, false, &plan));
    assert(!BuildImageImportPlan(64, 64, 64, false, NULL));
}

static void TestImageImportFailureLifecycle(void)
{
    Player player = {
        .position = { 0.0f, 2.0f, 0.0f },
        .yaw = 0.0f
    };

    ResetImportWorld();
    testFileBytes = IMPORT_MAX_FILE_BYTES + 1;
    ImportImageAsBlocks("test.png", &player, 64, false);
    assert(loadImageCalls == 0);
    assert(undoBeginCalls == 0 && undoEndCalls == 0);

    ResetImportWorld();
    ImportImageAsBlocks("test.png", &player, 64, false);
    assert(loadImageCalls == 1 && unloadImageCalls == 0);
    assert(undoBeginCalls == 0 && undoEndCalls == 0);

    ResetImportWorld();
    nextImage = (Image){
        .data = &testImageData,
        .width = IMPORT_MAX_SOURCE_DIMENSION + 1,
        .height = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImportImageAsBlocks("test.png", &player, 64, false);
    assert(unloadImageCalls == 1);
    assert(undoBeginCalls == 0 && undoEndCalls == 0);
}

static void TestImageImportClosesUndoGroup(void)
{
    ResetImportWorld();
    Player player = {
        .position = { 0.0f, 2.0f, 0.0f },
        .yaw = 0.0f
    };
    nextImage = (Image){
        .data = &testImageData,
        .width = 1,
        .height = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImportImageAsBlocks("test.png", &player, 64, true);
    assert(loadImageCalls == 1 && unloadImageCalls == 1);
    assert(undoBeginCalls == 1 && undoEndCalls == 1);
    // Relief clears the entire generated column, including historical terrain.
    assert(importedBlockWrites == SURFACE_GENERATION_MAX_Y_EXCLUSIVE - 1);
    assert(dirtyChunkCalls == importedBlockWrites);
}

static void TestImportDialogOpenContract(void)
{
    ImportDialog dialog = { .path = "stale" };
    OpenImportDialog(NULL);
    assert(!dialog.open);
    OpenImportDialog(&dialog);
    assert(dialog.open);
    assert(dialog.maxBlocks == IMPORT_DEFAULT_BLOCKS);
    assert(dialog.path[0] == '\0');
}

/* The cube hook must be opt-in: with no hook installed the Cartesian walker
 * runs, and installing one diverts selection without changing anything else. */
static HitResult CubeHookResult;
static unsigned cubeHookCalls;

static HitResult StubCubeHook(Vector3 origin, Vector3 direction,
                              float maxDistance, unsigned mask)
{
    (void)origin; (void)direction; (void)maxDistance; (void)mask;
    cubeHookCalls++;
    return CubeHookResult;
}

static void TestCubeHookInjection(void)
{
    ResetRayWorld();
    solidX = 3;
    /* Default: no hook, the Cartesian walk finds the block. */
    InteractionSetCubeRaycastHook(NULL);
    HitResult plain = RaycastBlocks((Vector3){0.5f, 0.5f, 0.5f},
                                    (Vector3){1.0f, 0.0f, 0.0f}, 10.0f);
    assert(plain.hit && plain.x == 3 && fabsf(plain.distance - 2.5f) < 1e-5f);

    /* With a hook installed, selection comes from the hook. */
    CubeHookResult = (HitResult){ .hit = true, .x = 42, .y = 7, .z = -3,
                                  .nx = -1, .hasAddress = true,
                                  .enteringSide = WORLD_BLOCK_U_PLUS,
                                  .distance = 4.25f };
    CubeHookResult.address.dimension = WORLD_DIMENSION_HOME;
    CubeHookResult.address.at.surface = (SurfaceAddress){
        0, SURFACE_FACE_POS_X, 42, 7, 3 };
    cubeHookCalls = 0;
    InteractionSetCubeRaycastHook(StubCubeHook);
    HitResult hooked = RaycastBlocks((Vector3){0.5f, 0.5f, 0.5f},
                                     (Vector3){1.0f, 0.0f, 0.0f}, 10.0f);
    assert(cubeHookCalls == 1u);
    assert(hooked.hit && hooked.x == 42 && hooked.z == -3 && hooked.nx == -1);
    assert(fabsf(hooked.distance - 4.25f) < 1e-5f);
    assert(hooked.hasAddress && hooked.enteringSide == WORLD_BLOCK_U_PLUS);
    assert(hooked.address.dimension == CubeHookResult.address.dimension);
    assert(hooked.address.at.surface.bodyId == 0 &&
           hooked.address.at.surface.face == SURFACE_FACE_POS_X &&
           hooked.address.at.surface.u == 42 &&
           hooked.address.at.surface.v == 7 &&
           hooked.address.at.surface.radial == 3);

    /* Clearing the hook restores the walker. */
    InteractionSetCubeRaycastHook(NULL);
    plain = RaycastBlocks((Vector3){0.5f, 0.5f, 0.5f},
                          (Vector3){1.0f, 0.0f, 0.0f}, 10.0f);
    assert(plain.hit && plain.x == 3);
}

int main(void)
{
    TestRaycastRejectsInvalidInput();
    TestRaycastNormalizesDirection();
    TestRaycastHasIterationLimit();
    TestRaycastCanIgnoreLiquids();
    TestPartialOverlayRaycasts();
    TestPlacementOverlapUsesPlacedBlock();
    TestSelectablePassThroughBlocks();
    TestImageImportLimits();
    TestImageImportFailureLifecycle();
    TestImageImportClosesUndoGroup();
    TestImportDialogOpenContract();
    TestCubeHookInjection();
    puts("interaction raycast tests passed");
    return 0;
}
