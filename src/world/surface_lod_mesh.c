#include "world/surface_lod.h"
#include "world/world_surface_snapshot.h"
#include "world/chunks_internal.h"

// Use the same single-cell edge tessellation, material atlas, water depth,
// vegetation owners and spherical projection as a resident exact section.
bool SurfaceLodUpload(Chunk *snapshot, CubeBoundaryLookup lookup)
{
    if (!snapshot || !lookup || snapshot->cubeWorldGeneration != WorldCurrentGeneration())
        return false;
    snapshot->cx = snapshot->cubeKey.u;
    snapshot->cz = snapshot->cubeKey.v;
    snapshot->activeLod = snapshot->targetLod = CHUNK_LOD_EXACT;
    for (int i = 0; i < snapshot->sectionCount; i++) {
        ChunkSection *section = snapshot->sections[i];
        MeshJob job = {.cx = snapshot->cx, .cz = snapshot->cz,
            .cubeKey = snapshot->cubeKey, .sectionY = section->sectionY,
            .cubeGrid = true, .spherical = true, .lod = CHUNK_LOD_EXACT,
            .natureSeed = WorldGetSeed(), .floraStructureCount = snapshot->floraStructureCount};
        CopyMeshJobCells(&job, section);
        memcpy(job.floraStructures, snapshot->floraStructures,
               job.floraStructureCount * sizeof(*job.floraStructures));
        CaptureCubeBoundaryFrom(&job.boundary, job.cubeKey, job.sectionY, job.lod, lookup);
        BuildMeshJobPayload(&job);
        PackCubeMeshJob(&job);
        section->strideModel = ReplaceChunkModel(&section->model, &section->hasModel,
            &job.mesh, job.hasMesh, false, &job.solidUpload, false);
        section->strideWater = ReplaceChunkModel(&section->waterModel, &section->hasWaterModel,
            &job.waterMesh, job.hasWaterMesh, false, &job.waterUpload, false);
        section->strideFlora = ReplaceChunkModel(&section->floraModel, &section->hasFloraModel,
            &job.floraMesh, job.hasFloraMesh, true, &job.floraUpload, false);
        FreeMeshJobUploads(&job);
        free(job.floraInstances);
        section->exactModelReady = true;
        section->exactModelStamp = section->dirtyStamp;
    }
    snapshot->loaded = true;
    return SurfaceLodCanPublish(snapshot, snapshot);
}
