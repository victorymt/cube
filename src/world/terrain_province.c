#include "world/terrain_province_internal.h"
#include "world/chunks.h"
#include "raymath.h"
#include <math.h>

// Only eight neighbouring lattice sites can influence a sample. The shell
// test limits the number of active sites and their outer fade is complete
// before a site can leave that set, even at the corners of the cube.
enum { SPACING = 36000, JITTER = 7200, SHELL = 9500, REACH = 18900 };
_Static_assert(JITTER + SHELL + REACH < SPACING, "site outside lookup tile");

typedef struct Province {
    Vector3 center, along, across;
    float rank;
    TerrainProvinceKind kind;
} Province;

typedef struct ProvinceTile {
    uint32_t seed;
    int x, y, z, count;
    bool valid;
    Province sites[8];
} ProvinceTile;

static _Thread_local ProvinceTile tile;

static float Ease(float a, float b, float value)
{
    float t = Clamp((value-a)/(b-a),0,1);
    return t*t*(3-2*t);
}

static float Signed(uint32_t bits)
{
    return (float)(bits & 1023u) / 511.5f - 1;
}

static uint32_t Scramble(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

static const ProvinceTile *Sites(uint32_t seed, Vector3 p)
{
    int x = (int)floorf(p.x/SPACING), y = (int)floorf(p.y/SPACING);
    int z = (int)floorf(p.z/SPACING);
    if (tile.valid && tile.seed == seed && tile.x == x && tile.y == y && tile.z == z)
        return &tile;
    tile = (ProvinceTile){.valid=true, .seed=seed, .x=x, .y=y, .z=z};
    for (int i = 0; i < 8; ++i) {
        int u = x+(i&1), v = y+((i>>1)&1), w = z+(i>>2);
        uint32_t h = Scramble((Hash3D(u,v,w) ^ seed) + 0xcb3147acu);
        Vector3 c = {u*SPACING + JITTER*Signed(h),
                     v*SPACING + JITTER*Signed(h>>10),
                     w*SPACING + JITTER*Signed(h>>20)};
        if (fabsf(Vector3Length(c) - SURFACE_RADIUS_BLOCKS) > SHELL) continue;
        Vector3 n = Vector3Normalize(c);
        Vector3 pole = fabsf(n.y) > .95f ? (Vector3){1,0,0} : (Vector3){0,1,0};
        Vector3 east = Vector3Normalize(Vector3CrossProduct(n,pole));
        Vector3 north = Vector3CrossProduct(east,n);
        h = Scramble(h + 129373u);
        float angle = PI*Signed(h);
        Vector3 axis = Vector3Add(Vector3Scale(east,cosf(angle)),Vector3Scale(north,sinf(angle)));
        TerrainProvinceKind kind = (TerrainProvinceKind)(1 + (h >> 20) % 4);
        if (fabsf(n.y) > .65f && (h & 4)) kind = PROVINCE_GLACIER;
        tile.sites[tile.count++] = (Province){
            Vector3Scale(n,SURFACE_RADIUS_BLOCKS), axis, Vector3CrossProduct(axis,n),
            .5f+.5f*Signed(h>>10), kind};
    }
    return &tile;
}

// A scarp has hard ledges and scree at the foot. The central fault and
// subsidiary gullies cut the uplifted plateau before drainage is routed.
static float Rift(float x, float z, float rank, float rough)
{
    float main = z - 960*sinf(x*.00039f) - 370*sinf(x*.00093f) - 280*rough;
    float cut = fabsf(main);
    for (int k = -2; k <= 2; ++k) {
        float side = (k & 1) ? -main : main;
        if (side <= 0) continue;
        float branch = fabsf(x - k*4120 + .68f*side + 230*sinf(side*.0021f));
        cut = fminf(cut, branch*1.35f + side*.28f);
    }
    float rise = 1430+1430*rank;
    float shelf = .10f*Ease(100,425,cut) + .37f*Ease(350,485,cut) +
                  .15f*Ease(490,1130,cut) + .31f*Ease(965,1090,cut) +
                  .07f*Ease(1100,1950,cut);
    float rim = hypotf(x*.71f,z) + 1350*sinf(.00044f*x+rank*15) +
                810*sinf(.00073f*z - .0003f*x) + rough*950;
    float end = Ease(12800,7600,rim);
    return end*(rise*shelf + 220*rough*Ease(300,1400,cut) + .017f*(x+16000));
}

static float Cone(float d, float radius, float h)
{
    float q = fmaxf(0,1-d/radius);
    return h*q*q*(1-.72f*Ease(.86f,.97f,q));
}

// A collapsed shield with a ring fracture, central rebound and parasitic
// cones along its rift. The same chain emerges as islands in the ocean.
static float Caldera(float x, float z, float rank, float rough, bool shield)
{
    float radius = 2800+2100*rank;
    float q = atan2f(z,x);
    float angle = q+rank*4;
    float slide = Ease(.52f,1,cosf(angle*2+rank*11));
    float stretch = 1 + .11f*sinf(3*angle) + .055f*sinf(5*q-2) + .04f*cosf(9*angle);
    float d = hypotf(x,z*(1.03f+.23f*rank))*stretch + rough*465;
    float height = 2150+1950*rank;
    float outer = fmaxf(0,1-fmaxf(0,d-radius)/(12500-radius));
    float rim = height*outer*outer;
    float inner = height*(.33f + .5f*Ease(.78f*radius,radius,d));
    float h = d < radius ? Lerp(inner,rim,Ease(.88f*radius,radius,d)) : rim;
    h *= 1 - (.18f+.23f*rank)*slide*Ease(.4f*radius,.9f*radius,d);
    h += Cone(hypotf(x+430,z),radius*.59f,height*.4f);
    if (!shield) h = Cone(d,9500,height*1.25f);
    for (int i = -2; i <= 2; ++i) {
        if (!i) continue;
        float q = hypotf(x-(5500+1250*rank)*i,z-2250*sinf(i*3.8f+rank*14)-rough*180);
        h = fmaxf(h,Cone(q,3350+rank*1200,1300+620*sinf(i*4.2f+rank*4)));
    }
    return fmaxf(0,h);
}
// A broad accumulation basin feeds a sinuous, thinning tongue. At the
// snout the ice face breaks away much faster than the bedrock below it.
static float Glacier(float x, float z, float rank, float rough, float detail,
                     float *ice)
{
    float across = z + 780*sinf(.00056f*x) + rough*135;
    float valley = fabsf(across);
    float d = hypotf(.72f*(x+3300),z);
    float dome = Ease(12600,4300,d);
    float bed = (1880+1260*rank-.14f*x) * dome;
    bed += 900*dome*Ease(900,2500,valley);
    float lobe = 1 - Ease(400,1200+400*rank,valley);
    float cirque = hypotf(x+3300,z) + 620*sinf(.0014f*x) + 810*rough;
    float bowl = 1 - Ease(2300,6240,cirque);
    float end = 6220+1100*rank - .00034f*valley*valley + rough*310;
    float toe = 1 - Ease(end-35,end+15,x);
    float glacier = fmaxf(bowl, lobe*toe*Ease(-8700,-4400,x));
    glacier = fmaxf(glacier, Ease(1000,350,fabsf(z+.72f*x+2850+rough*270))*
                    Ease(-7200,-3600,x)*Ease(2100,1950,x)*.72f);
    float cracks = fabsf(sinf(.031f*(x+160*rough)+.008f*across));
    float surface = 310+150*rank+33*rough+detail*6;
    surface -= 37*Ease(.15f,0,cracks)*Ease(-1200,3700,x);
    *ice = glacier*surface;
    return fmaxf(0,bed+*ice);
}

// A tilted divide crosses the summit. The two ends differ in their run,
// the width of the saddle and the height of the surviving shoulder.
static float PinnacleDivide(float x, uint32_t shape)
{
    uint32_t key = x < 0 ? shape : Scramble(shape+1);
    float t = fabsf(x)/((x < 0 ? 5560 : 3640) + 430*Signed(key));
    float spur = .341f + .067f*Signed(key>>10);
    float saddle = (x<0 ? .092f : .164f)*Ease(.103f,0,fabsf(t-spur*.57f));
    float shoulder = (x<0 ? .162f : .069f)*Ease(.151f,0,fabsf(t-spur));
    return (1-t)*(1-.15f*t) + shoulder - saddle;
}

// Two fans of tributary ridges diverge from different points of the divide.
// Each follows the dip of its own flank, with a broken ledge above the scree.
static float PinnacleCrown(float x, float z, float d, float rise, uint32_t shape,
                           float rough, float detail)
{
    float bend = Ease(0,1300,d)*(330*rough + 50*detail);
    float angle = .94f + .41f*Signed(shape);
    float u = x*cosf(angle) - z*sinf(angle);
    float v = z*cosf(angle) + x*sinf(angle) + 275*sinf(.0017f*u) + bend;
    float side = fabsf(v);
    float slope = v < 0 ? 1.76f : 2.63f;
    float crest = rise*PinnacleDivide(u,shape) - slope*side;
    float split = Ease(0,480,side);
    for (int i=-1; i<=1; ++i) {
        uint32_t key = Scramble(shape+(v < 0 ? 5u : 9u)+(uint32_t)i);
        float origin = i*(i < 0 ? 1730 : 1280) + 360*Signed(key);
        float t = side/(3720 + 780*Signed(key>>10));
        if (t>=1) continue;
        float axis = origin+side*(.47f*i+.31f*Signed(key>>20));
        float offset = fabsf(u - axis + 168*sinf(6*t)*Signed(key) + bend);
        float shoulder = .42f+.124f*Signed(key>>20);
        float ridge = (1-t)*(1-.20f*t) + .123f*Ease(.148f,0,fabsf(t-shoulder));
        float spur = rise*PinnacleDivide(origin,shape)*ridge - (1.69f+.29f*Signed(key))*offset;
        crest += split*fmaxf(0,spur-crest);
    }
    return crest;
}

// The outer buttresses merge into a low apron of scree. The same apron
// fills the bottoms of gullies incised into the steeper upper ridge.
static float Pinnacle(float x, float z, float rank, float rough, float detail)
{
    float d = hypotf(x,z);
    if (d >= 6100) return 0;
    float rise = 5410+1960*rank;
    uint32_t shape = Scramble((uint32_t)lroundf(rank*1023));
    float apron = (1200+480*rank)*Ease(5950,850,d);
    float crest = apron;
    float bend = d*(.035f*rough + .013f*detail);
    for (int i=0; d>2200 && i<5; ++i) {
        uint32_t key = Scramble(shape+(uint32_t)i);
        float angle = i*(2*PI/5)+.29f*Signed(key);
        float sn = sinf(angle), cs = cosf(angle);
        float t = (x*cs+z*sn)/(4820+1090*Signed(key>>10));
        if (t<=0 || t>=1) continue;
        float across = fabsf(z*cs-x*sn + bend + 280*Signed(key>>20)*sinf(7*t));
        float shoulder = .33f+.12f*Signed(key>>20);
        float ridge = (1-t)*(1-.46f*t) + .092f*Ease(.14f,0,fabsf(t-shoulder));
        float fall = (1.55f+.46f*Signed(key>>10))*across;
        crest = fmaxf(crest,rise*ridge-fall);
    }
    float upper = Ease(3410,2200,d);
    if (upper>0) {
        float crown = PinnacleCrown(x,z,d,rise,shape,rough,detail);
        crest = Lerp(crest,fmaxf(apron,crown),upper);
    }
    float scar = Ease(46,810,d)*((390+140*upper)*rough + (85+70*upper)*detail);
    return fmaxf(0,Ease(6100,2950,d)*(crest+scar));
}

// The buried conduit follows the same strike as the upper gallery. Keep
// the lake level fixed throughout a province, including across cube seams.
// Fractures widen downstream into a basin with a dry rim. Where the two
// passages meet, dissolve the intervening rock into a single open shaft.
static void Aquifer(float axis, float z, float rank, float rough, float detail,
                    float fade, float crest, TerrainLayers *layers)
{
    if (z < 780 || z > 4280 || fade < .2f) return;
    float run = z-2460;
    float wall = axis + 128*sinf(.0027f*run) + 112*rough;
    float bowl = hypotf((wall-140)*1.13f,run*.76f) + 110*rough;
    float throat = fabsf(wall+245*sinf(.003f*z));
    float channel = Ease(180,52,throat)*Ease(780,1360,z)*Ease(4280,3630,z);
    float dome = Ease(920+270*rank,180,bowl);
    float open = fmaxf(dome,channel*.43f)*Ease(.2f,.78f,fade);
    if (open <= .01f) return;
    int water = -95-(int)lroundf(126*rank);
    float lake = Ease(770,320,bowl-75*rough);
    float stream = Ease(99,27,throat)*Ease(870,1420,z)*Ease(4020,3680,z);
    float floor = water + 37 + 47*rough + 10*detail - fmaxf(130*lake,52*stream);
    int low = (int)lroundf(floor);
    int high = (int)lroundf(water + 39 + (248+74*rank)*open + 48*rough + 15*detail);
    int cap = (int)floorf(crest)-12;
    if (layers->cavities) {
        TerrainLayer upper = layers->spans[0];
        float sink = hypotf((axis+92)*.92f,(z-2300)*.85f) + 42*rough;
        float breach = Ease(236,80,sink);
        float ceiling = fminf(high,upper.low-38);
        high = (int)lroundf(ceiling + breach*(upper.low+45-ceiling));
        if (low >= upper.low) return;
        if (high >= upper.low) {
            layers->lowerMask = layers->shaftMask = 1;
            layers->spans[0] = (TerrainLayer){low,upper.high,low < water ? water : low};
            return;
        }
    }
    if (high > cap) high = cap;
    if (high <= low+3) return;
    TerrainLayers lower = {0};
    int waterEnd = water < low ? low : water > high ? high : water;
    if (!TerrainLayersAddCavity(&lower,low,high,waterEnd)) return;
    if (layers->cavities) {
        TerrainLayer upper = layers->spans[0];
        if (!TerrainLayersAddCavity(&lower,upper.low,upper.high,upper.waterEnd)) return;
    }
    lower.lowerMask = 1;
    *layers = lower;
}

// Broken beds of resistant rock form a high table and two smaller outliers.
// Use a common datum for each bed so gullies in the landscape below never
// cut a copy of their shape into the floating shelf. The tapered underside
// exposes a long keel along the original fracture and several hanging ribs.
static void HangingBeds(float x, float z, float rank, float rough, float detail,
                        float fade, float crest, TerrainLayers *layers)
{
    if (fade < .36f || fabsf(x)>2600 || z<280 || z>5060) return;
    float along = z-2470;
    float cross = x + .27f*along + 120*sinf(.004f*along) + 110*rough;
    float a = hypotf(cross/(680+300*rank),along/(1210+370*rank));
    float b = hypotf((cross-1340)/315,(along-960)/570);
    float c = hypotf((cross+1290)/242,(along+520)/372);
    float d = fminf(a,fminf(b,c)) + rough*.235f + detail*.058f;
    float profile = Ease(1,.76f,d)*Ease(.36f,.84f,fade);
    if (profile < .015f) return;
    float keel = Ease(1,.11f,d);
    float spine = Ease(420,28,fabsf(cross+135*sinf(.006f*along)));
    float rib = Ease(.22f,.86f,cosf(cross*.022f+along*.009f+rough*4));
    float base = 2760+rank*820+(b<a ? 315 : c<a ? -440 : 0);
    int high = (int)lroundf(base + (115*keel+134*rough+17*detail)*profile + .023f*along);
    int low = high - (int)lroundf(profile*(90+keel*(278+277*spine+111*rib)+60*rough));
    if (low > crest+192 && high > low+2) TerrainLayersAddRock(layers,low,high);
}

// A soluble seam crosses the raised rib at the foot of an isolated
// peak. The main arch opens at both flanks. A much lower passage in
// the same bedding plane leads into a chamber below the long axis.
static float Karst(float x, float z, float rank, float rough, float detail,
                   float base, float fade, TerrainStrata *strata)
{
    x -= 8400;
    if (fabsf(x)>3000 || fabsf(z)>5450 || fade<.001f) return base;
    float axis = x + 290*sinf(.0013f*z) + 97*rough;
    float spine = hypotf(axis*.94f,z*.32f) + rough*162;
    float flanks = Ease(1570,370,spine);
    float crown = Ease(720,250,fabsf(axis)+rough*220)*Ease(4600,2300,fabsf(z));
    float ridge = (280+100*rank)*flanks + (440+320*rank)*crown;
    float crest = base+fade*ridge*(1+.12f*sinf(.006f*z)+.1f*rough+.025f*detail);
    if (crest < base+1) return base;
    *strata = (TerrainStrata){.kind=PROVINCE_KARST};
    float width = 470+240*rank;
    float cross = (z + 104*sinf(x*.0034f) + rough*110)/width;
    float arch = sqrtf(fmaxf(0,1-cross*cross));
    float joint = fabsf(axis+210*sinf(.005f*z)+75*rough);
    float gallery = Ease(141,55,joint)*Ease(0,380,z)*Ease(3000,2100,z);
    float chamber = Ease(630,200,hypotf(axis+60,(z-2210)*.62f)+65*rough);
    float high = fmaxf((420+140*rank)*arch,fmaxf(73*gallery,268*chamber));
    float low = 24*flanks + 12*detail + 20*rough - 55*chamber;
    int floor = (int)lroundf(base+fade*low);
    int roof = floor + (int)lroundf(fade*high*(1+.10f*rough+.04f*detail));
    if (roof > floor+2) {
        if (crest <= roof+5) return fminf(crest,(float)floor);
        TerrainLayersAddCavity(&strata->layers,floor+1,roof,floor+1);
    }
    Aquifer(axis,z,rank,rough,detail,fade,crest,&strata->layers);
    return crest;
}

// Uplifted coasts follow a resistant belt along the continental shelf.
// The narrow littoral scarp gives way inland to a much longer dip slope.
static float Headland(uint32_t seed, Vector3 direction, float continent)
{
    if (continent <= .5f || continent >= .559f) return 0;
    float fault = TerrainDirectionalNoise(seed,direction,1.f/15400,1987u);
    if (fault <= .59f) return 0;
    float hard = TerrainDirectionalNoise(seed,direction,1.f/1850,1999u);
    float shore = continent - .5f;
    float ledge = .0024f + .0022f*hard;
    float wall = .19f*Ease(0,.0018f,shore) + .66f*Ease(.0009f,ledge,shore) +
                 .15f*Ease(ledge,ledge+.012f,shore);
    return wall*Ease(.059f,.009f,shore)*Ease(.59f,.77f,fault)*(320+440*hard);
}

float TerrainProvinceAt(uint32_t seed, Vector3 direction, float base,
                        float continent, float detail, TerrainStrata *out)
{
    Vector3 p = Vector3Scale(direction,SURFACE_RADIUS_BLOCKS);
    const ProvinceTile *sites = Sites(seed,p);
    TerrainStrata strata = {0};
    float headland = Headland(seed,direction,continent);
    float ground = base + headland;
    TerrainLayers beds = {0};
    if (headland > 14) strata.kind = PROVINCE_HEADLAND;
    for (int i = 0; i < sites->count; ++i) {
        const Province *site = sites->sites+i;
        Vector3 delta = Vector3Subtract(p,site->center);
        float d2 = Vector3LengthSqr(delta);
        if (d2 >= (float)REACH*REACH) continue;
        float r = site->rank;
        float x = Vector3DotProduct(delta,site->along);
        float z = Vector3DotProduct(delta,site->across);
        float fade = Ease((float)REACH*REACH,13500.f*13500,d2);
        float inland = Ease(.49f,.55f,continent);
        TerrainProvinceKind kind = site->kind;
        if (kind != PROVINCE_VOLCANO && inland <= 0) continue;
        float rough = TerrainDirectionalNoise(seed,direction,1.f/720,1891u)-.5f;
        float fold = TerrainDirectionalNoise(seed,direction,1.f/6400,1873u)-.5f;
        x += 1720*fold + rough*62;
        z += 1460*fold + 340*sinf(x*.0011f);
        float h = 0, ice = 0;
        if (kind == PROVINCE_RIFT) {
            h = Rift(x,z,r,rough);
            fade *= inland;
        } else if (kind == PROVINCE_GLACIER) {
            h = Glacier(x,z,r,rough,detail,&ice);
            fade *= inland;
            float snowline = 1850-1600*fabsf(direction.y);
            float frozen = Ease(snowline-610,snowline+100,base+fade*(h-ice));
            h -= ice*(1-frozen);
            ice *= frozen;
        } else if (kind == PROVINCE_VOLCANO) {
            h = Caldera(x,z,r,rough,r>.25f);
            // Shield volcanoes can rise from the abyss. Keep the
            // submarine approach continuous as the cone meets its base.
            float pedestal = Ease(0,800,h);
            h += fmaxf(0, HOME_SEA_LEVEL-440-base)*pedestal;
        } else {
            h = Pinnacle(x,z,r,rough,detail);
            fade *= inland;
            TerrainStrata karst = {0};
            float rib = Karst(x,z,r,rough,detail,base,fade,&karst);
            if (out) HangingBeds(x-8400,z,r,rough,detail,fade,rib,&beds);
            if (rib > ground && rib > base+fade*h) {
                ground = rib;
                strata = karst;
                continue;
            }
        }
        float peak = base + fade*h;
        if (peak <= ground) continue;
        ground = peak;
        if (fade*h > 14) strata = (TerrainStrata){.kind=kind, .iceDepth=(uint16_t)lroundf(ice*fade)};
    }
    if (out) {
        for (int i=0; i<beds.count; ++i) {
            TerrainLayer bed = beds.spans[i];
            if (bed.low > ground+192) TerrainLayersAddRock(&strata.layers,bed.low,bed.high);
        }
        *out = strata;
    }
    // Compressed summits keep their local gradients above the highest
    // standalone ranges, even where two uplifts coincide.
    if (ground > 8600) ground = 8600 + 430*tanhf((ground-8600)/430);
    return ground;
}
