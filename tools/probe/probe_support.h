/* Support for throwaway geometry probes under .probes/.
 *
 * The reason this exists: probes in this repo kept measuring the wrong thing.
 * One of them divided map coordinates by 16 to find the camera's chunk, landed
 * on the wrong cube face, reported 3.5 sections per column where the live engine
 * counted 6.8, and the wrong number was believed over the counted one for three
 * rounds of correction. Nothing in that probe had to state where it thought it
 * was, so nothing could catch the mistake.
 *
 * Every probe built with this header must therefore name the location it studies
 * and let the engine resolve it:
 *
 *     ProbeContext probe;
 *     ProbeOpen(&probe);                    // reads PROBE_SCENE / PROBE_REPORT
 *     SurfaceCubeChunkKey chunk;
 *     ProbeChunkOf(&probe, &chunk);         // engine resolves the declared address
 *     ... sample around `chunk`, never a hand-derived one ...
 *     return ProbeClose(&probe);
 *
 * A probe that resolves a location by hand passes it through ProbeRequireChunk,
 * which fails loudly when the result disagrees with the scene's declared address.
 * Probes run without a scene file abort unless PROBE_ALLOW_UNVERIFIED=1 is set,
 * and that path prints a banner saying the output is unverified.
 *
 * Build and run through tools/probe/probe.sh; it supplies the project's real
 * compile and link flags from build/normal/.build-config.
 */
#ifndef PROBE_SUPPORT_H
#define PROBE_SUPPORT_H

#include "core/config.h"
#include "core/debug_control.h"
#include "world/surface_types.h"
#include "world/surface_cube.h"
#include "world/surface_topology.h"
#include "world/world_environment.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROBE_MAX_PATH 1024
#define PROBE_MAX_VALUE 192

typedef struct ProbeContext {
    /* Paths taken from the environment, or empty when absent. */
    char scenePath[PROBE_MAX_PATH];
    char reportPath[PROBE_MAX_PATH];
    /* The `surface address` statement from the scene, when the scene has one.
     * Syntax is `surface address FACE U V ALTITUDE YAW PITCH`; see
     * docs/debug-dsl.md. There is no body id in the statement -- it is the active
     * surface's -- and the fifth number is an altitude above the sampled terrain
     * elevation, not an absolute radial. */
    int hasAddress;
    /* A scene is a program: it may move the camera more than once, and the engine
     * ends at the last address. Declared count and chosen index are kept so the
     * choice is visible rather than silent. */
    int addressCount;
    int addressIndex;
    int addressFace;
    int addressU;
    int addressV;
    double addressAltitude;
    double addressYaw;
    double addressPitch;
    SurfaceAddress address;
    /* Values read from the run report, when a report was supplied. */
    int hasPlayerPosition;
    float playerX, playerY, playerZ;
    int hasCameraPosition;
    float cameraX, cameraY, cameraZ;
    /* The body id cannot be resolved in a probe process: it has no world, so
     * WorldCurrentSurfaceId() reads the zeroed default. Homeworld is body 0, so 0
     * is right there and wrong for a planet scene, which is why it is printed as
     * assumed and can be overridden with PROBE_BODY_ID. */
    uint32_t bodyId;
    int bodyIdAssumed;
    /* Set once the scene's address has been resolved to a chunk. */
    int hasChunk;
    SurfaceCubeChunkKey chunk;
    int verified;
} ProbeContext;

static inline void ProbeFail(const char *format, ...)
{
    va_list args;
    /* Flush first so the failure lands after the context that explains it. */
    fflush(stdout);
    fputs("PROBE FAIL: ", stderr);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    exit(1);
}

static inline void ProbeNote(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stdout, format, args);
    va_end(args);
    fputc('\n', stdout);
}

static inline void ProbeEnv(const char *name, char *out, size_t capacity)
{
    const char *value = getenv(name);
    if (out == NULL || capacity == 0) return;
    if (value == NULL) {
        out[0] = '\0';
        return;
    }
    snprintf(out, capacity, "%s", value);
}

/* Trim leading space and any trailing whitespace/newline. */
/* The interpreter trims with isspace, so \v and \f are whitespace too. Using a
 * hand-listed subset here made `... -1.1;\f` keep its semicolon and fail to parse. */
static inline char *ProbeTrim(char *text)
{
    if (text == NULL) return NULL;
    while (isspace((unsigned char)*text)) text++;
    size_t length = strlen(text);
    while (length > 0 && isspace((unsigned char)text[length - 1])) {
        text[--length] = '\0';
    }
    return text;
}

/* Whether a prepared line names the `surface address` command, matching the way the
 * parser's format string does: case-insensitively, with any amount of whitespace --
 * including none, which is what a scanf whitespace directive matches -- between the
 * two words, and a word boundary after the second. Getting this wrong is not cosmetic:
 * a line the engine reads as an address command but this does not recognise is skipped
 * as an ordinary line, so a malformed last address would fall back to an earlier one
 * and the chunk reported would be a place the run never reached. */
static inline int ProbeNamesAddress(const char *text)
{
    if (text == NULL) return 0;
    static const char first[] = "surface";
    static const char second[] = "address";
    const char *cursor = text;
    for (size_t i = 0; first[i] != '\0'; i++) {
        char c = *cursor++;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != first[i]) return 0;
    }
    while (isspace((unsigned char)*cursor)) cursor++;
    for (size_t i = 0; second[i] != '\0'; i++) {
        char c = *cursor++;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != second[i]) return 0;
    }
    char next = *cursor;
    if (next == '_' || (next >= '0' && next <= '9') ||
        (next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z')) return 0;
    return 1;
}

/* Read KEY=VALUE out of a run report, into out. Returns 1 when present. */
static inline int ProbeReportValue(const char *path, const char *key, char *out,
                            size_t capacity)
{
    if (path == NULL || path[0] == '\0' || key == NULL) return 0;
    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;
    size_t keyLength = strlen(key);
    char line[PROBE_MAX_VALUE * 3];
    int found = 0;
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        if (strncmp(line, key, keyLength) != 0 || line[keyLength] != '=') continue;
        const char *value = ProbeTrim(line + keyLength + 1);
        if (out != NULL && capacity > 0) snprintf(out, capacity, "%s", value);
        found = 1;
        break;
    }
    fclose(file);
    return found;
}

/* Parse every `surface address FACE U V ALTITUDE YAW PITCH` in the scene by
 * handing each line to the DSL parser.
 *
 * This deliberately does not decode the statement here. An earlier version did,
 * guessed the field order, and resolved the seam scene to the wrong cube face --
 * the exact mistrust of a second decoder that this driver exists to prevent. The
 * parser is reachable without a game: DebugControlInit only assigns fields, and
 * DebugControlParseText fills the struct and returns which command it recognised.
 *
 * A scene is a program and may set the camera more than once
 * (tests/scenes/cube_tree_generation.dsl sets it three times). The engine ends at
 * the last one, so that is the default here; PROBE_ADDRESS_INDEX picks another.
 * Whichever is used is printed with the total count. */
#define PROBE_MAX_ADDRESSES 16

/* Prepare one scene line the way the interpreter does before dispatch, following
 * the documented statement syntax (docs/debug-dsl.md): surrounding whitespace is not
 * significant, a trailing semicolon is optional on every statement, and blank lines
 * and `#` comments are skipped. This is statement syntax, not command syntax -- the
 * fields are still the parser's business.
 *
 * Returns 0 for a line that is not a statement, 1 for a prepared statement. A `${`
 * interpolation is reported through `*outInterpolated` instead of being parsed: the
 * engine expands it first, and a probe has no variables to expand it with, so such a
 * line cannot be used as this probe's location. */
static inline int ProbePrepareStatement(const char *line, char *out,
                                        size_t capacity, int *outInterpolated,
                                        int *outLooksLikeAddress)
{
    if (line == NULL || out == NULL || capacity == 0) return 0;
    if (outInterpolated) *outInterpolated = 0;
    if (outLooksLikeAddress) *outLooksLikeAddress = 0;
    const char *text = line;
    while (*text == ' ' || *text == '\t') text++;
    if (*text == '\0' || *text == '#' || *text == '\n' || *text == '\r') return 0;
    snprintf(out, capacity, "%s", text);
    char *end = ProbeTrim(out);
    /* One trailing semicolon is optional syntax, not part of the command. */
    size_t length = strlen(end);
    if (length > 0 && end[length - 1] == ';') {
        end[length - 1] = '\0';
        ProbeTrim(end);
    }
    if (end[0] == '\0') return 0;
    if (outLooksLikeAddress) *outLooksLikeAddress = ProbeNamesAddress(end);
    if (outInterpolated && strstr(end, "${") != NULL) *outInterpolated = 1;
    return 1;
}

static inline int ProbeParseAddress(const char *path, ProbeContext *probe)
{
    if (path == NULL || path[0] == '\0' || probe == NULL) return 0;
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        ProbeFail("cannot open scene %s", path);
    }

    struct {
        int face, u, v;
        double altitude, yaw, pitch;
    } found[PROBE_MAX_ADDRESSES];
    int count = 0;

    DebugControl control;
    DebugControlInit(&control, false);

    char line[PROBE_MAX_VALUE * 4];
    char statement[PROBE_MAX_VALUE * 4];
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        int interpolated = 0;
        int looksLikeAddress = 0;
        if (!ProbePrepareStatement(line, statement, sizeof(statement),
                                   &interpolated, &looksLikeAddress)) {
            continue;
        }
        if (looksLikeAddress && interpolated) {
            ProbeFail("scene's `surface address` uses ${...} interpolation, which "
                      "this probe cannot evaluate, so it cannot serve as the probe's "
                      "location: %s", statement);
        }
        int recognised = DebugControlParseText(&control, statement) ==
            DEBUG_CONTROL_COMMAND_SURFACE_ADDRESS;
        if (!recognised) {
            /* A line that names the command but does not parse is a broken scene,
             * not an absent one: the engine fails the run on it. Skipping it would
             * let a scene whose last address is malformed silently fall back to an
             * earlier address, and the probe would report a location the run never
             * reached. Only the prefix is compared here, never a field. */
            if (looksLikeAddress) {
                ProbeFail("scene has a `surface address` line the parser rejects: %s",
                          statement);
            }
            continue;
        }
        if (control.surfaceAddressFace < 0 ||
            control.surfaceAddressFace >= SURFACE_FACE_COUNT) {
            ProbeFail("scene declares face %d, outside 0..%d",
                      control.surfaceAddressFace, SURFACE_FACE_COUNT - 1);
        }
        if (control.surfaceAddressU < 0 ||
            control.surfaceAddressU >= SURFACE_FACE_BLOCKS ||
            control.surfaceAddressV < 0 ||
            control.surfaceAddressV >= SURFACE_FACE_BLOCKS) {
            ProbeFail("scene declares u=%d v=%d, outside 0..%d",
                      control.surfaceAddressU, control.surfaceAddressV,
                      SURFACE_FACE_BLOCKS - 1);
        }
        /* The engine refuses an address it cannot turn into a finite pose, or whose
         * radial would not fit an int once the terrain elevation is added. */
        if (!isfinite(control.surfaceAddressAltitude) ||
            !isfinite(control.surfaceAddressYaw) ||
            !isfinite(control.surfaceAddressPitch)) {
            ProbeFail("scene declares a non-finite altitude/yaw/pitch");
        }
        if (fabs(control.surfaceAddressPitch) > 1.57079632679489661923) {
            ProbeFail("scene declares pitch %g, outside [-pi/2, pi/2]",
                      control.surfaceAddressPitch);
        }
        if (control.surfaceAddressAltitude < (double)INT_MIN ||
            control.surfaceAddressAltitude > (double)INT_MAX) {
            ProbeFail("scene declares altitude %g, beyond any int radial even before "
                      "the terrain elevation is added",
                      control.surfaceAddressAltitude);
        }
        if (count >= PROBE_MAX_ADDRESSES) {
            ProbeFail("scene declares more than %d surface addresses",
                      PROBE_MAX_ADDRESSES);
        }
        found[count].face = control.surfaceAddressFace;
        found[count].u = control.surfaceAddressU;
        found[count].v = control.surfaceAddressV;
        found[count].altitude = control.surfaceAddressAltitude;
        found[count].yaw = control.surfaceAddressYaw;
        found[count].pitch = control.surfaceAddressPitch;
        count++;
    }
    fclose(file);
    if (count == 0) return 0;

    int index = count - 1;
    const char *requested = getenv("PROBE_ADDRESS_INDEX");
    if (requested != NULL && requested[0] != '\0') {
        int digitsOnly = requested[0] != '\0';
        for (const char *c = requested; *c != '\0'; c++) {
            if (*c < '0' || *c > '9') {
                digitsOnly = 0;
                break;
            }
        }
        unsigned long long parsed = 0ull;
        if (digitsOnly) parsed = strtoull(requested, NULL, 10);
        if (!digitsOnly || parsed >= (unsigned long long)count) {
            ProbeFail("PROBE_ADDRESS_INDEX=%s is not an index into the scene's %d "
                      "address(es)", requested, count);
        }
        index = (int)parsed;
    }

    probe->addressCount = count;
    probe->addressIndex = index;
    probe->addressFace = found[index].face;
    probe->addressU = found[index].u;
    probe->addressV = found[index].v;
    probe->addressAltitude = found[index].altitude;
    probe->addressYaw = found[index].yaw;
    probe->addressPitch = found[index].pitch;
    return 1;
}

static inline int ProbeParseVector(const char *path, const char *key,
                            float *x, float *y, float *z)
{
    char value[PROBE_MAX_VALUE];
    if (!ProbeReportValue(path, key, value, sizeof(value))) return 0;
    return sscanf(value, "%f,%f,%f", x, y, z) == 3 ? 1 : 0;
}

static inline void ProbeDescribeAddress(const ProbeContext *probe, char *out,
                                 size_t capacity)
{
    snprintf(out, capacity, "face=%d u=%d v=%d altitude=%.3f yaw=%.3f pitch=%.3f",
             probe->addressFace, probe->addressU, probe->addressV,
             probe->addressAltitude, probe->addressYaw, probe->addressPitch);
}

/* A probe process has no world, so WorldCurrentSurfaceId() reads the zeroed
 * default. That is body 0, which is Homeworld and wrong for a planet scene, so the
 * value is reported as assumed and PROBE_BODY_ID overrides it. */
static inline void ProbeResolveBodyId(ProbeContext *probe)
{
    const char *requested = getenv("PROBE_BODY_ID");
    if (requested != NULL && requested[0] != '\0') {
        /* A body id is an unsigned 32-bit decimal. Scan for digits instead of
         * trusting strtoul: strtoul skips leading whitespace and accepts a sign, so
         * " -1" would pass a first-character sign check and, on a target where
         * unsigned long is 32 bits, come back as ULONG_MAX without ERANGE and be
         * accepted as 4294967295. src/core/debug_control.c parses `world seed` the
         * same way for the same reason. */
        int digitsOnly = requested[0] != '\0';
        for (const char *c = requested; *c != '\0'; c++) {
            if (*c < '0' || *c > '9') {
                digitsOnly = 0;
                break;
            }
        }
        unsigned long long parsed = 0ull;
        if (digitsOnly) parsed = strtoull(requested, NULL, 10);
        if (!digitsOnly || parsed > (unsigned long long)UINT32_MAX) {
            ProbeFail("PROBE_BODY_ID=%s is not a body id (want a decimal value in "
                      "0..%u)", requested, UINT32_MAX);
        }
        probe->bodyId = (uint32_t)parsed;
        probe->bodyIdAssumed = 0;
        ProbeNote("probe: body     %u (from PROBE_BODY_ID)", probe->bodyId);
        return;
    }
    probe->bodyId = WorldCurrentSurfaceId();
    probe->bodyIdAssumed = 1;
    ProbeNote("probe: body     %u (assumed: a probe has no world, so this is the "
              "default surface; set PROBE_BODY_ID for a planet scene)",
              probe->bodyId);
}

static inline void ProbeOpen(ProbeContext *probe)
{
    if (probe == NULL) return;
    memset(probe, 0, sizeof(*probe));
    ProbeEnv("PROBE_SCENE", probe->scenePath, sizeof(probe->scenePath));
    ProbeEnv("PROBE_REPORT", probe->reportPath, sizeof(probe->reportPath));

    const char *allowUnverified = getenv("PROBE_ALLOW_UNVERIFIED");
    int optedOut = allowUnverified != NULL && strcmp(allowUnverified, "0") != 0;

    if (probe->reportPath[0] != '\0') {
        probe->hasPlayerPosition = ProbeParseVector(probe->reportPath,
            "player.position", &probe->playerX, &probe->playerY, &probe->playerZ);
        probe->hasCameraPosition = ProbeParseVector(probe->reportPath,
            "camera.position", &probe->cameraX, &probe->cameraY, &probe->cameraZ);
        ProbeNote("probe: report   %s", probe->reportPath);
        if (probe->hasPlayerPosition)
            ProbeNote("probe: player   %.3f, %.3f, %.3f", probe->playerX,
                      probe->playerY, probe->playerZ);
        if (probe->hasCameraPosition)
            ProbeNote("probe: camera   %.3f, %.3f, %.3f", probe->cameraX,
                      probe->cameraY, probe->cameraZ);
    } else {
        ProbeNote("probe: report   <none>");
    }

    ProbeResolveBodyId(probe);

    if (probe->scenePath[0] != '\0') {
        probe->hasAddress = ProbeParseAddress(probe->scenePath, probe);
        ProbeNote("probe: scene    %s", probe->scenePath);
        if (probe->hasAddress) {
            char described[PROBE_MAX_VALUE];
            ProbeDescribeAddress(probe, described, sizeof(described));
            if (probe->addressCount > 1) {
                ProbeNote("probe: declared %s  [address %d of %d; the engine ends "
                          "at the last, PROBE_ADDRESS_INDEX overrides]",
                          described, probe->addressIndex + 1, probe->addressCount);
            } else {
                ProbeNote("probe: declared %s", described);
            }
        } else {
            ProbeNote("probe: declared <scene has no surface address statement>");
        }
    } else {
        ProbeNote("probe: scene    <none>");
    }

    if (!optedOut && (probe->scenePath[0] == '\0' || !probe->hasAddress)) {
        ProbeFail("refusing to run without a scene address.\n"
                  "  Pass --scene <file.dsl> declaring `surface address FACE U V\n"
                  "  ALTITUDE YAW PITCH`, so the location under study is resolved by the\n"
                  "  engine and printed. If this probe genuinely studies no address, set\n"
                  "  PROBE_ALLOW_UNVERIFIED=1 and the output will be marked unverified.");
    }
    probe->verified = !optedOut && probe->hasAddress;
    if (!probe->verified)
        ProbeNote("probe: UNVERIFIED — PROBE_ALLOW_UNVERIFIED is set; this probe does "
                  "not resolve a scene address, so its location is unconfirmed.");
}

/* Resolve the scene's declared address to the chunk that contains it and print
 * it. Probes must sample around the returned chunk rather than deriving one.
 *
 * The radial is not resolved to the engine's exact value: the engine takes it as
 * `floor(sampled elevation + altitude)`, and that needs the live world's terrain.
 * It does not matter here, because `SurfaceCubeChunkAt` maps a cell to its chunk
 * from face, u and v alone (src/world/surface_cube.c), so the chunk below is the
 * one the engine would use at any radial. The altitude is printed so a probe that
 * does care can see it was not applied. */
static inline void ProbeChunkOf(ProbeContext *probe, SurfaceCubeChunkKey *out)
{
    if (probe == NULL || out == NULL) ProbeFail("ProbeChunkOf: null argument");
    if (!probe->hasAddress || !probe->verified) {
        ProbeFail("ProbeChunkOf needs a verified scene address; see ProbeOpen");
    }
    probe->address = (SurfaceAddress){
        probe->bodyId, (SurfaceFace)probe->addressFace,
        probe->addressU, probe->addressV, 0
    };
    if (!SurfaceAddressIsValid(probe->address)) {
        char described[PROBE_MAX_VALUE];
        ProbeDescribeAddress(probe, described, sizeof(described));
        ProbeFail("scene address is invalid for this surface: %s", described);
    }
    if (!SurfaceCubeChunkAt(probe->address, out)) {
        ProbeFail("SurfaceCubeChunkAt failed for the scene address");
    }
    probe->hasChunk = 1;
    probe->chunk = *out;
    ProbeNote("probe: resolved chunk body=%u face=%d u=%d v=%d "
              "(face/u/v from the scene; altitude %.3f not applied to a radial)",
              out->bodyId, (int)out->face, out->u, out->v,
              probe->addressAltitude);
}

/* Check a hand-derived chunk against the scene's. Use this instead of guessing. */
static inline void ProbeRequireChunk(const ProbeContext *probe,
                              const SurfaceCubeChunkKey *derived,
                              const char *how)
{
    if (probe == NULL || derived == NULL) ProbeFail("ProbeRequireChunk: null argument");
    if (!probe->hasChunk) {
        ProbeFail("ProbeRequireChunk called before ProbeChunkOf");
    }
    if (derived->bodyId != probe->chunk.bodyId || derived->face != probe->chunk.face ||
        derived->u != probe->chunk.u || derived->v != probe->chunk.v) {
        ProbeFail("derived chunk (body=%u face=%d u=%d v=%d) disagrees with the "
                  "scene's (body=%u face=%d u=%d v=%d)\n  derived by: %s\n"
                  "  The scene is the authority: fix the derivation, do not move the "
                  "scene.",
                  derived->bodyId, (int)derived->face, derived->u, derived->v,
                  probe->chunk.bodyId, (int)probe->chunk.face, probe->chunk.u,
                  probe->chunk.v, how != NULL ? how : "<unspecified>");
    }
    ProbeNote("probe: derived chunk agrees with the scene (%s)",
              how != NULL ? how : "unspecified");
}

/* Require a value that a probe measured to be finite, so a divide-by-zero or a
 * failed conversion cannot travel onward as a plausible-looking number. */
static inline void ProbeRequireFinite(const char *what, double value)
{
    if (value != value || value > 1e300 || value < -1e300) {
        ProbeFail("%s is not finite (%g); the measurement before it failed, so do not "
                  "report this probe's output", what, value);
    }
}

static inline int ProbeClose(const ProbeContext *probe)
{
    if (probe == NULL) return 0;
    if (!probe->verified) {
        ProbeNote("probe: finished UNVERIFIED");
        return 0;
    }
    /* A scene is not a location. Without this, a probe could take the scene, skip
     * ProbeChunkOf entirely, sample a hand-derived chunk, and still exit 0 marked
     * verified -- which is the bypass this header exists to close. */
    if (!probe->hasChunk) {
        ProbeFail("probe never resolved the scene address it was given.\n"
                  "  Call ProbeChunkOf so the location is the engine's, not one\n"
                  "  derived in this file. ProbeRequireChunk checks a derived chunk\n"
                  "  against that one and cannot stand in for it. If this probe\n"
                  "  studies no location, drop --scene and set\n"
                  "  PROBE_ALLOW_UNVERIFIED=1.");
    }
    ProbeNote("probe: finished verified against %s", probe->scenePath);
    return 0;
}

#endif /* PROBE_SUPPORT_H */
