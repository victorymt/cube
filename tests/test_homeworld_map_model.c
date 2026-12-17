#include "presentation/homeworld_map_model.h"
#include "world/terrain.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void TestZoomLevels(void)
{
    assert(HomeWorldMapSpanForLevel(-1) == 256.0f);
    assert(HomeWorldMapSpanForLevel(0) == 256.0f);
    assert(HomeWorldMapSpanForLevel(1) == 512.0f);
    assert(HomeWorldMapSpanForLevel(2) == 1024.0f);
    assert(HomeWorldMapSpanForLevel(3) == 2048.0f);
    // A round trip of tens of kilometres has to fit on one chart.
    assert(HomeWorldMapSpanForLevel(99) >= 128000.0f);
    for (int i=1; i<HOMEWORLD_MAP_ZOOM_LEVELS; ++i)
        assert(HomeWorldMapSpanForLevel(i) == 2*HomeWorldMapSpanForLevel(i-1));
}

static void TestCoordinateRoundTrip(void)
{
    HomeWorldMapBounds bounds = { -320.0f, 144.0f, 512.0f };
    Rectangle map = { 40.0f, 60.0f, 640.0f, 480.0f };
    const Vector2 positions[] = {
        { -320.0f, 144.0f },
        { -576.0f, -112.0f },
        { -64.0f, 400.0f },
        { -417.5f, 237.25f }
    };
    for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
        Vector2 screen = HomeWorldMapWorldToScreen(
            bounds, map, positions[i].x, positions[i].y);
        Vector2 world = HomeWorldMapScreenToWorld(bounds, map, screen);
        assert(fabsf(world.x - positions[i].x) < 0.001f);
        assert(fabsf(world.y - positions[i].y) < 0.001f);
    }
    assert(HomeWorldMapWorldVisible(bounds, -576.0f, -112.0f));
    assert(!HomeWorldMapWorldVisible(bounds, -576.1f, -112.0f));
}

static void TestSphericalSeamVisibility(void)
{
    HomeWorldMapBounds bounds = {
        (float)SURFACE_EQUATOR_BLOCKS * 0.5f - 4.0f, 0.0f, 256.0f
    };
    float wrappedX = -(float)SURFACE_EQUATOR_BLOCKS * 0.5f + 4.0f;
    Vector2 screen = HomeWorldMapWorldToScreen(
        bounds, (Rectangle){ 0.0f, 0.0f, 256.0f, 256.0f }, wrappedX, 0.0f);
    // Eight metres east across the wrap, exactly eight pixels at this zoom.
    assert(fabsf(screen.x - 136.0f) < .001f && fabsf(screen.y - 128.0f) < .001f);
    bounds.centerX = wrappedX;
    screen = HomeWorldMapWorldToScreen(bounds, (Rectangle){0,0,256,256},
                                      SURFACE_EQUATOR_BLOCKS*.5f-4,0);
    assert(fabsf(screen.x - 120.0f) < .001f && fabsf(screen.y - 128.0f) < .001f);
    bounds.centerX = SURFACE_EQUATOR_BLOCKS*.5f-4;
    assert(HomeWorldMapWorldVisible(bounds, wrappedX, 0.0f));
}

static void TestPolarChart(void)
{
    Vector2 northeast = HomeWorldMapHeading(PI / 4, PI / 3);
    assert(fabsf(northeast.x + 2 * northeast.y) < .0001f);
    assert(fabsf(hypotf(northeast.x, northeast.y) - 1) < .0001f);
    assert(HomeWorldMapHeading(0, PI / 2).y == -1);
    const float pole = SURFACE_POLE_TO_POLE_BLOCKS * 0.5f;
    const float edge = SURFACE_EQUATOR_BLOCKS * 0.5f;
    const Rectangle rect = {0, 0, 256, 256};
    for (int sign = -1; sign <= 1; sign += 2) {
        HomeWorldMapBounds b = {edge - 4, sign * (pole - 40), 256};
        Vector2 p = HomeWorldMapWorldToScreen(b, rect, 4 - edge, b.centerZ);
        assert(p.x == 136 && p.y == 128);
        // A point 64 rows across the pole has reflected latitude and a
        // half-turn in longitude. It must still overlay that same raster row.
        p = HomeWorldMapWorldToScreen(b, rect, -4, sign * (pole - 24));
        assert(p.x == 128 && p.y == 128 - sign * 64);
        assert(!HomeWorldMapWorldVisible(b, 1024, sign * (pole - 24)));
        Vector2 w = HomeWorldMapScreenToWorld(b, rect, p);
        Vector2 canonical = SurfaceCanonicalMapPosition(w.x, w.y, NULL);
        assert(canonical.x == -4 && canonical.y == sign * (pole - 24));
        // The inverse also applies to a chart panned past either pole.
        b.centerZ = sign * (pole + 40);
        p = HomeWorldMapWorldToScreen(b, rect, -4, sign * (pole - 24));
        assert(p.x == 128 && p.y == 128 + sign * 16);
    }
}

static void TestRegionalSurvey(void)
{
    Rectangle map = {0,0,640,640};
    HomeWorldMapBounds bounds = {310332.5f,166402.5f,HomeWorldMapSpanForLevel(8)};
    // The departure clearing and the ring pier now fit on one map.
    Vector2 pier = {336627.5625f,183694.171875f};
    assert(HomeWorldMapWorldVisible(bounds,pier.x,pier.y));
    Vector2 point = HomeWorldMapWorldToScreen(bounds,map,pier.x,pier.y);
    assert(point.x > 320 && point.y < 320); // north-east of the clearing
    Vector2 restored = HomeWorldMapScreenToWorld(bounds,map,point);
    assert(fabsf(restored.x-pier.x)<.04f && fabsf(restored.y-pier.y)<.04f);
    static HomeWorldMapTerrainCell cells[HOMEWORLD_MAP_RASTER_SIZE*HOMEWORLD_MAP_RASTER_SIZE];
    const int size = HOMEWORLD_MAP_RASTER_SIZE;
    for (int i=0; i<size*size; ++i) cells[i] = (HomeWorldMapTerrainCell){
        .biome=BIOME_MOUNTAIN, .elevation=3500, .seaLevel=80};
    cells[size+2].elevation = 4600;
    Color lit = HomeWorldMapReliefColor(cells,1,1,500,500);
    Color dark = HomeWorldMapReliefColor(cells,3,1,500,500);
    Color flat = HomeWorldMapReliefColor(cells,0,0,500,500);
    assert(lit.r > flat.r && flat.r > dark.r);
    cells[size+2].waterDepth = 5000;
    cells[size+2].elevation = -4920;
    assert(HomeWorldMapReliefColor(cells,1,1,500,500).r == flat.r);
    assert(HomeWorldMapReliefColor(cells,2,1,500,500).b ==
           HomeWorldMapTerrainColor(cells[size+2]).b);
    assert(HomeWorldMapReliefColor(cells,size-1,size-1,500,500).r == flat.r);
}

static void TestCaveSurvey(void)
{
    TerrainLayers layers = {0};
    assert(TerrainLayersAddCavity(&layers,-295,116,-197));
    assert(TerrainLayersAddCavity(&layers,154,257,154));
    assert(TerrainLayersAddRock(&layers,2896,3515));
    layers.lowerMask = 1;
    HomeWorldMapTerrainCell cell = {.elevation=953};
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_SURFACE,&layers);
    assert(!cell.missing && cell.elevation == 953);
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_ISLAND,&layers);
    assert(!cell.missing && cell.elevation == 3515 && cell.span.low == 2896);
    assert(!cell.shaft && !cell.waterDepth);
    Color island = HomeWorldMapTerrainColor(cell);
    assert(island.g > island.r && island.g > island.b);
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_UPPER,&layers);
    assert(!cell.missing && cell.elevation == 154 && cell.span.high == 257);
    assert(!cell.shaft && !cell.waterDepth);
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_LOWER,&layers);
    assert(!cell.missing && cell.elevation == -295 && cell.span.high == 116);
    assert(!cell.shaft && cell.waterDepth == 98);
    Color pool = HomeWorldMapTerrainColor(cell);
    assert(pool.b > pool.r && pool.g > pool.r);

    // The upper gallery ends before the aquifer. A dry lower gallery
    // remains on its own chart after its roof becomes the highest roof.
    layers.count = layers.cavities = 1;
    layers.spans[0].waterEnd = layers.spans[0].low;
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_UPPER,&layers);
    assert(cell.missing && !cell.shaft && !cell.waterDepth);
    Color blank = HomeWorldMapTerrainColor(cell);
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_ISLAND,&layers);
    assert(cell.missing);
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_LOWER,&layers);
    assert(!cell.missing && !cell.waterDepth && cell.elevation == -295);
    layers.lowerMask = 0;
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_LOWER,&layers);
    assert(cell.missing);
    // A dry upper cave below the datum must still be shown on the upper map.
    HomeWorldMapSelectSlice(&cell,MAP_SLICE_UPPER,&layers);
    assert(!cell.missing && cell.elevation == -295);

    layers.lowerMask = layers.shaftMask = 1;
    layers.spans[0] = (TerrainLayer){-295,257,-197};
    for (int i=MAP_SLICE_UPPER; i<=MAP_SLICE_LOWER; ++i) {
        HomeWorldMapSelectSlice(&cell,i,&layers);
        assert(cell.shaft && !cell.missing && cell.span.high == 257);
        assert(cell.elevation == -295 && cell.waterDepth == 98);
        Color shaft = HomeWorldMapTerrainColor(cell);
        assert(shaft.r > shaft.g && shaft.g > shaft.b);
    }
    // A narrow hanging bed beside voids must not pick up a phantom slope.
    layers = (TerrainLayers){0};
    assert(TerrainLayersAddRock(&layers,1800,1910));
    assert(TerrainLayersAddRock(&layers,2400,2560));
    const int n = HOMEWORLD_MAP_RASTER_SIZE;
    HomeWorldMapTerrainCell raster[HOMEWORLD_MAP_RASTER_SIZE*3];
    for (int i=0; i<3*n; ++i) HomeWorldMapSelectSlice(raster+i,MAP_SLICE_ISLAND,NULL);
    HomeWorldMapSelectSlice(raster+n+1,MAP_SLICE_ISLAND,&layers);
    assert(raster[n+1].elevation == 2560);
    assert(HomeWorldMapReliefColor(raster,0,1,4,4).r == blank.r);
    Color rim = HomeWorldMapReliefColor(raster,1,1,4,4);
    raster[n+2] = raster[n+1];
    assert(HomeWorldMapReliefColor(raster,1,1,4,4).g == rim.g);
}

static void TestTerrainPalette(void)
{
    Color colors[BIOME_SWAMP + 1];
    for (int biome = BIOME_PLAINS; biome <= BIOME_SWAMP; biome++) {
        HomeWorldMapTerrainCell cell = {
            .biome = (Biome)biome,
            .elevation = 83.0f,
            .seaLevel = 80.0f,
            .slope = 1.0f
        };
        colors[biome] = HomeWorldMapTerrainColor(cell);
        assert(colors[biome].a == 255);
        assert(strlen(HomeWorldMapBiomeName((Biome)biome, false)) > 0u);
    }
    for (int a = 0; a <= BIOME_SWAMP; a++) {
        for (int b = a + 1; b <= BIOME_SWAMP; b++) {
            assert(colors[a].r != colors[b].r ||
                   colors[a].g != colors[b].g ||
                   colors[a].b != colors[b].b);
        }
    }
    HomeWorldMapTerrainCell water = {
        .biome = BIOME_PLAINS,
        .elevation = 64.0f,
        .seaLevel = 80.0f,
        .waterDepth = 16
    };
    Color waterColor = HomeWorldMapTerrainColor(water);
    assert(waterColor.b > waterColor.r);
    water.elevation = (float)HOME_BATHYMETRY_MIN_SEABED_Y;
    water.waterDepth = HOME_BATHYMETRY_MAX_WATER_DEPTH;
    Color trenchColor = HomeWorldMapTerrainColor(water);
    assert(trenchColor.r < waterColor.r);
    assert(trenchColor.g < waterColor.g);
    assert(trenchColor.b < waterColor.b);
    assert(strcmp(HomeWorldMapBiomeName(BIOME_PLAINS, true), "Water") == 0);
}

static void TestPlanetTerrainPalette(void)
{
    Color colors[PLANET_BIOME_COUNT];
    for (int biome = 0; biome < PLANET_BIOME_COUNT; biome++) {
        HomeWorldMapTerrainCell cell = {
            .planetSurface = true,
            .planetBiome = (PlanetBiome)biome,
            .elevation = 84.0f,
            .seaLevel = 80.0f,
            .slope = 1.0f
        };
        colors[biome] = HomeWorldMapTerrainColor(cell);
        assert(colors[biome].a == 255);
    }
    for (int a = 0; a < PLANET_BIOME_COUNT; a++) {
        for (int b = a + 1; b < PLANET_BIOME_COUNT; b++) {
            assert(colors[a].r != colors[b].r ||
                   colors[a].g != colors[b].g ||
                   colors[a].b != colors[b].b);
        }
    }

    HomeWorldMapTerrainCell ocean = {
        .planetSurface = true,
        .planetBiome = PLANET_BIOME_OCEAN,
        .elevation = 72.0f,
        .seaLevel = 80.0f,
        .waterDepth = 8
    };
    Color shelfColor = HomeWorldMapTerrainColor(ocean);
    ocean.elevation = (float)BATHYMETRY_MIN_SEABED_Y;
    ocean.waterDepth = BATHYMETRY_MAX_WATER_DEPTH;
    Color trenchColor = HomeWorldMapTerrainColor(ocean);
    assert(trenchColor.r < shelfColor.r);
    assert(trenchColor.g < shelfColor.g);
    assert(trenchColor.b < shelfColor.b);

    HomeWorldMapTerrainCell lava = ocean;
    lava.planetBiome = PLANET_BIOME_LAVA_SEA;
    Color lavaColor = HomeWorldMapTerrainColor(lava);
    assert(lavaColor.r > lavaColor.g);
    assert(lavaColor.g > lavaColor.b);

    HomeWorldMapTerrainCell ice = ocean;
    ice.planetBiome = PLANET_BIOME_GLACIER;
    Color iceColor = HomeWorldMapTerrainColor(ice);
    assert(iceColor.b > iceColor.r);
}

static void TestHeatInterpolation(void)
{
    float heat[HOMEWORLD_MAP_HEAT_SIZE * HOMEWORLD_MAP_HEAT_SIZE] = { 0 };
    heat[0] = 0.25f;
    heat[HOMEWORLD_MAP_HEAT_SIZE - 1] = 0.5f;
    heat[(HOMEWORLD_MAP_HEAT_SIZE - 1) * HOMEWORLD_MAP_HEAT_SIZE] = 0.75f;
    heat[HOMEWORLD_MAP_HEAT_SIZE * HOMEWORLD_MAP_HEAT_SIZE - 1] = 1.0f;
    assert(fabsf(HomeWorldMapHeatSample(heat, 0.0f, 0.0f) - 0.25f) < 0.001f);
    assert(fabsf(HomeWorldMapHeatSample(heat, 1.0f, 1.0f) - 1.0f) < 0.001f);
    assert(HomeWorldMapHeatSample(NULL, 0.5f, 0.5f) == 0.0f);
}

static bool HasLandmark(const HomeWorldMapLandmark *landmarks, int count,
                        HomeWorldMapLandmarkKind kind)
{
    for (int i = 0; i < count; i++) {
        if (landmarks[i].kind == kind) return true;
    }
    return false;
}

static void TestLandmarkSelection(void)
{
    HomeWorldMapTerrainCell cells[
        HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE];
    for (int i = 0;
         i < HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE; i++) {
        cells[i] = (HomeWorldMapTerrainCell){
            .biome = BIOME_PLAINS,
            .elevation = 84.0f,
            .seaLevel = 80.0f
        };
    }
    int peak = 15 * HOMEWORLD_MAP_RASTER_SIZE + 15;
    cells[peak].elevation = 126.0f;
    for (int z = 30; z <= 34; z++) {
        for (int x = 30; x <= 34; x++) {
            cells[z * HOMEWORLD_MAP_RASTER_SIZE + x].biome = BIOME_FOREST;
        }
    }
    int fauna = 49 * HOMEWORLD_MAP_RASTER_SIZE + 49;
    cells[fauna].faunaActivity = 0.95f;
    for (int z = 8; z <= 10; z++) {
        cells[z * HOMEWORLD_MAP_RASTER_SIZE + 40].waterDepth = 12;
    }

    HomeWorldMapLandmark landmarks[HOMEWORLD_MAP_MAX_LANDMARKS];
    int count = HomeWorldMapSelectLandmarks(
        cells, (HomeWorldMapBounds){ 0.0f, 0.0f, 512.0f },
        landmarks, HOMEWORLD_MAP_MAX_LANDMARKS);
    assert(count > 0 && count <= HOMEWORLD_MAP_MAX_LANDMARKS);
    assert(HasLandmark(landmarks, count, HOMEWORLD_MAP_LANDMARK_PEAK));
    assert(HasLandmark(landmarks, count, HOMEWORLD_MAP_LANDMARK_SHORE));
    assert(HasLandmark(landmarks, count, HOMEWORLD_MAP_LANDMARK_FOREST));
    assert(HasLandmark(landmarks, count, HOMEWORLD_MAP_LANDMARK_FAUNA));
}

static void TestPlanetForestLandmark(void)
{
    HomeWorldMapTerrainCell cells[
        HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE];
    for (int i = 0;
         i < HOMEWORLD_MAP_RASTER_SIZE * HOMEWORLD_MAP_RASTER_SIZE; i++) {
        cells[i] = (HomeWorldMapTerrainCell){
            .planetSurface = true,
            .planetBiome = PLANET_BIOME_PLAINS,
            .elevation = 84.0f,
            .seaLevel = 80.0f
        };
    }
    for (int z = 30; z <= 34; z++) {
        for (int x = 30; x <= 34; x++) {
            cells[z * HOMEWORLD_MAP_RASTER_SIZE + x].planetBiome =
                PLANET_BIOME_FOREST;
        }
    }

    HomeWorldMapLandmark landmarks[HOMEWORLD_MAP_MAX_LANDMARKS];
    int count = HomeWorldMapSelectLandmarks(
        cells, (HomeWorldMapBounds){ 0.0f, 0.0f, 512.0f },
        landmarks, HOMEWORLD_MAP_MAX_LANDMARKS);
    assert(HasLandmark(landmarks, count, HOMEWORLD_MAP_LANDMARK_FOREST));
}

int main(void)
{
    TestZoomLevels();
    TestCoordinateRoundTrip();
    TestSphericalSeamVisibility();
    TestPolarChart();
    TestRegionalSurvey();
    TestCaveSurvey();
    TestTerrainPalette();
    TestPlanetTerrainPalette();
    TestHeatInterpolation();
    TestLandmarkSelection();
    TestPlanetForestLandmark();
    puts("homeworld map model tests passed");
    return 0;
}
