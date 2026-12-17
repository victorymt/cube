#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"
#include "world/chunks.h"
#include "world/terrain_cube_structures.h"
#include "world/surface_topology.h"
#include "world/terrain_cube_flora.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool GenerateCubeJob(const TerrainCubeContext *context,
                            SurfaceCubeChunkKey key, Chunk *staging,
                            ChunkGenScope scope, int sectionY)
{
    if (scope == CHUNK_GEN_SCOPE_COLUMN)
        return TerrainCubeGenerateChunk(context, key, staging);
    return scope == CHUNK_GEN_SCOPE_SECTION &&
        TerrainCubeGenerateChunkSection(context, staging, sectionY);
}

bool TerrainCubePrepareJob(TerrainCubeContext *context,
                           SurfaceCubeChunkKey key, ChunkGenJob *job)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!job || job->inUse || job->running || job->done || job->queued ||
        job->completionQueued || job->columnResult || job->cubeContext || !snapshot ||
        !SurfaceCubeChunkKeyIsValid(key) || key.bodyId != snapshot->context.bodyId ||
        (snapshot->context.kind == WORLD_SURFACE_HOME && key.bodyId != 0) ||
        (snapshot->context.kind == WORLD_SURFACE_PLANET && key.bodyId == 0) ||
        (job->scope != CHUNK_GEN_SCOPE_COLUMN && job->scope != CHUNK_GEN_SCOPE_SECTION) ||
        (job->scope == CHUNK_GEN_SCOPE_SECTION &&
         (job->sectionY < TERRAIN_CUBE_MIN_RADIAL / SURFACE_SECTION_HEIGHT ||
          job->sectionY >= SURFACE_MAX_Y_EXCLUSIVE / SURFACE_SECTION_HEIGHT))) return false;
    TerrainCubeContext *retained = TerrainCubeContextRetain(context);
    if (!retained) return false;
    job->cubeContext = retained;
    job->generateCube = GenerateCubeJob;
    job->releaseCube = TerrainCubeContextRelease;
    job->cubeGrid = true;
    job->spherical = true;
    job->cubeKey = key;
    job->worldGeneration = TerrainCubeContextGeneration(context);
    job->surfaceAddress = (SurfaceAddress){key.bodyId, key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, 0};
    job->cx = key.u;
    job->cz = key.v;
    return true;
}

/* Fills one section with its procedural base terrain and marks it resolved.
 *
 * A section object can already exist while it is not yet resolved: the tree and
 * cover stages create sections through ChunkGetSection(..., true) and write
 * single blocks into them. Refusing that case left such a section permanently
 * unresolved, and every later request then reported it ready because the object
 * existed. Those sections also held the only tree blocks above the ground shell,
 * so the base merge fills air cells only and never overwrites them. */
static bool GenerateCubeSectionBase(const TerrainCubeContext *context,
                                    Chunk *staging, int sectionY)
{
    if (!staging || staging->loaded || !staging->cubeGrid || !staging->spherical ||
        ChunkTerrainSectionIsResolved(staging, sectionY)) return false;
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    if (!TerrainCubeGenerateSection(context, staging->cubeKey, sectionY, blocks)) return false;
    ChunkSection *section = ChunkGetSection(staging, sectionY, false);
    bool any = section != NULL;
    for (int u = 0; u < CHUNK_SIZE; u++)
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++)
            for (int v = 0; v < CHUNK_SIZE; v++) {
                if (blocks[u][y][v] == BLOCK_AIR) continue;
                any = true;
                if (!section) {
                    section = ChunkGetSection(staging, sectionY, true);
                    if (!section) return false;
                }
                /* Blocks already written into this section by the decoration
                 * stages win: the base only fills what is still air. */
                if (section->blocks[u][y][v] == BLOCK_AIR)
                    section->blocks[u][y][v] = blocks[u][y][v];
            }
    if (any) {
        section->dirty = true;
        if (!section->dirtyStamp) section->dirtyStamp = 1;
    }
    return ChunkMarkTerrainSectionResolved(staging, sectionY);
}

/* Every section the decoration stages materialized must end up resolved, or the
 * streaming layer reports it ready forever and never bases it. */
static bool ResolveDecoratedSections(const TerrainCubeContext *context,
                                     Chunk *staging)
{
    for (int i = 0; i < staging->sectionCount; i++) {
        int sectionY = staging->sections[i]->sectionY;
        if (ChunkTerrainSectionIsResolved(staging, sectionY)) continue;
        if (!GenerateCubeSectionBase(context, staging, sectionY)) return false;
    }
    return true;
}

typedef struct StructureTarget {
    const TerrainCubeContext *context;
    Chunk *staging;
} StructureTarget;

static bool WriteStructureBlock(void *data, SurfaceAddress cell, BlockType block)
{
    StructureTarget *target = data;
    /* A structure op that leaves this chunk is not this chunk's to write. The
     * previous implementation checked this before writing; without it a wrong
     * unfold base would silently land the block in a neighbouring chunk. */
    SurfaceCubeChunkKey cellKey;
    if (!SurfaceCubeChunkAt(cell, &cellKey) ||
        !SurfaceCubeChunkKeyEqual(cellKey, target->staging->cubeKey)) return true;
    int section = SurfaceSectionYFromBlockY(cell.radial);
    if (!ChunkTerrainSectionIsResolved(target->staging, section) &&
        !GenerateCubeSectionBase(target->context, target->staging, section)) return false;
    return ChunkSetLocalBlock(target->staging, cell.u % CHUNK_SIZE, cell.radial,
                              cell.v % CHUNK_SIZE, block);
}

static bool GenerateCubeStructures(const TerrainCubeContext *context,
                                   Chunk *staging, int sectionY)
{
    StructureTarget target = {context, staging};
    int minY = sectionY == INT_MIN ? TERRAIN_CUBE_MIN_RADIAL : sectionY * SURFACE_SECTION_HEIGHT;
    int maxY = sectionY == INT_MIN ? SURFACE_MAX_Y_EXCLUSIVE : minY + SURFACE_SECTION_HEIGHT;
    return TerrainCubeVisitStructures(context, staging->cubeKey, minY, maxY,
                                     WriteStructureBlock, &target);
}

/* A section job runs four stages over the same chunk. Each of the base, cover
 * and structure stages samples that chunk's 256 columns, and the sample is a
 * pure function of the immutable context plus the cell, so priming the block
 * once turns the repeats into array reads. Trees still sample neighbours; those
 * lookups miss the block and are computed directly. */
bool TerrainCubeGenerateChunkSection(const TerrainCubeContext *context,
                                     Chunk *staging, int sectionY)
{
    bool primed = staging &&
        TerrainCubeColumnsPrime(context, staging->cubeKey);
    bool ok = primed &&
        GenerateCubeSectionBase(context, staging, sectionY) &&
        TerrainCubeGenerateHomeCover(context, staging, sectionY) &&
        TerrainCubeGenerateHomeTrees(context, staging, sectionY) &&
        GenerateCubeStructures(context, staging, sectionY) &&
        ResolveDecoratedSections(context, staging);
    TerrainCubeColumnsDrop();
    return ok;
}

enum { WATER_SURFACE_DEPTH = 6 * SURFACE_SECTION_HEIGHT };

// A chunk that intersects a hollow ridge can have several disjoint
// surfaces at one horizontal coordinate. Record sections on both sides
// of each exposed face, leaving the buried interior and open air sparse.
static bool Profile(const TerrainCubeContext *context, const TerrainCubeColumn *column, RockColumn *out)
{
    const SurfaceTerrainSample *s = &column->terrain;
    int liquid = (int)s->seaLevel;
    if (s->landform.hasWater && s->landform.waterLevel > liquid)
        liquid = (int)floorf(s->landform.waterLevel);
    *out = (RockColumn){(int)lroundf(s->elevation),liquid,s->strata.layers,
                        s->landform.kind == LANDFORM_RIVER, false};
    if (!TerrainCubeCliffPassages(context,column,1,&out->layers)) return false;
    out->chamber = out->layers.cavities > s->strata.layers.cavities;
    return true;
}

// The normal streaming shell includes one full section above and below
// the exposed surface. Deep chamber walls need only the cells on either
// side of the face and its one-cell ambient-occlusion halo.
static void ExposeRange(bool *sections, int bottom, int top, bool chamber)
{
    if (top < bottom) return;
    if (chamber) { --bottom; ++top; }
    if (bottom >= SURFACE_MAX_Y_EXCLUSIVE || top < SURFACE_MIN_Y) return;
    if (top >= SURFACE_MAX_Y_EXCLUSIVE) top = SURFACE_MAX_Y_EXCLUSIVE-1;
    if (bottom < SURFACE_MIN_Y) bottom = SURFACE_MIN_Y;
    int a = SurfaceSectionYFromBlockY(bottom)-SURFACE_SECTION_MIN_Y;
    int b = SurfaceSectionYFromBlockY(top)-SURFACE_SECTION_MIN_Y;
    if (!chamber && a > 0) --a;
    if (!chamber && b+1 < SURFACE_SECTION_COUNT) ++b;
    memset(sections+a,1,(size_t)(b-a+1)*sizeof(*sections));
}

static void Expose(bool *sections, int bottom, int top)
{
    ExposeRange(sections,bottom,top,false);
}

// The neighbouring column exposes [low,high] of this ground wall. Skip
// the empty interiors and include a pool only where it borders dry air.
static void ExposeGround(bool *sections, const RockColumn *c, int low, int high, int dry, bool chamber)
{
    if (high > c->top) high = c->top;
    if (high < low) return;
    for (int i=0; i<c->layers.cavities; ++i) {
        TerrainLayer s = c->layers.spans[i];
        if (s.high <= low) continue;
        if (s.low > high) break;
        ExposeRange(sections,low,s.low-1,chamber);
        int start = low > s.low ? low : s.low;
        if (start < dry) start = dry;
        if (start < s.waterEnd) Expose(sections,start,high<s.waterEnd?high:s.waterEnd-1);
        low = s.high;
    }
    ExposeRange(sections,low,high,chamber);
}

// A detached slab only needs its exposed sides. Infer solid overlap from
// the neighbour's ground, cavities and slabs without filling the air gap.
static void ExposeSlab(bool *sections, TerrainLayer slab, const RockColumn *n)
{
    for (int i=0; i<n->layers.cavities; ++i) {
        TerrainLayer s = n->layers.spans[i];
        int a = slab.low > s.low ? slab.low : s.low;
        int b = slab.high < s.high ? slab.high : s.high;
        if (a < b) Expose(sections,a,b-1);
    }
    int low = slab.low > n->top ? slab.low : n->top+1;
    for (int i=n->layers.cavities; i<n->layers.count; ++i) {
        TerrainLayer s = n->layers.spans[i];
        if (s.high <= low) continue;
        if (s.low >= slab.high) break;
        Expose(sections,low,s.low-1);
        low = s.high;
    }
    Expose(sections,low,slab.high-1);
}

static void ExposeSide(bool *sections, const RockColumn *c, const RockColumn *n)
{
    int low = n->top+1;
    if (c->liquid>=0 && low<c->liquid-WATER_SURFACE_DEPTH+1)
        low = c->liquid-WATER_SURFACE_DEPTH+1;
    if (low <= c->top) ExposeGround(sections,c,low,c->top,n->liquid+1,false);
    for (int i=0; i<n->layers.cavities; ++i) {
        TerrainLayer s = n->layers.spans[i];
        ExposeGround(sections,c,s.low,s.high-1,s.waterEnd,n->chamber);
    }
    for (int i=c->layers.cavities; i<c->layers.count; ++i)
        ExposeSlab(sections,c->layers.spans[i],n);
}

void TerrainCubeExposeSides(bool *sections, const RockColumn *c, const RockColumn *n,
                            bool shared, bool deep)
{
    if (!deep || c->layers.count || n->layers.cavities) ExposeSide(sections,c,n);
    // At a chunk rim the opposite mesh also needs known air on this side.
    // Empty sections are resolved without allocating their voxel arrays.
    if (shared && (c->layers.count || n->layers.count)) ExposeSide(sections,n,c);
}

static bool GenerateExposedShell(const TerrainCubeContext *context, Chunk *staging)
{
    RockColumn columns[CHUNK_SIZE+2][CHUNK_SIZE+2];
    bool sections[SURFACE_SECTION_COUNT] = {false};
    for (int u = 0; u < CHUNK_SIZE; u++) for (int v = 0; v < CHUNK_SIZE; v++) {
        SurfaceAddress cell = staging->surfaceAddress;
        cell.u += u;
        cell.v += v;
        TerrainCubeColumn column;
        if (!TerrainCubeSampleColumn(context, cell, &column)) return false;
        if (!Profile(context,&column,&columns[u+1][v+1])) return false;
        if (u && v && u != CHUNK_SIZE-1 && v != CHUNK_SIZE-1) continue;
        // Integer transport gives the four edges, including face folds.
        for (int side = 0; side < 4; ++side) {
            if ((side < 2 ? u : v) != ((side & 1) ? CHUNK_SIZE - 1 : 0)) continue;
            SurfaceAddress other;
            if (!SurfaceCubeCellNeighbor(cell, (SurfaceCubeEdge)side, &other, NULL) ||
                !TerrainCubeSampleColumn(context,other,&column)) return false;
            int du = (side == 1)-(side == 0), dv = (side == 3)-(side == 2);
            if (!Profile(context,&column,&columns[u+1+du][v+1+dv])) return false;
        }
    }
    // Intersect the free interval of every column in this chunk. Include
    // lakes and rivers, and stop below the first overlying slab anywhere.
    int ground = SURFACE_MIN_Y, ceiling = SURFACE_MAX_Y_EXCLUSIVE;
    for (int u=1; u<=CHUNK_SIZE; ++u) for (int v=1; v<=CHUNK_SIZE; ++v) {
        RockColumn c = columns[u][v];
        if (c.top > ground) ground = c.top;
        if (c.liquid > ground) ground = c.liquid;
        for (int i=0; i<c.layers.count; ++i) {
            TerrainLayer s = c.layers.spans[i];
            if (i >= c.layers.cavities && s.low < ceiling) ceiling = s.low;
            ExposeRange(sections,s.low-1,s.low,c.chamber);
            ExposeRange(sections,s.high-1,s.high,c.chamber);
            if (s.waterEnd > s.low && s.waterEnd < s.high)
                Expose(sections,s.waterEnd-1,s.waterEnd);
        }
        bool deep = c.liquid >= 0 && !c.river && c.liquid-c.top > WATER_SURFACE_DEPTH;
        if (c.liquid >= 0 && c.liquid > c.top) {
            // Diving requests deep water on demand, but a falling river
            // sheet must be visible all the way to the plunge pool.
            Expose(sections,c.river?c.top+1:c.liquid,c.liquid);
        }
        if (!deep) Expose(sections,c.top,c.top);
        RockColumn edges[] = {columns[u-1][v],columns[u+1][v],
                              columns[u][v-1],columns[u][v+1]};
        for (int k=0; k<4; ++k) {
            RockColumn n = edges[k];
            bool edge = (k==0 && u==1) || (k==1 && u==CHUNK_SIZE) ||
                        (k==2 && v==1) || (k==3 && v==CHUNK_SIZE);
            TerrainCubeExposeSides(sections,&c,&n,edge,deep);
        }
    }
    if (ceiling < SURFACE_MAX_Y_EXCLUSIVE) {
        staging->cubeGapFirst = SurfaceSectionYFromBlockY(ground)+1;
        staging->cubeGapEnd = SurfaceSectionYFromBlockY(ceiling);
    }
    for (int i=0; i<SURFACE_SECTION_COUNT; i++)
        if (sections[i] && !GenerateCubeSectionBase(context,staging,i+SURFACE_SECTION_MIN_Y))
            return false;
    return true;
}

bool TerrainCubeGenerateChunk(const TerrainCubeContext *context,
                              SurfaceCubeChunkKey key, Chunk *staging)
{
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    if (!snapshot || !staging || staging->loaded || staging->sectionCount ||
        staging->resolvedTerrainSectionCount || !SurfaceCubeChunkKeyIsValid(key) ||
        key.bodyId != snapshot->context.bodyId) return false;
    staging->spherical = true;
    staging->cubeGrid = true;
    staging->cubeKey = key;
    staging->cubeWorldGeneration = TerrainCubeContextGeneration(context);
    staging->surfaceAddress = (SurfaceAddress){key.bodyId, key.face,
        key.u*CHUNK_SIZE, key.v*CHUNK_SIZE, 0};
    /* Sample the chunk's columns once and let every later stage read them: the
     * coverage sweep below, each base section, cover, and any section the
     * decoration stages materialize. Without this the same 256 columns are
     * sampled once per stage and once per section. */
    if (!TerrainCubeColumnsPrime(context, key)) return false;
    bool ok = GenerateExposedShell(context, staging) &&
        TerrainCubeGenerateHomeCover(context, staging, INT_MIN) &&
        TerrainCubeGenerateHomeTrees(context, staging, INT_MIN) &&
        GenerateCubeStructures(context, staging, INT_MIN) &&
        ResolveDecoratedSections(context, staging);
    TerrainCubeColumnsDrop();
    return ok;
}

// Only used on a short list of spawn sites before live streaming starts.
// Ask the final section generator, including structures, for the same
// support and headroom a player will meet on their first frame.
bool TerrainCubeSpawnClear(const TerrainCubeContext *ctx, SurfaceAddress ground)
{
    if (!ctx || !SurfaceAddressIsValid(ground)) return false;
    bool clear = true;
    Chunk *scratch = calloc(1, sizeof(*scratch));
    if (!scratch) return false;
    scratch->cubeGrid = scratch->spherical = true;
    clear = SurfaceCubeChunkAt(ground, &scratch->cubeKey);
    int u = ground.u % CHUNK_SIZE, v = ground.v % CHUNK_SIZE;
    // Keep the check inside one chunk. The map search has many alternatives
    // and can move a few cells sideways when a candidate straddles a seam.
    if (u < 2 || v < 2 || u >= CHUNK_SIZE-2 || v >= CHUNK_SIZE-2) clear = false;
    int top = ground.radial + 4;
    for (int sy = SurfaceSectionYFromBlockY(ground.radial);
         clear && sy <= SurfaceSectionYFromBlockY(top); ++sy)
        clear = TerrainCubeGenerateChunkSection(ctx,scratch,sy);
    if (clear) {
        WorldCell floor = ChunkGetLocalCell(scratch,u,ground.radial,v);
        clear = floor.block != BLOCK_AIR && !floor.waterVolume;
    }
    for (int x = u-2; clear && x <= u+2; ++x)
        for (int z = v-2; clear && z <= v+2; ++z)
            for (int y = ground.radial+1; clear && y <= top; ++y) {
                WorldCell cell = ChunkGetLocalCell(scratch,x,y,z);
                if (cell.waterVolume ||
                    (cell.block != BLOCK_AIR && !WorldCellBlockIsPlant(cell.block))) clear = false;
            }
    ChunkClearBlockStorage(scratch);
    free(scratch);
    return clear;
}

// At most a handful of chunks intersect the first few steps. Verify the
// decorated blocks, including overhanging branches whose roots are off path.
bool TerrainCubeTrailClear(const TerrainCubeContext *ctx, const SurfaceBasis *eye,
                           float yaw, int ground)
{
    if (!ctx || !eye || !isfinite(yaw) || ground < SURFACE_MIN_Y ||
        ground >= SURFACE_MAX_Y_EXCLUSIVE - 21) return false;
    enum { LIMIT = 8 };
    Chunk *columns[LIMIT] = {0};
    int count = 0;
    float dx = sinf(yaw), dz = cosf(yaw);
    bool clear = true;
    for (int step = 0; clear && step <= 42; ++step) {
        float d = step*.25f;
        for (int k = -1; clear && k <= 1; ++k) {
            float side = k * .45f;
            SurfaceVector centre = SurfacePointFromLocal(eye,
                (Vector3){ d*dx + side*dz, 0, d*dz - side*dx });
            SurfaceAddress cell;
            SurfaceCubeChunkKey key;
            if (!SurfaceCellFromPoint(0, centre, &cell) || !SurfaceCubeChunkAt(cell, &key)) {
                clear = false;
                break;
            }
            int i = 0;
            while (i < count && !SurfaceCubeChunkKeyEqual(columns[i]->cubeKey, key)) ++i;
            if (i == count) {
                if (count == LIMIT || !(columns[i] = calloc(1, sizeof(Chunk)))) {
                    clear = false;
                    break;
                }
                ++count;
                columns[i]->cubeGrid = columns[i]->spherical = true;
                columns[i]->cubeKey = key;
                for (int sy = SurfaceSectionYFromBlockY(ground);
                     clear && sy <= SurfaceSectionYFromBlockY(ground+20); ++sy)
                    clear = TerrainCubeGenerateChunkSection(ctx, columns[i], sy);
            }
            int u = cell.u % CHUNK_SIZE, v = cell.v % CHUNK_SIZE;
            WorldCell floor = ChunkGetLocalCell(columns[i], u, ground, v);
            if (!k && (floor.waterVolume || WorldCellCanContainWater(floor.block))) clear = false;
            int height = d >= 9.5f ? 20 : 3;
            for (int y = 1; clear && y <= height; ++y) {
                WorldCell c = ChunkGetLocalCell(columns[i], u, ground+y, v);
                if (c.waterVolume || !WorldCellCanContainWater(c.block)) clear = false;
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        ChunkClearBlockStorage(columns[i]);
        free(columns[i]);
    }
    return clear;
}
