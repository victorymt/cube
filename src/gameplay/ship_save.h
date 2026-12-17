#ifndef VOXELCRAFT_SHIP_SAVE_H
#define VOXELCRAFT_SHIP_SAVE_H

#include "world/landed_hull.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// Decoded V32 data. Reading this record leaves the pilot and parked hull
// untouched until the caller accepts the entire save.
typedef struct ShipSaveRecord {
    LandedHull hull;
    double travelled;
    float fuel, speed;
    uint32_t contacts, waits;
    uint8_t flags;
} ShipSaveRecord;

bool ShipReadState(FILE *file, ShipSaveRecord *out);
void ShipInstallState(const ShipSaveRecord *record);

#endif
