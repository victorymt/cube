#include "presentation/map_geology.h"

#include "presentation/render_ui.h"
#include "world/block_types.h"

#include <math.h>

static const Color mint = {120, 230, 193, 255};
static const Color amber = {255, 195, 91, 255};
static const Color pale = {184, 209, 207, 255};
static const Color ink = {14, 25, 28, 255};

static const char *Province(TerrainProvinceKind kind)
{
    switch (kind) {
    case PROVINCE_RIFT: return "Rift";
    case PROVINCE_VOLCANO: return "Volcanic field";
    case PROVINCE_GLACIER: return "Glacial valley";
    case PROVINCE_PINNACLE: return "Pinnacles";
    case PROVINCE_HEADLAND: return "Headland";
    case PROVINCE_KARST: return "Karst";
    default: return NULL;
    }
}

static const char *BedName(HomeWorldMapSlice slice)
{
    switch (slice) {
    case MAP_SLICE_ISLAND: return "Island top";
    case MAP_SLICE_UPPER: return "Upper floor";
    case MAP_SLICE_LOWER: return "Lower floor";
    default: return "Ground";
    }
}

// The chart uses the same measured advance for the bundled and fallback fonts.
static void Label(const char *text, int x, int y, int width, int size, Color color)
{
    while (size > 11 && UiMeasureText(text,size) > width) --size;
    if (UiMeasureText(text,size) <= width) UiDrawText(text,x,y,size,color);
}

static void Pair(const char *label, const char *value, int x, int y, int width, int size)
{
    int right = x+width-UiMeasureText(value,size);
    if (right < x) {
        Label(value,x,y,width,size,WHITE);
        return;
    }
    Label(label,x,y,right-x-4,size,pale);
    UiDrawText(value,right,y,size,WHITE);
}

void MapGeologyDrawButton(Rectangle map, bool open)
{
    Rectangle r = MapGeologyButton(map);
    bool hover = CheckCollisionPointRec(GetMousePosition(),r);
    const char *label = r.width < 60 ? "G" : open ? "Back   G" : "Geology   G";
    Color bg = open ? mint : hover ? (Color){71,98,97,255} : (Color){31,56,58,250};
    DrawRectangleRounded(r,.25f,4,bg);
    DrawRectangleRoundedLinesEx(r,.25f,4,1,Fade(mint,.6f));
    UiDrawText(label,r.x+(r.width-UiMeasureText(label,15))*.5f,r.y+7,15,open ? ink : WHITE);
}

static Color SampleColor(BlockType block)
{
    if (block == BLOCK_AIR) return (Color){12,19,25,255};
    return BlockBaseColor(block);
}

// Horizontal bands use the block palette. The graph below them shows how
// cutting resistance changes along the core, including voids in the rock.
static void DrawCore(Rectangle track, const MapCore *core, int depth, bool wide)
{
    int x = track.x, y = track.y, w = track.width, h = track.height;
    int band = h < 36 ? h : (int)fminf(42,h*.34f);
    int chart = h-band-5;
    int n = MAP_CORE_DEPTH+1;
    DrawRectangle(x,y,w,h,ink);
    for (int d=0; d<core->count; ++d) {
        int left = (w*d+n/2)/n, right = (w*(d+1)+n/2)/n;
        BlockType block = core->blocks[d];
        DrawRectangle(x+left,y,right-left,band,SampleColor(block));
        if (chart <= 0) continue;
        int bar = lroundf(chart*BlockMaterialFor(block)->hardness);
        DrawRectangle(x+left,y+h-bar,right-left,bar,(Color){43,112,105,255});
        DrawRectangle(x+left,y+h-bar-2,right-left,2,mint);
    }
    for (int d=0; d<=MAP_CORE_DEPTH; d+=8) {
        int u = x+w*(2*d+1)/(2*n);
        DrawLine(u,y,u,y+h,Fade(WHITE,.16f));
        if (wide) {
            const char *label = TextFormat("%d",d);
            int offset = UiMeasureText(label,14)/2;
            UiDrawText(label,u-offset,y+h+6,14,pale);
        }
    }
    DrawRectangleLines(x,y,w,h,Fade(WHITE,.28f));
    int u = x+w*(2*depth+1)/(2*n);
    DrawRectangle(u-2,y-2,5,h+4,Fade(BLACK,.7f));
    DrawRectangle(u-1,y-2,3,h+4,amber);
    if (wide) DrawTriangle((Vector2){u-6,y-7},(Vector2){u,y},(Vector2){u+6,y-7},amber);
}

static void DrawSite(const MapGeology *geo, Rectangle track, bool pinned, int y)
{
    const TerrainSite *site = &geo->site;
    const char *province = Province(site->province);
    const char *biome = HomeWorldMapBiomeName(geo->biome,geo->waterDepth > 0);
    const char *form = geo->landform == LANDFORM_DRY_CHANNEL ? "dry channel" :
        LandformKindName(geo->landform);
    if (geo->waterDepth && geo->landform == LANDFORM_UPLAND) form = "seabed";
    int x = track.x, w = track.width, half = (w-30)/2, right = x+w-half;
    SurfaceAddress a = geo->address;
    Pair(pinned ? "NATURAL SURVEY   /   PIN" : "NATURAL SURVEY   /   CENTER",
         TextFormat("F%d  %d  %d",a.face,a.u,a.v),x,y+12,w,15);
    Label(province ? TextFormat("%s  /  %s",province,biome) : biome,x,y+39,w-132,26,mint);
    UiDrawText(form,x+w-UiMeasureText(form,17),y+46,17,pale);
    DrawLine(x,y+76,x+w,y+76,Fade(pale,.26f));
    Pair("Ground",BlockName(site->ground),x,y+87,half,16);
    Pair("8 m down",BlockName(site->below),right,y+87,half,16);
    Pair("Moisture",TextFormat("%.0f%%",site->moisture*100),x,y+113,half,16);
    Pair("Slope",TextFormat("%.1f deg",atanf(site->slope)*RAD2DEG),right,y+113,half,16);
    Pair("Catchment",TextFormat("%.2f km2",site->catchment*1e-6f),x,y+139,half,16);
    if (geo->waterDepth) Pair("Water depth",TextFormat("%d m",geo->waterDepth),right,y+139,half,16);
    else Pair("Basin",site->watershed == LANDFORM_NONE ? "-" : TextFormat("%u",site->watershed),
              right,y+139,half,16);
    DrawLine(x,y+171,x+w,y+171,Fade(pale,.26f));
}

static const char *DescribeLayer(const MapGeology *geo, HomeWorldMapSlice slice)
{
    HomeWorldMapTerrainCell cell = {0};
    HomeWorldMapSelectSlice(&cell,slice,&geo->layers);
    if (slice == MAP_SLICE_SURFACE)
        return TextFormat("Ground at %d m   /   Mapped caves %d   /   Detached beds %d",
            geo->site.groundY,geo->layers.cavities,geo->layers.count-geo->layers.cavities);
    TerrainLayer s = cell.span;
    if (slice == MAP_SLICE_ISLAND)
        return TextFormat("Detached bed   /   %d to %d m   /   %d m thick",s.low,s.high-1,s.high-s.low);
    return TextFormat("%s   /   Water %d m   /   Air %d m   /   Roof at %d m",
        cell.shaft ? "Shaft" : "Gallery",s.waterEnd-s.low,s.high-s.waterEnd,s.high);
}

static void DrawMaterial(Rectangle track, const MapCore *core, int depth)
{
    int x = track.x, y = track.y+track.height+36, w = track.width;
    int half = (w-30)/2, right = x+w-half;
    BlockType block = core->blocks[depth];
    const BlockMaterial *m = BlockMaterialFor(block);
    DrawRectangle(x,y,24,24,SampleColor(block));
    DrawRectangleLines(x,y,24,24,pale);
    Label(BlockName(block),x+34,y-1,w-171,24,WHITE);
    const char *height = TextFormat("Y  %d m",core->topY-depth);
    UiDrawText(height,x+w-UiMeasureText(height,18),y+3,18,amber);
    Pair("Density",TextFormat("%g kg/m3",m->densityKgM3),x,y+43,half,16);
    Pair("Hardness",TextFormat("%.0f%%",m->hardness*100),right,y+43,half,16);
    Pair("Thermal",TextFormat("%g W/(m K)",m->thermalConductivity),x,y+71,half,16);
    Pair("Erodibility",TextFormat("%.0f%%",m->response.waterErodibility*100),right,y+71,half,16);
    Pair("Electric",TextFormat("%g S/m",m->electricalConductivity),x,y+99,half,16);
    Pair("Flammability",TextFormat("%.0f%%",m->response.flammability*100),right,y+99,half,16);
}

static void DrawCompact(const MapGeology *geo, Rectangle track, int y,
                        HomeWorldMapSlice slice, int depth, bool shortPanel)
{
    const MapCore *core = &geo->cores[slice];
    int x = track.x, w = track.width;
    const char *province = Province(geo->site.province);
    Label(province ? province : HomeWorldMapBiomeName(geo->biome, geo->waterDepth > 0),
          x,y+2,w,shortPanel ? 15 : 19,mint);
    if (!shortPanel) {
        Pair("Ground",BlockName(geo->site.ground),x,y+28,w,14);
        Pair("8 m down",BlockName(geo->site.below),x,y+47,w,14);
        Pair("Moisture",TextFormat("%.0f%%",geo->site.moisture*100),x,y+66,w,14);
        Pair("Slope",TextFormat("%.1f deg",atanf(geo->site.slope)*RAD2DEG),x,y+85,w,14);
    }
    Pair(BedName(slice),TextFormat("%d m",depth),x,track.y-21,w,14);
    if (depth >= core->count) return;
    DrawCore(track,core,depth,false);
    int top = track.y+track.height+6;
    BlockType block = core->blocks[depth];
    const BlockMaterial *m = BlockMaterialFor(block);
    Label(BlockName(block),x,top,w,shortPanel ? 15 : 18,amber);
    int gap = shortPanel ? 17 : 22;
    Pair("Density",TextFormat("%g kg/m3",m->densityKgM3),x,top+gap,w,13);
    Pair("Hardness",TextFormat("%.0f%%",m->hardness*100),x,top+2*gap,w,13);
    if (!shortPanel) {
        Pair("Thermal",TextFormat("%g W/(m K)",m->thermalConductivity),x,top+3*gap,w,13);
        Pair("Elevation",TextFormat("%d m",core->topY-depth),x,top+4*gap,w,13);
    }
    Label("< >  Depth   G  Back",x,top+(shortPanel ? 3 : 5)*gap,w,13,mint);
}

void MapGeologyDraw(const MapGeology *geo, Rectangle sidebar, bool pinned,
                    HomeWorldMapSlice slice, int depth)
{
    Rectangle panel = MapGeologyPanel(sidebar), track = MapGeologyTrack(sidebar);
    int x = track.x, y = panel.y, w = track.width;
    DrawRectangleRounded(panel,.035f,5,(Color){22,37,39,255});
    if (!geo->ready) {
        Label("Awaiting survey",x,y+12,w,16,pale);
        return;
    }
    const MapCore *core = &geo->cores[slice];
    bool wide = panel.width >= 440 && panel.height >= 510;
    if (wide) {
        DrawSite(geo,track,pinned,y);
        Pair(TextFormat("%s   /   Hardness by depth (m)",BedName(slice)),
             TextFormat("%d m",depth),x,y+188,w,16);
        if (depth < core->count) {
            DrawCore(track,core,depth,true);
            DrawMaterial(track,core,depth);
            Label(DescribeLayer(geo,slice),x,track.y+track.height+172,w,15,pale);
        }
        Label("Click to pin   /   Drag or use Left/Right for depth   /   G to return",
              x,y+panel.height-34,w,15,mint);
    } else DrawCompact(geo,track,y,slice,depth,panel.height < 326);
    if (depth >= core->count) {
        Label(core->count ? "Below bedrock" : slice == MAP_SLICE_ISLAND ?
              "No island here" : "No passage here",x,track.y+4,w,20,amber);
        Label("[ ]  Change layer",x,track.y+32,w,15,pale);
    }
}
