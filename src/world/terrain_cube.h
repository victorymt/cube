#ifndef VOXELCRAFT_TERRAIN_CUBE_H
#define VOXELCRAFT_TERRAIN_CUBE_H

#include "world/terrain.h"
#include "world/world_surface_snapshot.h"
#include "world/surface_cube.h"
#include "world/surface_pose.h"

#define TERRAIN_GENERATION_CUBE 20u
// Signed metres on the reference sphere. Leave room above natural summits
// for ice, vegetation, structures and flight. Legacy planets keep their own band.
#define TERRAIN_CUBE_MIN_RADIAL SURFACE_MIN_Y
#define TERRAIN_CUBE_GROUND_CEILING 10240

typedef struct TerrainCubeContext TerrainCubeContext;
typedef struct TerrainCubeColumn {
    const TerrainCubeContext *owner;
    SurfaceAddress address;
    Vector3 direction;
    SurfaceTerrainSample terrain;
    PlanetSurfaceSample planet;
    uint64_t generation;
} TerrainCubeColumn;

// Creates an independent immutable snapshot and atlas. Retain before handing
// to a worker; release its reference on every completion/cancellation path.
// Sampling never consults the currently installed world. Historical memoization
// depends only on the copied immutable inputs and cannot change sample results.
TerrainCubeContext *TerrainCubeContextCreate(const WorldSurfaceSnapshot *snapshot,
                                             TerrainMode mode, uint64_t generation);
TerrainCubeContext *TerrainCubeContextRetain(TerrainCubeContext *context);
void TerrainCubeContextRelease(TerrainCubeContext *context);
const WorldSurfaceSnapshot *TerrainCubeContextSnapshot(const TerrainCubeContext *context);
uint64_t TerrainCubeContextGeneration(const TerrainCubeContext *context);
TerrainMode TerrainCubeContextMode(const TerrainCubeContext *context);
bool TerrainCubeSampleColumn(const TerrainCubeContext *context,
                              SurfaceAddress address, TerrainCubeColumn *outColumn);
// Distant rendering only. The address identifies the chosen sample inside
// the footprint. This leaves the single-cell physics and edit data intact.
bool TerrainCubeSampleColumnAtStep(const TerrainCubeContext *context,
                                    SurfaceAddress address, int step, TerrainCubeColumn *outColumn);
bool TerrainCubeBlock(const TerrainCubeContext *context, const TerrainCubeColumn *column,
                       int radial, BlockType *outBlock);
bool TerrainCubeGenerateSection(const TerrainCubeContext *context,
                                 SurfaceCubeChunkKey key, int sectionY,
                                 unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE]);
// Synchronous clearance check for shortlisted new-world spawn sites.
bool TerrainCubeSpawnClear(const TerrainCubeContext *context, SurfaceAddress ground);
// Validate a level way out of the forest, including overhead clearance at 10 m.
bool TerrainCubeTrailClear(const TerrainCubeContext *context, const SurfaceBasis *eye,
                           float yaw, int ground);

// Staging-chunk adapters. A new column contains sections around the ground
// and liquid surfaces; deeper sections are generated explicitly on demand.
// Callers must discard failed staging results, and apply edits after success.
bool TerrainCubeGenerateChunk(const TerrainCubeContext *context,
                              SurfaceCubeChunkKey key, Chunk *staging);
bool TerrainCubeGenerateChunkSection(const TerrainCubeContext *context,
                                     Chunk *staging, int sectionY);
// Attaches one retained immutable input to an unqueued job. On failure the
// job is unchanged. The scheduler releases this reference after completion,
// rejection, cancellation, or submission failure.
bool TerrainCubePrepareJob(TerrainCubeContext *context,
                           SurfaceCubeChunkKey key, ChunkGenJob *job);

#endif
