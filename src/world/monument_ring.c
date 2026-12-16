#include "world/monument_shape_internal.h"

#include <math.h>

// The outer plates are chord segments. Bearing races, radial keys and an
// inner broken conductor have different joints so damage exposes structure.
static void Segment(Mason *m, int i, float a, float step, float radius, float cy)
{
    float c = cosf(a), s = sinf(a), angle = a+1.570796327f;
    float length = 2*radius*tanf(.5f*step);
    float x = radius*c, y = cy+radius*s;
    uint32_t h = (m->site->key + (uint32_t)i*83177u)*2654435761u;
    bool battered = h%13==0;
    bool missing = i>=11 && i<13+(int)(m->site->key%3);
    bool ice = m->site->datum+y>3400 && s>.23f;
    MonumentGroupAt(m,x,y,0);
    if (!missing) {
        MonumentTilt(m,RELIC_OUTLINE,RELIC_BASALT,0,0,0,length+22,320,430,angle);
        for (int k=-1; k<=1; k+=2) {
            float z = k*236;
            MonumentTilt(m,RELIC_OUTLINE,RELIC_ARMOUR,10*c,10*s,z,
                         length-14,278,58,angle);
            MonumentTilt(m,RELIC_FRAME,RELIC_OXIDE,32*c,32*s,k*269,
                         length-32,103,20,angle);
            MonumentTilt(m,RELIC_FRAME,RELIC_BRASS,-62*c,-62*s,k*270,
                         length-23,26,18,angle);
            if (h%9) MonumentTilt(m,RELIC_FRAME,RELIC_LIGHT,
                                  36*c,36*s,k*280,length*.78f,14,7,angle);
            if (i%4==0) {
                MonumentTilt(m,RELIC_OUTLINE,RELIC_IRON,8*c,8*s,k*299,
                             112,555,138,angle);
                MonumentTilt(m,RELIC_FRAME,RELIC_COPPER,68*c,68*s,k*372,74,375,21,angle);
                MonumentTilt(m,RELIC_FRAME,RELIC_AMBER,-32*c,-32*s,k*384,26,94,8,angle);
            }
        }
        MonumentTilt(m,RELIC_OUTLINE,battered?RELIC_COPPER:RELIC_PORCELAIN,
                     204*c,204*s,0,length-(battered?95:9),94,352,angle);
        if (ice && !battered)
            MonumentTilt(m,RELIC_FRAME,RELIC_SNOW,256*c,256*s,0,length-25,14,316,angle);
        if (i%8==0) {
            MonumentTilt(m,RELIC_OUTLINE,RELIC_ARMOUR,309*c,309*s,0,243,340,346,angle);
            MonumentTilt(m,RELIC_FRAME,RELIC_BRASS,447*c,447*s,0,130,165,256,angle);
            MonumentTilt(m,RELIC_FRAME,RELIC_IRON,575*c,575*s,0,28,187,68,angle);
        }
    }
    if (!battered && !missing) {
        MonumentTilt(m,RELIC_FRAME,RELIC_BRASS,-171*c,-171*s,0,length,44,310,angle);
        for (int k=-1; k<=1; k+=2)
            MonumentTilt(m,RELIC_FRAME,RELIC_IRON,-225*c,-225*s,k*102,length,74,61,angle);
    }
    if (i%4==0 || missing)
        MonumentTilt(m,RELIC_OUTLINE,RELIC_OXIDE,-336*c,-336*s,0,94,360,175,angle);
    // The inner race bridges the missing exterior panels.
    if (i!=37 && i!=38) {
        MonumentTilt(m,RELIC_OUTLINE,RELIC_COPPER,-462*c,-462*s,0,length*.94f,87,184,angle);
        MonumentTilt(m,RELIC_FRAME,RELIC_AMBER,-475*c,-475*s,-99,length*.84f,31,22,angle);
    }
}

static void Pylon(Mason *m, int k, float radius, float cy)
{
    const MonumentSite *site = m->site;
    float x = k*.625f*radius;
    float bottom = fminf(site->bed[8+k*5],site->bed[8+k*6])-520;
    float shoulder = cy-radius*.780625f-140;
    MonumentGroupAt(m,x,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,(bottom-40)*.5f,0,1360,-bottom-40,1340);
    MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-118,-125,1504,148,1650);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-40,0,1310,79,1370);
    // Open through bay. The transverse lintel is supported on two broad
    // buttresses, and a pair of forks carry the inner bearing.
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,.5f*(shoulder+230),0,830,shoulder-230,796);
    for (int side=-1; side<=1; side+=2) {
        float u = side*414;
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,u,shoulder*.46f-40,0,422,shoulder*.92f+80,1060);
        MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,u+side*119,shoulder*.35f,-67,256,shoulder*.71f,1194);
        MonumentBrace(m,RELIC_OUTLINE,RELIC_BASALT,side*360,shoulder*.39f,side*596,
                      shoulder+side*k*485,-26,239,532);
        MonumentBrace(m,RELIC_FRAME,RELIC_BRASS,u,270,u-side*260,shoulder,-483,85,91);
        MonumentBox(m,RELIC_FRAME,RELIC_PORCELAIN,u,shoulder*.42f,-545,117,shoulder*.75f,46);
        MonumentBox(m,RELIC_FRAME,RELIC_COPPER,u+side*100,shoulder*.38f,-690,
                    112,shoulder*.64f,89);
        MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,u,shoulder*.44f,-573,25,shoulder*.6f,12);
        for (int i=0; i<6; ++i) {
            float h = -115-i*182;
            MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,side*526,h,-663,160,68,105);
            MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,side*250,h+4,-685,338,32,71);
        }
        for (int i=0; i<8; ++i) {
            float h = 163+i*109;
            MonumentBox(m,RELIC_FRAME,RELIC_BASALT,side*284,h,-563,126,44,104);
            MonumentBox(m,RELIC_FRAME,RELIC_BRASS,side*298,h,-619,96,13,11);
        }
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,side*121,90,-414,46,182,318);
        MonumentBox(m,RELIC_FRAME,RELIC_AMBER,side*116,73,-578,9,123,17);
    }
    MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,0,208,-439,395,66,284);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,-71,-804,495,69,668);
    MonumentBox(m,RELIC_FRAME,RELIC_IRON,0,-19,80,238,38,1160);
    MonumentHall(m,x,0,-741);
    for (int i=-1; i<=1; i+=2) {
        MonumentGroupAt(m,x+i*283,0,-839);
        MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,0,-38,0,77,76,503);
        for (int j=0; j<=6; ++j) {
            MonumentBox(m,RELIC_FRAME,RELIC_IRON,0,24,j*58-193,26,48,29);
            MonumentBox(m,RELIC_WALK,RELIC_LIGHT,0,51,j*58-193,16,6,17);
        }
    }
    MonumentGroupAt(m,x+k*883,-147,-74);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,bottom*.5f,0,746,-bottom,518);
    MonumentRuins(m,x+k*883,-120,-74,site->key+k);
    MonumentRuins(m,x-k*1076,-246,279,site->key^((uint32_t)k*8159u));
    MonumentGroupAt(m,x-k*1076,-257,279);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,bottom*.5f,0,531,-bottom,486);
}

void MonumentRing(Mason *m)
{
    const int n=96;
    float r = m->site->span*.5f;
    float cy = r+540;
    float step = SURFACE_CIRCUMFERENCE_RADIANS/n;
    for (int i=0; i<n; i++) Segment(m,i,step*i,step,r,cy);
    Pylon(m,-1,r,cy);
    Pylon(m,1,r,cy);
    MonumentGroupAt(m,0,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-212,0,1.27f*r,166,244);
    for (int i=-8; i<=8; ++i) {
        float x = i*r*.072f;
        float y = cy-sqrtf(r*r-x*x)-146;
        MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,x,(y-185)*.5f,0,98,y+185,137);
        MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,x,-186,-134,240,104,81);
    }
}
