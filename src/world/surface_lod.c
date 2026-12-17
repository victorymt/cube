#include "world/surface_lod.h"
#include "world/surface_far.h"
#include "world/chunks_internal.h"
#include "world/surface_cube_contract.h"
#include "world/terrain_cube.h"
#include "world/terrain_cube_internal.h"
#include "world/terrain_province_internal.h"
#include "world/world_cube.h"

#include <stdlib.h>

void SurfaceLodRelease(SurfaceLodPatch *patch)
{
    if (!patch) return;
    for (int i = 0; i < SURFACE_LOD_LEVELS; i++) free(patch->levels[i]);
    free(patch->roots);
    free(patch->runs);
    free(patch->columns);
    free(patch);
}

const SurfaceLodRun *SurfaceLodAt(const SurfaceLodPatch *patch,
                                  SurfaceLodColumn column, int radial)
{
    for (unsigned i = 0; i < column.count; i++) {
        const SurfaceLodRun *run = patch->runs + column.first + i;
        if (radial < run->bottom) break;
        if (radial < run->top) return run;
    }
    return NULL;
}

static bool Append(SurfaceLodPatch *patch, SurfaceLodColumn *column,
                   int y, WorldCell cell, uint32_t root)
{
    if (column->count) {
        SurfaceLodRun *last = patch->runs + patch->runCount - 1;
        if (last->top == y && last->block == cell.block &&
            last->water == cell.waterVolume && last->root == root) {
            last->top++;
            return true;
        }
    }
    if (patch->runCount % 65536 == 0) {
        size_t size = (size_t)patch->runCount + 65536;
        if (size > UINT32_MAX) return false;
        SurfaceLodRun *runs = realloc(patch->runs, size * sizeof(*runs));
        if (!runs) return false;
        patch->runs = runs;
    }
    patch->runs[patch->runCount++] = (SurfaceLodRun){
        y, y + 1, cell.block, cell.waterVolume, root
    };
    column->count++;
    return true;
}

static bool Extract(SurfaceLodPatch *patch, Chunk *chunk, int x, int z)
{
    unsigned base = patch->rootCount;
    if (chunk->floraStructureCount) {
        unsigned count = base + chunk->floraStructureCount;
        SurfaceAddress *roots = realloc(patch->roots, count * sizeof(*roots));
        if (!roots) return false;
        patch->roots = roots;
        for (int i = 0; i < chunk->floraStructureCount; i++)
            roots[patch->rootCount++] = chunk->floraStructures[i].rootAddress;
    }
    int n = chunk->resolvedTerrainSectionCount;
    FloraStructureOwners *owners = calloc(n, sizeof(*owners));
    if (!owners) return false;
    for (int i = 0; i < n; i++) {
        int sy = chunk->resolvedTerrainSectionYs[i];
        const ChunkSection *section = ChunkGetSectionConst(chunk, sy);
        FloraStructureOwnersBuild(owners + i, section ? section->blocks : NULL,
            sy * SURFACE_SECTION_HEIGHT, 0, 0, &chunk->cubeKey,
            chunk->floraStructures, chunk->floraStructureCount);
    }
    bool ok = true;
    for (int u = 0; ok && u < CHUNK_SIZE; u++) {
        for (int v = 0; ok && v < CHUNK_SIZE; v++) {
            SurfaceLodColumn *column = patch->columns + (z+v)*patch->width + x+u;
            column->first = patch->runCount;
            for (int i = 0; ok && i < n; i++) {
                int bottom = chunk->resolvedTerrainSectionYs[i] * SURFACE_SECTION_HEIGHT;
                for (int j = 0; ok && j < SURFACE_SECTION_HEIGHT; j++) {
                    int owner = owners[i].cells[u][j][v];
                    WorldCell cell = {0};
                    if (!ChunkTryGetLocalCell(chunk, u, bottom+j, v, &cell) &&
                        ChunkGetSectionConst(chunk, chunk->resolvedTerrainSectionYs[i])) {
                        ok = false;
                        break;
                    }
                    ok = Append(patch, column, bottom+j, cell,
                                owner < 0 ? 0 : base + owner + 1);
                }
            }
        }
    }
    free(owners);
    return ok;
}

bool SurfaceLodResolveEdits(const TerrainCubeContext *context, Chunk *chunk)
{
    for (unsigned i = 0; i < WorldCubeEditCount(); i++) {
        WorldBlockAddress edit;
        WorldCell cell;
        SurfaceCubeChunkKey key;
        if (!WorldCubeCellEditAt(i, &edit, &cell)) return false;
        if (!SurfaceCubeChunkAt(edit.at.surface, &key) ||
            !SurfaceCubeChunkKeyEqual(key, chunk->cubeKey)) continue;
        int sy = SurfaceSectionYFromBlockY(edit.at.surface.radial);
        if (!ChunkTerrainSectionIsResolved(chunk, sy) &&
            !TerrainCubeGenerateChunkSection(context, chunk, sy)) return false;
    }
    return WorldCubeApplyEdits(chunk);
}

bool SurfaceLodSnapshot(SurfaceCubeChunkKey key, Chunk *out)
{
    const TerrainCubeContext *context = SurfaceCubeContractTerrain(WorldCurrentSurfaceContract());
    return context && TerrainCubeContextGeneration(context) == WorldCurrentGeneration() &&
           TerrainCubeGenerateChunk(context, key, out) && SurfaceLodResolveEdits(context, out);
}

static bool Uploaded(const Model *model)
{
    return model->meshCount && model->meshes && model->meshes[0].vboId &&
           model->meshes[0].vboId[0];
}

bool SurfaceLodCanPublish(const Chunk *local, const Chunk *snapshot)
{
    if (!local || !local->loaded || !local->cubeGrid || !snapshot ||
        local->cubeWorldGeneration != snapshot->cubeWorldGeneration ||
        !SurfaceCubeChunkKeyEqual(local->cubeKey, snapshot->cubeKey) ||
        local->activeLod != CHUNK_LOD_EXACT || local->targetLod != CHUNK_LOD_EXACT)
        return false;
    for (int i = 0; i < snapshot->sectionCount; i++) {
        int sy = snapshot->sections[i]->sectionY;
        if (!ChunkGetSectionConst(local, sy) && !ChunkTerrainSectionIsResolved(local, sy))
            return false;
    }
    for (int i = 0; i < local->sectionCount; i++) {
        const ChunkSection *s = local->sections[i];
        if (!ChunkSectionLodReady(s, CHUNK_LOD_EXACT) ||
            (s->hasModel && !Uploaded(&s->model)) ||
            (s->hasWaterModel && !Uploaded(&s->waterModel)) ||
            (s->hasFloraModel && !Uploaded(&s->floraModel))) return false;
    }
    return true;
}

SurfaceLodPatch *SurfaceLodCapture(SurfaceAddress origin, int width)
{
    const TerrainCubeContext *context = SurfaceCubeContractTerrain(WorldCurrentSurfaceContract());
    if (!context || TerrainCubeContextGeneration(context) != WorldCurrentGeneration() ||
        !SurfaceContractAddressIsValid(origin) || width <= 0 || width > SURFACE_LOD_CAPTURE_MAX_WIDTH ||
        width % CHUNK_SIZE || origin.u % CHUNK_SIZE || origin.v % CHUNK_SIZE ||
        origin.u + width > SURFACE_FACE_BLOCKS || origin.v + width > SURFACE_FACE_BLOCKS)
        return NULL;
    SurfaceLodPatch *patch = calloc(1, sizeof(*patch));
    if (!patch) return NULL;
    patch->origin = origin;
    patch->width = width;
    patch->columns = calloc(width * width, sizeof(*patch->columns));
    bool ok = patch->columns != NULL;
    for (int z = 0; ok && z < width; z += CHUNK_SIZE) {
        for (int x = 0; ok && x < width; x += CHUNK_SIZE) {
            SurfaceCubeChunkKey key = {origin.bodyId, origin.face,
                (origin.u+x)/CHUNK_SIZE, (origin.v+z)/CHUNK_SIZE};
            Chunk staging = {0};
            ok = SurfaceLodSnapshot(key, &staging) && Extract(patch, &staging, x, z);
            ChunkClearBlockStorage(&staging);
        }
    }
    if (ok) return patch;
    SurfaceLodRelease(patch);
    return NULL;
}

BlockType SurfaceLodMaterial(const SurfaceLodRun *run)
{
    if (!run) return BLOCK_AIR;
    if (run->water) return BLOCK_WATER;
    return WorldCellBlockIsPlant(run->block) ? BLOCK_AIR : run->block;
}

static SurfaceLodNode Leaf(const SurfaceLodPatch *patch, SurfaceLodColumn column)
{
    SurfaceLodNode node = {.column=column, .cap=UINT32_MAX, .uniform=true};
    bool gap = false;
    for (unsigned i = column.first; i < column.first+column.count; i++) {
        const SurfaceLodRun *run = patch->runs+i;
        if (i > column.first && patch->runs[i-1].top != run->bottom) node.uniform = false;
        if (!SurfaceLodMaterial(run)) {
            gap = true;
            continue;
        }
        // A bridge, an isolated edit, or any tree retains its complete mesh.
        if (gap || run->root) node.uniform = false;
        node.cap = i;
    }
    if (node.cap == UINT32_MAX || node.cap+1 == column.first+column.count)
        node.uniform = false;
    return node;
}

static bool SameCap(const SurfaceLodRun *a, const SurfaceLodRun *b)
{
    return a->top == b->top && SurfaceLodMaterial(a) == SurfaceLodMaterial(b) &&
        a->water == b->water && (!a->water || a->bottom == b->bottom);
}

static SurfaceLodNode Parent(const SurfaceLodPatch *patch, const SurfaceLodNode *nw,
                             int stride)
{
    const SurfaceLodNode *children[] = {nw, nw+1, nw+stride, nw+stride+1};
    bool uniform = true;
    int best = 0, bestCost = INT32_MAX;
    // Pick the lowest total height/material disagreement, with a stable tie
    // break in face order. Keep this diagnostic approximation out of mixed coasts.
    for (int i = 0; i < 4; i++) {
        if (!children[i]->uniform) uniform = false;
        if (children[i]->cap == UINT32_MAX) continue;
        const SurfaceLodRun *a = patch->runs + children[i]->cap;
        int cost = 0;
        for (int j = 0; j < 4; j++) {
            if (children[j]->cap == UINT32_MAX) continue;
            const SurfaceLodRun *b = patch->runs + children[j]->cap;
            if (!SameCap(a,b)) uniform = false;
            cost += abs(a->top-b->top) + (SurfaceLodMaterial(a) != SurfaceLodMaterial(b));
        }
        if (cost < bestCost) {
            bestCost = cost;
            best = i;
        }
    }
    SurfaceLodNode result = *children[best];
    result.uniform = uniform;
    return result;
}

bool SurfaceLodBuildLevels(SurfaceLodPatch *patch)
{
    if (!patch || !patch->columns || patch->width <= 0 || patch->width % 8 ||
        patch->width > SURFACE_LOD_CAPTURE_MAX_WIDTH) return false;
    for (int level = 0; level < SURFACE_LOD_LEVELS; level++) {
        int width = patch->width >> level;
        if (patch->levels[level]) continue;
        SurfaceLodNode *nodes = calloc(width*width, sizeof(*nodes));
        if (!nodes) return false;
        patch->levels[level] = nodes;
        for (int z = 0; z < width; z++) {
            for (int x = 0; x < width; x++) {
                int i = z*width+x;
                nodes[i] = !level ? Leaf(patch, patch->columns[i]) :
                    Parent(patch, patch->levels[level-1] + 4*z*width + 2*x, 2*width);
            }
        }
    }
    return true;
}

// Remote columns use the same generator as the full snapshot. Keep a
// bounded occupancy mask and approximate interior rock by stone.
bool FarSampleCell(const TerrainCubeContext *terrain, SurfaceAddress address,
                   int step, FarCell *cell)
{
    if (!cell || step <= 0 || step > SURFACE_FACE_BLOCKS || (step & (step-1)) ||
        !SurfaceAddressIsValid(address)) return false;
    address = FarSampleAddress(address, step);
    TerrainCubeColumn column;
    if (!TerrainCubeSampleColumnAtStep(terrain, address, step, &column)) return false;
    const SurfaceTerrainSample *s = &column.terrain;
    int y = (int)lroundf(s->elevation);
    int water = (int)s->seaLevel;
    if (s->landform.hasWater) water = (int)fmaxf(water, floorf(s->landform.waterLevel));
    BlockType block;
    if (!TerrainCubeBlock(terrain, &column, y, &block)) return false;
    while (block == BLOCK_AIR || block == BLOCK_WATER) {
        if (block == BLOCK_WATER && water < y) water = y;
        if (!TerrainCubeBlock(terrain, &column, --y, &block)) return false;
    }
    if (water > y) {
        BlockType surface;
        if (!TerrainCubeBlock(terrain, &column, water, &surface)) return false;
        if (surface == BLOCK_ICE) { y = water; block = surface; }
    }
    *cell = (FarCell){.bed=y+1, .water=(water > y ? water : y)+1, .block=block};
    cell->layers = s->strata.layers;
    if (cell->layers.count && !TerrainLayersFit(&cell->layers,cell->bed,cell->water)) return false;
    if (y == lroundf(s->elevation)) {
        cell->iceDepth = s->strata.iceDepth;
        if (((s->strata.kind == PROVINCE_RIFT && y > 240) ||
             (s->strata.kind == PROVINCE_HEADLAND && s->continentalness > .516f)) &&
            !cell->iceDepth && !s->historicalDepth && s->landform.sedimentDepth <= 0)
            cell->cliffShift = TerrainCliffShift(s) + 1;
        if (cell->iceDepth > FAR_DEPTH || s->strata.kind == PROVINCE_VOLCANO ||
            s->strata.kind == PROVINCE_KARST ||
            (s->strata.kind == PROVINCE_RIFT && y > 240)) return true;
    }
    for (int d = 0; d < FAR_DEPTH && y-d-1 >= TERRAIN_CUBE_MIN_RADIAL; d++) {
        if (!TerrainCubeBlock(terrain, &column, y-d-1, &block)) return false;
        if (block == BLOCK_AIR) cell->air |= UINT32_C(1) << d;
        if (block == BLOCK_WATER) cell->flooded |= UINT32_C(1) << d;
    }
    return TerrainCubeCliffPassages(terrain,&column,step,&cell->layers);
}

BlockType FarMaterial(FarCell cell, int y)
{
    BlockType override;
    if (cell.layers.count && TerrainLayersBlock(&cell.layers,y,&override)) return override;
    if (y >= cell.water) return BLOCK_AIR;
    if (y >= cell.bed) return BLOCK_WATER;
    if (y == cell.bed-1) return cell.block;
    int depth = cell.bed-2-y;
    if (depth < FAR_DEPTH) {
        uint32_t bit = UINT32_C(1) << depth;
        if (cell.air & bit) return BLOCK_AIR;
        if (cell.flooded & bit) return BLOCK_WATER;
    }
    if (cell.cliffShift && y >= cell.bed-CLIFF_ROCK_DEPTH)
        return TerrainCliffRock(y,cell.cliffShift-1,NULL);
    return y >= cell.bed-cell.iceDepth ? BLOCK_PACKED_ICE : BLOCK_STONE;
}

// Return the next boundary while descending. Only the shallow masks
// need single-cell probes. Traverse the rest of a cliff in whole layers.
static int LayerBase(const FarCell *c, int y)
{
    int base = TERRAIN_CUBE_MIN_RADIAL;
    if (y >= c->water) base = c->water;
    else if (y >= c->bed) base = c->bed;
    else if (y == c->bed-1 || ((c->air || c->flooded) && y >= c->bed-1-FAR_DEPTH)) base = y;
    else if (y >= c->bed-c->iceDepth) base = c->bed-c->iceDepth;
    else if (c->cliffShift && y >= c->bed-CLIFF_ROCK_DEPTH) {
        TerrainCliffRock(y,c->cliffShift-1,&base);
        if (base < c->bed-CLIFF_ROCK_DEPTH) base = c->bed-CLIFF_ROCK_DEPTH;
    }
    for (int i=c->layers.count-1; i>=0; --i) {
        TerrainLayer s = c->layers.spans[i];
        if (y < s.low) continue;
        if (y >= s.high) return base > s.high ? base : s.high;
        return y >= s.waterEnd ? s.waterEnd : s.low;
    }
    return base;
}

int FarWalls(FarCell cell, FarCell neighbor, FarWall walls[FAR_MAX_WALLS])
{
    int count = 0;
    if (!(cell.air | cell.flooded | neighbor.air | neighbor.flooded | cell.iceDepth) &&
        !cell.layers.count && !neighbor.layers.count && !cell.cliffShift) {
        if (cell.bed > neighbor.bed) {
            // Match FarMaterial's single snow cap even when both cave masks are empty.
            int base = neighbor.bed;
            if (cell.block == BLOCK_SNOW && base < cell.bed - 1) {
                walls[count++] = (FarWall){base, cell.bed - 1, BLOCK_STONE};
                base = cell.bed - 1;
            }
            walls[count++] = (FarWall){base, cell.bed, cell.block};
        }
        int bottom = neighbor.water > cell.bed ? neighbor.water : cell.bed;
        if (cell.water > bottom) walls[count++] = (FarWall){bottom, cell.water, BLOCK_WATER};
        return count;
    }
    // Below the lowest neighbouring cavity and shallow mask every cell
    // is solid. A detached slab may start far above either waterline.
    int bottom = neighbor.bed;
    if (neighbor.air || neighbor.flooded) bottom -= 1 + FAR_DEPTH;
    if (neighbor.layers.cavities && bottom > neighbor.layers.spans[0].low)
        bottom = neighbor.layers.spans[0].low;
    if (bottom < TERRAIN_CUBE_MIN_RADIAL) bottom = TERRAIN_CUBE_MIN_RADIAL;
    int top = cell.layers.count > cell.layers.cavities
        ? cell.layers.spans[cell.layers.count-1].high : cell.water;
    for (int y = top-1; y >= bottom;) {
        int low = LayerBase(&cell,y), otherBase = LayerBase(&neighbor,y);
        if (low < otherBase) low = otherBase;
        if (low < bottom) low = bottom;
        BlockType own = FarMaterial(cell,y), other = FarMaterial(neighbor,y);
        // Shared ocean coverage already draws the surface over mask holes.
        // A bounded pool below the bed still owns its exposed shoreline.
        bool submerged = own == BLOCK_WATER && y >= cell.bed && y < neighbor.water;
        if (!submerged && own != BLOCK_AIR && (other == BLOCK_AIR ||
            (other == BLOCK_WATER && own != BLOCK_WATER))) {
            if (count && walls[count-1].block == own && walls[count-1].low == y+1)
                walls[count-1].low = low;
            else walls[count++] = (FarWall){low,y+1,own};
        }
        y = low - 1;
    }
    return count;
}
