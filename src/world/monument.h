#ifndef VOXELCRAFT_MONUMENT_H
#define VOXELCRAFT_MONUMENT_H

#include "world/surface_pose.h"

// Homeworld relics are fixed in the body frame. All distances in a site's
// orthonormal frame are physical metres, including across cube face seams.
enum { MONUMENT_CAPACITY = 24, MONUMENT_SUPPORTS = 17, MONUMENT_ORBIT = 46080 };

typedef enum MonumentKind {
    MONUMENT_RING,
    MONUMENT_VIADUCT,
    MONUMENT_FOUNDRY,
    MONUMENT_MACHINE,
    MONUMENT_WRECK,
    MONUMENT_CITADEL,
    MONUMENT_SPIRE,
    MONUMENT_KIND_COUNT,
    MONUMENT_ARC // derived from the tower, never a separate survey entry
} MonumentKind;

typedef struct MonumentSite {
    MonumentKind kind;
    uint32_t key;
    SurfaceBasis frame;       // origin at deck centre, +z into the building
    SurfaceAddress anchor;    // natural ground below the origin
    float datum;              // radial height of origin
    float span;               // full width along x
    float bed[MONUMENT_SUPPORTS]; // contact heights relative to the deck
    SurfaceAddress approach;  // wooded approach on the -z side of a ring
    float approachDistance;
    bool traffic;             // clear path for a maintenance convoy
} MonumentSite;

typedef struct MonumentAtlas {
    uint32_t seed;
    int count;
    MonumentSite sites[MONUMENT_CAPACITY];
} MonumentAtlas;

const char *MonumentName(MonumentKind kind);
const MonumentSite *MonumentFind(const MonumentAtlas *atlas, const char *name, int ordinal);
// Positions are local metres. Convert the look direction into the observer's
// own tangent frame, since a site's up axis is unsuitable kilometres away.
bool MonumentView(const MonumentSite *site, Vector3 from, Vector3 to,
                  SurfacePose *pose, double *yaw);

#endif
