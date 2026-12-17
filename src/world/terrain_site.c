#include "world/terrain_site.h"

#include <math.h>

// Sample unrounded relief at edge neighbours, including across cube seams.
// Face-cell width varies with position, so measure runs on the same sphere.
static bool LocalSlope(const TerrainCubeContext *context, const TerrainCubeColumn *column,
                       float *slope)
{
    SurfaceAddress cell = column->address;
    SurfaceVector center;
    if (!SurfaceCellCenter(cell, &center)) return false;
    *slope = 0;
    for (int edge = SURFACE_CUBE_U_MINUS; edge <= SURFACE_CUBE_V_PLUS; ++edge) {
        SurfaceAddress next;
        TerrainCubeColumn neighbor;
        SurfaceVector point;
        if (!SurfaceCubeCellNeighbor(cell, edge, &next, NULL) ||
            !TerrainCubeSampleColumn(context, next, &neighbor) ||
            !SurfaceCellCenter(next, &point)) return false;
        double run = SurfaceVectorLength(SurfaceVectorSubtract(point, center));
        float rise = fabsf(neighbor.terrain.elevation - column->terrain.elevation);
        *slope = fmaxf(*slope, (float)(rise / run));
    }
    return true;
}

static float SoilMoisture(const SurfaceTerrainSample *terrain, const TerrainSite *site)
{
    if (terrain->landform.hasWater || terrain->bathymetry.waterDepth > 0) return 1;
    FloraHabitat habitat = TerrainHomeFloraHabitat(terrain, site->ground);
    // Drainage contributes only where the landform actually wets the surface.
    // A ridge in a large basin stays dry. Silt holds more water than a bar of
    // loose gravel, and both lose moisture as the slope steepens.
    float supply = site->catchment / (site->catchment + 25000000.f);
    float retention = 0;
    switch (site->ground) {
    case BLOCK_SILT: case BLOCK_MUD: retention = .12f; break;
    case BLOCK_GRAVEL: case BLOCK_RIVER_PEBBLES: case BLOCK_SAND: retention = -.12f; break;
    case BLOCK_LIMESTONE: case BLOCK_BASALT: case BLOCK_GRANITE: retention = -.18f; break;
    case BLOCK_SHALE: retention = .06f; break;
    default: break;
    }
    float wet = habitat.moisture + retention + .36f * terrain->landform.wetness * supply;
    return fminf(1, fmaxf(0, wet / (1 + .85f * site->slope)));
}

bool TerrainSiteAt(const TerrainCubeContext *context, SurfaceAddress address, TerrainSite *out)
{
    const WorldSurfaceSnapshot *world = TerrainCubeContextSnapshot(context);
    TerrainCubeColumn column;
    if (!out || !world || world->context.kind != WORLD_SURFACE_HOME ||
        TerrainCubeContextMode(context) != TERRAIN_VARIED ||
        !TerrainCubeSampleColumn(context, address, &column)) return false;
    const SurfaceTerrainSample *s = &column.terrain;
    TerrainSite site = {
        .province = s->strata.kind, .groundY = (int)lroundf(s->elevation),
        .watershed = s->landform.watershed, .catchment = s->landform.area
    };
    if (!TerrainCubeBlock(context, &column, site.groundY, &site.ground) ||
        !TerrainCubeBlock(context, &column, site.groundY - 8, &site.below) ||
        !LocalSlope(context, &column, &site.slope)) return false;
    site.moisture = SoilMoisture(s, &site);
    *out = site;
    return true;
}
