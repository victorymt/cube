#include "world/monument_shape_internal.h"

#include <math.h>

// A buried drive. The uphill race disappears into rock. Missing teeth reveal
// a second, finer wheel behind the face. The service deck crosses the axle.
static void Drive(Mason *m, float x, float y, float radius, float z, int teeth)
{
    float step = SURFACE_CIRCUMFERENCE_RADIANS/teeth;
    float width = 2*radius*tanf(step*.5f);
    MonumentGroupAt(m,x,y,z);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,0,0,530,530,740);
    MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,0,0,-368,402,402,110);
    MonumentBox(m,RELIC_FRAME,RELIC_BRASS,0,0,-422,211,211,45);
    for (int j=0; j<teeth; ++j) {
        float angle = j*step;
        float c=cosf(angle), s=sinf(angle);
        uint32_t h = (m->site->key+(unsigned)j*7469)*2654435761u;
        if (j%4==0) {
            MonumentBrace(m,RELIC_OUTLINE,RELIC_OXIDE,0,0,c*radius,s*radius,0,155,302);
            MonumentBrace(m,RELIC_FRAME,RELIC_COPPER,c*194,s*194,
                          c*radius,s*radius,-164,44,42);
        }
        MonumentTilt(m,RELIC_OUTLINE,RELIC_IRON,c*radius,s*radius,0,
                     254,width+40,352,angle);
        MonumentTilt(m,RELIC_FRAME,RELIC_BRASS,c*(radius-95),s*(radius-95),-191,
                     43,width,52,angle);
        MonumentTilt(m,RELIC_FRAME,RELIC_COPPER,c*(radius-201),s*(radius-201),98,
                     97,width*.93f,122,angle);
        if (h%7==0) continue;
        MonumentTilt(m,RELIC_OUTLINE,h%5?RELIC_ARMOUR:RELIC_COPPER,
                     c*(radius+191),s*(radius+191),0,241,width*.62f,431,angle);
        MonumentTilt(m,RELIC_FRAME,RELIC_OXIDE,c*(radius+169),s*(radius+169),-233,
                     180,width*.43f,74,angle);
        if (j%4==0)
            MonumentTilt(m,RELIC_FRAME,RELIC_LIGHT,c*(radius+163),s*(radius+163),-271,
                         103,width*.12f,9,angle);
    }
}

void MonumentMachine(Mason *m)
{
    const MonumentSite *site = m->site;
    float downhill = site->bed[0]<site->bed[16] ? -1 : 1;
    float radius = site->span*.264f;
    Drive(m,0,185,radius,0,36);
    Drive(m,downhill*(radius*1.40f+404),-65,radius*.46f,270,16);
    MonumentGroupAt(m,0,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,-545,-453,1104,977,885);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-36,-792,1096,72,1048);
    for (int k=-1; k<=1; k+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,k*351,123,-375,246,578,533);
        MonumentBrace(m,RELIC_OUTLINE,RELIC_OXIDE,k*341,294,k*1139,-328,-385,126,250);
        for (int i=0; i<6; ++i) {
            float h=342-i*57;
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,k*351,h,-660,267,22,89);
            MonumentBox(m,RELIC_FRAME,RELIC_AMBER,k*351,h,-709,215,7,12);
        }
    }
    MonumentHall(m,0,0,-983);
    MonumentRuins(m,downhill*863,0,-858,site->key);
    MonumentGroupAt(m,downhill*863,0,-858);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-687,0,558,1220,465);
    MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,-2530,0,697,2600,567);
}

// Put the bow into the uphill side. A broken spine rises out of the valley
// behind the intact cargo deck. The open cross passage is below the bridge.
void MonumentWreck(Mason *m)
{
    const MonumentSite *site = m->site;
    float bow = site->bed[0]<site->bed[16] ? 1 : -1;
    float bay = site->span/20;
    float slope = .134f + (site->key%71)*.001f;
    float roll = -bow*atanf(slope);
    for (int i=-9; i<=9; ++i) {
        float x = i*bay*bow;
        float y = -x*bow*slope;
        float depth = 1370 - fmaxf(0,i-2)*140 - fmaxf(0,-i-6)*65;
        bool split = i==-4;
        float width = split?bay*.37f:bay*1.035f;
        MonumentGroupAt(m,x,y,0);
        MonumentTilt(m,RELIC_OUTLINE,RELIC_IRON,0,-280,0,bay*1.04f,311,depth*.70f,roll);
        MonumentTilt(m,RELIC_OUTLINE,RELIC_BASALT,0,-124,0,width,191,depth,roll);
        if (i==0) continue;
        uint32_t h = ((unsigned)i*331+site->key)*2654435761u;
        for (int j=-1; j<=1; j+=2) {
            float z = j*depth*.41f;
            bool damaged = h%7==0 && j<0;
            if (damaged) continue;
            MonumentTilt(m,RELIC_OUTLINE,RELIC_ARMOUR,0,37,z,width,289,depth*.23f,roll);
            MonumentTilt(m,RELIC_OUTLINE,RELIC_OXIDE,0,27,z*1.29f,width*.97f,133,86,roll);
            MonumentTilt(m,RELIC_FRAME,RELIC_BRASS,0,28,z*1.29f+j*41,width*.8f,21,25,roll);
            if (i>-6 && i<6) {
                MonumentTilt(m,RELIC_FRAME,RELIC_IRON,0,149,z*1.14f,143,120,171,roll);
                for (int k=0; k<4; ++k)
                    MonumentTilt(m,RELIC_WALK,RELIC_AMBER,(k-1.5f)*23,164,z*1.14f+j*87,
                                 11,8,9,roll);
            }
        }
        if (i==3 || split) continue;
        MonumentTilt(m,RELIC_OUTLINE,h%4?RELIC_PORCELAIN:RELIC_COPPER,0,197,0,
                     width*.97f,102,depth*.89f,roll);
        MonumentTilt(m,RELIC_FRAME,RELIC_OXIDE,0,251,0,width*.84f,33,depth*.48f,roll);
        for (int j=-2; j<=2; ++j)
            MonumentTilt(m,RELIC_FRAME,RELIC_BASALT,0,269,depth*j*.081f,
                         width*.72f,17,31,roll);
    }
    MonumentGroupAt(m,0,0,0);
    MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-44,-193,bay*1.5f,88,1967);
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,207,15,bay*1.1f,151,1182);
    for (int side=-1; side<=1; side+=2) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,side*bay*.4f,59,0,56,212,1115);
        for (int j=-4; j<=4; ++j)
            MonumentBox(m,RELIC_FRAME,RELIC_AMBER,side*bay*.4f,132,j*116,101,7,58);
        float x = -bow*bay*6;
        float y = bay*6*slope;
        for (int j=0; j<6; ++j) {
            float z = side*(820+j*213);
            MonumentTilt(m,RELIC_OUTLINE,j==3?RELIC_COPPER:RELIC_ARMOUR,
                         x-bow*j*191,y-46-j*43,z,1832-j*192,175,225,roll);
            MonumentTilt(m,RELIC_FRAME,RELIC_OXIDE,x-bow*(j*191+182),y+34-j*43,z,
                         557,83,111,roll);
        }
        // Broken motor banks and empty nozzle throats.
        for (int j=0; j<2; ++j) {
            float dx = -bow*(9*bay+j*193);
            float z = side*(310+j*543);
            float y0 = fabsf(dx)*slope;
            MonumentTilt(m,RELIC_OUTLINE,RELIC_IRON,dx,y0,z,1044,448,468,roll);
            for (int k=0; k<4; ++k)
                MonumentTilt(m,RELIC_FRAME,RELIC_COPPER,dx-bow*(k-1)*160,
                             y0+(k-1)*160*slope,z,84,525,538,roll);
            MonumentTilt(m,RELIC_OUTLINE,RELIC_BASALT,dx-525*bow,y0+525*slope,z,86,365,371,roll);
        }
        MonumentBrace(m,RELIC_OUTLINE,RELIC_OXIDE,x,y,x-bow*786,y+804,side*438,308,133);
        MonumentBrace(m,RELIC_FRAME,RELIC_COPPER,x-bow*11,y,x-bow*801,y+802,side*515,78,46);
    }
    MonumentHall(m,0,0,-856);
    MonumentGroupAt(m,-bow*bay*2,bay*2*slope,0);
    for (int j=0; j<5; ++j) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,-bow*j*57,286+j*94,0,912-j*106,111,692-j*94);
        MonumentBox(m,RELIC_FRAME,RELIC_BRASS,-bow*j*57,319+j*94,0,931-j*106,17,714-j*94);
    }
    MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,-bow*202,787,18,166,332,109);
    MonumentTilt(m,RELIC_FRAME,RELIC_ARMOUR,-bow*233,1021,18,37,364,41,.26f*bow);
}
