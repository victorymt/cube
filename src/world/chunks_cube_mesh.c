#include "world/world_surface_snapshot.h"
#include "world/chunks_internal.h"
#include "world/surface_pose.h"
#include "world/flora_taxa.h"
#include "world/surface_topology.h"

#include <math.h>

static bool OpaqueEdge(const ChunkSection *section, SurfaceCubeEdge edge)
{
    int side = edge == SURFACE_CUBE_U_PLUS || edge == SURFACE_CUBE_V_PLUS
        ? CHUNK_SIZE - 1 : 0;
    bool fixedX = edge == SURFACE_CUBE_U_MINUS || edge == SURFACE_CUBE_U_PLUS;
    for (int i = 0; i < CHUNK_SIZE; i++) {
        int x = fixedX ? side : i, z = fixedX ? i : side;
        for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
            BlockType block = section->blocks[x][y][z];
            if (block != BLOCK_STONE && !BlockUsesGreedyCubeMesh(block)) return false;
        }
    }
    return true;
}

/* Arrival and eviction replace unknown cells (solid for exact face culling)
 * with a known edge or vice versa. Only skip a sealed pair with no exposed
 * AO corners. Edits and partial-section changes always invalidate normally. */
void MarkCubeColumnBoundariesChanged(Chunk *chunk)
{
    for (int e = 0; e < 4; e++) {
        SurfaceCubeChunkKey key;
        SurfaceCubeEdge back;
        if (!SurfaceCubeChunkNeighbor(chunk->cubeKey, e, &key, &back)) continue;
        Chunk *neighbor = FindCubeChunk(key);
        if (!neighbor) continue;
        /* The halo distinguishes unknown cells from resolved air even
         * when terrain generation allocated no section for that air. */
        for (int i = 0; i < neighbor->sectionCount; i++) {
            ChunkSection *target = neighbor->sections[i];
            const ChunkSection *source = ChunkGetSectionConst(chunk, target->sectionY);
            if (!source) {
                if (ChunkTerrainSectionIsResolved(chunk, target->sectionY)) MarkSectionDirty(target);
                continue;
            }
            if (chunk->floraStructureCount == 0 &&
                neighbor->floraStructureCount == 0 &&
                neighbor->targetLod == CHUNK_LOD_EXACT && !target->dirty &&
                (target->buriedEdges & (1u << back)) &&
                ChunkSectionLodReady(target, CHUNK_LOD_EXACT) &&
                OpaqueEdge(source, e) && OpaqueEdge(target, back)) continue;
            MarkSectionDirty(target);
        }
    }
}

/* Each column of the snapshot crosses at most three sections. Resolve each
 * vertical span once, including known air that has no allocated section. */
static void CopyBoundarySpan(SurfaceBoundarySnapshot *snapshot,
                             int x, int z, const Chunk *neighbor, int lx, int lz,
                             int sy, int firstY, int endY, int snapshotY, bool coarse)
{
    const ChunkSection *section = sy >= SURFACE_SECTION_MIN_Y && sy < SURFACE_SECTION_MAX_Y_EXCLUSIVE
        ? ChunkGetSectionConst(neighbor, sy) : NULL;
    if (!section && !ChunkTerrainSectionIsResolved(neighbor, sy)) return;
    for (int y = firstY; y < endY; y++, snapshotY++) {
        BlockType block = section ? (BlockType)section->blocks[lx][y][lz] : BLOCK_AIR;
        // The coarse interior removes tree-owned blocks. Match that policy
        // in the one-cell halo so a neighbouring crown cannot lift the ground.
        if (coarse && neighbor->floraStructureCount && block != BLOCK_AIR &&
            FloraTaxonIsTree(FloraTaxonIdForBlock(block))) {
            SurfaceCubeChunkKey key = neighbor->cubeKey;
            SurfaceAddress cell = {key.bodyId, key.face, key.u * CHUNK_SIZE + lx,
                key.v * CHUNK_SIZE + lz, sy * SURFACE_SECTION_HEIGHT + y};
            if (ChunkFloraStructureOwnerChunkAtCubeCell(cell, block, NULL)) block = BLOCK_AIR;
        }
        int index = (lx * SURFACE_SECTION_HEIGHT + y) * CHUNK_SIZE + lz;
        snapshot->blocks[x][snapshotY][z] = (unsigned short)block;
        snapshot->known[x][snapshotY][z] = 1;
        snapshot->volumes[x][snapshotY][z] = section && section->waterVolumes
            ? section->waterVolumes[index]
            : (block == BLOCK_WATER ? WATER_VOLUME_CAPACITY : 0u);
    }
}

// The halo is sampled once on the main thread. Workers never follow pointers
// into resident columns, so eviction cannot invalidate a mesh job's input.
void CaptureCubeBoundary(SurfaceBoundarySnapshot *snapshot,
                          SurfaceCubeChunkKey key, int sectionY, ChunkLodLevel lod)
{
    CaptureCubeBoundaryFrom(snapshot, key, sectionY, lod, NULL);
}

void CaptureCubeBoundaryFrom(SurfaceBoundarySnapshot *snapshot, SurfaceCubeChunkKey key,
                             int sectionY, ChunkLodLevel lod, CubeBoundaryLookup lookup)
{
    bool coarse = lod != CHUNK_LOD_EXACT;
    memset(snapshot, 0, sizeof(*snapshot));
    if (!SurfaceCubeChunkKeyIsValid(key)) return;
    for (int x = -1; x <= CHUNK_SIZE; x++) for (int z = -1; z <= CHUNK_SIZE; z++) {
        SurfaceAddress cell = {key.bodyId, key.face,
            key.u * CHUNK_SIZE + (x < 0 ? 0 : x >= CHUNK_SIZE ? CHUNK_SIZE - 1 : x),
            key.v * CHUNK_SIZE + (z < 0 ? 0 : z >= CHUNK_SIZE ? CHUNK_SIZE - 1 : z), 0};
        SurfaceCubeEdge vertical = z < 0 ? SURFACE_CUBE_V_MINUS : SURFACE_CUBE_V_PLUS;
        if (x < 0 || x >= CHUNK_SIZE) {
            SurfaceCubeEdge edge = x < 0 ? SURFACE_CUBE_U_MINUS : SURFACE_CUBE_U_PLUS;
            // Corner halo follows U then transported V; cube corner paths
            // do not commute. Face-neighbor samples remain exact inverses.
            if (!SurfaceCubeTransportEdge(cell, edge, vertical, &vertical) ||
                !SurfaceCubeCellNeighbor(cell, edge, &cell, NULL)) continue;
        }
        if ((z < 0 || z >= CHUNK_SIZE) &&
            !SurfaceCubeCellNeighbor(cell, vertical, &cell, NULL)) continue;
        SurfaceCubeChunkKey neighborKey;
        if (!SurfaceCubeChunkAt(cell, &neighborKey)) continue;
        const Chunk *neighbor = lookup ? lookup(neighborKey) : FindCubeChunk(neighborKey);
        if (!neighbor || neighbor->cubeWorldGeneration != WorldCurrentGeneration()) continue;
        int lx = cell.u % CHUNK_SIZE, lz = cell.v % CHUNK_SIZE;
        CopyBoundarySpan(snapshot, x+1, z+1, neighbor, lx, lz, sectionY-1,
                         SURFACE_SECTION_HEIGHT-1, SURFACE_SECTION_HEIGHT, 0, coarse);
        if (x < 0 || x >= CHUNK_SIZE || z < 0 || z >= CHUNK_SIZE) {
            CopyBoundarySpan(snapshot, x+1, z+1, neighbor, lx, lz, sectionY,
                             0, SURFACE_SECTION_HEIGHT, 1, coarse);
        }
        CopyBoundarySpan(snapshot, x+1, z+1, neighbor, lx, lz, sectionY+1,
                         0, 1, SURFACE_SECTION_HEIGHT+1, coarse);
    }
}

// Body-axis vectors relative to a double-precision section anchor. This keeps
// mesh coordinates small without introducing a singular polar tangent frame.
void CurveCubeMeshData(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY)
{
    if (!mesh || !mesh->vertices || mesh->vertexCount <= 0) return;
    SurfaceVector anchor;
    double radial = sectionY * SURFACE_SECTION_HEIGHT;
    if (!SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, radial}, &anchor)) return;
    /* Frame at the anchor. Its axes are the ones the render transform uses. */
    SurfaceFrame base = SurfaceFrameAt((SurfaceAddress){key.bodyId, key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, (int)radial});
    SurfaceVector baseEast = {(double)base.east.x, (double)base.east.y, (double)base.east.z};
    SurfaceVector baseUp = {(double)base.up.x, (double)base.up.y, (double)base.up.z};
    SurfaceVector baseNorth = {(double)base.north.x, (double)base.north.y, (double)base.north.z};
    for (int i = 0; i < mesh->vertexCount; i++) {
        float *v = mesh->vertices + i * 3;
        SurfaceVector point;
        if (!SurfacePointFromCoordinates((SurfaceCoordinates){key.face, v[0], v[2], radial + v[1]}, &point)) continue;
        /* The renderer treats a vertex as a vector in the anchor's tangent
         * frame (x=east, y=up, z=north), so the Cartesian offset must be
         * projected onto that frame. Storing the raw offset instead squashed a
         * purely radial 10-block step to y=1.16, which stretched every vertical
         * face into a streak. */
        SurfaceVector offset = SurfaceVectorSubtract(point, anchor);
        v[0] = (float)SurfaceVectorDot(offset, baseEast);
        v[1] = (float)SurfaceVectorDot(offset, baseUp);
        v[2] = (float)SurfaceVectorDot(offset, baseNorth);
    }
    // Projection shears side faces; transforming the old Cartesian normal
    // as a direction would give incorrect lighting. Use each actual triangle,
    // but preserve the original normal's outward hemisphere: cube-face winding
    // can reverse under projection, which otherwise turns flat ground normals
    // inward and produces directional-light patches.
    if (mesh->normals) for (int i = 0; i + 2 < mesh->vertexCount; i += 3) {
        const float *v = mesh->vertices + i * 3;
        Vector3 a = {v[0], v[1], v[2]}, b = {v[3], v[4], v[5]}, c = {v[6], v[7], v[8]};
        Vector3 reference = {mesh->normals[i * 3],
                             mesh->normals[i * 3 + 1],
                             mesh->normals[i * 3 + 2]};
        Vector3 n = Vector3Normalize(Vector3CrossProduct(
            Vector3Subtract(b, a), Vector3Subtract(c, a)));
        if (Vector3DotProduct(n, reference) < 0.0f) n = Vector3Negate(n);
        for (int j = 0; j < 3; j++) {
            float *out = mesh->normals + (i + j) * 3;
            out[0] = n.x; out[1] = n.y; out[2] = n.z;
        }
    }
}

void CurveCubeFloraInstances(FloraVisualInstance *instances, int count,
                             SurfaceCubeChunkKey key, int sectionY)
{
    if (!instances || count <= 0 || !SurfaceCubeChunkKeyIsValid(key)) return;
    double radial = sectionY * SURFACE_SECTION_HEIGHT;
    SurfaceVector anchor;
    if (!SurfacePointFromCoordinates((SurfaceCoordinates){key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, radial}, &anchor)) return;
    SurfaceFrame base = SurfaceFrameAt((SurfaceAddress){key.bodyId, key.face,
        key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, (int)radial});
    SurfaceVector east = {(double)base.east.x, (double)base.east.y,
                          (double)base.east.z};
    SurfaceVector up = {(double)base.up.x, (double)base.up.y,
                        (double)base.up.z};
    SurfaceVector north = {(double)base.north.x, (double)base.north.y,
                           (double)base.north.z};
    for (int index = 0; index < count; index++) {
        SurfaceVector planet = {instances[index].anchor.x,
            instances[index].anchor.y, instances[index].anchor.z};
        /* Tree roots already carry a body-space point. Standalone plants
         * start in the same face-local coordinates as their mesh vertices. */
        if (!instances[index].cubeNative) {
            Vector3 local = instances[index].anchor;
            SurfaceCoordinates coords = {key.face, local.x, local.z, radial + local.y};
            if (!SurfacePointFromCoordinates(coords, &planet)) {
                /* Without a conversion the anchor is still face-local while
                 * every consumer treats it as an offset from this chunk, which
                 * would animate the plant from the wrong place. A non-finite
                 * anchor is the marker the wind path already skips. */
                instances[index].anchor = (Vector3){NAN, NAN, NAN};
                continue;
            }
            instances[index].rootAddress = (SurfaceAddress){key.bodyId, key.face,
                (int)floorf(local.x), (int)floorf(local.z), (int)floor(coords.radial)};
            instances[index].cubeNative = true;
        }
        SurfaceVector offset = SurfaceVectorSubtract(planet, anchor);
        instances[index].anchor = (Vector3){
            (float)SurfaceVectorDot(offset, east),
            (float)SurfaceVectorDot(offset, up),
            (float)SurfaceVectorDot(offset, north)
        };
        /* A root can have no map alias. Preserve the local-anchor fallback
         * without repeating the inverse projection every animation frame. */
        Vector3 local = instances[index].anchor;
        if (isfinite(local.x) && isfinite(local.z) &&
            !SurfaceAddressCanonicalMapCell(instances[index].rootAddress,
                                            &instances[index].windCell)) {
            instances[index].windCell = (SurfaceMapCell){
                .x = (int)floorf(local.x), .z = (int)floorf(local.z)
            };
        }
    }
}
