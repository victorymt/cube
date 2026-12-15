#include "world/chunks_internal.h"

typedef struct ChunkLodColumn {
    float height;
    BlockType type;
    bool valid;
} ChunkLodColumn;

static int ChunkLodStep(ChunkLodLevel lod)
{
    if (lod == CHUNK_LOD_HALF) return 2;
    if (lod == CHUNK_LOD_QUARTER) return 4;
    return 0;
}

static bool ChunkLodBlockAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int lx, int y, int lz,
    BlockType *outBlock)
{
    if (!outBlock) return false;
    if (lx >= 0 && lx < CHUNK_SIZE && y >= 0 &&
        y < SURFACE_SECTION_HEIGHT && lz >= 0 && lz < CHUNK_SIZE) {
        *outBlock = (BlockType)blocks[lx][y][lz];
        return true;
    }
    unsigned char ignoredVolume = 0u;
    return boundary && SurfaceBoundaryCellAt(
        boundary, lx, y, lz, outBlock, &ignoredVolume);
}

static ChunkLodColumn ChunkLodColumnAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int lx, int lz)
{
    for (int y = SURFACE_SECTION_HEIGHT - 1; y >= 0; y--) {
        BlockType type = BLOCK_AIR;
        if (ChunkLodBlockAt(blocks, boundary, lx, y, lz, &type) &&
            BlockUsesGreedyCubeMesh(type)) {
            return (ChunkLodColumn){
                .height = (float)y + 1.0f,
                .type = type,
                .valid = true
            };
        }
    }
    return (ChunkLodColumn){ 0 };
}

static bool ChunkLodWaterAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int lx, int y, int lz,
    BlockType *outBlock, unsigned char *outVolume)
{
    if (!outBlock || !outVolume) return false;
    if (lx >= 0 && lx < CHUNK_SIZE && y >= 0 &&
        y < SURFACE_SECTION_HEIGHT && lz >= 0 && lz < CHUNK_SIZE) {
        *outBlock = (BlockType)blocks[lx][y][lz];
        *outVolume = waterVolumes
            ? waterVolumes[lx][y][lz]
            : (*outBlock == BLOCK_WATER
                   ? (unsigned char)WATER_VOLUME_CAPACITY : 0u);
        return true;
    }
    return boundary && SurfaceBoundaryCellAt(
        boundary, lx, y, lz, outBlock, outVolume);
}

static ChunkLodColumn ChunkLodWaterColumnAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int lx, int lz)
{
    BlockType above = BLOCK_AIR;
    unsigned char aboveVolume = 0u;
    if (ChunkLodWaterAt(blocks, waterVolumes, boundary, lx,
                        SURFACE_SECTION_HEIGHT, lz,
                        &above, &aboveVolume) &&
        aboveVolume > 0u) {
        return (ChunkLodColumn){ 0 };
    }
    for (int y = SURFACE_SECTION_HEIGHT - 1; y >= 0; y--) {
        BlockType type = BLOCK_AIR;
        unsigned char volume = 0u;
        if (ChunkLodWaterAt(blocks, waterVolumes, boundary, lx, y, lz,
                            &type, &volume) &&
            volume > 0u) {
            return (ChunkLodColumn){
                .height = (float)y +
                    (float)volume / (float)WATER_VOLUME_CAPACITY,
                .type = BLOCK_WATER,
                .valid = true
            };
        }
    }
    return (ChunkLodColumn){ 0 };
}

static ChunkLodColumn ChunkLodWaterVertexAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int vx, int vz)
{
    ChunkLodColumn result = { 0 };
    float heightSum = 0.0f;
    int count = 0;
    for (int dz = -1; dz <= 0; dz++) {
        for (int dx = -1; dx <= 0; dx++) {
            ChunkLodColumn sample = ChunkLodWaterColumnAt(
                blocks, waterVolumes, boundary, vx + dx, vz + dz);
            if (!sample.valid) continue;
            heightSum += sample.height;
            result = sample;
            count++;
        }
    }
    if (count > 0) result.height = heightSum / (float)count;
    return result;
}

static ChunkLodColumn ChunkLodWaterCellAt(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const SurfaceBoundarySnapshot *boundary, int x, int z, int step)
{
    ChunkLodColumn result = { 0 };
    for (int dz = 0; dz < step; dz++) {
        for (int dx = 0; dx < step; dx++) {
            ChunkLodColumn sample = ChunkLodWaterColumnAt(
                blocks, waterVolumes, boundary, x + dx, z + dz);
            if (sample.valid &&
                (!result.valid || sample.height > result.height)) {
                result = sample;
            }
        }
    }
    return result;
}

static Vector3 ChunkLodTopNormal(const Vector3 corners[6])
{
    Vector3 first = Vector3CrossProduct(
        Vector3Subtract(corners[1], corners[0]),
        Vector3Subtract(corners[2], corners[0]));
    Vector3 second = Vector3CrossProduct(
        Vector3Subtract(corners[4], corners[3]),
        Vector3Subtract(corners[5], corners[3]));
    Vector3 normal = Vector3Add(first, second);
    if (Vector3LengthSqr(normal) < 0.000001f) {
        return (Vector3){ 0.0f, 1.0f, 0.0f };
    }
    return Vector3Normalize(normal);
}

static void ChunkLodEmitFace(ChunkMeshEmitter *emitter, Vector3 corners[6],
                             Vector3 normal, BlockType type, int face,
                             float textureWidth, float textureHeight)
{
    Vector2 uvs[6] = { 0 };
    float ao[6] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    AtlasRepeatedUVs(TextureForBlockFace(type, face), textureWidth,
                     textureHeight, uvs);
    AddMeshFaceLighting(emitter, corners, normal, uvs, WHITE, ao, 0.0f);
}

static void ChunkLodEmitTop(ChunkMeshEmitter *emitter, int worldX, int worldZ,
                            int step, const ChunkLodColumn vertices[4],
                            BlockType type)
{
    float x0 = (float)worldX;
    float z0 = (float)worldZ;
    float x1 = x0 + (float)step;
    float z1 = z0 + (float)step;
    Vector3 corners[6] = {
        { x0, vertices[2].height, z1 },
        { x1, vertices[3].height, z1 },
        { x1, vertices[1].height, z0 },
        { x0, vertices[2].height, z1 },
        { x1, vertices[1].height, z0 },
        { x0, vertices[0].height, z0 }
    };
    ChunkLodEmitFace(emitter, corners, ChunkLodTopNormal(corners), type, 2,
                     (float)step, (float)step);
}

static void EmitLodRectangle(ChunkMeshEmitter *emitter, int face, int x, int y,
                             int z, int width, int height, BlockType type)
{
    Vector3 corners[6], normal;
    GreedyFaceGeometry(face, x, y, z, width, height, corners, &normal);
    ChunkLodEmitFace(emitter, corners, normal, type, face, width, height);
}

bool BuildChunkLodHeightfieldMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh)
{
    if (!blocks || !outMesh) return false;
    int step = ChunkLodStep(lod);
    if (step == 0 || CHUNK_SIZE % step != 0) return false;

    // Only limit the span of a face for curvature. Anchoring rectangles
    // to a fixed lattice needlessly splits flat runs at every grid line.
    const int span = step * 2;

    // Keep one height per actual column, including the transported halo.
    // A solid ceiling hides a top but can still leave a cliff face exposed.
    ChunkLodColumn columns[CHUNK_SIZE + 2][CHUNK_SIZE + 2];
    bool covered[CHUNK_SIZE][CHUNK_SIZE] = { 0 };
    for (int x = -1; x <= CHUNK_SIZE; x++) {
        for (int z = -1; z <= CHUNK_SIZE; z++) {
            ChunkLodColumn c = ChunkLodColumnAt(blocks, boundary, x, z);
            if (x < 0 || x >= CHUNK_SIZE || z < 0 || z >= CHUNK_SIZE) {
                // An unresolved halo is not an air shaft. Its arrival
                // dirties the border, just as it does for exact meshes.
                BlockType edge;
                if (!ChunkLodBlockAt(blocks, boundary, x, 0, z, &edge))
                    c.height = SURFACE_SECTION_HEIGHT;
                columns[x+1][z+1] = c;
                continue;
            }
            columns[x+1][z+1] = c;
            BlockType above;
            covered[x][z] = !c.valid || (c.height == SURFACE_SECTION_HEIGHT &&
                ChunkLodBlockAt(blocks, boundary, x, SURFACE_SECTION_HEIGHT, z, &above) &&
                BlockUsesGreedyCubeMesh(above));
        }
    }

    ChunkMeshEmitter emitter = { .mesh = outMesh, .dynamicCapacity = true };
    for (int z = 0; z < CHUNK_SIZE && !emitter.failed; z++) {
        for (int x = 0; x < CHUNK_SIZE && !emitter.failed; x++) {
            ChunkLodColumn c = columns[x+1][z+1];
            if (!c.valid) continue;
            int wx = chunkX * CHUNK_SIZE + x, wz = chunkZ * CHUNK_SIZE + z;
            // Split at every step or change of material, even a one-cell outcrop.
            if (!covered[x][z]) {
                int width = CHUNK_SIZE - x, length = 0;
                if (width > span) width = span;
                for (int dz = 0; dz < span && z + dz < CHUNK_SIZE; dz++) {
                    int dx = 0;
                    for (; dx < width; dx++) {
                        ChunkLodColumn next = columns[x+dx+1][z+dz+1];
                        if (covered[x+dx][z+dz] || next.type != c.type ||
                            next.height != c.height) break;
                    }
                    if (dz == 0) width = dx;
                    if (dx < width) break;
                    length++;
                }
                for (int dx = 0; dx < width; dx++)
                    for (int dz = 0; dz < length; dz++) covered[x+dx][z+dz] = true;
                EmitLodRectangle(&emitter, 2, wx, (int)c.height-1, wz, width, length, c.type);
            }
        }
    }
    // Merge consecutive wall strips only when the drop and every exposed
    // stratum match. Hidden material behind a neighbour is immaterial.
    static const int sides[][3] = { {1,0,0}, {-1,0,1}, {0,1,4}, {0,-1,5} };
    for (int i = 0; i < 4 && !emitter.failed; i++) {
        int dx = sides[i][0], dz = sides[i][1];
        for (int slice = 0; slice < CHUNK_SIZE; slice++) {
            for (int u = 0; u < CHUNK_SIZE; u++) {
                int x = dx ? slice : u, z = dx ? u : slice;
                int top = (int)columns[x+1][z+1].height;
                int low = (int)columns[x+dx+1][z+dz+1].height;
                if (low >= top) continue;
                int width = 1;
                for (; width < span && u + width < CHUNK_SIZE; width++) {
                    int nx = dx ? x : x+width, nz = dx ? z+width : z;
                    if (columns[nx+1][nz+1].height != top ||
                        columns[nx+dx+1][nz+dz+1].height != low) break;
                    int y = low;
                    while (y < top && blocks[x][y][z] == blocks[nx][y][nz]) y++;
                    if (y < top) break;
                }
                for (int y = low; y < top;) {
                    int start = y;
                    BlockType type = blocks[x][y++][z];
                    while (y < top && blocks[x][y][z] == type) y++;
                    if (BlockUsesGreedyCubeMesh(type))
                        EmitLodRectangle(&emitter, sides[i][2], chunkX*CHUNK_SIZE+x,
                                         start, chunkZ*CHUNK_SIZE+z, width, y-start, type);
                }
                u += width-1;
            }
        }
    }
    if (emitter.failed || emitter.vertexIndex == 0) {
        FreeMeshData(outMesh);
        return false;
    }
    outMesh->vertexCount = emitter.vertexIndex;
    outMesh->triangleCount = emitter.vertexIndex / 3;
    return true;
}

bool BuildChunkLodWaterHeightfieldMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh)
{
    if (!blocks || !outMesh) return false;
    int step = ChunkLodStep(lod);
    if (step == 0 || CHUNK_SIZE % step != 0) return false;

    int gridSize = CHUNK_SIZE / step;
    ChunkLodColumn vertices[CHUNK_SIZE / 2 + 1]
                           [CHUNK_SIZE / 2 + 1] = { 0 };
    for (int gz = 0; gz <= gridSize; gz++) {
        for (int gx = 0; gx <= gridSize; gx++) {
            vertices[gx][gz] = ChunkLodWaterVertexAt(
                blocks, waterVolumes, boundary, gx * step, gz * step);
        }
    }

    ChunkMeshEmitter emitter = {
        .mesh = outMesh,
        .dynamicCapacity = true
    };
    for (int gz = 0; gz < gridSize && !emitter.failed; gz++) {
        for (int gx = 0; gx < gridSize && !emitter.failed; gx++) {
            int x = gx * step;
            int z = gz * step;
            ChunkLodColumn surface = ChunkLodWaterCellAt(
                blocks, waterVolumes, boundary, x, z, step);
            if (!surface.valid) continue;
            ChunkLodColumn cellVertices[4] = {
                vertices[gx][gz], vertices[gx + 1][gz],
                vertices[gx][gz + 1], vertices[gx + 1][gz + 1]
            };
            for (int corner = 0; corner < 4; corner++) {
                if (!cellVertices[corner].valid) {
                    cellVertices[corner] = surface;
                }
            }
            ChunkLodEmitTop(
                &emitter, chunkX * CHUNK_SIZE + x,
                chunkZ * CHUNK_SIZE + z, step,
                cellVertices, BLOCK_WATER);
        }
    }
    if (emitter.failed || emitter.vertexIndex == 0) {
        FreeMeshData(outMesh);
        return false;
    }
    outMesh->vertexCount = emitter.vertexIndex;
    outMesh->triangleCount = emitter.vertexIndex / 3;
    return true;
}
