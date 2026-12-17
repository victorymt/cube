#ifndef VOXELCRAFT_CHUNKS_INTERNAL_H
#define VOXELCRAFT_CHUNKS_INTERNAL_H

#include "world/chunks_dependencies.h"

#define SECTION_GEN_SUBMISSIONS_PER_FRAME 8
#define CHUNK_PRELOAD_SUBMISSIONS_PER_FRAME 8
#define CHUNK_PRELOAD_LOOKAHEAD_SECONDS 2.0f
#define CHUNK_PRELOAD_MIN_SPEED 0.5f
#define NEGATIVE_TERRAIN_SECTION_RETAIN_RADIUS 6
#define CUBE_SECTION_RETAIN_RADIUS 4
#define MAX_MESH_JOBS MAX_CHUNK_MESH_JOBS
#define MAX_SYNC_MESH_REBUILDS_PER_FRAME 4
#define MESH_PENDING_LOOKUP_CAPACITY (MAX_MESH_JOBS * 2)
#define CHUNK_INDEX_CAPACITY 2048
#define CHUNK_TASK_QUEUE_LANES 4
#define CHUNK_TASK_QUEUE_CAPACITY (MAX_CHUNK_GEN_JOBS + MAX_CHUNK_MESH_JOBS)

typedef struct ChunkTaskQueueEntry {
    int slotIndex;
    uint64_t sequence;
    bool valid;
} ChunkTaskQueueEntry;

typedef struct ChunkTaskDeque {
    ChunkTaskQueueEntry entries[CHUNK_TASK_QUEUE_CAPACITY];
    int head;
    int tail;
    int used;
    int validCount;
} ChunkTaskDeque;

typedef struct ChunkTaskQueue {
    ChunkTaskDeque lanes[CHUNK_TASK_QUEUE_LANES];
} ChunkTaskQueue;

typedef struct SurfaceBoundarySnapshot {
    unsigned short blocks[CHUNK_SIZE + 2]
                         [SURFACE_SECTION_HEIGHT + 2]
                         [CHUNK_SIZE + 2];
    unsigned char volumes[CHUNK_SIZE + 2]
                         [SURFACE_SECTION_HEIGHT + 2]
                         [CHUNK_SIZE + 2];
    unsigned char known[CHUNK_SIZE + 2]
                       [SURFACE_SECTION_HEIGHT + 2]
                       [CHUNK_SIZE + 2];
} SurfaceBoundarySnapshot;

typedef struct ChunkMeshBuildRequest {
    const unsigned short (*blocks)[CHUNK_SIZE];
    int height;
    int layerY;
    int chunkX;
    int chunkZ;
    const SurfaceBoundarySnapshot *boundary;
    bool transparent;
    bool includePlants;
    bool plantsOnly;
    bool excludeWater;
    const int (*faces)[3];
    const int *nearbyTorchIndices;
    int nearbyTorchCount;
    int greedyMaxSpan;
} ChunkMeshBuildRequest;

typedef struct ChunkVertexAttributes {
    float uv[2];
    int16_t normal[3];
    uint8_t light[2];
    uint8_t color[4];
} ChunkVertexAttributes;

typedef struct ChunkVertex {
    float position[3];
    ChunkVertexAttributes attributes;
} ChunkVertex;

/* Atlas coordinates on the quarter-texel grid fit in signed shorts.
 * Wind meshes store positions in their own dynamic VBO. */
typedef struct AtlasAttributes {
    int16_t uv[2];
    int16_t normal[3];
    uint8_t light[2];
    uint8_t color[4];
} AtlasAttributes;

typedef struct AtlasVertex {
    float position[3];
    AtlasAttributes attributes;
} AtlasVertex;

typedef struct ChunkUpload {
    void *data;
    bool atlas;
} ChunkUpload;

typedef struct MeshJob {
    bool inUse;
    bool running;
    bool done;
    bool queued;
    bool completionQueued;
    bool priority;
    bool preload;
    int slotIndex;
    int cx;
    int cz;
    int sectionY;
    ChunkLodLevel lod;
    uint32_t natureSeed;
    uint32_t sectionStamp;
    uint32_t chunkGeneration;
    uint64_t queueSequence;
    double submittedAtMs;
    double startedAtMs;
    double completedAtMs;
    bool spherical;
    bool cubeGrid;
    SurfaceCubeChunkKey cubeKey;
    uint64_t cubeWorldGeneration;
    SurfaceAddress surfaceAddress;
    SurfaceChunkKey surfaceKey;
    int surfaceMapOriginX;
    int surfaceMapOriginZ;
    unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    unsigned char waterVolumes[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    SurfaceBoundarySnapshot boundary;
    FloraStructureInstance floraStructures[MAX_CHUNK_FLORA_STRUCTURES];
    int floraStructureCount;
    int nearbyIndices[MAX_TORCH_LIGHTS];
    int nearbyCount;
    Mesh mesh;
    Mesh waterMesh;
    Mesh floraMesh;
    Mesh lodFloraMesh;
    ChunkUpload solidUpload, waterUpload, floraUpload;
    FloraVisualInstance *floraInstances;
    int floraInstanceCount;
    bool hasMesh;
    unsigned char buriedEdges;
    bool hasWaterMesh;
    bool hasFloraMesh;
    bool hasLodFloraMesh;
} MeshJob;

struct CubeCoverageStatus;
bool DeferCubeLodUpload(const MeshJob *job, const struct CubeCoverageStatus *coverage,
                       double spentMs);

typedef struct ChunkStreamingFocus {
    int currentCx;
    int currentCz;
    int predictedCx;
    int predictedCz;
    int renderDistance;
    int preloadTargetCount;
} ChunkStreamingFocus;

typedef struct MeshPendingLookup {
    int slots[MESH_PENDING_LOOKUP_CAPACITY];
    int ys[MESH_PENDING_LOOKUP_CAPACITY];
    ChunkLodLevel lods[MESH_PENDING_LOOKUP_CAPACITY];
    bool used[MESH_PENDING_LOOKUP_CAPACITY];
} MeshPendingLookup;

typedef struct ChunkMeshEmitter {
    Mesh *mesh;
    int vertexIndex;
    int vertexCapacity;
    bool dynamicCapacity;
    bool failed;
} ChunkMeshEmitter;

extern ChunkGenJob chunkGenJobs[MAX_CHUNK_GEN_JOBS];
extern Chunk chunks[MAX_ACTIVE_CHUNKS];
extern Texture2D blockAtlas;
extern int renderDistanceChunks;
extern pthread_mutex_t genMutex;
extern pthread_cond_t genCond;
extern pthread_cond_t genCompletionCond;
extern pthread_t genThreads[MAX_CHUNK_WORKER_THREADS];
extern bool genShutdown;
extern unsigned int genWorkerThreadsConfigured;
extern unsigned int genWorkerThreadsStarted;
extern unsigned int genWorkerThreadsActive;
extern ChunkStreamingStats streamingStats;
extern uint64_t chunkDiagnosticsCaptureSequence;
extern MeshJob meshJobs[MAX_MESH_JOBS];
extern ChunkStreamingFocus chunkStreamingFocus;
extern ChunkTaskQueue generationTaskQueue;
extern ChunkTaskQueue generationDoneQueue;
extern ChunkTaskQueue meshTaskQueue;
extern ChunkTaskQueue meshDoneQueue;

void ChunkIndexReset(void);
void ChunkIndexInsert(const Chunk *chunk);
void ChunkIndexRemove(const Chunk *chunk);
Chunk *ChunkIndexFindSurface(SurfaceChunkKey key);
Chunk *ChunkIndexFindFlat(int cx, int cz);
Chunk *ChunkIndexFindCube(SurfaceCubeChunkKey key);
void ChunkTaskQueueReset(ChunkTaskQueue *queue);
bool ChunkTaskQueuePush(ChunkTaskQueue *queue, int lane,
                        int slotIndex, uint64_t sequence);
bool ChunkTaskQueuePushOrdered(ChunkTaskQueue *queue, int lane,
                               int slotIndex, uint64_t sequence);
bool ChunkTaskQueuePop(ChunkTaskQueue *queue, int *slotIndex,
                       uint64_t *sequence);
bool ChunkTaskQueuePeek(const ChunkTaskQueue *queue, int *slotIndex,
                        uint64_t *sequence);
void ChunkTaskQueueRemove(ChunkTaskQueue *queue, int slotIndex,
                          uint64_t sequence);
bool ChunkTaskQueueHasPending(const ChunkTaskQueue *queue);
bool ChunkTaskQueueHasLane(const ChunkTaskQueue *queue, int lane);

double ChunkNowMs(void);
double ChunkThreadCpuNowMs(void);
bool ChunkStreamingPositionIsValid(Vector3 position);
bool NegativeTerrainSectionOutsideWindow(int sectionY, int playerSectionY);
int ChunkSectionLowerBound(const Chunk *chunk, int sectionY);
int ResolvedTerrainSectionLowerBound(const Chunk *chunk, int sectionY);
void ClearSectionFloraRuntime(ChunkSection *section);
bool ApplyCubeFloraWind(Mesh *mesh, const Vector3 *rest,
                        const FloraVisualInstance *instance, float sway, float angle);
void InitializeFloraTargets(
    ChunkSection *section, const FloraVisualInstance *sourceInstances,
    int sourceInstanceCount);
void FreeChunkSectionStorage(ChunkSection *section);
void *PackChunkVertices(const Mesh *mesh, bool wind);
ChunkUpload PackChunkMesh(const Mesh *mesh, bool wind);
void PackCubeMeshJob(MeshJob *job);
void FreeMeshJobUploads(MeshJob *job);
uint8_t ReplaceChunkModel(Model *model, bool *hasModel, Mesh *mesh, bool hasMesh,
                       bool dynamic, const ChunkUpload *upload, bool keepGeometry);
void MarkSectionDirty(ChunkSection *section);
bool ChunksRebuildDirtySectionMesh(Chunk *chunk, ChunkSection *section);
void *ChunkGenWorker(void *arg);
void GenerateChunkJobPayload(ChunkGenJob *job, bool preload);
void FreeChunkGenJobResult(ChunkGenJob *job);
void ReleaseChunkGenJob(ChunkGenJob *job);
void CompleteChunkGenJob(ChunkGenJob *job);
bool PublishTerrainSection(Chunk *chunk, int sectionY);

// Captured once, after generating the full exposed surface, trees and buildings.
// Only bounds unmodified terrain. Reads must still prefer live cells and edits.
static inline bool ChunkAboveCubeShell(const Chunk *chunk, int sectionY)
{
    return chunk && chunk->cubeGrid && chunk->loaded && chunk->cubeShellCount > 0 &&
           sectionY > chunk->cubeShellYs[chunk->cubeShellCount - 1];
}
bool ChunkGenJobTargetMatchesChunk(const ChunkGenJob *job, const Chunk *chunk);
// Consumes a prepared cube job only on success; caller owns it on failure.
bool QueueCubeChunkGenJob(ChunkGenJob *prepared, Chunk *destination);
int ScheduleNearbyTerrainSections(
    const ChunkStreamingRequest *request,
    const ChunkStreamingFocus *focus);
void UpdateQueuePeaksLocked(void);
ChunkLodStats ChunksGetLodStatsLocked(void);
void ChunkDiagnosticsRecordReason(const char *reason);
void ChunkDiagnosticsRecordReasonLocked(const char *reason);
/* Publish the last scheduler event without touching the queue-full counters. Use
 * this for observations and test fixtures; the counting entry points mean "a
 * submission was refused". */
void ChunkDiagnosticsNoteReason(const char *reason);
void ChunkDiagnosticsNoteReasonLocked(const char *reason);
void ChunkDiagnosticsRecordReasonAtLocked(const char *reason, int cx,
                                          int sectionY, int cz,
                                          bool hasSection);
void ChunkDiagnosticsRecordReasonAt(const char *reason, int cx,
                                    int sectionY, int cz, bool hasSection);
void ChunkDiagnosticsResetReasonLocked(void);
void MarkGeneratedSectionAndNeighborsDirty(Chunk *chunk, int sectionY);
void MarkCubeColumnBoundariesChanged(Chunk *chunk);
ChunkLodLevel ChunkLodSanitize(ChunkLodLevel lod);
bool ChunkSectionLodReady(const ChunkSection *section, ChunkLodLevel lod);
void ChunkReleaseExactModels(ChunkSection *section);
void ChunkReleaseCoarseModels(ChunkSection *section);
void ChunkRefreshActiveLod(Chunk *chunk);
bool MeshPendingLookupVisit(MeshPendingLookup *lookup, int slot, int y,
                            ChunkLodLevel lod, bool insert);
void ChunksUpdateLodTargets(Vector3 focusPosition, bool coarseAllowed);
void ChunksResetLodState(void);
void ChunksResetCubeCoverage(void);
void RebuildChunkSectionMeshSync(Chunk *chunk, ChunkSection *section);
int CancelDistantNegativeSectionJobs(int playerSectionY);
int PruneDistantNegativeTerrainSections(int playerSectionY);
void ChunkForgetTerrainSectionResolved(Chunk *chunk, int sectionY);
bool ChunkRemoveTerrainSection(Chunk *chunk, int sectionY);
void PruneCubeTerrainSections(int playerSectionY);
bool HasPendingMeshJob(void);
bool HasPendingPriorityMeshJob(void);
MeshJob *NextPendingMeshJob(void);
MeshJob *TakePendingMeshJob(void);
int MeshQueueLane(const MeshJob *job);
void FreeMeshData(Mesh *mesh);
void ChunkMeshWorkerScratchBegin(void);
void ChunkMeshWorkerScratchEnd(void);
void ChunkMeshWorkerScratchShutdown(void);
bool ChunkMeshWorkerScratchIsActive(void);
bool ChunkMeshWorkerScratchAcquireMesh(Mesh *mesh, int vertexCapacity);
void ChunkMeshWorkerScratchReleaseMesh(Mesh *mesh, int vertexCapacity);
void ChunkGreedyMeshWorkerScratchShutdown(void);
void ChunkFloraWorkerScratchShutdown(void);
void LocalizeChunkMeshData(Mesh *mesh, int chunkX, int chunkZ);
void LocalizeChunkFloraInstances(FloraVisualInstance *instances, int count,
                                 int chunkX, int chunkZ);
void CurveChunkMeshData(Mesh *mesh, int chunkX, int chunkZ, int sectionY,
                        uint32_t bodyId, int mapOriginX, int mapOriginZ);
void CurveChunkFloraInstances(
    FloraVisualInstance *instances, int count, int chunkX, int chunkZ,
    int sectionY, uint32_t bodyId, int mapOriginX, int mapOriginZ);
bool MergeMeshData(Mesh *target, Mesh *source);
bool BuildSurfaceWaterMeshDataWithSnapshot(
    const unsigned short (*blocks)[CHUNK_SIZE],
    const unsigned char *waterVolumes, int height, int layerY,
    int chunkX, int chunkZ, const int faces[6][3],
    const int *nearbyTorchIndices, int nearbyTorchCount,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh);
typedef struct FloraStructureOwners {
    int16_t cells[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE];
    bool hasWood[MAX_CHUNK_FLORA_STRUCTURES];
    bool hasLeaves[MAX_CHUNK_FLORA_STRUCTURES];
} FloraStructureOwners;

bool AppendHomeTreeWood(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY,
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const FloraStructureInstance *trees, int count, const FloraStructureOwners *owners);
void FloraStructureOwnersBuild(
    FloraStructureOwners *owners,
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount);
bool BuildChunkSurfaceSolidMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, int greedyMaxSpan,
    const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh);
void CopyBlocksWithoutFloraStructures(
    unsigned short destination[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                             [CHUNK_SIZE],
    const unsigned short source[CHUNK_SIZE][SURFACE_SECTION_HEIGHT]
                         [CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount);
bool BuildChunkLodHeightfieldMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh);
bool BuildChunkLodWaterHeightfieldMeshData(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char waterVolumes[CHUNK_SIZE]
                                    [SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceBoundarySnapshot *boundary, Mesh *outMesh);
int AppendHomeNature(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY,
                     uint32_t seed, const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
                     const unsigned char *volumes, const SurfaceBoundarySnapshot *boundary);
void CopyMeshJobCells(MeshJob *job, const ChunkSection *section);
void BuildMeshJobPayload(MeshJob *job);
bool BuildChunkSurfaceWaterMeshDataWithSnapshot(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned char *waterVolumes, int layerY, int chunkX, int chunkZ,
    const SurfaceCubeChunkKey *cubeKey,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh);
void CopyBlocksWithoutFloraStructureOwners(
    unsigned short destination[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const unsigned short source[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    const FloraStructureOwners *owners);
bool BuildChunkFloraMeshDataFromSnapshot(
    const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
    int layerY, int chunkX, int chunkZ,
    const FloraStructureOwners *owners,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh,
    FloraVisualInstance **outInstances, int *outInstanceCount);
bool BuildChunkLodFloraMeshData(
    int layerY, int chunkX, int chunkZ, ChunkLodLevel lod,
    const SurfaceCubeChunkKey *cubeKey, const FloraStructureOwners *owners,
    const FloraStructureInstance *structures, int structureCount,
    const int faces[6][3], const SurfaceBoundarySnapshot *boundary,
    Mesh *outMesh);
bool BuildChunkMeshData(const ChunkMeshBuildRequest *request, Mesh *outMesh);
void CaptureSurfaceBoundary(SurfaceBoundarySnapshot *snapshot,
                            int chunkX, int chunkZ, int sectionY);
typedef const Chunk *(*CubeBoundaryLookup)(SurfaceCubeChunkKey key);
void CaptureCubeBoundaryFrom(SurfaceBoundarySnapshot *snapshot, SurfaceCubeChunkKey key,
                             int sectionY, ChunkLodLevel lod, CubeBoundaryLookup lookup);
void CaptureCubeBoundary(SurfaceBoundarySnapshot *snapshot,
                          SurfaceCubeChunkKey key, int sectionY, ChunkLodLevel lod);
void CurveCubeMeshData(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY);
void CurveCubeFloraInstances(FloraVisualInstance *instances, int count,
                             SurfaceCubeChunkKey key, int sectionY);
bool SurfaceBoundaryBlockAt(const SurfaceBoundarySnapshot *snapshot,
                            int lx, int y, int lz, BlockType *outBlock);
bool SurfaceBoundaryCellAt(const SurfaceBoundarySnapshot *snapshot,
                           int lx, int y, int lz, BlockType *outBlock,
                           unsigned char *outVolume);
Color ShadeColor(Color color, float brightness);
void AddMeshFaceLighting(ChunkMeshEmitter *emitter,
                         Vector3 corners[6], Vector3 normal,
                         Vector2 uvs[6], Color color,
                         const float ambientOcclusion[6],
                         float localLight);
void AddPlantMesh(ChunkMeshEmitter *emitter, int x, int y, int z,
                  BlockType type, float extraLight);
void CountMeshFace(ChunkMeshEmitter *emitter);
bool ChunkFaceIsVisibleWithSnapshot(
    const unsigned short (*blocks)[CHUNK_SIZE], int height, int layerY,
    int chunkX, int chunkZ, const SurfaceBoundarySnapshot *boundary,
    int lx, int y, int lz, int nx, int ny, int nz);
float BlockCornerAmbientOcclusion(
    const unsigned short (*blocks)[CHUNK_SIZE], int height, int layerY,
    int chunkX, int chunkZ, const SurfaceBoundarySnapshot *boundary,
    int x, int y, int z, Vector3 normal, Vector3 corner);
bool BlockUsesGreedyCubeMesh(BlockType type);
void GreedyFaceGeometry(int face, int x, int y, int z, int width, int height,
                        Vector3 corners[6], Vector3 *normal);
void EmitGreedyCubeFaces(
    ChunkMeshEmitter *emitter,
    const unsigned short (*blocks)[CHUNK_SIZE], int height, int layerY,
    int chunkX, int chunkZ, const SurfaceBoundarySnapshot *boundary,
    const int faces[6][3], const int *nearbyTorchIndices,
    int nearbyTorchCount, int maximumSpan);

#endif
