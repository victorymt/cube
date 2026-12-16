/* Read-only adapters for the engine's cube geometry and V32 codecs. */
#include "world/cube_address_save.h"
#include "world/save_format.h"
#include "world/surface_cube.h"
#include "world/surface_pose.h"
#include "world/terrain_generation.h"
#include "world/terrain_types.h"

#include <math.h>
#include <stdlib.h>

static int error(const char *message)
{
    fprintf(stderr, "%s\n", message);
    return 2;
}

static int coord(SurfaceAddress cell)
{
    const char *edges[] = {"u-", "u+", "v-", "v+"};
    SurfaceCubeChunkKey key;
    WorldBlockAddress address = {.dimension = WORLD_DIMENSION_HOME, .at.surface = cell};
    if (!WorldBlockAddressIsValid(address) || !SurfaceCubeChunkAt(cell, &key))
        return error("invalid surface address");
    const int size = SURFACE_FACE_BLOCKS / SURFACE_FACE_CHUNKS;
    Vector3 d = SurfaceAddressDirection(cell);
    printf("body=%u face=%d u=%d v=%d radial=%d\n", cell.bodyId, cell.face, cell.u, cell.v, cell.radial);
    printf("chunk=%d,%d local=%d,%d\ndirection=%.9g,%.9g,%.9g\n",
           key.u, key.v, cell.u % size, cell.v % size, d.x, d.y, d.z);
    for (int i = 0; i < 4; ++i) {
        SurfaceAddress next;
        SurfaceCubeEdge back;
        if (!SurfaceCubeCellNeighbor(cell, i, &next, &back)) return error("invalid neighbor");
        printf("%s face=%d u=%d v=%d return=%s\n", edges[i], next.face, next.u, next.v, edges[back]);
    }
    return 0;
}

/* The player wire layout follows GameLoadPlayerState. Stop before InventoryLoad,
 * which mutates game state. stdin is an open, seekable save file. */
static int inspect(void)
{
    WorldSurfaceTopologyPolicy policy;
    const char *message = WorldSaveReadHeader(stdin, &policy);
    if (message) return error(message);
    uint32_t data[4];
    float local[9];
    uint8_t present;
    if (fread(data, sizeof(data), 1, stdin) != 1 || data[0] < TERRAIN_GENERATION_MIN ||
        data[0] > TERRAIN_GENERATION_CURRENT || data[1] > WORLD_DIMENSION_NETHER ||
        data[3] > TERRAIN_FLAT || fread(local, sizeof(local), 1, stdin) != 1 ||
        fread(&present, 1, 1, stdin) != 1 || present > 1 || (local[8] != 0 && local[8] != 1))
        return error("invalid V32 core or player data");
    for (int i = 0; i < 8; i++) if (!isfinite(local[i])) return error("invalid player data");
    printf("format=V32\nhome=%s/v%u\nplanets=%s/v%u\n", SurfaceTopologyName(policy.home),
           policy.home.version, SurfaceTopologyName(policy.planets), policy.planets.version);
    printf("generation=%u\ndimension=%u\nseed=%u\nterrain=%u\n", data[0], data[1], data[2], data[3]);
    printf("player.position=%.9g,%.9g,%.9g\nplayer.velocity=%.9g,%.9g,%.9g\n"
           "player.yaw=%.9g\nplayer.pitch=%.9g\nplayer.floating=%.0f\n",
           local[0], local[1], local[2], local[3], local[4], local[5], local[6], local[7], local[8]);
    if (present) {
        uint32_t body;
        double p[10];
        if (fread(&body, sizeof(body), 1, stdin) != 1 || fread(p, sizeof(p), 1, stdin) != 1)
            return error("truncated surface pose");
        SurfacePose pose = {body, {p[0],p[1],p[2]}, {p[3],p[4],p[5]}, {p[6],p[7],p[8]}, p[9]};
        if (!SurfacePoseIsValid(&pose)) return error("invalid surface pose");
        printf("pose.body=%u\npose.position=%.17g,%.17g,%.17g\npose.velocity=%.17g,%.17g,%.17g\n"
               "pose.heading=%.17g,%.17g,%.17g\npose.pitch=%.17g\n",
               body,p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],p[8],p[9]);
    }
    CubeAddressBlock edits;
    if (!CubeAddressSaveRead(stdin, &edits)) return error("invalid CUBADDR2 edits");
    printf("edits=%u\nprefix.bytes=%ld\n", edits.count, ftell(stdin));
    for (uint32_t i = 0; i < edits.count; ++i) {
        WorldBlockAddress a = edits.addresses[i];
        printf("edit.%d,", a.dimension);
        if (a.dimension == WORLD_DIMENSION_HOME || a.dimension == WORLD_DIMENSION_PLANET) {
            SurfaceAddress s = a.at.surface;
            printf("%u,%d,%d,%d,%d", s.bodyId, s.face, s.u, s.v, s.radial);
        } else {
            printf("%d,%d,%d", a.at.cartesian.x, a.at.cartesian.y, a.at.cartesian.z);
        }
        printf("=%d,%u\n", edits.cells[i].block, edits.cells[i].waterVolume);
    }
    CubeAddressBlockRelease(&edits);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) return inspect();
    if (argc != 6) return 2;
    /* The CLI supplies range-checked decimal integers. */
    return coord((SurfaceAddress){strtoul(argv[1], NULL, 10), atoi(argv[2]),
                                  atoi(argv[3]), atoi(argv[4]), atoi(argv[5])});
}
