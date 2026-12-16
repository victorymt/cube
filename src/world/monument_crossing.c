#include "world/monument_shape_internal.h"

#include <math.h>
#include <stdlib.h>

// Viaduct and foundry share the abutments but have different spans,
// superstructures and service bays. The foundation samples include sag
// of the reference sphere below the tangent deck.
void MonumentCrossing(Mason *m)
{
    const MonumentSite *s = m->site;
    bool works = s->kind==MONUMENT_FOUNDRY;
    float bay = s->span/16;
    float deck = works ? 440 : 188;
    float arch = works ? 220 : 375;
    for (int i=0; i<=16; ++i) {
        float x = (i-8)*bay;
        float bottom = s->bed[i]-395;
        float h = -bottom;
        MonumentGroupAt(m,x,0,0);
        if (!works || i<=4 || i>=12) {
            float leg = works ? 138 : 99;
            MonumentBox(m,RELIC_OUTLINE,RELIC_BASALT,0,bottom*.5f-80,0,
                        leg*2,h-160,deck+46);
            MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-180,0,leg*4,124,deck+104);
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,0,bottom+248,0,leg*3,496,deck*1.6f);
            for (int k=-1; k<=1; k+=2) {
                float d = k*(deck*.5f+29);
                MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,0,bottom*.5f-42,d,leg,h-84,52);
                if (i>0 && i<16)
                    MonumentBrace(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-arch-330,
                                  k*bay*.39f,-119,d,84,93);
                for (int j=0; j<3; ++j)
                    MonumentBox(m,RELIC_FRAME,RELIC_BRASS,0,-264-j*92,d*1.21f,leg*.78f,25,15);
            }
        }
        if (i==16) break;
        // A half-buried train of trusses has lost an outer track. Retain
        // a continuous walking lane, also at the construction joints.
        bool broken = (i+((s->key>>11)&15))%11==0;
        MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,bay*.5f,-58,0,bay,106,deck);
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,bay*.5f,-4.5f,0,bay,9,deck*.87f);
        for (int k=-1; k<=1; k+=2) {
            float z = k*(.5f*deck+5);
            if (k<0 && broken) continue;
            MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,bay*.5f,-arch,z,bay,61,48);
            MonumentBox(m,RELIC_FRAME,RELIC_COPPER,bay*.5f,-28,z,bay,73,38);
            MonumentBox(m,RELIC_FRAME,RELIC_AMBER,bay*.5f,-16,z+k*21,bay*.81f,7,8);
            for (int j=0; j<6; ++j) {
                MonumentBrace(m,RELIC_FRAME,RELIC_ARMOUR,j*bay/6,j%2?-arch:-77,
                              (j+1)*bay/6,j%2?-77:-arch,z,37,30);
                MonumentBox(m,RELIC_WALK,RELIC_IRON,(j+.5f)*bay/6,1.4f,
                            k*deck*.39f,bay/6,2.8f,1.5f);
                MonumentBox(m,RELIC_WALK,RELIC_BRASS,(j+.5f)*bay/6,3,
                            k*deck*.39f,bay/6,.44f,1.9f);
                MonumentBox(m,RELIC_FRAME,RELIC_BASALT,j*bay/6,18,z,8,39,8);
                MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,j*bay/6,39,z,11,5,13);
            }
        }
    }
    for (int k=-1; k<=1; k+=2) {
        MonumentGroupAt(m,6*k*bay,0,0);
        float h = works ? 845 : 1260;
        for (int side=-1; side<=1; side+=2) {
            float z = side*(deck*.5f+106);
            MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,.5f*h-205,z,238,h+410,226);
            MonumentBox(m,RELIC_OUTLINE,RELIC_OXIDE,0,h*.44f,z+side*119,132,h*.9f,77);
            MonumentBox(m,RELIC_FRAME,RELIC_LIGHT,0,h*.4f,z+side*161,42,h*.65f,14);
            for (int j=0; j<6; ++j)
                MonumentBox(m,RELIC_FRAME,RELIC_COPPER,0,h-j*148,z,288,49,277);
            for (int j=-2; j<=2; ++j)
                if (j) MonumentBrace(m,RELIC_OUTLINE,RELIC_IRON,0,h*(.67f+.085f*abs(j)),
                                     j*bay*.894f,-61,side*(deck*.5f+65),28,34);
        }
        MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,h-86,0,260,123,deck+450);
        MonumentBox(m,RELIC_OUTLINE,RELIC_ARMOUR,0,-75,-540,902,141,1064);
        MonumentHall(m,6*k*bay,0,-563);
        MonumentRuins(m,6*k*bay,0,550,s->key+k);
        MonumentGroupAt(m,6*k*bay,-82,543);
        MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,-52,0,722,114,1091);
        MonumentBrace(m,RELIC_FRAME,RELIC_ARMOUR,0,-280,0,0,510,103,680);
    }
    if (!works) return;
    for (int i=-3; i<=3; ++i) {
        // Suspended furnaces below the intact inspection gantry.
        float fall = 265+((i+3)*391u+s->key)%390;
        MonumentGroupAt(m,i*bay,0,0);
        for (int k=-1; k<=1; k+=2)
            MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,k*176,-fall*.5f,0,66,fall,336);
        MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,0,-fall,0,477,408,492);
        MonumentBox(m,RELIC_FRAME,RELIC_BASALT,0,-fall-216,0,390,181,335);
        for (int j=0; j<4; ++j)
            MonumentBox(m,RELIC_FRAME,RELIC_ARMOUR,0,-fall+129-j*83,0,520,31,531);
        MonumentBox(m,RELIC_FRAME,RELIC_AMBER,0,-fall+12,-252,236,30,15);
        for (int j=0; j<3; ++j) {
            float length = 81+(j*173u+s->key+i)%246;
            MonumentBox(m,RELIC_FRAME,RELIC_OXIDE,j*91-91,-fall-261-length*.5f,-75,
                        49,length,62);
        }
        MonumentBox(m,RELIC_OUTLINE,RELIC_IRON,0,64,141,244,128,115);
        MonumentBox(m,RELIC_OUTLINE,RELIC_COPPER,-16,190,141,83,311,84);
    }
}
