#include "world/world_cube.h"
#include "world/chunks_internal.h"
#include "world/terrain_cube.h"

typedef struct CubeEdit {
    WorldBlockAddress address;
    WorldCell cell;
    unsigned nextInChunk;
    uint64_t revision;
} CubeEdit;

static CubeEdit *edits;
static unsigned *cellIndex, *chunkIndex;
static unsigned count, capacity;
static uint64_t editSequence;
#ifdef CHUNKS_TESTING
static bool failNextReserve;
void WorldCubeTestFailNextReserve(void) { failNextReserve = true; }
#endif

static bool ValidAddress(WorldBlockAddress address)
{
    return WorldBlockAddressIsValid(address) &&
        ((address.dimension == WORLD_DIMENSION_HOME && address.at.surface.bodyId == 0) ||
         (address.dimension == WORLD_DIMENSION_PLANET && address.at.surface.bodyId != 0)) &&
        address.at.surface.radial >= TERRAIN_CUBE_MIN_RADIAL &&
        address.at.surface.radial < SURFACE_MAX_Y_EXCLUSIVE;
}

static SurfaceCubeChunkKey Key(WorldBlockAddress address)
{
    SurfaceAddress cell = address.at.surface;
    return (SurfaceCubeChunkKey){cell.bodyId, cell.face,
        cell.u / CHUNK_SIZE, cell.v / CHUNK_SIZE};
}

static unsigned CellSlot(WorldBlockAddress address, unsigned *index,
                          CubeEdit *entries, unsigned size)
{
    unsigned slot = WorldBlockAddressHash(address) & (size - 1);
    while (index[slot] && !WorldBlockAddressEqual(entries[index[slot] - 1].address, address))
        slot = (slot + 1) & (size - 1);
    return slot;
}

static unsigned ChunkSlot(SurfaceCubeChunkKey key, unsigned *index,
                           CubeEdit *entries, unsigned size)
{
    unsigned slot = SurfaceCubeChunkKeyHash(key) & (size - 1);
    while (index[slot] && !SurfaceCubeChunkKeyEqual(Key(entries[index[slot] - 1].address), key))
        slot = (slot + 1) & (size - 1);
    return slot;
}

static bool Reserve(void)
{
    if (count < capacity) return true;
    if (capacity == WORLD_CUBE_MAX_EDITS) return false;
#ifdef CHUNKS_TESTING
    if (failNextReserve) { failNextReserve = false; return false; }
#endif
    unsigned next = capacity ? capacity * 2 : 64;
    CubeEdit *nextEdits = malloc(next * sizeof(*nextEdits));
    unsigned *cells = calloc(next * 2, sizeof(*cells));
    unsigned *chunksByKey = calloc(next * 2, sizeof(*chunksByKey));
    if (!nextEdits || !cells || !chunksByKey) {
        free(nextEdits); free(cells); free(chunksByKey);
        return false;
    }
    if (count) memcpy(nextEdits, edits, count * sizeof(*edits));
    for (unsigned i = 0; i < count; i++) {
        cells[CellSlot(nextEdits[i].address, cells, nextEdits, next * 2)] = i + 1;
        unsigned slot = ChunkSlot(Key(nextEdits[i].address), chunksByKey, nextEdits, next * 2);
        nextEdits[i].nextInChunk = chunksByKey[slot];
        chunksByKey[slot] = i + 1;
    }
    free(edits); free(cellIndex); free(chunkIndex);
    edits = nextEdits; cellIndex = cells; chunkIndex = chunksByKey; capacity = next;
    return true;
}

static unsigned Head(SurfaceCubeChunkKey key)
{
    return capacity ? chunkIndex[ChunkSlot(key, chunkIndex, edits, capacity * 2)] : 0;
}

bool WorldCubeGetEditCell(WorldBlockAddress address, WorldCell *outCell)
{
    if (!outCell || !ValidAddress(address) || !capacity) return false;
    unsigned index = cellIndex[CellSlot(address, cellIndex, edits, capacity * 2)];
    if (!index) return false;
    *outCell = edits[index - 1].cell;
    return true;
}

bool WorldCubeGetEdit(WorldBlockAddress address, BlockType *outType)
{
    WorldCell cell;
    if (!outType || !WorldCubeGetEditCell(address, &cell)) return false;
    *outType = cell.block;
    return true;
}

bool WorldCubeCellAt(WorldBlockAddress address, WorldCell *outCell)
{
    if (!outCell || !ValidAddress(address)) return false;
    Chunk *chunk = FindCubeChunk(Key(address));
    int y = address.at.surface.radial;
    int sectionY = SurfaceSectionYFromBlockY(y);
    bool resident = chunk &&
        chunk->cubeWorldGeneration == WorldCurrentGeneration() &&
        (ChunkGetSectionConst(chunk, sectionY) ||
         ChunkTerrainSectionIsResolved(chunk, sectionY));
    WorldCell edited;
    if (WorldCubeGetEditCell(address, &edited)) {
        /* Fluid volume may change without replacing the block edit. */
        if (resident) {
            WorldCell runtime;
            if (ChunkTryGetLocalCell(chunk, address.at.surface.u % CHUNK_SIZE,
                                     y, address.at.surface.v % CHUNK_SIZE,
                                     &runtime)) {
                edited.waterVolume = runtime.waterVolume;
            }
        }
        *outCell = edited;
        return true;
    }
    if (!resident) {
        if (!ChunkAboveCubeShell(chunk, sectionY) ||
            chunk->cubeWorldGeneration != WorldCurrentGeneration()) return false;
        *outCell = (WorldCell){ BLOCK_AIR, 0u };
        return true;
    }
    if (ChunkTryGetLocalCell(chunk, address.at.surface.u % CHUNK_SIZE, y,
                             address.at.surface.v % CHUNK_SIZE, outCell)) {
        return true;
    }
    if (!ChunkTerrainSectionIsResolved(chunk, sectionY)) return false;
    *outCell = (WorldCell){ BLOCK_AIR, 0u };
    return true;
}

bool WorldCubeBlockAt(WorldBlockAddress address, BlockType *outType)
{
    WorldCell cell;
    if (!outType || !WorldCubeCellAt(address, &cell)) return false;
    *outType = cell.block;
    return true;
}

bool WorldCubeSetCell(WorldBlockAddress address, WorldCell cell)
{
    if (cell.block == BLOCK_WATER) cell = WorldCellFromLegacyBlock(BLOCK_WATER);
    if (!ValidAddress(address) || !WorldCellIsValid(cell)) return false;
    unsigned slot = capacity ? CellSlot(address, cellIndex, edits, capacity * 2) : 0;
    bool exists = capacity && cellIndex[slot];
    if (!exists && !Reserve()) return false;
    slot = CellSlot(address, cellIndex, edits, capacity * 2);
    Chunk *chunk = FindCubeChunk(Key(address));
    int sectionY = SurfaceSectionYFromBlockY(address.at.surface.radial);
    bool resident = chunk && chunk->cubeWorldGeneration == WorldCurrentGeneration() &&
        (ChunkTerrainSectionIsResolved(chunk, sectionY) || ChunkGetSectionConst(chunk, sectionY));
    if (resident && !ChunkSetLocalCell(chunk, address.at.surface.u % CHUNK_SIZE,
        address.at.surface.radial, address.at.surface.v % CHUNK_SIZE, cell)) return false;
    if (cellIndex[slot]) edits[cellIndex[slot] - 1].cell = cell;
    else {
        unsigned bucket = ChunkSlot(Key(address), chunkIndex, edits, capacity * 2);
        edits[count] = (CubeEdit){address, cell, chunkIndex[bucket], 0};
        cellIndex[slot] = chunkIndex[bucket] = ++count;
    }
    edits[cellIndex[slot] - 1].revision = ++editSequence;
    if (resident) MarkGeneratedSectionAndNeighborsDirty(chunk, sectionY);
    return true;
}

bool WorldCubeSetBlock(WorldBlockAddress address, BlockType type)
{
    if (!IsValidBlockType(type)) return false;
    WorldCell cell = type == BLOCK_WATER
        ? WorldCellFromLegacyBlock(BLOCK_WATER)
        : (WorldCell){type, 0u};
    return WorldCubeSetCell(address, cell);
}

bool WorldCubeApplySectionEdits(Chunk *chunk, int sectionY)
{
    if (!chunk || !chunk->cubeGrid || !SurfaceCubeChunkKeyIsValid(chunk->cubeKey) ||
        sectionY < SURFACE_SECTION_MIN_Y || sectionY >= SURFACE_SECTION_MAX_Y_EXCLUSIVE)
        return false;
    for (unsigned at = Head(chunk->cubeKey); at; at = edits[at - 1].nextInChunk) {
        const CubeEdit *edit = &edits[at - 1];
        SurfaceAddress cell = edit->address.at.surface;
        if (SurfaceSectionYFromBlockY(cell.radial) == sectionY &&
            !ChunkSetLocalCell(chunk, cell.u % CHUNK_SIZE, cell.radial,
                               cell.v % CHUNK_SIZE, edit->cell)) return false;
    }
    return true;
}

bool WorldCubeBlockAtPoint(uint32_t bodyId, SurfaceVector point,
                            BlockType *outType)
{
    if (!outType || !SurfaceVectorIsFinite(point)) return false;
    SurfaceAddress cell;
    if (!SurfaceCellFromPoint(bodyId, point, &cell)) return false;
    WorldBlockAddress address;
    address.dimension = bodyId == 0 ? WORLD_DIMENSION_HOME
                                    : WORLD_DIMENSION_PLANET;
    address.at.surface = cell;
    return WorldCubeBlockAt(address, outType);
}

bool WorldCubeApplyEdits(Chunk *staging)
{
    if (!staging || !staging->cubeGrid || staging->loaded) return false;
    for (unsigned at = Head(staging->cubeKey); at; at = edits[at - 1].nextInChunk) {
        const CubeEdit *edit = &edits[at - 1];
        SurfaceAddress cell = edit->address.at.surface;
        int sectionY = SurfaceSectionYFromBlockY(cell.radial);
        if (!ChunkTerrainSectionIsResolved(staging, sectionY) &&
            !ChunkGetSectionConst(staging, sectionY)) continue;
        if (!ChunkSetLocalCell(staging, cell.u % CHUNK_SIZE, cell.radial,
                               cell.v % CHUNK_SIZE, edit->cell)) return false;
    }
    return true;
}

uint64_t WorldCubeColumnRevision(SurfaceCubeChunkKey key)
{
    uint64_t revision = 0;
    for (unsigned at = Head(key); at; at = edits[at - 1].nextInChunk) {
        if (edits[at - 1].revision > revision) revision = edits[at - 1].revision;
    }
    return revision;
}

unsigned WorldCubeEditCount(void) { return count; }

bool WorldCubeCellEditAt(unsigned index, WorldBlockAddress *outAddress,
                         WorldCell *outCell)
{
    if (index >= count || !outAddress || !outCell) return false;
    *outAddress = edits[index].address;
    *outCell = edits[index].cell;
    return true;
}

bool WorldCubeEditAt(unsigned index, WorldBlockAddress *outAddress, BlockType *outType)
{
    WorldCell cell;
    if (!outType || !WorldCubeCellEditAt(index, outAddress, &cell)) return false;
    *outType = cell.block;
    return true;
}

void WorldCubeClearEdits(void)
{
    free(edits); free(cellIndex); free(chunkIndex);
    edits = NULL; cellIndex = chunkIndex = NULL; count = capacity = 0;
#ifdef CHUNKS_TESTING
    failNextReserve = false;
#endif
}
