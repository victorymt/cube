/* Verify that the regional geology panel samples the same physical cells as
 * terrain generation. Cover slice boundaries, a shared shaft, missing rock,
 * cache invalidation and the 320x240 minimum window. The chart replay covers
 * input and drawing without requiring a GPU for this test. */
#include "presentation/map_geology.h"
#include "world/block_types.h"
#include "presentation/render_ui.h"
#include <string.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>

static bool Inside(Rectangle r, Rectangle a)
{
    return a.width > 0 && a.height > 0 && a.x >= r.x && a.y >= r.y &&
           a.x+a.width <= r.x+r.width+.01f && a.y+a.height <= r.y+r.height+.01f;
}

// Draw through the actual panel layout without opening a window. Record the
// bounds of every text call and check all pairs, including the numerals.
static Rectangle sidebar, labels[64];
static int labelCount;
int UiMeasureText(const char *text, int size)
{ return (int)ceilf(strlen(text)*size*.50f); }
void UiDrawText(const char *text, int x, int y, int size, Color color)
{
    (void)color;
    Rectangle a = {x,y,UiMeasureText(text,size),size};
    assert(Inside(sidebar,a));
    for (int i=0; i<labelCount; ++i) {
        Rectangle b = labels[i];
        assert(a.x+a.width <= b.x || b.x+b.width <= a.x ||
               a.y+a.height <= b.y || b.y+b.height <= a.y);
    }
    assert(labelCount < 64);
    labels[labelCount++] = a;
}
void DrawLine(int x, int y, int x2, int y2, Color c)
{ (void)x; (void)y; (void)x2; (void)y2; (void)c; }
void DrawRectangle(int x, int y, int w, int h, Color c)
{ (void)x; (void)y; (void)w; (void)h; (void)c; }
void DrawRectangleLines(int x, int y, int w, int h, Color c)
{ (void)x; (void)y; (void)w; (void)h; (void)c; }
void DrawRectangleRounded(Rectangle r, float radius, int steps, Color c)
{ (void)r; (void)radius; (void)steps; (void)c; }
void DrawTriangle(Vector2 a, Vector2 b, Vector2 c, Color color)
{ (void)a; (void)b; (void)c; (void)color; }

static void CheckPanel(const MapGeology *geo)
{
    const int windows[][2] = {{320,240},{320,580},{360,640},{430,280},{640,480},
        {900,700},{1024,768},{1280,720},{1600,900},{3840,2160}};
    for (unsigned i=0; i<sizeof(windows)/sizeof(*windows); ++i) {
        sidebar = MapLayoutForWindow(windows[i][0],windows[i][1]).sidebar;
        for (int s=0; s<MAP_SLICE_COUNT; ++s) {
            labelCount = 0;
            MapGeologyDraw(geo,sidebar,i%2,s,i%2 ? MAP_CORE_DEPTH : 0);
            assert(labelCount >= 4);
        }
    }
}

static void TestGeometry(void)
{
    for (int w = 320; w <= 1760; w += 4) for (int h = 240; h <= 1080; h += 3) {
        HomeWorldMapLayout view = MapLayoutForWindow(w,h);
        Rectangle button = MapGeologyButton(view.map);
        Rectangle track = MapGeologyTrack(view.sidebar);
        assert(Inside(view.map,button) && Inside(view.sidebar,track));
        assert(button.y >= view.recenterButton.y + view.recenterButton.height);
        assert(button.y+button.height <= view.map.y+view.map.height-32 ||
               button.x >= view.map.x+200);
        assert(track.width >= MAP_CORE_DEPTH+1 && track.height >= 24);
        assert(MapGeologyDepthAt(track,track.x-1) == 0);
        assert(MapGeologyDepthAt(track,track.x+track.width) == MAP_CORE_DEPTH);
        for (int d=0; d<=MAP_CORE_DEPTH; ++d) {
            float center = floorf(track.x) + floorf(track.width) * (d+.5f)/(MAP_CORE_DEPTH+1);
            assert(MapGeologyDepthAt(track,center) == d);
        }
    }
}

static void CheckColumn(const MapGeology *geo, const TerrainCubeContext *terrain)
{
    TerrainCubeColumn column;
    assert(geo->ready && TerrainCubeSampleColumn(terrain,geo->address,&column));
    CheckPanel(geo);
    assert(geo->site.province == column.terrain.strata.kind);
    assert(geo->site.watershed == column.terrain.landform.watershed);
    assert(geo->cores[0].blocks[0] == geo->site.ground);
    assert(geo->cores[0].blocks[8] == geo->site.below);
    for (int i=0; i<MAP_SLICE_COUNT; ++i) {
        const MapCore *core = &geo->cores[i];
        HomeWorldMapTerrainCell cell = {0};
        HomeWorldMapSelectSlice(&cell,i,&column.terrain.strata.layers);
        if (cell.missing) {
            assert(core->count == 0);
            continue;
        }
        assert(core->count == MAP_CORE_DEPTH+1);
        int y = i == MAP_SLICE_SURFACE ? (int)lroundf(column.terrain.elevation) :
            i == MAP_SLICE_ISLAND ? cell.span.high-1 : cell.span.low-1;
        assert(core->topY == y);
        for (int d=0; d<core->count; ++d) {
            BlockType block;
            assert(TerrainCubeBlock(terrain,&column,y-d,&block));
            assert(block == core->blocks[d]);
            assert(BlockMaterialFor(block)->densityKgM3 > 0);
        }
    }
}

int main(void)
{
    TestGeometry();
    WorldSurfaceSnapshot world = {.context = {.active = true, .kind = WORLD_SURFACE_HOME,
        .topology = SURFACE_TOPOLOGY_CUBE_V2, .seed = 1448040515u}};
    TerrainCubeContext *terrain = TerrainCubeContextCreate(&world,TERRAIN_VARIED,42);
    assert(MapGeologySupported(terrain));
    MapGeology geo = {0};
    SurfaceAddress pin = {0,SURFACE_FACE_POS_X,253265,224861,0};
    assert(MapGeologyRefresh(&geo,terrain,pin,false));
    CheckColumn(&geo,terrain);
    assert(geo.cores[MAP_SLICE_UPPER].topY == 153);
    assert(geo.cores[MAP_SLICE_LOWER].topY == -296);
    assert(geo.cores[MAP_SLICE_ISLAND].topY == 3514);
    assert(geo.cores[MAP_SLICE_ISLAND].blocks[0] == BLOCK_STONE);
    pin.radial = 900;
    assert(!MapGeologyRefresh(&geo,terrain,pin,false) && geo.ready);
    assert(!MapGeologyRefresh(&geo,terrain,pin,true) && geo.ready);
    SurfaceAddress shaft = {0,SURFACE_FACE_POS_X,253521,224509,0};
    assert(!MapGeologyRefresh(&geo,terrain,shaft,true) && !geo.ready);
    assert(MapGeologyRefresh(&geo,terrain,shaft,false));
    CheckColumn(&geo,terrain);
    assert(geo.cores[MAP_SLICE_UPPER].count > 0);
    assert(geo.cores[MAP_SLICE_UPPER].topY == geo.cores[MAP_SLICE_LOWER].topY);
    SurfaceAddress river = {0,SURFACE_FACE_POS_X,54256,234737,0};
    assert(MapGeologyRefresh(&geo,terrain,river,false));
    CheckColumn(&geo,terrain);
    assert(geo.site.ground == BLOCK_RIVER_PEBBLES && geo.cores[MAP_SLICE_ISLAND].count == 0);
    assert(BlockMaterialFor(geo.site.ground)->densityKgM3 == 1710);
    --geo.generation;
    assert(MapGeologyRefresh(&geo,terrain,river,false) && geo.generation == 42);
    ++geo.seed;
    assert(MapGeologyRefresh(&geo,terrain,river,false) && geo.seed == world.context.seed);
    SurfaceAddress seam = {0,SURFACE_FACE_NEG_Y,0,SURFACE_FACE_BLOCKS-1,0};
    assert(MapGeologyRefresh(&geo,terrain,seam,false));
    CheckColumn(&geo,terrain);
    seam.bodyId = 99;
    assert(!MapGeologyRefresh(&geo,terrain,seam,false) && !geo.ready);
    TerrainCubeContextRelease(terrain);
    terrain = TerrainCubeContextCreate(&world,TERRAIN_FLAT,43);
    assert(terrain && !MapGeologySupported(terrain));
    assert(!MapGeologyRefresh(&geo,terrain,river,false) && !geo.ready);
    TerrainCubeContextRelease(terrain);
    assert(!MapGeologySupported(NULL));
    puts("Map geology samples and layout passed");
    return 0;
}
