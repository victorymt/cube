#include "world/home_windmill.h"
#include "world/terrain.h"
#include "world/world_cell.h"
#include <stdlib.h>

/* Independent of streaming order and slot assignment. */
bool HomeWindmillCandidate(const Chunk *chunk, uint32_t seed, uint32_t *hash)
{
    SurfaceCubeChunkKey k = chunk->cubeKey;
    if (!chunk->cubeGrid || k.bodyId) return false;
    /* At a face corner the projected footprint can outgrow its owner.
     * Only use patches whose smaller tangent scale fits the full wheel. */
    float s = (k.u+.5f)*2/SURFACE_FACE_CHUNKS-1;
    float t = (k.v+.5f)*2/SURFACE_FACE_CHUNKS-1;
    if (s*s+t*t > .30f) return false;
    uint32_t h = seed ^ (k.face*0x85ebca6bu) ^ (k.u*0x9e3779b9u) ^ (k.v*0x27d4eb2du);
    h = (h ^ (h >> 16))*0x7feb352du;
    *hash = h ^ (h >> 15);
    return *hash%3 == 0;
}

static bool Ground(BlockType b)
{
    return b == BLOCK_GRASS || b == BLOCK_LOAM || b == BLOCK_CHERNOZEM ||
           b == BLOCK_PODZOL || b == BLOCK_HUMUS || b == BLOCK_STONE ||
           b == BLOCK_GRANITE || b == BLOCK_SHALE || b == BLOCK_LIMESTONE ||
           b == BLOCK_BASALT || b == BLOCK_GRAVEL;
}

/* Inspect the live column including edits. Keep the foundation and swept
 * volume inside the owner so neighbour load order cannot select a site. */
int HomeWindmillSite(const Chunk *chunk, SurfaceAddress *address)
{
    int c = CHUNK_SIZE/2;
    int top = 0;
    for (int i = chunk->sectionCount-1; i >= 0 && !top; i--) {
        const ChunkSection *s = chunk->sections[i];
        for (int j = SURFACE_SECTION_HEIGHT-1; j >= 0; j--) {
            BlockType b = s->blocks[c][j][c];
            if (WorldCellCanContainWater(b)) continue;
            if (!Ground(b)) return 0;
            top = s->sectionY*SURFACE_SECTION_HEIGHT+j+1;
            break;
        }
    }
    if (top <= HOME_SEA_LEVEL+1 || top > HOME_SEA_LEVEL+65) return 0;
    /* Look for a shelf above a drop. Prefer the more exposed direction.
     * The tower needs solid support, the sail disc only needs clear air. */
    int drop[2] = {0};
    bool supported[5][5] = {0};
    bool clear[2] = {true, true};
    for (int i = 0; i < chunk->sectionCount; i++) {
        const ChunkSection *s = chunk->sections[i];
        int start = s->sectionY*SURFACE_SECTION_HEIGHT;
        if (start >= top+16 || start+SURFACE_SECTION_HEIGHT <= top-6) continue;
        for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) {
            int d = (x-c)*(x-c)+(z-c)*(z-c);
            int side = z > c;
            for (int j = 0; j < SURFACE_SECTION_HEIGHT; j++) {
                int dy = start+j-top;
                if (dy < -6 || dy >= 16) continue;
                BlockType b = s->blocks[x][j][z];
                int index = (x*SURFACE_SECTION_HEIGHT+j)*CHUNK_SIZE+z;
                bool open = WorldCellCanContainWater(b) && !(s->waterVolumes && s->waterVolumes[index]);
                if (dy < 0) {
                    if (dy >= -2 && abs(x-c) <= 2 && abs(z-c) <= 2 && Ground(b))
                        supported[x-c+2][z-c+2] = true;
                    if (x == c && abs(z-c) == 7 && open) drop[side]++;
                    continue;
                }
                if (open) continue;
                if (d <= 10) return 0;
                if (abs(z-c) <= 4 && abs(z-c) >= 1 && dy >= 1) clear[side] = false;
            }
        }
    }

    for (int x = 0; x < 5; x++) for (int z = 0; z < 5; z++)
        if (!supported[x][z]) return 0;
    if (!clear[0]) drop[0] = 0;
    if (!clear[1]) drop[1] = 0;
    if (drop[0] < 4 && drop[1] < 4) return 0;
    SurfaceCubeChunkKey k = chunk->cubeKey;
    *address = (SurfaceAddress){0,k.face,k.u*CHUNK_SIZE+c,k.v*CHUNK_SIZE+c,top};
    return drop[0] > drop[1] ? 1 : -1;
}
