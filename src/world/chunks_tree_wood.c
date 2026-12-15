#include "world/chunks_internal.h"
#include "world/home_tree_wood.h"

typedef struct TreeMesh {
    SurfaceCubeChunkKey key;
    int layer, index;
    const unsigned short (*blocks)[SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    const FloraStructureOwners *owners;
    BlockType log;
    SurfaceBasis section;
    const SubvoxelScene *scene;
    ChunkMeshEmitter emitter;
} TreeMesh;

static bool Present(void *ctx, SurfaceAddress a)
{
    TreeMesh *m = ctx;
    int x = a.u - m->key.u * CHUNK_SIZE, y = a.radial - m->layer, z = a.v - m->key.v * CHUNK_SIZE;
    return a.face == m->key.face && x >= 0 && x < CHUNK_SIZE && z >= 0 && z < CHUNK_SIZE && y >= 0 &&
           y < SURFACE_SECTION_HEIGHT && m->blocks[x][y][z] == m->log &&
           m->owners->cells[x][y][z] == m->index;
}

static bool WoodQuad(void *ctx, SubvoxelPos p, SubvoxelPos n, uint16_t block, int w, int h)
{
    TreeMesh *m = ctx;
    int face = n.x ? n.x < 0 : n.y ? 2 + (n.y < 0) : 4 + (n.z < 0);
    Vector2 tile[6], uvs[6];
    AtlasUVs(TextureForBlockFace(block, face), tile);
    Vector3 corners[6];
    static const int forward[] = {0, 1, 3, 0, 3, 2}, reverse[] = {0, 2, 3, 0, 3, 1};
    const int *indices = n.z > 0 || n.x < 0 || n.y < 0 ? forward : reverse;
    enum { S = SUBVOXEL_SIDE };
    int s = ((n.x ? p.z : p.x) % S + S) % S, t = ((n.y ? p.z : p.y) % S + S) % S;
    for (int i = 0; i < 6; i++) {
        int u = (indices[i] & 1) * w, v = (indices[i] >> 1) * h;
        SubvoxelPos q = {p.x + (n.x ? n.x > 0 : u), p.y + (n.y ? n.y > 0 : v),
                         p.z + (n.z   ? n.z > 0
                                : n.x ? u
                                      : v)};
        Vector3 local = SubvoxelProject(q, m->scene->radius);
        SurfaceVector world = SurfacePointFromLocal(&m->scene->basis, local);
        corners[i] = SurfacePointToLocal(&m->section, world);
        uvs[i] = (Vector2){tile[0].x + (tile[2].x - tile[0].x) * (s + u) / S,
                           tile[0].y + (tile[2].y - tile[0].y) * (t + v) / S};
    }
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(corners[1], corners[0]),
                                                          Vector3Subtract(corners[2], corners[0])));
    AddMeshFaceLighting(&m->emitter, corners, normal, uvs, WHITE, NULL, 0);
    return !m->emitter.failed;
}

/* Each branch belongs to its logical log's section, including overhangs.
 * Convert from the root frame directly into the already curved solid mesh.
 * Leaves retain wind animation, while the cut surface stays fixed. */
bool AppendHomeTreeWood(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY,
                        const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
                        const FloraStructureInstance *trees, int count,
                        const FloraStructureOwners *owners)
{
    if (key.bodyId || count <= 0) return false;
    int base = sectionY * SURFACE_SECTION_HEIGHT;
    int start = mesh->vertexCount;
    TreeMesh m = {
        .key = key,
        .layer = base,
        .blocks = blocks,
        .owners = owners,
        .emitter = {
            .mesh = mesh, .vertexIndex = start, .vertexCapacity = start, .dynamicCapacity = true}};
    SurfaceFrame f = SurfaceFrameAt(
        (SurfaceAddress){key.bodyId, key.face, key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, base});
    m.section.right = (SurfaceVector){f.east.x, f.east.y, f.east.z};
    m.section.up = (SurfaceVector){f.up.x, f.up.y, f.up.z};
    m.section.forward = (SurfaceVector){f.north.x, f.north.y, f.north.z};
    if (!SurfacePointFromCoordinates(
            (SurfaceCoordinates){key.face, key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, base},
            &m.section.origin))
        return false;
    for (int i = 0; i < count; i++) {
        if (!owners->hasWood[i] || !trees[i].cubeNative || trees[i].kind != FLORA_STRUCTURE_HOME_TREE) continue;
        m.index = i;
        m.log = trees[i].primaryBlock;
        HomeTreeWood wood;
        if (!HomeTreeWoodBuild(&wood, trees + i, Present, &m)) continue;
        m.scene = &wood.scene;
        bool ok = SubvoxelVisitTileQuads(wood.volume, WoodQuad, &m);
        SubvoxelDestroy(wood.volume);
        if (!ok) break;
    }
    mesh->vertexCount = m.emitter.vertexIndex;
    mesh->triangleCount = mesh->vertexCount / 3;
    return mesh->vertexCount > start;
}
