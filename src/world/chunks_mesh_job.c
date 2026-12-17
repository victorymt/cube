#include "world/chunks_internal.h"

/* Before projection the vertices are in face coordinates. A parallel face
 * touching the border can read the outside cell for corner AO even when
 * the outward-facing quad itself is hidden. Keep all such edges sensitive. */
static unsigned char BuriedEdges(const Mesh *solid, int cx, int cz)
{
    unsigned edges = 15;
    for (int i = 0; edges && i < solid->vertexCount; i++) {
        float x = solid->vertices[3*i] - cx * CHUNK_SIZE;
        float z = solid->vertices[3*i+2] - cz * CHUNK_SIZE;
        if (x <= 0) edges &= ~(1u << SURFACE_CUBE_U_MINUS);
        if (x >= CHUNK_SIZE) edges &= ~(1u << SURFACE_CUBE_U_PLUS);
        if (z <= 0) edges &= ~(1u << SURFACE_CUBE_V_MINUS);
        if (z >= CHUNK_SIZE) edges &= ~(1u << SURFACE_CUBE_V_PLUS);
    }
    return (unsigned char)edges;
}

void CopyMeshJobCells(MeshJob *job, const ChunkSection *section)
{
    memcpy(job->blocks, section->blocks, sizeof(job->blocks));
    if (section->waterVolumes) {
        memcpy(job->waterVolumes, section->waterVolumes,
               sizeof(job->waterVolumes));
    } else {
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            for (int y = 0; y < SURFACE_SECTION_HEIGHT; y++) {
                for (int lz = 0; lz < CHUNK_SIZE; lz++) {
                    job->waterVolumes[lx][y][lz] =
                        section->blocks[lx][y][lz] == BLOCK_WATER
                            ? (unsigned char)WATER_VOLUME_CAPACITY : 0u;
                }
            }
        }
    }
}

void BuildMeshJobPayload(MeshJob *job)
{
    if (!job) return;
    job->buriedEdges = 0;
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    bool exact = job->lod == CHUNK_LOD_EXACT;
    FloraStructureOwners owners;
    int layerY = job->sectionY * SURFACE_SECTION_HEIGHT;
    FloraStructureOwnersBuild(&owners, job->blocks, layerY, job->cx, job->cz,
        job->cubeGrid ? &job->cubeKey : NULL, job->floraStructures, job->floraStructureCount);
    if (exact) {
        unsigned short terrain[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
        CopyBlocksWithoutFloraStructureOwners(terrain, job->blocks, &owners);
        ChunkMeshBuildRequest request = {
            .blocks = (const unsigned short (*)[CHUNK_SIZE])terrain,
            .height = SURFACE_SECTION_HEIGHT, .layerY = layerY,
            .chunkX = job->cx, .chunkZ = job->cz, .boundary = &job->boundary,
            .faces = faces, .nearbyTorchIndices = job->nearbyIndices,
            .nearbyTorchCount = job->nearbyCount,
            .greedyMaxSpan = job->cubeGrid ? 1 : job->spherical
                ? GREEDY_MESH_SPHERICAL_MAX_SPAN : GREEDY_MESH_MAX_SPAN
        };
        job->hasMesh = BuildChunkMeshData(&request, &job->mesh);
        job->hasWaterMesh = BuildSurfaceWaterMeshDataWithSnapshot(
            request.blocks, (const unsigned char *)job->waterVolumes, request.height,
            layerY, job->cx, job->cz, faces, job->nearbyIndices, job->nearbyCount,
            &job->boundary, &job->waterMesh);
        job->hasFloraMesh = BuildChunkFloraMeshDataFromSnapshot(
            job->blocks, job->sectionY * SURFACE_SECTION_HEIGHT,
            job->cx, job->cz, &owners,
            job->floraStructures,
            job->floraStructureCount, faces,
            job->nearbyIndices, job->nearbyCount,
            &job->boundary, &job->floraMesh,
            &job->floraInstances, &job->floraInstanceCount);
    } else {
        unsigned short lodBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                                [CHUNK_SIZE];
        CopyBlocksWithoutFloraStructureOwners(lodBlocks, job->blocks, &owners);
        job->hasMesh = BuildChunkLodHeightfieldMeshData(
            lodBlocks, job->cx, job->cz, job->lod,
            &job->boundary, &job->mesh);
        job->hasWaterMesh = BuildChunkLodWaterHeightfieldMeshData(
            lodBlocks, job->waterVolumes, job->cx, job->cz,
            job->lod, &job->boundary, &job->waterMesh);
        job->hasLodFloraMesh = BuildChunkLodFloraMeshData(
            job->sectionY * SURFACE_SECTION_HEIGHT,
            job->cx, job->cz, job->lod,
            job->cubeGrid ? &job->cubeKey : NULL, &owners,
            job->floraStructures, job->floraStructureCount,
            faces, &job->boundary, &job->lodFloraMesh);
    }

    if (job->cubeGrid) {
        if (exact && job->hasMesh)
            AppendHomeNature(&job->mesh, job->cubeKey, job->sectionY, job->natureSeed,
                             job->blocks, (const unsigned char *)job->waterVolumes, &job->boundary);
        if (exact && !job->hasWaterMesh && !job->hasFloraMesh)
            job->buriedEdges = BuriedEdges(&job->mesh, job->cx, job->cz);
        if (job->hasMesh) CurveCubeMeshData(&job->mesh, job->cubeKey, job->sectionY);
        if (job->floraStructureCount && AppendHomeTreeWood(&job->mesh, job->cubeKey, job->sectionY,
                job->blocks, job->floraStructures, job->floraStructureCount, &owners)) {
            job->hasMesh = true;
            job->buriedEdges = 0;
        }
        if (job->hasWaterMesh) CurveCubeMeshData(&job->waterMesh, job->cubeKey, job->sectionY);
        if (job->hasFloraMesh) CurveCubeMeshData(&job->floraMesh, job->cubeKey, job->sectionY);
        if (job->hasLodFloraMesh) CurveCubeMeshData(&job->lodFloraMesh, job->cubeKey, job->sectionY);
        if (exact) CurveCubeFloraInstances(
            job->floraInstances, job->floraInstanceCount,
            job->cubeKey, job->sectionY);
    } else if (job->spherical) {
        if (job->hasMesh) {
            CurveChunkMeshData(
                &job->mesh, job->cx, job->cz, job->sectionY,
                job->surfaceAddress.bodyId,
                job->surfaceMapOriginX, job->surfaceMapOriginZ);
        }
        if (job->hasWaterMesh) {
            CurveChunkMeshData(
                &job->waterMesh, job->cx, job->cz, job->sectionY,
                job->surfaceAddress.bodyId,
                job->surfaceMapOriginX, job->surfaceMapOriginZ);
        }
        if (job->hasLodFloraMesh) {
            CurveChunkMeshData(
                &job->lodFloraMesh, job->cx, job->cz, job->sectionY,
                job->surfaceAddress.bodyId,
                job->surfaceMapOriginX, job->surfaceMapOriginZ);
        }
        if (job->hasFloraMesh) {
            CurveChunkMeshData(
                &job->floraMesh, job->cx, job->cz, job->sectionY,
                job->surfaceAddress.bodyId,
                job->surfaceMapOriginX, job->surfaceMapOriginZ);
        }
        if (exact) {
            CurveChunkFloraInstances(
                job->floraInstances, job->floraInstanceCount,
                job->cx, job->cz, job->sectionY,
                job->surfaceAddress.bodyId,
                job->surfaceMapOriginX, job->surfaceMapOriginZ);
        }
    } else {
        if (job->hasMesh) {
            LocalizeChunkMeshData(&job->mesh, job->cx, job->cz);
        }
        if (job->hasWaterMesh) {
            LocalizeChunkMeshData(&job->waterMesh, job->cx, job->cz);
        }
        if (job->hasLodFloraMesh) {
            LocalizeChunkMeshData(&job->lodFloraMesh, job->cx, job->cz);
        }
        if (job->hasFloraMesh) {
            LocalizeChunkMeshData(&job->floraMesh, job->cx, job->cz);
        }
        if (exact) {
            LocalizeChunkFloraInstances(
                job->floraInstances, job->floraInstanceCount,
                job->cx, job->cz);
        }
    }
}

void RebuildChunkSectionMeshSync(Chunk *chunk, ChunkSection *section)
{
    static const int faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    ChunkLodLevel lod = ChunkLodSanitize(chunk->targetLod);
    int nearbyTorchIndices[MAX_TORCH_LIGHTS] = { 0 };
    int nearbyTorchCount = lod == CHUNK_LOD_EXACT && !chunk->cubeGrid
        ? CollectNearbyTorchLights(
              chunk->cx * CHUNK_SIZE - (int)TORCH_LIGHT_RADIUS,
              chunk->cx * CHUNK_SIZE + CHUNK_SIZE - 1 +
                  (int)TORCH_LIGHT_RADIUS,
              chunk->cz * CHUNK_SIZE - (int)TORCH_LIGHT_RADIUS,
              chunk->cz * CHUNK_SIZE + CHUNK_SIZE - 1 +
                  (int)TORCH_LIGHT_RADIUS,
              nearbyTorchIndices)
        : 0;
    Mesh solidMesh = { 0 };
    Mesh waterMesh = { 0 };
    Mesh floraMesh = { 0 };
    Mesh lodFloraMesh = { 0 };
    FloraVisualInstance *floraInstances = NULL;
    int floraInstanceCount = 0;
    SurfaceBoundarySnapshot boundary = { 0 };
    if (chunk->cubeGrid) CaptureCubeBoundary(&boundary, chunk->cubeKey, section->sectionY, lod);
    else CaptureSurfaceBoundary(
        &boundary, chunk->cx, chunk->cz, section->sectionY);
    unsigned short lodBlocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                            [CHUNK_SIZE];
    FloraStructureOwners owners;
    FloraStructureOwnersBuild(&owners, section->blocks, section->sectionY * SURFACE_SECTION_HEIGHT,
        chunk->cx, chunk->cz, chunk->cubeGrid ? &chunk->cubeKey : NULL,
        chunk->floraStructures, chunk->floraStructureCount);
    if (lod != CHUNK_LOD_EXACT)
        CopyBlocksWithoutFloraStructureOwners(lodBlocks, section->blocks, &owners);
    bool hasSolid = lod == CHUNK_LOD_EXACT
        ? BuildChunkSurfaceSolidMeshData(
              section->blocks, section->sectionY * SURFACE_SECTION_HEIGHT,
              chunk->cx, chunk->cz,
              chunk->cubeGrid ? &chunk->cubeKey : NULL,
              chunk->floraStructures, chunk->floraStructureCount,
              faces, nearbyTorchIndices, nearbyTorchCount,
              chunk->cubeGrid ? 1 : chunk->spherical ? GREEDY_MESH_SPHERICAL_MAX_SPAN
                               : GREEDY_MESH_MAX_SPAN,
              &boundary, &solidMesh)
        : BuildChunkLodHeightfieldMeshData(
              lodBlocks, chunk->cx, chunk->cz, lod,
              &boundary, &solidMesh);
    bool hasWater = lod == CHUNK_LOD_EXACT
        ? BuildChunkSurfaceWaterMeshDataWithSnapshot(
              section->blocks, section->waterVolumes,
              section->sectionY * SURFACE_SECTION_HEIGHT,
              chunk->cx, chunk->cz,
              chunk->cubeGrid ? &chunk->cubeKey : NULL,
              chunk->floraStructures, chunk->floraStructureCount,
              faces, nearbyTorchIndices, nearbyTorchCount,
              &boundary, &waterMesh)
        : BuildChunkLodWaterHeightfieldMeshData(
              lodBlocks,
              (const unsigned char (*)[SURFACE_SECTION_HEIGHT][CHUNK_SIZE])
                  section->waterVolumes,
              chunk->cx, chunk->cz, lod, &boundary, &waterMesh);
    bool hasFlora = lod == CHUNK_LOD_EXACT &&
        BuildChunkFloraMeshDataFromSnapshot(
            section->blocks, section->sectionY * SURFACE_SECTION_HEIGHT,
            chunk->cx, chunk->cz,
            &owners,
            chunk->floraStructures, chunk->floraStructureCount,
            faces, nearbyTorchIndices, nearbyTorchCount, &boundary,
            &floraMesh, &floraInstances, &floraInstanceCount);
    bool hasLodFlora = lod != CHUNK_LOD_EXACT &&
        BuildChunkLodFloraMeshData(
            section->sectionY * SURFACE_SECTION_HEIGHT,
            chunk->cx, chunk->cz, lod,
            chunk->cubeGrid ? &chunk->cubeKey : NULL, &owners,
            chunk->floraStructures, chunk->floraStructureCount,
            faces, &boundary, &lodFloraMesh);

    if (chunk->cubeGrid) {
        if (lod == CHUNK_LOD_EXACT && hasSolid && WorldTerrainMode() == TERRAIN_VARIED)
            AppendHomeNature(&solidMesh, chunk->cubeKey, section->sectionY, WorldGetSeed(),
                             section->blocks, section->waterVolumes, &boundary);
        if (lod == CHUNK_LOD_EXACT)
            section->buriedEdges = hasWater || hasFlora ? 0 :
                BuriedEdges(&solidMesh, chunk->cx, chunk->cz);
        if (hasSolid) CurveCubeMeshData(&solidMesh, chunk->cubeKey, section->sectionY);
        if (chunk->floraStructureCount && AppendHomeTreeWood(&solidMesh, chunk->cubeKey, section->sectionY,
                section->blocks, chunk->floraStructures, chunk->floraStructureCount,
                &owners)) {
            hasSolid = true;
            section->buriedEdges = 0;
        }
        if (hasWater) CurveCubeMeshData(&waterMesh, chunk->cubeKey, section->sectionY);
        if (hasFlora) CurveCubeMeshData(&floraMesh, chunk->cubeKey, section->sectionY);
        if (hasLodFlora) CurveCubeMeshData(&lodFloraMesh, chunk->cubeKey, section->sectionY);
    } else if (chunk->spherical) {
        int mapOriginX = WorldSurfaceMapOriginX();
        int mapOriginZ = WorldSurfaceMapOriginZ();
        if (hasSolid) {
            CurveChunkMeshData(
                &solidMesh, chunk->cx, chunk->cz, section->sectionY,
                chunk->surfaceAddress.bodyId, mapOriginX, mapOriginZ);
        }
        if (hasWater) {
            CurveChunkMeshData(
                &waterMesh, chunk->cx, chunk->cz, section->sectionY,
                chunk->surfaceAddress.bodyId, mapOriginX, mapOriginZ);
        }
        if (hasFlora) {
            CurveChunkMeshData(
                &floraMesh, chunk->cx, chunk->cz, section->sectionY,
                chunk->surfaceAddress.bodyId, mapOriginX, mapOriginZ);
        }
        if (hasLodFlora) {
            CurveChunkMeshData(
                &lodFloraMesh, chunk->cx, chunk->cz, section->sectionY,
                chunk->surfaceAddress.bodyId, mapOriginX, mapOriginZ);
        }
        CurveChunkFloraInstances(
            floraInstances, floraInstanceCount, chunk->cx, chunk->cz,
            section->sectionY, chunk->surfaceAddress.bodyId,
            mapOriginX, mapOriginZ);
    }
    if (chunk->cubeGrid && lod == CHUNK_LOD_EXACT) {
        CurveCubeFloraInstances(floraInstances, floraInstanceCount,
                                chunk->cubeKey, section->sectionY);
    }
    if (!chunk->spherical) {
        if (hasSolid) LocalizeChunkMeshData(&solidMesh, chunk->cx, chunk->cz);
        if (hasWater) LocalizeChunkMeshData(&waterMesh, chunk->cx, chunk->cz);
        if (hasFlora) LocalizeChunkMeshData(&floraMesh, chunk->cx, chunk->cz);
        if (hasLodFlora) {
            LocalizeChunkMeshData(&lodFloraMesh, chunk->cx, chunk->cz);
        }
        LocalizeChunkFloraInstances(floraInstances, floraInstanceCount,
                                    chunk->cx, chunk->cz);
    }

    if (lod == CHUNK_LOD_EXACT) {
        section->strideModel = ReplaceChunkModel(
            &section->model, &section->hasModel,
            &solidMesh, hasSolid, false, NULL, true);
        section->exactModelReady = true;
        section->exactModelStamp = section->dirtyStamp;
    } else {
        section->strideLodModel = ReplaceChunkModel(
            &section->lodModel, &section->hasLodModel,
            &solidMesh, hasSolid, false, NULL, false);
        section->lodModelReady = true;
        section->lodModelStamp = section->dirtyStamp;
        section->lodModelLevel = lod;
        section->strideLodFlora = ReplaceChunkModel(
            &section->lodFloraModel, &section->hasLodFloraModel,
            &lodFloraMesh, hasLodFlora, true, NULL, false);
        section->lodFloraModelReady = true;
        section->lodFloraModelStamp = section->dirtyStamp;
        section->lodFloraModelLevel = lod;
    }
    if (lod == CHUNK_LOD_EXACT) {
        section->strideWater = ReplaceChunkModel(
            &section->waterModel, &section->hasWaterModel,
            &waterMesh, hasWater, false, NULL, false);
        section->strideFlora = ReplaceChunkModel(
            &section->floraModel, &section->hasFloraModel,
            &floraMesh, hasFlora, true, NULL, false);
        InitializeFloraTargets(section, floraInstances, floraInstanceCount);
    } else {
        section->strideLodWater = ReplaceChunkModel(
            &section->lodWaterModel, &section->hasLodWaterModel,
            &waterMesh, hasWater, false, NULL, false);
    }
    free(floraInstances);
    section->floraVisualScale = 1.0f;
    section->dirty = false;
    section->dirtySinceMs = 0.0;
    ChunkRefreshActiveLod(chunk);
}

/* Greedy UVs are negative integer repeat coordinates. Ordinary atlas UVs
 * are encoded in quarter texels, with V biased out of the float UV range.
 * Other meshes (including phase-tagged foliage) keep their full float UVs. */
static bool AtlasCoordinates(const float *uv, int16_t out[2])
{
    if (uv[0] < 0 && uv[1] < 0) {
        if (uv[0] < INT16_MIN || uv[1] < INT16_MIN) return false;
        out[0] = (int16_t)uv[0];
        out[1] = (int16_t)uv[1];
        return out[0] == uv[0] && out[1] == uv[1];
    }
    const int width = 4 * ATLAS_CELL_SIZE * ATLAS_COLUMNS;
    const int height = 4 * ATLAS_CELL_SIZE * ATLAS_ROWS_FOR(TEX_COUNT);
    if (!(uv[0] >= 0 && uv[0] <= 1 && uv[1] >= 0 && uv[1] <= 1) ||
        width > INT16_MAX || height > INT16_MAX - ATLAS_PACKED_V_BASE) return false;
    int x = (int)(uv[0] * width + .5f), y = (int)(uv[1] * height + .5f);
    if ((float)x / width != uv[0] || (float)y / height != uv[1]) return false;
    out[0] = x;
    out[1] = ATLAS_PACKED_V_BASE + y;
    return true;
}

/* Retain full position precision and independent projected triangle normals.
 * Stop on the first non-grid coordinate and retry with full float UVs. */
static void *PackVertices(const Mesh *mesh, bool wind, bool atlas)
{
    if (!mesh || !mesh->vertices || !mesh->normals || !mesh->texcoords ||
        !mesh->colors || !mesh->texcoords2 || mesh->indices || mesh->vertexCount <= 0 ||
        mesh->vertexCount > INT_MAX / (int)sizeof(ChunkVertex)) return NULL;
    size_t stride = atlas ? (wind ? sizeof(AtlasAttributes) : sizeof(AtlasVertex)) :
                            (wind ? sizeof(ChunkVertexAttributes) : sizeof(ChunkVertex));
    void *data = malloc(stride * mesh->vertexCount);
    if (!data) return NULL;
    for (int i = 0; i < mesh->vertexCount; i++) {
        int16_t *normal;
        uint8_t *color, *light;
        if (atlas) {
            AtlasVertex *v = data;
            AtlasAttributes *a = wind ? &((AtlasAttributes *)data)[i] : &v[i].attributes;
            if (!AtlasCoordinates(mesh->texcoords + 2*i, a->uv)) goto fallback;
            if (!wind) memcpy(v[i].position, mesh->vertices + 3*i, sizeof(v[i].position));
            normal = a->normal;
            color = a->color;
            light = a->light;
        } else {
            ChunkVertex *v = data;
            ChunkVertexAttributes *a = wind ? &((ChunkVertexAttributes *)data)[i] : &v[i].attributes;
            memcpy(a->uv, mesh->texcoords + 2*i, sizeof(a->uv));
            if (!wind) memcpy(v[i].position, mesh->vertices + 3*i, sizeof(v[i].position));
            normal = a->normal;
            color = a->color;
            light = a->light;
        }
        memcpy(color, mesh->colors + 4*i, 4);
        for (int j = 0; j < 3; j++) {
            float n = mesh->normals[3*i + j];
            if (!(n >= -1.00001f && n <= 1.00001f)) goto fallback;
            normal[j] = (int16_t)lrintf(Clamp(n, -1, 1) * 32767.0f);
        }
        for (int j = 0; j < 2; j++) {
            float value = mesh->texcoords2[2*i + j];
            if (!(value >= 0 && value <= 1)) goto fallback;
            light[j] = (uint8_t)lrintf(value * 255.0f);
        }
    }
    return data;
fallback:
    free(data);
    return NULL;
}

void *PackChunkVertices(const Mesh *mesh, bool wind)
{
    return PackVertices(mesh, wind, false);
}

ChunkUpload PackChunkMesh(const Mesh *mesh, bool wind)
{
    void *data = PackVertices(mesh, wind, true);
    if (data) return (ChunkUpload){data, true};
    return (ChunkUpload){PackChunkVertices(mesh, wind), false};
}

void PackCubeMeshJob(MeshJob *job)
{
    if (job->hasMesh) job->solidUpload = PackChunkMesh(&job->mesh, false);
    if (job->hasWaterMesh) job->waterUpload = PackChunkMesh(&job->waterMesh, false);
    if (job->hasLodFloraMesh) job->floraUpload = PackChunkMesh(&job->lodFloraMesh, false);
    if (job->hasFloraMesh && job->floraInstances && job->floraInstanceCount > 0) {
        for (int i = 0; i < job->floraInstanceCount; i++) {
            if (!job->floraInstances[i].cubeNative || job->floraInstances[i].rootAddress.bodyId != 0) return;
        }
        job->floraUpload = PackChunkMesh(&job->floraMesh, true);
    }
}

void FreeMeshJobUploads(MeshJob *job)
{
    free(job->solidUpload.data);
    free(job->waterUpload.data);
    free(job->floraUpload.data);
    job->solidUpload = job->waterUpload = job->floraUpload = (ChunkUpload){0};
}
