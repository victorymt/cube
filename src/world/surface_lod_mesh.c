#include "world/surface_lod.h"
#include "world/surface_cube_contract.h"
#include "world/world_surface_snapshot.h"
#include "world/chunks_internal.h"
#include "world/terrain_cube.h"
#include <pthread.h>

// Each job owns either a generated column or copies of all its mesh inputs.
// No worker can see the rolling window, the edit table or a GPU resource.
struct SurfaceLodJob {
    TerrainCubeContext *terrain;
    SurfaceCubeChunkKey key;
    Chunk generated;
    MeshJob *sections;
    int count;
    bool success, done, cancelled;
    struct SurfaceLodJob *next;
};

static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t threads[3];
    unsigned started;
    bool stop;
    SurfaceLodJob *head, *tail;
} queue = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};

static void Release(SurfaceLodJob *job)
{
    if (job->terrain) TerrainCubeContextRelease(job->terrain);
    ChunkClearBlockStorage(&job->generated);
    for (int i = 0; i < job->count; i++) {
        MeshJob *part = job->sections + i;
        FreeMeshJobUploads(part);
        free(part->floraInstances);
        FreeMeshData(&part->mesh);
        FreeMeshData(&part->waterMesh);
        FreeMeshData(&part->floraMesh);
    }
    free(job->sections);
    free(job);
}

static bool Build(SurfaceLodJob *job)
{
    if (job->terrain) return TerrainCubeGenerateChunk(job->terrain, job->key, &job->generated);
    for (int i = 0; i < job->count; i++) {
        BuildMeshJobPayload(job->sections + i);
        PackCubeMeshJob(job->sections + i);
    }
    return true;
}

static void *Worker(void *unused)
{
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&queue.lock);
        while (!queue.head && !queue.stop) pthread_cond_wait(&queue.wake, &queue.lock);
        SurfaceLodJob *job = queue.head;
        if (!job) { pthread_mutex_unlock(&queue.lock); return NULL; }
        queue.head = job->next;
        if (!queue.head) queue.tail = NULL;
        bool cancelled = job->cancelled;
        pthread_mutex_unlock(&queue.lock);
        if (!cancelled) job->success = Build(job);
        pthread_mutex_lock(&queue.lock);
        cancelled = job->cancelled;
        job->done = true;
        pthread_mutex_unlock(&queue.lock);
        if (cancelled) Release(job);
    }
}

static SurfaceLodJob *Submit(SurfaceLodJob *job)
{
    if (!queue.started) {
        while (queue.started < sizeof(queue.threads)/sizeof(*queue.threads) &&
               !pthread_create(&queue.threads[queue.started], NULL, Worker, NULL)) queue.started++;
    }
    if (!queue.started) {
        job->success = Build(job);
        job->done = true;
        return job;
    }
    pthread_mutex_lock(&queue.lock);
    if (queue.tail) queue.tail->next = job;
    else queue.head = job;
    queue.tail = job;
    pthread_cond_signal(&queue.wake);
    pthread_mutex_unlock(&queue.lock);
    return job;
}

void SurfaceLodCancel(SurfaceLodJob *job)
{
    if (!job) return;
    pthread_mutex_lock(&queue.lock);
    job->cancelled = true;
    bool done = job->done;
    pthread_mutex_unlock(&queue.lock);
    if (done) Release(job);
}

void SurfaceLodStop(void)
{
    pthread_mutex_lock(&queue.lock);
    queue.stop = true;
    pthread_cond_broadcast(&queue.wake);
    pthread_mutex_unlock(&queue.lock);
    for (unsigned i = 0; i < queue.started; i++) pthread_join(queue.threads[i], NULL);
    queue.started = 0;
    queue.stop = false;
}

SurfaceLodJob *SurfaceLodGenerate(SurfaceCubeChunkKey key)
{
    const TerrainCubeContext *context = SurfaceCubeContractTerrain(WorldCurrentSurfaceContract());
    if (!context) return NULL;
    SurfaceLodJob *job = calloc(1, sizeof(*job));
    if (!job) return NULL;
    job->key = key;
    job->terrain = TerrainCubeContextRetain((TerrainCubeContext *)context);
    if (!job->terrain) { free(job); return NULL; }
    return Submit(job);
}

SurfaceLodJob *SurfaceLodMesh(Chunk *snapshot, CubeBoundaryLookup lookup)
{
    SurfaceLodJob *job = calloc(1, sizeof(*job));
    if (!job) return NULL;
    job->key = snapshot->cubeKey;
    job->sections = calloc(snapshot->sectionCount, sizeof(MeshJob));
    if (!job->sections && snapshot->sectionCount) { free(job); return NULL; }
    job->count = snapshot->sectionCount;
    for (int i = 0; i < job->count; i++) {
        ChunkSection *section = snapshot->sections[i];
        MeshJob *part = job->sections + i;
        *part = (MeshJob){.cx = snapshot->cx, .cz = snapshot->cz,
            .cubeKey = snapshot->cubeKey, .sectionY = section->sectionY,
            .cubeGrid = true, .spherical = true, .lod = CHUNK_LOD_EXACT,
            .natureSeed = WorldGetSeed(), .floraStructureCount = snapshot->floraStructureCount};
        CopyMeshJobCells(part, section);
        memcpy(part->floraStructures, snapshot->floraStructures,
               part->floraStructureCount * sizeof(*part->floraStructures));
        CaptureCubeBoundaryFrom(&part->boundary, part->cubeKey, part->sectionY, part->lod, lookup);
    }
    return Submit(job);
}

static bool Upload(SurfaceLodJob *job, Chunk *snapshot)
{
    if (snapshot->cubeWorldGeneration != WorldCurrentGeneration() ||
        !SurfaceCubeChunkKeyEqual(job->key, snapshot->cubeKey) ||
        job->count != snapshot->sectionCount) return false;
    for (int i = 0; i < job->count; i++) {
        MeshJob *part = job->sections + i;
        ChunkSection *section = snapshot->sections[i];
        section->strideModel = ReplaceChunkModel(&section->model, &section->hasModel,
            &part->mesh, part->hasMesh, false, &part->solidUpload, false);
        section->strideWater = ReplaceChunkModel(&section->waterModel, &section->hasWaterModel,
            &part->waterMesh, part->hasWaterMesh, false, &part->waterUpload, false);
        section->strideFlora = ReplaceChunkModel(&section->floraModel, &section->hasFloraModel,
            &part->floraMesh, part->hasFloraMesh, true, &part->floraUpload, false);
        part->mesh = part->waterMesh = part->floraMesh = (Mesh){0};
        section->exactModelReady = true;
        section->exactModelStamp = section->dirtyStamp;
    }
    snapshot->loaded = true;
    snapshot->loaded = SurfaceLodCanPublish(snapshot, snapshot);
    return snapshot->loaded;
}

bool SurfaceLodPoll(SurfaceLodJob **ticket, Chunk *snapshot)
{
    SurfaceLodJob *job = *ticket;
    pthread_mutex_lock(&queue.lock);
    bool done = job->done;
    pthread_mutex_unlock(&queue.lock);
    if (!done) return false;
    *ticket = NULL;
    bool valid = job->success;
    if (valid && job->terrain) {
        valid = TerrainCubeContextGeneration(job->terrain) == WorldCurrentGeneration() &&
                SurfaceLodResolveEdits(job->terrain, &job->generated);
        if (valid) {
            *snapshot = job->generated;
            job->generated = (Chunk){0};
            snapshot->cx = snapshot->cubeKey.u;
            snapshot->cz = snapshot->cubeKey.v;
            snapshot->activeLod = snapshot->targetLod = CHUNK_LOD_EXACT;
        }
    } else if (valid) valid = Upload(job, snapshot);
    Release(job);
    return valid;
}
