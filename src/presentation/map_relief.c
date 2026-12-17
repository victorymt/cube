#include "presentation/map_relief.h"

#include <float.h>
#include <math.h>
#include <string.h>

enum { N = HOMEWORLD_MAP_RASTER_SIZE };
enum { SKY, CUT, GROUND, LAYER };
static const Rectangle unit = {0,0,1,1};

static float Limit(float x, float low, float high)
{
    return fminf(high,fmaxf(low,x));
}

static unsigned char Byte(float x)
{
    return (unsigned char)Limit(x+.5f,0,255);
}

static Color Mix(Color a, Color b, float t)
{
    return (Color){Byte(a.r+(b.r-a.r)*t),Byte(a.g+(b.g-a.g)*t),Byte(a.b+(b.b-a.b)*t),255};
}

Rectangle MapReliefButton(Rectangle map)
{
    if (map.width < 350) return (Rectangle){map.x+10,map.y+46,30,30};
    return (Rectangle){map.x+map.width-148,map.y+10,100,30};
}

static MapReliefCell *Cell(MapReliefSheet *sheet, int x, int z)
{
    if (x < 0 || x >= N || z < 0 || z >= N) return NULL;
    MapReliefCell *cell = &sheet->cells[z*N+x];
    return cell->present ? cell : NULL;
}

// Each sample anchors the centre of a fan. Its four corners are shared
// only by existing neighbours, so a missing cell stays a full-sized hole.
static void Corners(MapReliefSheet *sheet)
{
    for (int z=0; z<=N; ++z) for (int x=0; x<=N; ++x) {
        float top=0, bottom=0;
        int count=0;
        for (int dz=-1; dz<=0; ++dz) for (int dx=-1; dx<=0; ++dx) {
            MapReliefCell *c = Cell(sheet,x+dx,z+dz);
            if (!c) continue;
            top += c->top;
            bottom += c->bottom;
            ++count;
        }
        if (count) sheet->edges[z*(N+1)+x] = (Vector2){top/count,bottom/count};
    }
}

static MapReliefCell Sample(HomeWorldMapTerrainCell cell, int waterEnd)
{
    if (cell.missing) return (MapReliefCell){0};
    bool water = cell.slice == MAP_SLICE_SURFACE && cell.waterDepth > 0;
    return (MapReliefCell){.present=true, .top=water ? waterEnd : cell.elevation,
        .bottom=cell.span.low, .contour=!water && !cell.shaft,
        .color=HomeWorldMapTerrainColor(cell)};
}

void MapReliefBuild(MapRelief *view, const MapSurfaceTerrainSample *columns,
                    const HomeWorldMapTerrainCell *cells, HomeWorldMapBounds bounds,
                    float eastScale)
{
    view->slice = cells[0].slice;
    view->bounds = bounds;
    view->samples = 0;
    view->dirty = true;
    float low = FLT_MAX, high = -FLT_MAX;
    bool island = view->slice == MAP_SLICE_ISLAND;
    for (int i=0; i<N*N; ++i) {
        MapReliefCell c = Sample(cells[i],columns[i].waterEnd);
        view->layer.cells[i] = c;
        if (c.present) {
            ++view->samples;
            low = fminf(low,island ? c.bottom : c.top);
            high = fmaxf(high,c.top);
        }
        if (island) {
            MapReliefCell ground = Sample(columns[i].cell,columns[i].waterEnd);
            ground.contour = false;
            ground.color = Mix(ground.color,(Color){35,66,79,255},.75f);
            if (c.present) ground.color = Mix(ground.color,(Color){15,26,37,255},.62f);
            view->ground.cells[i] = ground;
            if (ground.present) {
                low = fminf(low,ground.top);
                high = fmaxf(high,ground.top);
            }
        }
    }
    if (low > high) low = high = 0;
    view->low = low;
    view->high = high;
    // Keep a prominent ridge readable across chart scales. Very high
    // suspended beds are compressed so the ground remains in the frame.
    // Give the disconnected cave floors less vertical stretch than a
    // mountain range. A steep lip can otherwise hide an entire gallery.
    bool cave = view->slice >= MAP_SLICE_UPPER;
    float relief = cave ? .23f : .42f;
    view->exaggeration = fminf(cave ? 5 : 12,bounds.span*relief/fmaxf(1,high-low));
    view->camera.east = Limit(eastScale,.02f,1);
    view->camera.vertical = view->exaggeration/bounds.span;
    view->base = low-.052f/view->camera.vertical;
    view->camera.datum = (view->base+high)*.5f;
    for (int i=0; i<N*N; ++i) {
        MapReliefCell *c = &view->layer.cells[i];
        if (island) view->ground.cells[i].bottom = view->base;
        else if (view->slice == MAP_SLICE_SURFACE) c->bottom = view->base;
        else c->bottom = c->top-.026f/view->camera.vertical;
        if (!c->present || !c->contour || view->slice != MAP_SLICE_SURFACE) continue;
        float h = (c->top-low)/fmaxf(1,high-low);
        Color tint = h < .5f ? Mix((Color){39,94,99,255},(Color){152,166,107,255},2*h) :
            Mix((Color){152,166,107,255},(Color){255,231,194,255},2*h-1);
        c->color = Mix(c->color,tint,.49f);
    }
    Corners(&view->layer);
    if (island) Corners(&view->ground);
}

void MapReliefOrbit(MapRelief *view, float azimuthDelta, float tiltDelta)
{
    MapReliefCamera *c = &view->camera;
    float azimuth = fmodf(c->azimuth + azimuthDelta,360);
    if (azimuth < 0) azimuth += 360;
    float tilt = Limit(c->tilt + tiltDelta,12,78);
    if (azimuth != c->azimuth || tilt != c->tilt) view->dirty = true;
    c->azimuth = azimuth;
    c->tilt = tilt;
}

Vector2 MapReliefHeading(const MapRelief *view, Vector2 direction)
{
    const MapReliefCamera *c = &view->camera;
    float x = direction.x*c->east;
    float right = c->ca*x-c->sa*direction.y;
    float down = c->st*(c->sa*x+c->ca*direction.y);
    float length = fmaxf(1.e-6f,hypotf(right,down));
    return (Vector2){right/length,down/length};
}

// Orthographic camera in units of the north-south span. The third
// component increases towards the viewer and is stored per covered pixel.
static Vector3 Project(const MapRelief *view, float u, float v, float y)
{
    const MapReliefCamera *c = &view->camera;
    float x = (u-.5f)*c->east;
    float z = v-.5f;
    float height = (y-c->datum)*c->vertical;
    float near = c->sa*x+c->ca*z;
    return (Vector3){view->size*.5f+c->scale*(c->ca*x-c->sa*z),
        view->size*.5f+c->scale*(c->st*near-c->ct*height),
        c->scale*(c->ct*near+c->st*height)};
}

static int CornerIndex(int x, int z, int edge)
{
    return (z+(edge >= 2))*(N+1)+x+(edge == 1 || edge == 2);
}

// Interpolate the actual triangle under a marker, including the outer
// half-cell of the chart and the rim of each cave opening.
static float Height(const MapReliefSheet *sheet, int x, int z, Vector2 uv)
{
    float dx = (uv.x*N-x)*2-1, dz = (uv.y*N-z)*2-1;
    float ax = fabsf(dx), az = fabsf(dz);
    int edge = ax > az ? (dx > 0 ? 1 : 3) : (dz > 0 ? 2 : 0);
    float fraction = fmaxf(ax,az);
    float along = (float[]){dx,dz,-dx,-dz}[edge];
    float a = sheet->edges[CornerIndex(x,z,edge)].x;
    float b = sheet->edges[CornerIndex(x,z,(edge+1)%4)].x;
    return sheet->cells[z*N+x].top*(1-fraction)+.5f*((fraction-along)*a+(fraction+along)*b);
}

MapReliefPoint MapReliefProject(const MapRelief *view, Rectangle map, Vector2 world)
{
    if (!view->size || !HomeWorldMapWorldVisible(view->bounds,world.x,world.y))
        return (MapReliefPoint){.screen={-1,-1}};
    Vector2 uv = HomeWorldMapWorldToScreen(view->bounds,unit,world.x,world.y);
    int x = (int)Limit(uv.x*N,0,N-1), z = (int)Limit(uv.y*N,0,N-1);
    bool present = view->layer.cells[z*N+x].present;
    float y = view->base;
    if (present) y = Height(&view->layer,x,z,uv);
    else if (view->slice == MAP_SLICE_ISLAND && view->ground.cells[z*N+x].present)
        y = Height(&view->ground,x,z,uv);
    Vector3 p = Project(view,uv.x,uv.y,y);
    Vector2 screen = {map.x+p.x*map.width/view->size,map.y+p.y*map.height/view->size};
    if (p.x < 0 || p.y < 0 || p.x >= view->size || p.y >= view->size)
        return (MapReliefPoint){.screen={-1,-1}};
    int i = (int)p.y*view->size+(int)p.x;
    bool visible = present && view->face[i] == LAYER && view->depth[i] <= p.z+2;
    return (MapReliefPoint){screen,present,visible};
}

Vector2 MapReliefBase(const MapRelief *view, Rectangle map, float u, float v)
{
    Vector3 p = Project(view,u,v,view->base);
    return (Vector2){map.x+p.x*map.width/view->size,map.y+p.y*map.height/view->size};
}

bool MapReliefPick(const MapRelief *view, Rectangle map, Vector2 screen, MapReliefHit *hit)
{
    if (!view->size || map.width <= 0 || map.height <= 0) return false;
    float u = (screen.x-map.x)/map.width, v = (screen.y-map.y)/map.height;
    if (u < 0 || u >= 1 || v < 0 || v >= 1) return false;
    int x = (int)(u*view->size), z = (int)(v*view->size);
    int i = z*view->size+x;
    if (view->face[i] < GROUND) return false;
    const MapReliefCamera *c = &view->camera;
    float right = (x+.5f-view->size*.5f)/c->scale;
    float down = (z+.5f-view->size*.5f)/c->scale;
    float near = c->st*down+c->ct*view->depth[i]/c->scale;
    Vector2 uv = {.5f+(c->ca*right+c->sa*near)/c->east,
                  .5f-c->sa*right+c->ca*near};
    // The island chart is keyed to its top. A click on the ground below
    // an overhang must not teleport a pin onto the rock overhead.
    int cell = (int)Limit(uv.y*N,0,N-1)*N+(int)Limit(uv.x*N,0,N-1);
    if (view->face[i] == GROUND && view->layer.cells[cell].present) return false;
    *hit = (MapReliefHit){.world=HomeWorldMapScreenToWorld(view->bounds,unit,uv),
        .elevation=c->datum+(c->st*view->depth[i]/c->scale-c->ct*down)/c->vertical,
        .ground=view->face[i] == GROUND};
    return true;
}

// The depth buffer and picking transform are a matched pair. Inverse
// projection of a pixel recovers the same world point, even at overhangs.
static void Triangle(MapRelief *view, Vector3 a, Vector3 b, Vector3 c,
                     Color color, unsigned char face, bool contours)
{
    float bx = b.x-a.x, by = b.y-a.y, bz = b.z-a.z;
    float cx = c.x-a.x, cy = c.y-a.y, cz = c.z-a.z;
    float area = bx*cy-by*cx;
    if (fabsf(area) < 1.e-5f) return;
    float inverse = 1/area;
    float dx = (bz*cy-cz*by)*inverse;
    float dy = (cz*bx-bz*cx)*inverse;
    const MapReliefCamera *cam = &view->camera;
    float heightScale = 1/(cam->scale*cam->vertical);
    float slope = hypotf(cam->st*dx,cam->st*dy-cam->ct)*heightScale;
    int startX = (int)fmaxf(0,ceilf(fminf(a.x,fminf(b.x,c.x))-.5f));
    int startY = (int)fmaxf(0,ceilf(fminf(a.y,fminf(b.y,c.y))-.5f));
    int endX = (int)fminf(view->size-1,fmaxf(a.x,fmaxf(b.x,c.x))-.5f);
    int endY = (int)fminf(view->size-1,fmaxf(a.y,fmaxf(b.y,c.y))-.5f);
    bool lines = contours && view->interval > 0 && slope > .01f && slope < .8f*view->interval;
    float ceiling = (view->high-view->base)*.5f;
    for (int y=startY; y<=endY; ++y) {
        float v = y+.5f-a.y;
        for (int x=startX; x<=endX; ++x) {
            float u = x+.5f-a.x;
            float f = (u*cy-v*cx)*inverse, g = (v*bx-u*by)*inverse;
            if (f < -.00001f || g < -.00001f || f+g > 1.00001f) continue;
            float depth = a.z+u*dx+v*dy;
            int i = y*view->size+x;
            if (view->depth[i] >= depth) continue;
            view->depth[i] = depth;
            view->face[i] = face;
            Color pixel = color;
            float h = (cam->st*depth-cam->ct*(y+.5f-view->size*.5f))*heightScale;
            if (lines) {
                float level = roundf((cam->datum+h)/view->interval);
                float d = fabsf((cam->datum+h)-level*view->interval)/slope;
                bool major = (int)level%5 == 0;
                if (d < 1.15f) pixel = Mix(color,(Color){23,39,40,255},
                    (major ? .56f : .34f)*Limit((major ? 1.15f : .83f)-d,0,1));
            } else if (face == CUT) {
                float band = floorf(16*(h+ceiling)/(2*ceiling));
                float shade = .07f*((int)band%2)+.42f*(ceiling-h)/(2*ceiling);
                pixel = Mix(color,(Color){16,32,41,255},shade);
            }
            view->pixels[i] = pixel;
        }
    }
}

static Color Lit(Color color, float eastSlope, float southSlope)
{
    // Light comes from the northwest in world space. Slopes facing away
    // retain a cool skylight, so relief remains legible after orbiting.
    float normal = 1/sqrtf(1+eastSlope*eastSlope+southSlope*southSlope);
    float sun = (.62f*eastSlope+.45f*southSlope+.64f)*normal;
    float warm = fmaxf(0,sun)*.92f;
    return (Color){Byte(color.r*(.42f+warm)+3),Byte(color.g*(.48f+.94f*warm)+4),
                   Byte(color.b*(.61f+.76f*warm)+8),255};
}

static void Sheet(MapRelief *view, MapReliefSheet *sheet, unsigned char face)
{
    static const int dx[] = {0,1,0,-1}, dz[] = {-1,0,1,0};
    static const float light[] = {.88f,.60f,.72f,1};
    float gradient = N*view->camera.vertical;
    for (int z=0; z<N; ++z) for (int x=0; x<N; ++x) {
        MapReliefCell *cell = Cell(sheet,x,z);
        if (!cell) continue;
        Vector3 center = Project(view,(x+.5f)/N,(z+.5f)/N,cell->top);
        Vector3 p[4];
        Vector2 h[4], uv[4];
        for (int e=0; e<4; ++e) {
            int i = CornerIndex(x,z,e);
            h[e] = sheet->edges[i];
            uv[e] = (Vector2){(i%(N+1))/(float)N,(i/(N+1))/(float)N};
            p[e] = Project(view,uv[e].x,uv[e].y,h[e].x);
        }
        for (int e=0; e<4; ++e) {
            int j = (e+1)%4;
            float out = (h[e].x+h[j].x-2*cell->top)*gradient;
            float along = (h[j].x-h[e].x)*gradient;
            Color color = Lit(cell->color,(dx[e]*out-dz[e]*along)/view->camera.east,
                              dz[e]*out+dx[e]*along);
            Triangle(view,center,p[e],p[j],color,face,cell->contour);
            if (Cell(sheet,x+dx[e],z+dz[e])) continue;
            Vector3 a = Project(view,uv[e].x,uv[e].y,h[e].y);
            Vector3 b = Project(view,uv[j].x,uv[j].y,h[j].y);
            Color side = Mix(cell->color,(Color){111,96,81,255},.74f);
            side = Mix((Color){21,37,47,255},side,light[e]);
            Triangle(view,p[e],p[j],a,side,CUT,false);
            Triangle(view,a,p[j],b,side,CUT,false);
        }
    }
}

bool MapReliefRender(MapRelief *view, int size, int interval)
{
    size = size > MAP_RELIEF_MAX ? MAP_RELIEF_MAX : size;
    if (size <= 0 || (!view->dirty && size == view->size && interval == view->interval))
        return false;
    view->size = size;
    view->interval = interval;
    view->dirty = false;
    ++view->renders;
    MapReliefCamera *c = &view->camera;
    c->ca = cosf(c->azimuth*DEG2RAD);
    c->sa = sinf(c->azimuth*DEG2RAD);
    c->ct = cosf(c->tilt*DEG2RAD);
    c->st = sinf(c->tilt*DEG2RAD);
    float width = fabsf(c->ca)*c->east+fabsf(c->sa);
    float height = (fabsf(c->sa)*c->east+fabsf(c->ca))*c->st+
                   (view->high-view->base)*c->vertical*c->ct;
    c->scale = size*fminf(.92f/width,.78f/height);
    for (int i=0; i<size*size; ++i) view->depth[i] = -FLT_MAX;
    memset(view->pixels,0,sizeof(Color)*size*size);
    memset(view->face,SKY,size*size);
    if (view->slice == MAP_SLICE_ISLAND) Sheet(view,&view->ground,GROUND);
    Sheet(view,&view->layer,LAYER);
    return true;
}
