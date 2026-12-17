#include "core/debug_control.h"
#include "core/config.h"
#include <inttypes.h>

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

void DebugControlInitFds(DebugControl *control, bool enabled,
                         int inputFd, int outputFd)
{
    if (!control) return;
    *control = (DebugControl){
        .enabled = enabled,
        .inputFd = inputFd,
        .outputFd = outputFd
    };
}

void DebugControlInit(DebugControl *control, bool enabled)
{
    DebugControlInitFds(control, enabled, STDIN_FILENO, STDOUT_FILENO);
}

static DebugControlCommand DebugControlParseMarker(
    DebugControl *control, const char *original, const char *normalized)
{
    if (strcmp(normalized, "marker list") == 0) {
        return DEBUG_CONTROL_COMMAND_MARKER_LIST;
    }
    if (strcmp(normalized, "marker target none") == 0) {
        control->marker.id = 0u;
        return DEBUG_CONTROL_COMMAND_MARKER_TARGET;
    }

    unsigned id = 0u;
    char trailing = '\0';
    if (sscanf(normalized, "marker target %u %c", &id, &trailing) == 1 &&
        id != 0u) {
        control->marker.id = id;
        return DEBUG_CONTROL_COMMAND_MARKER_TARGET;
    }
    if (sscanf(normalized, "marker remove %u %c", &id, &trailing) == 1 &&
        id != 0u) {
        control->marker.id = id;
        return DEBUG_CONTROL_COMMAND_MARKER_REMOVE;
    }

    float x = 0.0f;
    float z = 0.0f;
    char color[DEBUG_CONTROL_MARKER_COLOR_SIZE] = { 0 };
    int nameOffset = -1;
    if (sscanf(normalized, "marker add %f %f %15s %n",
               &x, &z, color, &nameOffset) == 3 &&
        nameOffset >= 0 && original[nameOffset] != '\0' &&
        isfinite(x) && isfinite(z) && fabsf(x) <= 1000000.0f &&
        fabsf(z) <= 1000000.0f &&
        strlen(original + nameOffset) < sizeof(control->marker.name)) {
        control->marker.x = x;
        control->marker.z = z;
        snprintf(control->marker.color, sizeof(control->marker.color),
                 "%s", color);
        snprintf(control->marker.name, sizeof(control->marker.name),
                 "%s", original + nameOffset);
        return DEBUG_CONTROL_COMMAND_MARKER_ADD;
    }
    return DEBUG_CONTROL_COMMAND_INVALID;
}

static DebugControlCommand DebugControlParseStreamAudit(
    DebugControl *control, const char *line)
{
    if (strcmp(line, "stream profile") == 0) return DEBUG_CONTROL_COMMAND_STREAM_PROFILE;
    if (strcmp(line, "stream wait") == 0) {
        control->streamWaitFrames = DEBUG_CONTROL_STREAM_WAIT_DEFAULT_FRAMES;
        return DEBUG_CONTROL_COMMAND_STREAM_WAIT;
    }

    unsigned waitFrames = 0u;
    char waitTrailing = '\0';
    if (sscanf(line, "stream wait %u %c", &waitFrames, &waitTrailing) == 1 &&
        waitFrames >= 1u &&
        waitFrames <= DEBUG_CONTROL_STREAM_WAIT_MAX_FRAMES) {
        control->streamWaitFrames = waitFrames;
        return DEBUG_CONTROL_COMMAND_STREAM_WAIT;
    }

    if (strcmp(line, "stream audit") == 0) {
        control->streamAuditRadius = 2;
        control->streamAuditUsePlayerPosition = true;
        return DEBUG_CONTROL_COMMAND_STREAM_AUDIT;
    }

    int x = 0;
    int y = 0;
    int z = 0;
    int radius = 0;
    int offset = -1;
    int fields = sscanf(line, "stream audit at %d %d %d %d %n",
                        &x, &y, &z, &radius, &offset);
    bool atValid = fields == 4 && offset >= 0 && line[offset] == '\0' &&
        radius >= 1 && radius <= 4;
    if (!atValid) {
        offset = -1;
        fields = sscanf(line, "stream audit at %d %d %d %n",
                        &x, &y, &z, &offset);
        atValid = fields == 3 && offset >= 0 && line[offset] == '\0';
        if (atValid) radius = 2;
    }
    if (atValid) {
        control->streamAuditX = x;
        control->streamAuditY = y;
        control->streamAuditZ = z;
        control->streamAuditRadius = radius;
        control->streamAuditUsePlayerPosition = false;
        return DEBUG_CONTROL_COMMAND_STREAM_AUDIT;
    }

    char trailing = '\0';
    if (sscanf(line, "stream audit %d %c", &radius, &trailing) == 1 &&
        radius >= 1 && radius <= 4) {
        control->streamAuditRadius = radius;
        control->streamAuditUsePlayerPosition = true;
        return DEBUG_CONTROL_COMMAND_STREAM_AUDIT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseShip(DebugControl *control,
                                                 const char *line)
{
    if (strcmp(line, "ship begin") == 0) {
        return DEBUG_CONTROL_COMMAND_SHIP_BEGIN;
    }
    if (strcmp(line, "ship exit") == 0) return DEBUG_CONTROL_COMMAND_SHIP_EXIT;
    if (strcmp(line, "ship enter") == 0) {
        return DEBUG_CONTROL_COMMAND_SHIP_ENTER;
    }
    if (strcmp(line, "ship dust") == 0) {
        return DEBUG_CONTROL_COMMAND_SHIP_DUST;
    }

    if (strcmp(line, "ship brake") == 0) return DEBUG_CONTROL_COMMAND_SHIP_BRAKE;
    if (!strcmp(line, "ship loadout explorer") || !strcmp(line, "ship loadout laden")) {
        control->shipLaden = !strcmp(line, "ship loadout laden");
        return DEBUG_CONTROL_COMMAND_SHIP_LOADOUT;
    }
    if (!strcmp(line, "ship autopilot on") || !strcmp(line, "ship autopilot off")) {
        control->shipAutopilot = !strcmp(line, "ship autopilot on");
        return DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT;
    }
    if (!strcmp(line, "ship land on") || !strcmp(line, "ship land off")) {
        control->shipLand = !strcmp(line, "ship land on");
        return DEBUG_CONTROL_COMMAND_SHIP_LAND;
    }
    float exhaustDemand = 0.0f;
    char trailing = '\0';
    float speed;
    if (sscanf(line,"ship cruise %f %c",&speed,&trailing)==1 &&
        isfinite(speed) && speed>=0 && speed<=3200) {
        control->shipCruise=speed;
        return DEBUG_CONTROL_COMMAND_SHIP_CRUISE;
    }
    if (sscanf(line, "ship exhaust %f %c", &exhaustDemand, &trailing) == 1 &&
        isfinite(exhaustDemand) && exhaustDemand >= 0.0f &&
        exhaustDemand <= 1.0f) {
        control->shipExhaustDemand = exhaustDemand;
        return DEBUG_CONTROL_COMMAND_SHIP_EXHAUST;
    }

    DebugControlInput input = { 0 };
    unsigned frames = 0u;
    if (sscanf(line, "ship input %f %f %f %u %c",
               &input.forward, &input.strafe, &input.vertical,
               &frames, &trailing) == 4 && isfinite(input.forward) &&
        isfinite(input.strafe) && isfinite(input.vertical) &&
        input.forward >= -1.0f && input.forward <= 1.0f &&
        input.strafe >= -1.0f && input.strafe <= 1.0f &&
        input.vertical >= -1.0f && input.vertical <= 1.0f &&
        frames >= 1u && frames <= 600u) {
        input.frames = frames;
        control->shipInput = input;
        return DEBUG_CONTROL_COMMAND_SHIP_INPUT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseFluid(DebugControl *control,
                                                  const char *line)
{
    if (strcmp(line, "fluid inspect") == 0) {
        control->fluidUsePlayerPosition = true;
        return DEBUG_CONTROL_COMMAND_FLUID_INSPECT;
    }

    int x = 0;
    int y = 0;
    int z = 0;
    unsigned value = 0u;
    char trailing = '\0';
    if (sscanf(line, "fluid inspect %d %d %d %c", &x, &y, &z,
               &trailing) == 3) {
        control->fluidX = x;
        control->fluidY = y;
        control->fluidZ = z;
        control->fluidUsePlayerPosition = false;
        return DEBUG_CONTROL_COMMAND_FLUID_INSPECT;
    }
    if (sscanf(line, "fluid set %d %d %d %u %c", &x, &y, &z,
               &value, &trailing) == 4 && value <= 255u) {
        control->fluidX = x;
        control->fluidY = y;
        control->fluidZ = z;
        control->fluidVolume = value;
        return DEBUG_CONTROL_COMMAND_FLUID_SET;
    }
    if (sscanf(line, "fluid step %u %c", &value, &trailing) == 1 &&
        value >= 1u && value <= 1000000u) {
        control->fluidTicks = value;
        return DEBUG_CONTROL_COMMAND_FLUID_STEP;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseBlock(DebugControl *control,
                                                  const char *line)
{
    int x = 0;
    int y = 0;
    int z = 0;
    char trailing = '\0';
    int typeOffset = -1;
    if (sscanf(line, "block set %d %d %d %n",
               &x, &y, &z, &typeOffset) == 3 && typeOffset >= 0 &&
        line[typeOffset] != '\0' &&
        strlen(line + typeOffset) < sizeof(control->blockQuery) &&
        x >= -1000000 && x <= 1000000 &&
        y >= -1000000 && y <= 1000000 &&
        z >= -1000000 && z <= 1000000) {
        control->blockSetX = x;
        control->blockSetY = y;
        control->blockSetZ = z;
        snprintf(control->blockQuery, sizeof(control->blockQuery), "%s",
                 line + typeOffset);
        return DEBUG_CONTROL_COMMAND_BLOCK_SET;
    }
    if (sscanf(line, "block gallery %d %d %d %c", &x, &y, &z,
               &trailing) == 3 && x >= -1000000 && x <= 1000000 &&
        y >= -1000000 && y <= 1000000 &&
        z >= -1000000 && z <= 1000000) {
        control->blockGalleryX = x;
        control->blockGalleryY = y;
        control->blockGalleryZ = z;
        return DEBUG_CONTROL_COMMAND_BLOCK_GALLERY;
    }

    /* `cell inspect address FACE U V RADIAL`: FACE is a SurfaceFace ordinal and
     * U/V are face-block coordinates. The six faces share the configured extent. RADIAL keeps
     * the same range as the `cell inspect X Y Z` block coordinates below. An
     * out-of-range address must not parse: the previous unconditional write let
     * an invalid command reach the surface contract and fail there instead of
     * in the parser. */
    int face = 0;
    int u = 0;
    int v = 0;
    int radial = 0;
    if (sscanf(line, "cell inspect address %d %d %d %d %c", &face, &u, &v,
               &radial, &trailing) == 4 &&
        face >= 0 && face < 6 &&
        u >= 0 && u < SURFACE_FACE_BLOCKS && v >= 0 && v < SURFACE_FACE_BLOCKS &&
        radial >= -1000000 && radial <= 1000000) {
        control->cellInspectByAddress = true;
        control->cellInspectFace = face;
        control->cellInspectX = u;
        control->cellInspectY = radial;
        control->cellInspectZ = v;
        return DEBUG_CONTROL_COMMAND_CELL_INSPECT;
    }
    if (sscanf(line, "cell inspect %d %d %d %c", &x, &y, &z,
               &trailing) == 3 && x >= -1000000 && x <= 1000000 &&
        y >= -1000000 && y <= 1000000 &&
        z >= -1000000 && z <= 1000000) {
        control->cellInspectByAddress = false;
        control->cellInspectX = x;
        control->cellInspectY = y;
        control->cellInspectZ = z;
        return DEBUG_CONTROL_COMMAND_CELL_INSPECT;
    }

    int queryOffset = -1;
    if (sscanf(line, "block inspect %n", &queryOffset) == 0 &&
        queryOffset >= 0 && line[queryOffset] != '\0' &&
        strlen(line + queryOffset) < sizeof(control->blockQuery)) {
        snprintf(control->blockQuery, sizeof(control->blockQuery), "%s",
                 line + queryOffset);
        return DEBUG_CONTROL_COMMAND_BLOCK_INSPECT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseFlora(DebugControl *control,
                                                  const char *line)
{
    if (strcmp(line, "flora near") == 0) {
        control->floraNearbyRadius = DEBUG_CONTROL_FLORA_NEAR_DEFAULT_RADIUS;
        return DEBUG_CONTROL_COMMAND_FLORA_NEAR;
    }
    unsigned radius = 0u;
    char radiusTrailing = '\0';
    if (sscanf(line, "flora near %u %c", &radius, &radiusTrailing) == 1 &&
        radius >= 1u && radius <= DEBUG_CONTROL_FLORA_NEAR_MAX_RADIUS) {
        control->floraNearbyRadius = radius;
        return DEBUG_CONTROL_COMMAND_FLORA_NEAR;
    }
    if (!strncmp(line, "flora near", 10u)) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    int x = 0;
    int y = 0;
    int z = 0;
    char trailing = '\0';
    if (sscanf(line, "flora sample %d %d %c", &x, &z, &trailing) == 2 &&
        x >= -1000000 && x <= 1000000 && z >= -1000000 && z <= 1000000) {
        control->floraSampleX = x;
        control->floraSampleZ = z;
        return DEBUG_CONTROL_COMMAND_FLORA_SAMPLE;
    }
    if (sscanf(line, "flora gallery %d %d %d %c", &x, &y, &z,
               &trailing) == 3 && x >= -1000000 && x <= 1000000 &&
        y >= -1000000 && y <= 1000000 && z >= -1000000 && z <= 1000000) {
        control->floraGalleryX = x;
        control->floraGalleryY = y;
        control->floraGalleryZ = z;
        return DEBUG_CONTROL_COMMAND_FLORA_GALLERY;
    }
    int queryOffset = -1;
    if (sscanf(line, "flora inspect %n", &queryOffset) == 0 &&
        queryOffset >= 0 && line[queryOffset] != '\0' &&
        strlen(line + queryOffset) < sizeof(control->floraQuery)) {
        snprintf(control->floraQuery, sizeof(control->floraQuery), "%s",
                 line + queryOffset);
        return DEBUG_CONTROL_COMMAND_FLORA_INSPECT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static bool DebugControlGeologyTicks(const char *text, unsigned limit, unsigned *out)
{
    if (!text || !isdigit((unsigned char)text[0])) return false;
    char *end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || *end || value < 1ul || value > limit) return false;
    *out = (unsigned)value;
    return true;
}

static DebugControlCommand DebugControlParseGeology(DebugControl *control, const char *line)
{
    if (!strcmp(line, "landform inspect")) return DEBUG_CONTROL_COMMAND_LANDFORM_INSPECT;
    if (!strncmp(line, "landform find ", 14)) {
        char radiusText[32], trailing;
        unsigned radius;
        if (sscanf(line, "landform find %23s %31s %c", control->landformType,
                radiusText, &trailing) == 2 &&
            DebugControlGeologyTicks(radiusText, 16384, &radius) &&
            (!strcmp(control->landformType, "upland") ||
             !strcmp(control->landformType, "river") ||
             !strcmp(control->landformType, "mouth") ||
             !strcmp(control->landformType, "dry_channel") ||
             !strcmp(control->landformType, "lake") ||
             !strcmp(control->landformType, "wetland") ||
             !strcmp(control->landformType, "floodplain") ||
             !strcmp(control->landformType, "terrace") ||
             !strcmp(control->landformType, "fan"))) {
            control->landformRadius = radius;
            return DEBUG_CONTROL_COMMAND_LANDFORM_FIND;
        }
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    if (!strcmp(line, "geology deposition mountain")) return DEBUG_CONTROL_COMMAND_GEOLOGY_MOUNTAIN;
    if (!strcmp(line, "geology history world")) return DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY_WORLD;
    if (!strcmp(line, "geology history") || !strcmp(line, "geology history 4")) {
        control->historyCellSize = 4; return DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY;
    }
    if (!strcmp(line, "geology history 2") || !strcmp(line, "geology history 8")) {
        control->historyCellSize = (unsigned)(line[16] - '0');
        return DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY;
    }
    if (!strncmp(line, "geology deposition", 18)) {
        static const char *commands[] = {
            "geology deposition test slope", "geology deposition test basin",
            "geology deposition test overflow", "geology deposition test cooling"
        };
        for (unsigned i = 0; i < 4; i++) {
            if (strcmp(line, commands[i])) continue;
            control->depositionCase = i;
            return DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSITION_TEST;
        }
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    if (!strcmp(line, "geology inspect")) return DEBUG_CONTROL_COMMAND_GEOLOGY_INSPECT;
    if (!strcmp(line, "geology vents")) return DEBUG_CONTROL_COMMAND_GEOLOGY_VENTS;
    if (!strcmp(line, "geology find") || !strcmp(line, "geology find history")) {
        control->geologyFindHistorical = !strcmp(line, "geology find history");
        control->geologyFindFace = -1;
        control->geologyFindRegion = 0;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_FIND;
    }
    if (!strcmp(line, "geology find history edge") ||
        !strcmp(line, "geology find history polar")) {
        control->geologyFindHistorical = true;
        control->geologyFindFace = -1;
        control->geologyFindRegion = !strcmp(line, "geology find history edge") ? 1u : 2u;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_FIND;
    }
    unsigned findFace = 0; char findTrailing = '\0';
    if (sscanf(line, "geology find history face %u %c", &findFace, &findTrailing) == 1 &&
        findFace < 6u) {
        control->geologyFindHistorical = true;
        control->geologyFindFace = (int)findFace;
        control->geologyFindRegion = 0;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_FIND;
    }
    unsigned face = 0, u = 0, v = 0; char trailingLocate = '\0';
    if (sscanf(line, "geology locate %u %u %u %c", &face, &u, &v, &trailingLocate) == 3 &&
        // Keep the parser in the core layer; the surface module validates again.
        face < 6u && u < SURFACE_FACE_BLOCKS && v < SURFACE_FACE_BLOCKS) {
        control->geologyTerrainFace = face;
        control->geologyTerrainU = u;
        control->geologyTerrainV = v;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_LOCATE;
    }
    if (!strcmp(line, "geology enabled on") || !strcmp(line, "geology enabled off")) {
        control->geologyEnabled = !strcmp(line, "geology enabled on");
        return DEBUG_CONTROL_COMMAND_GEOLOGY_ENABLED;
    }
    if (strncmp(line, "geology", 7u) != 0) return DEBUG_CONTROL_COMMAND_NONE;
    char trailing;
    char intensityText[32], ticksText[32];
    unsigned ticks;
    char idText[18];
    char material[16], coordinates[3][32], unitsText[32];
    if (sscanf(line, "geology inventory %15s %31s %c", material, unitsText, &trailing) == 2) {
        const char *names[] = { "ash", "basalt", "obsidian", "scoria", "pumice", "rhyolite" };
        unsigned kind = 0, units = 0;
        while (kind < 6 && strcmp(material, names[kind])) kind++;
        if (kind == 6 || (strcmp(unitsText, "0") && !DebugControlGeologyTicks(unitsText, 999, &units)))
            return DEBUG_CONTROL_COMMAND_INVALID;
        control->geologyMaterial = kind; control->geologyUnits = units;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_INVENTORY;
    }
    if (sscanf(line, "geology deposit %15s %31s %31s %31s %31s %c", material,
        coordinates[0], coordinates[1], coordinates[2], unitsText, &trailing) == 5) {
        const char *names[] = { "ash", "basalt", "silicic", "scoria", "pumice" };
        unsigned kind = 0;
        while (kind < 5 && strcmp(material, names[kind])) kind++;
        unsigned units;
        if (kind == 5 || !DebugControlGeologyTicks(unitsText, 1024, &units))
            return DEBUG_CONTROL_COMMAND_INVALID;
        int xyz[3];
        for (unsigned i = 0; i < 3; i++) {
            char *end; errno = 0;
            long n = strtol(coordinates[i], &end, 10);
            if (errno || end == coordinates[i] || *end || n <= -1000000 || n >= 1000000)
                return DEBUG_CONTROL_COMMAND_INVALID;
            xyz[i] = (int)n;
        }
        control->geologyX = xyz[0]; control->geologyY = xyz[1]; control->geologyZ = xyz[2];
        control->geologyUnits = units; control->geologyMaterial = kind;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSIT;
    }
    if (sscanf(line, "geology force eruption %31s %31s %c", intensityText, ticksText, &trailing) == 2 &&
        DebugControlGeologyTicks(ticksText, 36000u, &ticks)) {
        char *end;
        errno = 0;
        float intensity = strtof(intensityText, &end);
        if (errno || *end || !isfinite(intensity) || intensity <= 0.0f || intensity > 1.0f) {
            return DEBUG_CONTROL_COMMAND_INVALID;
        }
        control->geologyIntensity = intensity;
        control->geologyTicks = ticks;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_FORCE;
    }
    if (sscanf(line, "geology step %31s %c", ticksText, &trailing) == 1 &&
        DebugControlGeologyTicks(ticksText, 100000u, &ticks)) {
        control->geologyTicks = ticks;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_STEP;
    }
    if (sscanf(line, "geology stop %17s %c", idText, &trailing) == 1 && strlen(idText) == 16u) {
        uint64_t id = 0u;
        for (unsigned i = 0u; i < 16u; i++) {
            unsigned char c = (unsigned char)idText[i];
            if (!isxdigit(c)) return DEBUG_CONTROL_COMMAND_INVALID;
            id = (id << 4) | (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        if (id == 0u) return DEBUG_CONTROL_COMMAND_INVALID;
        control->geologyId = id;
        return DEBUG_CONTROL_COMMAND_GEOLOGY_STOP;
    }
    return DEBUG_CONTROL_COMMAND_INVALID;
}

static DebugControlCommand DebugControlParseWeather(DebugControl *control,
                                                    const char *line)
{
    if (strcmp(line, "weather inspect") == 0) {
        return DEBUG_CONTROL_COMMAND_WEATHER_INSPECT;
    }
    if (strcmp(line, "weather clear") == 0) {
        return DEBUG_CONTROL_COMMAND_WEATHER_CLEAR;
    }
    if (strcmp(line, "weather cloud clear") == 0) {
        return DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_CLEAR;
    }
    if (strcmp(line, "weather tornado clear") == 0) {
        return DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_CLEAR;
    }
    if (strcmp(line, "weather fire clear") == 0) {
        return DEBUG_CONTROL_COMMAND_WEATHER_FIRE_CLEAR;
    }
    if (strcmp(line, "weather damage on") == 0 ||
        strcmp(line, "weather damage off") == 0) {
        control->weatherDamageEnabled = strcmp(line, "weather damage on") == 0;
        return DEBUG_CONTROL_COMMAND_WEATHER_DAMAGE;
    }

    unsigned value = 0u;
    char trailing = '\0';
    if (sscanf(line, "weather step %u %c", &value, &trailing) == 1 &&
        value >= 1u && value <= 100000u) {
        control->weatherTicks = value;
        return DEBUG_CONTROL_COMMAND_WEATHER_STEP;
    }

    int fireX = 0;
    int fireY = 0;
    int fireZ = 0;
    float fireIntensity = 0.0f;
    if (sscanf(line, "weather fire ignite %d %d %d %f %c", &fireX,
               &fireY, &fireZ, &fireIntensity, &trailing) == 4 &&
        fireX >= -1000000 && fireX <= 1000000 &&
        fireY >= -1000000 && fireY <= 1000000 &&
        fireZ >= -1000000 && fireZ <= 1000000 &&
        isfinite(fireIntensity) && fireIntensity > 0.0f &&
        fireIntensity <= 1.0f) {
        control->weatherFireX = fireX;
        control->weatherFireY = fireY;
        control->weatherFireZ = fireZ;
        control->weatherFireIntensity = fireIntensity;
        return DEBUG_CONTROL_COMMAND_WEATHER_FIRE_IGNITE;
    }
    float fireRadius = 0.0f;
    float suppression = 1.0f;
    int requiredEnd = 0;
    int fireFields = sscanf(
        line, "weather fire suppress %d %d %d %f %n%f %c", &fireX,
        &fireY, &fireZ, &fireRadius, &requiredEnd, &suppression, &trailing);
    if (((fireFields == 4 && !line[requiredEnd]) || fireFields == 5) &&
        fireX >= -1000000 && fireX <= 1000000 &&
        fireY >= -1000000 && fireY <= 1000000 &&
        fireZ >= -1000000 && fireZ <= 1000000 &&
        isfinite(fireRadius) && fireRadius >= 0.0f && fireRadius <= 64.0f &&
        isfinite(suppression) && suppression > 0.0f && suppression <= 1.0f) {
        control->weatherFireX = fireX;
        control->weatherFireY = fireY;
        control->weatherFireZ = fireZ;
        control->weatherFireRadius = fireRadius;
        control->weatherFireSuppression = suppression;
        return DEBUG_CONTROL_COMMAND_WEATHER_FIRE_SUPPRESS;
    }

    char phenomenon[DEBUG_CONTROL_WEATHER_NAME_SIZE] = { 0 };
    float intensity = 0.0f;
    unsigned frames = 0u;
    if (sscanf(line, "weather force %31s %f %u %c", phenomenon,
               &intensity, &frames, &trailing) == 3 &&
        isfinite(intensity) && intensity >= 0.0f && intensity <= 1.0f &&
        frames >= 1u && frames <= 36000u) {
        snprintf(control->weatherPhenomenon,
                 sizeof(control->weatherPhenomenon), "%s", phenomenon);
        control->weatherIntensity = intensity;
        control->weatherFrames = frames;
        return DEBUG_CONTROL_COMMAND_WEATHER_FORCE;
    }
    char genus[DEBUG_CONTROL_WEATHER_NAME_SIZE] = { 0 };
    float coverage = 0.0f;
    if (sscanf(line, "weather cloud %31s %f %u %c", genus,
               &coverage, &frames, &trailing) == 3 &&
        isfinite(coverage) && coverage >= 0.0f && coverage <= 1.0f &&
        frames >= 1u && frames <= 36000u) {
        snprintf(control->weatherCloudGenus,
                 sizeof(control->weatherCloudGenus), "%s", genus);
        control->weatherCloudCoverage = coverage;
        control->weatherCloudFrames = frames;
        return DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_FORCE;
    }
    float tornadoDistance = 48.0f;
    int tornadoFields = sscanf(
        line, "weather tornado force %f %u %n%f %c", &intensity, &frames,
        &requiredEnd, &tornadoDistance, &trailing);
    if (((tornadoFields == 2 && !line[requiredEnd]) || tornadoFields == 3) &&
        isfinite(intensity) && intensity >= 0.0f && intensity <= 1.0f &&
        frames >= 1u && frames <= 36000u && isfinite(tornadoDistance) &&
        tornadoDistance >= 8.0f && tornadoDistance <= 160.0f) {
        control->weatherTornadoIntensity = intensity;
        control->weatherTornadoFrames = frames;
        control->weatherTornadoDistance = tornadoDistance;
        return DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_FORCE;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseEvolution(
    DebugControl *control, const char *line)
{
    float values[8];
    int danger;
    char scenarioTrailing;
    if (sscanf(line, "evolution scenario %f %f %f %f %f %f %f %f %d %c",
        &values[0], &values[1], &values[2], &values[3],
        &values[4], &values[5], &values[6], &values[7],
        &danger, &scenarioTrailing) == 9 && danger >= 0 && danger <= 2) {
        bool valid = true;
        for (int i = 0; i < 8; i++)
            if (!isfinite(values[i]) || values[i] < 0 || values[i] > 1) valid = false;
        if (valid) {
            memcpy(control->scenarioValues, values, sizeof(values));
            control->scenarioDanger = danger;
            return DEBUG_CONTROL_COMMAND_EVOLUTION_SCENARIO;
        }
    }
    if (strcmp(line, "evolution pose freeze") == 0) {
        control->previewAction = -2;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_POSE;
    }
    if (strcmp(line, "evolution pose live") == 0) {
        control->previewAction = -1;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_POSE;
    }
    char action[24], poseTrailing;
    float speed, phase, turn;
    if (sscanf(line, "evolution pose %23s %f %f %f %c", action,
        &speed, &phase, &turn, &poseTrailing) == 4 &&
        isfinite(speed) && speed >= 0 && speed <= 8 &&
        isfinite(phase) && phase >= 0 && phase < 1 &&
        isfinite(turn) && turn >= -1 && turn <= 1) {
        /* Stable FaunaBehaviorAction wire values; dead is the preview-only 15. */
        const char *names[] = {"idle", "wander", "seek_habitat", "forage", "seek_food",
            "drink", "seek_water", "rest", "seek_shelter", "flee", "hunt",
            "scavenge", "mate", "nest", "alert", "dead"};
        for (int i = 0; i < 16; i++) {
            if (strcmp(action, names[i]) != 0) continue;
            control->previewAction = i;
            control->previewSpeed = speed;
            control->previewPhase = phase;
            control->previewTurn = turn;
            return DEBUG_CONTROL_COMMAND_EVOLUTION_POSE;
        }
    }
    char type[16], extra;
    unsigned seed;
    int length, width, appendages, silhouette;
    if (sscanf(line, "evolution preview %15s %u %d %d %d %d %c", type,
               &seed, &length, &width, &appendages, &silhouette, &extra) == 6 &&
        length >= 50 && length <= 180 && width >= 50 && width <= 180 &&
        appendages >= 50 && appendages <= 180 &&
        (silhouette == 0 || silhouette == 1)) {
        int plan = strcmp(type, "ground") == 0 ? 0 :
                   strcmp(type, "flight") == 0 ? 1 :
                   strcmp(type, "aquatic") == 0 ? 2 : -1;
        if (plan >= 0) {
            control->previewType = plan;
            control->previewSeed = seed;
            control->previewLength = length;
            control->previewWidth = width;
            control->previewAppendages = appendages;
            control->previewSilhouette = silhouette;
            return DEBUG_CONTROL_COMMAND_EVOLUTION_PREVIEW;
        }
    }
    if (strcmp(line, "evolution region") == 0) {
        return DEBUG_CONTROL_COMMAND_EVOLUTION_REGION;
    }
    if (strcmp(line, "evolution atlas") == 0) {
        return DEBUG_CONTROL_COMMAND_EVOLUTION_ATLAS;
    }
    if (strcmp(line, "evolution catalog") == 0) {
        return DEBUG_CONTROL_COMMAND_EVOLUTION_CATALOG;
    }
    if (strcmp(line, "evolution bootstrap status") == 0) {
        return DEBUG_CONTROL_COMMAND_EVOLUTION_BOOTSTRAP;
    }
    if (strcmp(line, "evolution inspect") == 0) {
        control->evolutionRadius = 24.0f;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_INSPECT;
    }
    if (strcmp(line, "evolution focus") == 0) {
        control->evolutionRadius = 24.0f;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_FOCUS;
    }

    float value = 0.0f;
    char trailing = '\0';
    if (sscanf(line, "evolution inspect %f %c", &value, &trailing) == 1 &&
        isfinite(value) && value >= 1.0f && value <= 256.0f) {
        control->evolutionRadius = value;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_INSPECT;
    }
    if (sscanf(line, "evolution focus %f %c", &value, &trailing) == 1 &&
        isfinite(value) && value >= 1.0f && value <= 256.0f) {
        control->evolutionRadius = value;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_FOCUS;
    }
    if (sscanf(line, "evolution advance %f %c", &value, &trailing) == 1 &&
        isfinite(value) && value >= 0.25f && value <= 4096.0f) {
        control->evolutionAdvanceDays = value;
        return DEBUG_CONTROL_COMMAND_EVOLUTION_ADVANCE;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseLook(DebugControl *control,
                                                 const char *line)
{
    float yaw = 0.0f;
    float pitch = 0.0f;
    char trailing = '\0';
    float atX = 0.0f;
    float atY = 0.0f;
    float atZ = 0.0f;
    control->lookMonument = false;
    if (strncmp(line, "look monument", 13) == 0) {
        if (sscanf(line, "look monument %15[a-z] %6d %f %f %f %c",
                   control->monumentKind, &control->monumentOrdinal,
                   &atX, &atY, &atZ, &trailing) != 5 ||
            control->monumentOrdinal < 0 ||
            !isfinite(atX) || !isfinite(atY) || !isfinite(atZ) ||
            fabsf(atX) > 1000000 || fabsf(atY) > 1000000 || fabsf(atZ) > 1000000)
            return DEBUG_CONTROL_COMMAND_INVALID;
        control->lookAtX = atX;
        control->lookAtY = atY;
        control->lookAtZ = atZ;
        control->lookMonument = true;
        control->lookAt = control->lookRelative = false;
        return DEBUG_CONTROL_COMMAND_LOOK;
    }
    if (sscanf(line, "look at %f %f %f %c", &atX, &atY, &atZ, &trailing) == 3 &&
        isfinite(atX) && isfinite(atY) && isfinite(atZ) &&
        fabsf(atX) <= 1000000.0f && fabsf(atY) <= 1000000.0f &&
        fabsf(atZ) <= 1000000.0f) {
        control->lookAtX = atX;
        control->lookAtY = atY;
        control->lookAtZ = atZ;
        control->lookAt = true;
        control->lookRelative = false;
        return DEBUG_CONTROL_COMMAND_LOOK;
    }
    if (sscanf(line, "look delta %f %f %c", &yaw, &pitch, &trailing) == 2 &&
        isfinite(yaw) && isfinite(pitch) && fabsf(yaw) <= 1000.0f &&
        fabsf(pitch) <= 1000.0f) {
        control->lookYaw = yaw;
        control->lookPitch = pitch;
        control->lookAt = false;
        control->lookRelative = true;
        return DEBUG_CONTROL_COMMAND_LOOK;
    }
    if (sscanf(line, "look %f %f %c", &yaw, &pitch, &trailing) == 2 &&
        isfinite(yaw) && isfinite(pitch) && fabsf(yaw) <= 1000.0f &&
        pitch >= -1.45f && pitch <= 1.45f) {
        control->lookYaw = yaw;
        control->lookPitch = pitch;
        control->lookAt = false;
        control->lookRelative = false;
        return DEBUG_CONTROL_COMMAND_LOOK;
    }
    if (strncmp(line, "look at", 7) == 0) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseTeleport(DebugControl *control,
                                                     const char *line)
{
    DebugControlTeleport teleport = { 0 };
    char trailing = '\0';
    if (sscanf(line, "teleport %f %f %f %f %f %c",
               &teleport.x, &teleport.y, &teleport.z,
               &teleport.yaw, &teleport.pitch, &trailing) == 5 &&
        isfinite(teleport.x) && isfinite(teleport.y) &&
        isfinite(teleport.z) && isfinite(teleport.yaw) &&
        isfinite(teleport.pitch) && fabsf(teleport.x) <= 1000000.0f &&
        fabsf(teleport.y) <= 1100000.0f &&
        fabsf(teleport.z) <= 1000000.0f &&
        fabsf(teleport.yaw) <= 1000.0f &&
        teleport.pitch >= -1.45f && teleport.pitch <= 1.45f) {
        control->teleport = teleport;
        return DEBUG_CONTROL_COMMAND_TELEPORT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParsePlayerInput(
    DebugControl *control, const char *line)
{
    if (!strcmp(line, "input manual") || !strcmp(line, "input scripted")) {
        control->manualInput = !strcmp(line, "input manual");
        return DEBUG_CONTROL_COMMAND_INPUT_MODE;
    }
    if (strcmp(line, "fly on") == 0 || strcmp(line, "fly off") == 0) {
        control->flyEnabled = strcmp(line, "fly on") == 0;
        return DEBUG_CONTROL_COMMAND_FLY;
    }

    DebugControlInput input = { 0 };
    int sprint = 0;
    unsigned frames = 0u;
    char trailing = '\0';
    if (sscanf(line, "input %f %f %f %d %u %c",
               &input.forward, &input.strafe, &input.vertical, &sprint,
               &frames, &trailing) == 5 && isfinite(input.forward) &&
        isfinite(input.strafe) && isfinite(input.vertical) &&
        input.forward >= -1.0f && input.forward <= 1.0f &&
        input.strafe >= -1.0f && input.strafe <= 1.0f &&
        input.vertical >= -1.0f && input.vertical <= 1.0f &&
        (sprint == 0 || sprint == 1) && frames >= 1u && frames <= 600u) {
        input.sprint = sprint != 0;
        input.frames = frames;
        control->playerInput = input;
        return DEBUG_CONTROL_COMMAND_INPUT;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseMotion(DebugControl *control,
                                                   const char *line)
{
    if (strcmp(line, "mouse left") == 0) {
        return DEBUG_CONTROL_COMMAND_MOUSE_LEFT;
    }
    if (strcmp(line, "mouse right") == 0) {
        return DEBUG_CONTROL_COMMAND_MOUSE_RIGHT;
    }
    DebugControlCommand command = DebugControlParseLook(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseTeleport(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    return DebugControlParsePlayerInput(control, line);
}

static DebugControlCommand DebugControlParseUi(DebugControl *control,
                                               const char *line)
{
    float x = 0.0f;
    float y = 0.0f;
    char trailing = '\0';
    if (sscanf(line, "ui click %f %f %c", &x, &y, &trailing) == 2 &&
        isfinite(x) && isfinite(y) && x >= 0.0f && y >= 0.0f &&
        x <= 100000.0f && y <= 100000.0f) {
        control->uiX = x;
        control->uiY = y;
        return DEBUG_CONTROL_COMMAND_UI_CLICK;
    }
    float delta;
    if (sscanf(line, "ui wheel %f %f %f %c", &x, &y, &delta, &trailing) == 3 &&
        isfinite(x) && isfinite(y) && x >= 0.0f && y >= 0.0f &&
        x <= 100000.0f && y <= 100000.0f && isfinite(delta) && delta != 0) {
        control->uiX = x;
        control->uiY = y;
        control->uiWheel = delta;
        return DEBUG_CONTROL_COMMAND_UI_WHEEL;
    }
    char key[sizeof(control->uiKey)];
    char keyTrailing = '\0';
    if (sscanf(line, "ui key %23s %c", key, &keyTrailing) == 1) {
        snprintf(control->uiKey, sizeof(control->uiKey), "%s", key);
        return DEBUG_CONTROL_COMMAND_UI_KEY;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseBasic(DebugControl *control,
                                                  const char *line)
{
    if (strcmp(line, "start") == 0) return DEBUG_CONTROL_COMMAND_START;
    if (strcmp(line, "terrain flat") == 0) {
        return DEBUG_CONTROL_COMMAND_TERRAIN_FLAT;
    }
    if (strcmp(line, "terrain varied") == 0) {
        return DEBUG_CONTROL_COMMAND_TERRAIN_VARIED;
    }
    if (strcmp(line, "terrain history on") == 0 ||
        strcmp(line, "terrain history off") == 0) {
        control->terrainHistoryDisabled = strcmp(line, "terrain history off") == 0;
        return DEBUG_CONTROL_COMMAND_TERRAIN_HISTORY;
    }
    if (strcmp(line, "world seed auto") == 0) {
        control->newWorldSeedSelected = false;
        return DEBUG_CONTROL_COMMAND_WORLD_SEED;
    }
    char newWorldSeedText[32] = { 0 };
    char newWorldSeedTrailing = '\0';
    if (sscanf(line, "world seed %31s %c", newWorldSeedText,
               &newWorldSeedTrailing) == 1) {
        /* A seed is an unsigned 32-bit decimal. Reject a sign and stray
         * characters instead of letting sscanf wrap -1 to 4294967295. */
        bool digitsOnly = newWorldSeedText[0] != '\0';
        for (const char *c = newWorldSeedText; *c; c++) {
            if (*c < '0' || *c > '9') { digitsOnly = false; break; }
        }
        unsigned long long parsed = 0ull;
        if (digitsOnly) parsed = strtoull(newWorldSeedText, NULL, 10);
        if (!digitsOnly || parsed > UINT32_MAX) {
            return DEBUG_CONTROL_COMMAND_INVALID;
        }
        control->newWorldSeedSelected = true;
        control->newWorldSeed = (uint32_t)parsed;
        return DEBUG_CONTROL_COMMAND_WORLD_SEED;
    }
    if (strncmp(line, "world seed", 10) == 0) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    if (strcmp(line, "screenshot") == 0) {
        return DEBUG_CONTROL_COMMAND_SCREENSHOT;
    }
    if (strcmp(line, "status") == 0) return DEBUG_CONTROL_COMMAND_STATUS;
    if (strcmp(line, "hud visible off") == 0) return DEBUG_CONTROL_COMMAND_HUD_HIDE;
    if (strcmp(line, "hud visible on") == 0) return DEBUG_CONTROL_COMMAND_HUD_SHOW;
    if (strcmp(line, "hud debug on") == 0) {
        return DEBUG_CONTROL_COMMAND_HUD_DEBUG_ON;
    }
    if (strcmp(line, "hud debug off") == 0) {
        return DEBUG_CONTROL_COMMAND_HUD_DEBUG_OFF;
    }
    if (strcmp(line, "pause on") == 0) {
        control->pauseEnabled = true;
        return DEBUG_CONTROL_COMMAND_PAUSE;
    }
    if (strcmp(line, "pause off") == 0) {
        control->pauseEnabled = false;
        return DEBUG_CONTROL_COMMAND_PAUSE;
    }
    if (strcmp(line, "world topology") == 0) {
        return DEBUG_CONTROL_COMMAND_WORLD_TOPOLOGY;
    }
    if (strcmp(line, "world time auto") == 0) {
        control->worldTime = -1.0f;
        return DEBUG_CONTROL_COMMAND_WORLD_TIME;
    }
    float worldTime = 0.0f;
    char worldTimeTrailing = '\0';
    if (sscanf(line, "world time %f %c", &worldTime, &worldTimeTrailing) == 1 &&
        isfinite(worldTime) && worldTime >= 0.0f && worldTime <= 1.0f) {
        control->worldTime = worldTime;
        return DEBUG_CONTROL_COMMAND_WORLD_TIME;
    }
    if (strncmp(line, "world time", 10) == 0) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    if (strcmp(line, "cga inspect") == 0) {
        control->cgaRadius = 2;
        return DEBUG_CONTROL_COMMAND_CGA_INSPECT;
    }
    if (strcmp(line, "cga visible") == 0) {
        control->cgaRadius = 2;
        return DEBUG_CONTROL_COMMAND_CGA_VISIBLE;
    }
    int cgaRadius = 0;
    char cgaTrailing = '\0';
    if (sscanf(line, "cga inspect %d %c", &cgaRadius, &cgaTrailing) == 1 &&
        cgaRadius >= 1 && cgaRadius <= 4) {
        control->cgaRadius = (unsigned)cgaRadius;
        return DEBUG_CONTROL_COMMAND_CGA_INSPECT;
    }
    if (sscanf(line, "cga visible %d %c", &cgaRadius, &cgaTrailing) == 1 &&
        cgaRadius >= 1 && cgaRadius <= 4) {
        control->cgaRadius = (unsigned)cgaRadius;
        return DEBUG_CONTROL_COMMAND_CGA_VISIBLE;
    }
    if (strncmp(line, "cga ", 4) == 0) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    if (strcmp(line, "water debug") == 0) {
        control->waterDebugEnabled = !control->waterDebugEnabled;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG;
    }
    if (strcmp(line, "water debug through") == 0) {
        control->waterDebugThrough = !control->waterDebugThrough;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH;
    }
    if (strcmp(line, "water debug through on") == 0) {
        control->waterDebugThrough = true;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH;
    }
    if (strcmp(line, "water debug through off") == 0) {
        control->waterDebugThrough = false;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH;
    }
    if (strcmp(line, "water debug on") == 0) {
        control->waterDebugEnabled = true;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG;
    }
    if (strcmp(line, "water debug off") == 0) {
        control->waterDebugEnabled = false;
        return DEBUG_CONTROL_COMMAND_WATER_DEBUG;
    }
    if (strcmp(line, "save") == 0) return DEBUG_CONTROL_COMMAND_SAVE;
    if (strcmp(line, "load") == 0) return DEBUG_CONTROL_COMMAND_LOAD;
    if (strcmp(line, "undo") == 0) return DEBUG_CONTROL_COMMAND_UNDO;
    if (strcmp(line, "redo") == 0) return DEBUG_CONTROL_COMMAND_REDO;
    if (strcmp(line, "map") == 0) return DEBUG_CONTROL_COMMAND_MAP;
    if (!strncmp(line, "map zoom", 8) && isspace((unsigned char)line[8])) {
        // Human-facing levels 1..10, from the clearing to the region.
        unsigned level;
        char number[32], trailing;
        if (sscanf(line, "map zoom %31s %c", number, &trailing) != 1 ||
            !DebugControlGeologyTicks(number,10,&level)) return DEBUG_CONTROL_COMMAND_INVALID;
        control->mapZoom = (int)level - 1;
        return DEBUG_CONTROL_COMMAND_MAP_ZOOM;
    }
    if (strcmp(line, "map layer liquids on") == 0) {
        control->mapLiquidsVisible = true;
        return DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS;
    }
    if (strcmp(line, "map layer liquids off") == 0) {
        control->mapLiquidsVisible = false;
        return DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS;
    }
    if (strcmp(line, "surface debug home") == 0) {
        return DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_HOME;
    }
    if (strcmp(line, "surface monuments") == 0)
        return DEBUG_CONTROL_COMMAND_SURFACE_MONUMENTS;
    if (!strncmp(line, "surface monument", 16u)) {
        char trailing;
        float *v = control->monumentView;
        if (sscanf(line, "surface monument %15[a-z] %d %f %f %f %f %f %f %c",
                   control->monumentKind, &control->monumentOrdinal,
                   v, v+1, v+2, v+3, v+4, v+5, &trailing) != 8 ||
            control->monumentOrdinal < 0) return DEBUG_CONTROL_COMMAND_INVALID;
        for (int i=0; i<6; ++i)
            if (!isfinite(v[i]) || fabsf(v[i])>1000000)
                return DEBUG_CONTROL_COMMAND_INVALID;
        return DEBUG_CONTROL_COMMAND_SURFACE_MONUMENT;
    }
    int addressFace = 0;
    int addressU = 0;
    int addressV = 0;
    double addressAltitude = 0.0;
    double addressYaw = 0.0;
    double addressPitch = 0.0;
    char addressTrailing = '\0';
    if (sscanf(line, "surface address %d %d %d %lf %lf %lf %c",
               &addressFace, &addressU, &addressV, &addressAltitude,
               &addressYaw, &addressPitch, &addressTrailing) == 6) {
        control->surfaceAddressFace = addressFace;
        control->surfaceAddressU = addressU;
        control->surfaceAddressV = addressV;
        control->surfaceAddressAltitude = addressAltitude;
        control->surfaceAddressYaw = addressYaw;
        control->surfaceAddressPitch = addressPitch;
        return DEBUG_CONTROL_COMMAND_SURFACE_ADDRESS;
    }
    if (!strncmp(line, "surface address", 15u)) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    double longitude = 0.0;
    double latitude = 0.0;
    double radial = 0.0;
    double yaw = 0.0;
    double pitch = 0.0;
    char poseTrailing = '\0';
    if (sscanf(line, "surface pose %lf %lf %lf %lf %lf %c",
               &longitude, &latitude, &radial, &yaw, &pitch,
               &poseTrailing) == 5) {
        control->surfacePoseLongitude = longitude;
        control->surfacePoseLatitude = latitude;
        control->surfacePoseRadial = radial;
        control->surfacePoseYaw = yaw;
        control->surfacePosePitch = pitch;
        return DEBUG_CONTROL_COMMAND_SURFACE_POSE;
    }
    if (!strncmp(line, "surface pose", 12u)) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    char style[16] = { 0 };
    unsigned seed = 0u;
    char trailing = '\0';
    if (sscanf(line, "surface debug planet %15s %u %c",
               style, &seed, &trailing) == 2) {
        if (strcmp(style, "temperate") == 0) {
            control->surfaceDebugStyle = DEBUG_CONTROL_SURFACE_TEMPERATE;
        } else if (strcmp(style, "desert") == 0) {
            control->surfaceDebugStyle = DEBUG_CONTROL_SURFACE_DESERT;
        } else if (strcmp(style, "ice") == 0) {
            control->surfaceDebugStyle = DEBUG_CONTROL_SURFACE_ICE;
        } else if (strcmp(style, "lava") == 0) {
            control->surfaceDebugStyle = DEBUG_CONTROL_SURFACE_LAVA;
        } else if (strcmp(style, "crater") == 0) {
            control->surfaceDebugStyle = DEBUG_CONTROL_SURFACE_CRATER;
        } else {
            return DEBUG_CONTROL_COMMAND_INVALID;
        }
        control->surfaceDebugSeed = (uint32_t)seed;
        return DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_PLANET;
    }
    if (strcmp(line, "quit") == 0) return DEBUG_CONTROL_COMMAND_QUIT;
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParsePhoto(DebugControl *control,
                                                  const char *args)
{
    double a = 0, b = 0, c = 0;
    char trailing;
    if (strcmp(args, "on") == 0) control->photoAction = DEBUG_PHOTO_ON;
    else if (strcmp(args, "off") == 0) control->photoAction = DEBUG_PHOTO_OFF;
    else if (strcmp(args, "reset") == 0) control->photoAction = DEBUG_PHOTO_RESET;
    else if (strcmp(args, "neutral") == 0) control->photoAction = DEBUG_PHOTO_NEUTRAL;
    else if (!strncmp(args, "move ", 5) &&
             sscanf(args+5, "%lf %lf %lf %c", &a, &b, &c, &trailing) == 3 &&
             fabs(a) <= 1e6 && fabs(b) <= 1e6 && fabs(c) <= 1e6)
        control->photoAction = DEBUG_PHOTO_MOVE;
    else if (!strncmp(args, "look ", 5) &&
             sscanf(args+5, "%lf %lf %c", &a, &b, &trailing) == 2 &&
             isfinite(a) && fabs(b) <= 1.570797)
        control->photoAction = DEBUG_PHOTO_LOOK;
    else if (!strncmp(args, "fov ", 4) &&
             sscanf(args+4, "%lf %c", &a, &trailing) == 1 && a >= 5 && a <= 120)
        control->photoAction = DEBUG_PHOTO_FOV;
    else if (!strncmp(args, "speed ", 6) &&
             sscanf(args+6, "%lf %c", &a, &trailing) == 1 && a >= .25 && a <= 2048)
        control->photoAction = DEBUG_PHOTO_SPEED;
    else if (!strncmp(args, "light ", 6) &&
             sscanf(args+6, "%lf %c", &a, &trailing) == 1 && a >= 0 && a <= 2)
        control->photoAction = DEBUG_PHOTO_LIGHT;
    else if (!strncmp(args, "fog ", 4) &&
             sscanf(args+4, "%lf %c", &a, &trailing) == 1 && a >= 0 && a <= 2)
        control->photoAction = DEBUG_PHOTO_FOG;
    else if (!strncmp(args, "exposure ", 9) &&
             sscanf(args+9, "%lf %c", &a, &trailing) == 1 && fabs(a) <= 1)
        control->photoAction = DEBUG_PHOTO_EXPOSURE;
    else return DEBUG_CONTROL_COMMAND_INVALID;
    control->photoArgs[0] = a;
    control->photoArgs[1] = b;
    control->photoArgs[2] = c;
    return DEBUG_CONTROL_COMMAND_PHOTO;
}

static DebugControlCommand DebugControlParseView(DebugControl *control,
                                                 const char *line)
{
    if (!strncmp(line, "photo ", 6)) return DebugControlParsePhoto(control, line+6);
    if (!strncmp(line, "view distance", 13)) {
        char number[32], trailing;
        unsigned distance;
        if (sscanf(line, "view distance %31s %c", number, &trailing) != 1 ||
            !DebugControlGeologyTicks(number, MAX_RENDER_DISTANCE_CHUNKS, &distance))
            return DEBUG_CONTROL_COMMAND_INVALID;
        control->viewDistance = distance;
        return DEBUG_CONTROL_COMMAND_VIEW_DISTANCE;
    }
    if (strcmp(line, "view first") != 0 &&
        strcmp(line, "view third") != 0) {
        return DEBUG_CONTROL_COMMAND_NONE;
    }
    control->thirdPerson = strcmp(line, "view third") == 0;
    return DEBUG_CONTROL_COMMAND_VIEW;
}

static DebugControlCommand ParseRockExperiment(DebugControl *control, const char *line)
{
    RockExperiment rock = {0};
    char path[16], view[16], extra;
    if (strcmp(line, "render rock off") == 0) {
        control->rock = rock;
        return DEBUG_CONTROL_COMMAND_RENDER_ROCK;
    }
    if (sscanf(line, "render rock %15s %15s %f %f %f %f %2d %c", path, view,
               &rock.x, &rock.y, &rock.z, &rock.size, &rock.count, &extra) != 7 ||
        !isfinite(rock.x) || !isfinite(rock.y) || !isfinite(rock.z) ||
        !(rock.size > 0 && rock.size <= 16) ||
        (rock.count != 1 && rock.count != 9 && rock.count != 27))
        return DEBUG_CONTROL_COMMAND_INVALID;
    if (!strcmp(path, "mesh16") || !strcmp(path, "dda16")) rock.resolution = 16;
    else if (!strcmp(path, "mesh32") || !strcmp(path, "dda32")) rock.resolution = 32;
    else if (!strcmp(path, "lod")) { rock.resolution = 32; rock.lod = true; }
    else if (strcmp(path, "v8")) return DEBUG_CONTROL_COMMAND_INVALID;
    rock.traverse = path[0] == 'd';
    if (!strcmp(view, "normal")) rock.view = MICRO_NORMAL;
    else if (!strcmp(view, "depth")) rock.view = MICRO_DEPTH;
    else if (!strcmp(view, "steps") && rock.traverse) rock.view = MICRO_STEPS;
    else if (!strcmp(view, "mask")) rock.view = MICRO_MASK;
    else if (!strcmp(view, "timed")) rock.timed = true;
    else if (strcmp(view, "final")) return DEBUG_CONTROL_COMMAND_INVALID;
    control->rock = rock;
    return DEBUG_CONTROL_COMMAND_RENDER_ROCK;
}

static DebugControlCommand DebugControlParseRender(DebugControl *control,
                                                   const char *line)
{
    char modeName[32] = { 0 };
    char trailing = '\0';
    int frames;
    int range, detail;
    if (sscanf(line, "render far %d %d %c", &range, &detail, &trailing) == 2 &&
        range >= 16 && range <= 32768 && detail >= 1 && detail <= 3) {
        control->farDistance = range;
        control->farDetail = detail;
        return DEBUG_CONTROL_COMMAND_RENDER_FAR;
    }
    if (!strncmp(line, "render far", 10)) return DEBUG_CONTROL_COMMAND_INVALID;
    if (sscanf(line, "render lod delay %d %c", &frames, &trailing) == 1 &&
        frames >= 0 && frames <= 36000) {
        control->lodDelayFrames = frames;
        return DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY;
    }
    if (!strncmp(line, "render lod", 10)) return DEBUG_CONTROL_COMMAND_INVALID;
    if (!strcmp(line, "render subvoxel on") || !strcmp(line, "render subvoxel off")) {
        control->subvoxelCarve = false;
        control->subvoxelGallery = !strcmp(line, "render subvoxel on");
        return DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL;
    }
    int *box = control->subvoxelBox;
    if (sscanf(line, "render subvoxel carve %d %d %d %d %d %d %c",
               box, box+1, box+2, box+3, box+4, box+5, &trailing) == 6 &&
        box[0] < box[3] && box[1] < box[4] && box[2] < box[5]) {
        control->subvoxelCarve = true;
        return DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL;
    }
    if (!strncmp(line, "render subvoxel", 15)) return DEBUG_CONTROL_COMMAND_INVALID;
    if (!strncmp(line, "render rock ", 12u)) return ParseRockExperiment(control, line);
    if (!strncmp(line, "render shader", 13u)) {
        if (!strcmp(line, "render shader export")) control->shaderAction = DEBUG_SHADER_EXPORT;
        else if (!strcmp(line, "render shader reload")) control->shaderAction = DEBUG_SHADER_RELOAD;
        else if (!strcmp(line, "render shader builtin")) control->shaderAction = DEBUG_SHADER_BUILTIN;
        else return DEBUG_CONTROL_COMMAND_INVALID;
        return DEBUG_CONTROL_COMMAND_RENDER_SHADER;
    }
    if (sscanf(line, "render debug %31s %c", modeName, &trailing) == 1) {
        RenderDebugMode mode = RENDER_DEBUG_MODE_FINAL;
        if (!RenderDebugModeParse(modeName, &mode))
            return DEBUG_CONTROL_COMMAND_INVALID;
        control->renderDebugMode = mode;
        return DEBUG_CONTROL_COMMAND_RENDER_DEBUG;
    }
    if (!strncmp(line, "render debug", 12u))
        return DEBUG_CONTROL_COMMAND_INVALID;

    int x = 0;
    int y = 0;
    if (sscanf(line, "render pick %d %d %c", &x, &y, &trailing) == 2 &&
        x >= 0 && x <= 16384 && y >= 0 && y <= 16384) {
        control->renderPickX = x;
        control->renderPickY = y;
        return DEBUG_CONTROL_COMMAND_RENDER_PICK;
    }
    if (!strncmp(line, "render pick", 11u)) {
        return DEBUG_CONTROL_COMMAND_INVALID;
    }
    return DEBUG_CONTROL_COMMAND_NONE;
}

static DebugControlCommand DebugControlParseLine(DebugControl *control,
                                                 char *line)
{
    while (*line != '\0' && isspace((unsigned char)*line)) line++;
    char *end = line + strlen(line);
    while (end > line && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    char normalized[DEBUG_CONTROL_BUFFER_SIZE];
    size_t length = strlen(line);
    for (size_t index = 0u; index <= length; index++) {
        normalized[index] = (char)tolower((unsigned char)line[index]);
    }

    if (line[0] == '\0') return DEBUG_CONTROL_COMMAND_NONE;
    if (strncmp(normalized, "marker", 6) == 0 &&
        (normalized[6] == '\0' || isspace((unsigned char)normalized[6]))) {
        return DebugControlParseMarker(control, line, normalized);
    }
    line = normalized;
    DebugControlCommand command = DebugControlParseBasic(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseStreamAudit(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseShip(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseView(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseRender(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseFluid(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseBlock(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseFlora(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseGeology(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseWeather(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseEvolution(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseMotion(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    command = DebugControlParseUi(control, line);
    if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    return DEBUG_CONTROL_COMMAND_INVALID;
}

DebugControlCommand DebugControlParseText(DebugControl *control,
                                           const char *text)
{
    if (!control || !text) return DEBUG_CONTROL_COMMAND_INVALID;
    size_t length = strlen(text);
    char line[DEBUG_CONTROL_BUFFER_SIZE];
    if (length >= sizeof(line)) return DEBUG_CONTROL_COMMAND_INVALID;
    memcpy(line, text, length + 1u);
    return DebugControlParseLine(control, line);
}

static bool DebugControlTakeLine(DebugControl *control, char *line,
                                 size_t lineSize)
{
    for (size_t index = 0; index < control->inputLength; index++) {
        if (control->input[index] != '\n') continue;
        size_t lineLength = index;
        if (lineLength >= lineSize) lineLength = lineSize - 1;
        memcpy(line, control->input, lineLength);
        line[lineLength] = '\0';

        size_t consumed = index + 1;
        memmove(control->input, control->input + consumed,
                control->inputLength - consumed);
        control->inputLength -= consumed;
        return true;
    }
    return false;
}

DebugControlReadResult DebugControlReadLine(DebugControl *control,
                                             char *line, size_t lineSize)
{
    if (!control || !control->enabled || !line || lineSize == 0u) {
        return DEBUG_CONTROL_READ_NONE;
    }

    if (DebugControlTakeLine(control, line, lineSize)) {
        return DEBUG_CONTROL_READ_LINE;
    }
    if (control->inputClosed) return DEBUG_CONTROL_READ_EOF;

    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(control->inputFd, &readSet);
    struct timeval timeout = { 0 };
    int selected = select(control->inputFd + 1, &readSet, NULL, NULL, &timeout);
    if (selected <= 0 || !FD_ISSET(control->inputFd, &readSet)) {
        return DEBUG_CONTROL_READ_NONE;
    }

    if (control->inputLength == sizeof(control->input)) {
        control->inputLength = 0;
        return DEBUG_CONTROL_READ_ERROR;
    }
    ssize_t count = read(control->inputFd,
                         control->input + control->inputLength,
                         sizeof(control->input) - control->inputLength);
    if (count < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
            return DEBUG_CONTROL_READ_NONE;
        }
        control->inputClosed = true;
        return DEBUG_CONTROL_READ_ERROR;
    }
    if (count == 0) {
        control->inputClosed = true;
        if (control->inputLength == 0) return DEBUG_CONTROL_READ_EOF;
        if (control->inputLength == sizeof(control->input)) {
            control->inputLength = 0;
            return DEBUG_CONTROL_READ_ERROR;
        }
        control->input[control->inputLength++] = '\n';
    } else {
        control->inputLength += (size_t)count;
    }

    if (DebugControlTakeLine(control, line, lineSize)) {
        return DEBUG_CONTROL_READ_LINE;
    }
    if (control->inputLength == sizeof(control->input)) {
        control->inputLength = 0;
        return DEBUG_CONTROL_READ_ERROR;
    }
    return control->inputClosed ? DEBUG_CONTROL_READ_EOF
                                : DEBUG_CONTROL_READ_NONE;
}

DebugControlReadResult DebugControlAwaitLine(DebugControl *control,
                                             char *line, size_t lineSize)
{
    if (!control || !control->enabled || !line || !lineSize)
        return DEBUG_CONTROL_READ_ERROR;
    if (control->inputFd < 0 || control->inputFd >= FD_SETSIZE) {
        if (control->inputClosed) return DEBUG_CONTROL_READ_EOF;
        control->inputClosed = true;
        return DEBUG_CONTROL_READ_ERROR;
    }

    for (;;) {
        // A single pipe read may have supplied several complete lines.
        DebugControlReadResult result = DebugControlReadLine(control, line, lineSize);
        if (result != DEBUG_CONTROL_READ_NONE) return result;

        // Watch the reply pipe for a reader disconnect even if the client
        // left its stdin writer open. A hangup on stdin still needs a read
        // to deliver the final line without a trailing newline.
        struct pollfd channels[] = {
            { .fd = control->inputFd, .events = POLLIN },
            { .fd = control->outputFd }
        };
        int ready = poll(channels, 2, -1);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (channels[0].revents & (POLLERR | POLLNVAL)) ||
            channels[1].revents) {
            control->inputClosed = true;
            return DEBUG_CONTROL_READ_ERROR;
        }
    }
}

DebugControlCommand DebugControlPoll(DebugControl *control)
{
    char line[DEBUG_CONTROL_BUFFER_SIZE];
    for (;;) {
        DebugControlReadResult result = DebugControlReadLine(
            control, line, sizeof(line));
        if (result == DEBUG_CONTROL_READ_ERROR) {
            return DEBUG_CONTROL_COMMAND_INVALID;
        }
        if (result != DEBUG_CONTROL_READ_LINE) {
            return DEBUG_CONTROL_COMMAND_NONE;
        }
        DebugControlCommand command = DebugControlParseLine(control, line);
        if (command != DEBUG_CONTROL_COMMAND_NONE) return command;
    }
}

bool DebugControlReply(DebugControl *control, const char *format, ...)
{
    if (!control || !control->enabled || !format) return false;

    va_list arguments;
    va_start(arguments, format);
    va_list measurement;
    va_copy(measurement, arguments);
    int length = vsnprintf(NULL, 0, format, measurement);
    va_end(measurement);
    if (length < 0) {
        va_end(arguments);
        return false;
    }

    char stackMessage[1024];
    size_t capacity = (size_t)length + 1u;
    char *message = capacity <= sizeof(stackMessage)
        ? stackMessage : malloc(capacity);
    if (!message) {
        va_end(arguments);
        return false;
    }
    int formatted = vsnprintf(message, capacity, format, arguments);
    va_end(arguments);
    if (formatted != length) {
        if (message != stackMessage) free(message);
        return false;
    }

    size_t written = 0;
    while (written < (size_t)length) {
        ssize_t count = write(control->outputFd, message + written,
                              (size_t)length - written);
        if (count < 0) {
            if (errno == EINTR) continue;
            if (message != stackMessage) free(message);
            return false;
        }
        if (count == 0) {
            if (message != stackMessage) free(message);
            return false;
        }
        written += (size_t)count;
    }
    if (message != stackMessage) free(message);
    return true;
}

/* Advertised command groups, in the order the ready line prints them. Each
 * probe is a real command that the parser accepts, so a stale entry fails
 * tests/test_debug_control.c instead of silently misadvertising a feature. */
typedef struct DebugControlCommandGroup {
    const char *name;
    const char *probe;
} DebugControlCommandGroup;

static const DebugControlCommandGroup debugControlCommandGroups[] = {
    { "start", "start" },
    { "terrain", "terrain flat" },
    { "screenshot", "screenshot" },
    { "status", "status" },
    { "pause", "pause on" },
    { "hud", "hud debug on" },
    { "world", "world topology" },
    { "stream", "stream audit" },
    { "save", "save" },
    { "load", "load" },
    { "map", "map" },
    { "surface", "surface debug home" },
    { "marker", "marker list" },
    { "teleport", "teleport 0 80 0 0 0" },
    { "look", "look 0 0" },
    { "input", "input 0 0 0 0 1" },
    { "mouse", "mouse left" },
    { "ui", "ui click 0 0" },
    { "ship", "ship begin" },
    { "view", "view first" },
    { "photo", "photo on" },
    { "render", "render pick 0 0" },
    { "fluid", "fluid inspect" },
    { "water", "water debug" },
    { "weather", "weather inspect" },
    { "geology", "geology inspect" },
    { "landform", "landform inspect" },
    { "cga", "cga inspect" },
    { "evolution", "evolution region" },
    { "cell", "cell inspect 0 0 0" },
    { "block", "block inspect stone" },
    { "flora", "flora sample 0 0" }
};

size_t DebugControlCommandGroupCount(void)
{
    return sizeof(debugControlCommandGroups) /
        sizeof(debugControlCommandGroups[0]);
}

const char *DebugControlCommandGroupName(size_t index)
{
    if (index >= DebugControlCommandGroupCount()) return NULL;
    return debugControlCommandGroups[index].name;
}

const char *DebugControlCommandGroupProbe(size_t index)
{
    if (index >= DebugControlCommandGroupCount()) return NULL;
    return debugControlCommandGroups[index].probe;
}

const char *DebugControlCommandGroups(void)
{
    /* Built once. The buffer holds every group name plus separators; the table
     * is a compile-time constant, so a build-time overflow is caught by
     * tests/test_debug_control.c. */
    static char joined[768];
    static bool built = false;
    if (built) return joined;

    size_t offset = 0u;
    joined[0] = '\0';
    for (size_t index = 0; index < DebugControlCommandGroupCount(); index++) {
        const char *name = debugControlCommandGroups[index].name;
        size_t length = strlen(name);
        if (offset + length + 2u >= sizeof(joined)) break;
        if (offset > 0u) joined[offset++] = ',';
        memcpy(joined + offset, name, length);
        offset += length;
        joined[offset] = '\0';
    }
    built = true;
    return joined;
}
