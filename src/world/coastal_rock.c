#include "world/coastal_rock.h"
#include "world/home_landmark.h"
#include "world/terrain.h"

bool CoastalRockCandidate(const Chunk *chunk, uint32_t seed, uint32_t *hash)
{
    // Disjoint from the mill's one-in-three selection.
    return HomeLandmarkHash(chunk, seed, hash) && *hash % 3 != 0;
}

static bool Rock(BlockType b)
{
    return b == BLOCK_STONE || b == BLOCK_SHALE || b == BLOCK_SLATE ||
           b == BLOCK_BASALT || b == BLOCK_LIMESTONE || b == BLOCK_GRANITE ||
           b == BLOCK_GNEISS || b == BLOCK_GRAVEL || b == BLOCK_SANDSTONE;
}

static bool Wet(const ChunkSection *s, int x, int y, int z)
{
    int i = (x*SURFACE_SECTION_HEIGHT+y)*CHUNK_SIZE+z;
    return s->blocks[x][y][z] == BLOCK_WATER || (s->waterVolumes && s->waterVolumes[i]);
}

static bool Shelf(const ChunkSection *s, int x, int y, int z)
{
    for (int i = x-1; i <= x+1; ++i) for (int j = z-1; j <= z+1; ++j) {
        BlockType b = s->blocks[i][y][j];
        if (!Rock(b) && b != BLOCK_SAND) return false;
        for (int k = y+1; k <= y+3; ++k)
            if (s->blocks[i][k][j] != BLOCK_AIR || Wet(s,i,k,j)) return false;
    }
    return true;
}

bool CoastalRockFind(const Chunk *chunk, const ChunkSection *s, uint32_t hash,
                     CoastalRockSite *site)
{
    // The beach, footing and headroom all fit in the sea-level section.
    const int sea = HOME_SEA_LEVEL % SURFACE_SECTION_HEIGHT;
    if (!s || s->sectionY != HOME_SEA_LEVEL / SURFACE_SECTION_HEIGHT) return false;
    for (int i = 0; i < 4; ++i) {
        int side = (i + (hash >> 8)) & 3;
        int du = (side == 0) - (side == 1), dv = (side == 2) - (side == 3);
        // Sweep parallel to the shore, then inland. Require actual water in
        // the same column and an open sight line through the crack.
        for (int line = 0; line < CHUNK_SIZE-4; line++) {
            int across = 2 + (line + (hash >> 12)) % (CHUNK_SIZE-4);
            int coast = -1;
            for (int d = 0; d < CHUNK_SIZE-2; d++) {
                int along = du+dv > 0 ? CHUNK_SIZE-1-d : d;
                int x = du ? along : across, z = du ? across : along;
                if (Wet(s,x,sea,z)) { coast = d; continue; }
                if (d < 2 || coast < 0 || d-coast > 6 || d-coast < 2) continue;
                int y = SURFACE_SECTION_HEIGHT-1;
                while (y > sea && s->blocks[x][y][z] == BLOCK_AIR) --y;
                if (y > sea+8 || y+3 >= SURFACE_SECTION_HEIGHT ||
                    !Rock(s->blocks[x][y][z]) || !Shelf(s,x,y,z)) continue;
                bool clear = true;
                for (int j = 2; j <= d-coast; j++) {
                    int u = x+j*du, v = z+j*dv;
                    if (s->blocks[u][y+2][v] != BLOCK_AIR || Wet(s,u,y+2,v)) clear = false;
                }
                if (!clear) continue;
                SurfaceCubeChunkKey key = chunk->cubeKey;
                site->base = (SurfaceAddress){0, key.face, key.u*CHUNK_SIZE+x, key.v*CHUNK_SIZE+z,
                                             HOME_SEA_LEVEL-sea+y+1};
                site->alongU = du != 0;
                return true;
            }
        }
    }
    return false;
}
