#ifndef VOXELCRAFT_AERIAL_PERSPECTIVE_H
#define VOXELCRAFT_AERIAL_PERSPECTIVE_H

// All three passes use the same spherical air column, in camera tangent space.
#define AIR_COLUMN_GLSL \
    "// Sea radius, camera height above sea, weather extinction.\n" \
    "uniform vec3 airShell;\n" \
    "vec2 airInterval(vec3 ray, float distanceLimit) {\n" \
    "    float r = airShell.x + airShell.y;\n" \
    "    float b = r*ray.y;\n" \
    "    float c = (airShell.y - 40000.0)*(r + airShell.x + 40000.0);\n" \
    "    float h = sqrt(max(0.0, b*b - c));\n" \
    "    return vec2(max(0.0, -b-h), min(distanceLimit, h-b));\n" \
    "}\n" \
    "// Integrate the molecular and boundary layers along the actual chord.\n" \
    "// The 8 Gauss nodes cluster around the ends, including steep orbital views.\n" \
    "vec2 airColumns(vec3 ray, float limit) {\n" \
    "    vec2 hit = airInterval(ray, limit);\n" \
    "    if (hit.y <= hit.x) return vec2(0);\n" \
    "    vec3 p = vec3(0, airShell.x + airShell.y, 0);\n" \
    "    float halfPath = 0.5*(hit.y - hit.x);\n" \
    "    vec3 mid = p + ray*(hit.x + halfPath);\n" \
    "    const vec4 nodes = vec4(0.18343464, 0.52553241, 0.79666648, 0.96028986);\n" \
    "    const vec4 weights = vec4(0.36268378, 0.31370665, 0.22238103, 0.10122854);\n" \
    "    vec2 sum = vec2(0);\n" \
    "    for (int i = 0; i < 4; ++i) {\n" \
    "        vec3 offset = ray*(halfPath*nodes[i]);\n" \
    "        vec2 h = max(vec2(length(mid-offset), length(mid+offset))-airShell.x, vec2(0));\n" \
    "        sum += weights[i]*(exp(-h.x/vec2(7600,1550)) + exp(-h.y/vec2(7600,1550)));\n" \
    "    }\n" \
    "    return halfPath*sum;\n" \
    "}\n" \
    "// At an orbital terminator the observer and the visible ground can\n" \
    "// be on opposite sides of sunrise. The nearest dense air gets the local sun.\n" \
    "float solarHeight(vec3 ray, float limit) {\n" \
    "    float r = airShell.x + airShell.y;\n" \
    "    vec3 radial = vec3(0,r,0) + ray*clamp(-r*ray.y,0.0,limit);\n" \
    "    return dot(normalize(radial),sunDirection);\n" \
    "}\n" \
    "vec3 scatterColor(vec3 ray, vec2 column, float altitude) {\n" \
    "    float mu = dot(ray, sunDirection);\n" \
    "    float sunward = max(0.0, mu);\n" \
    "    float noon = smoothstep(-0.08, 0.55, altitude);\n" \
    "    float dusk = 1.0-smoothstep(0.04,0.42,abs(altitude));\n" \
    "    float day = smoothstep(-0.16, 0.30, altitude);\n" \
    "    float haze = clamp(column.y/max(1.0,column.x), 0.0, 1.0);\n" \
    "    vec3 molecular = mix(vec3(.042,.067,.148), vec3(.35,.60,.91), day);\n" \
    "    vec3 mist = mix(vec3(.08,.105,.19), vec3(.79,.88,.94), day);\n" \
    "    vec3 blue = mix(molecular, mist, clamp(.13+1.05*haze, 0.0, 1.0));\n" \
    "    float glow = pow(sunward, 4.0);\n" \
    "    vec3 warm = mix(vec3(.43,.35,.51),vec3(1.0,.55,.26),.15+.85*glow);\n" \
    "    vec3 tint = mix(blue, warm, dusk*(.25+.68*haze)*(.5+.5*glow));\n" \
    "    return tint + vec3(1,.78,.49)*(noon*.13+dusk*.31)*pow(sunward,18.0);\n" \
    "}\n"

#define AERIAL_PERSPECTIVE_GLSL \
    "vec2 sunlight(vec3 v) {\n" \
    "    if (airShell.x <= 0.0) return vec2(directStrength,ambientStrength);\n" \
    "    vec3 p = v + vec3(0,airShell.x+airShell.y,0);\n" \
    "    float mu = dot(normalize(p), sunDirection);\n" \
    "    float high = smoothstep(4000.0,42000.0,airShell.y);\n" \
    "    float ratio = min(1.0,airShell.x/max(1.0,length(p)));\n" \
    "    float dip = sqrt(max(0.0,1.0-ratio*ratio));\n" \
    "    float illuminated = smoothstep(-.04,.04,mu+dip);\n" \
    "    float sky = smoothstep(-.16,.45,mu);\n" \
    "    float highLight = illuminated*mix(.84,2.20,smoothstep(-.02,.57,mu));\n" \
    "    float fill = mix(.025,.57,sky);\n" \
    "    float shade = cloudTransmission(p);\n" \
    "    return mix(vec2(directStrength,ambientStrength),vec2(highLight,fill),high)*vec2(shade,.8+.2*shade);\n" \
    "}\n" \
    "vec3 aerialPerspective(vec3 color, vec3 ray, float dist, float cap) {\n" \
    "    float path = max(dist - fogStart, 0.0);\n" \
    "    if (airShell.x <= 0.0)\n" \
    "        return mix(color, fogColor, min(cap, 1.0-exp(-path*fogDensity)));\n" \
    "    if (path < 0.001) return color;\n" \
    "    vec2 column = airColumns(ray,dist)*(path/dist);\n" \
    "    float weather = airShell.z*min(path, 35000.0);\n" \
    "    vec3 optical = column.x*vec3(.000010,.000014,.000021)\n" \
    "        + column.y*.000022 + weather;\n" \
    "    vec3 scattered = scatterColor(ray,column,solarHeight(ray, dist));\n" \
    "    scattered = mix(scattered, fogColor, min(.85,weather*.46));\n" \
    "    return mix(color, scattered, 1.0-exp(-optical));\n" \
    "}\n"

#ifndef AIR_COLUMN_ONLY
static const char *airFragmentShader =
    "#version 330\n"
    "uniform vec3 sunDirection;\n"
    "uniform vec3 viewForward, viewRight, viewUp;\n"
    "uniform vec2 viewport;\n"
    "uniform vec3 skyColor, fogColor;\n"
    "out vec4 finalColor;\n"
    AIR_COLUMN_GLSL
    "void main() {\n"
    "    vec2 pixel = gl_FragCoord.xy/viewport*2.0 - 1.0;\n"
    "    vec3 ray = normalize(viewForward + pixel.x*viewRight + pixel.y*viewUp);\n"
    "    float r = airShell.x + airShell.y;\n"
    "    float b = ray.y*r;\n"
    "    float h = b*b - airShell.y*(r+airShell.x);\n"
    "    float path = (b < 0.0 && h > 0.0) ? max(0.0,-b-sqrt(h)) : 1200000.0;\n"
    "    vec2 column = airColumns(ray,path);\n"
    "    float elevation = solarHeight(ray,path);\n"
    "    float day = smoothstep(-.12,.37,elevation);\n"
    "    float forward = max(dot(ray,sunDirection),0.0);\n"
    "    float dusk = 1.0-smoothstep(.035,.43,abs(elevation));\n"
    "    float optical = dot(column,vec2(.000017,.000027));\n"
    "    float air = 1.0-exp(-optical);\n"
    "    vec3 rim = scatterColor(ray,column,elevation);\n"
    "    vec3 sky = rim*air;\n"
    "    // The overhead light falls with the air column. Keep a saturated\n"
    "    // zenith below the stratosphere and let grazing paths retain a limb.\n"
    "    float above = smoothstep(0.0,.72,ray.y);\n"
    "    vec3 high = mix(skyColor, vec3(.18,.44,.77),day*.55);\n"
    "    vec3 twilight = mix(vec3(.16,.22,.41), vec3(.95,.44,.22), pow(forward,3.0));\n"
    "    high = mix(high,twilight,dusk*(1.0-above)*.7);\n"
    "    float lower = exp(-max(airShell.y,0.0)/11400.0);\n"
    "    vec3 nearSky = mix(rim,high,pow(max(ray.y,0.0),.40));\n"
    "    nearSky += vec3(1,.78,.48)*pow(forward,150.0)*(.24*day+.56*dusk);\n"
    "    sky = mix(sky,nearSky,lower);\n"
    "    sky = mix(sky, fogColor, lower*(1.0-exp(-airShell.z*3400.0))*.84);\n"
    "    float dither = fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));\n"
    "    finalColor = vec4(sky+(dither-.5)/255.0, 1.0);\n"
    "}\n";

#endif

#endif
