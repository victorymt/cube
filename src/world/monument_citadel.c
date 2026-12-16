#include "world/monument_shape_internal.h"
#include <math.h>

// Terraced blocks rest on a deep keel. Cargo access goes through the low
// galleries. Narrow shafts and hanging gardens give a scale to the towers.
static void Tower(Mason *m, float x, float y, float z, float h, uint32_t seed)
{
    MonumentGroupAt(m,x,y,z);
    float w = 196+seed%107;
    for (int i=0; i<7; ++i) {
        float base=h*i/7, size=w*(1-i*.093f);
        bool damaged = (i==6 && seed%4==0);
        if (damaged) break;
        MonumentBox(m,RELIC_OUTLINE,i%2?RELIC_ARMOUR:RELIC_PORCELAIN,
                    0,base+h/14,0,size,h/7,size);
        MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,0,base+5,0,size+56,19,size+56);
        MonumentBox(m,RELIC_FRAME,RELIC_MOSS,0,base+14,0,size+48,7,size+48);
        for (int k=-1; k<=1; k+=2) {
            MonumentBox(m,RELIC_FRAME,RELIC_BRASS,k*size*.44f,base+h/14,-size*.5f,26,h/7,22);
            for (int j=0; j<3; ++j) {
                float level = base+h*(.052f+j*.036f);
                MonumentBox(m,RELIC_FRAME,RELIC_IRON,0,level,k*size*.5f,size*.69f,h/56,6);
                if ((i+j+seed)%3!=1)
                    MonumentBox(m,RELIC_WALK,RELIC_AMBER,0,level,k*(size*.5f+3),size*.56f,3,3);
            }
        }
    }
    if (seed%4!=0) {
        MonumentBox(m,RELIC_OUTLINE,RELIC_BRASS,0,h,0,63,115,63);
        MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,0,h+92,0,22,104,22);
        MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,0,h+149,0,17,17,17);
    }
}

void MonumentCitadel(Mason *m)
{
    float step=m->site->span*.42f;
    for (int k=-1; k<=1; ++k) {
        float x=k*step;
        float w=k?961:1740;
        MonumentGroupAt(m,x,0,0);
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-68,0,w,136,1432);
        for (int i=0; i<6; ++i) {
            float span=w*(1-i*.13f);
            MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,0,-161-84*i,0,span,89,1350-164*i);
            MonumentBox(m,RELIC_FRAME,RELIC_BRASS,0,-180-84*i,0,span+26,18,1370-164*i);
        }
        MonumentBox(m,RELIC_OUTLINE,RELIC_LIGHT,0,-631,0,w*.29f,21,292);
        for (int j=-2; j<=2; ++j) {
            float d=308+((uint32_t)(k*2371+j*227)+m->site->key)%610;
            MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,j*w*.205f,-d*.5f,-495,69,d,96);
            MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,j*w*.205f,-d,-495,53,16,77);
        }
        uint32_t seed = m->site->key+167397u*k;
        if (k) {
            MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,-x*.5f,-36,0,step,72,176);
            MonumentBox(m,RELIC_FRAME,RELIC_BRASS,-x*.5f,-41,-92,step,20,23);
            for (int j=0; j<10; ++j) {
                float u=-x*(j+.5f)*.1f;
                MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,u,-39,-107,step*.066f,7,9);
            }
            MonumentRuins(m,x,0,-348,seed);
            Tower(m,x,0,336,644+seed%571,seed);
        } else {
            // The central public concourse is open along both axes.
            MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-53,-847,601,106,551);
            for (int j=-1; j<=1; j+=2) {
                Tower(m,j*516,0,-311,650+((seed+j*170u)%490),seed+j);
                Tower(m,j*592,0,332,940+((seed+j*199u)%636),seed-j);
            }
            Tower(m,0,0,431,2230,seed|1);
            MonumentHall(m,0,0,-779);
        }
    }
}
