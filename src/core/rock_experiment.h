#ifndef VOXELCRAFT_ROCK_EXPERIMENT_H
#define VOXELCRAFT_ROCK_EXPERIMENT_H

#include <stdbool.h>

typedef enum MicroView {
    MICRO_FINAL, MICRO_NORMAL, MICRO_DEPTH, MICRO_STEPS, MICRO_MASK
} MicroView;

typedef struct RockExperiment {
    float x, y, z, size;
    int resolution, count;
    bool traverse, timed, lod;
    MicroView view;
} RockExperiment;

#endif
