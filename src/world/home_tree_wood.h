#ifndef VOXELCRAFT_HOME_TREE_WOOD_H
#define VOXELCRAFT_HOME_TREE_WOOD_H

#include "world/flora_types.h"
#include "world/subvoxel_scene.h"

/* A log remains the addressable unit of chopping, inventory and saves. Its
 * physical material is sampled on a tangent grid centred at the root. */
typedef bool (*HomeTreeHasLog)(void *context, SurfaceAddress cell);
typedef struct HomeTreeWood {
    SubvoxelScene scene;
    SubvoxelVolume *volume;
    SurfaceAddress root;
    SurfaceAddress branches[96];
    unsigned branchCount;
} HomeTreeWood;

typedef struct HomeTreeProfile {
    int trunkHeight, crownBase, shoulder;
    double radius, footRadius, tipRadius; /* physical blocks */
} HomeTreeProfile;

typedef struct HomeTreeTier {
    int bottom, top, halfU, halfV; /* inclusive heights relative to root */
} HomeTreeTier;
int HomeTreeCrown(int taxon, uint32_t hash, int height, int width, int depth, HomeTreeTier tiers[3]);
HomeTreeProfile HomeTreeProfileFor(int taxon, uint32_t hash, int height);
bool HomeTreeFrame(SurfaceAddress root, SubvoxelScene *scene);
bool HomeTreeWoodBuild(HomeTreeWood *wood, const FloraStructureInstance *tree, HomeTreeHasLog hasLog,
                       void *context);
bool HomeTreeLogAt(const HomeTreeWood *wood, SubvoxelHit hit, SurfaceAddress *cell);
#endif
