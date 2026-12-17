/* Verify the regional relief mesh and inverse projection against synthetic
 * chart columns with a known ridge, suspended bed and gallery. Cover depth,
 * projection caching and the chart toolbar. This test does not cover
 * raylib texture uploads or live input. Those follow the same requirements
 * in docs/visual/planet-map-relief.dsl and its screenshot checks. */
#include "presentation/map_relief.h"
#include "presentation/homeworld_map_layout.h"
#include "world/surface_topology.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { N = HOMEWORLD_MAP_RASTER_SIZE };
static MapRelief view;
static MapSurfaceTerrainSample columns[N*N];
static HomeWorldMapTerrainCell cells[N*N];
static const HomeWorldMapBounds bounds = {0,0,1024};
static const Rectangle map = {40,84,596,596};

static void Prepare(HomeWorldMapSlice slice, float angle, float tilt)
{
    for (int i=0; i<N*N; ++i) {
        cells[i] = columns[i].cell;
        HomeWorldMapSelectSlice(&cells[i],slice,&columns[i].layers);
    }
    MapReliefBuild(&view,columns,cells,bounds,.82f);
    MapReliefOrbit(&view,angle-view.camera.azimuth,tilt-view.camera.tilt);
    assert(MapReliefRender(&view,596,0));
}

static void TestRoundTrip(void)
{
    Prepare(MAP_SLICE_SURFACE,0,35);
    assert(view.samples == N*N && view.renders == 1);
    assert(!MapReliefRender(&view,596,0));
    assert(MapReliefRender(&view,596,20));
    assert(!MapReliefRender(&view,596,20));
    assert(MapReliefRender(&view,1000,20) && view.size == MAP_RELIEF_MAX);
    assert(!MapReliefRender(&view,1000,20));
    MapReliefOrbit(&view,-721,120);
    assert(view.camera.azimuth == 359 && view.camera.tilt == 78);
    MapReliefOrbit(&view,1,-150);
    assert(view.camera.azimuth == 0 && view.camera.tilt == 12);
    MapReliefOrbit(&view,0,30);
    for (int i=0; i<24; ++i) {
        MapReliefOrbit(&view,15,0);
        assert(MapReliefRender(&view,596,0));
        Vector2 origin = {130,-260};
        MapReliefHit picked;
        MapReliefPoint p = MapReliefProject(&view,map,origin);
        assert(p.visible && p.present && MapReliefPick(&view,map,p.screen,&picked));
        assert(hypotf(origin.x-picked.world.x,origin.y-picked.world.y) < 4);
        Vector2 alias = {origin.x+SURFACE_EQUATOR_BLOCKS,origin.y};
        MapReliefPoint q = MapReliefProject(&view,map,alias);
        assert(q.visible && q.screen.x == p.screen.x && q.screen.y == p.screen.y);
        assert(!MapReliefPick(&view,map,(Vector2){41,85},&picked));
        assert(!MapReliefPick(&view,map,(Vector2){-1,100},&picked));
        assert(!MapReliefProject(&view,map,(Vector2){513,0}).present);
        if (i == 5) assert(MapReliefHeading(&view,(Vector2){0,-1}).x > .99f);
    }
}

static void TestRidge(void)
{
    for (int z=37; z<41; ++z) for (int x=0; x<N; ++x)
        columns[z*N+x].cell.elevation = 320;
    Prepare(MAP_SLICE_SURFACE,0,26);
    Vector2 origin = {0,100};
    MapReliefHit picked;
    MapReliefPoint behind = MapReliefProject(&view,map,origin);
    assert(behind.present && !behind.visible);
    assert(MapReliefPick(&view,map,behind.screen,&picked));
    assert(picked.elevation > 40);
    assert(picked.world.y < -70 && picked.world.y > -170);
    MapReliefOrbit(&view,180,0);
    assert(MapReliefRender(&view,596,0));
    MapReliefPoint front = MapReliefProject(&view,map,origin);
    assert(front.visible && MapReliefPick(&view,map,front.screen,&picked));
    assert(hypotf(origin.x-picked.world.x,origin.y-picked.world.y) < 4);
    memset(columns,0,sizeof(columns));
}

static void TestIntervals(void)
{
    for (int z=24; z<40; ++z) for (int x=20; x<44; ++x) {
        int i = z*N+x;
        assert(TerrainLayersAddCavity(&columns[i].layers,-200,-30,-110));
        columns[i].layers.lowerMask = columns[i].layers.shaftMask = 1;
        assert(TerrainLayersAddRock(&columns[i].layers,380,470));
    }
    columns[0].cell.waterDepth = 100;
    columns[0].waterEnd = 24;
    Prepare(MAP_SLICE_ISLAND,0,48);
    int i = 32*N+32;
    assert(view.samples == 16*24 && view.ground.cells[0].top == 24);
    assert(view.layer.cells[i].top == 470 && view.layer.cells[i].bottom == 380);
    Vector2 origin = {8,-8};
    MapReliefHit picked;
    MapReliefPoint p = MapReliefProject(&view,map,origin);
    assert(p.present && p.visible && MapReliefPick(&view,map,p.screen,&picked));
    assert(hypotf(picked.world.x-origin.x,picked.world.y-origin.y) < 4);
    assert(fabsf(picked.elevation-470) < .01f && !picked.ground);
    MapReliefPoint lower = MapReliefProject(&view,map,(Vector2){-400,0});
    assert(!lower.present && MapReliefPick(&view,map,lower.screen,&picked));
    assert(picked.ground && fabsf(picked.elevation) < .01f);
    // Ground visible below the overhang must not snap a pin onto its top.
    Vector2 exposed = MapReliefBase(&view,map,.5f,.5f);
    exposed.y -= -view.base*view.camera.vertical*view.camera.ct*view.camera.scale;
    assert(!MapReliefPick(&view,map,exposed,&picked));
    for (int k=MAP_SLICE_UPPER; k<=MAP_SLICE_LOWER; ++k) {
        Prepare((HomeWorldMapSlice)k,16,64);
        assert(view.samples == 16*24 && view.layer.cells[i].top == -200);
        assert(!view.layer.cells[i].contour);
        p = MapReliefProject(&view,map,origin);
        assert(p.present && p.visible && MapReliefPick(&view,map,p.screen,&picked));
        assert(hypotf(picked.world.x-origin.x,picked.world.y-origin.y) < 3);
        assert(!picked.ground && fabsf(picked.elevation+200) < .01f);
        p = MapReliefProject(&view,map,(Vector2){-400,0});
        assert(!p.present && !MapReliefPick(&view,map,p.screen,&picked));
    }
    memset(columns,0,sizeof(columns));
    Prepare(MAP_SLICE_UPPER,0,40);
    assert(!view.samples && !MapReliefPick(&view,map,(Vector2){338,382},&picked));
}

static void TestButton(void)
{
    for (int w=320; w<=1440; w+=5) for (int h=240; h<=900; h+=5) {
        HomeWorldMapLayout layout = MapLayoutForWindow(w,h);
        Rectangle r = MapReliefButton(layout.map);
        assert(r.x >= layout.map.x && r.x+r.width <= layout.map.x+layout.map.width);
        assert(r.y >= layout.map.y && r.y+r.height <= layout.map.y+layout.map.height);
        Rectangle buttons[] = {layout.zoomOutButton,layout.zoomInButton,
            layout.recenterButton,MapLogButton(layout.map)};
        for (int i=0; i<4; ++i) {
            Rectangle b = buttons[i];
            assert(r.x+r.width <= b.x || r.x >= b.x+b.width || r.y >= b.y+b.height);
        }
    }
}

int main(void)
{
    TestRoundTrip();
    TestRidge();
    TestIntervals();
    TestButton();
    puts("Regional relief projection and depth tests passed");
    return 0;
}
