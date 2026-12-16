#ifndef VOXELCRAFT_MONUMENT_SHAPE_H
#define VOXELCRAFT_MONUMENT_SHAPE_H

#include "world/monument.h"

// A shape is temporary. Build it for an upload or for a nearby collision
// query, then reuse the same storage for another site. No surface columns
// are allocated for the air between girders.
enum { MONUMENT_PART_LIMIT = 6144, MONUMENT_GROUP_LIMIT = 256, MONUMENT_SECTORS = 128 };

typedef enum MonumentFinish {
    RELIC_BASALT, RELIC_IRON, RELIC_ARMOUR, RELIC_PORCELAIN,
    RELIC_COPPER, RELIC_OXIDE, RELIC_BRASS, RELIC_LIGHT,
    RELIC_AMBER, RELIC_SNOW, RELIC_MOSS, RELIC_FINISH_COUNT
} MonumentFinish;

typedef enum MonumentDetail {
    RELIC_OUTLINE, RELIC_FRAME, RELIC_WALK, RELIC_LEVELS
} MonumentDetail;

typedef struct MonumentPart {
    Vector3 centre, half;
    float cosine, sine;  // rotation in the local X/Y plane
    unsigned char finish, detail;
} MonumentPart;

typedef struct MonumentGroup {
    Vector3 low, high;
    int first, count;
} MonumentGroup;

typedef struct MonumentShape {
    int count, groups;
    bool overflow;
    MonumentGroup bounds;
    MonumentGroup group[MONUMENT_GROUP_LIMIT];
    MonumentPart part[MONUMENT_PART_LIMIT];
} MonumentShape;

bool MonumentBuild(const MonumentSite *site, MonumentShape *shape);
bool MonumentOrbitSector(const MonumentSite *spire, int sector, MonumentSite *out);
float MonumentReach(const MonumentSite *site);
bool MonumentSweep(const MonumentAtlas *atlas, const SurfacePose *feet,
                   Vector3 half, Vector3 delta, double *fraction);
bool MonumentRay(const MonumentAtlas *atlas, SurfaceVector origin, SurfaceVector direction,
                 double length, double *distance);
bool MonumentContains(const MonumentAtlas *atlas, SurfaceVector point);

#endif
