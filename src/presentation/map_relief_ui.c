#include "presentation/map_relief_ui.h"

#include "presentation/render_ui.h"

#include <math.h>

static const Color mint = {119,230,193,255};
static const Color soft = {176,202,202,255};
static const Color amber = {255,199,109,255};
static const Color deep = {15,30,36,255};

static void Label(const char *text, int x, int y, int width, int size, Color color)
{
    while (size > 11 && UiMeasureText(text,size) > width) --size;
    if (UiMeasureText(text,size) <= width) UiDrawText(text,x,y,size,color);
}

void MapReliefDrawButton(Rectangle map, bool active)
{
    Rectangle r = MapReliefButton(map);
    bool hover = CheckCollisionPointRec(GetMousePosition(),r);
    const char *label = r.width < 60 ? "V" : active ? "Flat   V" : "3D   V";
    Color fill = active ? mint : hover ? (Color){64,102,99,255} : (Color){31,56,58,250};
    Color ink = active ? deep : WHITE;
    DrawRectangleRounded(r,.25f,4,fill);
    DrawRectangleRoundedLinesEx(r,.25f,4,1,Fade(mint,.72f));
    if (r.width > 60) {
        int x = r.x+11, y = r.y+14;
        Vector2 a = {x,y}, b = {x+10,y-6}, c = {x+20,y}, d = {x+10,y+6};
        DrawLineEx(a,b,1.6f,ink);
        DrawLineEx(b,c,1.6f,ink);
        DrawLineEx(c,d,1.6f,ink);
        DrawLineEx(d,a,1.6f,ink);
        DrawLineEx((Vector2){x,y+4},(Vector2){x+10,y+10},1.4f,ink);
        DrawLineEx((Vector2){x+10,y+10},(Vector2){x+20,y+4},1.4f,ink);
        r.x += 27;
        r.width -= 27;
    }
    UiDrawText(label,r.x+(r.width-UiMeasureText(label,15))*.5f,r.y+7,15,ink);
}

static void Compass(const MapRelief *view, Rectangle map)
{
    if (map.width < 320) return;
    Vector2 origin = {map.x+42,map.y+84};
    Vector2 n = MapReliefHeading(view,(Vector2){0,-1});
    Vector2 tip = {origin.x+n.x*18,origin.y+n.y*18};
    Vector2 tail = {origin.x-n.x*15,origin.y-n.y*15};
    Vector2 a = {origin.x-n.y*4,origin.y+n.x*4};
    Vector2 b = {origin.x+n.y*4,origin.y-n.x*4};
    DrawCircleV(origin,30,Fade(deep,.84f));
    DrawCircleLinesV(origin,30,Fade(soft,.3f));
    DrawTriangle(tip,b,a,mint);
    DrawTriangle(tail,a,b,Fade(soft,.45f));
    DrawCircleV(origin,2,deep);
    UiDrawText("N",origin.x+n.x*23-4,origin.y+n.y*23-6,12,WHITE);
}

static void BaseGrid(const MapRelief *view, Rectangle frame)
{
    Vector2 a = MapReliefBase(view,frame,0,0);
    Vector2 b = MapReliefBase(view,frame,1,0);
    Vector2 c = MapReliefBase(view,frame,1,1);
    Vector2 d = MapReliefBase(view,frame,0,1);
    Color plate = {9,20,28,185};
    DrawTriangle(a,d,b,plate);
    DrawTriangle(b,d,c,plate);
    for (int i=0; i<=8; ++i) {
        float t = i/8.f;
        Color line = Fade(soft,i%8 == 0 ? .4f : i == 4 ? .26f : .11f);
        DrawLineEx(MapReliefBase(view,frame,t,0),MapReliefBase(view,frame,t,1),1,line);
        DrawLineEx(MapReliefBase(view,frame,0,t),MapReliefBase(view,frame,1,t),1,line);
    }
}

static void Hover(const MapRelief *view, Rectangle map, Rectangle frame)
{
    Vector2 mouse = GetMousePosition();
    if (map.width < 340 || !CheckCollisionPointRec(mouse,map) ||
        mouse.y < map.y+48 || mouse.y > map.y+map.height-45) return;
    MapReliefHit hit;
    if (!MapReliefPick(view,frame,mouse,&hit)) return;
    const char *name = hit.ground || view->slice == MAP_SLICE_SURFACE ? "Surface" :
        view->slice == MAP_SLICE_ISLAND ? "Island" : "Floor";
    const char *text = TextFormat("%s  ~%.0f m",name,hit.elevation);
    int w = UiMeasureText(text,14)+16;
    int x = mouse.x+16, y = mouse.y+18;
    if (x+w > map.x+map.width-4) x = mouse.x-w-16;
    if (y+25 > map.y+map.height-40) y = mouse.y-40;
    DrawRectangle(x,y,w,23,Fade(deep,.9f));
    UiDrawText(text,x+8,y+4,14,mint);
}

void MapReliefDraw(MapReliefChart *chart, Rectangle map, Rectangle frame, int interval)
{
    MapRelief *view = &chart->view;
    if (MapReliefRender(view,(int)map.width,interval) || !chart->texture.id) {
        if (chart->texture.id && chart->texture.width != view->size) {
            UnloadTexture(chart->texture);
            chart->texture = (Texture2D){0};
        }
        if (!chart->texture.id) {
            Image image = {view->pixels,view->size,view->size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            chart->texture = LoadTextureFromImage(image);
            if (chart->texture.id) SetTextureFilter(chart->texture,TEXTURE_FILTER_BILINEAR);
        } else UpdateTexture(chart->texture,view->pixels);
    }
    DrawRectangleGradientV(map.x,map.y,map.width,map.height,(Color){27,49,57,255},(Color){11,21,29,255});
    int step = (int)fmaxf(18,map.width/16);
    for (int x=map.x+step/2; x<map.x+map.width; x+=step)
        for (int y=map.y+step/2; y<map.y+map.height; y+=step)
            DrawCircle(x,y,1,Fade(soft,.18f));
    if (view->slice >= MAP_SLICE_UPPER) BaseGrid(view,frame);
    if (chart->texture.id)
        DrawTexturePro(chart->texture,(Rectangle){0,0,view->size,view->size},frame,(Vector2){0},0,WHITE);
    Compass(view,map);
    Hover(view,map,frame);
    if (view->samples == 0) {
        const char *text = view->slice == MAP_SLICE_ISLAND ? "No islands sampled" :
            view->slice == MAP_SLICE_SURFACE ? "No terrain sampled" : "No passage sampled";
        int w = UiMeasureText(text,14);
        int x = map.x+(map.width-w)/2, y = map.y+map.height*.30f;
        DrawRectangle(x-6,y-4,w+12,23,Fade(deep,.86f));
        UiDrawText(text,x,y,14,soft);
    }
}

// Hidden markers remain selectable as plotted coordinates. The broken
// halo distinguishes an inferred position from a visible surface feature.
void MapReliefDrawAnchor(MapReliefPoint point, float radius)
{
    if (point.visible) return;
    for (int i=0; i<360; i+=45) {
        DrawRing(point.screen,radius-2,radius+2,i,i+26,4,Fade(BLACK,.72f));
        DrawRing(point.screen,radius-1,radius+1,i,i+26,4,point.present ? amber : soft);
    }
}

void MapReliefDrawControls(const MapRelief *view, Rectangle controls,
                           HomeWorldMapSelection point, bool pinned, HomeWorldMapTerrainCell cell)
{
    int x = controls.x, y = controls.y, w = controls.width, h = controls.height;
    bool large = h >= 304;
    int gap = large ? 26 : 19;
    if (large && w >= 477) w = 228;
    int size = large ? 15 : 13;
    Label(pinned ? "RELIEF   /   SURVEY PIN" : "RELIEF   /   MAP CENTER",x,y,w,size,mint);
    const char *scale = TextFormat("%.0f deg   /   Tilt %.0f   /   Y x%.2f",
        view->camera.azimuth,view->camera.tilt,view->exaggeration);
    Label(scale,x,y+gap,w,size,WHITE);
    if (h < 128) {
        Label("Drag or Q / E to orbit",x,y+gap*2,w,size,soft);
        Label("Up / Down to tilt",x,y+gap*3,w,size,soft);
        return;
    }
    SurfaceAddress a = point.address;
    Label(TextFormat("Face %d   U %d   V %d",a.face,a.u,a.v),x,y+2*gap,w,size,soft);
    TerrainLayer span = point.span;
    const char *detail = !point.present ? "No layer here" :
        view->slice == MAP_SLICE_SURFACE ? TextFormat("Elevation  %.0f m",cell.elevation) :
        view->slice == MAP_SLICE_ISLAND ? TextFormat("Rock  %d to %d m",span.low,span.high-1) :
        TextFormat("Floor  %d m   Water  %d m",span.low,span.waterEnd-span.low);
    Label(detail,x,y+3*gap,w,size,WHITE);
    y += gap*4;
    if (h >= 164) {
        const char *status = point.focus.z < 0 ? "Outside chart" : point.focus.z == 0 ?
            "Gap in sampled layer" : point.focus.z == 1 ? "Behind terrain" :
            view->slice == MAP_SLICE_ISLAND ? "Island above shaded land" :
            view->slice != MAP_SLICE_SURFACE ? "Dry land / lake / shaft" : "Visible on terrain";
        Label(status,x,y,w,size,point.focus.z == 1 ? amber : soft);
        y += gap;
    }
    if (large) {
        y += 7;
        DrawLine(x,y,x+w,y,Fade(soft,.27f));
        y += 15;
        Label("VIEW CONTROLS",x,y,w,14,mint);
        y += gap;
    }
    Label("Drag or Q / E to orbit",x,y,w,size,WHITE);
    Label("Up / Down to tilt",x,y+gap,w,size,WHITE);
    if (h >= 155) Label("Click to pin   R to recenter",x,y+2*gap,w,size,soft);
    if (large) {
        Label("Wheel to zoom   WASD to pan",x,y+3*gap,w,size,soft);
        Label("Dashed ring   Hidden or absent",x,y+4*gap,w,size,soft);
    }
}
