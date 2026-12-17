#include "presentation/homeworld_map.h"

#include "ecology/ecology.h"
#include "ecology/entity.h"
#include "presentation/homeworld_map_model.h"
#include "presentation/homeworld_map_layout.h"
#include "presentation/field_log.h"
#include "presentation/map_geology.h"
#include "presentation/map_relief_ui.h"
#include "world/surface_cube_contract.h"
#include "presentation/surface_globe.h"
#include "raylib.h"
#include "raymath.h"
#include "presentation/render.h"
#include "gameplay/map_markers.h"
#include "gameplay/ship.h"
#include "space/space_state.h"
#include "world/terrain.h"
#include "world/world_state.h"
#include "world/world_environment.h"
#include "world/world_surface_snapshot.h"

#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

// Odd sample count puts an actual column at the survey pin, including when
// the selected point falls between two cells of the colour raster.
enum { MAP_SECTION_SIZE = HOMEWORLD_MAP_RASTER_SIZE + 1 };
typedef struct MapSection {
    SurfaceAddress address;
    MapSurfaceTerrainSample columns[MAP_SECTION_SIZE];
    float width;
    int low, high;
} MapSection;

static int MapWorldCoordinate(float value)
{
    if (!isfinite(value)) return 0;
    double coordinate = floor((double)value);
    if (coordinate <= (double)INT_MIN) return INT_MIN;
    if (coordinate >= (double)INT_MAX) return INT_MAX;
    return (int)coordinate;
}

typedef struct HomeWorldMapState {
    bool open;
    bool textureReady;
    bool cacheDirty;
    bool dragging;
    bool showTerrain;
    bool showEcology;
    bool showCreatures;
    bool showLandmarks;
    bool showSubsurfaceLiquids;
    bool planetSurface;
    bool globeDragging;
    bool globePointerMoved;
    bool mapPressPending, mapPressHit;
    bool markerEditorOpen;
    bool markerEditorEditing;
    HomeWorldMapZoom zoom;
    HomeWorldMapBounds raster;
    bool showContours;
    int contourCount, interval;
    HomeWorldMapContour contours[4096];
    HomeWorldMapSlice slice;
    bool pointPinned;
    Vector2 surveyPoint;
    MapSection section;
    FieldLog fieldLog;
    bool showGeology;
    int coreDepth;
    MapGeology geology;
    MapReliefChart relief;
    bool overlaysReady;
    MapSurfaceTerrainSample columns[HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE];
    uint32_t mapPressMarkerId;
    uint32_t markerEditorId;
    MapMarkerColor markerEditorColor;
    char surfaceName[40];
    char markerEditorName[MAP_MARKER_NAME_SIZE];
    char markerEditorError[80];
    HomeWorldMapBounds bounds;
    Vector2 dragOffset;
    Vector2 mapPressStart, mapPressWorld;
    Vector2 globePressStart;
    Vector2 markerEditorWorld;
    Vector3 playerPosition;
    float playerYaw;
    float daylight;
    float globeLongitude;
    float globeLatitude;
    Texture2D terrainTexture;
    Color pixels[HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE];
    HomeWorldMapTerrainCell cells[
        HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE];
    float heat[HOMEWORLD_MAP_HEAT_SIZE * HOMEWORLD_MAP_HEAT_SIZE];
    TerrainSubsurfaceLiquidSummary subsurfaceLiquids[
        HOMEWORLD_MAP_HEAT_SIZE * HOMEWORLD_MAP_HEAT_SIZE];
    HomeWorldMapLandmark landmarks[HOMEWORLD_MAP_MAX_LANDMARKS];
    int landmarkCount;
} HomeWorldMapState;

static HomeWorldMapState homeMap = { 0 };

static void MapCloseMarkerEditor(void);

static void MapPlayerLatLon(float *outLongitude, float *outLatitude)
{
    if (homeMap.planetSurface) {
        PlanetSurfaceLatLonAt(MapWorldCoordinate(homeMap.playerPosition.x),
                              MapWorldCoordinate(homeMap.playerPosition.z),
                              outLongitude, outLatitude);
    } else {
        HomeSurfaceLatLonAt(MapWorldCoordinate(homeMap.playerPosition.x),
                            MapWorldCoordinate(homeMap.playerPosition.z),
                            outLongitude, outLatitude);
    }
}

static float MapClamp(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static float MapGlobeLatitude(float latitude)
{
    return MapClamp(latitude, -PI * 0.48f, PI * 0.48f);
}

static HomeWorldMapBounds MapViewBounds(const HomeWorldMapLayout *layout)
{
    HomeWorldMapBounds bounds = homeMap.bounds;
    if (homeMap.relief.active || !layout || layout->map.width <= 0.0f || layout->map.height <= 0.0f) {
        return bounds;
    }
    bounds.centerX -= homeMap.dragOffset.x * bounds.span / layout->map.width;
    bounds.centerZ += homeMap.dragOffset.y * bounds.span / layout->map.height;
    return bounds;
}

static Rectangle MapReliefFrame(Rectangle map)
{
    if (!homeMap.zoom.active) return map;
    float scale = homeMap.raster.span/homeMap.bounds.span;
    Vector2 anchor = homeMap.relief.anchor;
    return (Rectangle){map.x+anchor.x*map.width*(1-scale),map.y+anchor.y*map.height*(1-scale),
                       map.width*scale,map.height*scale};
}

static MapReliefPoint MapProjection(Rectangle map, HomeWorldMapBounds bounds, float x, float z)
{
    if (homeMap.relief.active)
        return MapReliefProject(&homeMap.relief.view,MapReliefFrame(map),(Vector2){x,z});
    return (MapReliefPoint){HomeWorldMapWorldToScreen(bounds,map,x,z),true,true};
}

static bool MapPick(Rectangle map, HomeWorldMapBounds bounds, Vector2 screen, Vector2 *world)
{
    if (homeMap.relief.active) {
        MapReliefHit hit;
        if (!MapReliefPick(&homeMap.relief.view,MapReliefFrame(map),screen,&hit)) return false;
        *world = hit.world;
    } else *world = HomeWorldMapScreenToWorld(bounds,map,screen);
    return true;
}

static SurfaceAddress MapAddress(Vector2 point)
{
    WorldSurfaceContext world = WorldCurrentSurfaceContext();
    return SurfaceAddressFromMapCoordinates(world.bodyId,
        point.x+world.originX, point.y+world.originZ, 0);
}

static MapSurfaceTerrainSample MapTerrainAt(Vector2 point)
{
    SurfaceContractSample sample;
    if (!SurfaceContractSampleAt(WorldCurrentSurfaceContract(), MapAddress(point), &sample))
        return (MapSurfaceTerrainSample){.cell={.missing=true}};
    BathymetrySample bathymetry = {
        .seaLevel = (int)lroundf(sample.seaLevel),
        .seabedY = sample.seabedY,
        .waterDepth = sample.waterDepth,
        .zone = sample.bathymetryZone,
        .material = sample.bathymetryMaterial
    };
    return (MapSurfaceTerrainSample){
        .cell = {
            .planetSurface = homeMap.planetSurface,
            .biome = sample.biome,
            .planetBiome = sample.hasPlanetBiome
                ? sample.planetBiome : PLANET_BIOME_PLAINS,
            .elevation = sample.elevation,
            .seaLevel = sample.seaLevel,
            .slope = sample.slope,
            .waterDepth = sample.waterDepth
        },
        .bathymetry = bathymetry,
        .layers = sample.layers,
        // The contract already reports a sea's exclusive upper boundary.
        // Inland water levels instead name the last flooded cell.
        .waterEnd = sample.seaLevel >= 0 && sample.seabedY < sample.seaLevel
            ? (int)sample.seaLevel + 1 : (int)floorf(sample.waterSurface) + 1
    };
}

static HomeWorldMapTerrainCell MapSliceAt(const MapSurfaceTerrainSample *column)
{
    HomeWorldMapTerrainCell cell = column->cell;
    HomeWorldMapSelectSlice(&cell, homeMap.slice, &column->layers);
    return cell;
}

static const TerrainCubeContext *MapTerrainContext(void)
{
    return SurfaceCubeContractTerrain(WorldCurrentSurfaceContract());
}

static void MapRefreshGeology(void)
{
    if (homeMap.showGeology)
        MapGeologyRefresh(&homeMap.geology, MapTerrainContext(), homeMap.section.address,
                          homeMap.zoom.active && !homeMap.pointPinned);
}

// The survey pin keeps a floating-point map position. Flooring before the
// inverse projection can land on a different cell at a face boundary.
static void MapRefreshSection(void)
{
    MapSection *section = &homeMap.section;
    Vector2 point = homeMap.pointPinned ? homeMap.surveyPoint :
        (Vector2){homeMap.bounds.centerX, homeMap.bounds.centerZ};
    section->address = MapAddress(point);
    MapRefreshGeology();
    double latitude = SurfaceProjectMapCoordinates(0,
        point.y + (double)WorldSurfaceMapOriginZ()).latitude;
    section->width = (float)(homeMap.bounds.span * cos(latitude));
    float step = homeMap.bounds.span / (MAP_SECTION_SIZE - 1);
    int low = INT_MAX, high = INT_MIN;
    for (int i = 0; i < MAP_SECTION_SIZE; ++i) {
        float x = point.x + (i - MAP_SECTION_SIZE / 2) * step;
        MapSurfaceTerrainSample *column = &section->columns[i];
        *column = MapTerrainAt((Vector2){x, point.y});
        if (column->cell.missing) continue;
        int bed = column->bathymetry.seabedY + 1;
        if (bed < low) low = bed;
        if (bed > high) high = bed;
        if (column->cell.waterDepth > 0 && column->waterEnd > high)
            high = column->waterEnd;
        for (int j = 0; j < column->layers.count; ++j) {
            TerrainLayer layer = column->layers.spans[j];
            if (layer.low < low) low = layer.low;
            if (layer.high > high) high = layer.high;
        }
    }
    if (high < low) {
        section->low = section->high = 0;
        return;
    }
    int margin = 24 + (high - low) / 14;
    section->low = low - margin;
    section->high = high + margin;
}

static MapMarkerSurface MapCurrentSurface(void);

static Vector3 MapScreenPosition(Rectangle map, float x, float z)
{
    if (!HomeWorldMapWorldVisible(homeMap.bounds,x,z)) return (Vector3){-1,-1,-1};
    MapReliefPoint p = MapProjection(map,homeMap.bounds,x,z);
    return (Vector3){p.screen.x,p.screen.y,!p.present ? 0 : p.visible ? 2 : 1};
}

HomeWorldMapSelection HomeWorldMapSelectedPoint(void)
{
    static const char *names[] = {"surface", "island", "upper", "lower"};
    if (!homeMap.open) return (HomeWorldMapSelection){.slice="closed",.focus={-1,-1,-1},.target={-1,-1,-1}};
    Rectangle map = MapLayoutForWindow(GetScreenWidth(),GetScreenHeight()).map;
    MapMarker marker;
    Vector3 target = MapMarkersTargetOnSurface(MapCurrentSurface(),&marker) ?
        MapScreenPosition(map,marker.x,marker.z) : (Vector3){-1,-1,-1};
    Vector2 focus = homeMap.pointPinned ? homeMap.surveyPoint :
        (Vector2){homeMap.bounds.centerX,homeMap.bounds.centerZ};
    HomeWorldMapTerrainCell cell = MapSliceAt(&homeMap.section.columns[MAP_SECTION_SIZE / 2]);
    const MapCore *core = &homeMap.geology.cores[homeMap.slice];
    int d = homeMap.coreDepth;
    bool sampled = homeMap.showGeology && homeMap.geology.ready && d < core->count;
    return (HomeWorldMapSelection){.slice=names[homeMap.slice], .address=homeMap.section.address,
        .focus=MapScreenPosition(map,focus.x,focus.y), .target=target,
        .relief=homeMap.relief.active, .rasters=homeMap.relief.rasters,
        .projections=homeMap.relief.view.renders,
        .azimuth=homeMap.relief.view.camera.azimuth, .tilt=homeMap.relief.view.camera.tilt,
        .span=cell.span, .present=!cell.missing, .shaft=cell.shaft,
        .geology=homeMap.showGeology, .sampled=sampled,
        .depth=d, .sampleY=core->topY-d, .sample=sampled ? core->blocks[d] : BLOCK_AIR,
        .moisture=homeMap.geology.site.moisture,
        .view={homeMap.bounds.centerX, homeMap.bounds.centerZ, homeMap.bounds.span},
        .zooming=homeMap.zoom.active, .interval=homeMap.interval,
        .contours=homeMap.showContours && (homeMap.relief.active || homeMap.showTerrain || homeMap.slice != MAP_SLICE_SURFACE)
            ? homeMap.contourCount : 0};
}

static void MapRefreshOverlays(float daylight, float half)
{
    for (int z = 0; z < HOMEWORLD_MAP_HEAT_SIZE; z++) {
        for (int x = 0; x < HOMEWORLD_MAP_HEAT_SIZE; x++) {
            float u = ((float)x + 0.5f) /
                      (float)HOMEWORLD_MAP_HEAT_SIZE;
            float v = ((float)z + 0.5f) /
                      (float)HOMEWORLD_MAP_HEAT_SIZE;
            int worldX = MapWorldCoordinate(homeMap.raster.centerX - half +
                                            u * homeMap.raster.span);
            int worldZ = MapWorldCoordinate(homeMap.raster.centerZ + half -
                                            v * homeMap.raster.span);
            PlanetLocalEcology ecology =
                PlanetEcologyLocalAt(worldX, worldZ, daylight);
            int index = z * HOMEWORLD_MAP_HEAT_SIZE + x;
            homeMap.heat[index] =
                MapClamp(ecology.suitability.faunaActivity, 0.0f, 1.0f);
            int surfaceHeight = WorldSurfaceHeightAt(worldX, worldZ);
            homeMap.subsurfaceLiquids[index] =
                TerrainSubsurfaceLiquidSummaryAt(
                    worldX, worldZ, surfaceHeight);
        }
    }
}

static void MapRedrawSlice(void)
{
    float half = homeMap.raster.span * 0.5f;
    if (homeMap.slice == MAP_SLICE_SURFACE && !homeMap.overlaysReady) {
        MapRefreshOverlays(homeMap.daylight, half);
        homeMap.overlaysReady = true;
    }
    for (int i = 0; i < HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE; ++i)
        homeMap.cells[i] = MapSliceAt(&homeMap.columns[i]);

    float step = homeMap.raster.span / HOMEWORLD_MAP_RASTER_SIZE;
    for (int z = 0; z < HOMEWORLD_MAP_RASTER_SIZE; z++) {
        float row = homeMap.raster.centerZ+half-(z+.5f)*step;
        double latitude = SurfaceProjectMapCoordinates(
            0, row + (double)WorldSurfaceMapOriginZ()).latitude;
        float stepX = step*fmaxf((float)cos(latitude),.01f);
        for (int x = 0; x < HOMEWORLD_MAP_RASTER_SIZE; x++) {
            float u = ((float)x + 0.5f) /
                      (float)HOMEWORLD_MAP_RASTER_SIZE;
            float v = ((float)z + 0.5f) /
                      (float)HOMEWORLD_MAP_RASTER_SIZE;
            int index = z * HOMEWORLD_MAP_RASTER_SIZE + x;
            if (homeMap.slice == MAP_SLICE_SURFACE)
                homeMap.cells[index].faunaActivity = HomeWorldMapHeatSample(homeMap.heat, u, v);
            homeMap.pixels[index] =
                HomeWorldMapReliefColor(homeMap.cells,x,z,stepX,step);
        }
    }

    if (!homeMap.textureReady) {
        Image image = {
            .data = homeMap.pixels,
            .width = HOMEWORLD_MAP_RASTER_SIZE,
            .height = HOMEWORLD_MAP_RASTER_SIZE,
            .mipmaps = 1,
            .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
        };
        homeMap.terrainTexture = LoadTextureFromImage(image);
        homeMap.textureReady = homeMap.terrainTexture.id != 0u;
        if (homeMap.textureReady) {
            SetTextureFilter(homeMap.terrainTexture, TEXTURE_FILTER_POINT);
        }
    } else {
        UpdateTexture(homeMap.terrainTexture, homeMap.pixels);
    }
    homeMap.landmarkCount = homeMap.slice != MAP_SLICE_SURFACE ? 0 : HomeWorldMapSelectLandmarks(
        homeMap.cells, homeMap.raster, homeMap.landmarks,
        HOMEWORLD_MAP_MAX_LANDMARKS);
    homeMap.contourCount = HomeWorldMapContours(homeMap.cells, homeMap.raster.span,
        homeMap.contours, sizeof(homeMap.contours)/sizeof(homeMap.contours[0]), &homeMap.interval);
    homeMap.cacheDirty = false;
    homeMap.relief.rebuild = true;
}

// Keep the chart's footprint fixed. Only a change of bounds or surface
// needs to regenerate terrain. Switching layers reuses these same columns.
static void MapSampleRaster(HomeWorldMapBounds raster, float daylight)
{
    ++homeMap.relief.rasters;
    homeMap.raster = raster;
    homeMap.daylight = daylight;
    float half = homeMap.raster.span * 0.5f;
    float step = homeMap.raster.span / HOMEWORLD_MAP_RASTER_SIZE;
    for (int z = 0; z < HOMEWORLD_MAP_RASTER_SIZE; z++) {
        for (int x = 0; x < HOMEWORLD_MAP_RASTER_SIZE; x++) {
            Vector2 point = {homeMap.raster.centerX - half + (x + 0.5f) * step,
                             homeMap.raster.centerZ + half - (z + 0.5f) * step};
            homeMap.columns[z * HOMEWORLD_MAP_RASTER_SIZE + x] = MapTerrainAt(point);
        }
    }
    homeMap.overlaysReady = false;
    MapRedrawSlice();
}

static void MapRefresh(float daylight)
{
    homeMap.zoom.active = false;
    MapSampleRaster(homeMap.bounds, daylight);
    MapRefreshSection();
}

void HomeWorldMapOpen(Vector3 playerPosition, float daylight)
{
    homeMap.open = true;
    homeMap.relief.active = false;
    homeMap.relief.rasters = homeMap.relief.view.renders = 0;
    homeMap.relief.view.camera = (MapReliefCamera){.azimuth=32,.tilt=34};
    homeMap.showGeology = false;
    homeMap.coreDepth = 0;
    homeMap.geology = (MapGeology){0};
    homeMap.fieldLog = (FieldLog){0};
    homeMap.cacheDirty = true;
    homeMap.dragging = false;
    homeMap.globeDragging = false;
    homeMap.mapPressPending = false;
    MapCloseMarkerEditor();
    homeMap.dragOffset = Vector2Zero();
    homeMap.showContours = true;
    homeMap.slice = MAP_SLICE_SURFACE;
    homeMap.pointPinned = false;
    homeMap.planetSurface = PlanetWorldIsActive() &&
                            WorldCurrentDimension() == WORLD_DIMENSION_PLANET;
    snprintf(homeMap.surfaceName, sizeof(homeMap.surfaceName), "%s",
             homeMap.planetSurface ? PlanetWorldName() : "Homeworld");
    homeMap.bounds = (HomeWorldMapBounds){
        playerPosition.x, playerPosition.z,
        HomeWorldMapSpanForLevel(1)
    };
    homeMap.playerPosition = playerPosition;
    MapPlayerLatLon(&homeMap.globeLongitude, &homeMap.globeLatitude);
    homeMap.globeLatitude = MapGlobeLatitude(homeMap.globeLatitude);
    homeMap.showTerrain = true;
    homeMap.showEcology = true;
    homeMap.showCreatures = true;
    homeMap.showLandmarks = true;
    homeMap.showSubsurfaceLiquids = true;
    SurfaceGlobeInvalidate();
    MapRefresh(daylight);
}

void HomeWorldMapClose(void)
{
    homeMap.open = false;
    homeMap.fieldLog = (FieldLog){0};
    homeMap.dragging = false;
    homeMap.mapPressPending = false;
    MapCloseMarkerEditor();
    homeMap.dragOffset = Vector2Zero();
}

bool HomeWorldMapIsOpen(void)
{
    return homeMap.open;
}

void HomeWorldMapSetSubsurfaceLiquidsVisible(bool visible)
{
    homeMap.showSubsurfaceLiquids = visible;
}

bool HomeWorldMapSubsurfaceLiquidsVisible(void)
{
    return homeMap.showSubsurfaceLiquids;
}

static void MapZoom(Rectangle map, Vector2 anchor, float levels)
{
    if (homeMap.dragging || homeMap.mapPressPending) return;
    if (homeMap.relief.active) {
        Vector2 world;
        bool centered = anchor.x == map.x+map.width*.5f && anchor.y == map.y+map.height*.5f;
        if (!centered && MapPick(map,homeMap.bounds,anchor,&world)) {
            Rectangle frame = MapReliefFrame(map);
            homeMap.relief.anchor = (Vector2){(anchor.x-frame.x)/frame.width,(anchor.y-frame.y)/frame.height};
            anchor = HomeWorldMapWorldToScreen(homeMap.bounds,map,world.x,world.y);
        } else {
            homeMap.relief.anchor = (Vector2){.5f,.5f};
            anchor = (Vector2){map.x+map.width*.5f,map.y+map.height*.5f};
        }
    }
    HomeWorldMapZoomBegin(&homeMap.zoom, homeMap.bounds, map, anchor, levels);
    if (!homeMap.zoom.active || homeMap.relief.active) return;
    // A wider view needs the outer terrain immediately. Zooming in uses
    // the existing raster until the gesture settles, then resolves detail.
    HomeWorldMapZoom end = homeMap.zoom;
    HomeWorldMapBounds target = HomeWorldMapZoomStep(&end, 1);
    if (target.span > homeMap.bounds.span &&
        (target.span != homeMap.raster.span || target.centerX != homeMap.raster.centerX ||
         target.centerZ != homeMap.raster.centerZ)) MapSampleRaster(target, homeMap.daylight);
}

static void MapAdvanceZoom(float dt)
{
    if (!homeMap.zoom.active) return;
    homeMap.bounds = HomeWorldMapZoomStep(&homeMap.zoom, dt);
    if (homeMap.relief.active && homeMap.zoom.active) return;
    if (!homeMap.zoom.active && (homeMap.relief.active || homeMap.bounds.span < homeMap.zoom.start.span))
        MapSampleRaster(homeMap.bounds, homeMap.daylight);
    MapRefreshSection();
}

bool HomeWorldMapSetZoom(int level)
{
    if (!homeMap.open || level < 0 || level >= HOMEWORLD_MAP_ZOOM_LEVELS) return false;
    float span = HomeWorldMapSpanForLevel(level);
    if (span != homeMap.bounds.span || homeMap.zoom.active) {
        homeMap.bounds.span = span;
        MapRefresh(homeMap.daylight);
    }
    return true;
}

static void MapPan(float dx, float dz)
{
    homeMap.bounds.centerX += dx;
    homeMap.bounds.centerZ += dz;
    MapRefresh(homeMap.daylight);
}

static void MapRecenter(void)
{
    homeMap.pointPinned = false;
    homeMap.bounds.centerX = homeMap.playerPosition.x;
    homeMap.bounds.centerZ = homeMap.playerPosition.z;
    homeMap.dragOffset = Vector2Zero();
    MapRefresh(homeMap.daylight);
}

static bool MapChangeSlice(const HomeWorldMapLayout *layout, const InputFrame *input,
                           Vector2 mouse, bool pressed)
{
    int slice = homeMap.slice;
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_LEFT_BRACKET,false))
        slice = (slice+MAP_SLICE_COUNT-1)%MAP_SLICE_COUNT;
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_RIGHT_BRACKET,false))
        slice = (slice+1)%MAP_SLICE_COUNT;
    bool clicked = false;
    for (int i=0; pressed && i<MAP_SLICE_COUNT; ++i) {
        Rectangle r = MapSliceButton(layout,i);
        if (r.width > 0 && CheckCollisionPointRec(mouse,r)) {
            slice = i;
            clicked = true;
        }
    }
    if (slice != (int)homeMap.slice) {
        homeMap.slice = (HomeWorldMapSlice)slice;
        MapRedrawSlice();
    }
    return clicked;
}

static bool MapPointInButton(Vector2 mouse, Rectangle button)
{
    return CheckCollisionPointRec(mouse, button);
}

static MapMarkerSurface MapCurrentSurface(void)
{
    return (MapMarkerSurface){
        .dimension = WorldCurrentDimension(),
        .surfaceId = WorldCurrentSurfaceId()
    };
}

static const char *MapTerrainName(HomeWorldMapTerrainCell cell);

static FieldLogSite MapLogSite(void)
{
    HomeWorldMapTerrainCell cell = MapSliceAt(&homeMap.section.columns[MAP_SECTION_SIZE / 2]);
    return (FieldLogSite){
        .surface = MapCurrentSurface(),
        .point = homeMap.pointPinned ? homeMap.surveyPoint :
                 (Vector2){homeMap.bounds.centerX, homeMap.bounds.centerZ},
        .origin = {WorldSurfaceMapOriginX(), WorldSurfaceMapOriginZ()},
        .cell = cell, .terrain = MapTerrainName(cell)
    };
}

static void MapMarkerLatLon(const MapMarker *marker, float *outLongitude,
                            float *outLatitude)
{
    if (!marker || !outLongitude || !outLatitude) return;
    if (marker->surface.dimension == WORLD_DIMENSION_PLANET) {
        PlanetSurfaceLatLonAt((int)floorf(marker->x), (int)floorf(marker->z),
                              outLongitude, outLatitude);
    } else {
        HomeSurfaceLatLonAt((int)floorf(marker->x), (int)floorf(marker->z),
                            outLongitude, outLatitude);
    }
}

static bool MapWorldFromGlobe(float longitude, float latitude,
                              Vector2 *outWorld)
{
    if (!outWorld) return false;
    SurfaceAddress address = SurfaceAddressFromLatLon(
        WorldCurrentSurfaceId(), longitude, latitude, 0);
    SurfaceMapCell cell = { 0 };
    if (!SurfaceAddressCanonicalMapCell(address, &cell)) return false;
    *outWorld = (Vector2){ (float)cell.x, (float)cell.z };
    return true;
}

static uint32_t MapGlobeMarkerAt(Rectangle globe, Vector2 mouse,
                                 float *longitude, float *latitude, Vector2 *world)
{
    MapMarker markers[MAP_MARKERS_PER_SURFACE];
    int count = MapMarkersCollect(MapCurrentSurface(), markers,
                                  MAP_MARKERS_PER_SURFACE);
    uint32_t closestId = 0u;
    float closestPixels = Clamp(globe.width * 0.045f, 6, 12);
    for (int i = 0; i < count; i++) {
        float lon, lat;
        Vector2 point;
        MapMarkerLatLon(&markers[i], &lon, &lat);
        if (!SurfaceGlobeProjectMarker(globe, homeMap.globeLongitude,
                                       homeMap.globeLatitude, lon, lat, &point)) continue;
        float distance = Vector2Distance(mouse, point);
        if (distance < closestPixels) {
            closestPixels = distance;
            closestId = markers[i].id;
            *longitude = lon;
            *latitude = lat;
            *world = (Vector2){ markers[i].x, markers[i].z };
        }
    }
    return closestId;
}

static void MapFocusGlobe(float longitude, float latitude, Vector2 world)
{
    homeMap.globeLongitude = atan2f(sinf(longitude), cosf(longitude));
    homeMap.globeLatitude = MapGlobeLatitude(latitude);
    homeMap.pointPinned = false;
    homeMap.bounds.centerX = world.x;
    homeMap.bounds.centerZ = world.y;
    homeMap.dragOffset = Vector2Zero();
    MapRefresh(homeMap.daylight);
}

static uint32_t MapMarkerAt(const HomeWorldMapLayout *layout,
                            HomeWorldMapBounds viewBounds, Vector2 screen)
{
    MapMarker markers[MAP_MARKERS_PER_SURFACE];
    int count = MapMarkersCollect(MapCurrentSurface(), markers,
                                  MAP_MARKERS_PER_SURFACE);
    uint32_t closestId = 0u;
    float closestDistance = 13.0f;
    for (int i = 0; i < count; i++) {
        if (!HomeWorldMapWorldVisible(viewBounds, markers[i].x,
                                      markers[i].z)) continue;
        Vector2 point = MapProjection(layout->map,viewBounds,markers[i].x,markers[i].z).screen;
        float distance = Vector2Distance(screen, point);
        if (distance < closestDistance) {
            closestDistance = distance;
            closestId = markers[i].id;
        }
    }
    return closestId;
}

static void MapCloseMarkerEditor(void)
{
    homeMap.markerEditorOpen = false;
    homeMap.markerEditorEditing = false;
    homeMap.markerEditorId = 0u;
    homeMap.markerEditorError[0] = '\0';
}

static void MapOpenMarkerEditor(uint32_t markerId, Vector2 world)
{
    MapMarker marker;
    memset(homeMap.markerEditorName, 0, sizeof(homeMap.markerEditorName));
    homeMap.markerEditorError[0] = '\0';
    homeMap.markerEditorOpen = true;
    homeMap.markerEditorEditing = markerId != 0u &&
                                  MapMarkersFind(markerId, &marker);
    homeMap.markerEditorId = homeMap.markerEditorEditing ? markerId : 0u;
    homeMap.markerEditorColor = homeMap.markerEditorEditing
        ? marker.color : MAP_MARKER_RED;
    homeMap.markerEditorWorld = homeMap.markerEditorEditing
        ? (Vector2){ marker.x, marker.z } : world;
    if (homeMap.markerEditorEditing) {
        snprintf(homeMap.markerEditorName,
                 sizeof(homeMap.markerEditorName), "%s", marker.name);
    }
}

static bool MapSaveMarkerEditor(void)
{
    if (!MapMarkerNameIsValid(homeMap.markerEditorName)) {
        snprintf(homeMap.markerEditorName,
                 sizeof(homeMap.markerEditorName), "Marker %d",
                 MapMarkersCount(MapCurrentSurface()) + 1);
    }
    bool saved = homeMap.markerEditorEditing
        ? MapMarkersUpdate(homeMap.markerEditorId,
                           homeMap.markerEditorName,
                           homeMap.markerEditorColor)
        : MapMarkersCreate(MapCurrentSurface(), homeMap.markerEditorWorld.x,
                           homeMap.markerEditorWorld.y,
                           homeMap.markerEditorName,
                           homeMap.markerEditorColor,
                           &homeMap.markerEditorId);
    if (!saved) {
        snprintf(homeMap.markerEditorError,
                 sizeof(homeMap.markerEditorError),
                 "This surface already has 64 markers");
        return false;
    }
    MapCloseMarkerEditor();
    return true;
}

static void MapUpdateMarkerEditor(const HomeWorldMapLayout *layout, const InputFrame *input)
{
    MapMarkerEditorLayout editor = MapEditorLayout(layout);
    Vector2 mouse = { input->pointer.x, input->pointer.y };
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_ESCAPE, false)) {
        MapCloseMarkerEditor();
        return;
    }

    bool controlDown = input->keysDown[INPUT_KEY_LEFT_CONTROL] ||
                       input->keysDown[INPUT_KEY_RIGHT_CONTROL];
    if (controlDown && InputFrameKeyPressed(input, NULL, INPUT_KEY_V, false)) {
        const char *clipboard = GetClipboardText();
        if (clipboard && clipboard[0] != '\0' &&
            !MapMarkerNameAppendUtf8(homeMap.markerEditorName,
                                     sizeof(homeMap.markerEditorName),
                                     clipboard)) {
            snprintf(homeMap.markerEditorError,
                     sizeof(homeMap.markerEditorError),
                     "Name is invalid or too long");
        }
    }
    if (!controlDown) {
        for (size_t i = 0; i < input->eventCount; ++i) {
            if (input->events[i].type != INPUT_EVENT_TEXT_INPUT) continue;
            if (!MapMarkerNameAppendCodepoint(
                    homeMap.markerEditorName,
                    sizeof(homeMap.markerEditorName), input->events[i].codepoint)) {
                snprintf(homeMap.markerEditorError,
                         sizeof(homeMap.markerEditorError),
                         "Name is limited to 63 UTF-8 bytes");
            } else {
                homeMap.markerEditorError[0] = '\0';
            }
        }
    }
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_BACKSPACE, false)) {
        MapMarkerNameBackspace(homeMap.markerEditorName);
        homeMap.markerEditorError[0] = '\0';
    }

    if (InputFrameButtonPressed(input, NULL, INPUT_BUTTON_LEFT, false)) {
        for (int i = 0; i < MAP_MARKER_COLOR_COUNT; i++) {
            if (CheckCollisionPointRec(mouse, editor.swatches[i])) {
                homeMap.markerEditorColor = (MapMarkerColor)i;
            }
        }
        if (CheckCollisionPointRec(mouse, editor.cancelButton)) {
            MapCloseMarkerEditor();
            return;
        }
        if (homeMap.markerEditorEditing &&
            CheckCollisionPointRec(mouse, editor.deleteButton)) {
            MapMarkersRemove(homeMap.markerEditorId);
            MapCloseMarkerEditor();
            return;
        }
        if (CheckCollisionPointRec(mouse, editor.saveButton)) {
            MapSaveMarkerEditor();
            return;
        }
    }
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_ENTER, false)) {
        MapSaveMarkerEditor();
    }
}

static bool MapUpdateGeology(const HomeWorldMapLayout *layout, const InputFrame *input,
                             Vector2 mouse, bool pressed)
{
    if (MapGeologySupported(MapTerrainContext()) &&
        (InputFrameKeyPressed(input, NULL, INPUT_KEY_G, false) ||
         (pressed && MapPointInButton(mouse, MapGeologyButton(layout->map))))) {
        homeMap.showGeology = !homeMap.showGeology;
        homeMap.mapPressPending = homeMap.dragging = homeMap.globeDragging = false;
        homeMap.dragOffset = Vector2Zero();
        MapRefreshGeology();
        return true;
    }
    if (!homeMap.showGeology) return false;
    int depth = homeMap.coreDepth;
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_LEFT, false)) --depth;
    if (InputFrameKeyPressed(input, NULL, INPUT_KEY_RIGHT, false)) ++depth;
    Rectangle track = MapGeologyTrack(layout->sidebar);
    if (MapPointInButton(mouse, track) && !homeMap.dragging && !homeMap.mapPressPending &&
        (pressed || input->buttonsDown[INPUT_BUTTON_LEFT]))
        depth = MapGeologyDepthAt(track, mouse.x);
    homeMap.coreDepth = (int)MapClamp(depth, 0, MAP_CORE_DEPTH);
    return false;
}

void HomeWorldMapUpdate(Vector3 playerPosition, float playerYaw,
                        float daylight, float dt, const InputFrame *input)
{
    if (!homeMap.open || !input) return;
    homeMap.playerPosition = playerPosition;
    homeMap.playerYaw = playerYaw;
    homeMap.daylight = daylight;
    float playerLongitude = 0.0f;
    float playerLatitude = 0.0f;
    MapPlayerLatLon(&playerLongitude, &playerLatitude);
    if (!homeMap.textureReady || homeMap.cacheDirty) MapRefresh(daylight);

    HomeWorldMapLayout layout = MapLayoutForWindow(GetScreenWidth(), GetScreenHeight());
    Vector2 mouse = { input->pointer.x, input->pointer.y };
    bool pressed = InputFrameButtonPressed(input, NULL, INPUT_BUTTON_LEFT, false);
    bool released = InputFrameButtonReleased(input, NULL, INPUT_BUTTON_LEFT, false);
    bool held = input->buttonsDown[INPUT_BUTTON_LEFT];
    if (homeMap.markerEditorOpen) {
        MapUpdateMarkerEditor(&layout, input);
        return;
    }
    MapMarker chosen;
    FieldLogAction action = FieldLogUpdate(&homeMap.fieldLog, layout.map,
                                           MapLogSite(), input, &chosen);
    if (action != FIELD_LOG_PASS) {
        homeMap.mapPressPending = homeMap.dragging = homeMap.globeDragging = false;
        homeMap.dragOffset = Vector2Zero();
        if (action == FIELD_LOG_TRACK) {
            float longitude, latitude;
            MapMarkerLatLon(&chosen, &longitude, &latitude);
            MapMarkersSetTarget(chosen.id);
            MapFocusGlobe(longitude, latitude, (Vector2){chosen.x, chosen.z});
        } else if (action == FIELD_LOG_EDIT) {
            MapOpenMarkerEditor(chosen.id, (Vector2){chosen.x, chosen.z});
        }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_M) ||
        (pressed &&
         MapPointInButton(mouse, layout.closeButton))) {
        HomeWorldMapClose();
        return;
    }

    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_V,false) ||
        (pressed && MapPointInButton(mouse,MapReliefButton(layout.map)))) {
        if (homeMap.zoom.active) MapRefresh(daylight);
        homeMap.relief.active = !homeMap.relief.active;
        homeMap.mapPressPending = homeMap.dragging = homeMap.globeDragging = false;
        homeMap.dragOffset = Vector2Zero();
        return;
    }
    if (homeMap.relief.active) {
        int turn = InputFrameKeyPressed(input,NULL,INPUT_KEY_E,false)-
                   InputFrameKeyPressed(input,NULL,INPUT_KEY_Q,false);
        int tilt = InputFrameKeyPressed(input,NULL,INPUT_KEY_UP,false)-
                   InputFrameKeyPressed(input,NULL,INPUT_KEY_DOWN,false);
        if (turn || tilt) MapReliefOrbit(&homeMap.relief.view,turn*15,tilt*8);
    }
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_C,false))
        homeMap.showContours = !homeMap.showContours;
    if (MapChangeSlice(&layout,input,mouse,pressed)) return;
    if (MapUpdateGeology(&layout, input, mouse, pressed)) return;
    Vector2 center = {layout.map.x+layout.map.width/2, layout.map.y+layout.map.height/2};
    bool right = InputFrameButtonPressed(input, NULL, INPUT_BUTTON_RIGHT, false);
    if (!homeMap.relief.active && (pressed || right) && homeMap.zoom.active &&
        CheckCollisionPointRec(mouse,layout.map) &&
        !MapPointInButton(mouse,layout.zoomOutButton) && !MapPointInButton(mouse,layout.zoomInButton))
        MapRefresh(daylight);
    HomeWorldMapBounds viewBounds = MapViewBounds(&layout);
    if (right && CheckCollisionPointRec(mouse, layout.map)) {
        uint32_t markerId = MapMarkerAt(&layout, viewBounds, mouse);
        Vector2 world = {0};
        if (markerId || MapPick(layout.map,viewBounds,mouse,&world)) MapOpenMarkerEditor(markerId,world);
        homeMap.mapPressPending = false;
        homeMap.dragging = false;
        return;
    }

    bool pointerHandled = false;
    if (pressed) {
        if (MapPointInButton(mouse, layout.zoomOutButton)) {
            MapZoom(layout.map, center, 1);
            pointerHandled = true;
        } else if (MapPointInButton(mouse, layout.zoomInButton)) {
            MapZoom(layout.map, center, -1);
            pointerHandled = true;
        } else if (MapPointInButton(mouse, layout.recenterButton)) {
            MapRecenter();
            pointerHandled = true;
        } else if (homeMap.showGeology && MapPointInButton(mouse, layout.sidebar)) {
            pointerHandled = true;
        } else if (MapPointInButton(mouse, layout.globeResetButton)) {
            homeMap.globeLongitude = playerLongitude;
            homeMap.globeLatitude = MapGlobeLatitude(playerLatitude);
            pointerHandled = true;
        } else if (MapPointInButton(mouse, layout.globe)) {
            homeMap.globeDragging = true;
            homeMap.globePointerMoved = false;
            homeMap.globePressStart = mouse;
            pointerHandled = true;
        }
        if (!pointerHandled && !homeMap.relief.active && homeMap.slice == MAP_SLICE_SURFACE) {
            bool *layers[] = {
                &homeMap.showTerrain, &homeMap.showEcology,
                &homeMap.showCreatures, &homeMap.showLandmarks,
                &homeMap.showSubsurfaceLiquids
            };
            for (int i = 0; i < 5; i++) {
                if (MapPointInButton(mouse, MapLayerButton(&layout, i))) {
                    *layers[i] = !*layers[i];
                    pointerHandled = true;
                }
            }
        }
    }

    if (homeMap.globeDragging && held && !pressed) {
        Vector2 delta = { input->pointerDelta.x, input->pointerDelta.y };
        if (Vector2Distance(mouse, homeMap.globePressStart) > 3.0f) {
            homeMap.globePointerMoved = true;
        }
        homeMap.globeLongitude -= delta.x * 0.012f;
        homeMap.globeLongitude = atan2f(sinf(homeMap.globeLongitude),
                                        cosf(homeMap.globeLongitude));
        homeMap.globeLatitude = MapGlobeLatitude(
            homeMap.globeLatitude + delta.y * 0.010f);
    }
    if (homeMap.globeDragging && released) {
        if (!homeMap.globePointerMoved) {
            float longitude = 0.0f;
            float latitude = 0.0f;
            Vector2 world;
            uint32_t markerId = MapGlobeMarkerAt(layout.globe, mouse,
                                                  &longitude, &latitude, &world);
            if (markerId) {
                MapMarkersToggleTarget(markerId);
                MapFocusGlobe(longitude, latitude, world);
            } else if (SurfaceGlobeHitTest(layout.globe, homeMap.globeLongitude,
                                           homeMap.globeLatitude, mouse,
                                           &longitude, &latitude) &&
                       MapWorldFromGlobe(longitude, latitude, &world)) {
                MapFocusGlobe(longitude, latitude, world);
            }
        }
        homeMap.globeDragging = false;
        homeMap.globePointerMoved = false;
    }

    if (!homeMap.globeDragging && CheckCollisionPointRec(mouse, layout.map)) {
        float wheel = InputFrameWheel(input, NULL, false);
        if (wheel && !pressed) MapZoom(layout.map, mouse, -wheel/3);
        if (!pointerHandled && pressed) {
            homeMap.mapPressPending = true;
            homeMap.mapPressStart = mouse;
            // Capture the displayed surface before zoom or rotation moves it.
            homeMap.mapPressHit = MapPick(layout.map,viewBounds,mouse,&homeMap.mapPressWorld);
            homeMap.mapPressMarkerId = MapMarkerAt(
                &layout, viewBounds, mouse);
        }
    }
    if (homeMap.mapPressPending &&
        held &&
        Vector2Distance(mouse, homeMap.mapPressStart) > 6.0f) {
        homeMap.mapPressPending = false;
        homeMap.dragging = true;
        homeMap.dragOffset = Vector2Subtract(mouse, homeMap.mapPressStart);
    } else if (homeMap.dragging && held) {
        Vector2 delta = { input->pointerDelta.x, input->pointerDelta.y };
        homeMap.dragOffset.x += delta.x;
        homeMap.dragOffset.y += delta.y;
    }
    if (homeMap.relief.active && homeMap.dragging) {
        MapReliefOrbit(&homeMap.relief.view,homeMap.dragOffset.x*.40f,homeMap.dragOffset.y*.28f);
        homeMap.dragOffset = Vector2Zero();
    }
    if (homeMap.mapPressPending && released) {
        if (homeMap.mapPressMarkerId != 0u) {
            MapMarkersToggleTarget(homeMap.mapPressMarkerId);
        } else if (homeMap.mapPressHit) {
            homeMap.surveyPoint = homeMap.mapPressWorld;
            homeMap.pointPinned = true;
            MapRefreshSection();
        }
        homeMap.mapPressPending = false;
        homeMap.mapPressMarkerId = 0u;
    }
    if (homeMap.relief.active && released) homeMap.dragging = false;
    if (homeMap.dragging && released) {
        homeMap.dragging = false;
        homeMap.bounds.centerX -=
            homeMap.dragOffset.x * homeMap.bounds.span / layout.map.width;
        homeMap.bounds.centerZ +=
            homeMap.dragOffset.y * homeMap.bounds.span / layout.map.height;
        homeMap.dragOffset = Vector2Zero();
        MapRefresh(daylight);
    }

    float step = homeMap.bounds.span * 0.25f;
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_A,false)) MapPan(-step, 0);
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_D,false)) MapPan(step, 0);
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_W,false)) MapPan(0, step);
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_S,false)) MapPan(0, -step);
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_R,false)) MapRecenter();
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_PAGE_UP,false)) MapZoom(layout.map,center,-1);
    if (InputFrameKeyPressed(input,NULL,INPUT_KEY_PAGE_DOWN,false)) MapZoom(layout.map,center,1);
    MapAdvanceZoom(dt);
}

static void MapDrawIconButton(Rectangle button, int icon)
{
    Vector2 mouse = GetMousePosition();
    Color fill = CheckCollisionPointRec(mouse, button)
        ? (Color){ 62, 72, 76, 245 } : (Color){ 35, 43, 46, 235 };
    DrawRectangleRec(button, fill);
    DrawRectangleLinesEx(button, 1.0f, Fade(WHITE, 0.36f));
    float cx = button.x + button.width * 0.5f;
    float cy = button.y + button.height * 0.5f;
    if (icon == 0 || icon == 1) {
        DrawLineEx((Vector2){ cx - 6.0f, cy },
                   (Vector2){ cx + 6.0f, cy }, 2.0f, WHITE);
        if (icon == 1) {
            DrawLineEx((Vector2){ cx, cy - 6.0f },
                       (Vector2){ cx, cy + 6.0f }, 2.0f, WHITE);
        }
    } else if (icon == 2) {
        DrawCircleLines((int)cx, (int)cy, 6.0f, WHITE);
        DrawCircle((int)cx, (int)cy, 2.0f, WHITE);
    } else if (icon == 3) {
        DrawLineEx((Vector2){ cx - 5.0f, cy - 5.0f },
                   (Vector2){ cx + 5.0f, cy + 5.0f }, 2.0f, WHITE);
        DrawLineEx((Vector2){ cx + 5.0f, cy - 5.0f },
                   (Vector2){ cx - 5.0f, cy + 5.0f }, 2.0f, WHITE);
    } else {
        DrawCircleSectorLines((Vector2){ cx, cy }, 6.0f, -48.0f, 250.0f,
                               16, WHITE);
        DrawTriangle((Vector2){ cx + 5.0f, cy - 6.0f },
                     (Vector2){ cx + 7.0f, cy + 1.0f },
                     (Vector2){ cx, cy - 1.0f }, WHITE);
    }
}

static void MapDrawContours(Rectangle area)
{
    for (int i = 0; i < homeMap.contourCount; ++i) {
        HomeWorldMapContour line = homeMap.contours[i];
        Vector2 a = {area.x+line.a.x*area.width, area.y+line.a.y*area.height};
        Vector2 b = {area.x+line.b.x*area.width, area.y+line.b.y*area.height};
        bool major = line.height % (homeMap.interval*5) == 0;
        DrawLineEx(a,b,major ? 1.65f : 1.0f,(Color){21,24,21,major ? 168 : 94});
    }
}

static void MapDrawHeat(Rectangle area)
{
    float cellWidth = area.width / (float)HOMEWORLD_MAP_HEAT_SIZE;
    float cellHeight = area.height / (float)HOMEWORLD_MAP_HEAT_SIZE;
    for (int z = 0; z < HOMEWORLD_MAP_HEAT_SIZE; z++) {
        for (int x = 0; x < HOMEWORLD_MAP_HEAT_SIZE; x++) {
            float activity = homeMap.heat[z * HOMEWORLD_MAP_HEAT_SIZE + x];
            if (activity < 0.08f) continue;
            Rectangle cell = {
                area.x + (float)x * cellWidth,
                area.y + (float)z * cellHeight,
                cellWidth + 1.0f, cellHeight + 1.0f
            };
            Color heatColor = activity > 0.62f
                ? (Color){ 232, 90, 62, (unsigned char)(activity * 82.0f) }
                : (Color){ 232, 185, 66, (unsigned char)(activity * 65.0f) };
            DrawRectangleRec(cell, heatColor);
        }
    }
}

static Color MapSubsurfaceLiquidColor(TerrainSubsurfaceLiquidKind kind,
                                      unsigned char alpha)
{
    if (kind == TERRAIN_SUBSURFACE_LIQUID_LAVA) {
        return (Color){ 246, 92, 40, alpha };
    }
    return (Color){ 44, 177, 226, alpha };
}

static void MapDrawSubsurfaceLiquids(Rectangle area)
{
    float cellWidth = area.width / (float)HOMEWORLD_MAP_HEAT_SIZE;
    float cellHeight = area.height / (float)HOMEWORLD_MAP_HEAT_SIZE;
    for (int z = 0; z < HOMEWORLD_MAP_HEAT_SIZE; z++) {
        for (int x = 0; x < HOMEWORLD_MAP_HEAT_SIZE; x++) {
            TerrainSubsurfaceLiquidSummary summary =
                homeMap.subsurfaceLiquids[
                    z * HOMEWORLD_MAP_HEAT_SIZE + x];
            if (summary.kind == TERRAIN_SUBSURFACE_LIQUID_NONE) continue;
            unsigned char alpha = (unsigned char)MapClamp(
                18.0f + summary.floodedFraction * 70.0f, 18.0f, 58.0f);
            Rectangle cell = {
                area.x + (float)x * cellWidth,
                area.y + (float)z * cellHeight,
                cellWidth + 1.0f, cellHeight + 1.0f
            };
            Color fill = MapSubsurfaceLiquidColor(summary.kind, alpha);
            Color hatch = MapSubsurfaceLiquidColor(
                summary.kind, (unsigned char)MapClamp(
                    (float)alpha + 60.0f, 0.0f, 118.0f));
            DrawRectangleRec(cell, fill);
            DrawLineEx(
                (Vector2){ cell.x, cell.y + cell.height * 0.72f },
                (Vector2){ cell.x + cell.width * 0.72f, cell.y },
                1.0f, hatch);
            DrawLineEx(
                (Vector2){ cell.x + cell.width * 0.28f,
                           cell.y + cell.height },
                (Vector2){ cell.x + cell.width,
                           cell.y + cell.height * 0.28f },
                1.0f, hatch);
        }
    }
}

static const char *MapLandmarkName(HomeWorldMapLandmarkKind kind)
{
    switch (kind) {
    case HOMEWORLD_MAP_LANDMARK_PEAK: return "Peak";
    case HOMEWORLD_MAP_LANDMARK_SHORE: return "Shore";
    case HOMEWORLD_MAP_LANDMARK_FOREST: return "Forest Core";
    case HOMEWORLD_MAP_LANDMARK_FAUNA: return "Fauna Hotspot";
    default: return "Landmark";
    }
}

static Color MapLandmarkColor(HomeWorldMapLandmarkKind kind)
{
    switch (kind) {
    case HOMEWORLD_MAP_LANDMARK_PEAK: return (Color){ 238, 238, 230, 255 };
    case HOMEWORLD_MAP_LANDMARK_SHORE: return (Color){ 76, 190, 218, 255 };
    case HOMEWORLD_MAP_LANDMARK_FOREST: return (Color){ 112, 214, 115, 255 };
    case HOMEWORLD_MAP_LANDMARK_FAUNA: return (Color){ 244, 169, 58, 255 };
    default: return WHITE;
    }
}

static void MapDrawLandmark(Vector2 point, HomeWorldMapLandmarkKind kind,
                            Color color)
{
    if (kind == HOMEWORLD_MAP_LANDMARK_PEAK) {
        DrawTriangle((Vector2){ point.x, point.y - 6.0f },
                     (Vector2){ point.x - 6.0f, point.y + 5.0f },
                     (Vector2){ point.x + 6.0f, point.y + 5.0f }, color);
    } else if (kind == HOMEWORLD_MAP_LANDMARK_SHORE) {
        DrawLineEx((Vector2){ point.x - 6.0f, point.y - 2.0f },
                   (Vector2){ point.x, point.y + 1.0f }, 2.0f, color);
        DrawLineEx((Vector2){ point.x, point.y + 1.0f },
                   (Vector2){ point.x + 6.0f, point.y - 2.0f }, 2.0f, color);
        DrawLineEx((Vector2){ point.x - 6.0f, point.y + 3.0f },
                   (Vector2){ point.x + 6.0f, point.y + 3.0f }, 2.0f, color);
    } else if (kind == HOMEWORLD_MAP_LANDMARK_FOREST) {
        DrawCircle(point.x, point.y - 2.0f, 5.0f, color);
        DrawRectangle((int)point.x - 1, (int)point.y + 2, 3, 5, color);
    } else {
        DrawCircleLines((int)point.x, (int)point.y, 6.0f, color);
        DrawCircle((int)point.x, (int)point.y, 2.0f, color);
    }
}

static const char *MapEntityKindName(const EntityMapMarker *marker)
{
    if (!marker) return "Creature";
    switch (marker->kind) {
    case ENTITY_MAP_MARKER_AQUATIC: return "Aquatic creature";
    case ENTITY_MAP_MARKER_AERIAL: return "Aerial creature";
    case ENTITY_MAP_MARKER_HOSTILE: return "Hostile creature";
    case ENTITY_MAP_MARKER_LAND:
    default: return "Land creature";
    }
}

static Color MapEntityColor(EntityMapMarkerKind kind)
{
    switch (kind) {
    case ENTITY_MAP_MARKER_AQUATIC: return (Color){ 76, 205, 226, 255 };
    case ENTITY_MAP_MARKER_AERIAL: return (Color){ 246, 211, 92, 255 };
    case ENTITY_MAP_MARKER_HOSTILE: return (Color){ 235, 78, 74, 255 };
    case ENTITY_MAP_MARKER_LAND:
    default: return (Color){ 239, 238, 220, 255 };
    }
}

static void MapDrawEntityMarker(Vector2 point, EntityMapMarkerKind kind)
{
    Color color = MapEntityColor(kind);
    if (kind == ENTITY_MAP_MARKER_AQUATIC) {
        DrawTriangle((Vector2){ point.x, point.y - 5.0f },
                     (Vector2){ point.x - 5.0f, point.y },
                     (Vector2){ point.x, point.y + 5.0f }, color);
        DrawTriangle((Vector2){ point.x, point.y - 5.0f },
                     (Vector2){ point.x, point.y + 5.0f },
                     (Vector2){ point.x + 5.0f, point.y }, color);
    } else if (kind == ENTITY_MAP_MARKER_AERIAL) {
        DrawTriangle((Vector2){ point.x, point.y - 6.0f },
                     (Vector2){ point.x - 5.0f, point.y + 4.0f },
                     (Vector2){ point.x + 5.0f, point.y + 4.0f }, color);
    } else if (kind == ENTITY_MAP_MARKER_HOSTILE) {
        DrawLineEx((Vector2){ point.x - 4.0f, point.y - 4.0f },
                   (Vector2){ point.x + 4.0f, point.y + 4.0f }, 2.5f, color);
        DrawLineEx((Vector2){ point.x + 4.0f, point.y - 4.0f },
                   (Vector2){ point.x - 4.0f, point.y + 4.0f }, 2.5f, color);
    } else {
        DrawCircle((int)point.x, (int)point.y, 4.2f, color);
        DrawCircleLines((int)point.x, (int)point.y, 6.0f, Fade(BLACK, 0.65f));
    }
}

static void MapDrawCustomMarker(Rectangle map, Vector2 point, const MapMarker *marker,
                                bool selected)
{
    if (!marker) return;
    Color color = MapMarkerColorValue(marker->color);
    if (selected) {
        DrawCircleLines((int)point.x, (int)point.y - 4, 10.0f,
                        Fade(WHITE, 0.94f));
        DrawCircleLines((int)point.x, (int)point.y - 4, 12.0f,
                        Fade(color, 0.62f));
    }
    DrawTriangle((Vector2){ point.x, point.y + 7.0f },
                 (Vector2){ point.x - 5.0f, point.y - 2.0f },
                 (Vector2){ point.x + 5.0f, point.y - 2.0f }, color);
    DrawCircleV((Vector2){ point.x, point.y - 4.0f }, 6.0f,
                Fade(BLACK, 0.78f));
    DrawCircleV((Vector2){ point.x, point.y - 4.0f }, 4.2f, color);
    int width = UiMeasureText(marker->name, 13);
    float labelX = point.x + 15;
    if (labelX + width + 6 > map.x + map.width) labelX = point.x - 15 - width;
    int left = (int)fmaxf(map.x + 5, labelX);
    int top = (int)Clamp(point.y - 11, map.y + 4, map.y + map.height - 20);
    DrawRectangle(left - 4, top - 3, width + 8, 19, Fade(BLACK, .76f));
    UiDrawText(marker->name, left, top, 13, selected ? WHITE : Fade(WHITE, .88f));
}

static void MapDrawPlayer(const HomeWorldMapLayout *layout,
                          HomeWorldMapBounds viewBounds)
{
    if (homeMap.relief.active && !HomeWorldMapWorldVisible(viewBounds,
        homeMap.playerPosition.x,homeMap.playerPosition.z)) return;
    MapReliefPoint anchor = MapProjection(layout->map,viewBounds,
        homeMap.playerPosition.x,homeMap.playerPosition.z);
    if (homeMap.relief.active) MapReliefDrawAnchor(anchor,16);
    Vector2 point = anchor.screen;
    double latitude = SurfaceProjectMapCoordinates(0,
        homeMap.playerPosition.z + (double)WorldSurfaceMapOriginZ()).latitude;
    Vector2 heading = HomeWorldMapHeading(homeMap.playerYaw, latitude);
    if (homeMap.relief.active) heading = MapReliefHeading(&homeMap.relief.view,heading);
    float forwardX = heading.x;
    float forwardY = heading.y;
    Vector2 tip = { point.x + forwardX * 10.0f,
                    point.y + forwardY * 10.0f };
    Vector2 side = { -forwardY * 6.0f, forwardX * 6.0f };
    Vector2 back = { point.x - forwardX * 6.0f,
                     point.y - forwardY * 6.0f };
    DrawCircleV(point, 13.0f, (Color){17, 31, 39, 234});
    DrawCircleLinesV(point, 13.0f, (Color){126, 226, 245, 255});
    DrawTriangle(tip, (Vector2){ back.x - side.x, back.y - side.y },
                 (Vector2){ back.x + side.x, back.y + side.y }, WHITE);
}

static bool MapShipPosition(Vector3 *position)
{
    if (!position) return false;
    ShipLocatorRecord record = ShipLocatorGetRecord();
    if (!record.deployed || record.dimension != WorldCurrentDimension() ||
        record.surfaceId != WorldCurrentSurfaceId()) return false;
    *position = (Vector3){ (float)record.x + 0.5f, (float)record.y + 0.5f,
                           (float)record.z + 0.5f };
    return true;
}

static Vector2 MapClampToEdge(Rectangle map, Vector2 point)
{
    float margin = 10.0f;
    point.x = MapClamp(point.x, map.x + margin,
                       map.x + map.width - margin);
    point.y = MapClamp(point.y, map.y + margin,
                       map.y + map.height - margin);
    return point;
}

static void MapDrawShipMarker(const HomeWorldMapLayout *layout,
                              HomeWorldMapBounds viewBounds,
                              Vector3 shipPosition)
{
    Vector2 point = MapProjection(layout->map,viewBounds,shipPosition.x,shipPosition.z).screen;
    point = MapClampToEdge(layout->map, point);
    Color color = (Color){ 244, 174, 62, 255 };
    DrawRectangle((int)point.x - 5, (int)point.y - 5, 10, 10, color);
    DrawRectangleLines((int)point.x - 7, (int)point.y - 7, 14, 14,
                       Fade(WHITE, 0.82f));
}

static void MapDrawLayerToggle(Rectangle row, bool enabled,
                               const char *label)
{
    Rectangle box = { row.x + 2.0f, row.y + 3.0f, 16.0f, 16.0f };
    DrawRectangleRec(box, enabled ? (Color){ 68, 161, 128, 255 }
                                   : (Color){ 30, 37, 40, 255 });
    DrawRectangleLinesEx(box, 1.0f, Fade(WHITE, 0.46f));
    if (enabled) {
        DrawLineEx((Vector2){ box.x + 3.0f, box.y + 8.0f },
                   (Vector2){ box.x + 7.0f, box.y + 12.0f }, 2.0f, WHITE);
        DrawLineEx((Vector2){ box.x + 7.0f, box.y + 12.0f },
                   (Vector2){ box.x + 14.0f, box.y + 4.0f }, 2.0f, WHITE);
    }
    UiDrawText(label, (int)row.x + 25, (int)row.y + 2, 15,
               enabled ? WHITE : Fade(WHITE, 0.52f));
}

static const char *MapTerrainName(HomeWorldMapTerrainCell cell)
{
    return cell.planetSurface
        ? PlanetBiomeName(cell.planetBiome)
        : HomeWorldMapBiomeName(cell.biome, cell.waterDepth > 0);
}

static void MapDrawTerrainLegend(const HomeWorldMapLayout *layout,
                                 float legendY)
{
    if (!homeMap.planetSurface) {
        const Color terrainColors[] = {
            { 89, 143, 76, 255 }, { 44, 102, 60, 255 },
            { 184, 156, 88, 255 }, { 202, 216, 218, 255 },
            { 52, 96, 69, 255 }, { 42, 112, 153, 255 }
        };
        const char *terrainNames[] = {
            "Plains", "Forest", "Desert", "Snow / highland", "Swamp",
            "Water"
        };
        for (int i = 0; i < 6; i++) {
            DrawRectangle((int)layout->sidebar.x,
                          (int)legendY + 26 + i * 22, 14, 14,
                          terrainColors[i]);
            UiDrawText(terrainNames[i], (int)layout->sidebar.x + 22,
                       (int)legendY + 24 + i * 22, 14,
                       Fade(WHITE, 0.76f));
        }
        return;
    }

    int counts[PLANET_BIOME_COUNT] = { 0 };
    bool drawn[PLANET_BIOME_COUNT] = { false };
    for (int i = 0;
         i < HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE; i++) {
        PlanetBiome biome = homeMap.cells[i].planetBiome;
        if (biome >= 0 && biome < PLANET_BIOME_COUNT) counts[biome]++;
    }
    for (int row = 0; row < 5; row++) {
        int selected = -1;
        for (int biome = 0; biome < PLANET_BIOME_COUNT; biome++) {
            if (!drawn[biome] && counts[biome] > 0 &&
                (selected < 0 || counts[biome] > counts[selected])) {
                selected = biome;
            }
        }
        if (selected < 0) break;
        drawn[selected] = true;
        HomeWorldMapTerrainCell cell = {
            .planetSurface = true,
            .planetBiome = (PlanetBiome)selected,
            .elevation = 84.0f,
            .seaLevel = 80.0f
        };
        if (selected == PLANET_BIOME_OCEAN ||
            selected == PLANET_BIOME_LAVA_SEA ||
            selected == PLANET_BIOME_GLACIER) {
            cell.elevation = 56.0f;
            cell.waterDepth = 24;
        }
        DrawRectangle((int)layout->sidebar.x,
                      (int)legendY + 26 + row * 22, 14, 14,
                      HomeWorldMapTerrainColor(cell));
        UiDrawText(MapTerrainName(cell),
                   (int)layout->sidebar.x + 22,
                   (int)legendY + 24 + row * 22, 14,
                   Fade(WHITE, 0.76f));
    }
}

static void MapDrawGlobe(const HomeWorldMapLayout *layout)
{
    float longitude = 0.0f;
    float latitude = 0.0f;
    MapPlayerLatLon(&longitude, &latitude);
    MapMarker mapMarkers[MAP_MARKERS_PER_SURFACE];
    SurfaceGlobeMarker globeMarkers[MAP_MARKERS_PER_SURFACE];
    int markerCount = MapMarkersCollect(
        MapCurrentSurface(), mapMarkers, MAP_MARKERS_PER_SURFACE);
    uint32_t targetId = MapMarkersTargetId();
    for (int i = 0; i < markerCount; i++) {
        float markerLongitude = 0.0f;
        float markerLatitude = 0.0f;
        MapMarkerLatLon(&mapMarkers[i], &markerLongitude, &markerLatitude);
        globeMarkers[i] = (SurfaceGlobeMarker){
            .longitude = markerLongitude,
            .latitude = markerLatitude,
            .color = MapMarkerColorValue(mapMarkers[i].color),
            .selected = mapMarkers[i].id == targetId
        };
    }
    SurfaceGlobeDraw(&(SurfaceGlobeDrawParams){
        .destination = layout->globe,
        .planetSurface = homeMap.planetSurface,
        .cameraLongitude = homeMap.globeLongitude,
        .cameraLatitude = homeMap.globeLatitude,
        .markerLongitude = longitude,
        .markerLatitude = latitude,
        .markers = globeMarkers,
        .markerCount = markerCount
    });
    if (layout->globe.y > layout->sidebar.y && layout->globe.width >= 90)
        UiDrawText("GLOBAL SURFACE", (int)layout->globe.x,
                   (int)layout->globe.y - 16, 12, Fade(WHITE, 0.58f));
    DrawCircleLines((int)(layout->globe.x + layout->globe.width * 0.5f),
                    (int)(layout->globe.y + layout->globe.height * 0.5f),
                    layout->globe.width * 0.49f, Fade(WHITE, 0.42f));
    MapDrawIconButton(layout->globeResetButton, 4);
}

static void MapDrawSlices(const HomeWorldMapLayout *layout)
{
    static const char *names[] = {"Surface", "Islands", "Upper cave", "Lower cave"};
    static const char *shortNames[] = {"Land", "Isles", "Upper", "Lower"};
    for (int i=0; i<MAP_SLICE_COUNT; ++i) {
        Rectangle r = MapSliceButton(layout,i);
        if (r.width <= 0) break;
        bool selected = i == (int)homeMap.slice;
        const char *name = r.width >= 90 ? names[i] : shortNames[i];
        int size = r.width >= 90 ? 15 : 13;
        Color bg = selected ? (Color){70,159,134,255} : (Color){42,54,58,255};
        if (!selected && CheckCollisionPointRec(GetMousePosition(),r)) bg = (Color){59,81,82,255};
        DrawRectangleRounded(r,.22f,4,bg);
        UiDrawText(name,(int)(r.x+(r.width-UiMeasureText(name,size))*.5f),
                   (int)(r.y+(r.height-size)*.5f),size,selected ? WHITE : Fade(WHITE,.82f));
    }
}

// Draw half-open vertical spans with shared rounded edges. A thin feature
// may be subpixel at this zoom. The numeric readout retains its exact size.
static void MapDrawSpan(Rectangle column, int low, int high, Color color)
{
    const MapSection *section = &homeMap.section;
    if (high <= low) return;
    float scale = column.height / (section->high - section->low);
    float top = roundf((section->high - high) * scale);
    float bottom = roundf((section->high - low) * scale);
    if (bottom > top)
        DrawRectangleRec((Rectangle){column.x, column.y + top, column.width, bottom - top}, color);
}

static void MapDrawSection(const HomeWorldMapLayout *layout, int y)
{
    const MapSection *section = &homeMap.section;
    int x = (int)layout->sidebar.x + 249;
    int width = (int)layout->sidebar.width - 259;
    int height = (int)(layout->sidebar.y + layout->sidebar.height) - y - 108;
    if (width < 228 || height < 110 || section->high <= section->low) return;
    int top = y + 50;
    Color soft = Fade(WHITE, 0.72f);
    Color water = {53, 191, 212, 255};
    Color rock = {151, 131, 104, 255};
    Color island = {144, 196, 151, 255};
    Color air = {19, 32, 39, 255};
    char distance[24];
    MapFormatDistance(distance, sizeof(distance), section->width);
    UiDrawText("W - E SECTION", x, y, 14, soft);
    UiDrawText(distance, x + width - UiMeasureText(distance, 14), y, 14, WHITE);
    UiDrawText(TextFormat("%d m", section->high), x, top - 21, 13, soft);
    UiDrawText(TextFormat("%d m", section->low), x, top + height + 5, 13, soft);
    Rectangle plot = {x, top, width, height};
    DrawRectangleRec(plot, (Color){13, 20, 22, 255});
    for (int i = 0; i < MAP_SECTION_SIZE; ++i) {
        const MapSurfaceTerrainSample *sample = &section->columns[i];
        if (sample->cell.missing) continue;
        int left = width * i / MAP_SECTION_SIZE;
        int right = width * (i + 1) / MAP_SECTION_SIZE;
        Rectangle column = {x + left, top, right - left, height};
        DrawRectangleRec(column, (Color){48, 76, 87, 255});
        int bed = sample->bathymetry.seabedY + 1;
        MapDrawSpan(column, section->low, bed, rock);
        if (sample->cell.waterDepth > 0) MapDrawSpan(column, bed, sample->waterEnd, water);
        for (int j = 0; j < sample->layers.count; ++j) {
            TerrainLayer layer = sample->layers.spans[j];
            if (j >= sample->layers.cavities) {
                MapDrawSpan(column, layer.low, layer.high, island);
            } else {
                MapDrawSpan(column, layer.low, layer.waterEnd, water);
                MapDrawSpan(column, layer.waterEnd, layer.high, air);
            }
        }
    }
    DrawRectangleLinesEx(plot, 1, Fade(WHITE, 0.35f));
    int center = x + width / 2;
    DrawLine(center, top, center, top + height, Fade(WHITE, 0.75f));
    HomeWorldMapSelection point = HomeWorldMapSelectedPoint();
    if (point.present) {
        int anchor = homeMap.slice == MAP_SLICE_SURFACE ?
            section->columns[MAP_SECTION_SIZE/2].bathymetry.seabedY+1 :
            homeMap.slice == MAP_SLICE_ISLAND ? point.span.high : point.span.low;
        int v = top + (section->high - anchor) * height / (section->high - section->low);
        DrawCircle(center, v, 5, BLACK);
        DrawCircle(center, v, 3, WHITE);
    }
    const char *labels[] = {"Rock", "Water", "Island", "Cave"};
    Color keys[] = {rock, water, island, air};
    for (int i = 0; i < 4; ++i) {
        int u = x + width * i / 4;
        int v = top + height + 33;
        DrawRectangle(u, v, 11, 11, keys[i]);
        DrawRectangleLines(u, v, 11, 11, Fade(WHITE, 0.4f));
        UiDrawText(labels[i], u + 15, v - 2, 13, soft);
    }
}

static void MapDrawSurvey(const HomeWorldMapLayout *layout)
{
    HomeWorldMapSelection point = HomeWorldMapSelectedPoint();
    SurfaceAddress a = point.address;
    TerrainLayer span = point.span;
    bool island = homeMap.slice == MAP_SLICE_ISLAND;
    int x = layout->controls.x;
    int y = layout->controls.y + (layout->compact ? 0 : 6);
    int gap = layout->compact ? 19 : 26;
    Color soft = Fade(WHITE,.72f);
    if (layout->compact && (layout->controls.width < 210 || layout->controls.height < 135)) {
        UiDrawText(homeMap.pointPinned ? "SURVEY PIN" : "MAP CENTER",x,y,13,soft);
        UiDrawText(TextFormat("F%d  %d %d",(int)a.face,a.u,a.v),x,y+18,13,WHITE);
        if (!point.present)
            UiDrawText(island ? "No island here" : "No passage here",x,y+36,13,soft);
        else {
            UiDrawText(TextFormat("%d to %d m",span.low,span.high-1),x,y+36,13,WHITE);
            const char *detail = island ? TextFormat("Rock %d m",span.high-span.low) :
                TextFormat("%s  Wet %d m",point.shaft ? "Shaft" : "Cave",span.waterEnd-span.low);
            UiDrawText(detail,x,y+54,13,soft);
        }
        return;
    }
    UiDrawText(homeMap.pointPinned ? "SURVEY PIN" : "MAP CENTER",x,y,14,soft);
    UiDrawText(TextFormat("Face %d   U %d   V %d",(int)a.face,a.u,a.v),x,y+gap,15,WHITE);
    if (!point.present) {
        UiDrawText(island ? "No island here" : "No passage here",x,y+2*gap,15,soft);
    } else if (island) {
        UiDrawText(TextFormat("Top %d m   Base %d m",span.high,span.low),x,y+2*gap,15,WHITE);
        UiDrawText(TextFormat("Rock thickness %d m",span.high-span.low),x,y+3*gap,14,soft);
    } else {
        UiDrawText(TextFormat("Floor %d m   Roof %d m",span.low,span.high),x,y+2*gap,15,WHITE);
        int depth = span.waterEnd-span.low;
        UiDrawText(depth ? TextFormat("Water %d m deep at %d m",depth,span.waterEnd) : "Dry floor",
                   x,y+3*gap,14,depth ? (Color){110,225,244,255} : soft);
        UiDrawText(TextFormat("%s   Air gap %d m",point.shaft ? "Open shaft" : "Gallery",span.high-span.waterEnd),
                   x,y+4*gap,14,point.shaft ? (Color){255,185,72,255} : soft);
    }
    if (layout->compact) {
        UiDrawText(island ? "Green rock   Dark gaps" : "Blue water   Gold shafts",x,y+5*gap,13,soft);
        UiDrawText("Click to pin   R to recenter",x,y+6*gap,13,soft);
        return;
    }
    MapDrawSection(layout, y);
    y += 6*gap;
    UiDrawText(island ? "HANGING ROCK" : "CAVE PASSAGES",x,y,14,soft);
    const char *names[] = {"No layer", island ? "Rock shelf" : "Dry floor", "Water", "Shaft between caves"};
    HomeWorldMapTerrainCell key = {.slice=homeMap.slice,.span={0,290,0}};
    for (int i=0; i<(island ? 2 : 4); ++i) {
        key.missing = i==0;
        key.waterDepth = i==2 ? 38 : 0;
        key.shaft = i==3;
        int rowY = y+23+22*i;
        Rectangle box = {x,rowY,14,14};
        DrawRectangleRec(box,HomeWorldMapTerrainColor(key));
        DrawRectangleLinesEx(box,1,Fade(WHITE,.32f));
        UiDrawText(names[i],x+22,rowY-1,14,soft);
    }
    int end = (int)(layout->sidebar.y+layout->sidebar.height);
    UiDrawText("Click to pin   R to recenter",x,end-53,14,WHITE);
    UiDrawText("[ ]  Change layer",x,end-30,14,soft);
}

static void MapDrawSidebar(const HomeWorldMapLayout *layout,
                           const char *hoverTitle, const char *hoverDetail)
{
    if (homeMap.showGeology) {
        MapGeologyDraw(&homeMap.geology, layout->sidebar, homeMap.pointPinned,
                       homeMap.slice, homeMap.coreDepth);
        return;
    }
    MapDrawGlobe(layout);
    if (homeMap.relief.active) {
        MapReliefDrawControls(&homeMap.relief.view,layout->controls,HomeWorldMapSelectedPoint(),
                             homeMap.pointPinned,homeMap.section.columns[MAP_SECTION_SIZE/2].cell);
        if (layout->controls.height >= 304 && layout->controls.width >= 477)
            MapDrawSection(layout,layout->controls.y);
        return;
    }
    if (homeMap.slice != MAP_SLICE_SURFACE) {
        MapDrawSurvey(layout);
        return;
    }
    int layerX = layout->controls.x, layerY = layout->controls.y;
    if (layout->controls.height >= 110)
        UiDrawText("LAYERS", layerX, layerY, 14, Fade(WHITE, 0.58f));
    const char *labels[] = {"Terrain", "Ecology", "Creatures", "Landmarks", "Subsurface liquids"};
    const char *shortLabels[] = {"Land", "Life", "Fauna", "Sites", "Liquids"};
    bool enabled[] = {
        homeMap.showTerrain, homeMap.showEcology,
        homeMap.showCreatures, homeMap.showLandmarks,
        homeMap.showSubsurfaceLiquids
    };
    for (int i = 0; i < 5; i++) {
        Rectangle row = MapLayerButton(layout, i);
        MapDrawLayerToggle(row, enabled[i],
                           UiMeasureText(labels[i],15)+26 > row.width ? shortLabels[i] : labels[i]);
    }

    if (layout->compact) {
        if (layout->controls.height >= 138) {
            BeginScissorMode(layerX,layerY,(int)layout->controls.width,(int)layout->controls.height);
            UiDrawText(hoverTitle, layerX, layerY + 112, 15, WHITE);
            if (UiMeasureText(hoverDetail,12) > layout->controls.width) {
                char detail[128];
                snprintf(detail, sizeof(detail), "%s", hoverDetail);
                char *split = strstr(detail,"   |   ");
                if (split) {
                    *split = '\0';
                    UiDrawText(detail, layerX, layerY + 132, 12, Fade(WHITE, .66f));
                    UiDrawText(split+7, layerX, layerY + 148, 12, Fade(WHITE, .66f));
                } else UiDrawText(detail, layerX, layerY + 132, 12, Fade(WHITE, .66f));
            } else UiDrawText(hoverDetail, layerX, layerY + 132, 12, Fade(WHITE, .66f));
            EndScissorMode();
        }
        return;
    }

    float legendY = layout->globe.y + layout->globe.height + 122.0f;
    UiDrawText("TERRAIN", (int)layout->sidebar.x, (int)legendY, 14,
               Fade(WHITE, 0.58f));
    MapDrawTerrainLegend(layout, legendY);

    float infoY = layout->sidebar.y + layout->sidebar.height - 72.0f;
    bool tightSidebar = layout->sidebar.height < 620.0f;
    float markerY = tightSidebar ? infoY - 34.0f : legendY + 154.0f;
    UiDrawText("MARKERS", (int)layout->sidebar.x, (int)markerY, 14,
               Fade(WHITE, 0.58f));
    const char *markerNames[] = {
        "Land", "Aquatic", "Aerial", "Hostile"
    };
    if (tightSidebar) {
        float markerWidth = layout->sidebar.width / 4.0f;
        for (int i = 0; i < 4; i++) {
            float markerX = layout->sidebar.x + (float)i * markerWidth;
            DrawCircle((int)markerX + 4, (int)markerY + 24, 3.0f,
                       MapEntityColor((EntityMapMarkerKind)i));
            UiDrawText(markerNames[i], (int)markerX + 11,
                       (int)markerY + 17, 11, Fade(WHITE, 0.76f));
        }
    } else {
        float markerWidth = (layout->sidebar.width - 8.0f) * 0.5f;
        for (int i = 0; i < 4; i++) {
            int column = i % 2;
            int row = i / 2;
            float markerX = layout->sidebar.x +
                            (float)column * (markerWidth + 8.0f);
            DrawCircle((int)markerX + 7,
                       (int)markerY + 30 + row * 22, 4.0f,
                       MapEntityColor((EntityMapMarkerKind)i));
            UiDrawText(markerNames[i], (int)markerX + 22,
                       (int)markerY + 22 + row * 22, 14,
                       Fade(WHITE, 0.76f));
        }
    }

    DrawLine((int)layout->sidebar.x, (int)infoY - 12,
             (int)(layout->sidebar.x + layout->sidebar.width),
             (int)infoY - 12, Fade(WHITE, 0.16f));
    UiDrawText(hoverTitle, (int)layout->sidebar.x, (int)infoY, 17, WHITE);
    UiDrawText(hoverDetail, (int)layout->sidebar.x, (int)infoY + 25, 14,
               Fade(WHITE, 0.66f));
}

static void MapDrawEditorButton(Rectangle button, const char *label,
                                Color accent)
{
    bool hovered = CheckCollisionPointRec(GetMousePosition(), button);
    DrawRectangleRec(button, hovered ? Fade(accent, 0.42f)
                                     : Fade(accent, 0.24f));
    DrawRectangleLinesEx(button, 1.0f,
                         hovered ? Fade(accent, 0.92f)
                                 : Fade(WHITE, 0.34f));
    int width = UiMeasureText(label, 15);
    UiDrawText(label, (int)(button.x + (button.width - width) * 0.5f),
               (int)button.y + 8, 15, WHITE);
}

static void MapDrawMarkerEditor(const HomeWorldMapLayout *layout)
{
    if (!homeMap.markerEditorOpen) return;
    MapMarkerEditorLayout editor = MapEditorLayout(layout);
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  Fade(BLACK, 0.48f));
    DrawRectangleRec(editor.panel, (Color){ 24, 31, 33, 255 });
    DrawRectangleLinesEx(editor.panel, 1.5f, Fade(WHITE, 0.48f));
    UiDrawText(homeMap.markerEditorEditing ? "Edit map marker"
                                           : "Add map marker",
               (int)editor.panel.x + 24, (int)editor.panel.y + 16,
               21, WHITE);
    UiDrawText(TextFormat("XZ %.0f, %.0f", homeMap.markerEditorWorld.x,
                          homeMap.markerEditorWorld.y),
               (int)editor.panel.x + 24, (int)editor.panel.y + 42,
               13, Fade(WHITE, 0.58f));

    DrawRectangleRec(editor.input, (Color){ 11, 17, 19, 255 });
    DrawRectangleLinesEx(editor.input, 1.0f, Fade(WHITE, 0.48f));
    int nameFont = 19;
    while (nameFont > 13 &&
           UiMeasureText(homeMap.markerEditorName, nameFont) >
               (int)editor.input.width - 18) {
        nameFont--;
    }
    // The edit point is always at the end. Show its suffix without cutting a
    // UTF-8 codepoint, and keep the original name intact until confirmation.
    const char *visible = homeMap.markerEditorName;
    if (UiMeasureText(visible, nameFont) > (int)editor.input.width-18) {
        int room = (int)editor.input.width-18-UiMeasureText("...", nameFont);
        while (*visible && UiMeasureText(visible,nameFont) > room) {
            int bytes;
            GetCodepointNext(visible,&bytes);
            visible += bytes;
        }
        visible = TextFormat("...%s",visible);
    }
    UiDrawText(visible, (int)editor.input.x + 9, (int)editor.input.y + 11, nameFont, WHITE);
    if (((int)(GetTime() * 2.0) & 1) == 0) {
        int cursorX = (int)editor.input.x + 9 +
                      UiMeasureText(visible, nameFont) + 2;
        cursorX = (int)fminf((float)cursorX,
                             editor.input.x + editor.input.width - 7.0f);
        DrawLine(cursorX, (int)editor.input.y + 9,
                 cursorX, (int)(editor.input.y + editor.input.height) - 8,
                 WHITE);
    }

    for (int i = 0; i < MAP_MARKER_COLOR_COUNT; i++) {
        Rectangle swatch = editor.swatches[i];
        Color color = MapMarkerColorValue((MapMarkerColor)i);
        DrawCircleV((Vector2){ swatch.x + swatch.width * 0.5f,
                               swatch.y + swatch.height * 0.5f },
                    10.0f, color);
        if (homeMap.markerEditorColor == (MapMarkerColor)i) {
            DrawCircleLines((int)(swatch.x + swatch.width * 0.5f),
                            (int)(swatch.y + swatch.height * 0.5f),
                            13.0f, WHITE);
        }
    }

    if (homeMap.markerEditorEditing) {
        MapDrawEditorButton(editor.deleteButton, "Delete",
                            (Color){ 216, 72, 68, 255 });
    }
    MapDrawEditorButton(editor.cancelButton, "Cancel",
                        (Color){ 95, 108, 112, 255 });
    MapDrawEditorButton(editor.saveButton, "Save",
                        (Color){ 68, 161, 128, 255 });
    if (homeMap.markerEditorError[0] != '\0') {
        UiDrawText(homeMap.markerEditorError,
                   (int)editor.panel.x + 24,
                   (int)editor.panel.y + 164, 12,
                   (Color){ 242, 112, 96, 255 });
    }
}

static void MapRangeText(Vector2 target, char *out, size_t size)
{
    double ox = WorldSurfaceMapOriginX(), oz = WorldSurfaceMapOriginZ();
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(
        ox + homeMap.playerPosition.x, oz + homeMap.playerPosition.z);
    SurfaceMapProjection to = SurfaceProjectMapCoordinates(ox+target.x, oz+target.y);
    float bearing, metres;
    if (MapMarkerGreatCircle(from.longitude, from.latitude, to.longitude, to.latitude,
                             &bearing, &metres)) MapFormatDistance(out, size, metres);
    else if (size) out[0] = 0;
}

void HomeWorldMapDraw(void)
{
    if (!homeMap.open) return;
    HomeWorldMapLayout layout = MapLayoutForWindow(GetScreenWidth(), GetScreenHeight());
    HomeWorldMapBounds viewBounds = MapViewBounds(&layout);
    Vector2 mouse = GetMousePosition();
    char mapTitle[64];
    char surveyTitle[64];
    snprintf(mapTitle, sizeof(mapTitle), "%s Map", homeMap.surfaceName);
    snprintf(surveyTitle, sizeof(surveyTitle), "%s survey",
             homeMap.surfaceName);
    const char *hoverTitle = surveyTitle;
    char customHoverTitle[MAP_MARKER_NAME_SIZE] = { 0 };
    char hoverDetail[128];
    char height[24], width[24];
    // A meridian has a constant metric. Parallels contract near each pole.
    double latitude = SurfaceProjectMapCoordinates(0,
        viewBounds.centerZ + (double)WorldSurfaceMapOriginZ()).latitude;
    MapFormatDistance(height, sizeof(height), viewBounds.span);
    MapFormatDistance(width, sizeof(width), (float)(viewBounds.span*cos(latitude)));
    snprintf(hoverDetail, sizeof(hoverDetail), "Center %.0f, %.0f   |   Scroll to zoom",
             viewBounds.centerX, viewBounds.centerZ);

    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  Fade(BLACK, 0.72f));
    DrawRectangleRounded(layout.panel, 0.018f, 6,
                         (Color){ 22, 28, 29, 250 });
    DrawRectangleRoundedLinesEx(layout.panel, 0.018f, 6, 1.5f,
                                Fade(WHITE, 0.34f));
    if (layout.panel.width < 560) {
        const char *scale = TextFormat("%s x %s", width, height);
        int left = layout.panel.x+8;
        int right = layout.closeButton.x-10-UiMeasureText(scale,13);
        UiDrawText(UiMeasureText(mapTitle,16) < right-left-6 ? mapTitle : "Map",
                   left, (int)layout.panel.y+6, 16, WHITE);
        UiDrawText(scale, right, (int)layout.panel.y+8, 13, Fade(WHITE,.8f));
    } else {
        const char *title = UiMeasureText(mapTitle,25) > 224 ? "Surface Map" : mapTitle;
        UiDrawText(title, (int)layout.panel.x + 22, (int)layout.panel.y + 13, 25, WHITE);
        const char *scale = TextFormat("%s wide at center   /   %s tall", width, height);
        if (UiMeasureText(scale,14) > MapSliceButton(&layout,0).x-layout.panel.x-28)
            scale = TextFormat("%s wide   /   %s tall", width, height);
        UiDrawText(scale, (int)layout.panel.x+22, (int)layout.panel.y+42, 14, Fade(WHITE,.58f));
    }

    DrawRectangleRec(layout.map, (Color){ 11, 17, 19, 255 });
    BeginScissorMode((int)layout.map.x, (int)layout.map.y,
                     (int)layout.map.width, (int)layout.map.height);
    bool relief = homeMap.relief.active;
    bool surface = homeMap.slice == MAP_SLICE_SURFACE && !relief;
    bool terrain = (homeMap.showTerrain || !surface) && homeMap.textureReady;
    Rectangle raster = HomeWorldMapRasterRect(viewBounds, layout.map, homeMap.raster);
    if (relief) {
        if (homeMap.relief.rebuild) {
            MapReliefBuild(&homeMap.relief.view,homeMap.columns,homeMap.cells,homeMap.raster,cos(latitude));
            homeMap.relief.rebuild = false;
        }
        MapReliefDraw(&homeMap.relief,layout.map,MapReliefFrame(layout.map),
                      homeMap.showContours ? homeMap.interval : 0);
        MapDrawPlayer(&layout,viewBounds);
    } else if (terrain) {
        Rectangle source = {0, 0, homeMap.terrainTexture.width, homeMap.terrainTexture.height};
        DrawTexturePro(homeMap.terrainTexture, source, raster, Vector2Zero(), 0, WHITE);
    }
    if (surface && homeMap.showEcology) MapDrawHeat(raster);
    if (surface && homeMap.showSubsurfaceLiquids) MapDrawSubsurfaceLiquids(raster);
    if (!relief && terrain && homeMap.showContours) MapDrawContours(raster);

    if (surface && homeMap.showLandmarks) {
        for (int i = 0; i < homeMap.landmarkCount; i++) {
            HomeWorldMapLandmark *landmark = &homeMap.landmarks[i];
            if (!HomeWorldMapWorldVisible(viewBounds,
                                          (float)landmark->x,
                                          (float)landmark->z)) continue;
            Vector2 point = HomeWorldMapWorldToScreen(
                viewBounds, layout.map, (float)landmark->x,
                (float)landmark->z);
            MapDrawLandmark(point, landmark->kind,
                            MapLandmarkColor(landmark->kind));
            if (Vector2Distance(mouse, point) <= 9.0f) {
                hoverTitle = MapLandmarkName(landmark->kind);
                snprintf(hoverDetail, sizeof(hoverDetail),
                         "XZ %d, %d   |   elevation %d",
                         landmark->x, landmark->z, landmark->elevation);
            }
        }
    }

    EntityMapMarker markers[MAX_ENTITIES];
    int markerCount = surface && homeMap.showCreatures
        ? EntitiesCollectMapMarkers(markers, MAX_ENTITIES) : 0;
    for (int i = 0; i < markerCount; i++) {
        EntityMapMarker *marker = &markers[i];
        if (!HomeWorldMapWorldVisible(viewBounds, marker->position.x,
                                      marker->position.z)) continue;
        Vector2 point = HomeWorldMapWorldToScreen(
            viewBounds, layout.map, marker->position.x, marker->position.z);
        MapDrawEntityMarker(point, marker->kind);
        if (Vector2Distance(mouse, point) <= 9.0f) {
            hoverTitle = MapEntityKindName(marker);
            if (marker->evolvable) {
                snprintf(hoverDetail, sizeof(hoverDetail),
                         "Species %08X   |   XZ %.0f, %.0f",
                         marker->speciesId, marker->position.x,
                         marker->position.z);
            } else {
                snprintf(hoverDetail, sizeof(hoverDetail),
                         "XZ %.0f, %.0f", marker->position.x,
                         marker->position.z);
            }
        }
    }

    MapMarker customMarkers[MAP_MARKERS_PER_SURFACE];
    int customMarkerCount = MapMarkersCollect(
        MapCurrentSurface(), customMarkers, MAP_MARKERS_PER_SURFACE);
    uint32_t targetId = MapMarkersTargetId();
    for (int i = 0; i < customMarkerCount; i++) {
        MapMarker *marker = &customMarkers[i];
        if (!HomeWorldMapWorldVisible(viewBounds, marker->x, marker->z)) {
            continue;
        }
        MapReliefPoint anchor = MapProjection(layout.map,viewBounds,marker->x,marker->z);
        Vector2 point = anchor.screen;
        if (relief) MapReliefDrawAnchor(anchor,16);
        MapDrawCustomMarker(layout.map, point, marker, marker->id == targetId);
        if (Vector2Distance(mouse, point) <= 13.0f) {
            snprintf(customHoverTitle, sizeof(customHoverTitle), "%s",
                     marker->name);
            hoverTitle = customHoverTitle;
            char range[24];
            MapRangeText((Vector2){marker->x,marker->z}, range, sizeof(range));
            snprintf(hoverDetail, sizeof(hoverDetail), "XZ %.0f, %.0f   |   %s%s",
                     marker->x, marker->z, range,
                     marker->id == targetId ? "   |   navigation target" : "");
        }
    }

    Vector3 shipPosition = { 0 };
    if (MapShipPosition(&shipPosition) && (!relief || HomeWorldMapWorldVisible(viewBounds,shipPosition.x,shipPosition.z))) {
        MapDrawShipMarker(&layout, viewBounds, shipPosition);
        Vector2 shipPoint = MapClampToEdge(
            layout.map, MapProjection(layout.map,viewBounds,shipPosition.x,shipPosition.z).screen);
        if (Vector2Distance(mouse, shipPoint) <= 11.0f) {
            hoverTitle = "Parked ship";
            char range[24];
            MapRangeText((Vector2){shipPosition.x,shipPosition.z}, range, sizeof(range));
            snprintf(hoverDetail, sizeof(hoverDetail), "XZ %.0f, %.0f   |   %s",
                     shipPosition.x, shipPosition.z, range);
        }
    }
    if (!relief) MapDrawPlayer(&layout, viewBounds);
    if (homeMap.pointPinned && HomeWorldMapWorldVisible(viewBounds,homeMap.surveyPoint.x,homeMap.surveyPoint.y)) {
        MapReliefPoint anchor = MapProjection(layout.map,viewBounds,homeMap.surveyPoint.x,homeMap.surveyPoint.y);
        Vector2 p = anchor.screen;
        if (relief) MapReliefDrawAnchor(anchor,14);
        DrawRing(p,7,11,0,360,32,Fade(BLACK,.80f));
        DrawRing(p,8,10,0,360,32,WHITE);
    }
    EndScissorMode();

    DrawRectangleLinesEx(layout.map, 1.5f, Fade(WHITE, 0.45f));
    if (!relief && layout.map.width >= 410)
        UiDrawText("N", (int)(layout.map.x + layout.map.width * 0.5f - 5.0f),
                   (int)layout.map.y + 8, 14, Fade(WHITE, 0.8f));
    MapDrawIconButton(layout.zoomOutButton, 0);
    MapDrawIconButton(layout.zoomInButton, 1);
    MapDrawIconButton(layout.recenterButton, 2);
    MapReliefDrawButton(layout.map,relief);
    if (terrain) {
        const char *label = !homeMap.showContours ? "C   Contours off" : homeMap.interval ?
            TextFormat("C   Contours   %d m",homeMap.interval) : "C   No contours";
        if (UiMeasureText(label,14)+40 > layout.map.width)
            label = !homeMap.showContours ? "C   Off" : homeMap.interval ?
                TextFormat("C   %d m",homeMap.interval) : "C   None";
        int x = layout.map.x+10, y = layout.map.y+layout.map.height-32;
        DrawRectangle(x,y,UiMeasureText(label,14)+20,23,(Color){20,31,34,218});
        UiDrawText(label,x+9,y+4,14,WHITE);
    }
    if (MapGeologySupported(MapTerrainContext()))
        MapGeologyDrawButton(layout.map, homeMap.showGeology);
    MapDrawIconButton(layout.closeButton, 3);

    if (CheckCollisionPointRec(mouse, layout.zoomOutButton)) {
        hoverTitle = "Zoom out";
        snprintf(hoverDetail, sizeof(hoverDetail), "Show a wider region");
    } else if (CheckCollisionPointRec(mouse, layout.zoomInButton)) {
        hoverTitle = "Zoom in";
        snprintf(hoverDetail, sizeof(hoverDetail), "Show more terrain detail");
    } else if (CheckCollisionPointRec(mouse, layout.recenterButton)) {
        hoverTitle = "Center on player";
        snprintf(hoverDetail, sizeof(hoverDetail), "Return to your position");
    } else if (CheckCollisionPointRec(mouse, layout.closeButton)) {
        hoverTitle = "Close map";
        snprintf(hoverDetail, sizeof(hoverDetail), "Return to %s",
                 homeMap.surfaceName);
    } else if (CheckCollisionPointRec(mouse, layout.globeResetButton)) {
        hoverTitle = "Center globe";
        snprintf(hoverDetail, sizeof(hoverDetail), "Show your current surface");
    } else if (CheckCollisionPointRec(mouse, layout.globe)) {
        hoverTitle = "Global surface";
        float longitudeDegrees = homeMap.globeLongitude * RAD2DEG;
        float latitudeDegrees = homeMap.globeLatitude * RAD2DEG;
        snprintf(hoverDetail, sizeof(hoverDetail),
                 "Center %.1f %c   |   %.1f %c",
                 fabsf(longitudeDegrees), longitudeDegrees < 0.0f ? 'W' : 'E',
                 fabsf(latitudeDegrees), latitudeDegrees < 0.0f ? 'S' : 'N');
    }

    if (!homeMap.showGeology && surface && CheckCollisionPointRec(mouse, layout.map)) {
        Vector2 world = HomeWorldMapScreenToWorld(
            viewBounds, layout.map, mouse);
        MapSurfaceTerrainSample sample = MapTerrainAt(world);
        float u = (world.x - (homeMap.raster.centerX - homeMap.raster.span * 0.5f)) /
                  homeMap.raster.span;
        float v = ((homeMap.raster.centerZ + homeMap.raster.span * 0.5f) - world.y) /
                  homeMap.raster.span;
        float fauna = HomeWorldMapHeatSample(homeMap.heat, u, v);
        if (hoverTitle == surveyTitle) {
            TerrainSubsurfaceLiquidSummary liquid =
                TerrainSubsurfaceLiquidSummaryAt(
                    (int)floorf(world.x), (int)floorf(world.y),
                    (int)lroundf(sample.cell.elevation));
            if (homeMap.showSubsurfaceLiquids &&
                liquid.kind != TERRAIN_SUBSURFACE_LIQUID_NONE) {
                hoverTitle = liquid.kind == TERRAIN_SUBSURFACE_LIQUID_LAVA
                    ? "Lava cavity" : "Water cave";
                snprintf(
                    hoverDetail, sizeof(hoverDetail),
                    "XZ %.0f, %.0f   |   Y %d-%d   |   flooded %.0f%%",
                    world.x, world.y, liquid.minY, liquid.maxY,
                    liquid.floodedFraction * 100.0f);
            } else if (sample.cell.waterDepth > 0) {
                hoverTitle = MapTerrainName(sample.cell);
                snprintf(
                    hoverDetail, sizeof(hoverDetail),
                    "XZ %.0f,%.0f | fauna %.0f%%\nY %d | %d m | %s",
                    world.x, world.y, fauna * 100.0f,
                    sample.bathymetry.seabedY, sample.cell.waterDepth,
                    BathymetryZoneName(sample.bathymetry.zone));
            } else {
                hoverTitle = MapTerrainName(sample.cell);
                snprintf(
                    hoverDetail, sizeof(hoverDetail),
                    "XZ %.0f, %.0f   |   elevation %.0f   |   fauna %.0f%%",
                    world.x, world.y, sample.cell.elevation,
                    fauna * 100.0f);
            }
        }
    }
    MapDrawSlices(&layout);
    MapDrawSidebar(&layout, hoverTitle, hoverDetail);
    FieldLogDraw(&homeMap.fieldLog, layout.map, MapLogSite(),
                 (Vector2){homeMap.playerPosition.x, homeMap.playerPosition.z});
    MapDrawMarkerEditor(&layout);
}

void HomeWorldMapUnload(void)
{
    if (homeMap.textureReady) {
        UnloadTexture(homeMap.terrainTexture);
    }
    if (homeMap.relief.texture.id) UnloadTexture(homeMap.relief.texture);
    SurfaceGlobeUnload();
    memset(&homeMap, 0, sizeof(homeMap));
}
