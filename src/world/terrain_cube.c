#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"

#include "world/planet_landform_strategy.h"
#include "world/terrain_geology_internal.h"
#include "world/terrain_littoral_internal.h"
#include "world/terrain_mountains_internal.h"
#include "world/subsurface.h"
#include "world/volcano_history_cache.h"
#include "world/terrain_generation.h"
#include "raymath.h"

#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>

struct TerrainCubeContext {
    WorldSurfaceSnapshot snapshot;
    TerrainMode mode;
    uint64_t generation;
    uint64_t sampleIdentity;
    PlanetLandformStrategy strategy;
    LandformAtlas *atlas;
    SubsurfaceParams subsurface;
    pthread_mutex_t referencesMutex;
    unsigned int references;
    bool historyEnabled;
};

static LandformBaseline CubeBaseline(Vector3 direction, void *user)
{
    const TerrainCubeContext *context = user;
    uint32_t seed = context->snapshot.context.seed;
    if (context->snapshot.context.kind == WORLD_SURFACE_HOME) {
        SurfaceTerrainSample sample = {0};
        float elevation = TerrainHomeBaselineAtDirection(seed, direction, &sample);
        float latitude = fabsf(direction.y);
        float rain = .65f - .56f*expf(-powf((latitude - .45f)/.19f, 2));
        return (LandformBaseline){elevation, rain, .25f + .6f*sample.ridge};
    }
    PlanetSurfaceSample sample = {0};
    float elevation = TerrainPlanetBaselineAtGeographic(seed, &context->snapshot.planetProfile,
        atan2f(direction.z, direction.x), atan2f(direction.y, hypotf(direction.x, direction.z)), &sample);
    float warmth = Clamp((sample.meanTemperature - 263.15f)/20, 0, 1);
    return (LandformBaseline){elevation,
        Clamp(sample.moisture*warmth*(1 - sample.iceCoverage), 0, 1),
        Clamp(.25f + .6f*sample.ridge, 0, 1)};
}

TerrainCubeContext *TerrainCubeContextCreate(const WorldSurfaceSnapshot *snapshot,
                                             TerrainMode mode, uint64_t generation)
{
    if (!snapshot || !snapshot->context.active ||
        (snapshot->context.kind != WORLD_SURFACE_HOME && snapshot->context.kind != WORLD_SURFACE_PLANET) ||
        snapshot->context.topology.kind != SURFACE_TOPOLOGY_CUBE_GRID ||
        snapshot->context.topology.version != SURFACE_CUBE_TOPOLOGY_VERSION ||
        (mode != TERRAIN_FLAT && mode != TERRAIN_VARIED) ||
        (snapshot->context.kind == WORLD_SURFACE_PLANET && !snapshot->planetProfile.hasSolidSurface)) return NULL;
    TerrainCubeContext *context = calloc(1, sizeof(*context));
    if (!context) return NULL;
    context->snapshot = *snapshot;
    context->mode = mode;
    context->generation = generation;
    context->references = 1;
    context->historyEnabled = TerrainGenerationVersion() >= TERRAIN_GENERATION_VOLCANO_HISTORY;
    if (pthread_mutex_init(&context->referencesMutex, NULL) != 0) { free(context); return NULL; }
    context->strategy = PlanetLandformStrategyForSurface(snapshot->context.kind,
        snapshot->context.seed, &snapshot->planetProfile);
    // Cache only immutable inputs. A new process or world generation may
    // reuse the same columns, but a different mode or planet profile may not.
    uint64_t identity = PlanetLandformStrategyFingerprint(&context->strategy);
    identity = LandformFingerprintValue(identity, mode);
    context->sampleIdentity = LandformFingerprintValue(identity, context->historyEnabled);
    context->subsurface = (SubsurfaceParams){snapshot->context.seed, 1, TERRAIN_CUBE_MIN_RADIAL + 2,
        4, 36, .55f};
    if (snapshot->context.kind == WORLD_SURFACE_PLANET) {
        const PlanetProfile *p = &snapshot->planetProfile;
        context->subsurface.activity = Clamp(.72f + p->terrainRoughness*.38f, .55f, 1.35f);
        context->subsurface.aquiferChance = Clamp(p->oceanCoverage*.95f, 0, .88f);
        if (p->style == SOLAR_STYLE_LAVA) {
            context->subsurface.activity = fmaxf(context->subsurface.activity, 1.18f);
            context->subsurface.aquiferLevel = 42;
            context->subsurface.aquiferChance = .72f;
        } else if (p->style == SOLAR_STYLE_ICE) {
            context->subsurface.activity *= .88f;
            context->subsurface.aquiferLevel = 32;
            context->subsurface.aquiferChance = .54f;
        } else if (p->style == SOLAR_STYLE_DESERT) {
            context->subsurface.activity *= .94f;
            context->subsurface.aquiferChance *= .22f;
        } else if (p->style == SOLAR_STYLE_CRATER) {
            context->subsurface.activity = fmaxf(context->subsurface.activity, 1.05f);
            context->subsurface.aquiferChance *= .12f;
        }
    }
    if (mode != TERRAIN_FLAT && (context->strategy.capabilities & LANDFORM_HAS_DRAINAGE)) {
        LandformBuildInput build = PlanetLandformBuildInput(&context->strategy);
        build.resolveValleys = snapshot->context.kind == WORLD_SURFACE_HOME;
        build.baseline = CubeBaseline;
        build.user = context;
        context->atlas = LandformBuildWithInput(&build);
        if (!context->atlas) { TerrainCubeContextRelease(context); return NULL; }
        context->atlas->terraces = true;
        context->atlas->mountainBanks = snapshot->context.kind == WORLD_SURFACE_HOME;
    }
    return context;
}

TerrainCubeContext *TerrainCubeContextRetain(TerrainCubeContext *context)
{
    if (!context) return NULL;
    pthread_mutex_lock(&context->referencesMutex);
    bool valid = context->references < UINT_MAX;
    if (valid) context->references++;
    pthread_mutex_unlock(&context->referencesMutex);
    return valid ? context : NULL;
}

void TerrainCubeContextRelease(TerrainCubeContext *context)
{
    if (!context) return;
    pthread_mutex_lock(&context->referencesMutex);
    bool destroy = --context->references == 0;
    pthread_mutex_unlock(&context->referencesMutex);
    if (destroy) {
        LandformDestroy(context->atlas);
        pthread_mutex_destroy(&context->referencesMutex);
        free(context);
    }
}

const WorldSurfaceSnapshot *TerrainCubeContextSnapshot(const TerrainCubeContext *context)
{ return context ? &context->snapshot : NULL; }
uint64_t TerrainCubeContextGeneration(const TerrainCubeContext *context)
{ return context ? context->generation : 0; }
uint64_t TerrainCubeContextSampleIdentity(const TerrainCubeContext *context)
{ return context ? context->sampleIdentity : 0; }
TerrainMode TerrainCubeContextMode(const TerrainCubeContext *context)
{ return context ? context->mode : TERRAIN_VARIED; }

/* The primed block described in terrain_cube_internal.h. Heap-allocated on
 * first use so an idle thread carries a pointer, not 320 KB of static TLS. */
typedef struct TerrainCubeColumnBlock {
    const TerrainCubeContext *context;
    uint64_t generation;
    TerrainMode mode;
    uint32_t seed;
    SurfaceCubeChunkKey key;
    TerrainCubeColumn columns[CHUNK_SIZE * CHUNK_SIZE];
} TerrainCubeColumnBlock;

static _Thread_local TerrainCubeColumnBlock *primedColumns;

static bool PrimedBlockMatches(const TerrainCubeContext *context,
                               SurfaceCubeChunkKey key)
{
    const TerrainCubeColumnBlock *block = primedColumns;
    if (!block || block->context != context ||
        block->generation != context->generation ||
        block->mode != context->mode ||
        block->seed != context->snapshot.context.seed) return false;
    return SurfaceCubeChunkKeyEqual(block->key, key);
}

/* The block must belong to this exact context. Two contexts at the same
 * generation and the same chunk key are otherwise indistinguishable, and a
 * lookup that skipped the context would answer one world's column with
 * another's -- which is silent, deterministic-looking corruption. */
static bool PrimedBlockSlot(const TerrainCubeContext *context,
                            SurfaceAddress address, uint64_t *outSlot)
{
    SurfaceCubeChunkKey key;
    if (!SurfaceCubeChunkAt(address, &key) ||
        !primedColumns->context || primedColumns->context != context ||
        !PrimedBlockMatches(context, key)) return false;
    *outSlot = (uint64_t)(address.u % CHUNK_SIZE) * CHUNK_SIZE +
               (uint64_t)(address.v % CHUNK_SIZE);
    return true;
}

void TerrainCubeColumnsDrop(void)
{
    free(primedColumns);
    primedColumns = NULL;
}

bool TerrainCubeColumnsPrime(const TerrainCubeContext *context,
                             SurfaceCubeChunkKey key)
{
    if (!context || !SurfaceCubeChunkKeyIsValid(key) ||
        key.bodyId != context->snapshot.context.bodyId) return false;
    if (PrimedBlockMatches(context, key)) return true;
    /* Build the complete block before installing it. A partially filled block
     * would answer a lookup with a column that was never sampled. */
    TerrainCubeColumnBlock *block = malloc(sizeof(*block));
    if (!block) return false;
    *block = (TerrainCubeColumnBlock){
        .context = context,
        .generation = context->generation,
        .mode = context->mode,
        .seed = context->snapshot.context.seed,
        .key = key
    };
    TerrainCubeColumnsDrop();
    primedColumns = block;
    /* Prime under a sentinel key so a nested sample never reads a slot that is
     * still being filled; the real key is installed at the end. */
    SurfaceCubeChunkKey sentinel = key;
    sentinel.u = -1;
    primedColumns->key = sentinel;
    for (int u = 0; u < CHUNK_SIZE; u++) {
        for (int v = 0; v < CHUNK_SIZE; v++) {
            SurfaceAddress address = {key.bodyId, key.face,
                key.u * CHUNK_SIZE + u, key.v * CHUNK_SIZE + v, 0};
            TerrainCubeColumn *column =
                &primedColumns->columns[u * CHUNK_SIZE + v];
            if (!TerrainCubeSampleColumn(context, address, column)) {
                TerrainCubeColumnsDrop();
                return false;
            }
        }
    }
    primedColumns->key = key;
    return true;
}

// A single winter margin for ocean and coastal tundra. Broad currents bend
// it over tens of kilometres. Leads and inlets break up only the fringe.
// The relief of the seabed must never open gaps in solid pack ice.
static bool PolarFrost(uint32_t seed, Vector3 direction, float elevation)
{
    float pole = fabsf(direction.y);
    float chill = pole + Clamp((elevation - HOME_SEA_LEVEL) / 31000, 0, .04f);
    if (chill < .80f) return false;
    if (chill > .98f) return true;
    float current = TerrainDirectionalNoise(seed, direction, 1.0f / 38900, 1297u) - .5f;
    float inlet = TerrainDirectionalNoise(seed, direction, 1.0f / 5900, 1319u) - .5f;
    float lead = TerrainDirectionalNoise(seed, direction, 1.0f / 870, 1361u) - .5f;
    float margin = .91f + Clamp(.165f * current + .048f * inlet + .009f * lead, -.085f, .065f);
    return chill >= margin;
}

bool TerrainCubeSampleColumn(const TerrainCubeContext *context,
                              SurfaceAddress address, TerrainCubeColumn *out)
{
    return TerrainCubeSampleColumnAtStep(context, address, 1, out);
}

bool TerrainCubeSampleColumnAtStep(const TerrainCubeContext *context,
                                    SurfaceAddress address, int step, TerrainCubeColumn *out)
{
    if (step <= 0 || step > SURFACE_FACE_BLOCKS) return false;
    /* A primed block turns the job's repeated sweeps into array reads. Lookups
     * outside the primed chunk fall through and are never stored: the block only
     * ever holds complete, sampled chunks. */
    if (step == 1 && context && out && primedColumns) {
        uint64_t slot;
        if (PrimedBlockSlot(context, address, &slot)) {
            *out = primedColumns->columns[slot];
            return true;
        }
    }

    if (!context || !out || !SurfaceAddressIsValid(address) ||
        address.bodyId != context->snapshot.context.bodyId) return false;
    address.radial = 0;
    TerrainCubeColumn column = {.owner = context, .address = address, .generation = context->generation};
    column.direction = SurfaceAddressDirection(address);
    SurfaceTerrainSample *s = &column.terrain;
    uint32_t seed = context->snapshot.context.seed;
    bool home = context->snapshot.context.kind == WORLD_SURFACE_HOME;
    if (context->mode == TERRAIN_FLAT) {
        s->elevation = 8; s->seaLevel = -1; s->continentalness = 1;
        s->biome = BIOME_PLAINS;
    } else if (home) {
        s->elevation = TerrainHomeBaselineAtStep(seed, column.direction, step, s);
        s->seaLevel = HOME_SEA_LEVEL;
        float climate = TerrainDirectionalNoise(seed, column.direction, .0018f, 503u);
        s->biome = s->elevation >= 480 || s->ridge > .76f ? BIOME_MOUNTAIN
            : climate < .35f ? BIOME_DESERT
            : climate > .64f ? BIOME_FOREST : BIOME_PLAINS;
    } else {
        const PlanetProfile *p = &context->snapshot.planetProfile;
        s->elevation = TerrainPlanetBaselineAtGeographic(seed, p,
            atan2f(column.direction.z, column.direction.x),
            atan2f(column.direction.y, hypotf(column.direction.x, column.direction.z)), &column.planet);
        s->seaLevel = (float)PlanetSeaLevelForProfile(p->style, p);
        s->continentalness = column.planet.continentalness;
        s->erosion = column.planet.erosion;
        s->ridge = column.planet.ridge;
        s->peak = column.planet.peak;
        s->trench = column.planet.trench;
    }
    s->landform.elevation = s->elevation;
    if (context->atlas) {
        s->landform = LandformSampleAt(context->atlas, column.direction, s->elevation);
        if (!(context->strategy.capabilities & LANDFORM_HAS_SEDIMENT)) s->landform.sedimentDepth = 0;
        if (s->strata.iceDepth > 0) {
            float cut = fmaxf(0, s->elevation - s->landform.elevation);
            s->strata.iceDepth = (uint16_t)fmaxf(0, s->strata.iceDepth - roundf(cut));
        }
        s->elevation = s->landform.elevation;
        s->slope = s->landform.slope;
    }
    if (!home && context->mode != TERRAIN_FLAT && context->historyEnabled) {
        VolcanoHistoricalTerrain history = VolcanoHistoricalTerrainAt(seed,
            &context->snapshot.planetProfile, column.direction);
        s->historicalDepth = history.depth;
        s->historicalRock = VolcanoHistoricalRockBlock(history.rock);
        s->elevation += history.depth;
    }
    s->elevation = Clamp(s->elevation, TERRAIN_CUBE_MIN_RADIAL + 2, TERRAIN_CUBE_GROUND_CEILING);
    if (home && context->mode != TERRAIN_FLAT) TerrainLittoralCave(seed, column.direction, step, s);
    // Once a valley cuts through a roof, the exposed surface is the
    // passage floor. Discarding only the void would seal the entrance
    // with a vertical wall as high as the original passage.
    if (s->strata.layers.cavities) {
        TerrainLayers *layers = &s->strata.layers;
        bool dryLower = layers->lowerMask && layers->spans[0].low == layers->spans[0].waterEnd;
        s->elevation = TerrainLayersErode(layers,s->elevation);
        // A breached dry aquifer is an inland depression isolated from
        // the ocean. Both near and distant columns use this local datum.
        if (dryLower && !layers->cavities && s->elevation < s->seaLevel) {
            s->seaLevel = floorf(s->elevation)-1;
            s->landform.hasWater = false;
        }
        s->landform.elevation = s->elevation;
    }
    s->bathymetry.seaLevel = (int)s->seaLevel;
    s->bathymetry.seabedY = (int)lroundf(s->elevation);
    s->bathymetry.waterDepth = s->seaLevel >= 0 ?
        (int)fmaxf(0, s->seaLevel - s->bathymetry.seabedY) : 0;
    int depth = s->bathymetry.waterDepth;
    if (!home || !depth || s->bathymetry.zone == BATHYMETRY_ZONE_LAND)
        s->bathymetry.zone = depth == 0 ? BATHYMETRY_ZONE_LAND : depth <= 6 ? BATHYMETRY_ZONE_COAST
            : depth <= 20 ? BATHYMETRY_ZONE_SHELF : depth <= 200 ? BATHYMETRY_ZONE_SLOPE : BATHYMETRY_ZONE_ABYSSAL_PLAIN;
    bool stack = home && s->continentalness < .5f && s->continentalness > .42f &&
                 s->bathymetry.material == BATHYMETRY_MATERIAL_ROCK;
    bool cliff = home && s->continentalness >= .5f && s->continentalness < .514f &&
                 s->ridge > .42f;
    if (!home || depth <= 200)
        s->bathymetry.material = stack || cliff ? BATHYMETRY_MATERIAL_ROCK :
            depth <= 20 ? BATHYMETRY_MATERIAL_SAND : BATHYMETRY_MATERIAL_SEDIMENT;
    // Keep higher snowfields on the aspect- and slope-aware mountain model.
    if (home && context->mode != TERRAIN_FLAT) {
        bool lake = s->landform.kind == LANDFORM_LAKE && s->landform.hasWater;
        float surface = lake ? fmaxf(s->elevation, s->landform.waterLevel) : s->elevation;
        if ((lake || surface < 1300) && PolarFrost(seed, column.direction, surface))
            s->biome = BIOME_SNOW;
    }
    if (home && s->biome == BIOME_PLAINS && !depth && s->elevation <= s->seaLevel + 12 &&
        s->slope <= 2.4f && TerrainDirectionalNoise(seed, column.direction, .0024f, 607u) > .55f)
        s->biome = BIOME_SWAMP;
    *out = column;
    return true;
}

bool TerrainCubeBlock(const TerrainCubeContext *context, const TerrainCubeColumn *column,
                       int radial, BlockType *out)
{
    if (!context || !column || !out || column->owner != context ||
        column->address.bodyId != context->snapshot.context.bodyId ||
        column->generation != context->generation || !SurfaceAddressIsValid(column->address) ||
        radial < TERRAIN_CUBE_MIN_RADIAL || radial >= SURFACE_MAX_Y_EXCLUSIVE) return false;
    const SurfaceTerrainSample *s = &column->terrain;
    int height = (int)lroundf(s->elevation), depth = height - radial;
    bool home = context->snapshot.context.kind == WORLD_SURFACE_HOME;
    SolarBodyStyle style = context->snapshot.planetProfile.style;
    SurfaceAddress cell = column->address; cell.radial = radial;
    uint32_t hash = SurfaceCubeCellHash(cell) ^ context->snapshot.context.seed;
    BlockType type = BLOCK_AIR;
    if (radial == TERRAIN_CUBE_MIN_RADIAL) type = BLOCK_BEDROCK;
    else if (s->strata.layers.count && TerrainLayersBlock(&s->strata.layers,radial,out))
        return true;
    else if (depth < 0) {
        if (s->seaLevel >= 0 && radial <= (int)s->seaLevel) {
            type = !home && style == SOLAR_STYLE_LAVA ? BLOCK_LAVA : BLOCK_WATER;
            if (radial == (int)s->seaLevel && !home &&
                (style == SOLAR_STYLE_ICE || column->planet.iceCoverage > .64f))
                type = BLOCK_ICE;
        } else if (s->landform.hasWater && radial <= (int)floorf(s->landform.waterLevel))
            type = BLOCK_WATER;
        if (home && s->biome == BIOME_SNOW && type == BLOCK_WATER) {
            // Freeze only the exposed surface. Keep flowing river reaches open
            // and never put a second ice layer at sea level beneath a lake.
            int water = s->landform.hasWater ? (int)floorf(s->landform.waterLevel) : INT_MIN;
            int sea = (int)s->seaLevel;
            if (water > sea ? s->landform.kind == LANDFORM_LAKE && radial == water : radial == sea)
                type = BLOCK_ICE;
        }
    } else if ((unsigned)depth < s->historicalDepth) type = s->historicalRock;
    else if (context->mode == TERRAIN_FLAT) type = depth == 0 ? BLOCK_GRASS : BLOCK_DIRT;
    else if (s->landform.sedimentDepth > 0 && depth <= (int)ceilf(s->landform.sedimentDepth)) {
        float choice = (float)(hash & 65535u)/65536;
        type = choice < s->landform.gravel ? BLOCK_GRAVEL
            : choice < s->landform.gravel + s->landform.sand ? BLOCK_SAND
            : s->landform.hasWater ? BLOCK_MUD : BLOCK_SILT;
    } else if (s->strata.kind == PROVINCE_KARST && (depth < 80 ||
               (s->strata.layers.cavities && radial >= s->strata.layers.spans[0].low-32))) {
        int band = (radial+(int)(s->erosion*23))%91;
        if (band < 0) band += 91;
        type = band < 9 ? BLOCK_SHALE : band < 27 ? BLOCK_STONE : BLOCK_LIMESTONE;
    } else if (home && depth < s->strata.iceDepth) {
        type = !depth && s->strata.iceDepth > 340 && s->ridge < .65f
            ? BLOCK_SNOW : (depth % 53 < 7 ? BLOCK_ICE : BLOCK_PACKED_ICE);
    } else if (home && s->strata.kind == PROVINCE_VOLCANO && depth < 220) {
        int flow = (radial + (int)(s->erosion*20)) % 61;
        type = flow < 12 ? BLOCK_ANDESITE : flow < 16 ? BLOCK_OBSIDIAN : BLOCK_BASALT;
    } else if (home && s->strata.kind == PROVINCE_HEADLAND && s->continentalness <= .516f &&
               radial >= HOME_SEA_LEVEL - 16) {
        type = TerrainHeadlandRock(s, radial);
    } else if (home && (s->strata.kind == PROVINCE_HEADLAND ||
                       (s->strata.kind == PROVINCE_RIFT && height > 240)) && depth < 320) {
        int bed = (radial + (int)(s->erosion*18)) % 121;
        type = bed < 17 ? BLOCK_SHALE : bed < 94 ? BLOCK_LIMESTONE : BLOCK_GRANITE;
    } else if (home && s->bathymetry.material == BATHYMETRY_MATERIAL_ROCK &&
               radial >= HOME_SEA_LEVEL - 16) {
        /* Follow one tilted bed across the waterline. Keep the exposed
         * shaft solid even where the subsurface cave field intersects it. */
        int bed = (radial + (int)floorf(9 * s->erosion + 4 * s->ridge)) % 13;
        type = radial <= HOME_SEA_LEVEL + 1 ? BLOCK_BASALT
             : bed < 2 ? BLOCK_SHALE : bed < 5 ? BLOCK_LIMESTONE : BLOCK_STONE;
    } else {
        depth -= (int)s->historicalDepth;
        if (!home) type = TerrainGeologyPlanetSubsurfaceBlock(style, column->planet.biome, depth, hash);
        else if (depth < 4) {
            /* BIOME_MOUNTAIN can occur on low, flat ridge-noise features.
             * Keep their soil/grass cap until the terrain is high enough to
             * read as a mountain; changing the biome classification itself is
             * deliberately out of scope here. */
            if (s->biome == BIOME_DESERT) type = BLOCK_SAND;
            else if (s->biome == BIOME_SNOW)
                type = depth ? BLOCK_PERMAFROST : BLOCK_SNOW;
            else if (s->biome == BIOME_SWAMP) type = BLOCK_MUD;
            else if (depth) type = s->biome == BIOME_MOUNTAIN && height >= 125
                ? BLOCK_STONE : BLOCK_DIRT;
            else if (s->biome == BIOME_MOUNTAIN)
                type = TerrainMountainSurface(context->snapshot.context.seed,
                                              column->direction, height);
            else type = BLOCK_GRASS;
        }
        else type = TerrainGeologyHomeStoneBlock(s->biome, depth,
            TerrainDirectionalNoise(context->snapshot.context.seed, column->direction, .003f, 701u),
            (float)(hash & 65535u)/65536);
        if (s->bathymetry.waterDepth > 0 && depth < 4 && (home || (style != SOLAR_STYLE_LAVA && style != SOLAR_STYLE_ICE)))
            type = BathymetryMaterialBlock(s->bathymetry.material);
        SubsurfaceSample cave = SubsurfaceSampleAtDirection(&context->subsurface, column->direction, radial,
            height - (int)s->historicalDepth);
        if (cave.cave) type = cave.flooded ? (!home && style == SOLAR_STYLE_LAVA ? BLOCK_LAVA : BLOCK_WATER) : BLOCK_AIR;
    }
    if (home && context->mode != TERRAIN_FLAT && !s->historicalDepth) {
        if (radial == height) {
            float waterline = s->landform.hasWater ? fmaxf(s->seaLevel, s->landform.waterLevel)
                                                    : s->seaLevel;
            if (type == BLOCK_SAND && waterline >= 0 && height >= waterline - 2 && height <= waterline)
                type = BLOCK_WET_SAND;
            else if (type == BLOCK_GRAVEL && s->landform.sedimentDepth > 0 && (hash & 3u))
                type = BLOCK_RIVER_PEBBLES;
            else if (type == BLOCK_SILT && !s->landform.hasWater && height > waterline &&
                     (s->biome == BIOME_DESERT || s->landform.wetness < .28f))
                type = BLOCK_CRACKED_MUD;
        } else if (radial == height - 1 && type == BLOCK_DIRT && s->biome == BIOME_FOREST &&
                   (hash & 3u) == 0) type = BLOCK_ROOTED_DIRT;
    }
    *out = type;
    return true;
}

// A cliff can expose the side of an otherwise buried chamber. The surface
// mask follows the bed and loses that chamber as the roof rises. On steep
// ground search for dry passages at the nearest horizon strides. Retain
// complete runs in the unused layer slots. Explicit galleries, pools and
// detached rocks keep their original representation and take priority.
bool TerrainCubeCliffPassages(const TerrainCubeContext *terrain, const TerrainCubeColumn *column,
                              int step, TerrainLayers *layers)
{
    enum { SEARCH = 32*SURFACE_SECTION_HEIGHT, STRIDE = SURFACE_SECTION_HEIGHT };
    const SurfaceTerrainSample *s = &column->terrain;
    int top = (int)lroundf(s->elevation), start = top-2*SURFACE_SECTION_HEIGHT;
    if (step > CHUNK_SIZE/2 || layers->count || s->slope < .25f ||
        terrain->snapshot.context.kind != WORLD_SURFACE_HOME ||
        start <= HOME_SEA_LEVEL || s->landform.hasWater || s->strata.iceDepth ||
        s->strata.kind == PROVINCE_VOLCANO || s->strata.kind == PROVINCE_KARST ||
        (s->strata.kind == PROVINCE_RIFT && top > 240)) return true;
    // Only chambers big enough to occupy a full section need the extra
    // exposure pass. Resolve the rims back to actual radial cells.
    int limit = top-SEARCH;
    TerrainLayer runs[TERRAIN_LAYER_LIMIT];
    int count = 0, high = start;
    BlockType block;
    if (!TerrainCubeBlock(terrain,column,start,&block)) return false;
    bool open = block == BLOCK_AIR;
    for (int y=start; count<TERRAIN_LAYER_LIMIT && y>HOME_SEA_LEVEL &&
         (y>limit || (open && y>limit-SEARCH)); y-=STRIDE) {
        int lo = y-STRIDE, hi = y;
        if (!TerrainCubeBlock(terrain,column,lo,&block)) return false;
        if (open == (block == BLOCK_AIR)) continue;
        while (hi > lo+1) {
            int mid = lo + (hi-lo)/2;
            if (!TerrainCubeBlock(terrain,column,mid,&block)) return false;
            if (open == (block == BLOCK_AIR)) hi = mid;
            else lo = mid;
        }
        if (!open) high = hi;
        else if (high-hi >= STRIDE) runs[count++] = (TerrainLayer){hi,high,hi};
        open = !open;
    }
    // Never invent a floor at the depth limit. Unfinished intervals
    // remain available to the on-demand voxel generator.
    while (count) {
        TerrainLayer run = runs[--count];
        if (!TerrainLayersAddCavity(layers,run.low,run.high,run.low)) return false;
    }
    return true;
}

bool TerrainCubeGenerateSection(const TerrainCubeContext *context,
                                 SurfaceCubeChunkKey key, int sectionY,
                                 unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE])
{
    if (!context || !blocks || !SurfaceCubeChunkKeyIsValid(key) ||
        key.bodyId != context->snapshot.context.bodyId ||
        sectionY < TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT ||
        sectionY >= SURFACE_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT) return false;
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        TerrainCubeColumn column;
        if (!TerrainCubeSampleColumn(context,
            (SurfaceAddress){key.bodyId, key.face, key.u*CHUNK_SIZE + u, key.v*CHUNK_SIZE + v, 0}, &column)) return false;
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
            BlockType type;
            if (!TerrainCubeBlock(context, &column, sectionY*SURFACE_SECTION_HEIGHT + y, &type)) return false;
            blocks[u][y][v] = (unsigned short)type;
        }
    }
    return true;
}
