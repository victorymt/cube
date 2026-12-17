/* Full-resolution Homeworld columns for terrain_preview.py and tools/survey.
 * The horizontal stride is a sampling distance, never a rendering LOD. */
#include "probe_support.h"
#include "world/block_types.h"
#include "world/terrain_cube.h"
#include "world/terrain_generation.h"

#include <errno.h>

static uint32_t Number(const char *text, uint32_t max)
{
    char *end;
    errno = 0;
    unsigned long n = strtoul(text, &end, 10);
    if (errno || end == text || *end || *text == '-' || n > max)
        ProbeFail("expected a value in 0..%u, got %s", max, text);
    return (uint32_t)n;
}

/* Keep individual radial cells in the section, including shallow caves that
 * are absent from the sparse overrides. Only equal neighbours are coalesced. */
static void Profile(FILE *out, const TerrainCubeContext *ctx, const TerrainCubeColumn *col,
                    int low)
{
    const SurfaceTerrainSample *t = &col->terrain;
    const TerrainLayers *layers = &t->strata.layers;
    int bed = (int)lroundf(t->elevation);
    int high = bed + 1;
    if (layers->count && layers->spans[layers->count-1].high > high)
        high = layers->spans[layers->count-1].high;
    if (t->landform.hasWater) high = (int)fmaxf(high, floorf(t->landform.waterLevel) + 1);
    high = (int)fmaxf(high, t->seaLevel + 1);
    if (low < TERRAIN_CUBE_MIN_RADIAL) low = TERRAIN_CUBE_MIN_RADIAL;
    if (high > SURFACE_MAX_Y_EXCLUSIVE) high = SURFACE_MAX_Y_EXCLUSIVE;
    char last = 0;
    for (int y = low; y < high; ++y) {
        BlockType block;
        if (!TerrainCubeBlock(ctx, col, y, &block)) ProbeFail("section sample failed at y=%d", y);
        char kind = block == BLOCK_AIR ? 'A' : block == BLOCK_WATER ? 'W' :
                    block == BLOCK_ICE ? 'I' : block == BLOCK_LAVA ? 'L' : 'R';
        if (kind != last) {
            fprintf(out, "%d:%c|", y, kind);
            last = kind;
        }
    }
    fprintf(out, "%d", high);
}

typedef struct Sample {
    TerrainCubeColumn column;
    SurfaceVector position;
} Sample;

typedef enum GridMode { PREVIEW, SURVEY_COARSE, SURVEY_FINE } GridMode;

/* Maximum rise/run to a cardinal grid neighbour. Chord lengths at radial
 * zero preserve the local cube metric even at an edge. */
static double Grade(const Sample *grid, int i, int side)
{
    const int adjacent[] = { i - 1, i + 1, i - side, i + side };
    double grade = 0;
    for (int k = 0; k < 4; k++) {
        int j = adjacent[k];
        if (j < 0 || j >= side*side || (k < 2 && j/side != i/side)) continue;
        double run = SurfaceVectorLength(SurfaceVectorSubtract(grid[i].position, grid[j].position));
        if (run > 0) grade = fmax(grade, fabs(grid[i].column.terrain.elevation -
                                              grid[j].column.terrain.elevation) / run);
    }
    return grade;
}

static void SampleGrid(FILE *out, const ProbeContext *probe, uint32_t seed,
                       int radius, int step, GridMode mode)
{
    WorldSurfaceSnapshot world = {.context = {.active = true, .kind = WORLD_SURFACE_HOME,
        .bodyId = probe->bodyId, .seed = seed, .topology = SURFACE_TOPOLOGY_CUBE_V2}};
    TerrainCubeContext *ctx = TerrainCubeContextCreate(&world, TERRAIN_VARIED, 1);
    if (!ctx) ProbeFail("cannot build Homeworld seed %u", seed);
    ProbeNote("terrain: seed=%u radius=%d stride=%d cube=%u history=%u", seed, radius, step,
              TERRAIN_GENERATION_CUBE, TerrainGenerationVersion());
    int side = radius*2 + 1, floor = SURFACE_MAX_Y_EXCLUSIVE;
    Sample *grid = calloc(side*side, sizeof(*grid));
    if (!grid) ProbeFail("cannot allocate terrain grid");
    for (int i = 0; i < side*side; ++i) {
        int u = i%side - radius, v = i/side - radius;
        SurfaceAddress a;
        if (!SurfaceCellOffset(probe->address, u*step, v*step, 0, &a) ||
            !SurfaceCellCenter(a, &grid[i].position) ||
            !TerrainCubeSampleColumn(ctx, a, &grid[i].column))
            ProbeFail("grid sample failed at offset %d,%d", u*step, v*step);
        const SurfaceTerrainSample *t = &grid[i].column.terrain;
        ProbeRequireFinite("elevation", t->elevation);
        if (v || mode == SURVEY_COARSE) continue;
        const TerrainLayers *layers = &t->strata.layers;
        int low = (int)lroundf(t->elevation) - 128;
        if (layers->cavities && layers->spans[0].low - 64 < low) low = layers->spans[0].low - 64;
        if (low < floor) floor = low;
    }
    for (int i = 0; i < side*side; ++i) {
        int u = i%side - radius, v = i/side - radius;
        const TerrainCubeColumn *col = &grid[i].column;
        SurfaceAddress a = col->address;
        if (!u && !v) {
            SurfaceCubeChunkKey measured;
            if (!SurfaceAddressEqual(col->address, probe->address) || !SurfaceCubeChunkAt(col->address, &measured))
                ProbeFail("sample centre disagrees with scene");
            ProbeRequireChunk(probe, &measured, "centre column");
        }
        const SurfaceTerrainSample *t = &col->terrain;
        const LandformSample *flow = &t->landform;
        const TerrainLayers *layers = &t->strata.layers;
        ProbeRequireFinite("slope", flow->slope);
        ProbeRequireFinite("area", flow->area);
        ProbeRequireFinite("wetness", flow->wetness);
        BlockType ground;
        if (!TerrainCubeBlock(ctx, col, (int)lroundf(t->elevation), &ground))
            ProbeFail("ground sample failed at %d,%d", a.u, a.v);
        fprintf(out, "%u,%d,%d,%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%u,%s,%d,%d,%u,\"%s\",%u,%u,",
                seed, u*step, v*step, a.face, a.u, a.v, t->elevation, Grade(grid, i, side), flow->slope,
                flow->wetness, flow->area, flow->watershed, LandformKindName(flow->kind),
                flow->hasWater, t->bathymetry.waterDepth, t->strata.iceDepth, BlockName(ground),
                layers->lowerMask, layers->shaftMask);
        for (int j = 0; j < layers->count; ++j) {
            TerrainLayer s = layers->spans[j];
            fprintf(out, "%s%c:%d:%d:%d", j ? "|" : "", j < layers->cavities ? 'C' : 'R',
                    s.low, s.waterEnd, s.high);
        }
        fputc(',', out);
        if (!v && mode != SURVEY_COARSE) Profile(out, ctx, col, floor);
        if (mode != PREVIEW) {
            SurfaceVector p = grid[i].position;
            if (!SurfaceVectorIsFinite(p)) ProbeFail("nonfinite grid position");
            ProbeRequireFinite("sea level", t->seaLevel);
            fprintf(out, ",%.17g,%.17g,%.17g,%.9g,", p.x, p.y, p.z, t->seaLevel);
            if (flow->hasWater) {
                ProbeRequireFinite("water level", flow->waterLevel);
                fprintf(out, "%.9g", flow->waterLevel);
            }
        }
        fputc('\n', out);
    }
    free(grid);
    TerrainCubeContextRelease(ctx);
}

int main(int argc, char **argv)
{
    ProbeContext probe;
    SurfaceCubeChunkKey centre;
    ProbeOpen(&probe);
    ProbeChunkOf(&probe, &centre);
    if (probe.bodyId != 0) ProbeFail("terrain preview supports Homeworld only");
    const char *path = getenv("TERRAIN_GRID");
    if (!path || argc < 4) ProbeFail("use terrain_preview.py with a scene and seeds");
    GridMode mode = PREVIEW;
    if (!strcmp(argv[1], "--survey-coarse")) mode = SURVEY_COARSE;
    if (!strcmp(argv[1], "--survey-fine")) mode = SURVEY_FINE;
    int first = mode == PREVIEW ? 1 : 2;
    if (mode != PREVIEW && argc != 5) ProbeFail("survey needs radius, stride and one seed");
    int radius = Number(argv[first], 96), step = Number(argv[first+1], mode == PREVIEW ? 256 : 65535);
    if (!radius || !step) ProbeFail("radius and stride must be positive");
    if (radius*step > SURFACE_FACE_BLOCKS/2) ProbeFail("survey extends beyond half a face");
    if (mode != PREVIEW)
        ProbeNote("survey: stage=%s face_size=%d", mode == SURVEY_COARSE ? "coarse" : "fine",
                  SURFACE_FACE_BLOCKS);
    FILE *out = fopen(path, "w");
    if (!out) ProbeFail("cannot open %s", path);
    fprintf(out, "seed,du,dv,face,u,v,elevation,grade,slope,wetness,area,watershed,landform,"
                 "surface_water,ocean_depth,ice_depth,ground,lower_mask,shaft_mask,layers,section");
    if (mode != PREVIEW) fputs(",x,y,z,sea_level,water_level", out);
    fputc('\n', out);
    for (int i = first+2; i < argc; ++i) {
        uint32_t seed = Number(argv[i], UINT32_MAX);
        SampleGrid(out, &probe, seed ? seed : DEFAULT_WORLD_SEED, radius, step, mode);
    }
    if (ferror(out) || fclose(out)) ProbeFail("cannot write grid %s", path);
    return ProbeClose(&probe);
}
