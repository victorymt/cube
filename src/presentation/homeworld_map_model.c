#include "presentation/homeworld_map_model.h"
#include "world/terrain.h"

#include <math.h>
#include <stddef.h>

static float MapClamp(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static unsigned char MapChannel(float value)
{
    return (unsigned char)MapClamp(roundf(value), 0.0f, 255.0f);
}

static Color MapScaleColor(Color color, float scale)
{
    return (Color){
        MapChannel((float)color.r * scale),
        MapChannel((float)color.g * scale),
        MapChannel((float)color.b * scale),
        color.a
    };
}

float HomeWorldMapSpanForLevel(int level)
{
    if (level < 0) level = 0;
    if (level >= HOMEWORLD_MAP_ZOOM_LEVELS) level = HOMEWORLD_MAP_ZOOM_LEVELS - 1;
    return (float)(256u << level);
}

void HomeWorldMapZoomBegin(HomeWorldMapZoom *zoom, HomeWorldMapBounds view,
                           Rectangle map, Vector2 anchor, float levels)
{
    if (!zoom || !isfinite(levels) || !levels || map.width <= 0 || map.height <= 0)
        return;
    // Accumulate successive notches but reverse immediately when the user
    // scrolls back. A trackpad can supply a fraction of a notch.
    float base = view.span;
    if (zoom->active && (zoom->targetSpan - view.span) * levels > 0)
        base = zoom->targetSpan;
    float target = MapClamp(base * exp2f(levels), HomeWorldMapSpanForLevel(0),
                            HomeWorldMapSpanForLevel(HOMEWORLD_MAP_ZOOM_LEVELS-1));
    if (target == base) return;
    *zoom = (HomeWorldMapZoom){
        .start = view, .targetSpan = target, .active = true,
        .offset = {MapClamp((anchor.x-map.x)/map.width, 0, 1)-.5f,
                   .5f-MapClamp((anchor.y-map.y)/map.height, 0, 1)}
    };
}

HomeWorldMapBounds HomeWorldMapZoomStep(HomeWorldMapZoom *zoom, float seconds)
{
    const float duration = .20f;
    zoom->elapsed += fmaxf(seconds, 0);
    float remaining = fmaxf(0, 1 - zoom->elapsed / duration);
    zoom->active = remaining > 0;
    HomeWorldMapBounds view = zoom->start;
    float t = 1 - remaining * remaining * remaining;
    float span = zoom->active ? view.span * exp2f(t * log2f(zoom->targetSpan / view.span))
                              : zoom->targetSpan;
    view.centerX += zoom->offset.x * (view.span - span);
    view.centerZ += zoom->offset.y * (view.span - span);
    view.span = span;
    return view;
}

Rectangle HomeWorldMapRasterRect(HomeWorldMapBounds view, Rectangle map,
                                 HomeWorldMapBounds raster)
{
    // The sampled chart stays in its original unwrapped coordinates, even
    // during a drag across a pole or the antimeridian.
    float scale = raster.span / view.span;
    return (Rectangle){
        map.x + map.width * ((raster.centerX-view.centerX)/view.span + (1-scale)/2),
        map.y + map.height * ((view.centerZ-raster.centerZ)/view.span + (1-scale)/2),
        map.width*scale, map.height*scale
    };
}

static Vector2 HomeWorldMapDisplayOffset(HomeWorldMapBounds bounds,
                                         float worldX, float worldZ)
{
    // This chart samples a rectangle in map coordinates. A great-circle
    // tangent offset would move a pin relative to the raster at high latitude.
    const double period = SURFACE_EQUATOR_BLOCKS;
    double x = remainder((double)worldX - bounds.centerX, period);
    double z = remainder((double)worldZ - bounds.centerZ, period);
    // Every cell has a reflected chart alias across the nearest pole.
    double rx = remainder(x + 0.5 * period, period);
    double rz = remainder(0.5 * period - worldZ - bounds.centerZ, period);
    if (fmax(fabs(rx), fabs(rz)) < fmax(fabs(x), fabs(z))) {
        x = rx;
        z = rz;
    }
    return (Vector2){ (float)x, (float)z };
}

Vector2 HomeWorldMapHeading(float yaw, double latitude)
{
    // A metre east covers more chart columns at high latitude.
    float east = sinf(yaw);
    float north = cosf(yaw) * (float)fmax(1.e-5, cos(latitude));
    float length = hypotf(east, north);
    return (Vector2){ east / length, -north / length };
}

Vector2 HomeWorldMapWorldToScreen(HomeWorldMapBounds bounds, Rectangle map,
                                  float worldX, float worldZ)
{
    float span = bounds.span > 0.0f ? bounds.span : 1.0f;
    Vector2 offset = HomeWorldMapDisplayOffset(bounds, worldX, worldZ);
    return (Vector2){
        map.x + map.width * (0.5f + offset.x / span),
        map.y + map.height * (0.5f - offset.y / span)
    };
}

Vector2 HomeWorldMapScreenToWorld(HomeWorldMapBounds bounds, Rectangle map,
                                  Vector2 screen)
{
    float width = map.width > 0.0f ? map.width : 1.0f;
    float height = map.height > 0.0f ? map.height : 1.0f;
    return (Vector2){
        bounds.centerX + ((screen.x - map.x) / width - 0.5f) * bounds.span,
        bounds.centerZ - ((screen.y - map.y) / height - 0.5f) * bounds.span
    };
}

bool HomeWorldMapWorldVisible(HomeWorldMapBounds bounds, float worldX,
                              float worldZ)
{
    float half = bounds.span * 0.5f;
    Vector2 offset = HomeWorldMapDisplayOffset(bounds, worldX, worldZ);
    return fabsf(offset.x) <= half && fabsf(offset.y) <= half;
}

void HomeWorldMapSelectSlice(HomeWorldMapTerrainCell *cell, HomeWorldMapSlice slice,
                             const TerrainLayers *layers)
{
    if (slice == MAP_SLICE_SURFACE) return;
    *cell = (HomeWorldMapTerrainCell){.slice=slice, .missing=true};
    if (slice <= MAP_SLICE_SURFACE || slice >= MAP_SLICE_COUNT || !layers ||
        layers->count > TERRAIN_LAYER_LIMIT || layers->cavities > layers->count) return;
    // Show the uppermost matching interval. A shaft has one shared floor,
    // waterline and ceiling on both charts, even where the other caves end.
    for (int i=layers->count-1; i>=0; --i) {
        bool rock = i >= layers->cavities;
        if (rock != (slice == MAP_SLICE_ISLAND)) continue;
        bool shaft = (layers->shaftMask & (1u<<i)) != 0;
        bool lower = (layers->lowerMask & (1u<<i)) != 0;
        if (!rock && !shaft && lower != (slice == MAP_SLICE_LOWER)) continue;
        TerrainLayer span = layers->spans[i];
        *cell = (HomeWorldMapTerrainCell){
            .slice=slice, .shaft=shaft, .span=span,
            .elevation=rock ? span.high : span.low,
            .waterDepth=span.waterEnd-span.low
        };
        return;
    }
}

static Color MapSliceColor(HomeWorldMapTerrainCell cell)
{
    if (cell.shaft) return (Color){255,185,72,255};
    if (cell.waterDepth > 0) {
        float depth = MapClamp(cell.waterDepth/125.0f,0,1);
        return MapScaleColor((Color){64,215,222,255},1-.52f*depth);
    }
    if (cell.slice == MAP_SLICE_ISLAND) {
        float thickness = MapClamp((cell.span.high-cell.span.low)/780.f,0,1);
        return MapScaleColor((Color){186,231,188,255},.64f+.39f*thickness);
    }
    float clearance = MapClamp((cell.span.high-cell.span.low)/360.f,0,1);
    return MapScaleColor((Color){227,204,173,255},.55f+.45f*clearance);
}

Color HomeWorldMapTerrainColor(HomeWorldMapTerrainCell cell)
{
    if (cell.missing) return (Color){23,35,45,255};
    if (cell.slice != MAP_SLICE_SURFACE) return MapSliceColor(cell);
    Color base = { 86, 132, 76, 255 };
    if (cell.planetSurface && cell.planetBiome == PLANET_BIOME_LAVA_SEA) {
        float depth = MapClamp(
            log1pf((float)cell.waterDepth) /
                log1pf((float)BATHYMETRY_MAX_WATER_DEPTH),
            0.0f, 1.0f);
        base = (Color){
            MapChannel(224.0f - depth * 112.0f),
            MapChannel(76.0f - depth * 50.0f),
            MapChannel(24.0f - depth * 16.0f),
            255
        };
    } else if (cell.waterDepth > 0 && cell.planetSurface &&
               (cell.planetBiome == PLANET_BIOME_ICE_SHEET ||
                cell.planetBiome == PLANET_BIOME_GLACIER)) {
        float depth = MapClamp(
            log1pf((float)cell.waterDepth) /
                log1pf((float)BATHYMETRY_MAX_WATER_DEPTH),
            0.0f, 1.0f);
        base = (Color){
            MapChannel(204.0f - depth * 68.0f),
            MapChannel(228.0f - depth * 64.0f),
            MapChannel(235.0f - depth * 52.0f),
            255
        };
    } else if (cell.waterDepth > 0) {
        int maxDepth = cell.planetSurface
            ? BATHYMETRY_MAX_WATER_DEPTH
            : HOME_BATHYMETRY_MAX_WATER_DEPTH;
        float depth = MapClamp(
            log1pf((float)cell.waterDepth) /
                log1pf((float)maxDepth),
            0.0f, 1.0f);
        base = (Color){
            MapChannel(44.0f - depth * 38.0f),
            MapChannel(122.0f - depth * 96.0f),
            MapChannel(164.0f - depth * 99.0f),
            255
        };
    } else if (cell.planetSurface) {
        switch (cell.planetBiome) {
        case PLANET_BIOME_BASALT_PLAINS:
            base = (Color){ 74, 72, 70, 255 }; break;
        case PLANET_BIOME_LAVA_SEA:
            base = (Color){ 214, 69, 22, 255 }; break;
        case PLANET_BIOME_VOLCANIC_RIDGE:
            base = (Color){ 105, 73, 65, 255 }; break;
        case PLANET_BIOME_ICE_SHEET:
            base = (Color){ 219, 231, 235, 255 }; break;
        case PLANET_BIOME_GLACIER:
            base = (Color){ 166, 211, 224, 255 }; break;
        case PLANET_BIOME_DUNES:
            base = (Color){ 203, 171, 104, 255 }; break;
        case PLANET_BIOME_BADLANDS:
            base = (Color){ 166, 100, 74, 255 }; break;
        case PLANET_BIOME_OASIS:
            base = (Color){ 57, 126, 83, 255 }; break;
        case PLANET_BIOME_IMPACT_BASIN:
            base = (Color){ 96, 96, 94, 255 }; break;
        case PLANET_BIOME_CRATER_HIGHLANDS:
            base = (Color){ 137, 134, 128, 255 }; break;
        case PLANET_BIOME_OCEAN:
            base = (Color){ 49, 105, 137, 255 }; break;
        case PLANET_BIOME_COAST:
            base = (Color){ 196, 181, 126, 255 }; break;
        case PLANET_BIOME_FOREST:
            base = (Color){ 39, 91, 54, 255 }; break;
        case PLANET_BIOME_ALPINE:
            base = (Color){ 145, 151, 151, 255 }; break;
        case PLANET_BIOME_STORM_BANDS:
            base = (Color){ 183, 150, 113, 255 }; break;
        case PLANET_BIOME_TEMPERATE_MARSH:
            base = (Color){ 53, 108, 77, 255 }; break;
        case PLANET_BIOME_SALT_MARSH:
            base = (Color){ 155, 148, 113, 255 }; break;
        case PLANET_BIOME_FROZEN_MIRE:
            base = (Color){ 137, 188, 199, 255 }; break;
        case PLANET_BIOME_MAGMA_MIRE:
            base = (Color){ 155, 55, 34, 255 }; break;
        case PLANET_BIOME_CRATER_BOG:
            base = (Color){ 86, 108, 89, 255 }; break;
        case PLANET_BIOME_PLAINS:
        default:
            base = (Color){ 92, 136, 80, 255 }; break;
        }
    } else {
        switch (cell.biome) {
        case BIOME_FOREST: base = (Color){ 44, 102, 60, 255 }; break;
        case BIOME_DESERT: base = (Color){ 184, 156, 88, 255 }; break;
        case BIOME_SNOW: base = (Color){ 202, 216, 218, 255 }; break;
        case BIOME_MOUNTAIN: base = (Color){ 118, 116, 108, 255 }; break;
        case BIOME_SWAMP: base = (Color){ 52, 96, 69, 255 }; break;
        case BIOME_PLAINS:
        default: base = (Color){ 89, 143, 76, 255 }; break;
        }
    }

    float elevationReference = cell.seaLevel >= 0.0f
        ? cell.seaLevel : 84.0f;
    float elevationScale = cell.planetSurface ? 96.0f : 4900.0f;
    float relative = MapClamp(
        (cell.elevation - elevationReference) / elevationScale,
                              -0.45f, 0.75f);
    float shade = 1.0f + relative * 0.22f - MapClamp(cell.slope, 0.0f, 12.0f) * 0.012f;
    if (cell.planetSurface && !cell.waterDepth && (int)floorf(cell.elevation) % 8 == 0)
        shade *= .82f;
    return MapScaleColor(base, MapClamp(shade, 0.62f, 1.24f));
}

Color HomeWorldMapReliefColor(const HomeWorldMapTerrainCell *cells, int x, int z,
                              float stepX, float stepZ)
{
    const int size = HOMEWORLD_MAP_RASTER_SIZE;
    const HomeWorldMapTerrainCell *cell = cells + z*size + x;
    Color base = HomeWorldMapTerrainColor(*cell);
    if (cell->missing || cell->shaft || cell->planetSurface || cell->waterDepth ||
        stepX <= 0 || stepZ <= 0) return base;
    // Water is flat even when the seabed lies kilometres below the shore.
    const HomeWorldMapTerrainCell *west = x > 0 ? cell-1 : cell;
    const HomeWorldMapTerrainCell *east = x+1 < size ? cell+1 : cell;
    const HomeWorldMapTerrainCell *top = z > 0 ? cell-size : cell;
    const HomeWorldMapTerrainCell *bottom = z+1 < size ? cell+size : cell;
    // A missing bed beside a cliff has no reference height. Shading it
    // against radial zero would create a spurious dark rim at every edge.
    if (west->waterDepth || west->missing || west->shaft) west = cell;
    if (east->waterDepth || east->missing || east->shaft) east = cell;
    if (top->waterDepth || top->missing || top->shaft) top = cell;
    if (bottom->waterDepth || bottom->missing || bottom->shaft) bottom = cell;
    float dx = (east->elevation-west->elevation) / (2*stepX);
    float dz = (bottom->elevation-top->elevation) / (2*stepZ);
    float light = (.65f*dx + .51f*dz + .56f) / sqrtf(1+dx*dx+dz*dz);
    float shade = MapClamp(.70f+.54f*light,.52f,1.22f);
    return MapScaleColor(base,shade);
}

static bool MapContourValid(const HomeWorldMapTerrainCell *cell)
{
    return !cell->missing && !cell->shaft && isfinite(cell->elevation) &&
           !(cell->slice == MAP_SLICE_SURFACE && cell->waterDepth > 0);
}

static int MapTraceContours(const HomeWorldMapTerrainCell *cells, int step,
                            HomeWorldMapContour *out, int capacity)
{
    const int size = HOMEWORLD_MAP_RASTER_SIZE;
    int count = 0;
    for (int z = 0; z < size-1; ++z) {
        for (int x = 0; x < size-1; ++x) {
            const HomeWorldMapTerrainCell *p = cells + z*size + x;
            if (!MapContourValid(p) || !MapContourValid(p+1) ||
                !MapContourValid(p+size) || !MapContourValid(p+size+1)) continue;
            // Clockwise from the northwest sample, whose center is at .5,.5.
            float h[] = {p->elevation, p[1].elevation, p[size+1].elevation, p[size].elevation};
            float low = fminf(fminf(h[0],h[1]),fminf(h[2],h[3]));
            float high = fmaxf(fmaxf(h[0],h[1]),fmaxf(h[2],h[3]));
            int first = ((int)floorf(low/step)+1)*step;
            for (int level = first; level <= high; level += step) {
                const Vector2 corner[] = {{0,0},{1,0},{1,1},{0,1}};
                Vector2 hit[4];
                int n = 0;
                for (int i = 0; i < 4; ++i) {
                    int j = (i+1)%4;
                    if ((h[i] < level) == (h[j] < level)) continue;
                    float t = (level-h[i]) / (h[j]-h[i]);
                    hit[n++] = (Vector2){
                        (x+.5f+corner[i].x+t*(corner[j].x-corner[i].x))/size,
                        (z+.5f+corner[i].y+t*(corner[j].y-corner[i].y))/size
                    };
                }
                // On saddles the sign of the bilinear determinant chooses
                // which pair of diagonally opposed regions is connected.
                if (n == 4 && (h[0]-level)*(h[2]-level) < (h[1]-level)*(h[3]-level)) {
                    Vector2 tmp = hit[1]; hit[1] = hit[3]; hit[3] = tmp;
                }
                for (int i = 0; i < n; i += 2) {
                    if (hit[i].x == hit[i+1].x && hit[i].y == hit[i+1].y) continue;
                    if (count >= capacity) return -1;
                    out[count++] = (HomeWorldMapContour){hit[i],hit[i+1],level};
                }
            }
        }
    }
    return count;
}

int HomeWorldMapContours(const HomeWorldMapTerrainCell *cells, float span,
                         HomeWorldMapContour *out, int capacity, int *interval)
{
    if (!interval) return 0;
    *interval = 0;
    if (!cells || !out || capacity <= 0 || !(span > 0) || !isfinite(span)) return 0;
    float low = INFINITY, high = -INFINITY;
    for (int i = 0; i < HOMEWORLD_MAP_RASTER_SIZE*HOMEWORLD_MAP_RASTER_SIZE; ++i) {
        if (!MapContourValid(&cells[i])) continue;
        low = fminf(low,cells[i].elevation);
        high = fmaxf(high,cells[i].elevation);
    }
    if (low >= high) return 0;
    // Use round metric intervals. Avoid a dense tangle of lines when the
    // same chart spans a plain, a cliff face and a summit.
    float minimum = fmaxf(span/256, (high-low)/24);
    const int factors[] = {1,2,5};
    for (int decade = 1; decade <= 100000; decade *= 10) {
        for (int i = 0; i < 3; ++i) {
            int step = decade * factors[i];
            if (step < minimum) continue;
            int count = MapTraceContours(cells,step,out,capacity);
            if (count < 0) continue;
            if (count) *interval = step;
            return count;
        }
    }
    return 0;
}

const char *HomeWorldMapBiomeName(Biome biome, bool water)
{
    if (water) return "Water";
    switch (biome) {
    case BIOME_FOREST: return "Forest";
    case BIOME_DESERT: return "Desert";
    case BIOME_SNOW: return "Snow";
    case BIOME_MOUNTAIN: return "Mountain";
    case BIOME_SWAMP: return "Swamp";
    case BIOME_PLAINS:
    default: return "Plains";
    }
}

float HomeWorldMapHeatSample(const float *heat, float u, float v)
{
    if (!heat) return 0.0f;
    u = MapClamp(u, 0.0f, 1.0f) * (float)(HOMEWORLD_MAP_HEAT_SIZE - 1);
    v = MapClamp(v, 0.0f, 1.0f) * (float)(HOMEWORLD_MAP_HEAT_SIZE - 1);
    int x0 = (int)floorf(u);
    int y0 = (int)floorf(v);
    int x1 = x0 + 1 < HOMEWORLD_MAP_HEAT_SIZE ? x0 + 1 : x0;
    int y1 = y0 + 1 < HOMEWORLD_MAP_HEAT_SIZE ? y0 + 1 : y0;
    float tx = u - (float)x0;
    float ty = v - (float)y0;
    float a = heat[y0 * HOMEWORLD_MAP_HEAT_SIZE + x0];
    float b = heat[y0 * HOMEWORLD_MAP_HEAT_SIZE + x1];
    float c = heat[y1 * HOMEWORLD_MAP_HEAT_SIZE + x0];
    float d = heat[y1 * HOMEWORLD_MAP_HEAT_SIZE + x1];
    return (a + (b - a) * tx) * (1.0f - ty) +
           (c + (d - c) * tx) * ty;
}

static bool MapLandmarkFarEnough(const HomeWorldMapLandmark *landmarks,
                                 int count, int x, int z, float minDistance)
{
    float minDistanceSq = minDistance * minDistance;
    for (int i = 0; i < count; i++) {
        float dx = (float)x - (float)landmarks[i].x;
        float dz = (float)z - (float)landmarks[i].z;
        if (dx * dx + dz * dz < minDistanceSq) return false;
    }
    return true;
}

static bool MapCellLocalMaximum(const HomeWorldMapTerrainCell *cells,
                                int x, int z, bool fauna)
{
    const HomeWorldMapTerrainCell *cell =
        &cells[z * HOMEWORLD_MAP_RASTER_SIZE + x];
    float value = fauna ? cell->faunaActivity : cell->elevation;
    for (int dz = -1; dz <= 1; dz++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dz == 0) continue;
            const HomeWorldMapTerrainCell *neighbor =
                &cells[(z + dz) * HOMEWORLD_MAP_RASTER_SIZE + x + dx];
            float other = fauna ? neighbor->faunaActivity : neighbor->elevation;
            if (other > value) return false;
        }
    }
    return true;
}

static float MapLandmarkScore(const HomeWorldMapTerrainCell *cells,
                              int x, int z,
                              HomeWorldMapLandmarkKind kind)
{
    const HomeWorldMapTerrainCell *cell =
        &cells[z * HOMEWORLD_MAP_RASTER_SIZE + x];
    switch (kind) {
    case HOMEWORLD_MAP_LANDMARK_PEAK:
        if (cell->waterDepth > 0 ||
            cell->elevation < cell->seaLevel + 16.0f ||
            !MapCellLocalMaximum(cells, x, z, false)) return -1.0f;
        return 1000.0f + cell->elevation;
    case HOMEWORLD_MAP_LANDMARK_SHORE:
        if (cell->waterDepth > 0) return -1.0f;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (cells[(z + dz) * HOMEWORLD_MAP_RASTER_SIZE + x + dx]
                        .waterDepth > 0) {
                    return 700.0f + cell->faunaActivity * 20.0f;
                }
            }
        }
        return -1.0f;
    case HOMEWORLD_MAP_LANDMARK_FOREST:
        if (cell->waterDepth > 0 ||
            (cell->planetSurface
                 ? cell->planetBiome != PLANET_BIOME_FOREST
                 : cell->biome != BIOME_FOREST)) return -1.0f;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dx = -1; dx <= 1; dx++) {
                const HomeWorldMapTerrainCell *neighbor =
                    &cells[(z + dz) * HOMEWORLD_MAP_RASTER_SIZE + x + dx];
                if (neighbor->planetSurface
                        ? neighbor->planetBiome != PLANET_BIOME_FOREST
                        : neighbor->biome != BIOME_FOREST) return -1.0f;
            }
        }
        return 500.0f + cell->faunaActivity * 80.0f + cell->elevation * 0.02f;
    case HOMEWORLD_MAP_LANDMARK_FAUNA:
        if (cell->faunaActivity < 0.55f ||
            !MapCellLocalMaximum(cells, x, z, true)) return -1.0f;
        return 900.0f + cell->faunaActivity * 100.0f;
    default: return -1.0f;
    }
}

int HomeWorldMapSelectLandmarks(
    const HomeWorldMapTerrainCell *cells, HomeWorldMapBounds bounds,
    HomeWorldMapLandmark *out, int capacity)
{
    if (!cells || !out || capacity <= 0 || bounds.span <= 0.0f) return 0;
    if (capacity > HOMEWORLD_MAP_MAX_LANDMARKS) {
        capacity = HOMEWORLD_MAP_MAX_LANDMARKS;
    }

    int count = 0;
    float minDistance = bounds.span * 0.14f;
    for (int kind = HOMEWORLD_MAP_LANDMARK_PEAK;
         kind <= HOMEWORLD_MAP_LANDMARK_FAUNA && count < capacity; kind++) {
        for (int slot = 0; slot < 2 && count < capacity; slot++) {
            float bestScore = -1.0f;
            int bestX = -1;
            int bestZ = -1;
            for (int z = 1; z < HOMEWORLD_MAP_RASTER_SIZE - 1; z += 2) {
                for (int x = 1; x < HOMEWORLD_MAP_RASTER_SIZE - 1; x += 2) {
                    float score = MapLandmarkScore(
                        cells, x, z, (HomeWorldMapLandmarkKind)kind);
                    float worldX = bounds.centerX - bounds.span * 0.5f +
                        ((float)x + 0.5f) * bounds.span /
                            (float)HOMEWORLD_MAP_RASTER_SIZE;
                    float worldZ = bounds.centerZ + bounds.span * 0.5f -
                        ((float)z + 0.5f) * bounds.span /
                            (float)HOMEWORLD_MAP_RASTER_SIZE;
                    if (score > bestScore && MapLandmarkFarEnough(
                            out, count, (int)lroundf(worldX),
                            (int)lroundf(worldZ), minDistance)) {
                        bestScore = score;
                        bestX = x;
                        bestZ = z;
                    }
                }
            }
            if (bestX < 0) break;
            const HomeWorldMapTerrainCell *cell =
                &cells[bestZ * HOMEWORLD_MAP_RASTER_SIZE + bestX];
            out[count++] = (HomeWorldMapLandmark){
                .kind = (HomeWorldMapLandmarkKind)kind,
                .x = (int)lroundf(bounds.centerX - bounds.span * 0.5f +
                    ((float)bestX + 0.5f) * bounds.span /
                        (float)HOMEWORLD_MAP_RASTER_SIZE),
                .z = (int)lroundf(bounds.centerZ + bounds.span * 0.5f -
                    ((float)bestZ + 0.5f) * bounds.span /
                        (float)HOMEWORLD_MAP_RASTER_SIZE),
                .elevation = (int)lroundf(cell->elevation),
                .score = bestScore
            };
        }
    }
    return count;
}
