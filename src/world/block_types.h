#ifndef VOXELCRAFT_BLOCK_TYPES_H
#define VOXELCRAFT_BLOCK_TYPES_H

#include "world/block_type.h"
#include "world/block_texture.h"

#include "raylib.h"

#include <stdbool.h>

/*
 * Static properties of a block type: name, category predicates, collision and
 * liquid height, palette and material response. Everything here is a pure
 * function of the block type except the two coordinate queries, which consult
 * the block at that position for its overlay height.
 *
 * A consumer that only classifies or draws block types needs this header and
 * nothing else from world.
 */

typedef struct BlockMaterialResponse {
    float windResistance;
    float impactResistance;
    float flammability;
    float waterErodibility;
} BlockMaterialResponse;

// Bulk properties of a material at rest. These are gameplay presets for
// one cubic metre of the material, independent of block shape and placement.
// The renderer still owns per-texture shading. Surface describes the finish
// of the underlying substance, including shared variants such as stairs.
typedef enum BlockSurface {
    BLOCK_SURFACE_NONE, BLOCK_SURFACE_ROUGH, BLOCK_SURFACE_POROUS,
    BLOCK_SURFACE_GRAIN, BLOCK_SURFACE_WAXY, BLOCK_SURFACE_SMOOTH,
    BLOCK_SURFACE_METAL, BLOCK_SURFACE_LIQUID, BLOCK_SURFACE_COUNT
} BlockSurface;

typedef enum BlockAcoustic {
    BLOCK_ACOUSTIC_SILENT, BLOCK_ACOUSTIC_ROCK, BLOCK_ACOUSTIC_EARTH,
    BLOCK_ACOUSTIC_WOOD, BLOCK_ACOUSTIC_LEAVES, BLOCK_ACOUSTIC_GLASS,
    BLOCK_ACOUSTIC_METAL, BLOCK_ACOUSTIC_LIQUID, BLOCK_ACOUSTIC_COUNT
} BlockAcoustic;

typedef struct BlockMaterial {
    BlockMaterialResponse response; // all [0,1], including flammability
    float densityKgM3;
    float hardness;                // [0,1] resistance to cutting
    float thermalConductivity;     // W/(m K)
    float electricalConductivity;  // S/m
    float moisture;                // [0,1] initial water mass fraction
    float manaAffinity;            // [0,1] reserved for magic
    BlockSurface surface;
    BlockAcoustic acoustic;
} BlockMaterial;

const char *BlockName(BlockType type);
bool IsColorBlock(BlockType type);
bool IsValidBlockType(BlockType type);
bool IsWaterBlock(BlockType type);
bool IsLiquidBlock(BlockType type);
BlockRenderShape BlockRenderShapeFor(BlockType type);
bool IsPlantBlock(BlockType type);
bool IsEcologyBlock(BlockType type);
bool IsStage05Block(BlockType type);
bool IsStage06Block(BlockType type);
bool IsStage05GeologyBlock(BlockType type);
bool IsBiogenicBlock(BlockType type);
bool IsFireResidueBlock(BlockType type);
float BlockCollisionHeight(BlockType type);
float BlockCollisionHeightAt(int x, int y, int z);
float BlockLiquidHeightAt(int x, int y, int z);
bool IsTranslucentBlock(BlockType type);
int ColorBlockIndex(BlockType type);
BlockType ColorBlockFromIndex(int index);
Color ColorPalette256(int index);
Color BlockBaseColor(BlockType type);
// Immutable and shared across all cells. Invalid IDs use air.
const BlockMaterial *BlockMaterialFor(BlockType type);
BlockMaterialResponse BlockMaterialResponseFor(BlockType type);
float BlockFragmentSpeed(const BlockMaterial *material);
BlockType NearestImageBlock(Color color);

#endif
