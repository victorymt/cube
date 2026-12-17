#ifndef VOXELCRAFT_BLOCK_CATALOG_H
#define VOXELCRAFT_BLOCK_CATALOG_H

#include "world/block_types.h"

#include "raylib.h"

typedef struct BlockCatalogEntry {
    const char *name;
    Color baseColor;
    BlockTexture sideTexture;
    BlockTexture topTexture;
    BlockTexture bottomTexture;
    BlockRenderShape renderShape;
    float collisionHeight;
    bool translucent;
    BlockMaterial material;
} BlockCatalogEntry;

// Shared bulk presets in BlockMaterial field order. Ore properties describe
// the mineral mixed with host rock. Weather response stays per block.
#define MAT_AIR     1.2f, .00f, .026f, 0, .00f, .00f, BLOCK_SURFACE_NONE, BLOCK_ACOUSTIC_SILENT
#define MAT_WATER   1000, .00f, .60f, .05f, 1.00f, .15f, BLOCK_SURFACE_LIQUID, BLOCK_ACOUSTIC_LIQUID
#define MAT_LAVA    2800, .00f, 1.5f, .3f, .00f, .35f, BLOCK_SURFACE_LIQUID, BLOCK_ACOUSTIC_LIQUID
#define MAT_SNOW    200, .04f, .12f, .00001f, 1.00f, .14f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_EARTH
#define MAT_ICE     917, .25f, 2.2f, .00001f, 1.00f, .20f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_GLASS
#define MAT_ROCK    2670, .72f, 2.8f, .0001f, .01f, .04f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_DENSE   3000, .80f, 2.1f, .0001f, .01f, .06f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_BED     3300, 1.0f, 3.0f, .0001f, .00f, .10f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_SOFT    2350, .48f, 1.8f, .0005f, .04f, .03f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_ROCK
#define MAT_FROTH   830, .34f, .25f, .0001f, .03f, .06f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_ROCK
#define MAT_SALT    2160, .37f, 5.2f, .0001f, .01f, .12f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_MARBLE  2700, .58f, 2.5f, .0001f, .01f, .10f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_ROCK
#define MAT_BRICK   1950, .55f, .75f, .00001f, .02f, .02f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_PAINT   2100, .60f, 1.2f, .00001f, .01f, .01f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_ROCK
#define MAT_GLASS   2500, .63f, 1.0f, 1e-12f, .00f, .06f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_GLASS
#define MAT_GLAZE   2380, .75f, 1.4f, 1e-10f, .00f, .64f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_GLASS
#define MAT_GEM     2700, .88f, 6.5f, 1e-10f, .00f, .91f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_GLASS
#define MAT_ORE     3750, .73f, 6.2f, 25, .01f, .15f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_METAL
#define MAT_RICH    4150, .69f, 12, 1400, .01f, .29f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_METAL
#define MAT_COPPER  3950, .61f, 18, 4000, .01f, .24f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_METAL
#define MAT_IRON    6650, .86f, 35, 5e6f, .00f, .46f, BLOCK_SURFACE_METAL, BLOCK_ACOUSTIC_METAL
#define MAT_ALLOY   2780, .84f, 120, 2e7f, .00f, .13f, BLOCK_SURFACE_METAL, BLOCK_ACOUSTIC_METAL
#define MAT_STAR    1600, .90f, 44, 1e5f, .00f, 1.0f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_GLASS
#define MAT_DARK    2250, .48f, 1.2f, .0001f, .00f, .71f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_ROCK
#define MAT_SOUL    1620, .16f, .40f, .0001f, .01f, .77f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_EARTH
#define MAT_COAL    1450, .39f, .25f, .015f, .06f, .08f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_ROCK
#define MAT_CARBON  280, .20f, .08f, 1.5f, .02f, .08f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_WOOD
#define MAT_ASH     590, .04f, .10f, .001f, .02f, .07f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_EARTH
#define MAT_SAND    1550, .12f, .24f, .0001f, .01f, .02f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_EARTH
#define MAT_WET     1940, .15f, 2.1f, .03f, .18f, .02f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_EARTH
#define MAT_CLAST   1710, .28f, .55f, .0001f, .05f, .03f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_ROCK
#define MAT_SOIL    1430, .23f, .64f, .014f, .16f, .10f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_EARTH
#define MAT_CLAY    1650, .32f, 1.0f, .04f, .12f, .06f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_EARTH
#define MAT_FROZEN  1820, .52f, 1.7f, .0005f, .28f, .11f, BLOCK_SURFACE_ROUGH, BLOCK_ACOUSTIC_EARTH
#define MAT_MUD     1740, .08f, 1.3f, .05f, .42f, .12f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_EARTH
#define MAT_HUMUS   640, .09f, .25f, .025f, .35f, .23f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_EARTH
#define MAT_WOOD    620, .36f, .16f, 1e-7f, .15f, .16f, BLOCK_SURFACE_GRAIN, BLOCK_ACOUSTIC_WOOD
#define MAT_LACQUER 650, .38f, .15f, 1e-8f, .08f, .12f, BLOCK_SURFACE_SMOOTH, BLOCK_ACOUSTIC_WOOD
#define MAT_LEAF    100, .03f, .07f, .025f, .54f, .25f, BLOCK_SURFACE_WAXY, BLOCK_ACOUSTIC_LEAVES
#define MAT_STRAW   86, .02f, .05f, .0001f, .06f, .06f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_LEAVES
#define MAT_HERB    80, .04f, .09f, .03f, .60f, .26f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_LEAVES
#define MAT_FLESH   780, .07f, .45f, .08f, .85f, .22f, BLOCK_SURFACE_WAXY, BLOCK_ACOUSTIC_LEAVES
#define MAT_FUNGUS  310, .06f, .30f, .04f, .72f, .52f, BLOCK_SURFACE_POROUS, BLOCK_ACOUSTIC_LEAVES

#define BLOCK_ENTRY(TYPE, MAT, NAME, R, G, B, TEXTURE) \
    [TYPE] = { NAME, { R, G, B, 255 }, TEXTURE, TEXTURE, TEXTURE, \
               BLOCK_RENDER_CUBE, 1.0f, false, \
               { { 0.72f, 0.72f, 0.05f, 0.08f }, MAT_##MAT } }
#define BLOCK_FACE_ENTRY(TYPE, MAT, NAME, R, G, B, SIDE, TOP, BOTTOM) \
    [TYPE] = { NAME, { R, G, B, 255 }, SIDE, TOP, BOTTOM, \
               BLOCK_RENDER_CUBE, 1.0f, false, \
               { { 0.72f, 0.72f, 0.05f, 0.08f }, MAT_##MAT } }
#define BLOCK_META_ENTRY(TYPE, MAT, NAME, R, G, B, TEXTURE, SHAPE, HEIGHT, TRANS) \
    [TYPE] = { NAME, { R, G, B, 255 }, TEXTURE, TEXTURE, TEXTURE, \
               SHAPE, HEIGHT, TRANS, \
               { { 0.52f, 0.48f, 0.08f, 0.18f }, MAT_##MAT } }
#define BLOCK_PHYS_ENTRY(TYPE, MAT, NAME, R, G, B, TEXTURE, WIND, IMPACT, FUEL, ERODE) \
    [TYPE] = { NAME, { R, G, B, 255 }, TEXTURE, TEXTURE, TEXTURE, \
               BLOCK_RENDER_CUBE, 1.0f, false, \
               { { WIND, IMPACT, FUEL, ERODE }, MAT_##MAT } }
#define BLOCK_PHYS_FACE_ENTRY(TYPE, MAT, NAME, R, G, B, SIDE, TOP, BOTTOM, \
                              WIND, IMPACT, FUEL, ERODE) \
    [TYPE] = { NAME, { R, G, B, 255 }, SIDE, TOP, BOTTOM, \
               BLOCK_RENDER_CUBE, 1.0f, false, \
               { { WIND, IMPACT, FUEL, ERODE }, MAT_##MAT } }
#define BLOCK_PHYS_META_ENTRY(TYPE, MAT, NAME, R, G, B, TEXTURE, SHAPE, HEIGHT, TRANS, \
                              WIND, IMPACT, FUEL, ERODE) \
    [TYPE] = { NAME, { R, G, B, 255 }, TEXTURE, TEXTURE, TEXTURE, \
               SHAPE, HEIGHT, TRANS, \
               { { WIND, IMPACT, FUEL, ERODE }, MAT_##MAT } }

static const BlockMaterial paletteMaterial = {
    { 0.82f, 0.78f, 0.08f, 0.04f }, MAT_PAINT
};

static const BlockCatalogEntry blockCatalog[BLOCK_BUILTIN_END + 1] = {
    BLOCK_PHYS_META_ENTRY(BLOCK_AIR, AIR, "Air", 118, 122, 124, TEX_DIRT,
                          BLOCK_RENDER_CUBE, 0.0f, false,
                          0.0f, 0.0f, 0.0f, 0.0f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_GRASS, SOIL, "Grass", 84, 170, 67,
                          TEX_GRASS_SIDE, TEX_GRASS_TOP, TEX_DIRT,
                          0.55f, 0.42f, 0.24f, 0.72f),
    BLOCK_PHYS_ENTRY(BLOCK_DIRT, SOIL, "Dirt", 121, 77, 43, TEX_DIRT,
                     0.62f, 0.42f, 0.08f, 0.78f),
    BLOCK_PHYS_ENTRY(BLOCK_STONE, ROCK, "Stone", 118, 122, 124, TEX_STONE,
                     0.96f, 0.95f, 0.0f, 0.03f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_WOOD, WOOD, "Wood", 142, 91, 42,
                          TEX_WOOD_SIDE, TEX_WOOD_TOP, TEX_WOOD_TOP,
                          0.78f, 0.62f, 0.90f, 0.10f),
    BLOCK_PHYS_ENTRY(BLOCK_SAND, SAND, "Sand", 214, 197, 132, TEX_SAND,
                     0.42f, 0.25f, 0.0f, 0.98f),
    BLOCK_PHYS_ENTRY(BLOCK_LEAVES, LEAF, "Leaves", 46, 128, 55, TEX_LEAVES,
                     0.18f, 0.12f, 0.95f, 0.25f),
    BLOCK_ENTRY(BLOCK_RED, PAINT, "Red", 207, 55, 54, TEX_RED),
    BLOCK_ENTRY(BLOCK_ORANGE, PAINT, "Orange", 229, 126, 38, TEX_ORANGE),
    BLOCK_ENTRY(BLOCK_YELLOW, PAINT, "Yellow", 238, 207, 64, TEX_YELLOW),
    BLOCK_ENTRY(BLOCK_BLUE, PAINT, "Blue", 51, 116, 220, TEX_BLUE),
    BLOCK_ENTRY(BLOCK_PURPLE, PAINT, "Purple", 143, 72, 202, TEX_PURPLE),
    BLOCK_ENTRY(BLOCK_GREEN, PAINT, "Green", 64, 185, 85, TEX_GREEN),
    BLOCK_ENTRY(BLOCK_CYAN, PAINT, "Cyan", 47, 188, 207, TEX_CYAN),
    BLOCK_ENTRY(BLOCK_PINK, PAINT, "Pink", 226, 96, 161, TEX_PINK),
    BLOCK_ENTRY(BLOCK_WHITE, PAINT, "White", 232, 235, 224, TEX_WHITE),
    BLOCK_ENTRY(BLOCK_GRAY, PAINT, "Gray", 112, 119, 126, TEX_GRAY),
    BLOCK_ENTRY(BLOCK_BLACK, PAINT, "Black", 28, 31, 35, TEX_BLACK),
    BLOCK_PHYS_ENTRY(BLOCK_PLANK, WOOD, "Plank", 156, 100, 48, TEX_PLANK,
                     0.68f, 0.54f, 0.92f, 0.12f),
    BLOCK_PHYS_ENTRY(BLOCK_BRICK, BRICK, "Brick", 148, 62, 48, TEX_BRICK,
                     0.95f, 0.92f, 0.0f, 0.04f),
    BLOCK_PHYS_META_ENTRY(BLOCK_GLASS, GLASS, "Glass", 205, 230, 235, TEX_GLASS,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.58f, 0.24f, 0.0f, 0.02f),
    BLOCK_PHYS_META_ENTRY(BLOCK_WATER, WATER, "Water", 52, 118, 205, TEX_WATER,
                          BLOCK_RENDER_CUBE, 0.0f, true,
                          0.0f, 0.0f, 0.0f, 0.0f),
    BLOCK_PHYS_ENTRY(BLOCK_SNOW, SNOW, "Snow", 238, 244, 246, TEX_SNOW,
                     0.16f, 0.08f, 0.0f, 0.95f),
    BLOCK_PHYS_ENTRY(BLOCK_ICE, ICE, "Ice", 148, 205, 226, TEX_ICE,
                     0.72f, 0.55f, 0.0f, 0.18f),
    BLOCK_ENTRY(BLOCK_CACTUS, FLESH, "Cactus", 78, 152, 62, TEX_CACTUS),
    BLOCK_PHYS_ENTRY(BLOCK_BEDROCK, BED, "Bedrock", 58, 58, 64, TEX_BEDROCK,
                     1.0f, 1.0f, 0.0f, 0.0f),
    BLOCK_ENTRY(BLOCK_COAL_ORE, COAL, "Coal Ore", 90, 92, 96, TEX_COAL_ORE),
    BLOCK_ENTRY(BLOCK_IRON_ORE, ORE, "Iron Ore", 190, 152, 108, TEX_IRON_ORE),
    BLOCK_ENTRY(BLOCK_GOLD_ORE, RICH, "Gold Ore", 232, 196, 64, TEX_GOLD_ORE),
    BLOCK_ENTRY(BLOCK_DIAMOND_ORE, GEM, "Diamond Ore", 92, 214, 232,
                TEX_DIAMOND_ORE),
    BLOCK_PHYS_META_ENTRY(BLOCK_TORCH, WOOD, "Torch", 255, 186, 62, TEX_TORCH,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.10f, 0.05f, 0.90f, 0.20f),
    BLOCK_META_ENTRY(BLOCK_ALBUM, WOOD, "Album", 118, 76, 42, TEX_ALBUM,
                     BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_META_ENTRY(BLOCK_SLAB, ROCK, "Stone Slab", 118, 122, 124, TEX_STONE,
                     BLOCK_RENDER_CUBE, 0.5f, false),
    BLOCK_ENTRY(BLOCK_DOOR, WOOD, "Door", 156, 104, 52, TEX_DOOR),
    BLOCK_META_ENTRY(BLOCK_DOOR_OPEN, WOOD, "Open Door", 140, 92, 46, TEX_DOOR,
                     BLOCK_RENDER_CUBE, 0.0f, false),
    BLOCK_ENTRY(BLOCK_MOON_ROCK, ROCK, "Moon Rock", 138, 142, 148,
                TEX_MOON_ROCK),
    BLOCK_ENTRY(BLOCK_METEORITE, IRON, "Meteorite", 92, 78, 70, TEX_METEORITE),
    BLOCK_ENTRY(BLOCK_MOON_SAND, SAND, "Moon Sand", 190, 186, 176,
                TEX_MOON_SAND),
    BLOCK_ENTRY(BLOCK_STAR_MATTER, STAR, "Star Matter", 238, 236, 222,
                TEX_STAR_MATTER),
    BLOCK_ENTRY(BLOCK_SPACESHIP, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_META_ENTRY(BLOCK_STONE_STAIRS, ROCK, "Stone Stairs", 118, 122, 124,
                     TEX_STONE, BLOCK_RENDER_CUBE, 0.5f, false),
    BLOCK_META_ENTRY(BLOCK_WOOD_STAIRS, WOOD, "Wood Stairs", 156, 100, 48,
                     TEX_PLANK, BLOCK_RENDER_CUBE, 0.5f, false),
    BLOCK_ENTRY(BLOCK_FENCE, WOOD, "Fence", 150, 98, 50, TEX_FENCE),
    BLOCK_ENTRY(BLOCK_FENCE_GATE, WOOD, "Fence Gate", 150, 98, 50, TEX_FENCE),
    BLOCK_META_ENTRY(BLOCK_FENCE_GATE_OPEN, WOOD, "Open Fence Gate", 138, 90, 46,
                     TEX_FENCE, BLOCK_RENDER_CUBE, 0.0f, false),
    BLOCK_META_ENTRY(BLOCK_GLASS_PANE, GLASS, "Glass Pane", 205, 230, 235,
                     TEX_GLASS, BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_META_ENTRY(BLOCK_LAVA, LAVA, "Lava", 224, 96, 24, TEX_LAVA,
                     BLOCK_RENDER_CUBE, 0.0f, true),
    BLOCK_PHYS_META_ENTRY(BLOCK_FLOWER, HERB, "Flower", 208, 62, 54, TEX_FLOWER,
                          BLOCK_RENDER_CROSS, 0.0f, true,
                          0.08f, 0.04f, 0.82f, 0.48f),
    BLOCK_META_ENTRY(BLOCK_MUSHROOM, FUNGUS, "Mushroom", 196, 52, 46,
                     TEX_MUSHROOM, BLOCK_RENDER_CROSS, 0.0f, true),
    BLOCK_PHYS_ENTRY(BLOCK_BOOKSHELF, WOOD, "Bookshelf", 118, 76, 40,
                     TEX_BOOKSHELF, 0.62f, 0.48f, 0.96f, 0.18f),
    BLOCK_PHYS_ENTRY(BLOCK_HAY_BALE, STRAW, "Hay Bale", 218, 172, 66, TEX_HAY,
                     0.25f, 0.15f, 1.0f, 0.52f),
    BLOCK_ENTRY(BLOCK_PUMPKIN, FLESH, "Pumpkin", 224, 138, 42, TEX_PUMPKIN),
    BLOCK_ENTRY(BLOCK_NETHERRACK, DARK, "Netherrack", 116, 48, 42,
                TEX_NETHERRACK),
    BLOCK_ENTRY(BLOCK_SOUL_SAND, SOUL, "Soul Sand", 124, 106, 88,
                TEX_SOUL_SAND),
    BLOCK_ENTRY(BLOCK_GLOWSTONE, GEM, "Glowstone", 250, 220, 110,
                TEX_GLOWSTONE),
    BLOCK_ENTRY(BLOCK_STONE_BRICKS, ROCK, "Stone Bricks", 138, 140, 142,
                TEX_STONE_BRICKS),
    BLOCK_ENTRY(BLOCK_SANDSTONE, SOFT, "Sandstone", 216, 200, 150,
                TEX_SANDSTONE),
    BLOCK_PHYS_ENTRY(BLOCK_OBSIDIAN, GLAZE, "Obsidian", 22, 16, 30, TEX_OBSIDIAN,
                     0.99f, 0.99f, 0.0f, 0.0f),
    BLOCK_META_ENTRY(BLOCK_NETHER_PORTAL, STAR, "Nether Portal", 158, 52, 190,
                     TEX_NETHER_PORTAL, BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_ENTRY(BLOCK_SPACESHIP_CORE_NORTH, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_ENTRY(BLOCK_SPACESHIP_CORE_EAST, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_ENTRY(BLOCK_SPACESHIP_CORE_SOUTH, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_ENTRY(BLOCK_SPACESHIP_CORE_WEST, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_ENTRY(BLOCK_SPACESHIP_OCCUPIED, ALLOY, "Spaceship", 196, 202, 210,
                TEX_SPACESHIP),
    BLOCK_PHYS_ENTRY(BLOCK_GRAVEL, CLAST, "Gravel", 112, 108, 104, TEX_GRAVEL,
                     0.48f, 0.38f, 0.0f, 0.82f),
    BLOCK_PHYS_ENTRY(BLOCK_CLAY, CLAY, "Clay", 151, 164, 170, TEX_CLAY,
                     0.66f, 0.54f, 0.0f, 0.58f),
    BLOCK_PHYS_ENTRY(BLOCK_MUD, MUD, "Mud", 91, 68, 48, TEX_MUD,
                     0.34f, 0.20f, 0.04f, 0.92f),
    BLOCK_ENTRY(BLOCK_MOSSY_STONE, ROCK, "Mossy Stone", 92, 112, 76,
                TEX_MOSSY_STONE),
    BLOCK_ENTRY(BLOCK_RED_SAND, SAND, "Red Sand", 184, 96, 54, TEX_RED_SAND),
    BLOCK_ENTRY(BLOCK_BASALT, DENSE, "Basalt", 58, 61, 66, TEX_BASALT),
    BLOCK_ENTRY(BLOCK_COPPER_ORE, COPPER, "Copper Ore", 184, 112, 72,
                TEX_COPPER_ORE),
    BLOCK_ENTRY(BLOCK_CRYSTAL, GEM, "Crystal", 126, 188, 212, TEX_CRYSTAL),
    BLOCK_ENTRY(BLOCK_GRANITE, ROCK, "Granite", 126, 113, 108, TEX_GRANITE),
    BLOCK_ENTRY(BLOCK_LIMESTONE, SOFT, "Limestone", 188, 183, 157,
                TEX_LIMESTONE),
    BLOCK_ENTRY(BLOCK_SHALE, SOFT, "Shale", 75, 82, 86, TEX_SHALE),
    BLOCK_ENTRY(BLOCK_MARBLE, MARBLE, "Marble", 211, 211, 205, TEX_MARBLE),
    BLOCK_PHYS_ENTRY(BLOCK_PEAT, HUMUS, "Peat", 67, 50, 38, TEX_PEAT,
                     0.42f, 0.28f, 0.98f, 0.72f),
    BLOCK_ENTRY(BLOCK_PERMAFROST, FROZEN, "Permafrost", 126, 137, 139,
                TEX_PERMAFROST),
    BLOCK_ENTRY(BLOCK_ROCK_SALT, SALT, "Rock Salt", 218, 207, 198,
                TEX_ROCK_SALT),
    BLOCK_ENTRY(BLOCK_VOLCANIC_ASH, ASH, "Volcanic Ash", 73, 68, 67,
                TEX_VOLCANIC_ASH),
    BLOCK_ENTRY(BLOCK_PUMICE, FROTH, "Pumice", 167, 157, 143, TEX_PUMICE),
    BLOCK_ENTRY(BLOCK_SULFUR_ORE, SALT, "Sulfur Ore", 206, 183, 50,
                TEX_SULFUR_ORE),
    BLOCK_ENTRY(BLOCK_PACKED_ICE, ICE, "Packed Ice", 101, 164, 193,
                TEX_PACKED_ICE),
    BLOCK_ENTRY(BLOCK_QUARTZ_ORE, GEM, "Quartz Ore", 205, 196, 205,
                TEX_QUARTZ_ORE),
    BLOCK_ENTRY(BLOCK_LOAM, SOIL, "Loam", 112, 76, 48, TEX_LOAM),
    BLOCK_ENTRY(BLOCK_PODZOL, SOIL, "Podzol", 91, 67, 43, TEX_PODZOL),
    BLOCK_ENTRY(BLOCK_SILT, MUD, "Silt", 132, 121, 103, TEX_SILT),
    BLOCK_ENTRY(BLOCK_CHALK, SOFT, "Chalk", 218, 216, 199, TEX_CHALK),
    BLOCK_ENTRY(BLOCK_GNEISS, ROCK, "Gneiss", 116, 112, 119, TEX_GNEISS),
    BLOCK_ENTRY(BLOCK_LATERITE, SOIL, "Laterite", 154, 74, 45, TEX_LATERITE),
    BLOCK_ENTRY(BLOCK_SCORIA, FROTH, "Scoria", 73, 48, 45, TEX_SCORIA),
    BLOCK_ENTRY(BLOCK_REGOLITH, SAND, "Regolith", 143, 136, 127, TEX_REGOLITH),
    BLOCK_ENTRY(BLOCK_SALT_CRUST, SALT, "Salt Crust", 232, 224, 207,
                TEX_SALT_CRUST),
    BLOCK_ENTRY(BLOCK_TIN_ORE, ORE, "Tin Ore", 166, 174, 176, TEX_TIN_ORE),
    BLOCK_ENTRY(BLOCK_SILVER_ORE, RICH, "Silver Ore", 196, 202, 207,
                TEX_SILVER_ORE),
    BLOCK_ENTRY(BLOCK_NICKEL_ORE, ORE, "Nickel Ore", 151, 166, 132,
                TEX_NICKEL_ORE),
    BLOCK_META_ENTRY(BLOCK_TALL_GRASS, HERB, "Tall Grass", 83, 151, 63,
                     TEX_TALL_GRASS, BLOCK_RENDER_CROSS, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_FERN, HERB, "Fern", 53, 126, 66, TEX_FERN,
                     BLOCK_RENDER_CROSS, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_REED, HERB, "Reed", 116, 153, 70, TEX_REED,
                     BLOCK_RENDER_CROSS, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_MOSS_CARPET, HERB, "Moss Carpet", 62, 111, 53,
                     TEX_MOSS_CARPET, BLOCK_RENDER_CARPET, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_LICHEN, HERB, "Lichen", 137, 151, 92, TEX_LICHEN,
                     BLOCK_RENDER_CROSS, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_MICROBIAL_MAT, HERB, "Microbial Mat", 96, 126, 105,
                     TEX_MICROBIAL_MAT, BLOCK_RENDER_CARPET, 0.0f, true),
    BLOCK_META_ENTRY(BLOCK_MYCELIUM, FUNGUS, "Mycelium", 142, 132, 151,
                     TEX_MYCELIUM, BLOCK_RENDER_CARPET, 0.0f, true),
    BLOCK_ENTRY(BLOCK_LIVING_STEM, WOOD, "Living Stem", 99, 91, 67,
                TEX_LIVING_STEM),
    BLOCK_META_ENTRY(BLOCK_CANOPY_FROND, LEAF, "Canopy Frond", 63, 137, 101,
                     TEX_CANOPY_FROND, BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_META_ENTRY(BLOCK_LUMINOUS_POD, FUNGUS, "Luminous Pod", 126, 220, 174,
                     TEX_LUMINOUS_POD, BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_ENTRY(BLOCK_FUNGAL_STEM, FUNGUS, "Fungal Stem", 174, 164, 152,
                TEX_FUNGAL_STEM),
    BLOCK_META_ENTRY(BLOCK_SPORE_CAP, FUNGUS, "Spore Cap", 164, 86, 151,
                     TEX_SPORE_CAP, BLOCK_RENDER_CUBE, 1.0f, true),
    BLOCK_ENTRY(BLOCK_CRYSTAL_BLOOM, GEM, "Crystal Bloom", 137, 205, 220,
                TEX_CRYSTAL_BLOOM),
    BLOCK_ENTRY(BLOCK_VENT_CHIMNEY, DENSE, "Vent Chimney", 72, 67, 65,
                TEX_VENT_CHIMNEY),
    BLOCK_META_ENTRY(BLOCK_CHEMO_MAT, HERB, "Chemosynthetic Mat", 170, 133, 54,
                     TEX_CHEMO_MAT, BLOCK_RENDER_CARPET, 0.0f, true),
    BLOCK_PHYS_ENTRY(BLOCK_ANDESITE, ROCK, "Andesite", 105, 108, 109,
                     TEX_ANDESITE, 0.94f, 0.91f, 0.0f, 0.04f),
    BLOCK_PHYS_ENTRY(BLOCK_DIORITE, ROCK, "Diorite", 165, 166, 162,
                     TEX_DIORITE, 0.95f, 0.92f, 0.0f, 0.03f),
    BLOCK_PHYS_ENTRY(BLOCK_RHYOLITE, ROCK, "Rhyolite", 157, 132, 121,
                     TEX_RHYOLITE, 0.92f, 0.88f, 0.0f, 0.05f),
    BLOCK_PHYS_ENTRY(BLOCK_TUFF, FROTH, "Tuff", 132, 126, 109, TEX_TUFF,
                     0.78f, 0.64f, 0.0f, 0.28f),
    BLOCK_PHYS_ENTRY(BLOCK_SCHIST, ROCK, "Schist", 101, 103, 94, TEX_SCHIST,
                     0.91f, 0.85f, 0.0f, 0.08f),
    BLOCK_PHYS_ENTRY(BLOCK_SLATE, ROCK, "Slate", 69, 79, 85, TEX_SLATE,
                     0.90f, 0.86f, 0.0f, 0.07f),
    BLOCK_PHYS_ENTRY(BLOCK_SERPENTINITE, ROCK, "Serpentinite", 74, 108, 78,
                     TEX_SERPENTINITE, 0.88f, 0.82f, 0.0f, 0.08f),
    BLOCK_PHYS_ENTRY(BLOCK_DOLOMITE, SOFT, "Dolomite", 180, 174, 159,
                     TEX_DOLOMITE, 0.89f, 0.84f, 0.0f, 0.06f),
    BLOCK_PHYS_ENTRY(BLOCK_GYPSUM, SOFT, "Gypsum", 222, 216, 205, TEX_GYPSUM,
                     0.70f, 0.55f, 0.0f, 0.25f),
    BLOCK_PHYS_ENTRY(BLOCK_TRAVERTINE, SOFT, "Travertine", 198, 177, 137,
                     TEX_TRAVERTINE, 0.82f, 0.70f, 0.0f, 0.18f),
    BLOCK_PHYS_ENTRY(BLOCK_BAUXITE, ORE, "Bauxite", 156, 75, 49, TEX_BAUXITE,
                     0.78f, 0.62f, 0.0f, 0.32f),
    BLOCK_PHYS_ENTRY(BLOCK_HEMATITE_ORE, ORE, "Hematite Ore", 132, 65, 55,
                     TEX_HEMATITE_ORE, 0.92f, 0.90f, 0.0f, 0.04f),
    BLOCK_PHYS_ENTRY(BLOCK_MAGNETITE_ORE, ORE, "Magnetite Ore", 54, 60, 62,
                     TEX_MAGNETITE_ORE, 0.94f, 0.93f, 0.0f, 0.03f),
    BLOCK_PHYS_ENTRY(BLOCK_PHOSPHATE_ROCK, SOFT, "Phosphate Rock", 141, 132, 99,
                     TEX_PHOSPHATE_ROCK, 0.82f, 0.67f, 0.0f, 0.16f),
    BLOCK_PHYS_ENTRY(BLOCK_CHERNOZEM, SOIL, "Chernozem", 48, 40, 31,
                     TEX_CHERNOZEM, 0.55f, 0.35f, 0.10f, 0.72f),
    BLOCK_PHYS_ENTRY(BLOCK_TERRA_ROSSA, SOIL, "Terra Rossa", 134, 51, 34,
                     TEX_TERRA_ROSSA, 0.58f, 0.40f, 0.04f, 0.68f),
    BLOCK_PHYS_ENTRY(BLOCK_ALLUVIUM, MUD, "Alluvium", 126, 108, 80,
                     TEX_ALLUVIUM, 0.38f, 0.22f, 0.02f, 0.90f),
    BLOCK_PHYS_META_ENTRY(BLOCK_LEAF_LITTER, STRAW, "Leaf Litter", 101, 72, 38,
                          TEX_LEAF_LITTER, BLOCK_RENDER_CARPET, 0.0f, true,
                          0.08f, 0.02f, 0.96f, 0.92f),
    BLOCK_PHYS_ENTRY(BLOCK_HUMUS, HUMUS, "Humus", 55, 43, 30, TEX_HUMUS,
                     0.45f, 0.30f, 0.65f, 0.78f),
    BLOCK_PHYS_ENTRY(BLOCK_COMPOST, HUMUS, "Compost", 72, 54, 35, TEX_COMPOST,
                     0.42f, 0.28f, 0.50f, 0.82f),
    BLOCK_PHYS_ENTRY(BLOCK_SHELL_BED, SOFT, "Shell Bed", 203, 192, 163,
                     TEX_SHELL_BED, 0.58f, 0.42f, 0.0f, 0.70f),
    BLOCK_PHYS_ENTRY(BLOCK_CORAL_LIMESTONE, SOFT, "Coral Limestone", 196, 181, 154,
                     TEX_CORAL_LIMESTONE, 0.85f, 0.76f, 0.0f, 0.12f),
    BLOCK_PHYS_ENTRY(BLOCK_GUANO, HUMUS, "Guano", 177, 164, 121, TEX_GUANO,
                     0.25f, 0.12f, 0.30f, 0.96f),
    BLOCK_PHYS_ENTRY(BLOCK_CHARRED_WOOD, CARBON, "Charred Wood", 43, 34, 28,
                     TEX_CHARRED_WOOD, 0.65f, 0.50f, 0.0f, 0.14f),
    BLOCK_PHYS_ENTRY(BLOCK_CHARCOAL, CARBON, "Charcoal", 31, 31, 29, TEX_CHARCOAL,
                     0.48f, 0.32f, 0.0f, 0.22f),
    BLOCK_PHYS_ENTRY(BLOCK_FIRE_ASH, ASH, "Fire Ash", 151, 147, 139,
                     TEX_FIRE_ASH, 0.18f, 0.08f, 0.0f, 0.98f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_OAK_LOG, WOOD, "Pedunculate Oak Log", 116, 82, 49,
                          TEX_OAK_BARK, TEX_OAK_RING, TEX_OAK_RING,
                          0.84f, 0.72f, 0.82f, 0.10f),
    BLOCK_PHYS_META_ENTRY(BLOCK_OAK_LEAVES, LEAF, "Pedunculate Oak Leaves",
                          55, 118, 48, TEX_OAK_LEAVES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.24f, 0.16f, 0.82f, 0.28f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_BIRCH_LOG, WOOD, "Silver Birch Log", 207, 202, 184,
                          TEX_BIRCH_BARK, TEX_BIRCH_RING, TEX_BIRCH_RING,
                          0.70f, 0.52f, 0.94f, 0.14f),
    BLOCK_PHYS_META_ENTRY(BLOCK_BIRCH_LEAVES, LEAF, "Silver Birch Leaves",
                          92, 150, 58, TEX_BIRCH_LEAVES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.18f, 0.10f, 0.93f, 0.34f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_ASPEN_LOG, WOOD, "European Aspen Log", 166, 174, 145,
                          TEX_ASPEN_BARK, TEX_ASPEN_RING, TEX_ASPEN_RING,
                          0.68f, 0.48f, 0.90f, 0.15f),
    BLOCK_PHYS_META_ENTRY(BLOCK_ASPEN_LEAVES, LEAF, "European Aspen Leaves",
                          104, 151, 62, TEX_ASPEN_LEAVES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.15f, 0.09f, 0.90f, 0.36f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_SPRUCE_LOG, WOOD, "Norway Spruce Log", 91, 65, 42,
                          TEX_SPRUCE_BARK, TEX_SPRUCE_RING, TEX_SPRUCE_RING,
                          0.82f, 0.66f, 0.88f, 0.09f),
    BLOCK_PHYS_META_ENTRY(BLOCK_SPRUCE_NEEDLES, LEAF, "Norway Spruce Needles",
                          35, 82, 53, TEX_SPRUCE_NEEDLES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.30f, 0.18f, 0.86f, 0.20f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_PINE_LOG, WOOD, "Scots Pine Log", 128, 73, 43,
                          TEX_PINE_BARK, TEX_PINE_RING, TEX_PINE_RING,
                          0.86f, 0.70f, 0.92f, 0.08f),
    BLOCK_PHYS_META_ENTRY(BLOCK_PINE_NEEDLES, LEAF, "Scots Pine Needles",
                          48, 104, 59, TEX_PINE_NEEDLES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.34f, 0.20f, 0.94f, 0.18f),
    BLOCK_PHYS_FACE_ENTRY(BLOCK_WILLOW_LOG, WOOD, "White Willow Log", 139, 122, 80,
                          TEX_WILLOW_BARK, TEX_WILLOW_RING, TEX_WILLOW_RING,
                          0.62f, 0.44f, 0.76f, 0.22f),
    BLOCK_PHYS_META_ENTRY(BLOCK_WILLOW_LEAVES, LEAF, "White Willow Leaves",
                          86, 139, 67, TEX_WILLOW_LEAVES,
                          BLOCK_RENDER_CUBE, 1.0f, true,
                          0.13f, 0.08f, 0.78f, 0.44f),
    BLOCK_PHYS_META_ENTRY(BLOCK_BIG_BLUESTEM, HERB, "Big Bluestem", 93, 137, 67,
                          TEX_BIG_BLUESTEM, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.10f, 0.04f, 0.96f, 0.58f),
    BLOCK_PHYS_META_ENTRY(BLOCK_BRACKEN, HERB, "Bracken", 66, 116, 52,
                          TEX_BRACKEN, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.12f, 0.05f, 0.88f, 0.46f),
    BLOCK_PHYS_META_ENTRY(BLOCK_COMMON_REED, HERB, "Common Reed", 124, 148, 72,
                          TEX_COMMON_REED, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.22f, 0.08f, 0.94f, 0.40f),
    BLOCK_PHYS_META_ENTRY(BLOCK_SPHAGNUM, HERB, "Sphagnum Moss", 91, 130, 67,
                          TEX_SPHAGNUM, BLOCK_RENDER_CARPET, 0.0f, true,
                          0.09f, 0.03f, 0.52f, 0.72f),
    BLOCK_PHYS_META_ENTRY(BLOCK_HEATHER, HERB, "Common Heather", 103, 111, 61,
                          TEX_HEATHER, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.28f, 0.10f, 0.98f, 0.30f),
    BLOCK_PHYS_META_ENTRY(BLOCK_FIREWEED, HERB, "Fireweed", 94, 139, 70,
                          TEX_FIREWEED, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.05f, 0.92f, 0.52f),
    BLOCK_PHYS_ENTRY(BLOCK_SAGUARO, FLESH, "Saguaro", 65, 132, 69,
                     TEX_SAGUARO, 0.58f, 0.34f, 0.18f, 0.12f),
    BLOCK_PHYS_ENTRY(BLOCK_BLUE_BRICK, BRICK, "Blue Brick", 91, 103, 108,
                     TEX_BLUE_BRICK, 0.95f, 0.92f, 0.0f, 0.04f),
    BLOCK_PHYS_ENTRY(BLOCK_BLUE_ROOF_TILE, BRICK, "Blue Roof Tile", 60, 75, 81,
                     TEX_BLUE_ROOF_TILE, 0.86f, 0.65f, 0.0f, 0.04f),
    BLOCK_PHYS_ENTRY(BLOCK_RED_LACQUER_WOOD, LACQUER, "Red Lacquer Wood", 143, 42, 32,
                     TEX_RED_LACQUER_WOOD, 0.78f, 0.62f, 0.85f, 0.06f),
    BLOCK_PHYS_ENTRY(BLOCK_WHITE_PLASTER, BRICK, "White Plaster", 230, 225, 208,
                     TEX_WHITE_PLASTER, 0.80f, 0.65f, 0.0f, 0.22f),
    BLOCK_PHYS_ENTRY(BLOCK_DRESSED_STONE, ROCK, "Dressed Stone", 174, 178, 170,
                     TEX_DRESSED_STONE, 0.97f, 0.96f, 0.0f, 0.02f),
    BLOCK_PHYS_META_ENTRY(BLOCK_WOOD_LATTICE, WOOD, "Wood Lattice", 91, 58, 35,
                          TEX_WOOD_LATTICE, BLOCK_RENDER_CUBE, 1.0f, true,
                          0.50f, 0.38f, 0.92f, 0.12f),
    BLOCK_PHYS_ENTRY(BLOCK_WET_SAND, WET, "Wet Sand", 175, 150, 105,
                     TEX_WET_SAND, 0.74f, 0.42f, 0.0f, 0.62f),
    BLOCK_PHYS_ENTRY(BLOCK_RIVER_PEBBLES, CLAST, "River Pebbles", 132, 132, 123,
                     TEX_RIVER_PEBBLES, 0.88f, 0.82f, 0.0f, 0.24f),
    BLOCK_PHYS_ENTRY(BLOCK_CRACKED_MUD, CLAY, "Cracked Mud", 143, 102, 72,
                     TEX_CRACKED_MUD, 0.71f, 0.46f, 0.0f, 0.58f),
    BLOCK_PHYS_ENTRY(BLOCK_ROOTED_DIRT, SOIL, "Rooted Dirt", 121, 79, 49,
                     TEX_ROOTED_DIRT, 0.81f, 0.57f, 0.12f, 0.28f),
    BLOCK_PHYS_META_ENTRY(BLOCK_DAISY, HERB, "Daisy", 240, 232, 198,
                          TEX_DAISY, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_BUTTERCUP, HERB, "Buttercup", 255, 188, 38,
                          TEX_BUTTERCUP, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_CORNFLOWER, HERB, "Cornflower", 85, 127, 228,
                          TEX_CORNFLOWER, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_POPPY, HERB, "Poppy", 220, 63, 42,
                          TEX_POPPY, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_LUPINE, HERB, "Lupine", 156, 113, 214,
                          TEX_LUPINE, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_WILD_STRAWBERRY, HERB, "Wild Strawberry", 188, 53, 49,
                          TEX_WILD_STRAWBERRY, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_BERRY_BUSH, HERB, "Berry Bush", 147, 55, 77,
                          TEX_BERRY_BUSH, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_WOOD_SORREL, HERB, "Wood Sorrel", 93, 155, 69,
                          TEX_WOOD_SORREL, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_CHANTERELLE, FUNGUS, "Chanterelle", 226, 152, 53,
                          TEX_CHANTERELLE, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.24f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_DRY_GRASS, STRAW, "Dry Grass", 183, 156, 88,
                          TEX_DRY_GRASS, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.95f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_DESERT_SCRUB, STRAW, "Desert Scrub", 142, 108, 67,
                          TEX_DESERT_SCRUB, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.95f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_CATTAIL, HERB, "Cattail", 122, 105, 53,
                          TEX_CATTAIL, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.24f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_MARSH_IRIS, HERB, "Marsh Iris", 137, 116, 210,
                          TEX_MARSH_IRIS, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.24f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_EELGRASS, HERB, "Eelgrass", 40, 128, 99,
                          TEX_EELGRASS, BLOCK_RENDER_CROSS, 0.0f, true,
                          0.14f, 0.06f, 0.24f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_PINE_LITTER, STRAW, "Pine Litter", 129, 88, 49,
                          TEX_PINE_LITTER, BLOCK_RENDER_CARPET, 0.0f, true,
                          0.14f, 0.06f, 0.95f, 0.48f),
    BLOCK_PHYS_META_ENTRY(BLOCK_CLOVER, HERB, "Clover", 83, 148, 58,
                          TEX_CLOVER, BLOCK_RENDER_CARPET, 0.0f, true,
                          0.14f, 0.06f, 0.72f, 0.48f)
};

#undef MAT_AIR
#undef MAT_WATER
#undef MAT_LAVA
#undef MAT_SNOW
#undef MAT_ICE
#undef MAT_ROCK
#undef MAT_DENSE
#undef MAT_BED
#undef MAT_SOFT
#undef MAT_FROTH
#undef MAT_SALT
#undef MAT_MARBLE
#undef MAT_BRICK
#undef MAT_PAINT
#undef MAT_GLASS
#undef MAT_GLAZE
#undef MAT_GEM
#undef MAT_ORE
#undef MAT_RICH
#undef MAT_COPPER
#undef MAT_IRON
#undef MAT_ALLOY
#undef MAT_STAR
#undef MAT_DARK
#undef MAT_SOUL
#undef MAT_COAL
#undef MAT_CARBON
#undef MAT_ASH
#undef MAT_SAND
#undef MAT_WET
#undef MAT_CLAST
#undef MAT_SOIL
#undef MAT_CLAY
#undef MAT_FROZEN
#undef MAT_MUD
#undef MAT_HUMUS
#undef MAT_WOOD
#undef MAT_LACQUER
#undef MAT_LEAF
#undef MAT_STRAW
#undef MAT_HERB
#undef MAT_FLESH
#undef MAT_FUNGUS

#undef BLOCK_META_ENTRY
#undef BLOCK_FACE_ENTRY
#undef BLOCK_ENTRY
#undef BLOCK_PHYS_META_ENTRY
#undef BLOCK_PHYS_FACE_ENTRY
#undef BLOCK_PHYS_ENTRY

static inline const BlockCatalogEntry *BlockCatalogGet(BlockType type)
{
    int index = (int)type;
    if (index < BLOCK_AIR || index > BLOCK_BUILTIN_END ||
        !blockCatalog[index].name) {
        index = BLOCK_AIR;
    }
    return &blockCatalog[index];
}

#endif
