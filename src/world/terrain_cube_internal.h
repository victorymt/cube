#ifndef VOXELCRAFT_TERRAIN_CUBE_INTERNAL_H
#define VOXELCRAFT_TERRAIN_CUBE_INTERNAL_H

#include "world/terrain_cube.h"

/* One chunk's columns, sampled once and reused by every stage of one job.
 *
 * A section job runs three stages that each walk the same 1024 columns: the base
 * template, the ground-cover pass and the section-coverage sweep. Sampling is a
 * pure function of the immutable context plus the face cell, so priming the block
 * once per job turns those repeated 1024-column sweeps into array reads. Measured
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

#endif
