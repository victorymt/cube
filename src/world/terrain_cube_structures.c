#include "world/terrain_cube_structures.h"
#include "world/cga_voxel.h"
#include "world/surface_pose.h"

#include <math.h>
#include <stdlib.h>

enum {
    SITE_SPACING = 64,
    LAST_SITE = SURFACE_FACE_BLOCKS / SITE_SPACING,
    SMALL_REACH = 19, /* longest mine branch */
    COURTYARD_REACH = 50 /* half the 101-cell courtyard */
};

static int Min(int a, int b) { return a < b ? a : b; }
static int Max(int a, int b) { return a > b ? a : b; }

/* A target chunk unfolded onto a possible anchor face. Its two integer
 * unit vectors are an orthonormal basis, including reversed seams. */
typedef struct SiteChart {
    SurfaceFace face;
    int x, z;
    int ux, uz, vx, vz;
} SiteChart;

static int EdgeU(SurfaceCubeEdge edge)
{
    return (edge == SURFACE_CUBE_U_PLUS) - (edge == SURFACE_CUBE_U_MINUS);
}

static int EdgeV(SurfaceCubeEdge edge)
{
    return (edge == SURFACE_CUBE_V_PLUS) - (edge == SURFACE_CUBE_V_MINUS);
}

static bool UnfoldChunk(SurfaceAddress origin, SurfaceCubeEdge edge, SiteChart *out)
{
    SurfaceAddress rim = origin;
    int end = (edge & 1) ? SURFACE_FACE_BLOCKS - 1 : 0;
    if (edge < 2) rim.u = end;
    else rim.v = end;
    SurfaceAddress next;
    SurfaceCubeEdge back, u, v;
    if (!SurfaceCubeCellNeighbor(rim, edge, &next, &back) ||
        !SurfaceCubeTransportEdge(rim, edge, SURFACE_CUBE_U_PLUS, &u) ||
        !SurfaceCubeTransportEdge(rim, edge, SURFACE_CUBE_V_PLUS, &v)) return false;
    int distance = 1 + abs(origin.u - rim.u) + abs(origin.v - rim.v);
    *out = (SiteChart){next.face, next.u + distance * EdgeU(back),
        next.v + distance * EdgeV(back), EdgeU(u), EdgeV(u), EdgeU(v), EdgeV(v)};
    return true;
}

static int SiteCoordinate(int index)
{
    int inward = Min(index, LAST_SITE - index);
    /* Give a 50-cell courtyard and the nearest 19-cell shaft distinct
     * footprints while keeping one site per 64 cells on average. Mirror
     * the lattice so both orientations along a seam agree on its sites. */
    int offset = inward % 5 == 1 ? 8 : inward % 5 == 4 ? -8 : 0;
    int cell = inward * SITE_SPACING + offset;
    return index <= LAST_SITE / 2 ? cell : SURFACE_FACE_BLOCKS - 1 - cell;
}

static bool BoundaryIndex(int index) { return index == 0 || index == LAST_SITE; }

static bool OwnsSite(SurfaceAddress root, int i, int j)
{
    /* A seam vertex belongs to the lowest of its two (corner: three)
     * incident face IDs, independently of chunk order. */
    SurfaceAddress other;
    if (BoundaryIndex(i) &&
        (!SurfaceCubeCellNeighbor(root, i ? SURFACE_CUBE_U_PLUS : SURFACE_CUBE_U_MINUS,
                                  &other, NULL) || other.face < root.face)) return false;
    if (BoundaryIndex(j) &&
        (!SurfaceCubeCellNeighbor(root, j ? SURFACE_CUBE_V_PLUS : SURFACE_CUBE_V_MINUS,
                                  &other, NULL) || other.face < root.face)) return false;
    return true;
}

typedef struct SiteTerrain {
    const TerrainCubeContext *context;
    SurfaceAddress root;
    bool failed;
} SiteTerrain;

static bool SampleSite(void *opaque, int x, int z, TerrainMode mode, CgaTerrainSample *out)
{
    (void)mode;
    SiteTerrain *site = opaque;
    SurfaceAddress cell = site->root;
    cell.u += x;
    cell.v += z;
    TerrainCubeColumn column;
    if ((!SurfaceAddressIsValid(cell) &&
         !SurfaceCellOffset(site->root, x, z, 0, &cell)) ||
        !TerrainCubeSampleColumn(site->context, cell, &column)) {
        site->failed = true;
        return false;
    }
    // Surface houses and courtyards need a dry footprint, including the
    // apron. Decline a wet sample as an unsuitable site, not a failed job.
    const SurfaceTerrainSample *terrain = &column.terrain;
    if (terrain->landform.hasWater || terrain->bathymetry.waterDepth > 0) {
        if (x || z) return false;
        // CgaPlanCubeSite still plans buried passages at this root.
        *out = (CgaTerrainSample){0, BIOME_PLAINS};
        return true;
    }
    *out = (CgaTerrainSample){(int)lroundf(terrain->elevation), terrain->biome};
    return true;
}

typedef struct SiteTarget {
    SurfaceAddress origin;
    int minY, maxY;
    TerrainCubeStructureWriter write;
    void *data;
} SiteTarget;

/* A chunk at a seam and a courtyard of 101 cells share their sites: one
 * courtyard site is planned once by every chunk it reaches and once more per
 * height section, which made the section path 3.65 times the whole-column cost.
 * Planning is a pure function of the immutable context plus the site, so its
 * result is cached per worker thread. Only the feature list is cached; expansion
 * is cheap and stays per visit. */
enum {
    SITE_PLAN_CACHE_ENTRIES = 192,
    SITE_PLAN_CACHE_FEATURES = 8 /* larger plans are simply not cached */
};

typedef struct SitePlanEntry {
    uint64_t generation;
    uint32_t seed;
    int kind;
    int bodyId;
    int face;
    int u, v;
    bool valid;
    bool courtyard;
    bool ruins;
    bool failed;
    size_t featureCount;
    CgaFeature features[SITE_PLAN_CACHE_FEATURES];
} SitePlanEntry;

static _Thread_local SitePlanEntry sitePlanCache[SITE_PLAN_CACHE_ENTRIES];
static _Thread_local unsigned sitePlanCacheNext;

static SitePlanEntry *SitePlanCacheFind(const TerrainCubeContext *context,
                                        SurfaceAddress root, bool courtyard,
                                        bool ruins)
{
    uint64_t generation = TerrainCubeContextGeneration(context);
    int bodyId = root.bodyId;
    int face = root.face;
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    uint32_t seed = snapshot->context.seed;
    int kind = (int)snapshot->context.kind;
    for (int i = 0; i < SITE_PLAN_CACHE_ENTRIES; i++) {
        SitePlanEntry *entry = &sitePlanCache[i];
        if (!entry->valid || entry->generation != generation ||
            entry->seed != seed || entry->kind != kind ||
            entry->bodyId != bodyId || entry->face != face ||
            entry->u != root.u || entry->v != root.v ||
            entry->courtyard != courtyard || entry->ruins != ruins) continue;
        return entry;
    }
    return NULL;
}

static SitePlanEntry *SitePlanCacheTake(const TerrainCubeContext *context,
                                        SurfaceAddress root, bool courtyard,
                                        bool ruins)
{
    SitePlanEntry *entry = &sitePlanCache[
        sitePlanCacheNext++ % SITE_PLAN_CACHE_ENTRIES];
    const WorldSurfaceSnapshot *snapshot = TerrainCubeContextSnapshot(context);
    *entry = (SitePlanEntry){
        .generation = TerrainCubeContextGeneration(context),
        .seed = snapshot->context.seed,
        .kind = (int)snapshot->context.kind,
        .bodyId = root.bodyId,
        .face = root.face,
        .u = root.u,
        .v = root.v,
        .courtyard = courtyard,
        .ruins = ruins,
        .valid = true
    };
    return entry;
}

/* Plans one site, reusing a cached result when this worker already planned it.
 * Returns false only when the terrain sample itself failed. */
static bool PlanSite(CgaWorkspace *workspace, const TerrainCubeContext *context,
                     SurfaceAddress root, bool courtyard, bool ruins,
                     SiteTerrain *site)
{
    SitePlanEntry *cached = SitePlanCacheFind(context, root, courtyard, ruins);
    if (cached) {
        if (cached->failed) return false;
        workspace->featureCount = cached->featureCount;
        workspace->opCount = 0;
        workspace->overflow = false;
        for (size_t i = 0; i < cached->featureCount; i++)
            workspace->features[i] = cached->features[i];
        return true;
    }
    site->failed = false;
    bool planned = CgaPlanCubeSite(workspace, root,
                                   TerrainCubeContextSnapshot(context)->context.seed,
                                   courtyard, ruins, TerrainCubeContextMode(context),
                                   SampleSite, site);
    if (site->failed) {
        SitePlanEntry *entry = SitePlanCacheTake(context, root, courtyard, ruins);
        entry->failed = true;
        return false;
    }
    if (!planned) return false;
    if (workspace->featureCount <= SITE_PLAN_CACHE_FEATURES) {
        SitePlanEntry *entry = SitePlanCacheTake(context, root, courtyard, ruins);
        entry->featureCount = workspace->featureCount;
        for (size_t i = 0; i < workspace->featureCount; i++)
            entry->features[i] = workspace->features[i];
    }
    return true;
}

static bool VisitChart(const TerrainCubeContext *context, SiteChart chart,
                       const SiteTarget *target)
{
    int endX = chart.x + (CHUNK_SIZE - 1) * (chart.ux + chart.vx);
    int endZ = chart.z + (CHUNK_SIZE - 1) * (chart.uz + chart.vz);
    int x0 = Min(chart.x, endX), x1 = Max(chart.x, endX);
    int z0 = Min(chart.z, endZ), z1 = Max(chart.z, endZ);
    /* The nominal index can shift by up to 20 cells at a corner. */
    int halo = COURTYARD_REACH + SMALL_REACH + 1;
    int i0 = Max(0, (x0 - halo) / SITE_SPACING);
    int i1 = Min(LAST_SITE, (x1 + halo) / SITE_SPACING);
    int j0 = Max(0, (z0 - halo) / SITE_SPACING);
    int j1 = Min(LAST_SITE, (z1 + halo) / SITE_SPACING);
    CgaWorkspace workspace;
    for (int i = i0; i <= i1; i++) for (int j = j0; j <= j1; j++) {
        SurfaceAddress root = {target->origin.bodyId, chart.face, SiteCoordinate(i),
                               SiteCoordinate(j), 0};
        if (!OwnsSite(root, i, j)) continue;
        bool corner = BoundaryIndex(i) && BoundaryIndex(j);
        /* A planar footprint cannot wrap the 270-degree angle at a vertex.
         * Keep small corner sites on one seam, with room for a full branch. */
        if (corner) root.u += i == 0 ? SMALL_REACH : -SMALL_REACH;
        bool courtyard = !corner && Min(i, LAST_SITE - i) % 5 == 0 &&
                                    Min(j, LAST_SITE - j) % 5 == 0;
        int reach = courtyard ? COURTYARD_REACH : SMALL_REACH;
        if (root.u + reach < x0 || root.u - reach > x1 ||
            root.v + reach < z0 || root.v - reach > z1) continue;
        SiteTerrain site = {context, root, false};
        /* A single site that cannot be planned or expanded is a localized
         * degradation: keep the base terrain and omit just that site. Only a
         * failed terrain sample invalidates the whole chunk. */
        if (!PlanSite(&workspace, context, root, courtyard, !(i % 2 || j % 2), &site)) {
            if (site.failed) return false;
            continue;
        }
        if (!workspace.featureCount) continue;
        /* Every feature that survived conflict resolution is built. Surface and
         * underground grammars occupy disjoint height bands at one site, so a
         * house and a mine shaft can both stand there; CgaSortOps keeps the
         * overlapping writes deterministic. */
        bool expanded = true;
        for (size_t f = 0; f < workspace.featureCount && expanded; f++)
            expanded = CgaExpandFeature(&workspace, workspace.features[f]);
        if (!expanded) continue;
        CgaSortOps(&workspace);
        for (size_t k = 0; k < workspace.opCount; k++) {
            const CgaVoxelOp *op = &workspace.ops[k];
            CgaScope s = op->scope;
            int bottom = Max(target->minY, s.minY);
            int top = Min(target->maxY, s.minY + s.sizeY);
            int left = root.u + s.minX, front = root.v + s.minZ;
            for (int x = Max(x0, left); x <= Min(x1, left + s.sizeX - 1); x++) {
                for (int z = Max(z0, front); z <= Min(z1, front + s.sizeZ - 1); z++) {
                    SurfaceAddress cell = target->origin;
                    cell.u += (x - chart.x) * chart.ux + (z - chart.z) * chart.uz;
                    cell.v += (x - chart.x) * chart.vx + (z - chart.z) * chart.vz;
                    for (cell.radial = bottom; cell.radial < top; cell.radial++)
                        if (!target->write(target->data, cell,
                                op->kind == CGA_OP_CARVE ? BLOCK_AIR : op->material)) return false;
                }
            }
        }
    }
    return true;
}

bool TerrainCubeVisitStructures(const TerrainCubeContext *context,
                                SurfaceCubeChunkKey key, int minY, int maxY,
                                TerrainCubeStructureWriter write, void *data)
{
    if (!context || !SurfaceCubeChunkKeyIsValid(key) || minY >= maxY || !write)
        return false;
    if (TerrainCubeContextMode(context) == TERRAIN_FLAT) return true;
    SiteTarget target = {{key.bodyId, key.face, key.u * CHUNK_SIZE, key.v * CHUNK_SIZE, 0},
                         minY, maxY, write, data};
    SiteChart chart = {key.face, target.origin.u, target.origin.v, 1, 0, 0, 1};
    if (!VisitChart(context, chart, &target)) return false;
    const int distances[] = {target.origin.u, SURFACE_FACE_BLOCKS - target.origin.u - CHUNK_SIZE,
                             target.origin.v, SURFACE_FACE_BLOCKS - target.origin.v - CHUNK_SIZE};
    for (int edge = 0; edge < 4; edge++) {
        if (distances[edge] >= COURTYARD_REACH) continue;
        if (!UnfoldChunk(target.origin, (SurfaceCubeEdge)edge, &chart) ||
            !VisitChart(context, chart, &target)) return false;
    }
    return true;
}
