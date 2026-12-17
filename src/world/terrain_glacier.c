#include "world/terrain_glacier_internal.h"
#include "core/config.h"
#include "raymath.h"
#include <math.h>

static float Ease(float a, float b, float value)
{
    float t = Clamp((value-a)/(b-a),0,1);
    return t*t*(3-2*t);
}

// The widest ice in the former trunk removed the spurs of the underlying
// range. The gently curved floor steepens into two rock shoulders. Continue
// the scour beyond the present snout, leaving a low route for drainage.
static float Trough(float x, float z, float valley, float rank, float rough,
                    float base)
{
    float dome = Ease(12600,4300,hypotf(.72f*(x+3300),z));
    float rise = fmaxf(0,(1880+1260*rank-.14f*x)*dome);
    float divide = 900*dome*Ease(900,2500,valley);
    float trunk = Ease(2850,5650,x)*Ease(15100,10600,x);
    if (trunk <= 0) return rise+divide;
    float width = 1210+380*rank+145*sinf(x*.0011f+rank*7)+145*rough;
    float side = valley/width;
    // Join the original divide beyond the lateral limit of glacial erosion.
    trunk *= Ease(1.85f,1.08f,side);
    float flank = Ease(.38f,1.16f,side*side);
    float wall = (1060+410*rank+190*rough)*dome*flank;
    float available = fmaxf(0,base-HOME_SEA_LEVEL-12);
    float scour = .64f*available*(1-flank);
    // As the lobe leaves the range, lower the rock floor below the old
    // foothills. Bound the upstream incision by the height of the range.
    float depth = Lerp(fminf(scour,.88f*rise),scour,Ease(7500,10300,x));
    float floor = 82*fminf(side*side,1)*(1-flank);
    return rise + Lerp(divide,wall+floor-depth,trunk);
}

float TerrainGlacierRelief(float x, float z, float rank, float rough, float detail,
                           float base, float fade, float latitudeY, float *ice)
{
    float across = z + 780*sinf(.00056f*x) + rough*135;
    float valley = fabsf(across);
    float cirque = hypotf(x+3300,z) + 620*sinf(.0014f*x) + 810*rough;
    float bed = Trough(x,z,valley,rank,rough,base);

    // Use the actual bed altitude and the same latitude gradient as the
    // mountain snowfields. Transport carries thick ice below the snowline.
    float snowline = 2420-1650*fabsf(latitudeY);
    float frozen = Ease(snowline-1080,snowline-410,base+fade*bed);
    *ice = 0;
    if (frozen <= 0 || x > 7600 || x < -12000) return bed;
    float bowl = Ease(6240,2300,cirque);
    float lobe = Ease(1200+400*rank,400,valley)*Ease(-8700,-4400,x);
    float branch = Ease(1000,350,fabsf(z+.72f*x+2850+rough*270))*
                   Ease(-7200,-3600,x)*Ease(2100,1950,x)*.72f;
    if (bowl <= 0 && lobe <= 0 && branch <= 0) return bed;

    // Longitudinal splits intersect the transverse crevasses at the lip.
    // The deepest splits retreat into the face and leave projecting piers.
    float end = 6220+1100*rank - .00034f*valley*valley + rough*310;
    float joint = across + 17*sinf(.009f*x+rough*4) + 7*detail;
    float split = Ease(.33f,0,fabsf(sinf(.024f*joint+rank*9)));
    float lip = end + 15*sinf(.015f*joint) - 48*split;
    float toe = Ease(lip+15,lip-35,x);
    float cracks = fabsf(sinf(.031f*(x+160*rough)+.008f*across));
    float thickness = 310+150*rank+33*rough+detail*6;
    thickness += lobe*(40-73*split)*Ease(end-620,end-65,x);
    thickness -= 37*Ease(.15f,0,cracks)*Ease(-1200,3700,x);
    *ice = frozen*thickness*fmaxf(bowl,fmaxf(lobe*toe,branch));
    return bed+*ice;
}
