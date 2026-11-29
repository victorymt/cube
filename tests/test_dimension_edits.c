/* A full edit table must still accept changes to existing coordinates, but
 * reject new coordinates before touching the resident chunk. Exercise both
 * dimension writers and verify their actual serialized records after rejection. */
#include "space/space_chunks.h"
#include "space/space_persistence.h"
#include "world/block_edit_types.h"
#include "world/world_cell.h"
#include "world/nether.h"

#include <assert.h>
#include <stdio.h>

bool IsValidBlockType(BlockType type) { return WorldCellBlockIsValid(type); }
int SpaceLocalToGlobalX(int x) { return x; }
int SpaceLocalToGlobalZ(int z) { return z; }
void WorldToChunkLocal(int x, int z, int *cx, int *cz, int *lx, int *lz)
{
    assert(x >= 0 && z >= 0);
    *cx = x / CHUNK_SIZE; *lx = x % CHUNK_SIZE;
    *cz = z / CHUNK_SIZE; *lz = z % CHUNK_SIZE;
}

static void CheckTable(bool space)
{
    uint32_t limit = space ? MAX_SPACE_EDITS : MAX_NETHER_EDITS;
    int y = space ? SPACE_LAYER_Y : NETHER_LAYER_Y;
    FILE *file = tmpfile();
    assert(file && fwrite(&limit, sizeof(limit), 1, file) == 1);
    for (uint32_t i = 0; i < limit; i++) {
        BlockEdit edit = { (int)i, y, 0, BLOCK_STONE };
        assert(fwrite(&edit, sizeof(edit), 1, file) == 1);
    }
    rewind(file);
    assert(space ? SpaceLoadEdits(file, y) : NetherLoadEdits(file));
    fclose(file);
    bool (*writeBlock)(int, int, int, BlockType) = space ? SpaceSetBlock : NetherSetBlock;
    /* Install a resident chunk without invoking either graphical renderer. */
    if (space) ((SpaceChunk *)SpaceChunksView())[0].loaded = true;
    else ((NetherChunk *)NetherChunksView())[0].loaded = true;
    assert(!writeBlock(0, y, 1, BLOCK_BRICK));
    assert((space ? SpaceBlockAt : NetherBlockAt)(0, y, 1) == BLOCK_AIR);
    assert(writeBlock(0, y, 0, BLOCK_GLASS));
    assert((space ? SpaceBlockAt : NetherBlockAt)(0, y, 0) == BLOCK_GLASS);
    file = tmpfile();
    assert(file && (space ? SpaceSaveEdits(file) : NetherSaveEdits(file)));
    rewind(file);
    uint32_t saved;
    BlockEdit first;
    assert(fread(&saved, sizeof(saved), 1, file) == 1 && saved == limit);
    assert(fread(&first, sizeof(first), 1, file) == 1 && first.type == BLOCK_GLASS);
    fclose(file);
}

int main(void)
{
    CheckTable(true);
    CheckTable(false);
    return 0;
}
