#ifndef VOXELCRAFT_TERRAIN_CUBE_INTERNAL_H
#define VOXELCRAFT_TERRAIN_CUBE_INTERNAL_H

#include "world/terrain_cube.h"

// Stable across processes and independent of the snapshot's lifetime.
uint64_t TerrainCubeContextSampleIdentity(const TerrainCubeContext *context);

/* One chunk's columns, sampled once and reused by every stage of one job.
 *
 * A column job runs three stages that each walk the same 256 columns: the base
 * template, the ground-cover pass and the section-coverage sweep. Sampling is a
 * pure function of the immutable context plus the face cell, so priming the block
 * once per job turns those repeated 256-column sweeps into array reads. Measured
 * on the section path this removed 9.6 of 10.6 sweeps per chunk.
 *
 * Priming is explicit, never implicit: a caller that samples one lone column must
 * not pay for a whole block. TerrainCubeColumnsPrime() fills and installs the
 * block; every later TerrainCubeSampleColumn() on this thread whose address falls
 * in that chunk is served from it, whatever module it comes from. The block is
 * per-thread, so a worker never reads another worker's columns.
 *
 * The block is keyed on every input that can change a sample: the context
 * instance (immutable, retained for the job's lifetime), its generation, mode and
 * seed. A reload or a different body therefore cannot reuse an entry. Callers
 * must call TerrainCubeColumnsDrop() when the job ends so a finished job's block
 * does not pin 320 KB on an idle worker. */
bool TerrainCubeColumnsPrime(const TerrainCubeContext *context, SurfaceCubeChunkKey key);
void TerrainCubeColumnsDrop(void);

// Extra visibility spans only. This never overrides generated voxel contents.
bool TerrainCubeCliffPassages(const TerrainCubeContext *terrain, const TerrainCubeColumn *column,
                              int step, TerrainLayers *layers);

typedef struct RockColumn {
    int top, liquid;
    TerrainLayers layers;
    bool river, chamber;
} RockColumn;

// Mark the sections needed for one local wall and its cross-chunk halo.
void TerrainCubeExposeSides(bool *sections, const RockColumn *c, const RockColumn *n,
                            bool shared, bool deep);

#endif
