#include "world/terrain_cube_flora.h"

#include "world/chunks_internal.h"
#include "world/flora_taxa.h"
#include "world/home_tree_shape.h"
#include "world/surface_cube.h"
#include "world/surface_pose.h"
#include "world/terrain_site.h"

#include <math.h>
#include <string.h>

enum {
    CUBE_TREE_MARGIN_CHUNKS = 2,
    CUBE_TREE_MIN_SPACING = 3,
    CUBE_TREE_MAX_CROWN_RADIUS = 4,
    CUBE_TREE_MAX_ROOT = 2050,
    CUBE_TREE_TOP_MARGIN = 32
};

static uint32_t MixHash(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

static uint32_t CubeFloraHash(SurfaceAddress root, uint32_t salt,
                             uint32_t seed)
{
    return MixHash(SurfaceCubeCellHash(root) ^ MixHash(seed + salt));
}

/* Broad stands follow spherical coordinates, independent of the face and
 * chunk that happens to be generating a branch or understory cell. */
bool TerrainCubeWoodedStand(const TerrainCubeColumn *column, uint32_t seed)
{
    const SurfaceTerrainSample *s = &column->terrain;
    float limit;
    switch (s->biome) {
    case BIOME_FOREST: limit = .58f; break;
    case BIOME_MOUNTAIN: limit = .43f; break;
    case BIOME_PLAINS: limit = .32f; break;
    default: return false;
    }
    return TerrainDirectionalNoise(seed, column->direction, .013f, 967u) < limit;
}

static bool StandRoot(const TerrainCubeColumn *column, uint32_t seed, uint32_t hash)
{
    Biome biome = column->terrain.biome;
    if (biome == BIOME_SWAMP) return hash % 211u == 0;
    if (biome == BIOME_SNOW) return hash % 67u == 0;
    if (biome == BIOME_DESERT) return false;
    if (biome == BIOME_MOUNTAIN && hash % 149u == 0) return true;
    if (biome == BIOME_PLAINS && hash % 131u == 0) return true;
    if (biome == BIOME_FOREST && hash % 47u == 0) return true;
    return (hash % 47u == 0 || hash % 67u == 0) && TerrainCubeWoodedStand(column, seed);
}

static int HomeTreeCrownRadius(FloraTaxonId taxonId)
{
    const FloraTaxon *taxon = FloraTaxonAt(taxonId);
    return taxon && FloraTaxonIsTree(taxonId)
        ? (int)lroundf(taxon->crownRadius) : CUBE_TREE_MIN_SPACING;
}

static bool PotentialRoot(SurfaceAddress root, uint32_t seed)
{
    uint32_t hash = CubeFloraHash(root, 1303u, seed);
    return hash % 47u == 0u || hash % 67u == 0u || hash % 131u == 0u ||
        hash % 149u == 0u || hash % 211u == 0u;
}

// Only unpublished low-altitude flight cells need this refinement. An 8x8
// tile plus a four-cell overhang contains every root that could put a
// branch over the tile. Filter by the same seed test used by generation.
// The tallest recipe has a 15-cell trunk and up to four more crown cells.
int TerrainCubeTreeCeiling(const TerrainCubeContext *context, SurfaceAddress address)
{
    enum { SIDE = 8, MARGIN = CUBE_TREE_MAX_CROWN_RADIUS,
           LIMIT = CUBE_TREE_MAX_ROOT + CUBE_TREE_TOP_MARGIN };
    const WorldSurfaceSnapshot *world = TerrainCubeContextSnapshot(context);
    if (!world || !SurfaceAddressIsValid(address)) return LIMIT;
    if (TerrainCubeContextMode(context) == TERRAIN_FLAT) return 0;
    SurfaceAddress origin = address;
    origin.radial = 0;
    origin.u -= origin.u % SIDE;
    origin.v -= origin.v % SIDE;
    // At a three-face vertex a single unfolding may omit a root.
    bool edgeU = origin.u < MARGIN || origin.u + SIDE + MARGIN > SURFACE_FACE_BLOCKS;
    bool edgeV = origin.v < MARGIN || origin.v + SIDE + MARGIN > SURFACE_FACE_BLOCKS;
    if (edgeU && edgeV) return LIMIT;
    typedef struct CrownTile {
        SurfaceAddress origin;
        uint64_t generation;
        uint32_t seed;
        int ceiling;
        bool valid;
    } CrownTile;
    static _Thread_local CrownTile cache[16];
    uint32_t seed = world->context.seed;
    uint64_t generation = TerrainCubeContextGeneration(context);
    CrownTile *entry = &cache[((origin.u / SIDE) & 3) + 4 * ((origin.v / SIDE) & 3)];
    if (entry->valid && entry->generation == generation && entry->seed == seed &&
        SurfaceAddressEqual(entry->origin, origin)) return entry->ceiling;
    int ceiling = 0;
    for (int u = -MARGIN; u < SIDE + MARGIN; ++u) {
        for (int v = -MARGIN; v < SIDE + MARGIN; ++v) {
            SurfaceAddress root = origin;
            root.u += u;
            root.v += v;
            if (!SurfaceAddressIsValid(root) &&
                !SurfaceCellOffset(origin, u, v, 0, &root)) return LIMIT;
            if (!PotentialRoot(root, seed)) continue;
            TerrainCubeColumn column;
            if (!TerrainCubeSampleColumn(context, root, &column)) return LIMIT;
            int ground = (int)lroundf(column.terrain.elevation);
            if (ground <= CUBE_TREE_MAX_ROOT && ground + CUBE_TREE_TOP_MARGIN > ceiling)
                ceiling = ground + CUBE_TREE_TOP_MARGIN;
        }
    }
    *entry = (CrownTile){origin, generation, seed, ceiling, true};
    return ceiling;
}

static bool CubeTreeCandidateAt(const TerrainCubeContext *context,
                                SurfaceAddress root, uint32_t seed,
                                FloraTaxonId *outTaxon)
{
    if (TerrainCubeContextMode(context) == TERRAIN_FLAT ||
        !SurfaceAddressIsValid(root)) return false;
    TerrainCubeColumn column;
    if (!TerrainCubeSampleColumn(context, root, &column)) return false;
    const SurfaceTerrainSample *surface = &column.terrain;
    if (surface->landform.hasWater ||
        surface->landform.kind == LANDFORM_DRY_CHANNEL) return false;
    uint32_t hash = CubeFloraHash(root, 1303u, seed);
    if (!StandRoot(&column, seed, hash)) return false;
    int height = (int)lroundf(surface->elevation);
    if (height <= (int)lroundf(surface->seaLevel) ||
        height > CUBE_TREE_MAX_ROOT - 1320*fabsf(column.direction.y)) return false;

    BlockType substrate = BLOCK_AIR;
    if (!TerrainCubeBlock(context, &column, height, &substrate)) return false;
    FloraHabitat habitat = TerrainHomeFloraHabitat(surface, substrate);
    if (surface->biome == BIOME_MOUNTAIN && hash % 149u != 0) {
        /* Moist, shaded pockets favour spruce alongside the open-grown pine. */
        habitat.moisture = fmaxf(habitat.moisture, .67f);
        habitat.usableLight = .41f;
    }
    FloraTaxonId taxon = FloraSelectTaxon(&habitat, hash, true);
    if (taxon == FLORA_TAXON_COUNT) return false;
    if (outTaxon) *outTaxon = taxon;
    return true;
}

static int CompareAddress(SurfaceAddress a, SurfaceAddress b)
{
    if (a.face != b.face) return a.face < b.face ? -1 : 1;
    if (a.u != b.u) return a.u < b.u ? -1 : 1;
    if (a.v != b.v) return a.v < b.v ? -1 : 1;
    return 0;
}

static bool CubeShouldPlaceTree(const TerrainCubeContext *context,
                                SurfaceAddress root, uint32_t seed,
                                FloraTaxonId *outTaxon)
{
    FloraTaxonId taxon = FLORA_TAXON_COUNT;
    if (!CubeTreeCandidateAt(context, root, seed, &taxon)) return false;
    if (outTaxon) *outTaxon = taxon;
    uint32_t priority = CubeFloraHash(root, 1307u, seed);
    int crownRadius = HomeTreeCrownRadius(taxon);
    if (crownRadius < CUBE_TREE_MIN_SPACING)
        crownRadius = CUBE_TREE_MIN_SPACING;
    for (int du = -CUBE_TREE_MAX_CROWN_RADIUS;
         du <= CUBE_TREE_MAX_CROWN_RADIUS; du++) {
        for (int dv = -CUBE_TREE_MAX_CROWN_RADIUS;
             dv <= CUBE_TREE_MAX_CROWN_RADIUS; dv++) {
            if (du == 0 && dv == 0) continue;
            SurfaceAddress neighbor;
            if (!SurfaceCellOffset(root, du, dv, root.radial, &neighbor))
                continue;
            /* Every neighbor below is sampled in full, and only a hash hit can
             * ever be a tree (StandRoot uses a subset of PotentialRoot's lanes).
             * Rejecting the other ~95% here is what keeps one section job from
             * taking thousands of column samples. */
            if (!PotentialRoot(neighbor, seed)) continue;
            FloraTaxonId neighborTaxon = FLORA_TAXON_COUNT;
            if (SurfaceAddressEqual(root, neighbor) ||
                !CubeTreeCandidateAt(context, neighbor, seed,
                                     &neighborTaxon)) continue;
            int neighborRadius = HomeTreeCrownRadius(neighborTaxon);
            int required = crownRadius > neighborRadius
                ? crownRadius : neighborRadius;
            if (required < CUBE_TREE_MIN_SPACING)
                required = CUBE_TREE_MIN_SPACING;
            int distance = abs(du) > abs(dv) ? abs(du) : abs(dv);
            if (distance > required) continue;
            uint32_t neighborPriority = CubeFloraHash(neighbor, 1307u, seed);
            if (neighborPriority < priority ||
                (neighborPriority == priority &&
                 CompareAddress(neighbor, root) < 0)) return false;
        }
    }
    return true;
}

bool TerrainCubeHomeTreeAt(const TerrainCubeContext *context,
                           SurfaceAddress root, TerrainCubeHomeTree *outTree)
{
    if (!outTree || !context || !SurfaceAddressIsValid(root)) return false;
    root.radial = 0;
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!snapshot || snapshot->context.kind != WORLD_SURFACE_HOME ||
        snapshot->context.topology.kind != SURFACE_TOPOLOGY_CUBE_GRID)
        return false;
    uint32_t seed = snapshot->context.seed;
    FloraTaxonId taxon = FLORA_TAXON_COUNT;
    if (!PotentialRoot(root, seed) ||
        !CubeShouldPlaceTree(context, root, seed, &taxon)) return false;
    TerrainCubeColumn column;
    if (!TerrainCubeSampleColumn(context, root, &column)) return false;
    int base = (int)lroundf(column.terrain.elevation) + 1;
    root.radial = base;
    const FloraTaxon *taxonInfo = FloraTaxonAt(taxon);
    if (!taxonInfo) return false;
    uint32_t shapeHash = CubeFloraHash(root, 1319u, seed);
    HomeTreeShapeSpec spec = {
        .seed = seed,
        .rootX = root.u,
        .baseY = base,
        .rootZ = root.v,
        .taxonId = taxon,
        .shapeHash = shapeHash,
        .primaryBlock = taxonInfo->primaryBlock,
        .accentBlock = taxonInfo->accentBlock
    };
    HomeTreeShapeBounds bounds;
    if (!HomeTreeShapeBoundsAt(&spec, &bounds)) return false;
    *outTree = (TerrainCubeHomeTree){
        .root = root,
        .baseY = base,
        .taxonId = taxon,
        .shapeHash = shapeHash,
        .bounds = bounds
    };
    return true;
}

typedef struct TreeEmitContext {
    Chunk *chunk;
    SurfaceCubeChunkKey key;
    int sectionY;
    SurfaceAddress root;
    bool emitted;
} TreeEmitContext;

static bool EmitCubeTreeBlock(void *opaque, int shapeU, int y, int shapeV,
                              BlockType type, bool replace)
{
    TreeEmitContext *context = opaque;
    int du = shapeU - context->root.u;
    int dv = shapeV - context->root.v;
    SurfaceAddress cell;
    if (!SurfaceCellOffset(context->root, du, dv, y, &cell)) return false;
    SurfaceCubeChunkKey key;
    if (!SurfaceCubeChunkAt(cell, &key) ||
        !SurfaceCubeChunkKeyEqual(key, context->key)) return true;
    int section = SurfaceSectionYFromBlockY(cell.radial);
    if (context->sectionY != INT_MIN && section != context->sectionY)
        return true;
    ChunkSection *target = ChunkGetSection(context->chunk, section, true);
    if (!target) return false;
    int lx = cell.u % CHUNK_SIZE;
    int lz = cell.v % CHUNK_SIZE;
    int ly = SurfaceSectionLocalYFromBlockY(cell.radial);
    if (replace || target->blocks[lx][ly][lz] == BLOCK_AIR) {
        target->blocks[lx][ly][lz] = (unsigned short)type;
        context->emitted = true;
    }
    return true;
}

static bool SameTree(const FloraStructureInstance *structure,
                     SurfaceAddress root, FloraStructureKind kind)
{
    return structure->kind == kind && structure->cubeNative &&
        SurfaceAddressEqual(structure->rootAddress, root);
}

static void RegisterCubeTree(Chunk *chunk, SurfaceAddress root,
                             FloraTaxonId taxon, uint32_t shapeHash,
                             const HomeTreeShapeBounds *bounds, int base)
{
    if (!chunk || !bounds) return;
    for (int i = 0; i < chunk->floraStructureCount; i++)
        if (SameTree(&chunk->floraStructures[i], root,
                     FLORA_STRUCTURE_HOME_TREE)) return;
    if (chunk->floraStructureCount >= MAX_CHUNK_FLORA_STRUCTURES) return;
    const FloraTaxon *taxonInfo = FloraTaxonAt(taxon);
    if (!taxonInfo) return;
    chunk->floraStructures[chunk->floraStructureCount++] =
        (FloraStructureInstance){
            .kind = FLORA_STRUCTURE_HOME_TREE,
            .taxonId = taxon,
            .shapeHash = shapeHash,
            .rootX = root.u,
            .groundY = base - 1,
            .rootZ = root.v,
            .minY = bounds->minY,
            .maxY = bounds->maxY,
            .primaryBlock = taxonInfo->primaryBlock,
            .accentBlock = taxonInfo->accentBlock,
            .windResponse = taxonInfo->windResponse,
            .cubeNative = true,
            .rootAddress = root,
            .minU = bounds->minX - root.u,
            .maxU = bounds->maxX - root.u,
            .minV = bounds->minZ - root.v,
            .maxV = bounds->maxZ - root.v
        };
}

/* Clumps use the same spherical field across face and chunk boundaries.
 * Keep the old stand cores and put flowers in the gaps around them. */
static BlockType MeadowCover(float patch, uint32_t hash)
{
    if ((hash >> 8) % 100u >= 24) return BLOCK_AIR;
    if (patch < .32f) return BLOCK_POPPY;
    if (patch < .39f) return BLOCK_CORNFLOWER;
    if (patch < .46f) return BLOCK_DAISY;
    if (patch < .51f) return BLOCK_CLOVER;
    if (patch < .57f) return BLOCK_BUTTERCUP;
    if (patch < .65f) return BLOCK_LUPINE;
    return BLOCK_DRY_GRASS;
}

// Only sample adjacent columns for potential colonists. Most sites are
// rejected by substrate or spacing before the slope calculation.
static BlockType PioneerCover(const TerrainCubeColumn *column, BlockType ground, uint32_t hash)
{
    const SurfaceTerrainSample *s = &column->terrain;
    if (s->biome == BIOME_SNOW || s->elevation > 2400 || s->strata.iceDepth ||
        s->bathymetry.waterDepth || s->landform.hasWater) return BLOCK_AIR;
    bool bar = s->landform.sedimentDepth > 0 &&
        (ground == BLOCK_SILT || ground == BLOCK_GRAVEL || ground == BLOCK_RIVER_PEBBLES ||
         ground == BLOCK_SAND || ground == BLOCK_CRACKED_MUD);
    bool rock = ground == BLOCK_LIMESTONE || ground == BLOCK_SHALE || ground == BLOCK_GRANITE ||
                ground == BLOCK_BASALT || ground == BLOCK_ANDESITE;
    if ((!bar && !rock) || hash % (bar ? 7u : 17u)) return BLOCK_AIR;
    TerrainSite site;
    if (!TerrainSiteAt(column->owner, column->address, &site)) return BLOCK_AIR;
    if (bar && site.slope < .42f) {
        if (site.moisture >= .62f) return hash & 256u ? BLOCK_MARSH_IRIS : BLOCK_CATTAIL;
        if (site.moisture < .32f) return BLOCK_DRY_GRASS;
        return BLOCK_TALL_GRASS;
    }
    if (rock && site.slope < .85f) return site.moisture > .54f ? BLOCK_MOSS_CARPET : BLOCK_LICHEN;
    return BLOCK_AIR;
}

static BlockType StandCover(const TerrainCubeColumn *column, BlockType substrate,
                            uint32_t seed, uint32_t hash)
{
    const SurfaceTerrainSample *s = &column->terrain;
    BlockType pioneer = PioneerCover(column, substrate, hash);
    if (pioneer != BLOCK_AIR) return pioneer;
    if (substrate == BLOCK_SAND && s->biome == BIOME_DESERT && hash % 23u == 0)
        return hash & 1u ? BLOCK_DESERT_SCRUB : BLOCK_DRY_GRASS;
    if (substrate == BLOCK_MUD && s->biome == BIOME_SWAMP && hash % 9u == 0)
        return hash & 1u ? BLOCK_MARSH_IRIS : BLOCK_CATTAIL;
    if (substrate != BLOCK_GRASS || !TerrainCubeWoodedStand(column, seed)) {
        BlockType cover = TerrainHomeGroundCover(s, substrate, hash);
        if (cover != BLOCK_AIR || substrate != BLOCK_GRASS || s->biome == BIOME_SNOW)
            return cover;
        return MeadowCover(TerrainDirectionalNoise(seed, column->direction, .064f, 983u), hash);
    }

    float patch = TerrainDirectionalNoise(seed, column->direction, .064f, 983u);
    unsigned roll = hash % 100u;
    if (patch < .36f) return roll < 7 ? BLOCK_LEAF_LITTER : MeadowCover(patch, hash);
    if (roll >= 65 && roll < 76) {
        if (patch > .64f) return (hash & 256u) ? BLOCK_CHANTERELLE : BLOCK_WOOD_SORREL;
        if (patch > .56f) return (hash & 256u) ? BLOCK_BERRY_BUSH : BLOCK_WILD_STRAWBERRY;
        if (patch > .48f) return BLOCK_PINE_LITTER;
        return MeadowCover(patch, hash);
    }
    if (patch > .61f) {
        if (roll < 36) return BLOCK_BRACKEN;
        if (roll < 62) return BLOCK_MOSS_CARPET;
    } else if (patch > .51f && roll < 31) {
        return s->biome == BIOME_MOUNTAIN ? BLOCK_HEATHER : BLOCK_FERN;
    }
    return hash % 13u == 0 || roll >= 84 ? BLOCK_LEAF_LITTER : BLOCK_AIR;
}

bool TerrainCubeGenerateHomeCover(const TerrainCubeContext *context,
                                  Chunk *staging, int sectionY)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!snapshot || !staging) return false;
    if (snapshot->context.kind != WORLD_SURFACE_HOME ||
        TerrainCubeContextMode(context) == TERRAIN_FLAT) return true;
    SurfaceCubeChunkKey key = staging->cubeKey;
    uint32_t seed = snapshot->context.seed;
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        SurfaceAddress root = {key.bodyId, key.face, key.u * CHUNK_SIZE + u,
                               key.v * CHUNK_SIZE + v, 0};
        TerrainCubeColumn column;
        if (!TerrainCubeSampleColumn(context, root, &column)) return false;
        const SurfaceTerrainSample *surface = &column.terrain;
        int height = (int)lroundf(surface->elevation);
        int y = height + 1;
        if (sectionY != INT_MIN && SurfaceSectionYFromBlockY(y) != sectionY) continue;
        WorldCell cell = ChunkGetLocalCell(staging, u, y, v);
        if (cell.block != BLOCK_AIR) continue;
        BlockType cover = BLOCK_AIR;
        if (cell.waterVolume) {
            float level = surface->seaLevel;
            if (surface->landform.hasWater) level = fmaxf(level, surface->landform.waterLevel);
            /* Confine shoreline plants to one or two submerged cells. */
            if ((int)floorf(level) <= height + 2) {
                uint32_t shore = CubeFloraHash(root, 0x51a7u, seed);
                cover = TerrainHomeShoreCover(surface->biome, shore);
                if (cover == BLOCK_AIR && shore % 11u == 0) {
                    if (surface->biome == BIOME_SWAMP || surface->landform.hasWater)
                        cover = (int)floorf(level) == y ? BLOCK_CATTAIL : BLOCK_AIR;
                    else if (surface->biome != BIOME_SNOW) cover = BLOCK_EELGRASS;
                }
            }
        } else if (height >= 4 && !surface->landform.hasWater) {
            BlockType substrate;
            if (!TerrainCubeBlock(context, &column, height, &substrate)) return false;
            cover = StandCover(&column, substrate, seed, CubeFloraHash(root, 1327u, seed));
        }
        if (cover != BLOCK_AIR && !ChunkSetLocalBlock(staging, u, y, v, cover)) return false;
    }
    return true;
}

bool TerrainCubeGenerateHomeTrees(const TerrainCubeContext *context,
                                  Chunk *staging, int sectionY)
{
    if (!context || !staging || !staging->cubeGrid ||
        TerrainCubeContextMode(context) == TERRAIN_FLAT) return true;
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!snapshot || snapshot->context.kind != WORLD_SURFACE_HOME ||
        snapshot->context.topology.kind != SURFACE_TOPOLOGY_CUBE_GRID)
        return true;
    SurfaceCubeCandidate neighbors[SURFACE_CUBE_NEIGHBORHOOD_CAPACITY];
    unsigned neighborCount = 0;
    if (!SurfaceCubeNeighborhood(staging->cubeKey, CUBE_TREE_MARGIN_CHUNKS,
            neighbors, SURFACE_CUBE_NEIGHBORHOOD_CAPACITY,
            &neighborCount)) return false;
    for (unsigned n = 0; n < neighborCount; n++) {
        SurfaceCubeChunkKey rootChunk = neighbors[n].key;
        for (int lv = 0; lv < CHUNK_SIZE; lv++) {
            for (int lu = 0; lu < CHUNK_SIZE; lu++) {
                SurfaceAddress root = {rootChunk.bodyId, rootChunk.face,
                    rootChunk.u * CHUNK_SIZE + lu,
                    rootChunk.v * CHUNK_SIZE + lv, 0};
                TerrainCubeHomeTree tree;
                if (!TerrainCubeHomeTreeAt(context, root, &tree)) continue;
                root = tree.root;
                const FloraTaxon *taxonInfo = FloraTaxonAt(tree.taxonId);
                if (!taxonInfo) continue;
                HomeTreeShapeSpec spec = {
                    .seed = snapshot->context.seed,
                    .rootX = root.u,
                    .baseY = tree.baseY,
                    .rootZ = root.v,
                    .taxonId = tree.taxonId,
                    .shapeHash = tree.shapeHash,
                    .primaryBlock = taxonInfo->primaryBlock,
                    .accentBlock = taxonInfo->accentBlock
                };
                TreeEmitContext emit = {
                    .chunk = staging, .key = staging->cubeKey,
                    .sectionY = sectionY, .root = root
                };
                if (!HomeTreeShapeEmit(&spec, EmitCubeTreeBlock, &emit))
                    return false;
                if (emit.emitted)
                    RegisterCubeTree(staging, root, tree.taxonId,
                                     tree.shapeHash, &tree.bounds,
                                     tree.baseY);
            }
        }
    }
    return true;
}
