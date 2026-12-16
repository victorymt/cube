#include "world/terrain.h"
#include "world/terrain_generation.h"

#include "world/subsurface.h"
#include "world/surface_topology.h"
#include "world/terrain_geology_internal.h"
#include "world/terrain_home_materials_internal.h"
#include "world/terrain_mountains_internal.h"
#include "world/terrain_province_internal.h"
#include "world/terrain_structures_internal.h"
#include "world/landform_runtime.h"
#include "world/home_tree_shape.h"

#include "world/flora_taxa.h"

#include "raymath.h"
#include "world/chunks.h"
#include "world/ecology_hooks.h"
#include "world/block_edits.h"
#include "world/block_types.h"
#include "world/world_state.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "world/chunks.h"

static PlanetChunkDecorator planetChunkDecorator;

void TerrainInstallPlanetChunkDecorator(PlanetChunkDecorator decorator)
{
    planetChunkDecorator = decorator;
}

static unsigned int Hash2DBits(unsigned int xBits, unsigned int zBits)
{
    unsigned int h = 2166136261u;
    h = (h ^ xBits) * 16777619u;
    h = (h ^ (zBits * 374761393u)) * 16777619u;
    h ^= h >> 13;
    h *= 1274126177u;
    return h ^ (h >> 16);
}

unsigned int Hash2D(int x, int z)
{
    return Hash2DBits((unsigned int)x, (unsigned int)z);
}

static unsigned int MixSeed(unsigned int hash, uint32_t seed)
{
    if (seed == DEFAULT_WORLD_SEED) return hash;
    hash ^= seed + 0x9e3779b9u + (hash << 6) + (hash >> 2);
    hash ^= hash >> 16;
    hash *= 2246822519u;
    return hash ^ (hash >> 13);
}

unsigned int WorldHash2D(int x, int z)
{
    return WorldHash2DBits((unsigned int)x, (unsigned int)z);
}

unsigned int WorldHash2DBits(unsigned int xBits, unsigned int zBits)
{
    return MixSeed(Hash2DBits(xBits, zBits), WorldGetSeed());
}

unsigned int WorldHash3D(int x, int y, int z)
{
    return MixSeed(Hash3D(x, y, z), WorldGetSeed());
}

static float NoiseSmooth(float value)
{
    return value * value * (3.0f - 2.0f * value);
}

static float WorldHashUnit3D(int x, int y, int z, unsigned int lane, uint32_t seed)
{
    unsigned int hash = MixSeed(Hash3D(
        x + (int)(lane * 101u), y - (int)(lane * 173u),
        z + (int)(lane * 211u)), seed);
    return (float)(hash & 0x00ffffffu) / 16777215.0f;
}

static float WorldValueNoise3D(Vector3 point, unsigned int lane, uint32_t seed)
{
    int x0 = (int)floorf(point.x);
    int y0 = (int)floorf(point.y);
    int z0 = (int)floorf(point.z);
    float tx = NoiseSmooth(point.x - (float)x0);
    float ty = NoiseSmooth(point.y - (float)y0);
    float tz = NoiseSmooth(point.z - (float)z0);
    float x00 = Lerp(WorldHashUnit3D(x0, y0, z0, lane, seed),
                     WorldHashUnit3D(x0 + 1, y0, z0, lane, seed), tx);
    float x10 = Lerp(WorldHashUnit3D(x0, y0 + 1, z0, lane, seed),
                     WorldHashUnit3D(x0 + 1, y0 + 1, z0, lane, seed), tx);
    float x01 = Lerp(WorldHashUnit3D(x0, y0, z0 + 1, lane, seed),
                     WorldHashUnit3D(x0 + 1, y0, z0 + 1, lane, seed), tx);
    float x11 = Lerp(WorldHashUnit3D(x0, y0 + 1, z0 + 1, lane, seed),
                     WorldHashUnit3D(x0 + 1, y0 + 1, z0 + 1, lane, seed), tx);
    return Lerp(Lerp(x00, x10, ty), Lerp(x01, x11, ty), tz);
}

static float WorldFractalPointNoise(Vector3 point, unsigned int lane, uint32_t seed)
{
    float value = 0.0f;
    float amplitude = 0.58f;
    float total = 0.0f;
    for (int octave = 0; octave < 5; octave++) {
        value += WorldValueNoise3D(point, lane + (unsigned int)octave * 17u, seed) *
                 amplitude;
        total += amplitude;
        point = Vector3Add(
            Vector3Scale(point, 2.03f),
            (Vector3){ 11.3f, -7.9f, 5.7f });
        amplitude *= 0.49f;
    }
    return value / total;
}

unsigned int HomeSurfaceHashAt(int x, int z, unsigned int lane)
{
    return HomeSurfaceHashAtSeed(WorldGetSeed(), x, z, lane);
}

unsigned int HomeSurfaceHashAtSeed(uint32_t seed, int x, int z,
                                   unsigned int lane)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    return MixSeed(Hash2DBits(
        (unsigned int)cell.x ^ (lane * 0x9e3779b9u),
        (unsigned int)cell.z ^ (lane * 0x85ebca6bu)), seed);
}

unsigned int HomeVolumeHashAt(int x, int y, int z, unsigned int lane)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    return WorldHash3D(
        cell.x ^ (int)(lane * 101u),
        y ^ (int)(lane * 173u),
        cell.z ^ (int)(lane * 211u));
}

float HomeSurfaceNoiseAt(int x, int z, float blockFrequency,
                         unsigned int lane)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    Vector3 point = SurfaceDirectionFromMapCoordinates(
        (float)cell.x + 0.5f, (float)cell.z + 0.5f);
    point = Vector3Scale(
        point, SURFACE_RADIUS_BLOCKS * blockFrequency);
    return WorldFractalPointNoise(point, lane, WorldGetSeed());
}

float HomeVolumeNoiseAt(int x, int y, int z, float blockFrequency,
                        float radialFrequency, unsigned int lane)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    Vector3 point = SurfaceDirectionFromMapCoordinates(
        (float)cell.x + 0.5f, (float)cell.z + 0.5f);
    float radial = SURFACE_RADIUS_BLOCKS * blockFrequency +
                   (float)y * radialFrequency;
    return WorldFractalPointNoise(Vector3Scale(point, radial), lane, WorldGetSeed());
}

static float WorldFractalSurfaceNoise(int x, int z, float frequency,
                                      unsigned int lane)
{
    return HomeSurfaceNoiseAt(x, z, frequency, lane);
}

static float SmoothRange(float low, float high, float value)
{
    if (value <= low) return 0.0f;
    if (value >= high) return 1.0f;
    return NoiseSmooth((value - low) / (high - low));
}

static void BathymetryClassify(BathymetrySample *sample,
                               float trenchRelief, float seamountRelief)
{
    if (!sample || sample->seaLevel < 0 || sample->waterDepth <= 0) return;
    int depth = sample->waterDepth;
    if (seamountRelief >= 4.0f && depth >= 8) {
        sample->zone = BATHYMETRY_ZONE_SEAMOUNT;
    } else if (trenchRelief >= 4.0f && depth >= 48) {
        sample->zone = BATHYMETRY_ZONE_TRENCH;
    } else if (depth <= 6) {
        sample->zone = BATHYMETRY_ZONE_COAST;
    } else if (depth <= 20) {
        sample->zone = BATHYMETRY_ZONE_SHELF;
    } else if (depth <= 45) {
        sample->zone = BATHYMETRY_ZONE_SLOPE;
    } else {
        sample->zone = BATHYMETRY_ZONE_ABYSSAL_PLAIN;
    }

    if (depth <= 20) {
        sample->material = BATHYMETRY_MATERIAL_SAND;
    } else if (depth <= 45 || sample->zone == BATHYMETRY_ZONE_SEAMOUNT) {
        sample->material = BATHYMETRY_MATERIAL_SEDIMENT;
    } else {
        sample->material = BATHYMETRY_MATERIAL_ROCK;
    }
}

static void HomeBathymetryClassify(BathymetrySample *sample,
                                   float trenchRelief,
                                   float seamountRelief)
{
    if (!sample || sample->waterDepth <= 0) return;
    int depth = sample->waterDepth;
    if (seamountRelief >= 20.0f && depth >= 200) {
        sample->zone = BATHYMETRY_ZONE_SEAMOUNT;
    } else if (trenchRelief >= 900.0f && depth >= 6000) {
        sample->zone = BATHYMETRY_ZONE_TRENCH;
    } else if (depth <= 50) {
        sample->zone = BATHYMETRY_ZONE_COAST;
    } else if (depth <= 200) {
        sample->zone = BATHYMETRY_ZONE_SHELF;
    } else if (depth <= 3000) {
        sample->zone = BATHYMETRY_ZONE_SLOPE;
    } else {
        sample->zone = BATHYMETRY_ZONE_ABYSSAL_PLAIN;
    }

    if (depth <= 200) {
        sample->material = BATHYMETRY_MATERIAL_SAND;
    } else if (depth <= 6000 || sample->zone == BATHYMETRY_ZONE_SEAMOUNT) {
        sample->material = BATHYMETRY_MATERIAL_SEDIMENT;
    } else {
        sample->material = BATHYMETRY_MATERIAL_ROCK;
    }
}

static BathymetrySample HomeBathymetryFromSignals(
    float ocean, float trench, float seamount, float detail)
{
    BathymetrySample sample = {
        .seaLevel = HOME_SEA_LEVEL,
        .seabedY = HOME_SEA_LEVEL,
        .zone = BATHYMETRY_ZONE_LAND,
        .material = BATHYMETRY_MATERIAL_ROCK
    };
    if (ocean <= 0.0f) return sample;

    ocean = Clamp(ocean, 0.0f, 1.0f);
    trench = Clamp(trench, 0.0f, 1.0f);
    seamount = Clamp(seamount, 0.0f, 1.0f);
    float deepOcean = SmoothRange(0.48f, 0.92f, ocean);
    float trenchRelief =
        trench * SmoothRange(0.52f, 0.82f, ocean) * 6500.0f;
    float seamountRelief = seamount * deepOcean * 4200.0f;
    float depth = 8.0f;
    depth += SmoothRange(0.00f, 0.16f, ocean) * 42.0f;
    depth += SmoothRange(0.10f, 0.36f, ocean) * 150.0f;
    depth += SmoothRange(0.30f, 0.67f, ocean) * 2800.0f;
    depth += SmoothRange(0.58f, 0.92f, ocean) * 3900.0f;
    depth += trenchRelief;
    depth -= seamountRelief;
    depth += Clamp(detail, -0.5f, 0.5f) * 200.0f;
    depth *= 1.22f;
    depth = Clamp(depth, 1.0f,
                  (float)HOME_BATHYMETRY_MAX_WATER_DEPTH);

    sample.waterDepth = (int)lroundf(depth);
    sample.seabedY = HOME_SEA_LEVEL - sample.waterDepth;
    if (sample.seabedY < HOME_BATHYMETRY_MIN_SEABED_Y) {
        sample.seabedY = HOME_BATHYMETRY_MIN_SEABED_Y;
        sample.waterDepth = HOME_SEA_LEVEL - sample.seabedY;
    }
    HomeBathymetryClassify(&sample, trenchRelief, seamountRelief);
    return sample;
}

static BathymetrySample BathymetryForHeight(int seaLevel, int height,
                                            float trench, float seamount)
{
    BathymetrySample sample = {
        .seaLevel = seaLevel,
        .seabedY = height,
        .waterDepth = seaLevel >= 0 && height < seaLevel ? seaLevel - height : 0,
        .zone = BATHYMETRY_ZONE_LAND,
        .material = BATHYMETRY_MATERIAL_ROCK
    };
    BathymetryClassify(&sample, trench * 12.0f, seamount * 22.0f);
    return sample;
}

const char *BathymetryZoneName(BathymetryZone zone)
{
    switch (zone) {
    case BATHYMETRY_ZONE_COAST: return "coast";
    case BATHYMETRY_ZONE_SHELF: return "shelf";
    case BATHYMETRY_ZONE_SLOPE: return "slope";
    case BATHYMETRY_ZONE_ABYSSAL_PLAIN: return "abyssal_plain";
    case BATHYMETRY_ZONE_TRENCH: return "trench";
    case BATHYMETRY_ZONE_SEAMOUNT: return "seamount";
    case BATHYMETRY_ZONE_LAND:
    default: return "land";
    }
}

const char *BathymetryMaterialName(BathymetryMaterial material)
{
    switch (material) {
    case BATHYMETRY_MATERIAL_SAND: return "sand";
    case BATHYMETRY_MATERIAL_SEDIMENT: return "sediment";
    case BATHYMETRY_MATERIAL_ROCK:
    default: return "rock";
    }
}

BlockType BathymetryMaterialBlock(BathymetryMaterial material)
{
    switch (material) {
    case BATHYMETRY_MATERIAL_SAND: return BLOCK_SAND;
    case BATHYMETRY_MATERIAL_SEDIMENT: return BLOCK_MUD;
    case BATHYMETRY_MATERIAL_ROCK:
    default: return BLOCK_GRAVEL;
    }
}

float TerrainDirectionalNoise(uint32_t seed, Vector3 direction, float frequency,
                              unsigned int lane)
{
    return WorldFractalPointNoise(Vector3Scale(direction,
        SURFACE_RADIUS_BLOCKS * frequency), lane, seed);
}

/* Offshore remnants of the ridge. The narrow inner gap leaves a navigable
 * channel. Sample in 3D so neither the group nor the fractures reset at a
 * cube edge. A single height field also feeds drainage and bathymetry. */
static float HomeSeaStack(uint32_t seed, Vector3 direction, float ocean,
                          float ridge, float erosion, float bed)
{
    if (ocean <= .012f || ocean >= .16f || ridge <= .36f) return bed;
    Vector3 p = Vector3Scale(direction, SURFACE_RADIUS_BLOCKS);
    float mass = WorldValueNoise3D(Vector3Scale(p, .039f), 971u, seed);
    if (mass < .52f) return bed;
    float fracture = WorldValueNoise3D(Vector3Scale(p, .093f), 977u, seed);
    float core = mass + (fracture - .5f) * .18f;
    float edge = SmoothRange(.012f, .036f, ocean) *
                 (1.0f - SmoothRange(.09f, .16f, ocean));
    float strength = SmoothRange(.36f, .76f, ridge) * edge;
    float shelf = SmoothRange(.62f, .70f, core);
    float tower = SmoothRange(.71f, .84f, core);
    float top = HOME_SEA_LEVEL + 2 + tower * (39 - erosion * 18) +
                (fracture - .5f) * 6;
    return Lerp(bed, fmaxf(bed, top), strength * shelf);
}

// Two long wavelengths locate the ocean basins and continental divides.
// The shorter band adds bays at the coast, never kilometre-high ripples to
// the abyss. Coordinates are continuous across all twelve cube edges.
static float HomeContinent(uint32_t seed, Vector3 p, float local)
{
    float plate = WorldValueNoise3D(Vector3Scale(p, 1.0f / 53000), 21u, seed);
    float basin = WorldValueNoise3D(Vector3Scale(p, 1.0f / 18500), 38u, seed);
    float margin = .5f + 1.15f*(.72f * plate + .28f * basin - .5f);
    float coast = 1 - SmoothRange(.026f, .16f, fabsf(margin - .5f));
    return Clamp(margin + coast * .055f * (local - .5f), 0, 1);
}

static float HomeBaseline(uint32_t seed, Vector3 direction,
                          SurfaceTerrainSample *sample, bool legacy)
{
    float continentalness = TerrainDirectionalNoise(seed, direction, 0.00135f, 21u);
    Vector3 metres = Vector3Scale(direction, SURFACE_RADIUS_BLOCKS);
    if (!legacy) continentalness = HomeContinent(seed, metres, continentalness);
    float erosion = TerrainDirectionalNoise(seed, direction, 0.0038f, 79u);
    float ridgeNoise = TerrainDirectionalNoise(seed, direction, 0.0026f, 131u);
    float ridge = 1.0f - fabsf(ridgeNoise * 2.0f - 1.0f);
    ridge = SmoothRange(0.56f, 0.94f, ridge);
    float peakNoise = TerrainDirectionalNoise(seed, direction, 0.0065f, 211u);
    float peak = SmoothRange(0.69f, 0.91f, peakNoise) * ridge;
    float fault = legacy ? TerrainDirectionalNoise(seed, direction, .0019f, 307u)
                         : WorldValueNoise3D(Vector3Scale(metres, 1.0f / 41000), 307u, seed);
    float trenchBoundary = 1.0f - fabsf(fault * 2.0f - 1.0f);
    float trench = SmoothRange(0.80f, 0.97f, trenchBoundary);
    float seamount = SmoothRange(
        0.62f, 0.90f,
        legacy ? TerrainDirectionalNoise(seed, direction, .00105f, 353u)
               : WorldValueNoise3D(Vector3Scale(metres, 1.0f / 12000), 353u, seed));
    float detail = TerrainDirectionalNoise(seed, direction, 0.021f, 401u) - 0.5f;
    const float coast = 0.50f;
    float elevation = 0.0f;
    BathymetrySample bathymetry = BathymetryForHeight(
        HOME_SEA_LEVEL, HOME_SEA_LEVEL, 0.0f, 0.0f);
    if (continentalness < coast) {
        float ocean = Clamp((coast - continentalness) / coast, 0.0f, 1.0f);
        float seabed = legacy ? detail :
            .04f * detail + .40f * (WorldValueNoise3D(
                Vector3Scale(metres, 1.0f / 520), 419u, seed) - .5f);
        bathymetry = HomeBathymetryFromSignals(ocean, trench, seamount, seabed);
        if (!legacy && ocean < .08f) {
            // Expose beaches and broad tidal flats where the shelf meets
            // the coast. Retain the abyssal gradient beyond the surf.
            float tide = SmoothRange(0, .08f, ocean);
            bathymetry.waterDepth = (int)lroundf(Lerp(1, bathymetry.waterDepth, tide));
            bathymetry.seabedY = HOME_SEA_LEVEL - bathymetry.waterDepth;
            HomeBathymetryClassify(&bathymetry, 0, 0);
        }
        elevation = (float)bathymetry.seabedY;
        if (!legacy) {
            float stack = HomeSeaStack(seed, direction, ocean, ridge, erosion, elevation);
            if (stack > elevation) {
                elevation = stack;
                bathymetry = BathymetryForHeight(HOME_SEA_LEVEL, (int)lroundf(stack), 0, 0);
                bathymetry.material = BATHYMETRY_MATERIAL_ROCK;
            }
        }
    } else {
        float land = Clamp((continentalness - coast) / (1.0f - coast),
                           0.0f, 1.0f);
        if (legacy) {
            float mountainMask = SmoothRange(.08f, .64f, land) * (1.0f - erosion * .48f);
            elevation = (float)HOME_SEA_LEVEL + 3.0f + land * 34.0f;
            elevation += ridge * mountainMask * 118.0f;
            elevation += peak * mountainMask * 64.0f;
        } else {
            /* Carry resistant ridges out to the shore. Keep the foothills low
             * between ranges, and blend the coastal shelf into the inland crest
             * instead of stacking two independent uplifts. */
            float inland = SmoothRange(.04f, .51f, land);
            float shoulder = SmoothRange(.26f, .86f, ridge);
            float headland = shoulder * SmoothRange(0, .014f, land) *
                             (39.0f - 23.0f * erosion + detail * 14.0f);
            float crest = ridge * (.42f + .58f * ridge) * 134.0f;
            float mountain = (crest + peak * 73.0f) * (1.0f - erosion * .52f);
            elevation = (float)HOME_SEA_LEVEL + 3.0f + land * 34.0f;
            elevation += headland + inland * (mountain - headland);
        }
        elevation += detail * (5.0f + land * 8.0f);
        if (!legacy)
            elevation = TerrainMountainElevation(seed, direction, elevation, continentalness, detail);
        elevation = Clamp(elevation, 8.0f, legacy ? 240.0f : 9030.0f);
        bathymetry.seabedY = (int)lroundf(elevation);
    }
    if (!legacy) {
        elevation = TerrainProvinceAt(seed, direction, elevation, continentalness,
                                      detail, sample ? &sample->strata : NULL);
        int floor = (int)lroundf(elevation);
        if (floor != bathymetry.seabedY)
            bathymetry = BathymetryForHeight(HOME_SEA_LEVEL, floor, 0, 0);
    }
    if (sample) {
        sample->continentalness = continentalness;
        sample->erosion = erosion;
        sample->ridge = ridge;
        sample->peak = peak;
        sample->trench = trench;
        sample->bathymetry = bathymetry;
    }
    return elevation;
}

float TerrainHomeBaselineAtDirection(uint32_t seed, Vector3 direction,
                                      SurfaceTerrainSample *sample)
{
    return HomeBaseline(seed, direction, sample, false);
}

float TerrainHomeBaselineElevation(uint32_t seed, int x, int z,
                                      SurfaceTerrainSample *sample)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    Vector3 direction = SurfaceDirectionFromMapCoordinates(
        (float)cell.x + .5f, (float)cell.z + .5f);
    /* Only pre-cube map versions use the original drainage relief. */
    return HomeBaseline(seed, direction, sample, TerrainGenerationVersion() <= 8u);
}

SurfaceTerrainSample SurfaceTerrainAt(int x, int z, TerrainMode mode)
{
    if (WorldCurrentSurfaceSnapshot()->context.kind == WORLD_SURFACE_PLANET)
        return PlanetTerrainSampleAt(x, z);
    if (WorldIsSurfaceActive()) {
        SurfaceMapCell canonical = SurfaceCanonicalMapCell((float)x, (float)z);
        x = canonical.x;
        z = canonical.z;
    }
    SurfaceTerrainSample sample = { 0 };
    sample.seaLevel = mode == TERRAIN_FLAT ? -1.0f : (float)HOME_SEA_LEVEL;
    if (mode == TERRAIN_FLAT) {
        sample.elevation = 8.0f;
        sample.continentalness = 1.0f;
        sample.biome = BIOME_PLAINS;
        sample.bathymetry = (BathymetrySample){
            .seaLevel = -1,
            .seabedY = 8,
            .waterDepth = 0,
            .zone = BATHYMETRY_ZONE_LAND,
            .material = BATHYMETRY_MATERIAL_ROCK
        };
        return sample;
    }
    sample.elevation = TerrainHomeBaselineElevation(WorldGetSeed(), x, z, &sample);
    float east = TerrainHomeBaselineElevation(WorldGetSeed(), x + 1, z, NULL);
    float west = TerrainHomeBaselineElevation(WorldGetSeed(), x - 1, z, NULL);
    float north = TerrainHomeBaselineElevation(WorldGetSeed(), x, z - 1, NULL);
    float south = TerrainHomeBaselineElevation(WorldGetSeed(), x, z + 1, NULL);
    sample.slope = fmaxf(fabsf(east - west), fabsf(north - south)) * 0.5f;
    LandformApplyTerrainSample(x, z, &sample);
    float climate = WorldFractalSurfaceNoise(x, z, 0.0018f, 503u);
    float wetness = WorldFractalSurfaceNoise(x, z, 0.0024f, 607u);
    if (sample.elevation >= 132.0f || sample.ridge > 0.58f) {
        sample.biome = BIOME_MOUNTAIN;
    } else if (climate < 0.25f) {
        sample.biome = BIOME_SNOW;
    } else if (climate < 0.43f) {
        sample.biome = BIOME_DESERT;
    } else if (sample.bathymetry.waterDepth == 0 &&
               sample.elevation <= sample.seaLevel + 12.0f &&
               sample.slope <= 2.4f && wetness > 0.55f) {
        sample.biome = BIOME_SWAMP;
    } else if (climate > 0.64f) {
        sample.biome = BIOME_FOREST;
    } else {
        sample.biome = BIOME_PLAINS;
    }
    return sample;
}

float TerrainNoise(float x, float z)
{
    return TerrainHomeBaselineElevation(WorldGetSeed(), (int)floorf(x), (int)floorf(z), NULL) -
           (float)HOME_SEA_LEVEL;
}

float BiomeNoise(int x, int z)
{
    SurfaceTerrainSample sample = SurfaceTerrainAt(x, z, TERRAIN_VARIED);
    return sample.continentalness * 2.0f - 1.0f;
}

Biome BiomeAt(int x, int z)
{
    return SurfaceTerrainAt(x, z, TERRAIN_VARIED).biome;
}

int TerrainSeaLevel(TerrainMode mode)
{
    return mode == TERRAIN_FLAT ? -1 : HOME_SEA_LEVEL;
}

int TerrainHeight(int x, int z, TerrainMode mode)
{
    if (WorldCurrentSurfaceSnapshot()->context.kind == WORLD_SURFACE_PLANET)
        return PlanetTerrainHeight(x, z);
    if (mode == TERRAIN_FLAT) return 8;
    SurfaceTerrainSample sample = { 0 };
    sample.elevation = TerrainHomeBaselineElevation(WorldGetSeed(), x, z, &sample);
    LandformApplyTerrainSample(x, z, &sample);
    return (int)lroundf(sample.elevation);
}

BathymetrySample TerrainBathymetryAt(int x, int z, TerrainMode mode)
{
    return SurfaceTerrainAt(x, z, mode).bathymetry;
}

enum {
    HOME_TREE_MIN_SPACING_RADIUS = 3,
    HOME_TREE_MAX_CROWN_RADIUS = 4,
    HOME_TREE_BROADLEAF_VARIANT_COUNT = 3,
    HOME_TREE_CONIFER_VARIANT_COUNT = 2
};

static int HomeTreeDensityDivisor(Biome biome)
{
    switch (biome) {
    case BIOME_FOREST:   return 47;
    case BIOME_PLAINS:   return 131;
    case BIOME_MOUNTAIN: return 149;
    case BIOME_SNOW:     return 67;
    case BIOME_SWAMP:    return 211;
    default:             return 0;
    }
}

static unsigned int HomeTreeShapeHash(int treeX, int treeZ)
{
    return HomeSurfaceHashAt(treeX, treeZ, 1301u);
}

#ifdef TERRAIN_TESTING
static FloraTaxonId HomeTreeTaxonForFamily(int treeX, int treeZ,
                                           bool conifer)
{
    unsigned int roll = HomeTreeShapeHash(treeX, treeZ) % 100u;
    if (conifer) {
        return roll < 62u ? FLORA_TAXON_SPRUCE : FLORA_TAXON_PINE;
    }
    if (roll < 45u) return FLORA_TAXON_OAK;
    if (roll < 75u) return FLORA_TAXON_WILLOW;
    return FLORA_TAXON_BIRCH;
}
#endif

FloraHabitat TerrainHomeFloraHabitat(const SurfaceTerrainSample *surface,
                                     BlockType substrate)
{
    float temperatureK = 288.0f;
    float moisture = 0.55f;
    float usableLight = 0.76f;
    switch (surface->biome) {
    case BIOME_FOREST:
        temperatureK = 285.0f;
        moisture = 0.78f;
        usableLight = 0.54f;
        break;
    case BIOME_DESERT:
        temperatureK = 306.0f;
        moisture = 0.10f;
        usableLight = 0.94f;
        break;
    case BIOME_SNOW:
        temperatureK = 263.0f;
        moisture = 0.48f;
        usableLight = 0.62f;
        break;
    case BIOME_MOUNTAIN:
        temperatureK = 275.0f;
        moisture = 0.42f;
        usableLight = 0.82f;
        break;
    case BIOME_SWAMP:
        temperatureK = 286.0f;
        moisture = 0.94f;
        usableLight = 0.64f;
        break;
    case BIOME_PLAINS:
    default:
        break;
    }
    float elevation = fmaxf(surface->elevation - surface->seaLevel, 0.0f);
    moisture = fmaxf(moisture, surface->landform.wetness);
    temperatureK -= elevation * 0.0065f;
    return (FloraHabitat){
        .temperatureK = temperatureK,
        .moisture = moisture,
        .usableLight = usableLight,
        .elevation = elevation,
        .slope = Clamp(surface->slope / 8.0f, 0.0f, 1.0f),
        .biome = surface->biome,
        .substrate = substrate,
        .burnSeverity = 0.0f,
        .burnRecovery = 1.0f
    };
}

static FloraHabitat HomeFloraHabitatAt(
    int x, int z, TerrainMode mode, const SurfaceTerrainSample *knownSurface)
{
    SurfaceTerrainSample surface = knownSurface ? *knownSurface :
        SurfaceTerrainAt(x, z, mode);
    int groundY = (int)lroundf(surface.elevation);
    BlockType substrate = TerrainHomeBaseBlockFromSample(
        x, groundY, z, mode, &surface, TerrainSeaLevel(mode));
    return TerrainHomeFloraHabitat(&surface, substrate);
}

FloraHabitat TerrainHomeFloraHabitatAt(int x, int z, TerrainMode mode)
{
    return HomeFloraHabitatAt(x, z, mode, NULL);
}

static FloraTaxonId HomeTreeTaxonAt(
    int treeX, int treeZ, TerrainMode mode,
    const SurfaceTerrainSample *knownSurface)
{
    FloraHabitat habitat = HomeFloraHabitatAt(
        treeX, treeZ, mode, knownSurface);
    return FloraSelectTaxon(&habitat,
                            HomeTreeShapeHash(treeX, treeZ), true);
}

FloraTaxonId TerrainHomeTreeTaxonAt(int x, int z, TerrainMode mode)
{
    return HomeTreeTaxonAt(x, z, mode, NULL);
}

static int HomeTreeCrownRadius(FloraTaxonId taxonId)
{
    const FloraTaxon *taxon = FloraTaxonAt(taxonId);
    if (!taxon || !FloraTaxonIsTree(taxonId)) {
        return HOME_TREE_MIN_SPACING_RADIUS;
    }
    return (int)lroundf(taxon->crownRadius);
}

static bool HomeTreeCandidateAt(int x, int z, TerrainMode mode,
                                FloraTaxonId *outTaxon)
{
    if (mode == TERRAIN_FLAT) return false;

    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    x = cell.x;
    z = cell.z;

    SurfaceTerrainSample surface = SurfaceTerrainAt(x, z, mode);
    if (surface.landform.hasWater || surface.landform.kind == LANDFORM_DRY_CHANNEL)
        return false;
    int divisor = HomeTreeDensityDivisor(surface.biome);
    if (divisor == 0 ||
        HomeSurfaceHashAt(x, z, 1303u) % (unsigned int)divisor != 0u) {
        return false;
    }
    int height = (int)lroundf(surface.elevation);
    if (height <= (int)lroundf(surface.seaLevel) ||
        height > SURFACE_MAX_Y_EXCLUSIVE - 18) {
        return false;
    }
    FloraTaxonId taxon = HomeTreeTaxonAt(x, z, mode, &surface);
    if (taxon == FLORA_TAXON_COUNT) return false;
    if (outTaxon) *outTaxon = taxon;
    return true;
}

static unsigned int HomeTreePlacementPriority(int x, int z)
{
    return HomeSurfaceHashAt(x, z, 1307u);
}

bool ShouldPlaceTree(int x, int z, TerrainMode mode)
{
    SurfaceMapCell root = SurfaceCanonicalMapCell((float)x, (float)z);
    x = root.x;
    z = root.z;
    FloraTaxonId taxon = FLORA_TAXON_COUNT;
    if (!HomeTreeCandidateAt(x, z, mode, &taxon)) return false;

    unsigned int priority = HomeTreePlacementPriority(x, z);
    int crownRadius = HomeTreeCrownRadius(taxon);
    for (int dx = -HOME_TREE_MAX_CROWN_RADIUS;
         dx <= HOME_TREE_MAX_CROWN_RADIUS; dx++) {
        for (int dz = -HOME_TREE_MAX_CROWN_RADIUS;
             dz <= HOME_TREE_MAX_CROWN_RADIUS; dz++) {
            if (dx == 0 && dz == 0) continue;
            int neighborX = x + dx;
            int neighborZ = z + dz;
            FloraTaxonId neighborTaxon = FLORA_TAXON_COUNT;
            if (!HomeTreeCandidateAt(neighborX, neighborZ, mode,
                                     &neighborTaxon)) {
                continue;
            }
            int neighborCrownRadius = HomeTreeCrownRadius(
                neighborTaxon);
            int requiredSpacing = crownRadius > neighborCrownRadius
                ? crownRadius : neighborCrownRadius;
            if (requiredSpacing < HOME_TREE_MIN_SPACING_RADIUS) {
                requiredSpacing = HOME_TREE_MIN_SPACING_RADIUS;
            }
            int distance = abs(dx) > abs(dz) ? abs(dx) : abs(dz);
            if (distance > requiredSpacing) continue;
            unsigned int neighborPriority =
                HomeTreePlacementPriority(neighborX, neighborZ);
            SurfaceMapCell neighborCell = SurfaceCanonicalMapCell(
                (float)neighborX, (float)neighborZ);
            if (neighborPriority < priority ||
                (neighborPriority == priority &&
                 (neighborCell.x < x ||
                  (neighborCell.x == x && neighborCell.z < z)))) {
                return false;
            }
        }
    }
    return true;
}

static SubsurfaceParams HomeSubsurfaceParams(void)
{
    return (SubsurfaceParams){
        .seed = WorldGetSeed(),
        .activity = 1.0f,
        .minY = 2,
        .surfaceClearance = 4,
        .aquiferLevel = 36,
        .aquiferChance = 0.68f
    };
}

bool CaveAt(int x, int y, int z, int height)
{
    SubsurfaceParams params = HomeSubsurfaceParams();
    return SubsurfaceSampleAt(&params, x, y, z, height).cave;
}

bool CaveWaterAt(int x, int y, int z, int height)
{
    SubsurfaceParams params = HomeSubsurfaceParams();
    return SubsurfaceSampleAt(&params, x, y, z, height).flooded;
}

BlockType OreAt(int x, int y, int z)
{
    unsigned int h = HomeVolumeHashAt(x, y, z, 1501u);
    if (y <= 11 && (h % 281u) == 0u) return BLOCK_DIAMOND_ORE;
    if (y <= 16 && (h % 149u) == 0u) return BLOCK_GOLD_ORE;
    if (y <= 24 && (h % 223u) == 0u) return BLOCK_SILVER_ORE;
    if (y <= 26 && (h % 71u) == 0u) return BLOCK_IRON_ORE;
    if (y <= 36 && (h % 181u) == 0u) return BLOCK_NICKEL_ORE;
    if (y <= 42 && (h % 59u) == 0u) return BLOCK_COPPER_ORE;
    if (y <= 52 && (h % 127u) == 0u) return BLOCK_TIN_ORE;
    if (y <= 30 && (h % 43u) == 0u) return BLOCK_COAL_ORE;
    if (y <= 30 && (h % 193u) == 0u) return BLOCK_MAGNETITE_ORE;
    if (y <= 46 && (h % 167u) == 0u) return BLOCK_HEMATITE_ORE;
    SurfaceMapCell cell = SurfaceCanonicalMapCell((float)x, (float)z);
    unsigned int quartz = WorldHash3D(
        FloorDivInt(cell.x, 3) + 719, FloorDivInt(y, 2) - 431,
        FloorDivInt(cell.z, 3) + 283);
    if (y <= 96 && quartz % 113u == 0u) return BLOCK_QUARTZ_ORE;
    return BLOCK_STONE;
}

BlockType StoneOrCaveBlock(int x, int y, int z, int height)
{
    SubsurfaceParams params = HomeSubsurfaceParams();
    SubsurfaceSample cave = SubsurfaceSampleAt(&params, x, y, z, height);
    if (cave.cave) return cave.flooded ? BLOCK_WATER : BLOCK_AIR;
    return OreAt(x, y, z);
}

bool ShouldPlacePond(int x, int z, int height)
{
    Biome biome = BiomeAt(x, z);
    if (biome == BIOME_DESERT || biome == BIOME_MOUNTAIN) return false;
    if (biome == BIOME_SWAMP) {
        return height <= HOME_SEA_LEVEL + 12 &&
               HomeSurfaceHashAt(x, z, 1511u) % 13u == 0u;
    }
    return height <= HOME_SEA_LEVEL + 4 &&
           HomeSurfaceHashAt(x, z, 1513u) % 97u == 0u;
}

void SetChunkLocalBlock(Chunk *chunk, int worldX, int y, int worldZ, BlockType type)
{
    if (!InHeight(y)) return;

    int cx = 0;
    int cz = 0;
    int lx = 0;
    int lz = 0;
    WorldToChunkLocal(worldX, worldZ, &cx, &cz, &lx, &lz);
    if (chunk->cx == cx && chunk->cz == cz) {
        ChunkSetLocalBlock(chunk, lx, y, lz, type);
    }
}

static bool PlaceHomeTreeBlock(void *context, int worldX, int y, int worldZ,
                               BlockType type, bool replace)
{
    Chunk *chunk = context;
    int cx = 0;
    int cz = 0;
    int lx = 0;
    int lz = 0;
    WorldToChunkLocal(worldX, worldZ, &cx, &cz, &lx, &lz);
    if (chunk->cx == cx && chunk->cz == cz &&
        (replace || ChunkGetLocalBlock(chunk, lx, y, lz) == BLOCK_AIR)) {
        ChunkSetLocalBlock(chunk, lx, y, lz, type);
    }
    return true;
}

static bool HomeTreeShapeSpecAt(int treeX, int base, int treeZ,
                                FloraTaxonId taxonId,
                                HomeTreeShapeSpec *outSpec)
{
    const FloraTaxon *taxon = FloraTaxonAt(taxonId);
    if (!outSpec || !taxon || !FloraTaxonIsTree(taxonId)) return false;
    *outSpec = (HomeTreeShapeSpec){
        .rootX = treeX,
        .baseY = base,
        .rootZ = treeZ,
        .taxonId = taxonId,
        .shapeHash = HomeTreeShapeHash(treeX, treeZ),
        .primaryBlock = taxon->primaryBlock,
        .accentBlock = taxon->accentBlock
    };
    return true;
}

static void HomeTreeDirection(int direction, int *outX, int *outZ)
{
    static const int directions[4][2] = {
        { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }
    };
    int index = direction & 3;
    *outX = directions[index][0];
    *outZ = directions[index][1];
}

static void PlaceHomeTree(Chunk *chunk, int treeX, int base, int treeZ,
                          FloraTaxonId taxonId)
{
    const FloraTaxon *taxon = FloraTaxonAt(taxonId);
    if (!taxon || !FloraTaxonIsTree(taxonId)) return;
    HomeTreeShapeSpec spec = { 0 };
    HomeTreeShapeBounds bounds = { 0 };
    if (!HomeTreeShapeSpecAt(treeX, base, treeZ, taxonId, &spec) ||
        !HomeTreeShapeBoundsAt(&spec, &bounds)) return;

    int chunkMinX = chunk->cx * CHUNK_SIZE;
    int chunkMinZ = chunk->cz * CHUNK_SIZE;
    int chunkMaxX = chunkMinX + CHUNK_SIZE - 1;
    int chunkMaxZ = chunkMinZ + CHUNK_SIZE - 1;
    bool intersects = bounds.maxX >= chunkMinX && bounds.minX <= chunkMaxX &&
                      bounds.maxZ >= chunkMinZ && bounds.minZ <= chunkMaxZ;
    if (!intersects) return;

    if (chunk->floraStructureCount >= MAX_CHUNK_FLORA_STRUCTURES) return;
    chunk->floraStructures[chunk->floraStructureCount++] =
        (FloraStructureInstance){
            .kind = FLORA_STRUCTURE_HOME_TREE,
            .taxonId = taxonId,
            .shapeHash = spec.shapeHash,
            .rootX = treeX,
            .groundY = base - 1,
            .rootZ = treeZ,
            .minX = bounds.minX,
            .minY = bounds.minY,
            .minZ = bounds.minZ,
            .maxX = bounds.maxX,
            .maxY = bounds.maxY,
            .maxZ = bounds.maxZ,
            .primaryBlock = taxon->primaryBlock,
            .accentBlock = taxon->accentBlock,
            .windResponse = taxon->windResponse
        };
    HomeTreeShapeEmit(&spec, PlaceHomeTreeBlock, chunk);
}

#ifdef TERRAIN_TESTING
int TerrainTestHomeTreeVariantAt(int treeX, int treeZ, bool conifer)
{
    FloraTaxonId taxon = HomeTreeTaxonForFamily(treeX, treeZ, conifer);
    if (conifer) return taxon == FLORA_TAXON_SPRUCE ? 0 : 1;
    if (taxon == FLORA_TAXON_OAK) return 0;
    return taxon == FLORA_TAXON_WILLOW ? 1 : 2;
}

int TerrainTestHomeTreeCrownRadiusAt(int treeX, int treeZ)
{
    return HomeTreeCrownRadius(HomeTreeTaxonAt(
        treeX, treeZ, TERRAIN_VARIED, NULL));
}

void TerrainTestPlaceHomeTree(Chunk *chunk, int treeX, int base, int treeZ,
                              bool conifer, int variant)
{
    int count = conifer ? HOME_TREE_CONIFER_VARIANT_COUNT
                        : HOME_TREE_BROADLEAF_VARIANT_COUNT;
    int normalized = variant % count;
    if (normalized < 0) normalized += count;
    static const FloraTaxonId broadleaf[] = {
        FLORA_TAXON_OAK, FLORA_TAXON_WILLOW, FLORA_TAXON_BIRCH
    };
    static const FloraTaxonId conifers[] = {
        FLORA_TAXON_SPRUCE, FLORA_TAXON_PINE
    };
    PlaceHomeTree(chunk, treeX, base, treeZ,
                  conifer ? conifers[normalized] : broadleaf[normalized]);
}

int TerrainTestHomeTreeTaxonAt(int treeX, int treeZ)
{
    return (int)HomeTreeTaxonAt(treeX, treeZ, TERRAIN_VARIED, NULL);
}

void TerrainTestPlaceHomeTreeTaxon(Chunk *chunk, int treeX, int base,
                                   int treeZ, int taxonId)
{
    PlaceHomeTree(chunk, treeX, base, treeZ, (FloraTaxonId)taxonId);
}
#endif

static unsigned int PlanetHash2D(int localX, int localZ, unsigned int lane)
{
    SurfaceMapCell canonical = SurfaceCanonicalMapCell(
        (float)localX, (float)localZ);
    int globalX = canonical.x;
    int globalZ = canonical.z;
    unsigned int h = Hash2D(globalX + (int)(lane * 101u),
                            globalZ - (int)(lane * 173u));
    h ^= WorldCurrentSurfaceSnapshot()->context.seed +
         0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= h >> 16;
    h *= 2246822519u;
    return h ^ (h >> 13);
}

static void PlanetSurfaceCoordinates(int x, int z, float *outX, float *outZ)
{
    SurfaceMapCell canonical = SurfaceCanonicalMapCell((float)x, (float)z);
    *outX = (float)canonical.x;
    *outZ = (float)canonical.z;
}

static void PlanetMapCoordinatesToLatLon(float mapX, float mapZ,
                                          float *outLongitude, float *outLatitude)
{
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(
        mapX, mapZ);
    *outLongitude = projection.longitude;
    *outLatitude = projection.latitude;
}

void PlanetSurfaceLatLonAt(int x, int z, float *outLongitude, float *outLatitude)
{
    float mapX = 0.0f;
    float mapZ = 0.0f;
    PlanetSurfaceCoordinates(x, z, &mapX, &mapZ);
    PlanetMapCoordinatesToLatLon(mapX, mapZ, outLongitude, outLatitude);
}

void HomeSurfaceLatLonAt(int x, int z, float *outLongitude, float *outLatitude)
{
    PlanetMapCoordinatesToLatLon((float)x, (float)z,
                                 outLongitude, outLatitude);
}

static PlanetSurfaceSample PlanetSampleLocalSurface(int x, int z, float *outX, float *outZ)
{
    float mapX = 0.0f;
    float mapZ = 0.0f;
    PlanetSurfaceCoordinates(x, z, &mapX, &mapZ);
    if (outX) *outX = mapX;
    if (outZ) *outZ = mapZ;
    return PlanetSurfaceBaselineAt(x, z);
}

static float PlanetBaselineNoise(uint32_t seed, float mapX, float mapZ,
                                     float blockFrequency,
                                     unsigned int lane)
{
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(
        mapX, mapZ);
    return PlanetSurfaceFractalNoiseAt(
        seed,
        projection.longitude, projection.latitude,
        SURFACE_RADIUS_BLOCKS * blockFrequency, lane);
}

static float PlanetLocalSurfaceNoise(float mapX, float mapZ, float frequency, unsigned int lane)
{
    return PlanetBaselineNoise(WorldCurrentSurfaceSnapshot()->context.seed, mapX, mapZ, frequency, lane);
}

PlanetBiome PlanetBiomeAt(int x, int z)
{
    if (WorldCurrentSurfaceSnapshot()->context.kind != WORLD_SURFACE_PLANET) {
        return PLANET_BIOME_PLAINS;
    }
    return PlanetSampleLocalSurface(x, z, NULL, NULL).biome;
}

int TerrainPlanetBaselineElevation(uint32_t seed, const PlanetProfile *profile,
                                   int x, int z, PlanetSurfaceSample *out)
{
    float fx, fz, longitude, latitude;
    PlanetSurfaceCoordinates(x, z, &fx, &fz);
    PlanetMapCoordinatesToLatLon(fx, fz, &longitude, &latitude);
    return TerrainPlanetBaselineAtGeographic(seed, profile, longitude, latitude, out);
}

static BathymetrySample PlanetBathymetryForHeight(int x, int z, int height)
{
    int seaLevel = PlanetTerrainSeaLevel();
    if (seaLevel < 0 || height >= seaLevel) {
        return (BathymetrySample){
            .seaLevel = seaLevel,
            .seabedY = height,
            .waterDepth = 0,
            .zone = BATHYMETRY_ZONE_LAND,
            .material = BATHYMETRY_MATERIAL_ROCK
        };
    }

    float fx = 0.0f;
    float fz = 0.0f;
    PlanetSurfaceSample surface = PlanetSampleLocalSurface(x, z, &fx, &fz);
    float seamount = SmoothRange(
        0.62f, 0.90f,
        PlanetLocalSurfaceNoise(fx, fz, 0.00105f, 353u));
    BathymetrySample sample = BathymetryForHeight(
        seaLevel, height, surface.trench, seamount);
    return sample;
}

BathymetrySample PlanetBathymetryAt(int x, int z)
{
    if (WorldCurrentSurfaceSnapshot()->context.kind != WORLD_SURFACE_PLANET)
        return TerrainBathymetryAt(x, z, WorldTerrainMode());
    return PlanetBathymetryForHeight(x, z, PlanetTerrainHeight(x, z));
}

static bool SurfaceLandingCandidate(int x, int z, int footprintRadius,
                                    int *outGroundY)
{
    bool planetSurface =
        WorldCurrentSurfaceSnapshot()->context.kind == WORLD_SURFACE_PLANET;
    int seaLevel = planetSurface ? PlanetTerrainSeaLevel()
                                 : TerrainSeaLevel(WorldTerrainMode());
    int surfaceMinY = planetSurface ? SURFACE_GENERATION_MIN_Y
                                    : SURFACE_MIN_Y;
    int surfaceMaxYExclusive = planetSurface
        ? SURFACE_GENERATION_MAX_Y_EXCLUSIVE
        : SURFACE_MAX_Y_EXCLUSIVE;
    int minHeight = 0;
    int maxHeight = 0;
    bool haveHeight = false;
    for (int dz = -footprintRadius; dz <= footprintRadius; dz++) {
        for (int dx = -footprintRadius; dx <= footprintRadius; dx++) {
            /* Use the installed surface's own height function: on a cube world
             * the legacy analytic height describes a different terrain, so a
             * candidate chosen with it lands in the ocean or in the void. */
            int height = WorldSurfaceHeightAt(x + dx, z + dz);
            if (seaLevel >= 0 && height <= seaLevel + 1) return false;
            if (!haveHeight) {
                minHeight = height;
                maxHeight = height;
                haveHeight = true;
            } else {
                if (height < minHeight) minHeight = height;
                if (height > maxHeight) maxHeight = height;
            }
        }
    }
    if (!haveHeight || minHeight < surfaceMinY ||
        maxHeight - minHeight > 1 ||
        maxHeight > surfaceMaxYExclusive - 6) return false;
    if (outGroundY) *outGroundY = maxHeight;
    return true;
}

bool FindSafeSurfaceLanding(int preferredX, int preferredZ, int maxRadius,
                            int footprintRadius, int *outX, int *outZ,
                            int *outGroundY)
{
    if (maxRadius < 0 || footprintRadius < 0) return false;
    for (int radius = 0; radius <= maxRadius; radius++) {
        int step = radius > 24 ? 2 : 1;
        if (radius == 0) {
            int ground = 0;
            if (SurfaceLandingCandidate(preferredX, preferredZ,
                                        footprintRadius, &ground)) {
                if (outX) *outX = preferredX;
                if (outZ) *outZ = preferredZ;
                if (outGroundY) *outGroundY = ground;
                return true;
            }
            continue;
        }
        for (int offset = -radius; offset <= radius; offset += step) {
            const int candidates[4][2] = {
                { offset, -radius }, { radius, offset },
                { -offset, radius }, { -radius, -offset }
            };
            for (int i = 0; i < 4; i++) {
                int x = preferredX + candidates[i][0];
                int z = preferredZ + candidates[i][1];
                int ground = 0;
                if (!SurfaceLandingCandidate(x, z, footprintRadius,
                                             &ground)) continue;
                if (outX) *outX = x;
                if (outZ) *outZ = z;
                if (outGroundY) *outGroundY = ground;
                return true;
            }
        }
    }
    return false;
}

#ifdef TERRAIN_TESTING
BlockType TerrainTestPlanetSubsurfaceBlock(SolarBodyStyle style,
                                           PlanetBiome biome, int depth,
                                           unsigned int hash)
{
    return TerrainGeologyPlanetSubsurfaceBlock(style, biome, depth, hash);
}
#endif

static SubsurfaceParams PlanetSubsurfaceParamsFor(
    SolarBodyStyle style, const PlanetProfile *profile, uint32_t seed)
{
    float roughness = profile ? profile->terrainRoughness : 1.0f;
    float oceanCoverage = profile ? profile->oceanCoverage : 0.0f;
    SubsurfaceParams params = {
        .seed = seed,
        .activity = Clamp(0.72f + roughness * 0.38f, 0.55f, 1.35f),
        .minY = 2,
        .surfaceClearance = 4,
        .aquiferLevel = 36,
        .aquiferChance = Clamp(oceanCoverage * 0.95f, 0.0f, 0.88f)
    };
    switch (style) {
    case SOLAR_STYLE_LAVA:
        params.activity = fmaxf(params.activity, 1.18f);
        params.aquiferLevel = 42;
        params.aquiferChance = 0.72f;
        break;
    case SOLAR_STYLE_ICE:
        params.activity *= 0.88f;
        params.aquiferLevel = 32;
        params.aquiferChance = 0.54f;
        break;
    case SOLAR_STYLE_DESERT:
        params.activity *= 0.94f;
        params.aquiferChance *= 0.22f;
        break;
    case SOLAR_STYLE_GAS:
        params.activity = 0.78f;
        params.aquiferChance = 0.08f;
        break;
    case SOLAR_STYLE_CRATER:
        params.activity = fmaxf(params.activity, 1.05f);
        params.aquiferChance *= 0.12f;
        break;
    case SOLAR_STYLE_TEMPERATE:
    default:
        params.aquiferChance = Clamp(0.22f + oceanCoverage * 0.78f,
                                     0.0f, 0.90f);
        break;
    }
    return params;
}

TerrainSubsurfaceLiquidSummary TerrainSubsurfaceLiquidSummaryAt(
    int x, int z, int surfaceHeight)
{
    SubsurfaceParams params = HomeSubsurfaceParams();
    TerrainSubsurfaceLiquidKind kind = TERRAIN_SUBSURFACE_LIQUID_WATER;
    const WorldSurfaceSnapshot *snapshot = WorldCurrentSurfaceSnapshot();
    if (snapshot->context.kind == WORLD_SURFACE_PLANET) {
        SolarBodyStyle style = snapshot->planetProfile.style;
        params = PlanetSubsurfaceParamsFor(
            style, &snapshot->planetProfile, snapshot->context.seed);
        if (style == SOLAR_STYLE_LAVA) {
            kind = TERRAIN_SUBSURFACE_LIQUID_LAVA;
        }
    }

    TerrainSubsurfaceLiquidSummary summary = { 0 };
    int maxY = surfaceHeight - params.surfaceClearance - 1;
    int aquiferCeiling = params.aquiferLevel + 12;
    if (maxY > aquiferCeiling) maxY = aquiferCeiling;
    if (maxY < params.minY) return summary;

    int floodedCount = 0;
    int sampleCount = maxY - params.minY + 1;
    for (int y = params.minY; y <= maxY; y++) {
        SubsurfaceSample sample = SubsurfaceSampleAt(
            &params, x, y, z, surfaceHeight);
        if (!sample.flooded) continue;
        if (floodedCount == 0) summary.minY = y;
        summary.maxY = y;
        floodedCount++;
    }
    if (floodedCount == 0) return summary;
    summary.kind = kind;
    summary.floodedFraction = (float)floodedCount / (float)sampleCount;
    return summary;
}

static bool PlanetWetlandBiome(PlanetBiome biome)
{
    return biome == PLANET_BIOME_TEMPERATE_MARSH ||
           biome == PLANET_BIOME_SALT_MARSH ||
           biome == PLANET_BIOME_FROZEN_MIRE ||
           biome == PLANET_BIOME_MAGMA_MIRE ||
           biome == PLANET_BIOME_CRATER_BOG;
}

typedef struct PlanetChunkTerrainContext {
    SolarBodyStyle style;
    SubsurfaceParams subsurface;
    int seaLevel;
} PlanetChunkTerrainContext;

typedef struct PlanetTerrainColumn {
    int lx;
    int lz;
    int worldX;
    int worldZ;
    int height;
    BathymetrySample bathymetry;
    PlanetSurfaceSample surface;
    LandformSample landform;
    unsigned historicalDepth;
    BlockType historicalRock;
} PlanetTerrainColumn;

typedef struct PlanetTerrainDecorationDecision {
    BlockType type;
    int stackCount;
} PlanetTerrainDecorationDecision;

static PlanetTerrainColumn PlanetTerrainColumnSample(
    int startX, int startZ, int lx, int lz)
{
    int worldX = startX + lx;
    int worldZ = startZ + lz;
    SurfaceTerrainSample terrain = PlanetTerrainSampleAt(worldX, worldZ);
    BathymetrySample bathymetry = PlanetBathymetryForHeight(
        worldX, worldZ, (int)lroundf(terrain.elevation));
    return (PlanetTerrainColumn){
        .lx = lx,
        .lz = lz,
        .worldX = worldX,
        .worldZ = worldZ,
        .height = bathymetry.seabedY,
        .bathymetry = bathymetry,
        .landform = terrain.landform,
        .historicalDepth = terrain.historicalDepth,
        .historicalRock = terrain.historicalRock,
        .surface = PlanetSampleLocalSurface(worldX, worldZ, NULL, NULL)
    };
}

static BlockType PlanetTerrainColumnBlock(
    const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column, int y)
{
    const LandformSample *landform = &column->landform;
    if (y <= column->height && y > column->height - (int)column->historicalDepth)
        return column->historicalRock;
    // Seal beds before cave carving, using this planet's material hash.
    if (y > 0 && landform->kind != LANDFORM_UPLAND && landform->sedimentDepth > 0 &&
        y <= column->height &&
        y >= column->height - (int)ceilf(landform->sedimentDepth)) {
        float choice = (float)(PlanetHash2D(column->worldX, column->worldZ, 1741u) & 65535u) / 65536.0f;
        if (choice < landform->gravel) return BLOCK_GRAVEL;
        if (choice < landform->gravel + landform->sand) return BLOCK_SAND;
        return landform->hasWater ? BLOCK_MUD : BLOCK_SILT;
    }
    unsigned int hash = PlanetHash2D(
        FloorDivInt(column->worldX, 3) + FloorDivInt(y, 2) * 19,
        FloorDivInt(column->worldZ, 3) - FloorDivInt(y, 2) * 23, 1u);
    int depth = column->height - (int)column->historicalDepth - y;
    PlanetBiome biome = column->surface.biome;
    BlockType type = y == 0 ? BLOCK_BEDROCK :
                     TerrainGeologyPlanetSubsurfaceBlock(
                         context->style, biome, depth, hash);
    if (context->seaLevel >= 0 && column->height < context->seaLevel &&
        y == column->height && context->style != SOLAR_STYLE_LAVA &&
        context->style != SOLAR_STYLE_ICE) {
        type = BathymetryMaterialBlock(column->bathymetry.material);
        if ((biome == PLANET_BIOME_COAST ||
             biome == PLANET_BIOME_OCEAN) &&
            column->bathymetry.material == BATHYMETRY_MATERIAL_SAND &&
            PlanetHash2D(FloorDivInt(column->worldX, 6),
                         FloorDivInt(column->worldZ, 6), 503u) % 5u == 0u) {
            type = BLOCK_CLAY;
        }
    }
    SubsurfaceSample cave = SubsurfaceSampleAt(
        &context->subsurface, column->worldX, y, column->worldZ,
        column->height - (int)column->historicalDepth);
    if (cave.cave) {
        type = cave.flooded && context->style == SOLAR_STYLE_LAVA
                   ? BLOCK_LAVA
                   : (cave.flooded ? BLOCK_WATER : BLOCK_AIR);
    }
    return type;
}

static void GeneratePlanetTerrainColumnBase(
    Chunk *chunk, const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column)
{
    for (int y = 0; y <= column->height; y++) {
        ChunkSetLocalBlock(
            chunk, column->lx, y, column->lz,
            PlanetTerrainColumnBlock(context, column, y));
    }
}

static BlockType PlanetTerrainColumnLiquidBlock(
    const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column, int y)
{
    PlanetBiome biome = column->surface.biome;
    if (y == column->height && !column->landform.hasWater &&
        column->height > 1 && PlanetWetlandBiome(biome) &&
        PlanetHash2D(column->worldX, column->worldZ, 557u) % 11u == 0u) {
        return biome == PLANET_BIOME_MAGMA_MIRE ? BLOCK_LAVA :
            (biome == PLANET_BIOME_FROZEN_MIRE ? BLOCK_ICE : BLOCK_WATER);
    }
    if (y <= column->height) return BLOCK_AIR;
    if (context->seaLevel >= 0 && y <= context->seaLevel) {
        if (column->surface.iceCoverage > 0.64f ||
            (context->style == SOLAR_STYLE_ICE && y == context->seaLevel))
            return BLOCK_ICE;
        return context->style == SOLAR_STYLE_LAVA ? BLOCK_LAVA : BLOCK_WATER;
    }
    if (column->landform.hasWater && y <= (int)floorf(column->landform.waterLevel))
        return BLOCK_WATER;
    return BLOCK_AIR;
}

static void GeneratePlanetTerrainColumnLiquids(
    Chunk *chunk, const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column)
{
    int top = context->seaLevel;
    if (column->landform.hasWater)
        top = (int)fmaxf(top, floorf(column->landform.waterLevel));
    if (top < column->height) top = column->height;
    for (int y = column->height; y <= top && InHeight(y); y++) {
        BlockType liquid = PlanetTerrainColumnLiquidBlock(context, column, y);
        if (liquid != BLOCK_AIR)
            ChunkSetLocalBlock(chunk, column->lx, y, column->lz, liquid);
    }
}

static void PlacePlanetShorelineCover(
    Chunk *chunk, const PlanetTerrainColumn *column)
{
    if (!chunk || !column || !InHeight(column->height + 1)) return;
    int y = column->height + 1;
    WorldCell cell = ChunkGetLocalCell(
        chunk, column->lx, y, column->lz);
    if (cell.block != BLOCK_AIR || !WorldCellCanContainWater(cell.block) ||
        cell.waterVolume == 0u) return;
    unsigned hash = PlanetHash2D(column->worldX, column->worldZ, 0x51a7u);
    if (hash % 11u != 0u) return;
    (void)ChunkSetLocalBlock(
        chunk, column->lx, y, column->lz, BLOCK_COMMON_REED);
}

static bool PlanetTerrainColumnFloraAllowed(
    const PlanetTerrainColumn *column, unsigned int salt)
{
    float floraCapacity = 0.0f;
    if (!WorldEcologyFloraCapacityAt(
            column->worldX, column->worldZ, &floraCapacity)) {
        return false;
    }
    float sample = (float)(PlanetHash2D(
        column->worldX, column->worldZ, salt) & 0x00ffffffu) / 16777215.0f;
    return sample <= floraCapacity;
}

static void PlacePlanetTerrainColumnStack(
    Chunk *chunk, const PlanetTerrainColumn *column,
    BlockType type, int count)
{
    for (int y = column->height + 1;
         y <= column->height + count && InHeight(y); y++) {
        ChunkSetLocalBlock(chunk, column->lx, y, column->lz, type);
    }
}

// Selects the first decoration for a column without mutating the chunk. The
// ordered branches intentionally remain identical to the generation contract;
// the caller owns the actual block writes and height boundary check.
static bool PlanetTerrainDecorationSelect(
    const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column, unsigned int decor,
    PlanetTerrainDecorationDecision *out)
{
    if (!context || !column || !out || column->historicalDepth) return false;
    PlanetBiome biome = column->surface.biome;
    PlanetTerrainDecorationDecision decision = { 0 };
    if (column->surface.glacierCracks > 0.84f && decor % 67u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_MOON_ROCK, 1 };
    } else if (column->surface.lavaFlow > 0.82f && decor % 53u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_GLOWSTONE, 1 };
    } else if (column->surface.ejecta > 0.76f && decor % 83u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_METEORITE, 1 };
    } else if ((biome == PLANET_BIOME_DUNES ||
                biome == PLANET_BIOME_BADLANDS) &&
               decor % (biome == PLANET_BIOME_DUNES ? 181u : 293u) == 0u &&
               PlanetTerrainColumnFloraAllowed(column, 401u)) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_CACTUS, 3 };
    } else if (biome == PLANET_BIOME_GLACIER && decor % 137u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_ICE, 4 };
    } else if (biome == PLANET_BIOME_ICE_SHEET && decor % 211u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_ICE, 2 };
    } else if ((biome == PLANET_BIOME_BASALT_PLAINS ||
                biome == PLANET_BIOME_VOLCANIC_RIDGE) &&
               decor % 193u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_GLOWSTONE, 1 };
    } else if (biome == PLANET_BIOME_STORM_BANDS && decor % 113u == 0u) {
        decision = (PlanetTerrainDecorationDecision){
            BLOCK_CRYSTAL, 2 + (int)(decor % 3u)
        };
    } else if (biome == PLANET_BIOME_STORM_BANDS && decor % 157u == 0u &&
               PlanetTerrainColumnFloraAllowed(column, 409u)) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_MUSHROOM, 1 };
    } else if ((biome == PLANET_BIOME_IMPACT_BASIN ||
                biome == PLANET_BIOME_CRATER_HIGHLANDS) &&
               decor % 149u == 0u) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_METEORITE, 1 };
    } else if ((biome == PLANET_BIOME_FOREST ||
                biome == PLANET_BIOME_PLAINS ||
                biome == PLANET_BIOME_OASIS) &&
               column->height > context->seaLevel + 1 &&
               biome == PLANET_BIOME_FOREST && decor % 3u == 0u &&
               PlanetTerrainColumnFloraAllowed(column, 417u)) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_LEAF_LITTER, 1 };
    } else if ((biome == PLANET_BIOME_FOREST ||
                biome == PLANET_BIOME_PLAINS ||
                biome == PLANET_BIOME_OASIS) &&
               column->height > context->seaLevel + 1 &&
               decor % (biome == PLANET_BIOME_FOREST ? 61u : 97u) == 0u &&
               PlanetTerrainColumnFloraAllowed(column, 419u)) {
        decision = (PlanetTerrainDecorationDecision){ BLOCK_FLOWER, 1 };
    }
    if (decision.stackCount <= 0) return false;
    *out = decision;
    return true;
}

static void DecoratePlanetTerrainColumn(
    Chunk *chunk, const PlanetChunkTerrainContext *context,
    const PlanetTerrainColumn *column)
{
    if (column->landform.hasWater) return;
    if (!InHeight(column->height + 1)) return;
    unsigned int decor = PlanetHash2D(column->worldX, column->worldZ, 7u);
    PlanetTerrainDecorationDecision decision = { 0 };
    if (!PlanetTerrainDecorationSelect(context, column, decor, &decision)) {
        return;
    }
    if (decision.stackCount == 1) {
        ChunkSetLocalBlock(chunk, column->lx, column->height + 1,
                           column->lz, decision.type);
    } else {
        PlacePlanetTerrainColumnStack(
            chunk, column, decision.type, decision.stackCount);
    }
}

static void GeneratePlanetChunkTerrain(Chunk *chunk, int cx, int cz)
{
    const WorldSurfaceSnapshot *snapshot = WorldCurrentSurfaceSnapshot();
    ChunkClearBlockStorage(chunk);
    int startX = cx * CHUNK_SIZE;
    int startZ = cz * CHUNK_SIZE;
    SolarBodyStyle style = snapshot->planetProfile.style;
    const PlanetProfile *profile = &snapshot->planetProfile;
    PlanetChunkTerrainContext context = {
        .style = style,
        .subsurface = PlanetSubsurfaceParamsFor(
            style, profile, snapshot->context.seed),
        .seaLevel = PlanetTerrainSeaLevel()
    };

    PlanetTerrainColumn columns[CHUNK_SIZE][CHUNK_SIZE];
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            columns[lx][lz] = PlanetTerrainColumnSample(
                startX, startZ, lx, lz);
        }
    }
    /* Keep generation phases separate so a later flora pass cannot observe a
     * partially generated waterline from a neighboring column. */
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            GeneratePlanetTerrainColumnBase(chunk, &context, &columns[lx][lz]);
        }
    }
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            GeneratePlanetTerrainColumnLiquids(
                chunk, &context, &columns[lx][lz]);
        }
    }
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            PlacePlanetShorelineCover(chunk, &columns[lx][lz]);
        }
    }
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            DecoratePlanetTerrainColumn(chunk, &context, &columns[lx][lz]);
        }
    }

    WorldEcologyDecorateChunk(chunk, cx, cz);
    if (planetChunkDecorator) planetChunkDecorator(chunk, cx, cz);
    // Planet generation evaluates the full bounded column, including air.
    // Record empty sections too so stream waits do not request nonexistent work.
    for (int sectionY = 0; sectionY < SURFACE_GENERATION_SECTION_COUNT; sectionY++)
        ChunkMarkTerrainSectionResolved(chunk, sectionY);
}

BlockType TerrainBaseBlockAt(int x, int y, int z, TerrainMode mode)
{
    if (!InHeight(y) || y >= SURFACE_GENERATION_MAX_Y_EXCLUSIVE ||
        (mode == TERRAIN_FLAT && y < SURFACE_GENERATION_MIN_Y)) {
        return BLOCK_AIR;
    }
    const WorldSurfaceSnapshot *snapshot = WorldCurrentSurfaceSnapshot();
    if (snapshot->context.kind == WORLD_SURFACE_PLANET) {
        if (y < 0) return BLOCK_AIR;
        PlanetTerrainColumn column = PlanetTerrainColumnSample(x, z, 0, 0);
        PlanetChunkTerrainContext context = {
            .style = snapshot->planetProfile.style,
            .subsurface = PlanetSubsurfaceParamsFor(snapshot->planetProfile.style,
                &snapshot->planetProfile, snapshot->context.seed),
            .seaLevel = PlanetTerrainSeaLevel()
        };
        BlockType liquid = PlanetTerrainColumnLiquidBlock(&context, &column, y);
        if (liquid != BLOCK_AIR) return liquid;
        return y <= column.height ? PlanetTerrainColumnBlock(&context, &column, y) : BLOCK_AIR;
    }
    SurfaceTerrainSample surface = SurfaceTerrainAt(x, z, mode);
    return TerrainHomeBaseBlockFromSample(
        x, y, z, mode, &surface, TerrainSeaLevel(mode));
}

static void SampleHomeChunkColumns(
    int cx, int cz, TerrainMode mode,
    SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE])
{
    int startX = cx * CHUNK_SIZE;
    int startZ = cz * CHUNK_SIZE;
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            samples[lx][lz] = SurfaceTerrainAt(
                startX + lx, startZ + lz, mode);
        }
    }
}

static bool TerrainSectionFaceIsVisible(BlockType current,
                                        BlockType neighbor)
{
    if (neighbor == BLOCK_AIR || neighbor == BLOCK_SPACESHIP_OCCUPIED) {
        return true;
    }
    if (!IsTranslucentBlock(current)) return IsTranslucentBlock(neighbor);
    return IsTranslucentBlock(neighbor) && neighbor != current;
}

static WorldCell TerrainSectionLocalCell(const ChunkSection *section,
                                         int lx, int ly, int lz)
{
    BlockType block = (BlockType)section->blocks[lx][ly][lz];
    WorldCell cell = WorldCellFromLegacyBlock(block);
    if (section->waterVolumes) {
        int index = (lx * SURFACE_SECTION_HEIGHT + ly) * CHUNK_SIZE + lz;
        cell.waterVolume = section->waterVolumes[index];
    }
    return cell;
}

static bool TerrainSectionCellHasExposedFace(WorldCell current,
                                             WorldCell neighbor)
{
    bool waterVisible = current.waterVolume > 0u &&
        neighbor.waterVolume < current.waterVolume;
    bool blockVisible = current.block != BLOCK_AIR &&
        TerrainSectionFaceIsVisible(current.block, neighbor.block);
    return waterVisible || blockVisible;
}

bool TerrainSectionHasExposedFaces(const ChunkSection *section, int cx,
                                   int cz, int sectionY, TerrainMode mode)
{
    if (!section || section->sectionY != sectionY) return false;
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    int startX = cx * CHUNK_SIZE;
    int startY = sectionY * SURFACE_SECTION_HEIGHT;
    int startZ = cz * CHUNK_SIZE;

    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int ly = 0; ly < SURFACE_SECTION_HEIGHT; ly++) {
            for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                WorldCell current = TerrainSectionLocalCell(
                    section, lx, ly, lz);
                if (current.block == BLOCK_AIR && current.waterVolume == 0u) {
                    continue;
                }
                for (int face = 0; face < 6; face++) {
                    int neighborX = lx + faces[face][0];
                    int neighborY = ly + faces[face][1];
                    int neighborZ = lz + faces[face][2];
                    WorldCell neighbor;
                    if (neighborX >= 0 && neighborX < CHUNK_SIZE &&
                        neighborY >= 0 &&
                        neighborY < SURFACE_SECTION_HEIGHT &&
                        neighborZ >= 0 && neighborZ < CHUNK_SIZE) {
                        neighbor = TerrainSectionLocalCell(
                            section, neighborX, neighborY, neighborZ);
                    } else {
                        neighbor = WorldCellFromLegacyBlock(
                            TerrainBaseBlockAt(
                                startX + neighborX, startY + neighborY,
                                startZ + neighborZ, mode));
                    }
                    if (TerrainSectionCellHasExposedFace(current, neighbor)) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

static bool GenerateChunkTerrainSectionBaseFromSamples(
    Chunk *chunk, int cx, int cz, int sectionY, TerrainMode mode,
    const SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE])
{
    if (!chunk || !samples || !SurfaceSectionInBounds(sectionY) ||
        ChunkTerrainSectionIsResolved(chunk, sectionY) ||
        ChunkGetSectionConst(chunk, sectionY)) {
        return false;
    }

    int startX = cx * CHUNK_SIZE;
    int startZ = cz * CHUNK_SIZE;
    int firstY = sectionY * SURFACE_SECTION_HEIGHT;
    int lastY = firstY + SURFACE_SECTION_HEIGHT;
    int seaLevel = TerrainSeaLevel(mode);
    chunk->cx = cx;
    chunk->cz = cz;

    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            int worldX = startX + lx;
            int worldZ = startZ + lz;
            for (int y = firstY; y < lastY; y++) {
                BlockType type = TerrainHomeBaseBlockFromSample(
                    worldX, y, worldZ, mode, &samples[lx][lz], seaLevel);
                if (type != BLOCK_AIR &&
                    !ChunkSetLocalBlock(chunk, lx, y, lz, type)) {
                    return false;
                }
            }
        }
    }
    return ChunkMarkTerrainSectionResolved(chunk, sectionY);
}

bool GenerateChunkTerrainSectionBase(Chunk *chunk, int cx, int cz,
                                     int sectionY, TerrainMode mode)
{
    if (!chunk || !SurfaceSectionInBounds(sectionY) ||
        ChunkTerrainSectionIsResolved(chunk, sectionY) ||
        ChunkGetSectionConst(chunk, sectionY)) {
        return false;
    }
    SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE];
    SampleHomeChunkColumns(cx, cz, mode, samples);
    return GenerateChunkTerrainSectionBaseFromSamples(
        chunk, cx, cz, sectionY, mode, samples);
}

static void GenerateHomeVisibleTerrainSections(
    Chunk *chunk, int cx, int cz, TerrainMode mode,
    const SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE])
{
    int seaLevel = TerrainSeaLevel(mode);
    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            int height = (int)lroundf(samples[lx][lz].elevation);
            int top = seaLevel >= 0 && height < seaLevel ? seaLevel : height;
            if (samples[lx][lz].landform.hasWater)
                top = (int)fmaxf(top, floorf(samples[lx][lz].landform.waterLevel));
            int topSectionY = SurfaceSectionYFromBlockY(top);
            GenerateChunkTerrainSectionBaseFromSamples(
                chunk, cx, cz, topSectionY, mode, samples);
            if (SurfaceSectionInBounds(topSectionY - 1)) {
                GenerateChunkTerrainSectionBaseFromSamples(
                    chunk, cx, cz, topSectionY - 1, mode, samples);
            }
        }
    }
}

static void ResolveMaterializedTerrainSections(Chunk *chunk)
{
    if (!chunk) return;
    for (int sectionIndex = 0; sectionIndex < chunk->sectionCount;
         sectionIndex++) {
        ChunkMarkTerrainSectionResolved(
            chunk, chunk->sections[sectionIndex]->sectionY);
    }
}

#ifdef TERRAIN_TESTING
static BlockType HomeGroundCoverBlock(Biome biome, int height, int seaLevel,
                                      unsigned int hash)
{
    if (hash % 173u == 0u) return BLOCK_FLOWER;
    if (hash % 397u == 0u) return BLOCK_MUSHROOM;
    if (biome == BIOME_FOREST && hash % 3u == 0u) {
        return BLOCK_LEAF_LITTER;
    }
    if (biome == BIOME_FOREST && hash % 13u == 0u) return BLOCK_FERN;
    if (biome == BIOME_FOREST && hash % 19u == 0u) return BLOCK_MOSS_CARPET;
    if (biome == BIOME_SWAMP && hash % 3u == 0u) return BLOCK_REED;
    if (biome == BIOME_SWAMP && hash % 5u == 0u) return BLOCK_FERN;
    if (biome == BIOME_SWAMP && hash % 11u == 0u) return BLOCK_MOSS_CARPET;
    if ((biome == BIOME_PLAINS || biome == BIOME_FOREST) &&
        height <= seaLevel + 4 && hash % 23u == 0u) return BLOCK_REED;
    if ((biome == BIOME_PLAINS || biome == BIOME_FOREST) &&
        hash % 7u == 0u) return BLOCK_TALL_GRASS;
    return BLOCK_AIR;
}
#endif

static bool HomeFloraSubstrate(BlockType block)
{
    switch (block) {
    case BLOCK_GRASS:
    case BLOCK_DIRT:
    case BLOCK_SAND:
    case BLOCK_RED_SAND:
    case BLOCK_MUD:
    case BLOCK_LOAM:
    case BLOCK_PODZOL:
    case BLOCK_PEAT:
    case BLOCK_CHERNOZEM:
    case BLOCK_TERRA_ROSSA:
    case BLOCK_ALLUVIUM:
    case BLOCK_HUMUS:
    case BLOCK_COMPOST:
    case BLOCK_FIRE_ASH:
    case BLOCK_CHARCOAL:
        return true;
    default:
        return false;
    }
}

BlockType TerrainHomeGroundCover(const SurfaceTerrainSample *surface, BlockType substrate,
                                 uint32_t hash)
{
    if (surface->biome == BIOME_DESERT || !HomeFloraSubstrate(substrate)) return BLOCK_AIR;
    unsigned divisor = 9u;
    switch (surface->biome) {
    case BIOME_FOREST: divisor = 5u; break;
    case BIOME_PLAINS: divisor = 6u; break;
    case BIOME_SWAMP: divisor = 3u; break;
    case BIOME_MOUNTAIN: divisor = 11u; break;
    case BIOME_SNOW: divisor = 17u; break;
    default: break;
    }
    if (hash % divisor != 0u) {
        if (surface->biome == BIOME_FOREST && hash % 13u == 0u) {
            return BLOCK_LEAF_LITTER;
        }
        return BLOCK_AIR;
    }
    FloraHabitat habitat = TerrainHomeFloraHabitat(surface, substrate);
    FloraTaxonId selected = FloraSelectTaxon(
        &habitat, Hash2DBits(hash ^ 0x4d595df4u, hash ^ 0x8f3f73b5u), false);
    const FloraTaxon *taxon = FloraTaxonAt(selected);
    return taxon ? taxon->primaryBlock : BLOCK_AIR;
}

BlockType TerrainHomeShoreCover(Biome biome, uint32_t hash)
{
    if (hash % 7u != 0u) return BLOCK_AIR;
    return biome == BIOME_SWAMP ? BLOCK_COMMON_REED : BLOCK_MOSS_CARPET;
}

static void PlaceHomeShorelineCover(
    Chunk *chunk, int lx, int lz, int height,
    const SurfaceTerrainSample *sample, TerrainMode mode)
{
    if (!chunk || !sample || !InHeight(height + 1)) return;
    if (!sample->landform.hasWater && height >= TerrainSeaLevel(mode)) {
        return;
    }
    int y = height + 1;
    WorldCell cell = ChunkGetLocalCell(chunk, lx, y, lz);
    if (!WorldCellCanContainWater(cell.block) || cell.waterVolume == 0u ||
        cell.block != BLOCK_AIR) return;
    unsigned hash = HomeSurfaceHashAt(
        chunk->cx * CHUNK_SIZE + lx, chunk->cz * CHUNK_SIZE + lz, 0x51a7u);
    BlockType cover = TerrainHomeShoreCover(sample->biome, hash);
    if (cover != BLOCK_AIR) (void)ChunkSetLocalBlock(chunk, lx, y, lz, cover);
}

FloraTaxonId TerrainHomeGroundTaxonAt(int x, int z, TerrainMode mode,
                                      BlockType substrate, uint32_t hash)
{
    SurfaceTerrainSample surface = SurfaceTerrainAt(x, z, mode);
    FloraHabitat habitat = HomeFloraHabitatAt(x, z, mode, &surface);
    habitat.substrate = substrate;
    return FloraSelectTaxon(
        &habitat, WorldHash2DBits(hash ^ 0x4d595df4u,
                                 hash ^ 0x8f3f73b5u), false);
}

static void PlaceSaguaro(Chunk *chunk, int x, int base, int z,
                         unsigned int hash)
{
    int height = 4 + (int)(hash % 4u);
    for (int y = base; y < base + height && InHeight(y); y++) {
        SetChunkLocalBlock(chunk, x, y, z, BLOCK_SAGUARO);
    }
    int firstDirection = (int)((hash >> 5) & 3u);
    int armCount = 1 + (int)((hash >> 8) % 2u);
    for (int arm = 0; arm < armCount; arm++) {
        int directionX = 0;
        int directionZ = 0;
        HomeTreeDirection(firstDirection + arm * 2, &directionX, &directionZ);
        int jointY = base + 2 + (int)((hash >> (10 + arm * 3)) %
                                     (unsigned)(height - 2));
        SetChunkLocalBlock(chunk, x + directionX, jointY,
                           z + directionZ, BLOCK_SAGUARO);
        SetChunkLocalBlock(chunk, x + directionX, jointY + 1,
                           z + directionZ, BLOCK_SAGUARO);
    }
}

void GenerateChunkTerrain(Chunk *chunk, int cx, int cz, TerrainMode mode)
{
    chunk->cx = cx;
    chunk->cz = cz;
    chunk->floraStructureCount = 0;
    if (WorldCurrentSurfaceSnapshot()->context.kind == WORLD_SURFACE_PLANET) {
        GeneratePlanetChunkTerrain(chunk, cx, cz);
        return;
    }

    ChunkClearBlockStorage(chunk);

    int startX = cx * CHUNK_SIZE;
    int startZ = cz * CHUNK_SIZE;
    SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE];
    SampleHomeChunkColumns(cx, cz, mode, samples);

    int seaLevel = TerrainSeaLevel(mode);
    GenerateHomeVisibleTerrainSections(chunk, cx, cz, mode, samples);

    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            PlaceHomeShorelineCover(
                chunk, lx, lz, (int)lroundf(samples[lx][lz].elevation),
                &samples[lx][lz], mode);
        }
    }

    for (int lx = 0; lx < CHUNK_SIZE; lx++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            int worldX = startX + lx;
            int worldZ = startZ + lz;
            const SurfaceTerrainSample *surface = &samples[lx][lz];
            int height = (int)lroundf(surface->elevation);
            Biome biome = surface->biome;
            bool submerged = (seaLevel >= 0 && height < seaLevel) || surface->landform.hasWater;

            if (mode != TERRAIN_FLAT && !submerged &&
                biome == BIOME_DESERT && height > 6 &&
                (HomeSurfaceHashAt(worldX, worldZ, 1319u) % 29u) == 0u) {
                PlaceSaguaro(chunk, worldX, height + 1, worldZ,
                             HomeSurfaceHashAt(worldX, worldZ, 1321u));
            }
        }
    }

    if (mode != TERRAIN_FLAT) {
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                int worldX = startX + lx;
                int worldZ = startZ + lz;
                const SurfaceTerrainSample *sample = &samples[lx][lz];
                int height = (int)lroundf(sample->elevation);
                if (height < 4 || sample->landform.hasWater) continue;
                WorldCell atGroundCover = ChunkGetLocalCell(
                    chunk, lx, height + 1, lz);
                if (atGroundCover.block != BLOCK_AIR ||
                    atGroundCover.waterVolume > 0u) continue;
                BlockType ground = ChunkGetLocalBlock(chunk, lx, height, lz);
                unsigned int h = HomeSurfaceHashAt(
                    worldX, worldZ, 1327u);
                BlockType cover = TerrainHomeGroundCover(sample, ground, h);
                if (cover != BLOCK_AIR) {
                    SetChunkLocalBlock(chunk, worldX, height + 1, worldZ,
                                       cover);
                }
            }
        }
    }

    for (int treeX = startX - HOME_TREE_MAX_CROWN_RADIUS;
         treeX < startX + CHUNK_SIZE + HOME_TREE_MAX_CROWN_RADIUS;
         treeX++) {
        for (int treeZ = startZ - HOME_TREE_MAX_CROWN_RADIUS;
             treeZ < startZ + CHUNK_SIZE + HOME_TREE_MAX_CROWN_RADIUS;
             treeZ++) {
            if (!ShouldPlaceTree(treeX, treeZ, mode)) continue;

            int base = TerrainHeight(treeX, treeZ, mode) + 1;
            FloraTaxonId taxon = HomeTreeTaxonAt(
                treeX, treeZ, mode, NULL);
            PlaceHomeTree(chunk, treeX, base, treeZ, taxon);
        }
    }

    if (mode != TERRAIN_FLAT) {
        TerrainStructuresGenerate(chunk, cx, cz, mode);
    }

    // Full-column generation has evaluated the procedural baseline for every
    // section materialized by surface decorations or structures.
    ResolveMaterializedTerrainSections(chunk);
}

#ifdef TERRAIN_TESTING
BlockType TerrainTestHomeGroundCoverBlock(
    Biome biome, int height, int seaLevel, unsigned int hash)
{
    return HomeGroundCoverBlock(biome, height, seaLevel, hash);
}

void TerrainTestBootstrapHomeChunk(Chunk *chunk, int cx, int cz,
                                   TerrainMode mode)
{
    if (!chunk) return;
    chunk->cx = cx;
    chunk->cz = cz;
    ChunkClearBlockStorage(chunk);
    SurfaceTerrainSample samples[CHUNK_SIZE][CHUNK_SIZE];
    SampleHomeChunkColumns(cx, cz, mode, samples);
    GenerateHomeVisibleTerrainSections(chunk, cx, cz, mode, samples);
}

void TerrainTestResolveMaterializedSections(Chunk *chunk)
{
    ResolveMaterializedTerrainSections(chunk);
}

#endif

void ApplyEditsToChunkSection(Chunk *chunk, int sectionY)
{
    if (!chunk) return;
    int editCount = WorldGetEditCount();
    for (int i = 0; i < editCount; i++) {
        BlockEdit edit;
        if (!WorldGetEditForCurrentDimension(i, &edit)) continue;
        int editCx = 0;
        int editCz = 0;
        int editLx = 0;
        int editLz = 0;
        WorldToChunkLocal(edit.x, edit.z, &editCx, &editCz, &editLx, &editLz);
        if (editCx == chunk->cx && editCz == chunk->cz && InHeight(edit.y) &&
            SurfaceSectionYFromBlockY(edit.y) == sectionY) {
            ChunkSetLocalBlock(chunk, editLx, edit.y, editLz, edit.type);
        }
    }
}

void ApplyEditsToChunk(Chunk *chunk)
{
    if (!chunk) return;
    int editCount = WorldGetEditCount();
    for (int i = 0; i < editCount; i++) {
        BlockEdit edit;
        if (!WorldGetEditForCurrentDimension(i, &edit)) continue;
        int editCx = 0;
        int editCz = 0;
        int editLx = 0;
        int editLz = 0;
        WorldToChunkLocal(edit.x, edit.z, &editCx, &editCz, &editLx, &editLz);
        if (editCx == chunk->cx && editCz == chunk->cz && InHeight(edit.y)) {
            int sectionY = SurfaceSectionYFromBlockY(edit.y);
            if (!ChunkTerrainSectionIsResolved(chunk, sectionY) &&
                !ChunkGetSectionConst(chunk, sectionY) &&
                WorldCurrentSurfaceSnapshot()->context.kind ==
                    WORLD_SURFACE_HOME &&
                !GenerateChunkTerrainSectionBase(
                    chunk, chunk->cx, chunk->cz, sectionY,
                    WorldTerrainMode())) {
                continue;
            }
            ChunkSetLocalBlock(chunk, editLx, edit.y, editLz, edit.type);
        }
    }
}
