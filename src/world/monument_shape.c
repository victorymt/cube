#include "world/monument_shape_internal.h"
#include <math.h>
#include <stddef.h>

void MonumentGroupAt(Mason *m, float x, float y, float z)
{
    m->x=x; m->y=y; m->z=z;
    MonumentShape *s = m->shape;
    if (s->groups >= MONUMENT_GROUP_LIMIT) { s->overflow=true; return; }
    s->group[s->groups++] = (MonumentGroup){.first=s->count};
}

static void Extend(MonumentGroup *g, Vector3 p, Vector3 size)
{
    Vector3 lo = {p.x-size.x,p.y-size.y,p.z-size.z};
    Vector3 hi = {p.x+size.x,p.y+size.y,p.z+size.z};
    if (!g->count) {
        g->low = lo;
        g->high = hi;
    } else {
        g->low.x = fminf(g->low.x,lo.x);
        g->low.y = fminf(g->low.y,lo.y);
        g->low.z = fminf(g->low.z,lo.z);
        g->high.x = fmaxf(g->high.x,hi.x);
        g->high.y = fmaxf(g->high.y,hi.y);
        g->high.z = fmaxf(g->high.z,hi.z);
    }
    ++g->count;
}

void MonumentTilt(Mason *m, MonumentDetail detail, MonumentFinish finish,
                  float x, float y, float z, float w, float h, float d, float angle)
{
    MonumentShape *s = m->shape;
    if (s->overflow) return;
    if (!s->groups || s->count>=MONUMENT_PART_LIMIT || !(w>0 && h>0 && d>0)) {
        s->overflow=true;
        return;
    }
    float c = cosf(angle), t = sinf(angle);
    Vector3 half = {.5f*w,.5f*h,.5f*d};
    Vector3 centre = {x+m->x,y+m->y,z+m->z};
    Vector3 size = {fabsf(c)*half.x+fabsf(t)*half.y,
                    fabsf(t)*half.x+fabsf(c)*half.y,half.z};
    s->part[s->count++] = (MonumentPart){centre,half,c,t,finish,detail};
    Extend(&s->bounds,centre,size);
    Extend(&s->group[s->groups-1],centre,size);
}

void MonumentBox(Mason *m, MonumentDetail level, MonumentFinish f,
                 float x, float y, float z, float w, float h, float d)
{
    MonumentTilt(m,level,f,x,y,z,w,h,d,0);
}

void MonumentBrace(Mason *m, MonumentDetail level, MonumentFinish f,
                   float a, float b, float x, float y, float z, float w, float d)
{
    MonumentTilt(m,level,f,(x+a)*.5f,(y+b)*.5f,z,hypotf(x-a,y-b)+w*.4f,
                 w,d,atan2f(y-b,x-a));
}

// A through hall with two open galleries. A single uninterrupted slab
// carries both the apron and the nave. Clear width stays above 26 metres
// for a ship, with smaller human-sized doors along either side.
void MonumentHall(Mason *m, float x, float y, float z)
{
    MonumentGroupAt(m,x,y,z);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-18,0,248,36,580);
    MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,0,42,0,156,8,326);
    for (int side=-1; side<=1; side+=2) {
        MonumentBox(m,RELIC_FRAME,RELIC_BRASS,side*60,9,0,15,3,325);
        MonumentBox(m,RELIC_WALK,RELIC_LIGHT,side*57,7.3f,0,1,.55f,318);
        for (int i=-4; i<=4; ++i) {
            float p = i*38;
            MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,side*41,19,p,12,38,9);
            MonumentBox(m,RELIC_WALK,RELIC_BRASS,side*40,2,p,15,4,13);
            MonumentBox(m,RELIC_WALK,RELIC_LIGHT,side*34.7f,17,p,1,20,2);
            MonumentBox(m,RELIC_WALK,RELIC_ARMOUR,side*68,4,p,4,8,4);
            MonumentBox(m,RELIC_WALK,RELIC_IRON,side*41,35,p,22,6,16);
            if (i<4 && i%3) {
                MonumentBox(m,RELIC_WALK,RELIC_BASALT,side*47,12,p+19,4,24,32);
                MonumentBox(m,RELIC_WALK,RELIC_COPPER,side*43,3,p+19,6,6,30);
            }
        }
        // The thin strips are flush inlays. Leave the approach level
        // even when a player crosses the marked lane diagonally.
        for (int i=-14; i<=14; ++i) {
            MonumentBox(m,RELIC_WALK,RELIC_AMBER,side*19,-.11f,i*19,1.4f,.24f,12);
            MonumentBox(m,RELIC_WALK,RELIC_ARMOUR,side*86,1.7f,i*19,4,3.4f,9);
            MonumentBox(m,RELIC_WALK,RELIC_LIGHT,side*86,3.61f,i*19,3,.43f,6);
        }
        for (int i=-3; i<=3; ++i) {
            float p = i*42;
            MonumentBox(m,RELIC_WALK,RELIC_ARMOUR,side*54,1.9f,p,1,3.8f,1);
            MonumentBox(m,RELIC_WALK,RELIC_ARMOUR,side*54,1.9f,p+4,1,3.8f,1);
            MonumentBox(m,RELIC_WALK,RELIC_BRASS,side*54,3.5f,p+2,1.25f,1,5.6f);
            MonumentBox(m,RELIC_WALK,RELIC_AMBER,side*54,2.93f,p+2,1,.16f,2.8f);
        }
    }
    for (int i=-4; i<=4; ++i) {
        MonumentBox(m,RELIC_WALK,RELIC_BASALT,0,36,i*38,82,4,8);
        MonumentBox(m,RELIC_WALK,RELIC_AMBER,0,33.6f,i*38,37,1,2);
    }
}

static uint32_t Next(uint32_t *h)
{
    *h = 1664525u * *h + 1013904223u;
    return *h>>8;
}

void MonumentRuins(Mason *m, float x, float y, float z, uint32_t key)
{
    MonumentGroupAt(m,x,y,z);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,-52,0,842,104,592);
    for (int row=-2; row<=2; ++row) {
        for (int col=-3; col<=3; ++col) {
            uint32_t h = Next(&key);
            if (!col || row==0 || h%8==0) continue;
            float u = col*117, v = row*110;
            float height = 24 + (h%17)*9 + (h%7==0 ? 189 : 0);
            float width = 45+((h>>8)%33);
            MonumentFinish f = h&1 ? RELIC_ARMOUR : RELIC_OXIDE;
            MonumentBox(m,height>110?RELIC_OUTLINE:RELIC_FRAME,f,u,height*.5f,v,width,height,72);
            MonumentBox(m,RELIC_FRAME,RELIC_IRON,u+6,height+8,v-7,width*.64f,16,56);
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,u+width*.45f,height*.4f,v+22,12,height*.82f,58);
            if (h%4==0) MonumentBox(m,RELIC_FRAME,RELIC_BRASS,u,height+37,v,4,44,5);
            for (int j=14; j<height-2; j+=19) {
                MonumentBox(m,RELIC_WALK,RELIC_BASALT,u,j,v-36,width*.94f,5,4);
                if ((Next(&key)&7)==0)
                    MonumentBox(m,RELIC_WALK,RELIC_AMBER,u+5,j,v-38,width*.55f,1.5f,1);
            }
        }
    }
}

float MonumentReach(const MonumentSite *site)
{
    if (site->kind==MONUMENT_ARC) return 5700;
    if (site->kind==MONUMENT_SPIRE) return MONUMENT_ORBIT+1000;
    return 19000;
}

bool MonumentBuild(const MonumentSite *site, MonumentShape *out)
{
    if (!site || !out) return false;
    out->count = out->groups = 0;
    out->bounds = (MonumentGroup){0};
    out->overflow = false;
    Mason m = {.site=site,.shape=out};
    switch (site->kind) {
    case MONUMENT_RING: MonumentRing(&m); break;
    case MONUMENT_VIADUCT:
    case MONUMENT_FOUNDRY: MonumentCrossing(&m); break;
    case MONUMENT_MACHINE: MonumentMachine(&m); break;
    case MONUMENT_WRECK: MonumentWreck(&m); break;
    case MONUMENT_CITADEL: MonumentCitadel(&m); break;
    case MONUMENT_SPIRE: MonumentSpire(&m); break;
    case MONUMENT_ARC: MonumentArc(&m); break;
    default: return false;
    }
    return out->count>0 && !out->overflow;
}
