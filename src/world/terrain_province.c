#include "world/terrain_province_internal.h"
#include "world/terrain_glacier_internal.h"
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
    float rim = bowl-75*rough;
    float lake = Ease(770,320,rim);
    float stream = Ease(99,27,throat)*Ease(870,1420,z)*Ease(4020,3680,z);
    float floor = water + 37 + 47*rough + 10*detail - fmaxf(130*lake,52*stream);
    // A high-water notch follows the outboard wall. A low limestone
    // bench separates the sloping lake bed from the scree.
    float bench = Ease(400,550,wall)*Ease(485,565,rim)*Ease(835,705,rim);
    float terrace = 4 + 15*Ease(690,795,rim) - 27*Ease(594,520,rim);
    floor = Lerp(floor,water+terrace,bench);
    float ceiling = water + 39 + (248+74*rank)*open + 48*rough + 15*detail;
    float joint = run + 115*(rank-.5f) + 65*rough;
    if (!layers->cavities && wall>300) {
        // Resistant ribs break the basin into channels. The cap and
        // pedestal flare at different rates and meet in the thick cores.
        float vein = wall-566 + 22*sinf(.031f*joint) + 28*rough;
        float gap = cosf(joint*.038f + rank*4 + 1.6f*rough);
        float edge = fabsf(vein) + 21*detail + 71*Ease(.52f,-.47f,gap);
        float strength = Ease(440,300,fabsf(joint))*Ease(450,505,wall);
        float height = fmaxf(0,ceiling-floor);
        floor += height*strength*(.16f*Ease(66,18,edge)+.41f*Ease(28,7,edge));
        ceiling -= height*strength*(.39f*Ease(85,12,edge)+.29f*Ease(34,8,edge));
    }
    int low = (int)lroundf(floor);
    int high = (int)lroundf(ceiling);
    // A transverse fracture brings down successive beds over the shelf.
    // The last metre of broken rock is removed by the same erosion pass
    // that opens the main arch. Leave the water below an intact roof.
    int cap = (int)floorf(crest)-12;
    if (!layers->cavities && bench>.99f && high>low+48 &&
        low>water && crest>HOME_SEA_LEVEL+50) {
        float scarp = rim-656 + 9*sinf(.038f*joint) + 12*detail;
        float sink = hypotf(scarp,joint*.49f) + 9*rough + 4*detail;
        float rise = .28f*Ease(107,54,sink) + .31f*Ease(71,52,sink) +
                     .41f*Ease(48,27,sink);
        rise *= Ease(601,626,rim)*Ease(750,706,rim);
        cap = (int)floorf(crest)-1;
        high = (int)lroundf(Lerp(high,cap,rise));
    }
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

// An oblique fault separates the resistant cap from the lower outcrops.
// Each remnant has a long windward shoulder, an eroded bay on its other
// side and two intersecting sets of hanging ribs. Work in strike metres so
// the ledges and the ribs stay aligned when the province bends.
static void HangingBeds(float x, float z, float rank, float rough, float detail,
                        float fade, float crest, TerrainLayers *layers)
{
    if (fade < .05f || fabsf(x)>3400 || z<250 || z>4800) return;
    float along = z-2470;
    float cross = x + .27f*along + 120*sinf(.004f*along) + 110*rough;
    uint32_t shape = Scramble((uint32_t)lroundf(rank*1023) + 415u);
    // Cut an open fracture through the cap before rotating the outliers.
    // Its walls share a folded trace, with a wider gap near the mouths.
    float fracture = fabsf(cross)-1050-68*sinf(.007f*along+Signed(shape))-97*rough;
    float gap = 45+28*Ease(200,1200,fabsf(along));
    if (fabsf(fracture)<gap) return;
    int side = fracture < 0 ? 0 : cross>0 ? 1 : -1;
    float width = 680+300*rank, run = 1210+370*rank;
    if (side) {
        shape = Scramble(shape+(side>0 ? 71u : 17u));
        along -= side>0 ? 960 : -520;
        cross -= side>0 ? 1480 : -1360;
        cross += (.09f+.14f*Signed(shape))*along;
        width = (side>0 ? 349 : 244) + 38*Signed(shape>>10);
        run = (side>0 ? 620 : 418) + 72*Signed(shape>>20);
    }
    float u = cross/width, v = along/run;
    float strike = Signed(shape);
    float joint = u + .27f*v + .12f*sinf(4*v+strike) + .29f*rough;
    float bay = Ease(.33f,0,fabsf(v-.36f*strike))*Ease(.22f,.88f,u);
    float fault = Ease(.18f,0,fabsf(joint+.26f))*Ease(.24f,.94f,-v);
    float edge = fmaxf(fabsf(u+.14f*v)-.04f, fabsf(v-.13f*u));
    float radius = hypotf(u,v);
    float d = fmaxf(edge, radius+.12f*u*v+.11f*sinf(5*v+strike)*u) +
              .36f*bay + .30f*fault + rough*.27f + detail*.046f;
    // Cross joints open into coves where the strike bends. Resistant
    // stretches leave short broken bluffs instead of a continuous wall.
    if (d>=1.2f) return;
    float jointWave = sinf(10*v-5*u+strike+rough*4);
    float rib = Ease(.22f,.86f,cosf(cross*.022f+along*.009f+rough*4));
    float bluff = Ease(.10f,.94f,-jointWave);
    float channel = Ease(.22f,.92f,jointWave)*(1-.64f*rib);
    d += Ease(.41f,.94f,d)*(.20f*channel-.085f*bluff+.07f*detail);
    d += .19f*Ease(gap+154,gap,fabsf(fracture));
    if (d>=1) return;
    d = fmaxf(d,Ease(gap+220,gap,fabsf(fracture)));
    d = fmaxf(d,Ease(.38f,.05f,fade));

    // The central bench remains accessible. A raised rim and its spur
    // descend towards the broken flank through two resistant strata.
    float weather = radius + rough*.235f + detail*.058f;
    float keel = Ease(1,.11f,weather);
    float spine = Ease(420,28,fabsf(cross+135*sinf(.006f*along)));
    float datum = 2760+rank*820+(side>0 ? 315 : side<0 ? -440 : 0);
    float cap = 115*keel+134*rough+17*detail;
    float root = 90+keel*(278+277*spine+111*rib)+60*rough;
    float exposed = side ? 1 : Ease(.32f,.60f,radius);
    float taper = Ease(1,.54f,d);
    float wear = Ease(.64f,1,d)*(1-.17f*bluff);
    float rim = fmaxf(0,1-1.55f*fabsf(joint+.53f)-.86f*fabsf(v-.34f));
    float spur = fmaxf(0,1-2.15f*fabsf(joint-.46f)-1.25f*fabsf(v+.46f));
    float tilt = .67f*v-.36f*u+.24f*rough;
    float step = 56*Ease(-.15f,-.07f,tilt) + 83*Ease(.25f,.36f,tilt);
    float scale = side ? .48f+.15f*Signed(shape>>10) : 1;
    float peak = fmaxf((486+66*strike)*rim,292*spur);
    float gouge = Ease(.39f,.84f,d)*(148*channel - 70*bluff - 32*rib);
    float high = datum + .023f*along + cap + exposed*scale*
                 (peak+step-92-120*(1-taper)+52*rough+31*detail-gouge-wear*(97+.41f*peak));
    // The hanging ribs retreat under the exposed shoulder, leaving only
    // the resistant bed at its lip. Keep a walkable central bench.
    float tooth = Ease(.41f,.02f,fabsf(joint-.11f-.29f*sinf(5*v+strike)));
    float spurRoot = Ease(.26f,0,fabsf(joint+.43f-.2f*v));
    float under = 123+89*taper+383*tooth+246*spurRoot+126*rim+112*rib+82*rough;
    float depth = fmaxf(86,under+peak*.71f)*scale+46;
    float thickness = Lerp(root,Lerp(depth,68+23*rib,wear),exposed);
    int top = (int)lroundf(high);
    int low = top-(int)lroundf(thickness);
    if (low > crest+192) TerrainLayersAddRock(layers,low,top);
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
    float scour = 0;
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
            fade *= inland;
            h = TerrainGlacierRelief(x,z,r,rough,detail,base,fade,direction.y,&ice);
            scour = fmaxf(scour,-fade*h);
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
    // The lower trough can cut into inherited topography. Fade out that
    // incision against a neighbouring uplift, independently of site order.
    if (scour > 0) {
        float cut = scour*Ease(scour,0,ground-base);
        ground -= cut;
        if (cut > 14) strata = (TerrainStrata){.kind=PROVINCE_GLACIER};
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
