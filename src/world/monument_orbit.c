#include "world/monument_shape_internal.h"

#include <math.h>

// Four tapered compression legs surround a lift shaft. Each truss frame
// has a separate inspection platform. The horizontal void under the first
// frame links the landing apron to the far side of the foundation.
void MonumentSpire(Mason *m)
{
    const MonumentSite *s=m->site;
    float top=MONUMENT_ORBIT-s->datum;
    float lower=fminf(s->bed[0],s->bed[16])-560;
    const int frames=20;
    float rise=top/frames;
    MonumentGroupAt(m,0,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,lower*.5f,0,2048,-lower,1824);
    MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-121,-175,2260,242,2384);
    for (int k=-1; k<=1; k+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,k*711,369,0,491,740,1662);
        for (int i=0; i<7; ++i)
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,k*736,71+89*i,-818,461,47,120);
    }
    MonumentHall(m,0,0,-1030);
    for (int k=-1; k<=1; k+=2)
        MonumentRuins(m,k*665,0,-1080,s->key+k);
    for (int i=0; i<frames; ++i) {
        float y=i*rise;
        float a=238+360*powf(1-(float)i/frames,3);
        float b=238+360*powf(1-(float)(i+1)/frames,3);
        float w=a*.37f;
        MonumentGroupAt(m,0,y,0);
        for (int j=-1; j<=1; j+=2) {
            float z=j*228;
            for (int k=-1; k<=1; k+=2) {
                MonumentBrace(m,RELIC_OUTLINE,RELIC_ARMOUR,k*a,-18,k*b,rise+18,z,w,203);
                MonumentBrace(m,RELIC_FRAME,RELIC_BRASS,k*a,0,k*b,rise,z+j*106,w*.43f,41);
                if ((i+s->key)%7!=0)
                    MonumentBrace(m,RELIC_FRAME,RELIC_LIGHT,k*a,49,k*b,rise-49,z+j*128,17,9);
            }
            float side = (i%2 ? 1 : -1)*j;
            MonumentBrace(m,RELIC_OUTLINE,RELIC_OXIDE,side*a,i?65:497,-side*b,rise-53,z,79,124);
            MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,rise-64,z,b*2.7f,119,292);
            MonumentBox(m,RELIC_FRAME,RELIC_AMBER,0,rise-80,z+j*153,b*2.37f,23,24);
        }
        if ((i+1)%5==0 && i!=frames-1) {
            MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,rise-136,0,1560,248,1207);
            MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,rise-41,-391,1337,82,1910);
            for (int k=-1; k<=1; k+=2) {
                MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,k*657,rise,0,154,528,595);
                MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,k*657,rise+273,0,108,23,481);
            }
            MonumentHall(m,0,y+rise,-944);
        }
    }
    // The head bears the ring on a fork. The centreline is unobstructed
    // above the deck, continuous with the orbital walking surface.
    MonumentGroupAt(m,0,top,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-447,0,1550,481,1376);
    MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,0,-118,-392,2160,236,2437);
    for (int j=-1; j<=1; j+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,j*809,183,-695,185,469,479);
        MonumentBox(m,RELIC_FRAME,RELIC_COPPER,j*809,419,-695,133,227,309);
        MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,j*809,544,-695,103,31,267);
    }
    MonumentHall(m,0,top,-1151);
}

// The orbital deck shares the tower's bearing. Adjacent tangent frames
// meet at their bisector. Using double precision up to the sector origin
// keeps the foot contact stable even on the opposite side of the body.
bool MonumentOrbitSector(const MonumentSite *spire, int sector, MonumentSite *out)
{
    if (!spire || spire->kind!=MONUMENT_SPIRE || !out ||
        (unsigned)sector>=MONUMENT_SECTORS) return false;
    const SurfaceBasis *f=&spire->frame;
    double step=SURFACE_CIRCUMFERENCE_RADIANS/MONUMENT_SECTORS;
    double c=cos(sector*step), s=sin(sector*step);
    double r=(double)SURFACE_RADIUS_BLOCKS+MONUMENT_ORBIT;
    SurfaceVector up=SurfaceVectorAdd(SurfaceVectorScale(f->up,c),SurfaceVectorScale(f->right,s));
    SurfaceVector right=SurfaceVectorSubtract(SurfaceVectorScale(f->right,c),SurfaceVectorScale(f->up,s));
    *out=(MonumentSite){
        .kind=MONUMENT_ARC, .datum=MONUMENT_ORBIT, .span=(float)(2*r*tan(step*.5)),
        .key=(spire->key&~255u)|(uint32_t)sector,
        .frame={SurfaceVectorScale(up,r),right,up,f->forward}
    };
    return true;
}

void MonumentArc(Mason *m)
{
    const MonumentSite *s=m->site;
    float length=s->span, bay=length/8;
    unsigned sector=s->key&255;
    MonumentGroupAt(m,0,0,0);
    // One intact rail is always present. The lower course can have
    // exposed joints and missing cladding, leaving the upper lane clear.
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-105,0,length+2,210,816);
    MonumentBox(m,RELIC_OUTLINE,RELIC_PORCELAIN,0,-265,0,length-22,146,530);
    for (int k=-1; k<=1; k+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,0,-128,k*484,length+2,238,198);
        MonumentBox(m,RELIC_OUTLINE,RELIC_BRASS,0,-77,k*587,length-51,69,59);
        MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,0,-61,k*618,length-62,28,14);
        // Leave a transverse passage from the quay to the central lane.
        float gap = sector==0 || sector%8==4 ? 158 : 0;
        for (int side=-1; side<=1; side+=2) {
            float x=side*(length*.25f+gap*.5f), rail=length*.5f-gap;
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,x,20,k*351,rail,41,42);
            MonumentBox(m,RELIC_WALK,RELIC_AMBER,x,41,k*351,rail,3,21);
        }
    }
    for (int i=-4; i<4; ++i) {
        float x=(i+.5f)*bay;
        uint32_t h=(s->key+(uint32_t)i*17)*2654435761u;
        MonumentGroupAt(m,x,0,0);
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-213,0,140,266,1458);
        // Brackets stay below the deck in the centre.
        for (int k=-1; k<=1; k+=2) {
            MonumentBox(m,RELIC_FRAME,RELIC_BASALT,0,-104,k*688,188,289,102);
            MonumentBox(m,RELIC_FRAME,RELIC_BRASS,0,33,k*650,93,22,258);
            if (h%13) {
                MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,0,-30,k*490,121,191,232);
                MonumentBox(m,RELIC_FRAME,RELIC_AMBER,0,61,k*490,75,16,182);
            }
            for (int j=-3; j<=3; ++j) {
                MonumentBox(m,RELIC_WALK,RELIC_OXIDE,j*bay/7,4,k*134,9,8,9);
                MonumentBox(m,RELIC_WALK,RELIC_LIGHT,j*bay/7,9,k*134,7,2.5f,7);
            }
        }
        if (h%3==0)
            MonumentBrace(m,RELIC_FRAME,RELIC_IRON,-bay*.49f,-235,bay*.49f,-580,0,66,236);
    }
    if (sector%8==4) {
        MonumentGroupAt(m,0,0,0);
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-173,-351,2270,346,2772);
        for (int k=-1; k<=1; k+=2) {
            MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,k*881,99,-753,262,501,845);
            MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,k*881,-524,-530,472,1011,776);
            MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,k*881,377,-753,116,82,488);
        }
        MonumentHall(m,0,0,-1221);
        MonumentRuins(m,0,0,698,s->key);
    }
}
