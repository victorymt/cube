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

#include "world/surface_types.h"
#include "world/surface_cube.h"
#include "world/surface_topology.h"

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
    /* The `surface address` statement from the scene, when the scene has one. */
    int hasAddress;
    SurfaceAddress address;
    /* Values read from the run report, when a report was supplied. */
    int hasPlayerPosition;
    float playerX, playerY, playerZ;
    int hasCameraPosition;
    float cameraX, cameraY, cameraZ;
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
static inline char *ProbeTrim(char *text)
{
    if (text == NULL) return NULL;
    while (*text == ' ' || *text == '\t') text++;
    size_t length = strlen(text);
    while (length > 0) {
        char last = text[length - 1];
        if (last != ' ' && last != '\t' && last != '\r' && last != '\n') break;
        text[--length] = '\0';
    }
    return text;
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

/* Parse the scene's `surface address BODY FACE U V RADIAL [HEADING]`. */
static inline int ProbeParseAddress(const char *path, SurfaceAddress *out)
{
    if (path == NULL || path[0] == '\0' || out == NULL) return 0;
    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;
    char line[PROBE_MAX_VALUE * 3];
    int found = 0;
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        char *text = ProbeTrim(line);
        if (strncmp(text, "surface address ", 16) != 0) continue;
        int body = 0, face = 0, u = 0, v = 0, radial = 0;
        int matched = sscanf(text + 16, "%d %d %d %d %d",
                             &body, &face, &u, &v, &radial);
        if (matched < 5) continue;
        if (face < 0 || face >= SURFACE_FACE_COUNT) {
            ProbeFail("scene declares face %d, outside 0..%d", face,
                      SURFACE_FACE_COUNT - 1);
        }
        out->bodyId = (uint32_t)body;
        out->face = (SurfaceFace)face;
        out->u = u;
        out->v = v;
        out->radial = radial;
        found = 1;
        break;
    }
    fclose(file);
    return found;
}

static inline int ProbeParseVector(const char *path, const char *key,
                            float *x, float *y, float *z)
{
    char value[PROBE_MAX_VALUE];
    if (!ProbeReportValue(path, key, value, sizeof(value))) return 0;
    return sscanf(value, "%f,%f,%f", x, y, z) == 3 ? 1 : 0;
}

static inline void ProbeDescribeAddress(const SurfaceAddress *address, char *out,
                                 size_t capacity)
{
    snprintf(out, capacity, "body=%u face=%d u=%d v=%d radial=%d",
             address->bodyId, (int)address->face, address->u, address->v,
             address->radial);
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

    if (probe->scenePath[0] != '\0') {
        probe->hasAddress = ProbeParseAddress(probe->scenePath, &probe->address);
        ProbeNote("probe: scene    %s", probe->scenePath);
        if (probe->hasAddress) {
            char described[PROBE_MAX_VALUE];
            ProbeDescribeAddress(&probe->address, described, sizeof(described));
            ProbeNote("probe: declared %s", described);
        } else {
            ProbeNote("probe: declared <scene has no surface address statement>");
        }
    } else {
        ProbeNote("probe: scene    <none>");
    }

    if (!optedOut && (probe->scenePath[0] == '\0' || !probe->hasAddress)) {
        ProbeFail("refusing to run without a scene address.\n"
                  "  Pass --scene <file.dsl> declaring `surface address BODY FACE U V\n"
                  "  RADIAL`, so the location under study is resolved by the engine and\n"
                  "  printed. If this probe genuinely studies no address, set\n"
                  "  PROBE_ALLOW_UNVERIFIED=1 and the output will be marked unverified.");
    }
    probe->verified = !optedOut && probe->hasAddress;
    if (!probe->verified)
        ProbeNote("probe: UNVERIFIED — PROBE_ALLOW_UNVERIFIED is set; this probe does "
                  "not resolve a scene address, so its location is unconfirmed.");
}

/* Resolve the scene's declared address to the chunk that contains it and print
 * it. Probes must sample around the returned chunk rather than deriving one. */
static inline void ProbeChunkOf(ProbeContext *probe, SurfaceCubeChunkKey *out)
{
    if (probe == NULL || out == NULL) ProbeFail("ProbeChunkOf: null argument");
    if (!probe->hasAddress || !probe->verified) {
        ProbeFail("ProbeChunkOf needs a verified scene address; see ProbeOpen");
    }
    if (!SurfaceAddressIsValid(probe->address)) {
        char described[PROBE_MAX_VALUE];
        ProbeDescribeAddress(&probe->address, described, sizeof(described));
        ProbeFail("scene address is not valid: %s", described);
    }
    if (!SurfaceCubeChunkAt(probe->address, out)) {
        ProbeFail("SurfaceCubeChunkAt failed for the scene address");
    }
    probe->hasChunk = 1;
    probe->chunk = *out;
    ProbeNote("probe: resolved chunk body=%u face=%d u=%d v=%d (from %s)",
              out->bodyId, (int)out->face, out->u, out->v, probe->scenePath);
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
    ProbeNote("probe: finished verified against %s", probe->scenePath);
    return 0;
}

#endif /* PROBE_SUPPORT_H */
